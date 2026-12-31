#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <ostream>
#include <set>
#include <tuple>
#include <utility>

#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_memory_internal.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip_stack.h"

const memorized_tile mm_submap::default_tile = {};

static constexpr int MM_SIZE = ccb::internal::map_memory_split::kMmSize;

#define dbg(x) DebugLog((x),D_MMAP) << __FILE__ << ":" << __LINE__ << ": "

using ccb::internal::map_memory_split::find_mm_dir;
using ccb::internal::map_memory_split::find_region_filename;
using ccb::internal::map_memory_split::mmr_to_sm_copy;
using ccb::internal::map_memory_split::reg_coord_pair;
using ccb::internal::map_memory_split::world_compression_enabled;

mm_submap::mm_submap( bool make_valid ) : valid( make_valid ) {}

bool mm_submap::is_empty() const
{
    return tiles.empty();
}

bool mm_submap::is_valid() const
{
    return valid;
}

const memorized_tile &mm_submap::get_tile( const point_sm_ms &p ) const
{
    if( tiles.empty() ) {
        return default_tile;
    }
    return tiles[p.y() * SEEX + p.x()];
}

void mm_submap::set_tile( const point_sm_ms &p, const memorized_tile &value )
{
    if( tiles.empty() ) {
        // call 'reserve' first to force allocation of exact size
        tiles.reserve( SEEX * SEEY );
        tiles.resize( SEEX * SEEY, default_tile );
    }
    tiles[p.y() * SEEX + p.x()] = value;
    dirty = true;
    ++dirty_rev;
}

mm_region::mm_region() : submaps( nullptr ) {}

bool mm_region::is_empty() const
{
    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        // NOLINTNEXTLINE(modernize-loop-convert)
        for( size_t x  = 0; x < MM_REG_SIZE; x++ ) {
            if( !submaps[x][y]->is_empty() ) {
                return false;
            }
        }
    }
    return true;
}

const std::string &memorized_tile::get_ter_id() const
{
    return ter_id.str();
}

const std::string &memorized_tile::get_dec_id() const
{
    return dec_id;
}

void memorized_tile::set_ter_id( std::string_view id )
{
    ter_id = ter_str_id( id );
}

void memorized_tile::set_dec_id( std::string_view id )
{
    dec_id = id;
    vehicle_parts.reset();
}

const std::vector<vehicle_part_sprite> &memorized_tile::get_vehicle_parts() const
{
    static const std::vector<vehicle_part_sprite> empty;
    return vehicle_parts ? *vehicle_parts : empty;
}

void memorized_tile::set_vehicle_parts( const std::vector<vehicle_part_sprite> &parts )
{
    vehicle_parts = parts.empty() ? nullptr :
                    std::make_shared<const std::vector<vehicle_part_sprite>>( parts );
}

int memorized_tile::get_ter_rotation() const
{
    return ter_rotation;
}

void memorized_tile::set_ter_rotation( int rotation )
{
    if( rotation < std::numeric_limits<decltype( ter_rotation )>::min() ||
        rotation > std::numeric_limits<decltype( ter_rotation )>::max() ) {
        debugmsg( "map memory can't store rotation value %d", rotation );
        rotation = 0;
    }
    ter_rotation = rotation;
}

int memorized_tile::get_dec_rotation() const
{
    return dec_rotation;
}

void memorized_tile::set_dec_rotation( int rotation )
{
    if( rotation < std::numeric_limits<decltype( dec_rotation )>::min() ||
        rotation > std::numeric_limits<decltype( dec_rotation )>::max() ) {
        debugmsg( "map memory can't store rotation value %d", rotation );
        rotation = 0;
    }
    dec_rotation = rotation;
}

int memorized_tile::get_ter_subtile() const
{
    return ter_subtile;
}

void memorized_tile::set_ter_subtile( int subtile )
{
    if( subtile < std::numeric_limits<decltype( ter_subtile )>::min() ||
        subtile > std::numeric_limits<decltype( ter_subtile )>::max() ) {
        debugmsg( "map memory can't store terrain subtile value %d", subtile );
        subtile = 0;
    }
    ter_subtile = subtile;
}

int memorized_tile::get_dec_subtile() const
{
    return dec_subtile;
}

void memorized_tile::set_dec_subtile( int subtile )
{
    if( subtile < std::numeric_limits<decltype( dec_subtile )>::min() ||
        subtile > std::numeric_limits<decltype( dec_subtile )>::max() ) {
        debugmsg( "map memory can't store decoration subtile value %d", subtile );
        subtile = 0;
    }
    dec_subtile = subtile;
}

bool memorized_tile::operator==( const memorized_tile &rhs ) const
{
    return symbol == rhs.symbol &&
           ter_rotation == rhs.ter_rotation &&
           dec_rotation == rhs.dec_rotation &&
           ter_subtile == rhs.ter_subtile &&
           dec_subtile == rhs.dec_subtile &&
           ter_id == rhs.ter_id &&
           dec_id == rhs.dec_id &&
           get_vehicle_parts() == rhs.get_vehicle_parts();
}

map_memory::coord_pair::coord_pair( const tripoint_abs_ms &p )
{
    std::tie( sm, loc ) = coords::project_remain<coords::sm>( p );
}

map_memory::map_memory()
{
    clear_cache();
}

void map_memory::set_private_store( std::optional<cata_path> directory )
{
    if( !( private_store == directory ) ) {
        clear();
        private_store = std::move( directory );
    }
}

const memorized_tile &map_memory::get_tile( const tripoint_abs_ms &pos ) const
{
    const coord_pair p( pos );
    const mm_submap &sm = get_submap( p.sm );
    return sm.get_tile( p.loc );
}

