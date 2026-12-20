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

static constexpr int MM_SIZE = MAPSIZE * 2;

#define dbg(x) DebugLog((x),D_MMAP) << __FILE__ << ":" << __LINE__ << ": "

// Moved from coordinate_conversions.h to the only file using it.
static tripoint_abs_sm mmr_to_sm_copy( const tripoint &p )
{
    return tripoint_abs_sm( p.x * MM_REG_SIZE, p.y * MM_REG_SIZE, p.z );
}

static cata_path find_mm_dir( const ccb::sim::WorldRuntime *world )
{
    return PATH_INFO::current_dimension_player_save_path( world ) + ".mm1";
}

static std::string find_region_filename( const tripoint &p )
{
    return string_format( "%d.%d.%d.mmr", p.x, p.y, p.z );
}

static bool region_is_dirty( const mm_region &reg )
{
    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
            if( reg.submaps[x][y] && reg.submaps[x][y]->is_dirty() ) {
                return true;
            }
        }
    }
    return false;
}

static bool world_compression_enabled( const ccb::sim::WorldRuntime *world )
{
    const WORLD *cur = world != nullptr ? world->current_world() : nullptr;
    return cur != nullptr && cur->has_compression_enabled();
}


namespace
{
/**
 * Helper class for converting global sm coord into
 * global mm_region coord + sm coord within the region.
 */
struct reg_coord_pair {
    tripoint reg;
    point_abs_sm sm_loc;

    explicit reg_coord_pair( const tripoint_abs_sm &p ) : sm_loc( p.xy() ) {
        reg = tripoint( sm_to_mmr_remain( sm_loc.x(), sm_loc.y() ), p.z() );
    }
};
} // namespace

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

bool map_memory::prepare_region( const tripoint_abs_ms &p1, const tripoint_abs_ms &p2,
                                 const ccb::sim::WorldRuntime *world )
{
    cata_assert( p1.z() == p2.z() );
    cata_assert( p1.x() <= p2.x() && p1.y() <= p2.y() );

    tripoint_abs_sm sm_p1 = coord_pair( p1 ).sm + point::north_west;
    tripoint_abs_sm sm_p2 = coord_pair( p2 ).sm + point::south_east;

    tripoint_abs_sm sm_pos = sm_p1;
    point_rel_sm sm_size = sm_p2.xy() - sm_p1.xy();

    const map *const primary = world != nullptr ? world->primary_map() : nullptr;
    const int min_z = primary != nullptr ? primary->min_z() : -OVERMAP_DEPTH;
    const int max_z = primary != nullptr ? primary->max_z() : OVERMAP_HEIGHT;

    if( sm_pos.z() == cache_pos.z() && first_cached_z == min_z ) {
        inclusive_rectangle<point_abs_sm> rect(
            point_abs_sm( cache_pos.xy() ),
            point_abs_sm( cache_pos.xy() + cache_size ) );
        const std::int64_t cached_area = static_cast<std::int64_t>( cache_size.x ) * cache_size.y;
        const std::int64_t needed_area = static_cast<std::int64_t>( sm_size.x() ) * sm_size.y();
        if( rect.contains( sm_p1.xy() ) && rect.contains( sm_p2.xy() ) &&
            cached_area <= 8 * needed_area ) {
            return false;
        }
    }

    CATA_PROFILE_SCOPE_NAMED( "map_memory.prepare_region" );
    // Share the lazy archive index only within this preparation. A save may
    // rewrite its mapped files after this call returns.
    std::shared_ptr<zzip_stack> reader;

    dbg( D_INFO ) << "Preparing memory map for area: pos: " << sm_pos << " size: " << sm_size;

    // Build off to the side: an allocation/read failure must not publish a
    // partly populated region or retire the previous usable view.
    region_cache prepared;
    // Loop through each z-level in vision range
    for( int z = std::max( sm_pos.z() - fov_3d_z_range, min_z );
         z <= std::min( sm_pos.z() + fov_3d_z_range, max_z ); z++ ) {
        auto &level = prepared[z - min_z];
        level.reserve( static_cast<std::size_t>( sm_size.x() ) * sm_size.y() );
        for( int dy = 0; dy < sm_size.y(); dy++ ) {
            for( int dx = 0; dx < sm_size.x(); dx++ ) {
                // Store submap pointer in cache, categorized by z-level
                const tripoint_abs_sm smpos( sm_pos.x() + dx, sm_pos.y() + dy, z );
                level.push_back( fetch_submap( smpos, reader, world ) );
            }
        }
    }
    cached = std::move( prepared );
    first_cached_z = min_z;
    cache_pos = sm_pos;
    cache_size = sm_size.raw();
    prune_clean_regions();
    return true;
}

