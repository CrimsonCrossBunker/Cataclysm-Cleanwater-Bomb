#include "domains/worldgen/overmap_internal.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/savegame/savegame_overmap_internal.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/zzip.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace
{

bool overmap_open_compression_enabled( const ccb::sim::WorldRuntime *const rt )
{
    const WORLD *const cur_world = rt != nullptr ? rt->current_world() : nullptr;
    return cur_world != nullptr && cur_world->has_compression_enabled();
}

void mark_loaded_view_clean_state(
    const overmap &om,
    const ccb::domains::savegame::async_save_writer *const writer,
    const cata_path &plr_path )
{
    overmap_save_cache &cache = om.save_cache();
    if( cache.loaded_view_had_migrations || cache.last_loaded_view_version != savegame_version ) {
        return;
    }
    cache.clean_loaded_view_on_disk = true;
    cache.last_saved_view_path = plr_path.get_unrelative_path();
    cache.last_saved_view_failed_ops = writer != nullptr ? writer->inspect().failed_ops : 0U;
}

void mark_loaded_overmap_clean_state(
    const overmap &om,
    const ccb::domains::savegame::async_save_writer *const writer,
    const cata_path &loaded_ter_path )
{
    overmap_save_cache &cache = om.save_cache();
    if( cache.loaded_had_migrations || cache.last_loaded_save_version != savegame_version ) {
        return;
    }
    cache.clean_loaded_ter_on_disk = true;
    cache.clean_loaded_horde_version = om.hordes.mutation_version();
    cache.last_saved_ter_path = loaded_ter_path.get_unrelative_path();
    cache.last_saved_ter_failed_ops = writer != nullptr ? writer->inspect().failed_ops : 0U;
    std::uint64_t dyn_hash = 0;
    std::size_t dyn_size = 0;
    om.compute_dynamic_digest( dyn_hash, dyn_size );
    cache.has_saved_dynamic_hash = true;
    cache.last_saved_dynamic_hash = dyn_hash;
    cache.last_saved_dynamic_size = dyn_size;
    cache.last_saved_static_version = cache.static_sections_version;
}

enum class overmap_load_source {
    missing,
    from_disk,
    from_pending,
};

overmap_load_source load_overmap_view_payload(
    overmap &om,
    ccb::domains::savegame::async_save_writer *const writer,
    const cata_path &plrfilename )
{
    const std::filesystem::path plr_fs_path = plrfilename.get_unrelative_path();
    if( writer != nullptr ) {
        std::shared_ptr<const std::string> pending;
        const ccb::domains::savegame::pending_lookup_status pstatus =
            writer->lookup_pending( plr_fs_path, {}, pending );
        if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready && pending ) {
            ccb::internal::overmap_save_split::unserialize_overmap_view_from_string(
                om, *pending );
            return overmap_load_source::from_pending;
        }
        if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
            return overmap_load_source::missing;
        }
    }
    if( !file_exist( plrfilename ) ) {
        return overmap_load_source::missing;
    }
    if( std::optional<std::string> raw = read_whole_file( plr_fs_path ) ) {
        try {
            ccb::internal::overmap_save_split::unserialize_overmap_view_from_string(
                om, std::move( *raw ) );
            return overmap_load_source::from_disk;
        } catch( const std::exception &err ) {
            debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                      plr_fs_path.generic_u8string().c_str(), err.what() );
            return overmap_load_source::missing;
        }
    }
    const bool read_ok = read_from_file_optional( plrfilename,
    [&om, &plrfilename]( std::istream & is ) {
        om.unserialize_view( plrfilename, is );
    } );
    return read_ok ? overmap_load_source::from_disk : overmap_load_source::missing;
}

template<typename PendingCallback, typename DiskCallback>
overmap_load_source load_pending_or_read_file(
    ccb::domains::savegame::async_save_writer *const writer,
    const cata_path &file_path,
    PendingCallback &&pending_cb,
    DiskCallback &&disk_cb )
{
    if( writer != nullptr ) {
        std::shared_ptr<const std::string> pending;
        const ccb::domains::savegame::pending_lookup_status pstatus =
            writer->lookup_pending( file_path.get_unrelative_path(), {}, pending );
        if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready && pending ) {
            pending_cb( *pending );
            return overmap_load_source::from_pending;
        }
        if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
            return overmap_load_source::missing;
        }
    }
    const bool read_ok = read_from_file_optional( file_path, disk_cb );
    return read_ok ? overmap_load_source::from_disk : overmap_load_source::missing;
}

