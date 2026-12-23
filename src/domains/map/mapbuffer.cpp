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

#define dbg(x) DebugLog((x),D_MAP) << __FILE__ << ":" << __LINE__ << ": "

static std::string quad_file_name( const tripoint_abs_omt &om_addr )
{
    return string_format( "%d.%d.%d.map", om_addr.x(), om_addr.y(), om_addr.z() );
}

cata_path mapbuffer::find_dirname( const tripoint_abs_omt &om_addr )
{
    const tripoint_abs_seg segment_addr = project_to<coords::seg>( om_addr );
    std::string segment = string_format( "%d.%d.%d",
                                         segment_addr.x(),
                                         segment_addr.y(), segment_addr.z() );
    return storage().directory() / "maps" / segment;
}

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

submap *mapbuffer::lookup_submap( const tripoint_abs_sm &p )
{
    return lookup_submap( p, true );
}

const submap *mapbuffer::lookup_saved_submap( const tripoint_abs_sm &p )
{
    return lookup_submap( p, false );
}

submap *mapbuffer::lookup_submap( const tripoint_abs_sm &p, bool restore_uniform )
{
    storage();
    dbg( D_INFO ) << "mapbuffer::lookup_submap( x[" << p.x() << "], y[" << p.y() << "], z["
                  << p.z() << "])";

    const auto iter = submaps.find( p );
    if( iter == submaps.end() ) {
        try {
            return unserialize_submaps( p, restore_uniform );
        } catch( const std::exception &err ) {
            debugmsg( "Failed to load submap %s: %s", p.to_string(), err.what() );
        }
        return nullptr;
    }

    return iter->second.get();
}

bool mapbuffer::submap_exists( const tripoint_abs_sm &p )
{
    storage();
    // Could so with a second check against a std::unordered_set<tripoint_abs_sm> of already checked existing but not loaded submaps before resorting to unserializing?
    const auto iter = submaps.find( p );
    if( iter == submaps.end() ) {
        try {
            return unserialize_submaps( p );
        } catch( const std::exception &err ) {
            debugmsg( "Failed to load submap %s: %s", p.to_string(), err.what() );
        }
        return false;
    }

    return true;
}

mapbuffer::pending_submap_check mapbuffer::check_pending_async_submap_exists(
    const cata_path &dirname, const std::string &file_name,
    const bool compressed, bool &bypass_listing_cache )
{
    ccb::domains::savegame::async_save_writer *const writer = find_async_writer();
    if( writer == nullptr ) {
        return pending_submap_check::not_pending;
    }
    cata_path zzip_name = dirname;
    zzip_name += zzip_suffix;
    const std::filesystem::path target_path =
        compressed ? zzip_name.get_unrelative_path()
        : ( dirname / file_name ).get_unrelative_path();
    const std::filesystem::path entry_path =
        compressed ? std::filesystem::u8path( file_name ) : std::filesystem::path();
    std::shared_ptr<const std::string> pending_payload;
    const ccb::domains::savegame::pending_lookup_status pstatus =
        writer->lookup_pending( target_path, entry_path, pending_payload );
    if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ) {
        return pending_submap_check::exists;
    }
    if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
        return pending_submap_check::missing;
    }
    if( compressed && writer->has_pending_path( target_path ) ) {
#if defined(_WIN32)
        if( !writer->flush_path( target_path ) ) {
            debugmsg( "Failed to flush pending archive %s before submap existence check",
                      target_path.generic_u8string() );
        }
        zzip_listing_cache.erase( target_path.generic_u8string() );
#else
        // Atomic copy-on-write rename keeps on-disk archive immutable for
        // entries that are not pending; bypass listing cache so pre-rename
        // listings are never retained across the pending batch.
        bypass_listing_cache = true;
#endif
    }
    return pending_submap_check::not_pending;
}

