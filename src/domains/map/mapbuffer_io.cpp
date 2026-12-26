#include "domains/map/mapbuffer_internal.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/savegame/async_save_writer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/map.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_storage_context.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/std_hash_fs_path.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"

namespace
{

void log_slow_mapbuffer_save_detail( const double total_ms, const double dispatch_ms,
                                     const double evict_ms, const std::size_t submap_count,
                                     const mapbuffer::quad_batch_stats &stats )
{
    DebugLog( D_WARNING, DC_ALL )
            << "slow mapbuffer_save_detail: total_ms=" << total_ms
            << " scan_ms=" << stats.scan_ms
            << " sort_ms=" << stats.sort_ms
            << " par_ms=" << stats.par_ms
            << " ser_ms=" << stats.ser_ms
            << " dispatch_ms=" << dispatch_ms
            << " evict_ms=" << evict_ms
            << " submaps=" << submap_count
            << " quads=" << stats.total_quads
            << " uniform_skipped=" << stats.uniform_skipped
            << " non_uniform=" << stats.non_uniform_quads
            << " par_jobs=" << stats.par_jobs
            << " ser_jobs=" << stats.ser_jobs
            << " dispatched=" << stats.dispatched
            << " skipped=" << stats.skipped_unchanged
            << " payload_bytes=" << stats.payload_bytes;
}

} // namespace

ccb::domains::savegame::async_save_writer *mapbuffer::find_async_writer() const
{
    if( async_writer_override_ != nullptr ) {
        return async_writer_override_;
    }
    return ccb::domains::savegame::find_async_save_writer( world() );
}

ccb::domains::savegame::async_save_writer *mapbuffer::ensure_async_writer() const
{
    if( async_writer_override_ != nullptr ) {
        return async_writer_override_;
    }
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr ) {
        return nullptr;
    }
    return ccb::domains::savegame::get_async_save_writer_or_null( *wr );
}

void mapbuffer::flush_async_writes_before_teardown() noexcept
{
    try {
        if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
            ( void )writer->flush();
        }
    } catch( ... ) {
        // Teardown paths (destructor / world clear) must not propagate exceptions.
    }
}

