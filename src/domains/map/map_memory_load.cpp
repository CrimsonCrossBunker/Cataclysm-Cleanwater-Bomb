#include "domains/map/map_memory.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map.h"
#include "domains/map/map_memory_internal.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/path_info.h"
#include "domains/systems/profiling.h"
#include "domains/systems/zzip.h"
#include "domains/systems/zzip_stack.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

static constexpr int MM_SIZE = ccb::internal::map_memory_split::kMmSize;

#define dbg(x) DebugLog((x),D_MMAP) << __FILE__ << ":" << __LINE__ << ": "

using ccb::internal::map_memory_split::find_mm_dir;
using ccb::internal::map_memory_split::find_region_filename;
using ccb::internal::map_memory_split::mmr_to_sm_copy;
using ccb::internal::map_memory_split::reg_coord_pair;
using ccb::internal::map_memory_split::world_compression_enabled;

namespace
{

struct mm_region_preload_task {
    tripoint reg;
    std::shared_ptr<const std::string> pending_payload;
    std::optional<zzip_stack::resolved_entry> zzip_loc;
    std::filesystem::path uncompressed_path;
    mm_region decoded;
    std::string error;
    bool loaded = false;
};

void decode_mm_region_task( mm_region_preload_task &task,
                            const std::filesystem::path &dict_path ) noexcept
{
    try {
        if( task.pending_payload ) {
            JsonValue jsin = json_loader::from_string( *task.pending_payload );
            task.decoded.deserialize( jsin );
            task.loaded = true;
            return;
        }
        if( task.zzip_loc && task.zzip_loc->archive != nullptr ) {
            zzip::pooled_dctx dctx = zzip::checkout_dctx( dict_path );
            std::string raw;
            if( !dctx || !task.zzip_loc->archive->extract_entry_range_to_string_with_dctx(
                    task.zzip_loc->range, raw, dctx.get() ) ) {
                task.loaded = false;
                task.error = "failed to decompress memory map region";
                return;
            }
            JsonValue jsin = json_loader::from_string( std::move( raw ) );
            task.decoded.deserialize( jsin );
            task.loaded = true;
            return;
        }
        if( !task.uncompressed_path.empty() ) {
            JsonValue jsin = json_loader::from_path_uncached( task.uncompressed_path );
            task.decoded.deserialize( jsin );
            task.loaded = true;
        }
    } catch( const std::exception &err ) {
        task.loaded = false;
        task.error = err.what();
    } catch( ... ) {
        task.loaded = false;
        task.error = "unknown map_memory region decode error";
    }
}

void commit_decoded_mm_regions(
    std::map<tripoint_abs_sm, shared_ptr_fast<mm_submap>> &submaps_out,
    std::vector<mm_region_preload_task> &tasks,
    std::vector<tripoint> &fallback_empty_regs )
{
    for( mm_region_preload_task &task : tasks ) {
        if( !task.loaded ) {
            if( !task.error.empty() ) {
                debugmsg( "Failed to load memory map region (%d,%d,%d): %s",
                          task.reg.x, task.reg.y, task.reg.z, task.error );
            }
            fallback_empty_regs.push_back( task.reg );
            continue;
        }
        const tripoint_abs_sm base = mmr_to_sm_copy( task.reg );
        for( size_t y = 0; y < MM_REG_SIZE; ++y ) {
            for( size_t x = 0; x < MM_REG_SIZE; ++x ) {
                shared_ptr_fast<mm_submap> &sm = task.decoded.submaps[x][y];
                sm->mark_clean();
                submaps_out.emplace(
                    base + tripoint( static_cast<int>( x ), static_cast<int>( y ), 0 ),
                    std::move( sm ) );
            }
        }
    }
}

} // namespace