bool mapbuffer::submap_exists_approx( const tripoint_abs_sm &p )
{
    storage();
    if( submaps.find( p ) != submaps.end() ) {
        return true;
    }
    try {
        const tripoint_abs_omt om_addr = project_to<coords::omt>( p );
        const cata_path dirname = find_dirname( om_addr );
        const std::string file_name = quad_file_name( om_addr );
        const bool compressed = storage().compressed();
        bool bypass_listing_cache = false;
        const pending_submap_check pcheck = check_pending_async_submap_exists(
                                                dirname, file_name, compressed, bypass_listing_cache );
        if( pcheck != pending_submap_check::not_pending ) {
            return pcheck == pending_submap_check::exists;
        }
        if( !compressed ) {
            return file_exist( dirname / file_name );
        }
        cata_path zzip_name = dirname;
        zzip_name += zzip_suffix;
        if( bypass_listing_cache ) {
            if( !file_exist( zzip_name ) ) {
                return false;
            }
            std::optional<zzip> z = zzip::load_readonly_unshared( zzip_name.get_unrelative_path() );
            if( !z ) {
                if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
                    ( void )writer->flush_path( zzip_name.get_unrelative_path() );
                }
                z = zzip::load( zzip_name.get_unrelative_path(),
                                storage().dictionary().get_unrelative_path() );
            }
            return z && z->has_file( std::filesystem::u8path( file_name ) );
        }
        // Route through the cached entry listing instead of a fresh zzip::load + has_file
        // on every call: shares one code path with unserialize_submaps.
        const std::unordered_set<std::string> *listing = zzip_listing( zzip_name );
        return listing && listing->find( file_name ) != listing->end();
    } catch( const std::exception &err ) {
        debugmsg( "Failed to load submap %s: %s", p.to_string(), err.what() );
    }
    return false;
}

void mapbuffer::prefetch_quad( const tripoint_abs_omt &om_addr, int priority )
{
    // Bind on the owner thread, then hand a self-contained request to the worker.
    // Explicitly owned buffers never resolve paths through the active world.
    storage();
    // An OMT ".map" file holds the 2x2 submap quad for a single z-level.
    const tripoint_abs_sm sm_base = project_to<coords::sm>( om_addr );
    bool any_missing = false;
    for( int dx = 0; dx <= 1 && !any_missing; dx++ ) {
        for( int dy = 0; dy <= 1 && !any_missing; dy++ ) {
            if( submaps.find( sm_base + point( dx, dy ) ) == submaps.end() ) {
                any_missing = true;
            }
        }
    }
    if( !any_missing ) {
        return;
    }

    const cata_path dirname = find_dirname( om_addr );
    const std::string file_name = quad_file_name( om_addr );

    submap_prefetcher::request_t req;
    req.om = om_addr;
    req.entry_name = std::filesystem::u8path( file_name );

    if( storage().compressed() ) {
        cata_path zzip_name = dirname;
        zzip_name += zzip_suffix;
        req.compressed = true;
        req.zzip_path = zzip_name.get_unrelative_path();
        req.dict_path = storage().dictionary().get_unrelative_path();
    } else {
        req.compressed = false;
        req.quad_path = ( dirname / file_name ).get_unrelative_path();
    }

    prefetcher_.request( req, priority );
}

void mapbuffer::prefetch_evict_beyond( const tripoint_abs_omt &center, int max_dist )
{
    prefetcher_.evict_beyond( center, max_dist );
}

submap_prefetcher::status mapbuffer::prefetch_status() const
{
    return prefetcher_.inspect();
}

const std::unordered_set<std::string> *mapbuffer::zzip_listing( const cata_path &zzip_path )
{
    const std::string key = zzip_path.get_unrelative_path().generic_u8string();
    const auto it = zzip_listing_cache.find( key );
    if( it != zzip_listing_cache.end() ) {
        return &it->second;
    }
    if( !file_exist( zzip_path ) ) {
        // Re-probing every missing submap would otherwise stat the same
        // nonexistent archive for each layer and each tile in the quad.
        return &zzip_listing_cache.try_emplace( key ).first->second;
    }
    std::optional<zzip> z = zzip::load_readonly_unshared( zzip_path.get_unrelative_path() );
    if( !z ) {
        if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
            ( void )writer->flush_path( zzip_path.get_unrelative_path() );
        }
        z = zzip::load( zzip_path.get_unrelative_path(),
                        storage().dictionary().get_unrelative_path() );
    }
    if( !z ) {
        return nullptr;
    }
    // Snapshot the entry names, then drop the zzip handle (mmap) immediately: we
    // must not hold it across a save that rewrites this archive.
    std::unordered_set<std::string> listing;
    for( const std::filesystem::path &entry : z->get_entries() ) {
        listing.insert( entry.generic_u8string() );
    }
    return &zzip_listing_cache.emplace( key, std::move( listing ) ).first->second;
}