bool try_unserialize_compressed_overmap(
    overmap &om, const cata_path &zzip_path, const std::string &terfilename,
    ccb::domains::savegame::async_save_writer *const writer )
{
    if( !file_exist( zzip_path ) ) {
        return false;
    }
    std::optional<zzip> z = zzip::load(
                                zzip_path.get_unrelative_path(),
                                ( PATH_INFO::world_base_save_path( om.world() ) / "overmaps.dict" )
                                .get_unrelative_path() );
    if( !z ) {
        return false;
    }
    std::string payload;
    if( !z->get_file_string( terfilename, payload ) ) {
        return false;
    }
    try {
        ccb::internal::overmap_save_split::unserialize_overmap_from_string(
            om, std::move( payload ) );
        mark_loaded_overmap_clean_state( om, writer, zzip_path );
        return true;
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                  terfilename.c_str(), err.what() );
        return false;
    }
}

struct overmap_preload_task {
    point_abs_om pos;
    std::string ter_entry_name;
    bool check_view_on_disk = false;
    preloaded_overmap_entry entry;
};

void execute_overmap_preload_task(
    overmap_preload_task &task, const bool compressed,
    const std::filesystem::path &dict_path ) noexcept
{
    try {
        if( compressed ) {
            std::optional<zzip> z = zzip::load_readonly_unshared(
                                        task.entry.ter_path.get_unrelative_path() );
            if( z ) {
                zzip::pooled_dctx dctx = zzip::checkout_dctx( dict_path );
                if( dctx && z->get_file_string_with_dctx(
                        task.ter_entry_name, task.entry.ter_payload, dctx.get() ) ) {
                    task.entry.has_ter = true;
                }
            }
        } else if( std::optional<std::string> raw =
                       read_whole_file( task.entry.ter_path.get_unrelative_path() ) ) {
            task.entry.ter_payload = std::move( *raw );
            task.entry.has_ter = true;
        }
        if( task.entry.has_ter && task.check_view_on_disk ) {
            if( std::optional<std::string> raw_view =
                    read_whole_file( task.entry.view_path.get_unrelative_path() ) ) {
                task.entry.view_payload = std::move( *raw_view );
                task.entry.has_view = true;
            }
        }
    } catch( ... ) {
        task.entry.has_ter = false;
        task.entry.has_view = false;
        task.entry.ter_payload.clear();
        task.entry.view_payload.clear();
    }
}

} // namespace

