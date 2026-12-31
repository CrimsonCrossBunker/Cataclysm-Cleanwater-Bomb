#include "domains/worldgen/overmap_internal.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/savegame/savegame_overmap_internal.h"
#include "domains/systems/debug.h"
#include "domains/systems/json.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace
{

using ccb::internal::overmap_split::hash_overmap_payload;
using ccb::internal::overmap_split::is_static_ter_cache_clean;
using ccb::internal::overmap_split::record_saved_dynamic_signature;
using ccb::internal::overmap_split::save_overmap_terrain_sync;
using ccb::internal::overmap_split::save_overmap_view_sync;

bool overmap_compression_enabled( const overmap &om )
{
    const ccb::sim::WorldRuntime *const rt = om.world();
    const WORLD *const cur_world = rt != nullptr ? rt->current_world() : nullptr;
    return cur_world != nullptr && cur_world->has_compression_enabled();
}

bool can_skip_clean_view_async( const overmap &om,
                                const ccb::domains::savegame::async_save_writer &writer,
                                const cata_path &plr_path,
                                const bool has_failed_entries,
                                const std::size_t failed_ops )
{
    const overmap_save_cache &cache = om.save_cache();
    const bool view_clean = cache.clean_loaded_view_on_disk ||
                            ( !cache.view_dirty && cache.has_saved_view_hash );
    if( !view_clean || has_failed_entries || cache.last_saved_view_failed_ops != failed_ops ) {
        return false;
    }
    const std::filesystem::path plr_fs_path = plr_path.get_unrelative_path();
    return cache.last_saved_view_path == plr_fs_path &&
           ( writer.has_pending_path( plr_fs_path ) || file_exist( plr_path ) );
}

cata_path resolve_overmap_ter_path( const overmap &om )
{
    ccb::sim::WorldRuntime *const wr = om.world();
    const std::string terfilename = overmapbuffer::terrain_filename( om.pos() );
    if( overmap_compression_enabled( om ) ) {
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        return PATH_INFO::current_dimension_save_path( wr ) /
               zzip_overmap_directory / terfilename_path + zzip_suffix;
    }
    return PATH_INFO::current_dimension_save_path( wr ) / terfilename;
}

bool can_skip_clean_ter_async( const overmap &om,
                               const ccb::domains::savegame::async_save_writer &writer,
                               const cata_path &target_ter_path,
                               const bool has_failed_entries,
                               const std::size_t failed_ops )
{
    const overmap_save_cache &cache = om.save_cache();
    if( has_failed_entries || !cache.has_saved_dynamic_hash ||
        cache.last_saved_ter_failed_ops != failed_ops ||
        !is_static_ter_cache_clean( om, cache ) ||
        cache.last_saved_static_version != cache.static_sections_version ) {
        return false;
    }
    const std::filesystem::path target_fs_path = target_ter_path.get_unrelative_path();
    if( cache.last_saved_ter_path != target_fs_path ||
        !( writer.has_pending_path( target_fs_path ) || file_exist( target_ter_path ) ) ) {
        return false;
    }
    std::uint64_t dyn_hash = 0;
    std::size_t dyn_size = 0;
    om.compute_dynamic_digest( dyn_hash, dyn_size );
    return dyn_hash == cache.last_saved_dynamic_hash &&
           dyn_size == cache.last_saved_dynamic_size;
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

[[nodiscard]] bool enqueue_overmap_async_payloads(
    const overmap &om,
    std::shared_ptr<const std::string> view_payload,
    const std::optional<std::uint64_t> precomputed_view_hash,
    std::shared_ptr<const std::string> ter_payload,
    const std::optional<std::uint64_t> precomputed_ter_hash )
{
    ccb::sim::WorldRuntime *const wr = om.world();
    if( wr == nullptr ) {
        return false;
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::get_async_save_writer_or_null( *wr );
    if( writer == nullptr ) {
        return false;
    }
    overmap_save_cache &cache = om.save_cache();
    const bool has_failed_entries = writer->has_failed_entries();
    const std::size_t failed_ops = writer->inspect().failed_ops;

    const point_abs_om loc = om.pos();
    if( view_payload != nullptr ) {
        const cata_path plr_path = overmapbuffer::player_filename( wr, loc );
        const std::filesystem::path plr_fs_path = plr_path.get_unrelative_path();
        const std::uint64_t view_hash =
            precomputed_view_hash ? *precomputed_view_hash : hash_overmap_payload( *view_payload );
        const bool view_unchanged =
            !has_failed_entries &&
            cache.has_saved_view_hash &&
            cache.last_saved_view_hash == view_hash &&
            cache.last_saved_view_size == view_payload->size() &&
            cache.last_saved_view_path == plr_fs_path &&
            cache.last_saved_view_failed_ops == failed_ops &&
            ( writer->has_pending_path( plr_fs_path ) || file_exist( plr_path ) );
        if( !view_unchanged ) {
            const std::size_t view_size = view_payload->size();
            if( !writer->enqueue_file_write( plr_fs_path, std::move( view_payload ), true ) ) {
                return false;
            }
            cache.has_saved_view_hash = true;
            cache.last_saved_view_hash = view_hash;
            cache.last_saved_view_size = view_size;
            cache.last_saved_view_path = plr_fs_path;
            cache.last_saved_view_failed_ops = failed_ops;
        }
    }

    if( ter_payload == nullptr ) {
        return true;
    }

    const std::string terfilename = overmapbuffer::terrain_filename( loc );
    const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
    const bool compressed = overmap_compression_enabled( om );
    const cata_path overmaps_folder =
        PATH_INFO::current_dimension_save_path( wr ) / zzip_overmap_directory;
    const cata_path zzip_path = overmaps_folder / terfilename_path + zzip_suffix;
    const cata_path uncompressed_ter =
        PATH_INFO::current_dimension_save_path( wr ) / terfilename;
    const cata_path &target_ter_path = compressed ? zzip_path : uncompressed_ter;
    const std::filesystem::path target_ter_fs_path = target_ter_path.get_unrelative_path();

    const std::uint64_t ter_hash =
        precomputed_ter_hash ? *precomputed_ter_hash : hash_overmap_payload( *ter_payload );
    const bool ter_unchanged =
        !has_failed_entries &&
        cache.has_saved_ter_hash &&
        cache.last_saved_ter_hash == ter_hash &&
        cache.last_saved_ter_size == ter_payload->size() &&
        cache.last_saved_ter_path == target_ter_fs_path &&
        cache.last_saved_ter_failed_ops == failed_ops &&
        ( writer->has_pending_path( target_ter_fs_path ) || file_exist( target_ter_path ) );
    if( ter_unchanged ) {
        record_saved_dynamic_signature( om );
        return true;
    }

    const std::size_t ter_size = ter_payload->size();
    bool enqueued = false;
    if( compressed ) {
        std::vector<ccb::domains::savegame::zzip_entry_op> ops;
        ops.push_back( { terfilename_path, std::move( ter_payload ), false, false } );
        enqueued = writer->enqueue_zzip_batch(
                       target_ter_fs_path,
                       ( PATH_INFO::world_base_save_path( wr ) / "overmaps.dict" ).get_unrelative_path(),
                       std::move( ops ), 2.0 );
    } else {
        enqueued = writer->enqueue_file_write(
                       target_ter_fs_path, std::move( ter_payload ), true );
    }
    if( !enqueued ) {
        return false;
    }
    cache.has_saved_ter_hash = true;
    cache.last_saved_ter_hash = ter_hash;
    cache.last_saved_ter_size = ter_size;
    cache.last_saved_ter_path = target_ter_fs_path;
    cache.last_saved_ter_failed_ops = failed_ops;
    record_saved_dynamic_signature( om );
    return true;
}

bool try_save_overmap_async(
    const overmap &om,
    const cata_path &plr_path,
    const cata_path &zzip_path,
    const cata_path &uncompressed_ter,
    const bool compressed )
{
    ccb::sim::WorldRuntime *const wr = om.world();
    if( wr == nullptr ) {
        return false;
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::get_async_save_writer_or_null( *wr );
    if( writer == nullptr ) {
        return false;
    }
    const bool has_failed_entries = writer->has_failed_entries();
    const std::size_t failed_ops = writer->inspect().failed_ops;
    const bool skip_view =
        can_skip_clean_view_async( om, *writer, plr_path, has_failed_entries, failed_ops );
    const cata_path &target_ter_path = compressed ? zzip_path : uncompressed_ter;
    const bool skip_ter =
        can_skip_clean_ter_async( om, *writer, target_ter_path, has_failed_entries, failed_ops );
    if( skip_view && skip_ter ) {
        return true;
    }
    std::shared_ptr<std::string> view_payload;
    if( !skip_view ) {
        view_payload = std::make_shared<std::string>();
        om.serialize_view_to_string( *view_payload );
    }
    std::shared_ptr<std::string> ter_payload;
    if( !skip_ter ) {
        ter_payload = std::make_shared<std::string>();
        om.serialize_to_string( *ter_payload );
    }
    return enqueue_overmap_async_payloads( om, std::move( view_payload ), std::nullopt,
                                           std::move( ter_payload ), std::nullopt );
}

double om_slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct prepared_om_save {
    const overmap *om = nullptr;
    std::shared_ptr<std::string> view;
    std::shared_ptr<std::string> ter;
    std::optional<std::uint64_t> view_hash;
    std::optional<std::uint64_t> ter_hash;
    bool skip_view = false;
    bool skip_ter = false;
    bool has_npcs = false;
    std::string worker_error;
};

struct om_static_task {
    const overmap *om = nullptr;
    int task = 0;
};

template<typename OvermapMap, typename HasNpcPred>
std::size_t collect_prepared_overmap_saves(
    const OvermapMap &overmaps,
    ccb::sim::WorldRuntime *const wr,
    const ccb::domains::savegame::async_save_writer *const writer,
    HasNpcPred &&has_npcs_pred,
    std::vector<prepared_om_save> &prepared,
    std::vector<std::size_t> &serial_indices,
    std::vector<std::size_t> &parallel_indices,
    std::vector<om_static_task> &static_tasks )
{
    const bool has_failed_entries = writer != nullptr && writer->has_failed_entries();
    const std::size_t failed_ops = writer != nullptr ? writer->inspect().failed_ops : 0U;
    std::size_t skipped = 0;
    prepared.reserve( overmaps.size() );
    for( const auto &omp : overmaps ) {
        const overmap &om = *omp.second;
        const bool skip_view =
            writer != nullptr &&
            can_skip_clean_view_async( om, *writer,
                                       overmapbuffer::player_filename( wr, om.pos() ),
                                       has_failed_entries, failed_ops );
        const bool skip_ter =
            writer != nullptr &&
            can_skip_clean_ter_async( om, *writer, resolve_overmap_ter_path( om ),
                                      has_failed_entries, failed_ops );
        if( skip_view && skip_ter ) {
            ++skipped;
            continue;
        }
        const std::size_t slot_idx = prepared.size();
        const bool has_npcs = has_npcs_pred( om );
        if( !skip_ter ) {
            std::array<int, 8> om_tasks{};
            const int count = om.collect_dirty_static_cache_tasks( om_tasks );
            if( count > 0 ) {
                ++om.save_cache().static_sections_version;
                for( int i = 0; i < count; ++i ) {
                    static_tasks.push_back( om_static_task{ &om, om_tasks[static_cast<std::size_t>( i )] } );
                }
            }
        }
        if( has_npcs && !skip_ter ) {
            serial_indices.push_back( slot_idx );
        } else {
            parallel_indices.push_back( slot_idx );
        }
        prepared.push_back( prepared_om_save{
            &om, nullptr, nullptr, std::nullopt, std::nullopt,
            skip_view, skip_ter, has_npcs, {}
        } );
    }
    return skipped;
}

void serialize_prepared_overmap_slot( prepared_om_save &slot )
{
    try {
        if( !slot.skip_view ) {
            slot.view = std::make_shared<std::string>();
            slot.om->serialize_view_to_string( *slot.view );
            slot.view_hash = hash_overmap_payload( *slot.view );
        }
        if( !slot.skip_ter ) {
            slot.ter = std::make_shared<std::string>();
            slot.om->serialize_to_string( *slot.ter );
            slot.ter_hash = hash_overmap_payload( *slot.ter );
        }
    } catch( const std::exception &err ) {
        slot.view.reset();
        slot.ter.reset();
        slot.worker_error = err.what();
    } catch( ... ) {
        slot.view.reset();
        slot.ter.reset();
        slot.worker_error = "unknown serialization error";
    }
}

void execute_overmap_cache_phase(
    std::vector<prepared_om_save> &prepared,
    const std::vector<om_static_task> &static_tasks )
{
    if( static_tasks.size() == 1U ) {
        static_tasks[0].om->run_dirty_static_cache_task( static_tasks[0].task );
    } else if( static_tasks.size() > 1U ) {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( static_tasks.size() ),
        [&]( const int idx ) {
            const om_static_task &t = static_tasks[static_cast<std::size_t>( idx )];
            t.om->run_dirty_static_cache_task( t.task );
        } );
    }
    for( prepared_om_save &slot : prepared ) {
        if( !slot.skip_ter ) {
            slot.om->prebuild_dynamic_section_caches();
        }
    }
}

void execute_overmap_assemble_phase(
    std::vector<prepared_om_save> &prepared,
    const std::vector<std::size_t> &serial_indices,
    const std::vector<std::size_t> &parallel_indices )
{
    if( !serial_indices.empty() && !parallel_indices.empty() ) {
        const std::size_t workers_plus_self =
            std::max<std::size_t>( 1U, std::min<std::size_t>( 8U, parallel_indices.size() + 1U ) );
        if( 1U + parallel_indices.size() <= workers_plus_self ) {
            // Count <= participants means task 0 is guaranteed to execute on the calling thread.
            ccb::sim::parallel_for_compute_indices(
                static_cast<int>( 1U + parallel_indices.size() ),
            [&]( const int task ) {
                if( task == 0 ) {
                    for( const std::size_t i : serial_indices ) {
                        serialize_prepared_overmap_slot( prepared[i] );
                    }
                } else {
                    serialize_prepared_overmap_slot(
                        prepared[parallel_indices[static_cast<std::size_t>( task - 1 )]] );
                }
            } );
        } else {
            ccb::sim::parallel_for_compute_dynamic(
                static_cast<int>( parallel_indices.size() ),
            [&]( const int idx ) {
                serialize_prepared_overmap_slot(
                    prepared[parallel_indices[static_cast<std::size_t>( idx )]] );
            } );
            for( const std::size_t i : serial_indices ) {
                serialize_prepared_overmap_slot( prepared[i] );
            }
        }
        return;
    }
    if( parallel_indices.size() > 1U ) {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( parallel_indices.size() ),
        [&]( const int idx ) {
            serialize_prepared_overmap_slot(
                prepared[parallel_indices[static_cast<std::size_t>( idx )]] );
        } );
        return;
    }
    for( prepared_om_save &slot : prepared ) {
        serialize_prepared_overmap_slot( slot );
    }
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

} // namespace

void overmap::open( overmap_special_batch &enabled_specials )
{
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer( world() );
    const cata_path plrfilename = overmapbuffer::player_filename( world(), loc );
    auto load_view = [this, writer, &plrfilename]() {
        const overmap_load_source src = load_pending_or_read_file(
                                            writer, plrfilename,
        [this]( const std::string & pending_payload ) {
            ccb::internal::overmap_save_split::unserialize_overmap_view_from_string(
                *this, pending_payload );
        },
        [this, &plrfilename]( std::istream & is ) {
            unserialize_view( plrfilename, is );
        } );
        if( src == overmap_load_source::from_disk ) {
            mark_loaded_view_clean_state( *this, writer, plrfilename );
        } else if( src == overmap_load_source::from_pending ) {
            overmap_save_cache &cache = save_cache();
            cache.clean_loaded_view_on_disk = false;
            cache.view_dirty = true;
        }
    };

    if( overmap_compression_enabled( *this ) ) {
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
                writer->lookup_pending( zzip_path.get_unrelative_path(), terfilename_path, pending_ter );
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

    // pointers look like (north, south, west, east)
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    std::vector<const overmap *> neighbors;
    neighbors.reserve( four_adjacent_offsets.size() );
    for( const point &adjacent : four_adjacent_offsets ) {
        neighbors.emplace_back( omb != nullptr ? omb->get_existing( loc + adjacent ) : nullptr );
    }
    generate( neighbors, enabled_specials );
}

// Note: this may throw io errors from std::ofstream
void overmap::save( const bool async_io ) const
{
    const cata_path plr_path = overmapbuffer::player_filename( world(), loc );
    const bool compressed = overmap_compression_enabled( *this );
    const std::string terfilename = overmapbuffer::terrain_filename( loc );
    const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
    const cata_path overmaps_folder = PATH_INFO::current_dimension_save_path( world() ) /
                                      zzip_overmap_directory;
    const cata_path zzip_path = overmaps_folder / terfilename_path + zzip_suffix;
    const cata_path uncompressed_ter = PATH_INFO::current_dimension_save_path( world() ) / terfilename;

    if( async_io &&
        try_save_overmap_async( *this, plr_path, zzip_path, uncompressed_ter, compressed ) ) {
        return;
    }

    if( ccb::domains::savegame::async_save_writer *const existing =
            ccb::domains::savegame::find_async_save_writer( world() ) ) {
        if( !existing->flush_path( plr_path.get_unrelative_path() ) ||
            !existing->flush_path( compressed ? zzip_path.get_unrelative_path()
                                   : uncompressed_ter.get_unrelative_path() ) ) {
            throw std::runtime_error( string_format(
                                          "Failed flushing pending async writes for overmap %d.%d",
                                          loc.x(), loc.y() ) );
        }
    }

    save_overmap_view_sync( *this, plr_path );
    save_overmap_terrain_sync(
        *this, overmaps_folder, zzip_path, terfilename_path, uncompressed_ter, compressed );
}

void overmapbuffer::save( const bool async_io )
{
    const bool has_async_writer = async_io && world() != nullptr &&
                                  ccb::domains::savegame::get_async_save_writer_or_null( *world() ) != nullptr;
    if( !has_async_writer || overmaps.empty() ) {
        for( auto &omp : overmaps ) {
            // Note: this may throw io errors from std::ofstream
            omp.second->save( has_async_writer );
        }
        return;
    }

    const double slow_ms = om_slow_turn_threshold_ms();
    const bool collect_stats = slow_ms > 0.0;
    const auto t0 = collect_stats ? std::chrono::steady_clock::now()
                    : std::chrono::steady_clock::time_point{};

    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::get_async_save_writer_or_null( *world() );
    std::vector<prepared_om_save> prepared;
    std::vector<std::size_t> serial_indices;
    std::vector<std::size_t> parallel_indices;
    std::vector<om_static_task> static_tasks;
    const std::size_t skipped = collect_prepared_overmap_saves(
                                    overmaps, world(), writer,
    []( const overmap & om ) {
        return !om.npcs.empty();
    },
    prepared, serial_indices, parallel_indices, static_tasks );

    const auto t_cache0 = collect_stats ? std::chrono::steady_clock::now()
                          : std::chrono::steady_clock::time_point{};
    execute_overmap_cache_phase( prepared, static_tasks );
    const auto t_asm0 = collect_stats ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
    execute_overmap_assemble_phase( prepared, serial_indices, parallel_indices );
    const auto t_enq0 = collect_stats ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};

    std::size_t ter_bytes = 0;
    for( prepared_om_save &slot : prepared ) {
        if( !slot.worker_error.empty() ) {
            throw std::runtime_error( string_format(
                                          "Failed parallel serialization of overmap %d.%d: %s",
                                          slot.om->pos().x(), slot.om->pos().y(), slot.worker_error ) );
        }
        if( slot.ter ) {
            ter_bytes += slot.ter->size();
        }
        if( !enqueue_overmap_async_payloads( *slot.om, std::move( slot.view ), slot.view_hash,
                                             std::move( slot.ter ), slot.ter_hash ) ) {
            slot.om->save( false );
        }
    }
    if( collect_stats ) {
        const auto t_end = std::chrono::steady_clock::now();
        const double total_ms = std::chrono::duration<double, std::milli>( t_end - t0 ).count();
        if( total_ms >= slow_ms ) {
            const double scan_ms =
                std::chrono::duration<double, std::milli>( t_cache0 - t0 ).count();
            const double cache_ms =
                std::chrono::duration<double, std::milli>( t_asm0 - t_cache0 ).count();
            const double assemble_ms =
                std::chrono::duration<double, std::milli>( t_enq0 - t_asm0 ).count();
            const double enqueue_ms =
                std::chrono::duration<double, std::milli>( t_end - t_enq0 ).count();
            DebugLog( D_WARNING, DC_ALL )
                    << "slow overmap_save_detail: total_ms=" << total_ms
                    << " oms=" << overmaps.size()
                    << " dirty=" << prepared.size()
                    << " skipped=" << skipped
                    << " scan_ms=" << scan_ms
                    << " cache_ms=" << cache_ms
                    << " assemble_ms=" << assemble_ms
                    << " enqueue_ms=" << enqueue_ms
                    << " static_tasks=" << static_tasks.size()
                    << " ter_bytes=" << ter_bytes;
        }
    }
}