bool mapbuffer::try_read_submap_quad( const tripoint_abs_omt &om_addr )
{
    const cata_path dirname = find_dirname( om_addr );
    const std::string file_name = quad_file_name( om_addr );
    const std::filesystem::path file_name_path = std::filesystem::u8path( file_name );
    const cata_path quad_path = dirname / file_name;
    const bool compressed = storage().compressed();
    cata_path zzip_name = dirname;
    zzip_name += zzip_suffix;
    const std::filesystem::path target_path =
        compressed ? zzip_name.get_unrelative_path() : quad_path.get_unrelative_path();
    const std::filesystem::path entry_path =
        compressed ? file_name_path : std::filesystem::path();
    bool bypass_listing_cache = false;
    if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
        std::shared_ptr<const std::string> pending_payload;
        const ccb::domains::savegame::pending_lookup_status pstatus =
            writer->lookup_pending( target_path, entry_path, pending_payload );
        if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
            ( void )prefetcher_.take( om_addr );
            return false;
        }
        if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ) {
            ( void )prefetcher_.take( om_addr );
            try {
                JsonValue jsin = json_loader::from_string( *pending_payload );
                deserialize( jsin );
                return true;
            } catch( std::exception &err ) {
                debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                          target_path.generic_u8string() + ":" + file_name, err.what() );
                return false;
            }
        }
        if( compressed && writer->has_pending_path( target_path ) ) {
#if defined(_WIN32)
            if( !writer->flush_path( target_path ) ) {
                debugmsg( "Failed to flush pending archive %s before loading submap %s",
                          target_path.generic_u8string(), file_name );
                return false;
            }
            zzip_listing_cache.erase( target_path.generic_u8string() );
#else
            bypass_listing_cache = true;
#endif
        }
    }

    // Fast path: the background prefetcher may have already read+decompressed
    // this quad's bytes off the main thread. Parsing (deserialize) still happens
    // here on the main thread, because it builds submap/string_id state that is
    // not safe to touch from the worker.
    if( auto prefetched = prefetcher_.take( om_addr ) ) {
        try {
            JsonValue jsin = json_from_owned_buffer( std::move( prefetched->bytes ) );
            deserialize( jsin );
            return true;
        } catch( std::exception &err ) {
            // Fall through to the normal synchronous load on any parse failure.
            debugmsg( _( "Failed to parse prefetched submap %1$s: %2$s" ),
                      om_addr.to_string(), err.what() );
        }
    }

    if( !compressed ) {
        return read_from_file_optional_json( quad_path, [this]( const JsonValue & jsin ) {
            deserialize( jsin );
        } );
    }

    if( bypass_listing_cache ) {
        if( !file_exist( zzip_name ) ) {
            return false;
        }
    } else {
        const std::unordered_set<std::string> *listing = zzip_listing( zzip_name );
        if( !listing || listing->find( file_name ) == listing->end() ) {
            return false;
        }
    }

    std::optional<zzip> z = zzip::load_readonly( zzip_name.get_unrelative_path(),
                            storage().dictionary().get_unrelative_path() );
    if( !z ) {
        if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
            ( void )writer->flush_path( zzip_name.get_unrelative_path() );
        }
        z = zzip::load( zzip_name.get_unrelative_path(),
                        storage().dictionary().get_unrelative_path() );
    }
    if( !z ) {
        debugmsg( _fmt( "Failed to load submaps from {0}, could not open zzip.", zzip_name ) );
        return false;
    }
    if( !z->has_file( file_name_path ) ) {
        return false;
    }
    std::vector<std::byte> contents = z->get_file( file_name_path );
    std::string_view string_contents{ reinterpret_cast<char *>( contents.data() ), contents.size() };
    JsonValue jsin = json_loader::from_string( std::string( string_contents ) );
    try {
        deserialize( jsin );
    } catch( std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), zzip_name.generic_u8string() + ":" + file_name,
                  err.what() );
        return false;
    }
    return true;
}