void map_memory::preload_regions_batch( const tripoint_abs_sm &sm_min,
                                        const tripoint_abs_sm &sm_max,
                                        std::shared_ptr<zzip_stack> &reader,
                                        const ccb::sim::WorldRuntime *world )
{
    if( test_mode || sm_min.x() > sm_max.x() || sm_min.y() > sm_max.y() ||
        sm_min.z() > sm_max.z() ) {
        return;
    }

    const tripoint reg_min = reg_coord_pair( sm_min ).reg;
    const tripoint reg_max = reg_coord_pair( sm_max ).reg;
    std::vector<tripoint> missing_regs;
    for( int rz = reg_min.z; rz <= reg_max.z; ++rz ) {
        for( int ry = reg_min.y; ry <= reg_max.y; ++ry ) {
            for( int rx = reg_min.x; rx <= reg_max.x; ++rx ) {
                const tripoint reg( rx, ry, rz );
                if( submaps.find( mmr_to_sm_copy( reg ) ) == submaps.end() ) {
                    missing_regs.push_back( reg );
                }
            }
        }
    }
    if( missing_regs.empty() ) {
        return;
    }

    const cata_path mm_dir = private_store ? *private_store : find_mm_dir( world );
    const std::filesystem::path mm_dir_path = mm_dir.get_unrelative_path();
    const bool compressed = !private_store && world_compression_enabled( world );
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer(
            const_cast<ccb::sim::WorldRuntime *>( world ) );
    if( writer != nullptr && compressed && writer->has_pending_path( mm_dir_path ) &&
        !writer->flush_path( mm_dir_path ) ) {
        debugmsg( "Failed flushing pending memory map archive before batch load" );
    }

    const std::filesystem::path dict_path =
        compressed ? ( PATH_INFO::world_base_save_path( world ) / "mmr.dict" ).get_unrelative_path()
        : std::filesystem::path{};
    if( compressed ) {
        if( !reader ) {
            reader = zzip_stack::load( mm_dir_path, dict_path );
        }
        if( reader ) {
            reader->preload_for_batch_read();
        }
    }

    std::vector<mm_region_preload_task> tasks;
    std::vector<tripoint> empty_regs;
    tasks.reserve( missing_regs.size() );
    empty_regs.reserve( missing_regs.size() );

    for( const tripoint &reg : missing_regs ) {
        const std::filesystem::path mm_filename =
            std::filesystem::u8path( find_region_filename( reg ) );
        if( writer != nullptr ) {
            const std::filesystem::path pending_target =
                compressed ? mm_dir_path : ( mm_dir / mm_filename ).get_unrelative_path();
            const std::filesystem::path pending_entry =
                compressed ? mm_filename : std::filesystem::path{};
            std::shared_ptr<const std::string> pending_payload;
            const auto pstatus = writer->lookup_pending(
                                     pending_target, pending_entry, pending_payload );
            if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
                empty_regs.push_back( reg );
                continue;
            }
            if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready &&
                pending_payload ) {
                tasks.push_back( mm_region_preload_task{
                    reg, std::move( pending_payload ), std::nullopt, {}, {}, {}, false } );
                continue;
            }
        }
        if( compressed ) {
            const std::optional<zzip_stack::resolved_entry> loc =
                reader ? reader->find_entry_for_batch_read( mm_filename ) : std::nullopt;
            if( !loc || loc->archive == nullptr ) {
                empty_regs.push_back( reg );
            } else {
                tasks.push_back( mm_region_preload_task{ reg, nullptr, loc, {}, {}, {}, false } );
            }
        } else if( const cata_path full_path = mm_dir / mm_filename; file_exist( full_path ) ) {
            tasks.push_back( mm_region_preload_task{
                reg, nullptr, std::nullopt, full_path.get_unrelative_path(), {}, {}, false } );
        } else {
            empty_regs.push_back( reg );
        }
    }

    if( tasks.size() == 1U ) {
        decode_mm_region_task( tasks[0], dict_path );
    } else if( tasks.size() > 1U ) {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( tasks.size() ),
        [&tasks, &dict_path]( const int idx ) {
            decode_mm_region_task( tasks[static_cast<std::size_t>( idx )], dict_path );
        } );
    }

    commit_decoded_mm_regions( submaps, tasks, empty_regs );
    for( const tripoint &reg : empty_regs ) {
        allocate_submap( mmr_to_sm_copy( reg ) );
    }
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

    const int z_lo = std::max( sm_pos.z() - fov_3d_z_range, min_z );
    const int z_hi = std::min( sm_pos.z() + fov_3d_z_range, max_z );
    if( sm_size.x() > 0 && sm_size.y() > 0 && z_lo <= z_hi ) {
        preload_regions_batch(
            tripoint_abs_sm( sm_pos.x(), sm_pos.y(), z_lo ),
            tripoint_abs_sm( sm_pos.x() + sm_size.x() - 1, sm_pos.y() + sm_size.y() - 1, z_hi ),
            reader, world );
    }

    // Build off to the side: an allocation/read failure must not publish a
    // partly populated region or retire the previous usable view.
    region_cache prepared;
    for( int z = z_lo; z <= z_hi; z++ ) {
        auto &level = prepared[z - min_z];
        level.reserve( static_cast<std::size_t>( sm_size.x() ) * sm_size.y() );
        for( int dy = 0; dy < sm_size.y(); dy++ ) {
            for( int dx = 0; dx < sm_size.x(); dx++ ) {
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
    return sm == submaps.end() ? nullptr : sm->second;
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
                std::string payload;
                if( !reader->get_file_string( mm_filename, payload ) ) {
                    return nullptr;
                }
                JsonValue jsin = json_loader::from_string( std::move( payload ) );
                loader( jsin );
            } else {
                if( !read_from_file_optional_json( mm_dir / mm_filename, loader ) ) {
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

void map_memory::load( const tripoint_abs_ms &pos, const ccb::sim::WorldRuntime *world )
{
    CATA_PROFILE_SCOPE_NAMED( "map_memory.load" );
    std::shared_ptr<zzip_stack> reader;
    const coord_pair p( pos );
    const tripoint_abs_sm start = p.sm - tripoint_rel_sm( MM_SIZE / 2, MM_SIZE / 2, 0 );
    dbg( D_INFO ) << "[LOAD] Loading memory map around " << p.sm << ". Loading submaps within " << start
                  << "->" << start + tripoint( MM_SIZE, MM_SIZE, 0 );
    clear_cache();
    preload_regions_batch( start, start + tripoint_rel_sm( MM_SIZE - 1, MM_SIZE - 1, 0 ),
                           reader, world );
    for( int dy = 0; dy < MM_SIZE; dy++ ) {
        for( int dx = 0; dx < MM_SIZE; dx++ ) {
            fetch_submap( start + tripoint_rel_sm( dx, dy, 0 ), reader, world );
        }
    }
    dbg( D_INFO ) << "[LOAD] Done.";
}
