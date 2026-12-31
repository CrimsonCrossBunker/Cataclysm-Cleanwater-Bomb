#include "domains/map/mapbuffer.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <functional>
#include <iterator>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/json_loader_buffer.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_storage_context.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "sim/world/world_runtime.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/std_hash_fs_path.h" // IWYU pragma: keep
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/map/submap_prefetch.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"
#include "domains/map/map.h"

mapbuffer::mapbuffer() : active_world_adapter_( true )
{
    uniform_terrain_ = [this]( const tripoint_abs_omt & p ) {
        const map_storage_context &context = storage();
        ccb::sim::WorldRuntime *rt = world();
        WORLD *cur_world = rt ? rt->current_world() : nullptr;
        const ccb::sim::SimWorld *sw = rt ? rt->sim_world() : nullptr;
        if( !rt || !cur_world || !sw || !rt->overmaps() ||
            cur_world->identity() != context.world() ||
            sw->dimension_prefix != context.dimension() ) {
            throw std::logic_error( "Map buffer uniform terrain belongs to another world or dimension" );
        }
        return rt->overmaps()->ter( p );
    };
}

mapbuffer::mapbuffer( map_storage_context context, uniform_terrain_lookup uniform ) :
    active_world_adapter_( false ),
    storage_( std::make_unique<const map_storage_context>( std::move( context ) ) ),
    uniform_terrain_( std::move( uniform ) )
{
}

mapbuffer::~mapbuffer() = default;

std::size_t mapbuffer::submap_count() const
{
    ccb::sim::OpaqueLock lock( submaps_mutex_ );
    return submaps.size();
}

const map_storage_context &mapbuffer::storage()
{
    if( !storage_ ) {
        ccb::sim::WorldRuntime *rt = world();
        WORLD *cur_world = rt ? rt->current_world() : nullptr;
        const ccb::sim::SimWorld *sw = rt ? rt->sim_world() : nullptr;
        if( !rt || !cur_world || !sw ) {
            throw std::logic_error( "Cannot bind map storage without an active world" );
        }
        storage_ = std::make_unique<const map_storage_context>( cur_world->identity(),
                   sw->dimension_prefix, cur_world->folder_path(), cur_world->has_compression_enabled() );
    }
    return *storage_;
}

void mapbuffer::clear()
{
    flush_async_writes_before_teardown();
    // Drop any pending/completed background reads first: their captured paths
    // belong to the world being torn down and must not be consumed afterward.
    prefetcher_.clear();
    std::vector<std::unique_ptr<submap>> doomed_retired;
    {
        ccb::sim::OpaqueLock lk( submaps_mutex_ );
        submaps.clear();
        saved_quad_hashes_.clear();
        doomed_retired = std::move( retired_submaps_ );
        retired_submaps_.clear();
        ++content_revision_;
    }
    doomed_retired.clear();
    // The listing cache is keyed by archive path and belongs to the old world.
    zzip_listing_cache.clear();
    preparsed_quads_.clear();
    if( active_world_adapter_ ) {
        storage_.reset();
    }
}

void mapbuffer::clear_outside_reality_bubble()
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_map() != nullptr );
    map &here = *rt->primary_map();
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    auto it = submaps.begin();
    while( it != submaps.end() ) {
        if( ccb::domains::maps::inbounds( here, it->first ) ) {
            ++it;
        } else {
            saved_quad_hashes_.erase( project_to<coords::omt>( it->first ) );
            it = submaps.erase( it );
            ++content_revision_;
        }
    }
}

bool mapbuffer::add_submap( const tripoint_abs_sm &p, std::unique_ptr<submap> &sm )
{
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    storage();
    if( submaps.count( p ) ) {
        return false;
    }

    // Vehicles store their mount origin within the submap, not its absolute
    // coordinates. Cable lookup can load this submap without map::loadn(), so
    // establish the absolute origin here before any off-bubble processing.
    ccb::sim::WorldRuntime *const rt = world();
    for( const std::unique_ptr<vehicle> &veh : sm->vehicles ) {
        veh->sm_pos = p;
        if( rt != nullptr ) {
            veh->bind_world( rt );
        }
    }
    submaps[p] = std::move( sm );
    saved_quad_hashes_.erase( project_to<coords::omt>( p ) );
    ++content_revision_;

    return true;
}

bool mapbuffer::add_submap( const tripoint_abs_sm &p, submap *sm )
{
    // Binding can fail; do not adopt the caller's raw pointer before that check.
    storage();
    // FIXME: get rid of this overload and make submap ownership semantics sane.
    std::unique_ptr<submap> temp( sm );
    bool result = add_submap( p, temp );
    if( !result ) {
        // NOLINTNEXTLINE( bugprone-unused-return-value )
        temp.release();
    }
    return result;
}