void mapbuffer::restore_missing_uniform_submaps( const tripoint_abs_omt &om_addr )
{
    const std::optional<ter_str_id> terrain = uniform_terrain_( om_addr )->get_uniform_terrain();
    if( !terrain ) {
        return;
    }
    for( int x = 0; x <= 1; ++x ) {
        for( int y = 0; y <= 1; ++y ) {
            const tripoint_abs_sm missing = project_to<coords::sm>( om_addr ) + point_rel_sm( x, y );
            if( submaps.count( missing ) == 0 ) {
                // This quad was just read. Probing disk again here would
                // recursively reload the same partial quad.
                add_uniform_submap( missing, *terrain );
            }
        }
    }
}

// We're reading in way too many entities here to mess around with creating sub-objects and
// seeking around in them, so we're using the json streaming API.
submap *mapbuffer::unserialize_submaps( const tripoint_abs_sm &p, bool restore_uniform )
{
    CATA_PROFILE_SCOPE();
    // Map the tripoint to the submap quad that stores it.
    const tripoint_abs_omt om_addr = project_to<coords::omt>( p );
    if( !try_read_submap_quad( om_addr ) ) {
        return nullptr;
    }

    // fill in uniform submaps that were not serialized. Note that failure as a result of it
    // not being uniform is OK and results in any missing uniform submaps being generated.
    if( restore_uniform && uniform_terrain_ ) {
        restore_missing_uniform_submaps( om_addr );
    }
    if( submaps.count( p ) == 0 ) {
        if( restore_uniform ) {
            const cata_path quad_path = find_dirname( om_addr ) / quad_file_name( om_addr );
            debugmsg( "file %s did not contain the expected submap %s",
                      quad_path.generic_u8string(), p.to_string() );
        }
        return nullptr;
    }

    return submaps[ p ].get();
}

// Optimized mapgen function that only works properly for very simple overmap types
// Does not create or require a temporary map and does its own saving.
// Note that it assumes the map doesn't exist: it's an error to call this when it does.
bool mapbuffer::generate_uniform( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    if( submap_exists( p ) ) {
        return false;
    }

    return add_uniform_submap( p, ter );
}

bool mapbuffer::add_uniform_submap( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    std::unique_ptr<submap> sm = std::make_unique<submap>();
    sm->set_all_ter( ter, true );
    sm->last_touched = calendar::now( world() );
    return add_submap( p, sm );
}

bool mapbuffer::generate_uniform_omt( const tripoint_abs_sm &p, const oter_id &terrain_type )
{
    dbg( D_INFO ) << "generate_uniform p: " << p
                  << "  terrain_type: " << terrain_type.id().str();

    const std::optional<ter_str_id> ter = terrain_type->get_uniform_terrain();

    if( !ter ) {
        return false;
    }

    bool ret = true;
    for( int xd = 0; xd <= 1; xd++ ) {
        for( int yd = 0; yd <= 1; yd++ ) {
            ret &= generate_uniform( p + point_rel_sm( xd, yd ), *ter );
        }
    }
    return ret;
}

void mapbuffer::deserialize( const JsonArray &ja )
{
    for( JsonObject submap_json : ja ) {
        JsonArray coordinates = submap_json.get_array( "coordinates" );
        const tripoint_abs_sm submap_coordinates{
            coordinates.next_int(), coordinates.next_int(), coordinates.next_int()
        };
        // A renderer read may have loaded the serialized members of this quad
        // before the simulation asks to reconstruct one of its uniform submaps.
        if( submaps.count( submap_coordinates ) != 0 ) {
            submap_json.allow_omitted_members();
            continue;
        }
        submap_json.bind_world( world() );
        std::unique_ptr<submap> sm = std::make_unique<submap>();
        int version = 0;
        // We have to read version first because the iteration order of json members is undefined.
        if( submap_json.has_int( "version" ) ) {
            version = submap_json.get_int( "version" );
        }
        for( JsonMember submap_member : submap_json ) {
            std::string submap_member_name = submap_member.name();
            if( submap_member_name != "coordinates" ) {
                sm->load( submap_member, submap_member_name, version );
            }
        }

        if( !add_submap( submap_coordinates, sm ) ) {
            debugmsg( "submap %s was already loaded", submap_coordinates.to_string() );
        }
    }
}