void overmapbuffer::preload_existing_overmaps_batch( const std::vector<point_abs_om> &coords )
{
    if( coords.size() < 2U ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->current_world() == nullptr ) {
        return;
    }
    const bool compressed = overmap_open_compression_enabled( rt );
    const cata_path dim_save_dir = PATH_INFO::current_dimension_save_path( rt );
    if( compressed ) {
        assure_dir_exist( dim_save_dir / zzip_overmap_directory );
    } else {
        assure_dir_exist( dim_save_dir );
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer( rt );

    std::vector<overmap_preload_task> tasks;
    tasks.reserve( coords.size() );
    for( const point_abs_om &p : coords ) {
        if( overmaps.find( p ) != overmaps.end() ||
            known_non_existing.count( p ) > 0 ||
            preloaded_overmaps_.find( p ) != preloaded_overmaps_.end() ) {
            continue;
        }
        const std::string terfilename = overmapbuffer::terrain_filename( p );
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        const cata_path ter_path =
            compressed
            ? ( dim_save_dir / zzip_overmap_directory / terfilename_path + zzip_suffix )
            : ( dim_save_dir / terfilename_path );
        const cata_path plr_path = overmapbuffer::player_filename( rt, p );
        if( writer != nullptr &&
            ( writer->has_pending_path( ter_path.get_unrelative_path() ) ||
              writer->has_pending_path( plr_path.get_unrelative_path() ) ) ) {
            continue;
        }
        if( !file_exist( ter_path ) ) {
            known_non_existing.insert( p );
            continue;
        }
        overmap_preload_task task;
        task.pos = p;
        task.ter_entry_name = terfilename;
        task.entry.ter_path = ter_path;
        task.entry.view_path = plr_path;
        task.check_view_on_disk = file_exist( plr_path );
        tasks.push_back( std::move( task ) );
    }
    if( tasks.size() < 2U ) {
        return;
    }
    const std::filesystem::path dict_path =
        compressed
        ? ( PATH_INFO::world_base_save_path( rt ) / "overmaps.dict" ).get_unrelative_path()
        : std::filesystem::path{};
    ccb::sim::parallel_for_compute_dynamic(
        static_cast<int>( tasks.size() ),
    [&tasks, compressed, &dict_path]( const int idx ) {
        execute_overmap_preload_task(
            tasks[static_cast<std::size_t>( idx )], compressed, dict_path );
    } );
    for( overmap_preload_task &task : tasks ) {
        if( task.entry.has_ter ) {
            preloaded_overmaps_.insert_or_assign( task.pos, std::move( task.entry ) );
        }
    }
}

bool overmapbuffer::take_preloaded_overmap(
    const point_abs_om &p, preloaded_overmap_entry &out )
{
    const auto it = preloaded_overmaps_.find( p );
    if( it == preloaded_overmaps_.end() ) {
        return false;
    }
    out = std::move( it->second );
    preloaded_overmaps_.erase( it );
    return true;
}

void overmapbuffer::clear_preloaded_overmaps() noexcept
{
    preloaded_overmaps_.clear();
}

void overmap::open( overmap_special_batch &enabled_specials )
{
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer( world() );
    const cata_path plrfilename = overmapbuffer::player_filename( world(), loc );
    auto load_view = [this, writer, &plrfilename]() {
        const overmap_load_source src = load_overmap_view_payload( *this, writer, plrfilename );
        if( src == overmap_load_source::from_disk ) {
            mark_loaded_view_clean_state( *this, writer, plrfilename );
        } else if( src == overmap_load_source::from_pending ) {
            overmap_save_cache &cache = save_cache();
            cache.clean_loaded_view_on_disk = false;
            cache.view_dirty = true;
        }
    };

    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    preloaded_overmap_entry preloaded;
    if( omb != nullptr && omb->take_preloaded_overmap( loc, preloaded ) && preloaded.has_ter ) {
        try {
            unserialize_from_string( std::move( preloaded.ter_payload ) );
            mark_loaded_overmap_clean_state( *this, writer, preloaded.ter_path );
            if( preloaded.has_view ) {
                ccb::internal::overmap_save_split::unserialize_overmap_view_from_string(
                    *this, std::move( preloaded.view_payload ) );
                mark_loaded_view_clean_state( *this, writer, preloaded.view_path );
            } else {
                load_view();
            }
            return;
        } catch( const std::exception &err ) {
            debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                      overmapbuffer::terrain_filename( loc ).c_str(), err.what() );
        }
    }

    if( overmap_open_compression_enabled( world() ) ) {
        assure_dir_exist( PATH_INFO::current_dimension_save_path( world() ) /
                          zzip_overmap_directory );
        const std::string terfilename = overmapbuffer::terrain_filename( loc );
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        const cata_path zzip_path = PATH_INFO::current_dimension_save_path( world() ) /
                                    zzip_overmap_directory / terfilename_path + zzip_suffix;
        bool loaded_from_pending = false;
        if( writer != nullptr ) {
            std::shared_ptr<const std::string> pending_ter;
            const ccb::domains::savegame::pending_lookup_status pstatus =
                writer->lookup_pending( zzip_path.get_unrelative_path(), terfilename_path,
                                        pending_ter );
            if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready &&
                pending_ter ) {
                ccb::internal::overmap_save_split::unserialize_overmap_from_string(
                    *this, *pending_ter );
                loaded_from_pending = true;
            } else if( pstatus != ccb::domains::savegame::pending_lookup_status::pending_delete &&
                       writer->has_pending_path( zzip_path.get_unrelative_path() ) ) {
                if( !writer->flush_path( zzip_path.get_unrelative_path() ) ) {
                    debugmsg( "Failed to flush pending overmap archive %s before opening",
                              zzip_path.get_unrelative_path().generic_u8string() );
                }
            }
        }
        if( loaded_from_pending ) {
            save_cache().clean_loaded_ter_on_disk = false;
            load_view();
            return;
        }
        if( try_unserialize_compressed_overmap( *this, zzip_path, terfilename, writer ) ) {
            load_view();
            return;
        }
    } else {
        const cata_path terfilename = PATH_INFO::current_dimension_save_path( world() ) /
                                      overmapbuffer::terrain_filename( loc );

        const overmap_load_source src = load_pending_or_read_file(
                                            writer, terfilename,
        [this]( const std::string & pending_payload ) {
            ccb::internal::overmap_save_split::unserialize_overmap_from_string(
                *this, pending_payload );
        },
        [this, &terfilename]( std::istream & is ) {
            unserialize( terfilename, is );
        } );
        if( src != overmap_load_source::missing ) {
            if( src == overmap_load_source::from_disk ) {
                mark_loaded_overmap_clean_state( *this, writer, terfilename );
            } else {
                save_cache().clean_loaded_ter_on_disk = false;
            }
            load_view();
            return;
        }
    }

    std::vector<const overmap *> neighbors;
    neighbors.reserve( four_adjacent_offsets.size() );
    for( const point &adjacent : four_adjacent_offsets ) {
        neighbors.emplace_back( omb != nullptr ? omb->get_existing( loc + adjacent ) : nullptr );
    }
    generate( neighbors, enabled_specials );
}