bool mapbuffer::materialize_deferred_submap_in_place(
    const tripoint_abs_sm &p, std::unique_ptr<submap> &fresh )
{
    if( !fresh ) {
        return false;
    }
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    storage();
    const auto it = submaps.find( p );
    if( it == submaps.end() || !it->second || !it->second->is_deferred_mapgen() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const rt = world();
    for( const std::unique_ptr<vehicle> &veh : fresh->vehicles ) {
        veh->sm_pos = p;
        if( rt != nullptr ) {
            veh->bind_world( rt );
        }
    }
    fresh->clear_deferred_mapgen();
    *it->second = std::move( *fresh );
    it->second->invalidate_actualize_feature_mask();
    fresh.reset();
    saved_quad_hashes_.erase( project_to<coords::omt>( p ) );
    ++content_revision_;
    return true;
}

void mapbuffer::remove_submap( const tripoint_abs_sm &addr )
{
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    auto m_target = submaps.find( addr );
    if( m_target == submaps.end() ) {
        debugmsg( "Tried to remove non-existing submap %s", addr.to_string() );
        return;
    }
    submaps.erase( m_target );
    saved_quad_hashes_.erase( project_to<coords::omt>( addr ) );
    ++content_revision_;
}

void mapbuffer::remove_submaps_batch( const std::vector<tripoint_abs_sm> &addrs,
                                      const bool defer_destroy )
{
    if( addrs.empty() ) {
        return;
    }
    std::vector<std::unique_ptr<submap>> to_destroy_now;
    std::vector<std::unique_ptr<submap>> to_defer;
    if( defer_destroy ) {
        to_defer.reserve( addrs.size() );
    } else {
        to_destroy_now.reserve( addrs.size() );
    }
    {
        ccb::sim::OpaqueLock lk( submaps_mutex_ );
        std::optional<tripoint_abs_omt> last_om_addr;
        for( const tripoint_abs_sm &addr : addrs ) {
            auto m_target = submaps.find( addr );
            if( m_target == submaps.end() ) {
                debugmsg( "Tried to remove non-existing submap %s", addr.to_string() );
                continue;
            }
            std::unique_ptr<submap> sm = std::move( m_target->second );
            submaps.erase( m_target );
            const tripoint_abs_omt om_addr = project_to<coords::omt>( addr );
            if( !last_om_addr || om_addr != *last_om_addr ) {
                saved_quad_hashes_.erase( om_addr );
                last_om_addr = om_addr;
            }
            ++content_revision_;
            if( !sm ) {
                continue;
            }
            // Vehicles must tear down synchronously on the main thread so power grids invalidate now.
            if( !defer_destroy || !sm->vehicles.empty() || sm->camp != nullptr ) {
                to_destroy_now.push_back( std::move( sm ) );
            } else {
                to_defer.push_back( std::move( sm ) );
            }
        }
    }
    to_destroy_now.clear();
    if( !to_defer.empty() ) {
        std::vector<std::unique_ptr<submap>> overflow;
        {
            constexpr std::size_t kMaxRetiredSubmaps = 16384U;
            ccb::sim::OpaqueLock lk( submaps_mutex_ );
            retired_submaps_.insert(
                retired_submaps_.end(),
                std::make_move_iterator( to_defer.begin() ),
                std::make_move_iterator( to_defer.end() ) );
            if( retired_submaps_.size() > kMaxRetiredSubmaps ) {
                overflow.reserve( retired_submaps_.size() - kMaxRetiredSubmaps );
                for( auto it = retired_submaps_.begin() + kMaxRetiredSubmaps;
                     it != retired_submaps_.end(); ++it ) {
                    overflow.push_back( std::move( *it ) );
                }
                retired_submaps_.resize( kMaxRetiredSubmaps );
            }
        }
        overflow.clear();
    }
}

std::size_t mapbuffer::drain_retired_submaps( const std::size_t max_count )
{
    std::vector<std::unique_ptr<submap>> doomed;
    {
        ccb::sim::OpaqueLock lk( submaps_mutex_ );
        if( retired_submaps_.empty() ) {
            return 0U;
        }
        if( max_count == 0U || max_count >= retired_submaps_.size() ) {
            doomed = std::move( retired_submaps_ );
            retired_submaps_.clear();
        } else {
            const std::size_t keep = retired_submaps_.size() - max_count;
            doomed.reserve( max_count );
            for( auto it = retired_submaps_.begin() + keep; it != retired_submaps_.end(); ++it ) {
                doomed.push_back( std::move( *it ) );
            }
            retired_submaps_.resize( keep );
        }
    }
    const std::size_t count = doomed.size();
    doomed.clear();
    return count;
}

uint64_t mapbuffer::content_revision() const
{
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    return content_revision_;
}

submap *mapbuffer::get_submap_if_loaded( const tripoint_abs_sm &p )
{
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    const auto iter = submaps.find( p );
    return iter == submaps.end() ? nullptr : iter->second.get();
}

bool mapbuffer::evict_unmodified_submap( const tripoint_abs_sm &p, const map &resident )
{
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    if( resident.has_loaded_submap( p ) ) {
        return false;
    }
    const auto iter = submaps.find( p );
    if( iter == submaps.end() ) {
        return false;
    }
    submaps.erase( iter );
    ++content_revision_;
    return true;
}