namespace
{
constexpr std::chrono::milliseconds kTrimBudget( 8 );

double slow_turn_threshold_ms()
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

struct queued_quad_meta {
    tripoint_abs_omt om_addr;
    std::uint64_t hash = 0;
    std::size_t size = 0;
    std::array<mapbuffer::saved_submap_stamp, 4> clean_slots{};
    bool clean_eligible = false;
    bool remove = false;
};

bool check_target_exists_cached(
    const std::filesystem::path &target_path,
    std::unordered_map<std::string, bool> &exists_cache )
{
    const std::string key = target_path.generic_u8string();
    const auto it = exists_cache.find( key );
    if( it != exists_cache.end() ) {
        return it->second;
    }
    std::error_code ec;
    const bool present = std::filesystem::exists( target_path, ec ) && !ec;
    exists_cache.emplace( key, present );
    return present;
}

template<typename SavedHashMap, typename PreparedQuad>
bool can_skip_unchanged_quad(
    const SavedHashMap &saved_quad_hashes,
    const ccb::domains::savegame::async_save_writer &writer,
    const PreparedQuad &quad,
    const std::filesystem::path &target_path,
    const bool compressed,
    const bool has_failed_entries,
    const std::size_t failed_ops,
    std::unordered_map<std::string, bool> &exists_cache )
{
    if( has_failed_entries || quad.remove ) {
        return false;
    }
    const auto it = saved_quad_hashes.find( quad.om_addr );
    if( it == saved_quad_hashes.end() ) {
        return false;
    }
    const auto &sig = it->second;
    if( sig.compressed != compressed || sig.target_path != target_path ||
        sig.failed_ops != failed_ops || sig.hash != quad.payload_hash ||
        sig.size != quad.payload.size() ) {
        return false;
    }
    return writer.has_pending_path( target_path ) ||
           check_target_exists_cached( target_path, exists_cache );
}

template<typename SavedHashMap>
void record_dispatched_quad_hashes(
    SavedHashMap &saved_quad_hashes,
    const std::vector<queued_quad_meta> &metas,
    const std::filesystem::path &target_path,
    const bool compressed,
    const std::size_t failed_ops,
    const bool queued )
{
    for( const queued_quad_meta &meta : metas ) {
        if( !queued || meta.remove ) {
            saved_quad_hashes.erase( meta.om_addr );
            continue;
        }
        auto &entry = saved_quad_hashes[meta.om_addr];
        entry.target_path = target_path;
        entry.compressed = compressed;
        entry.hash = meta.hash;
        entry.size = meta.size;
        entry.failed_ops = failed_ops;
        entry.clean_slots = meta.clean_slots;
        entry.clean_eligible = meta.clean_eligible;
    }
}

template<typename SavedHashMap>
bool dispatch_uncompressed_quads_async(
    ccb::domains::savegame::async_save_writer &writer,
    std::vector<mapbuffer::prepared_quad_write> &prepared,
    SavedHashMap &saved_quad_hashes,
    submap_prefetcher &prefetcher,
    const bool has_failed_entries,
    const std::size_t failed_ops,
    mapbuffer::quad_batch_stats *const stats )
{
    std::unordered_map<std::string, bool> exists_cache;
    bool all_queued = true;
    for( mapbuffer::prepared_quad_write &quad : prepared ) {
        const std::filesystem::path target = quad.filename.get_unrelative_path();
        if( can_skip_unchanged_quad( saved_quad_hashes, writer, quad, target, false,
                                     has_failed_entries, failed_ops, exists_cache ) ) {
            if( stats != nullptr ) {
                ++stats->skipped_unchanged;
            }
            continue;
        }
        const std::uint64_t payload_hash = quad.payload_hash;
        const std::size_t payload_size = quad.payload.size();
        if( stats != nullptr ) {
            ++stats->dispatched;
            if( !quad.remove ) {
                stats->payload_bytes += payload_size;
            }
        }
        std::function<void()> on_drained = prefetcher.block_archive_path( target );
        bool queued = false;
        if( quad.remove ) {
            saved_quad_hashes.erase( quad.om_addr );
            queued = writer.enqueue_file_delete( target, on_drained );
        } else {
            queued = writer.enqueue_file_write(
                         target, std::make_shared<std::string>( std::move( quad.payload ) ), true,
                         on_drained );
        }
        record_dispatched_quad_hashes(
        saved_quad_hashes, {
            {
                quad.om_addr, payload_hash, payload_size, quad.clean_slots,
                quad.clean_eligible, quad.remove
            }
        },
        target, false, failed_ops, queued );
        if( !queued ) {
            all_queued = false;
            if( on_drained ) {
                on_drained();
            }
        }
    }
    return all_queued;
}

std::string quad_entry_name( const tripoint_abs_omt &om_addr )
{
    return string_format( "%d.%d.%d.map", om_addr.x(), om_addr.y(), om_addr.z() );
}

template<typename SubmapMap>
bool any_submap_loaded_in_quad( const SubmapMap &submaps, const tripoint_abs_omt &om_addr )
{
    const tripoint_abs_sm base = project_to<coords::sm>( om_addr );
    for( int dx = 0; dx <= 1; ++dx ) {
        for( int dy = 0; dy <= 1; ++dy ) {
            if( submaps.count( base + point_rel_sm( dx, dy ) ) != 0 ) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

bool mapbuffer::save_and_evict_omt_column( const tripoint_abs_omt &p, const map &resident )
{
    ccb::domains::savegame::async_save_writer *const writer = ensure_async_writer();
    const bool use_async = writer != nullptr && !writer->has_error() && !writer->has_failed_entries();
    std::optional<scoped_prefetch_pause> prefetch_pause;
    if( !use_async ) {
        prefetch_pause.emplace( prefetcher_ );
    }
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        const tripoint_abs_sm base = project_to<coords::sm>( tripoint_abs_omt( p.xy(), z ) );
        for( int dx = 0; dx <= 1; ++dx ) {
            for( int dy = 0; dy <= 1; ++dy ) {
                if( resident.has_loaded_submap( base + point_rel_sm( dx, dy ) ) ) {
                    return false;
                }
            }
        }
    }

    std::list<tripoint_abs_sm> submaps_to_delete;
    if( use_async ) {
        storage();
        std::vector<prepared_quad_write> prepared;
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            const tripoint_abs_omt om_addr( p.xy(), z );
            if( any_submap_loaded_in_quad( submaps, om_addr ) ) {
                const cata_path dirname = find_dirname( om_addr );
                if( auto item = prepare_quad_write( dirname, dirname / quad_entry_name( om_addr ),
                                                    om_addr, submaps_to_delete, true ) ) {
                    prepared.push_back( std::move( *item ) );
                }
            }
        }
        if( !dispatch_prepared_quads_async( *writer, prepared ) ) {
            return false;
        }
    } else {
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            const tripoint_abs_omt om_addr( p.xy(), z );
            if( any_submap_loaded_in_quad( submaps, om_addr ) ) {
                const cata_path dirname = find_dirname( om_addr );
                save_quad( dirname, dirname / quad_entry_name( om_addr ),
                           om_addr, submaps_to_delete, true );
                if( storage().compressed() ) {
                    cata_path zzip_name = dirname;
                    zzip_name += zzip_suffix;
                    zzip_listing_cache.erase( zzip_name.get_unrelative_path().generic_u8string() );
                }
            }
        }
    }
    for( const tripoint_abs_sm &addr : submaps_to_delete ) {
        remove_submap( addr );
    }
    return true;
}

void mapbuffer::save( bool delete_after_save,
                      const std::vector<std::reference_wrapper<const map>> &resident_maps )
{
    save_internal( delete_after_save, resident_maps, true, true );
}

void mapbuffer::save_async( bool delete_after_save,
                            const std::vector<std::reference_wrapper<const map>> &resident_maps )
{
    save_internal( delete_after_save, resident_maps, false, false );
}

void mapbuffer::save_internal( bool delete_after_save,
                               const std::vector<std::reference_wrapper<const map>> &resident_maps,
                               const bool flush_and_throw, const bool show_progress_popup )
{
    storage();
    on_out_of_scope invalidate_listings( [this]() {
        zzip_listing_cache.clear();
    } );

    if( !assure_dir_exist( storage().directory() / "maps" ) ) {
        throw std::runtime_error( "Cannot create map storage directory" );
    }

    ccb::domains::savegame::async_save_writer *const writer = ensure_async_writer();
    std::optional<scoped_prefetch_pause> prefetch_pause;
    if( writer == nullptr ) {
        prefetch_pause.emplace( prefetcher_ );
    }

    std::set<tripoint_abs_omt> saved_submaps;
    std::list<tripoint_abs_sm> submaps_to_delete;
    if( writer != nullptr ) {
        const double slow_ms = slow_turn_threshold_ms();
        const bool collect_stats = slow_ms > 0.0;
        const auto t0 = collect_stats ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
        quad_batch_stats stats;
        std::vector<prepared_quad_write> prepared;
        std::vector<tripoint_abs_sm> async_submaps_to_delete;
        prepare_quad_writes_batch(
            delete_after_save, resident_maps, async_submaps_to_delete, prepared,
            &stats, writer );
        last_skipped_clean_revision_ = stats.skipped_clean_revision;
        const auto t_dispatch0 = collect_stats ? std::chrono::steady_clock::now()
                                 : std::chrono::steady_clock::time_point{};
        const bool all_queued = dispatch_prepared_quads_async(
                                    *writer, prepared, &stats );
        const auto t_flush0 = collect_stats ? std::chrono::steady_clock::now()
                              : std::chrono::steady_clock::time_point{};
        if( flush_and_throw ) {
            if( !all_queued || !writer->flush() ) {
                const std::string err = writer->take_last_error();
                throw std::runtime_error( err.empty() ? "Failed saving map data" : err );
            }
        } else if( !all_queued ) {
            // Do not evict submaps whose save payload failed to enqueue.
            return;
        }
        const auto t_evict0 = collect_stats ? std::chrono::steady_clock::now()
                              : std::chrono::steady_clock::time_point{};
        remove_submaps_batch( async_submaps_to_delete, !flush_and_throw );
        if( flush_and_throw ) {
            drain_retired_submaps( 0 );
        }
        if( collect_stats ) {
            const auto t_end = std::chrono::steady_clock::now();
            const double total_ms = std::chrono::duration<double, std::milli>( t_end - t0 ).count();
            if( total_ms >= slow_ms ) {
                const double dispatch_ms =
                    std::chrono::duration<double, std::milli>( t_flush0 - t_dispatch0 ).count();
                const double evict_ms =
                    std::chrono::duration<double, std::milli>( t_end - t_evict0 ).count();
                log_slow_mapbuffer_save_detail( total_ms, dispatch_ms, evict_ms, submaps.size(),
                                                stats );
            }
        }
        return;
    }

    int num_saved_submaps = 0;
    const int num_total_submaps = submaps.size();
    std::optional<ccb::sim::prompts::ScopedGameplayStatusPopup> status_popup;
    if( show_progress_popup && flush_and_throw ) {
        status_popup.emplace();
    }
    static constexpr std::chrono::milliseconds update_interval( 500 );
    std::chrono::steady_clock::time_point last_update = std::chrono::steady_clock::now();

    for( auto &elem : submaps ) {
        if( status_popup ) {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            if( last_update + update_interval < now ) {
                status_popup->update(
                    string_format( _( "Please wait as the map saves [%d/%d]" ),
                                   num_saved_submaps, num_total_submaps ),
                    true );
                last_update = now;
            }
        }
        const tripoint_abs_omt om_addr = project_to<coords::omt>( elem.first );
        if( !saved_submaps.insert( om_addr ).second ) {
            continue;
        }
        const cata_path dirname = find_dirname( om_addr );
        const cata_path quad_path = dirname / quad_entry_name( om_addr );
        const bool outside_resident_maps = !resident_maps.empty() &&
                                           std::none_of( resident_maps.begin(), resident_maps.end(),
        [&]( const map & resident ) {
            return ccb::domains::maps::inbounds( resident, om_addr );
        } );
        save_quad( dirname, quad_path, om_addr, submaps_to_delete,
                   delete_after_save || outside_resident_maps );
        num_saved_submaps += 4;
    }

    for( const tripoint_abs_sm &elem : submaps_to_delete ) {
        remove_submap( elem );
    }
}

std::size_t mapbuffer::trim(
    const std::vector<std::reference_wrapper<const map>> &resident_maps,
    const std::size_t max_quads )
{
    if( resident_maps.empty() || max_quads == 0 ) {
        return 0;
    }
    std::set<tripoint_abs_omt> candidates;
    for( const auto &entry : submaps ) {
        const tripoint_abs_omt quad = project_to<coords::omt>( entry.first );
        const tripoint_abs_sm base = project_to<coords::sm>( quad );
        const bool retained = std::any_of( resident_maps.begin(), resident_maps.end(),
        [&]( const map & resident ) {
            const tripoint_abs_sm origin = resident.get_abs_sub();
            const int width = resident.getmapsize();
            return base.x() + 1 >= origin.x() - 2 && base.x() < origin.x() + width + 2 &&
                   base.y() + 1 >= origin.y() - 2 && base.y() < origin.y() + width + 2;
        } );
        if( !retained ) {
            candidates.insert( quad );
            if( candidates.size() >= max_quads ) {
                break;
            }
        }
    }
    if( candidates.empty() ) {
        return 0;
    }
    if( !assure_dir_exist( storage().directory() / "maps" ) ) {
        throw std::runtime_error( "Cannot create map storage directory" );
    }
    const auto deadline = std::chrono::steady_clock::now() + kTrimBudget;
    std::size_t removed = 0;
    if( ccb::domains::savegame::async_save_writer *const writer = ensure_async_writer() ) {
        // Refuse async eviction while the background save writer is in an error state
        // so resident submaps stay in RAM until disk errors are resolved.
        if( writer->has_error() || writer->has_failed_entries() ) {
            return 0;
        }
        std::vector<prepared_quad_write> prepared;
        std::list<tripoint_abs_sm> pending_to_delete;
        for( const tripoint_abs_omt &quad : candidates ) {
            const cata_path dirname = find_dirname( quad );
            if( auto item = prepare_quad_write( dirname, dirname / quad_entry_name( quad ),
                                                quad, pending_to_delete, true ) ) {
                prepared.push_back( std::move( *item ) );
            }
            if( std::chrono::steady_clock::now() >= deadline ) {
                break;
            }
        }
        if( !dispatch_prepared_quads_async( *writer, prepared ) ) {
            return 0;
        }
        for( const tripoint_abs_sm &pos : pending_to_delete ) {
            remove_submap( pos );
            ++removed;
        }
        return removed;
    }
    scoped_prefetch_pause prefetch_pause( prefetcher_ );
    on_out_of_scope invalidate_listings( [this]() {
        zzip_listing_cache.clear();
    } );
    for( const tripoint_abs_omt &quad : candidates ) {
        const cata_path dirname = find_dirname( quad );
        std::list<tripoint_abs_sm> pending;
        save_quad( dirname, dirname / quad_entry_name( quad ), quad, pending, true );
        for( const tripoint_abs_sm &pos : pending ) {
            remove_submap( pos );
            ++removed;
        }
        if( std::chrono::steady_clock::now() >= deadline ) {
            break;
        }
    }
    return removed;
}

bool mapbuffer::dispatch_prepared_quads_async(
    ccb::domains::savegame::async_save_writer &writer,
    std::vector<prepared_quad_write> &prepared,
    quad_batch_stats *const stats )
{
    if( prepared.empty() ) {
        return true;
    }
    const bool has_failed_entries = writer.has_failed_entries();
    const std::size_t failed_ops = writer.inspect().failed_ops;
    if( !storage().compressed() ) {
        return dispatch_uncompressed_quads_async(
                   writer, prepared, saved_quad_hashes_, prefetcher_,
                   has_failed_entries, failed_ops, stats );
    }

    struct archive_group {
        std::filesystem::path zzip_path;
        std::string cache_key;
        std::vector<ccb::domains::savegame::zzip_entry_op> ops;
        std::vector<queued_quad_meta> metas;
    };
    std::vector<archive_group> groups;
    std::unordered_map<std::string, std::size_t> group_idx;
    std::unordered_map<std::string, bool> exists_cache;

    for( prepared_quad_write &quad : prepared ) {
        cata_path zzip_name = quad.dirname;
        zzip_name += zzip_suffix;
        const std::filesystem::path zzip_fs_path = zzip_name.get_unrelative_path();
        if( can_skip_unchanged_quad( saved_quad_hashes_, writer, quad, zzip_fs_path, true,
                                     has_failed_entries, failed_ops, exists_cache ) ) {
            if( stats != nullptr ) {
                ++stats->skipped_unchanged;
            }
            continue;
        }
        if( stats != nullptr ) {
            ++stats->dispatched;
            if( !quad.remove ) {
                stats->payload_bytes += quad.payload.size();
            }
        }
        const std::string key = zzip_fs_path.generic_u8string();
        auto [it, inserted] = group_idx.emplace( key, groups.size() );
        if( inserted ) {
            groups.push_back( archive_group{ zzip_fs_path, key, {}, {} } );
        }
        archive_group &grp = groups[it->second];
        grp.metas.push_back( queued_quad_meta{
            quad.om_addr, quad.payload_hash, quad.payload.size(),
            quad.clean_slots, quad.clean_eligible, quad.remove
        } );
        ccb::domains::savegame::zzip_entry_op op;
        op.entry_name = std::filesystem::u8path( quad.entry_name );
        if( quad.remove ) {
            op.remove = true;
            op.remove_only_if_exists = true;
        } else {
            op.payload = std::make_shared<std::string>( std::move( quad.payload ) );
        }
        grp.ops.push_back( std::move( op ) );
    }

    bool all_queued = true;
    const std::filesystem::path dict_path = storage().dictionary().get_unrelative_path();
    for( archive_group &grp : groups ) {
        zzip_listing_cache.erase( grp.cache_key );
        std::function<void()> on_drained = prefetcher_.block_archive_path( grp.zzip_path );
        const bool queued = writer.enqueue_zzip_batch(
                                grp.zzip_path, dict_path, std::move( grp.ops ), 2.0, on_drained );
        record_dispatched_quad_hashes(
            saved_quad_hashes_, grp.metas, grp.zzip_path, true, failed_ops, queued );
        if( !queued ) {
            all_queued = false;
            if( on_drained ) {
                on_drained();
            }
        }
    }
    return all_queued;
}