shared_ptr_fast<mm_submap> map_memory::fetch_submap( const tripoint_abs_sm &sm_pos,
        std::shared_ptr<zzip_stack> &reader, const ccb::sim::WorldRuntime *world )
{
    shared_ptr_fast<mm_submap> sm = find_submap( sm_pos );
    if( sm ) {
        return sm;
    }
    sm = load_submap( sm_pos, reader, world );
    if( sm ) {
        return sm;
    }
    return allocate_submap( sm_pos );
}

shared_ptr_fast<mm_submap> map_memory::allocate_submap( const tripoint_abs_sm &sm_pos )
{
    // Since all save/load operations are done on regions of submaps,
    // we need to allocate the whole region at once.
    shared_ptr_fast<mm_submap> ret;
    tripoint reg = reg_coord_pair( sm_pos ).reg;

    dbg( D_INFO ) << "Allocated mm_region " << reg << " [" << mmr_to_sm_copy( reg ) << "]";

    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
            const tripoint_abs_sm pos( mmr_to_sm_copy( reg ) + tripoint( x, y, 0 ) );
            shared_ptr_fast<mm_submap> sm = make_shared_fast<mm_submap>();
            if( pos == sm_pos ) {
                ret = sm;
            }
            submaps.insert( std::make_pair( pos, sm ) );
        }
    }

    return ret;
}

shared_ptr_fast<mm_submap> map_memory::find_submap( const tripoint_abs_sm &sm_pos )
{
    auto sm = submaps.find( sm_pos );
    if( sm == submaps.end() ) {
        return nullptr;
    } else {
        return sm->second;
    }
}

shared_ptr_fast<mm_submap> map_memory::load_submap( const tripoint_abs_sm &sm_pos,
        std::shared_ptr<zzip_stack> &reader, const ccb::sim::WorldRuntime *world )
{
    if( test_mode ) {
        return nullptr;
    }

    CATA_PROFILE_SCOPE_NAMED( "map_memory.load_region" );
    const reg_coord_pair p( sm_pos );
    const cata_path mm_dir = private_store ? *private_store : find_mm_dir( world );
    std::filesystem::path mm_filename = std::filesystem::u8path( find_region_filename( p.reg ) );

    mm_region mmr;
    const auto loader = [&mmr]( const JsonValue & jsin ) {
        mmr.deserialize( jsin );
    };

    try {
        const bool compressed = !private_store && world_compression_enabled( world );
        ccb::domains::savegame::async_save_writer *const writer =
            ccb::domains::savegame::find_async_save_writer(
                const_cast<ccb::sim::WorldRuntime *>( world ) );
        bool loaded_from_pending = false;
        if( writer != nullptr ) {
            const std::filesystem::path pending_target =
                compressed ? mm_dir.get_unrelative_path()
                : ( mm_dir / mm_filename ).get_unrelative_path();
            const std::filesystem::path pending_entry =
                compressed ? mm_filename : std::filesystem::path{};
            std::shared_ptr<const std::string> pending_payload;
            const ccb::domains::savegame::pending_lookup_status pstatus =
                writer->lookup_pending( pending_target, pending_entry, pending_payload );
            if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready &&
                pending_payload ) {
                JsonValue jsin = json_loader::from_string( *pending_payload );
                loader( jsin );
                loaded_from_pending = true;
            } else if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
                return nullptr;
            } else if( compressed && writer->has_pending_path( pending_target ) ) {
                if( !writer->flush_path( pending_target ) ) {
                    debugmsg( "Failed flushing pending memory map archive before reading region (%d,%d,%d)",
                              p.reg.x, p.reg.y, p.reg.z );
                }
            }
        }

        if( !loaded_from_pending ) {
            if( compressed ) {
                if( !reader ) {
                    reader = zzip_stack::load( mm_dir.get_unrelative_path(),
                                               ( PATH_INFO::world_base_save_path( world ) / "mmr.dict" ).get_unrelative_path() );
                }
                if( !reader ) {
                    return nullptr;
                }
                if( !read_from_zzip_optional( reader, mm_filename, [&]( std::string_view sv ) {
                    JsonValue jsin = json_loader::from_string( std::string( sv ) );
                    loader( jsin );
                } ) ) {
                    return nullptr;
                }
            } else {
                if( !read_from_file_optional_json( mm_dir / mm_filename, loader ) ) {
                    // Region not found
                    return nullptr;
                }
            }
        }

    } catch( const std::exception &err ) {
        debugmsg( "Failed to load memory map region (%d,%d,%d): %s",
                  p.reg.x, p.reg.y, p.reg.z, err.what() );
        return nullptr;
    }

    dbg( D_INFO ) << "Loaded mm_region " << p.reg << " [" << mmr_to_sm_copy( p.reg ) << "]";

    shared_ptr_fast<mm_submap> ret;

    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
            const tripoint_abs_sm pos( mmr_to_sm_copy( p.reg ) + tripoint( x, y, 0 ) );
            shared_ptr_fast<mm_submap> &sm = mmr.submaps[x][y];
            sm->mark_clean();
            if( pos == sm_pos ) {
                ret = sm;
            }
            submaps.emplace( pos, sm );
        }
    }

    return ret;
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