bool map_memory::has_memory_in_region( const tripoint_abs_ms &p1,
                                       const tripoint_abs_ms &p2 ) const
{
    cata_assert( p1.z() == p2.z() );
    cata_assert( p1.x() <= p2.x() && p1.y() <= p2.y() );
    if( !is_valid() ) {
        return false;
    }
    const coord_pair first( p1 );
    const coord_pair last( p2 );
    for( int z = first.sm.z(); z <= last.sm.z(); ++z ) {
        for( int y = first.sm.y(); y <= last.sm.y(); ++y ) {
            for( int x = first.sm.x(); x <= last.sm.x(); ++x ) {
                if( !get_submap( tripoint_abs_sm( x, y, z ) ).is_empty() ) {
                    return true;
                }
            }
        }
    }
    return false;
}

void map_memory::set_tile_terrain( const tripoint_abs_ms &pos, std::string_view id,
                                   int subtile, int rotation )
{
    const coord_pair p( pos );
    mm_submap &sm = get_submap( p.sm );
    if( !sm.is_valid() ) {
        return;
    }
    const memorized_tile &existing = sm.get_tile( p.loc );
    if( existing.get_ter_id() == id && existing.get_ter_subtile() == subtile &&
        existing.get_ter_rotation() == rotation ) {
        return;
    }
    memorized_tile mt = existing;
    mt.set_ter_id( id );
    mt.set_ter_subtile( subtile );
    mt.set_ter_rotation( rotation );
    sm.set_tile( p.loc, mt );
}

void map_memory::set_tile_decoration( const tripoint_abs_ms &pos, std::string_view id,
                                      int subtile, int rotation,
                                      const std::vector<vehicle_part_sprite> &parts )
{
    const coord_pair p( pos );
    mm_submap &sm = get_submap( p.sm );
    if( !sm.is_valid() ) {
        return;
    }
    memorized_tile mt = sm.get_tile( p.loc );
    mt.set_dec_id( id );
    mt.set_dec_subtile( subtile );
    mt.set_dec_rotation( rotation );
    mt.set_vehicle_parts( parts );
    sm.set_tile( p.loc, mt );
}

void map_memory::set_tile_symbol( const tripoint_abs_ms &pos, char32_t symbol )
{
    const coord_pair p( pos );
    mm_submap &sm = get_submap( p.sm );
    if( !sm.is_valid() ) {
        return;
    }
    memorized_tile mt = sm.get_tile( p.loc );
    mt.symbol = symbol;
    sm.set_tile( p.loc, mt );
}

void map_memory::clear_tile_decoration( const tripoint_abs_ms &pos, std::string_view prefix )
{
    const coord_pair p( pos );
    mm_submap &sm = get_submap( p.sm );
    if( !sm.is_valid() ) {
        return;
    }
    memorized_tile mt = sm.get_tile( p.loc );
    if( string_starts_with( mt.get_dec_id(), prefix ) ) {
        mt.set_dec_id( "" );
        mt.set_dec_rotation( 0 );
        mt.set_dec_subtile( 0 );
        mt.symbol = 0;
    }
    sm.set_tile( p.loc, mt );
}

static const tripoint_abs_sm invalid_cache_pos = tripoint_abs_sm::invalid;

mm_submap *map_memory::cached_submap( const tripoint_abs_sm &sm_pos ) const
{
    if( !is_valid() || sm_pos.z() < first_cached_z ||
        sm_pos.z() >= first_cached_z + OVERMAP_LAYERS ) {
        return nullptr;
    }
    const point_rel_sm idx = ( sm_pos - cache_pos ).xy();
    const auto &level = cached[sm_pos.z() - first_cached_z];
    // The north/west padding is not a writable memorization region. Keep the
    // existing interior policy; every missing/outside query is a read-only miss.
    if( idx.x() > 0 && idx.y() > 0 && idx.x() < cache_size.x && idx.y() < cache_size.y &&
        !level.empty() ) {
        return level[idx.y() * cache_size.x + idx.x()].get();
    }
    return nullptr;
}

const mm_submap &map_memory::get_submap( const tripoint_abs_sm &sm_pos ) const
{
    const mm_submap *const sm = cached_submap( sm_pos );
    return sm ? *sm : unavailable_submap;
}

mm_submap &map_memory::get_submap( const tripoint_abs_sm &sm_pos )
{
    mm_submap *const sm = cached_submap( sm_pos );
    return sm ? *sm : unavailable_submap;
}

bool map_memory::is_valid() const
{
    return cache_pos != invalid_cache_pos;
}

void map_memory::prune_clean_regions()
{
    // Keep whole regions: allocate/load/save rely on all their submaps existing.
    // Cached shared owners pin the current view; unsaved writes pin old regions.
    std::set<tripoint> retained;
    for( const auto &entry : submaps ) {
        if( entry.second->is_dirty() || entry.second.use_count() > 1 ) {
            retained.insert( reg_coord_pair( entry.first ).reg );
        }
    }
    for( auto it = submaps.begin(); it != submaps.end(); ) {
        if( retained.count( reg_coord_pair( it->first ).reg ) == 0 ) {
            it = submaps.erase( it );
        } else {
            ++it;
        }
    }
}
void map_memory::clear()
{
    clear_cache();
    submaps.clear();
    pending_async_batches_.clear();
    dbg( D_INFO ) << "[CLEAR] Done.";
}
void map_memory::clear_cache()
{
    for( auto &level : cached ) {
        level.clear();
    }
    cache_pos = invalid_cache_pos;
    cache_size = point::zero;
}