void map_memory::load( const tripoint_abs_ms &pos, const ccb::sim::WorldRuntime *world )
{
    CATA_PROFILE_SCOPE_NAMED( "map_memory.load" );
    std::shared_ptr<zzip_stack> reader;
    const coord_pair p( pos );
    const tripoint_abs_sm start = p.sm - tripoint_rel_sm( MM_SIZE / 2, MM_SIZE / 2, 0 );
    dbg( D_INFO ) << "[LOAD] Loading memory map around " << p.sm << ". Loading submaps within " << start
                  << "->" << start + tripoint( MM_SIZE, MM_SIZE, 0 );
    clear_cache();
    for( int dy = 0; dy < MM_SIZE; dy++ ) {
        for( int dx = 0; dx < MM_SIZE; dx++ ) {
            fetch_submap( start + tripoint_rel_sm( dx, dy, 0 ), reader, world );
        }
    }
    dbg( D_INFO ) << "[LOAD] Done.";
}

bool map_memory::save( const tripoint_abs_ms &pos, const ccb::sim::WorldRuntime *world )
{
    const tripoint_abs_sm sm_center = coord_pair( pos ).sm;
    const cata_path dirname = private_store ? *private_store : find_mm_dir( world );
    if( !assure_dir_exist( dirname ) ) {
        return false;
    }
    const bool compressed = !private_store && world_compression_enabled( world );

    clear_cache();

    dbg( D_INFO ) << "N submaps before save: " << submaps.size();

    // Since mm_submaps are always allocated in regions,
    // we are certain that each region will be filled.
    std::map<tripoint, mm_region> regions;
    for( auto &it : submaps ) {
        const reg_coord_pair p( it.first );
        regions[p.reg].submaps[p.sm_loc.x()][p.sm_loc.y()] = it.second;
    }
    submaps.clear();

    constexpr point MM_HSIZE_P = point( MM_SIZE / 2, MM_SIZE / 2 );
    rectangle<point_abs_sm> rect_keep( sm_center.xy() - MM_HSIZE_P, sm_center.xy() + MM_HSIZE_P );

    dbg( D_INFO ) << "[SAVE] Saving memory map around " << sm_center << ". Keeping submaps within " <<
                  rect_keep.p_min << "->" << rect_keep.p_max;

    bool result = true;
    ccb::domains::savegame::ISaveWriterPort *const async_sink =
        ccb::domains::savegame::active_async_file_sink();
    const std::filesystem::path mmr_dict =
        ( PATH_INFO::world_base_save_path( world ) / "mmr.dict" ).get_unrelative_path();

    std::shared_ptr<zzip_stack> z;
    std::vector<ccb::domains::savegame::zzip_entry_op> async_stack_ops;
    std::vector<tripoint> async_stack_reg_coords;
    if( compressed && async_sink == nullptr ) {
        if( ccb::domains::savegame::async_save_writer *const existing =
                ccb::domains::savegame::find_async_save_writer(
                    const_cast<ccb::sim::WorldRuntime *>( world ) ) ) {
            if( !existing->flush_path( dirname.get_unrelative_path() ) ) {
                result = false;
            }
        }
        z = zzip_stack::load( dirname.get_unrelative_path(), mmr_dict );
    }
    for( auto &it : regions ) {
        const tripoint &regp = it.first;
        mm_region &reg = it.second;
        bool written = true;
        if( !reg.is_empty() && region_is_dirty( reg ) ) {
            const std::filesystem::path mm_filename = std::filesystem::u8path( find_region_filename( regp ) );
            auto mm_payload = std::make_shared<std::string>();
            mm_payload->reserve( 8192U );
            {
                JsonOut jsout( *mm_payload, false );
                reg.serialize( jsout );
            }

            if( compressed ) {
                if( async_sink != nullptr ) {
                    async_stack_ops.push_back( { mm_filename, std::move( mm_payload ), false, false } );
                    async_stack_reg_coords.push_back( regp );
                    written = true;
                } else {
                    written = z && z->add_file( mm_filename, *mm_payload );
                }
            } else if( async_sink != nullptr ) {
                written = async_sink->enqueue_file_write(
                              ( dirname / mm_filename ).get_unrelative_path(),
                              std::move( mm_payload ), true );
            } else {
                const cata_path path = dirname / mm_filename;
                const std::string descr = string_format(
                                              _( "memory map region for (%d,%d,%d)" ),
                                              regp.x, regp.y, regp.z
                                          );
                const auto writer = [&]( std::ostream & fout ) -> void {
                    fout.write( mm_payload->data(), static_cast<std::streamsize>( mm_payload->size() ) );
                };

                written = write_to_file( path, writer, descr.c_str() );
            }
            result = written && result;
        }
        if( compressed && async_sink != nullptr ) {
            // Defer keep/drop & mark_clean until the single zzip_stack batch enqueue result is known.
            continue;
        }
        const tripoint_abs_sm regp_sm( mmr_to_sm_copy( regp ) );
        const half_open_rectangle<point_abs_sm> rect_reg(
            regp_sm.xy(),
            regp_sm.xy() + point( MM_REG_SIZE, MM_REG_SIZE ) );

        // Preserve distant regions too if the write failed, so save can retry.
        if( !written || rect_reg.overlaps( rect_keep ) ) {
            dbg( D_INFO ) << "Keeping mm_region " << regp << " [" << regp_sm << "]";
            // Put submaps back
            for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
                for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
                    const tripoint_abs_sm p = regp_sm + tripoint( x, y, 0 );
                    shared_ptr_fast<mm_submap> &sm = reg.submaps[x][y];
                    if( written ) {
                        sm->mark_clean();
                    }
                    submaps.insert( std::make_pair( p, sm ) );
                }
            }
        } else {
            dbg( D_INFO ) << "Dropping mm_region " << regp << " [" << regp_sm << "]";
        }
    }
    if( compressed && async_sink != nullptr ) {
        bool batch_queued = true;
        if( !async_stack_ops.empty() ) {
            batch_queued = async_sink->enqueue_zzip_stack_batch(
                               dirname.get_unrelative_path(), mmr_dict,
                               std::move( async_stack_ops ), 3.0 );
            result = batch_queued && result;
        }
        for( auto &it : regions ) {
            const tripoint &regp = it.first;
            mm_region &reg = it.second;
            const bool dirty_region = !reg.is_empty() && region_is_dirty( reg );
            const bool written = !dirty_region || batch_queued;
            const tripoint_abs_sm regp_sm( mmr_to_sm_copy( regp ) );
            const half_open_rectangle<point_abs_sm> rect_reg(
                regp_sm.xy(),
                regp_sm.xy() + point( MM_REG_SIZE, MM_REG_SIZE ) );
            if( !written || rect_reg.overlaps( rect_keep ) ) {
                for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
                    for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
                        const tripoint_abs_sm p = regp_sm + tripoint( x, y, 0 );
                        shared_ptr_fast<mm_submap> &sm = reg.submaps[x][y];
                        if( written ) {
                            sm->mark_clean();
                        }
                        submaps.insert( std::make_pair( p, sm ) );
                    }
                }
            }
        }
    }
    if( z ) {
        z->compact( 3.0 );
    }

    dbg( D_INFO ) << "[SAVE] Done.";
    dbg( D_INFO ) << "N submaps after save: " << submaps.size();

    return result;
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
