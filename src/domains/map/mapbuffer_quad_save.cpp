#include "domains/map/mapbuffer_internal.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <zstd/common/xxhash.h>

#include "domains/map/map.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_storage_context.h"
#include "domains/map/submap.h"
#include "domains/game/worldfactory.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/std_hash_fs_path.h"
#include "domains/systems/string_formatter.h"
#include "domains/vehicles/vehicle.h"
#include "domains/systems/zzip.h"
#include "sim/world/opaque_sync.h"

namespace
{

constexpr std::uint64_t kQuadHashSeed = 0x4343425155414448ULL;
constexpr std::size_t kParallelQuadSerializeMinJobs = 2U;

std::string batch_quad_entry_name( const tripoint_abs_omt &om_addr )
{
    return string_format( "%d.%d.%d.map", om_addr.x(), om_addr.y(), om_addr.z() );
}

std::uint64_t hash_quad_payload( const std::string &payload ) noexcept
{
    return XXH64( payload.data(), payload.size(), kQuadHashSeed );
}

void inspect_quad_uniform_state( const tripoint_abs_omt &om_addr,
                                 const std::map<tripoint_abs_sm, std::unique_ptr<submap>> &submaps,
                                 std::vector<tripoint_abs_sm> &submap_addrs,
                                 bool &all_uniform, bool &reverted_to_uniform,
                                 bool *const out_all_deferred_only = nullptr )
{
    static const std::array<point_rel_sm, 4> offsets = {{
            point_rel_sm::zero, point_rel_sm::south,
            point_rel_sm::east, point_rel_sm::south_east
        }
    };
    bool all_deferred = true;
    bool any_deferred = false;
    submap_addrs.reserve( 4 );
    for( const point_rel_sm &offset : offsets ) {
        const tripoint_abs_sm submap_addr = project_to<coords::sm>( om_addr ) + offset.raw();
        submap_addrs.push_back( submap_addr );
        const auto existing = submaps.find( submap_addr );
        submap *sm = existing == submaps.end() ? nullptr : existing->second.get();
        if( sm != nullptr ) {
            if( sm->is_deferred_mapgen() ) {
                any_deferred = true;
            } else {
                all_deferred = false;
                if( !sm->is_uniform() ) {
                    all_uniform = false;
                } else if( sm->reverted ) {
                    reverted_to_uniform = true;
                }
            }
        }
    }
    if( out_all_deferred_only != nullptr ) {
        *out_all_deferred_only = ( all_deferred && any_deferred );
    }
}

void collect_quad_deletions( const std::vector<tripoint_abs_sm> &submap_addrs,
                             const std::map<tripoint_abs_sm, std::unique_ptr<submap>> &submaps,
                             std::list<tripoint_abs_sm> &submaps_to_delete,
                             bool delete_after_save )
{
    if( !delete_after_save ) {
        return;
    }
    for( const tripoint_abs_sm &addr : submap_addrs ) {
        const auto existing = submaps.find( addr );
        if( existing != submaps.end() && existing->second ) {
            submaps_to_delete.push_back( addr );
        }
    }
}

bool open_quad_archive_for_write( const cata_path &dirname, const cata_path &filename,
                                  const map_storage_context &storage,
                                  cata_path &zzip_name, std::optional<zzip> &z )
{
    zzip_name = dirname;
    zzip_name += zzip_suffix;
    if( !storage.compressed() ) {
        return std::filesystem::exists( filename.get_unrelative_path() );
    }
    assure_dir_exist( zzip_name.parent_path() );
    z = zzip::load( zzip_name.get_unrelative_path(), storage.dictionary().get_unrelative_path() );
    if( !z ) {
        throw std::runtime_error( "Failed opening compressed save file " +
                                  zzip_name.get_unrelative_path().generic_u8string() );
    }
    return z->has_file( filename.get_relative_path().filename() );
}

std::string serialize_quad_entries(
    const std::array<std::pair<tripoint_abs_sm, const submap *>, 4> &entries,
    const int entry_count, const bool has_vehicles )
{
    std::string out;
    out.reserve( has_vehicles ? 32768U : 8192U );
    JsonOut jsout( out );
    jsout.start_array();
    for( int i = 0; i < entry_count; ++i ) {
        const tripoint_abs_sm &submap_addr = entries[static_cast<std::size_t>( i )].first;
        const submap *const sm = entries[static_cast<std::size_t>( i )].second;
        if( sm == nullptr ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "version", savegame_version );
        jsout.member( "coordinates" );
        jsout.start_array();
        jsout.write( submap_addr.x() );
        jsout.write( submap_addr.y() );
        jsout.write( submap_addr.z() );
        jsout.end_array();
        sm->store( jsout );
        jsout.end_object();
    }
    jsout.end_array();
    return out;
}

std::string serialize_quad_submaps(
    const std::vector<tripoint_abs_sm> &submap_addrs,
    const std::map<tripoint_abs_sm, std::unique_ptr<submap>> &submaps,
    std::list<tripoint_abs_sm> &submaps_to_delete,
    bool delete_after_save )
{
    std::array<std::pair<tripoint_abs_sm, const submap *>, 4> entries{};
    int count = 0;
    bool has_vehicles = false;
    for( const tripoint_abs_sm &submap_addr : submap_addrs ) {
        const auto existing = submaps.find( submap_addr );
        if( existing == submaps.end() || existing->second == nullptr ) {
            continue;
        }
        const submap *const sm = existing->second.get();
        if( sm->is_deferred_mapgen() ) {
            if( delete_after_save ) {
                submaps_to_delete.push_back( submap_addr );
            }
            continue;
        }
        if( !sm->vehicles.empty() ) {
            has_vehicles = true;
        }
        entries[static_cast<std::size_t>( count++ )] = { submap_addr, sm };
        if( delete_after_save ) {
            submaps_to_delete.push_back( submap_addr );
        }
    }
    return serialize_quad_entries( entries, count, has_vehicles );
}

void write_or_prune_quad_file( const cata_path &dirname, const cata_path &filename,
                               const cata_path &zzip_name, std::optional<zzip> &z,
                               const std::string &payload,
                               const bool remove_uniform_quad )
{
    if( z ) {
        if( !z->add_file( filename.get_relative_path().filename(), payload ) ) {
            throw std::runtime_error( "Failed writing map archive " + zzip_name.generic_u8string() );
        }
    } else {
        if( !assure_dir_exist( dirname ) ) {
            throw std::runtime_error( "Failed writing map quad " + filename.generic_u8string() );
        }
        write_to_file( filename, [&]( std::ostream & fout ) {
            fout << payload;
        } );
    }

    if( remove_uniform_quad ) {
        if( z ) {
            if( !z->delete_files( { filename.get_relative_path().filename() } ) ) {
                throw std::runtime_error( "Failed removing uniform quad from map archive" );
            }
        } else {
            std::filesystem::remove( filename.get_unrelative_path() );
        }
    }
    if( z ) {
        cata_path tmp_path = zzip_name + ".tmp";
        if( z->compact_to( tmp_path.get_unrelative_path(), 2.0 ) ) {
            z.reset();
            if( !rename_file( tmp_path, zzip_name ) ) {
                throw std::runtime_error( "Failed replacing compacted map archive" );
            }
        }
    }
}

struct quad_serialize_job {
    std::size_t slot_idx = 0;
    std::array<std::pair<tripoint_abs_sm, const submap *>, 4> entries{};
    int entry_count = 0;
    std::size_t weight = 1;
    bool has_vehicles = false;
    std::string worker_error;
};

struct quad_submap_bundle {
    tripoint_abs_omt om_addr;
    std::array<std::pair<tripoint_abs_sm, const submap *>, 4> entries{};
    bool evict = false;
    bool all_uniform = true;
    bool reverted_to_uniform = false;
    bool all_deferred = true;
    bool any_deferred = false;
};

bool is_outside_resident_maps(
    const std::vector<std::reference_wrapper<const map>> &resident_maps,
    const tripoint_abs_omt &om_addr )
{
    return !resident_maps.empty() &&
           std::none_of( resident_maps.begin(), resident_maps.end(),
    [&]( const map & resident ) {
        return ccb::domains::maps::inbounds( resident, om_addr );
    } );
}

int assign_quad_slot( const quad_submap_bundle &bundle, const tripoint_abs_sm &sm_pos )
{
    const tripoint_abs_sm base = project_to<coords::sm>( bundle.om_addr );
    const int dx = sm_pos.x() - base.x();
    const int dy = sm_pos.y() - base.y();
    if( dx >= 0 && dx <= 1 && dy >= 0 && dy <= 1 ) {
        return dx * 2 + dy;
    }
    for( int slot = 0; slot < 4; ++slot ) {
        if( bundle.entries[static_cast<std::size_t>( slot )].second == nullptr ) {
            return slot;
        }
    }
    return -1;
}

template<typename SubmapMap>
void collect_quad_bundles(
    const SubmapMap &submaps,
    const bool delete_after_save,
    const std::vector<std::reference_wrapper<const map>> &resident_maps,
    std::vector<quad_submap_bundle> &bundles )
{
    std::unordered_map<tripoint_abs_omt, std::size_t> bundle_idx;
    bundles.reserve( submaps.size() / 4U + 16U );
    bundle_idx.reserve( submaps.size() / 4U + 16U );
    for( const auto &[sm_pos, sm_ptr] : submaps ) {
        const submap *const sm = sm_ptr.get();
        if( sm == nullptr ) {
            continue;
        }
        const tripoint_abs_omt om_addr = project_to<coords::omt>( sm_pos );
        auto [it, inserted] = bundle_idx.emplace( om_addr, bundles.size() );
        if( inserted ) {
            const bool evict = delete_after_save || is_outside_resident_maps( resident_maps, om_addr );
            bundles.push_back( quad_submap_bundle{ om_addr, {}, evict, true, false, true, false } );
        }
        quad_submap_bundle &bundle = bundles[it->second];
        const int slot = assign_quad_slot( bundle, sm_pos );
        if( slot >= 0 ) {
            bundle.entries[static_cast<std::size_t>( slot )] = { sm_pos, sm };
        }
        if( sm->is_deferred_mapgen() ) {
            bundle.any_deferred = true;
        } else {
            bundle.all_deferred = false;
            if( !sm->is_uniform() ) {
                bundle.all_uniform = false;
            } else if( sm->reverted ) {
                bundle.reverted_to_uniform = true;
            }
        }
    }
}

bool submap_requires_serial_save( const submap &sm )
{
    if( sm.camp != nullptr ) {
        return true;
    }
    for( const auto &veh : sm.vehicles ) {
        if( veh && veh->is_towed() ) {
            return true;
        }
    }
    return false;
}

void append_bundle_deletions(
    const quad_submap_bundle &bundle,
    std::vector<tripoint_abs_sm> &submaps_to_delete )
{
    if( !bundle.evict ) {
        return;
    }
    for( const auto &[sm_addr, sm] : bundle.entries ) {
        if( sm != nullptr ) {
            submaps_to_delete.push_back( sm_addr );
        }
    }
}

bool submap_clean_skip_eligible( const submap &sm ) noexcept
{
    return sm.geometry_stamp().first != 0 && sm.vehicles.empty() && sm.camp == nullptr &&
           sm.active_items.empty() && sm.field_count == 0 && sm.spawns.empty() &&
           sm.partial_constructions.empty();
}

void capture_bundle_clean_stamps(
    const quad_submap_bundle &bundle,
    std::array<mapbuffer::saved_submap_stamp, 4> &out_slots,
    bool &out_eligible ) noexcept
{
    out_slots = {};
    bool eligible = true;
    int non_deferred = 0;
    for( std::size_t i = 0; i < 4U; ++i ) {
        const submap *const sm = bundle.entries[i].second;
        if( sm == nullptr || sm->is_deferred_mapgen() ) {
            continue;
        }
        ++non_deferred;
        if( !submap_clean_skip_eligible( *sm ) ) {
            eligible = false;
        }
        mapbuffer::saved_submap_stamp &slot = out_slots[i];
        slot.present = true;
        slot.geometry_identity = sm->geometry_stamp().first;
        slot.dirty_revision = sm->dirty_revision();
        slot.last_touched_turn = to_turn<std::int64_t>( sm->last_touched );
        slot.cosmetics_size = sm->cosmetics.size();
        slot.player_adjusted_map = sm->player_adjusted_map;
        slot.reverted = sm->reverted;
    }
    out_eligible = eligible && ( non_deferred > 0 );
}

bool clean_stamps_match(
    const std::array<mapbuffer::saved_submap_stamp, 4> &a,
    const std::array<mapbuffer::saved_submap_stamp, 4> &b ) noexcept
{
    for( std::size_t i = 0; i < 4U; ++i ) {
        if( a[i].present != b[i].present ) {
            return false;
        }
        if( !a[i].present ) {
            continue;
        }
        if( a[i].geometry_identity != b[i].geometry_identity ||
            a[i].dirty_revision != b[i].dirty_revision ||
            a[i].last_touched_turn != b[i].last_touched_turn ||
            a[i].cosmetics_size != b[i].cosmetics_size ||
            a[i].player_adjusted_map != b[i].player_adjusted_map ||
            a[i].reverted != b[i].reverted ) {
            return false;
        }
    }
    return true;
}

bool target_exists_for_clean_skip(
    const std::filesystem::path &target_path,
    const ccb::domains::savegame::async_save_writer &writer,
    std::unordered_map<std::string, bool> &exists_cache )
{
    if( writer.has_pending_path( target_path ) ) {
        return true;
    }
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

bool try_skip_clean_quad(
    const tripoint_abs_omt &om_addr,
    const cata_path &dirname,
    const std::string &entry_name,
    const std::array<mapbuffer::saved_submap_stamp, 4> &clean_slots,
    const std::unordered_map<tripoint_abs_omt, mapbuffer::saved_quad_signature> &saved_hashes,
    const ccb::domains::savegame::async_save_writer &writer,
    const bool compressed,
    const std::size_t failed_ops,
    std::unordered_map<std::string, bool> &exists_cache )
{
    const auto prev = saved_hashes.find( om_addr );
    if( prev == saved_hashes.end() || !prev->second.clean_eligible ||
        prev->second.compressed != compressed || prev->second.failed_ops != failed_ops ||
        !clean_stamps_match( prev->second.clean_slots, clean_slots ) ) {
        return false;
    }
    cata_path target_cata = compressed ? ( dirname + zzip_suffix ) : ( dirname / entry_name );
    const std::filesystem::path target_path = target_cata.get_unrelative_path();
    return prev->second.target_path == target_path &&
           target_exists_for_clean_skip( target_path, writer, exists_cache );
}

void classify_quad_bundles(
    const std::vector<quad_submap_bundle> &bundles,
    const std::function<oter_id( const tripoint_abs_omt & )> &uniform_terrain,
    const std::function<cata_path( const tripoint_abs_omt & )> &find_dirname_fn,
    const std::unordered_map<tripoint_abs_omt, mapbuffer::saved_quad_signature> &saved_hashes,
    const ccb::domains::savegame::async_save_writer *const writer_for_clean_skip,
    const bool compressed,
    std::vector<tripoint_abs_sm> &submaps_to_delete,
    std::vector<mapbuffer::prepared_quad_write> &prepared,
    std::vector<quad_serialize_job> &parallel_jobs,
    std::vector<quad_serialize_job> &serial_jobs,
    mapbuffer::quad_batch_stats *const stats )
{
    parallel_jobs.reserve( bundles.size() );
    prepared.reserve( prepared.size() + bundles.size() );
    const bool allow_clean_skip = writer_for_clean_skip != nullptr &&
                                  !writer_for_clean_skip->has_failed_entries();
    const std::size_t failed_ops =
        allow_clean_skip ? writer_for_clean_skip->inspect().failed_ops : 0U;
    std::unordered_map<std::string, bool> exists_cache;
    if( stats != nullptr ) {
        stats->total_quads = bundles.size();
    }
    for( const quad_submap_bundle &bundle : bundles ) {
        if( bundle.all_deferred && bundle.any_deferred ) {
            append_bundle_deletions( bundle, submaps_to_delete );
            if( stats != nullptr ) {
                ++stats->uniform_skipped;
            }
            continue;
        }
        const bool regenerable_uniform = bundle.all_uniform && static_cast<bool>( uniform_terrain );
        if( regenerable_uniform && !bundle.reverted_to_uniform ) {
            append_bundle_deletions( bundle, submaps_to_delete );
            if( stats != nullptr ) {
                ++stats->uniform_skipped;
            }
            continue;
        }
        if( stats != nullptr ) {
            ++stats->non_uniform_quads;
        }
        const cata_path dirname = find_dirname_fn( bundle.om_addr );
        const std::string entry_name = batch_quad_entry_name( bundle.om_addr );
        std::array<mapbuffer::saved_submap_stamp, 4> clean_slots{};
        bool clean_eligible = false;
        if( !bundle.evict && !( regenerable_uniform && bundle.reverted_to_uniform ) ) {
            capture_bundle_clean_stamps( bundle, clean_slots, clean_eligible );
        }
        if( allow_clean_skip && clean_eligible &&
            try_skip_clean_quad( bundle.om_addr, dirname, entry_name, clean_slots, saved_hashes,
                                 *writer_for_clean_skip, compressed, failed_ops, exists_cache ) ) {
            if( stats != nullptr ) {
                ++stats->skipped_clean_revision;
                ++stats->skipped_unchanged;
            }
            continue;
        }
        mapbuffer::prepared_quad_write slot;
        slot.om_addr = bundle.om_addr;
        slot.dirname = dirname;
        slot.filename = dirname / entry_name;
        slot.entry_name = entry_name;
        slot.clean_slots = clean_slots;
        slot.clean_eligible = clean_eligible;
        if( regenerable_uniform && bundle.reverted_to_uniform ) {
            append_bundle_deletions( bundle, submaps_to_delete );
            slot.remove = true;
            prepared.push_back( std::move( slot ) );
            continue;
        }

        quad_serialize_job job;
        bool parallel_safe = true;
        for( const auto &[sm_addr, sm] : bundle.entries ) {
            if( sm == nullptr ) {
                continue;
            }
            if( sm->is_deferred_mapgen() ) {
                if( bundle.evict ) {
                    submaps_to_delete.push_back( sm_addr );
                }
                continue;
            }
            if( submap_requires_serial_save( *sm ) ) {
                parallel_safe = false;
            }
            if( !sm->vehicles.empty() ) {
                job.has_vehicles = true;
            }
            job.weight += 32U * sm->vehicles.size() + sm->spawns.size() +
                          ( sm->active_items.empty() ? 0U : 4U );
            job.entries[static_cast<std::size_t>( job.entry_count++ )] = { sm_addr, sm };
            if( bundle.evict ) {
                submaps_to_delete.push_back( sm_addr );
            }
        }
        job.slot_idx = prepared.size();
        prepared.push_back( std::move( slot ) );
        if( parallel_safe ) {
            parallel_jobs.push_back( job );
        } else {
            serial_jobs.push_back( job );
        }
    }
}

void execute_quad_serialize_jobs(
    std::vector<quad_serialize_job> &parallel_jobs,
    std::vector<quad_serialize_job> &serial_jobs,
    std::vector<mapbuffer::prepared_quad_write> &prepared,
    const std::chrono::steady_clock::time_point scan_start,
    mapbuffer::quad_batch_stats *const stats )
{
    const auto t_sort0 = stats != nullptr ? std::chrono::steady_clock::now()
                         : std::chrono::steady_clock::time_point{};
    if( parallel_jobs.size() > 1U ) {
        std::sort( parallel_jobs.begin(), parallel_jobs.end(),
        []( const quad_serialize_job & a, const quad_serialize_job & b ) {
            if( a.weight != b.weight ) {
                return a.weight > b.weight;
            }
            return a.slot_idx < b.slot_idx;
        } );
    }
    const auto t_par0 = stats != nullptr ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
    auto execute_job = [&]( quad_serialize_job & job ) {
        try {
            mapbuffer::prepared_quad_write &slot = prepared[job.slot_idx];
            slot.payload = serialize_quad_entries( job.entries, job.entry_count, job.has_vehicles );
            slot.payload_hash = hash_quad_payload( slot.payload );
        } catch( const std::exception &err ) {
            job.worker_error = err.what();
        } catch( ... ) {
            job.worker_error = "unknown quad serialization error";
        }
    };
    if( parallel_jobs.size() >= kParallelQuadSerializeMinJobs ) {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( parallel_jobs.size() ),
        [&]( const int idx ) {
            execute_job( parallel_jobs[static_cast<std::size_t>( idx )] );
        } );
    } else {
        for( quad_serialize_job &job : parallel_jobs ) {
            execute_job( job );
        }
    }
    const auto t_ser0 = stats != nullptr ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
    for( const quad_serialize_job &job : parallel_jobs ) {
        if( !job.worker_error.empty() ) {
            throw std::runtime_error( job.worker_error );
        }
    }
    for( quad_serialize_job &job : serial_jobs ) {
        mapbuffer::prepared_quad_write &slot = prepared[job.slot_idx];
        slot.payload = serialize_quad_entries( job.entries, job.entry_count, job.has_vehicles );
        slot.payload_hash = hash_quad_payload( slot.payload );
    }
    if( stats != nullptr ) {
        const auto t_end = std::chrono::steady_clock::now();
        stats->scan_ms = std::chrono::duration<double, std::milli>( t_sort0 - scan_start ).count();
        stats->sort_ms = std::chrono::duration<double, std::milli>( t_par0 - t_sort0 ).count();
        stats->par_ms = std::chrono::duration<double, std::milli>( t_ser0 - t_par0 ).count();
        stats->ser_ms = std::chrono::duration<double, std::milli>( t_end - t_ser0 ).count();
        stats->par_jobs = parallel_jobs.size();
        stats->ser_jobs = serial_jobs.size();
    }
}

} // namespace

void mapbuffer::save_quad(
    const cata_path &dirname, const cata_path &filename, const tripoint_abs_omt &om_addr,
    std::list<tripoint_abs_sm> &submaps_to_delete, bool delete_after_save )
{
    saved_quad_hashes_.erase( om_addr );
    std::vector<tripoint_abs_sm> submap_addrs;
    bool all_uniform = true;
    bool reverted_to_uniform = false;
    bool all_deferred_only = false;
    inspect_quad_uniform_state( om_addr, submaps, submap_addrs, all_uniform, reverted_to_uniform,
                                &all_deferred_only );

    // An explicit storage owner may have no overmap terrain resolver. In that
    // case even uniform submaps must be persisted, because they cannot be
    // reconstructed after eviction or reload.
    if( all_deferred_only ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        return;
    }
    const bool regenerable_uniform = all_uniform && static_cast<bool>( uniform_terrain_ );
    if( regenerable_uniform && !reverted_to_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        return;
    }

    std::optional<zzip> z;
    cata_path zzip_name;
    const bool file_exists = open_quad_archive_for_write(
                                 dirname, filename, storage(), zzip_name, z );

    reverted_to_uniform = reverted_to_uniform && file_exists;
    if( regenerable_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        if( !reverted_to_uniform ) {
            return;
        }
    }

    const std::string payload = serialize_quad_submaps(
                                    submap_addrs, submaps, submaps_to_delete, delete_after_save );
    write_or_prune_quad_file( dirname, filename, zzip_name, z, payload,
                              regenerable_uniform && reverted_to_uniform );
}

std::optional<mapbuffer::prepared_quad_write> mapbuffer::prepare_quad_write(
    const cata_path &dirname, const cata_path &filename,
    const tripoint_abs_omt &om_addr, std::list<tripoint_abs_sm> &submaps_to_delete,
    bool delete_after_save )
{
    std::vector<tripoint_abs_sm> submap_addrs;
    bool all_uniform = true;
    bool reverted_to_uniform = false;
    bool all_deferred_only = false;
    inspect_quad_uniform_state( om_addr, submaps, submap_addrs, all_uniform, reverted_to_uniform,
                                &all_deferred_only );

    if( all_deferred_only ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        return std::nullopt;
    }

    const bool regenerable_uniform = all_uniform && static_cast<bool>( uniform_terrain_ );
    if( regenerable_uniform && !reverted_to_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        return std::nullopt;
    }

    prepared_quad_write prepared;
    prepared.om_addr = om_addr;
    prepared.dirname = dirname;
    prepared.filename = filename;
    prepared.entry_name = filename.get_relative_path().filename().generic_u8string();
    if( regenerable_uniform && reverted_to_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        prepared.remove = true;
        return prepared;
    }

    prepared.payload = serialize_quad_submaps(
                           submap_addrs, submaps, submaps_to_delete, delete_after_save );
    prepared.payload_hash = hash_quad_payload( prepared.payload );
    return prepared;
}

void mapbuffer::prepare_quad_writes_batch(
    const bool delete_after_save,
    const std::vector<std::reference_wrapper<const map>> &resident_maps,
    std::vector<tripoint_abs_sm> &submaps_to_delete,
    std::vector<prepared_quad_write> &prepared,
    quad_batch_stats *const stats,
    const ccb::domains::savegame::async_save_writer *const writer_for_clean_skip )
{
    const auto t0 = stats != nullptr ? std::chrono::steady_clock::now()
                    : std::chrono::steady_clock::time_point{};
    std::vector<quad_submap_bundle> bundles;
    collect_quad_bundles( submaps, delete_after_save, resident_maps, bundles );

    std::vector<quad_serialize_job> parallel_jobs;
    std::vector<quad_serialize_job> serial_jobs;
    classify_quad_bundles(
        bundles, uniform_terrain_,
    [this]( const tripoint_abs_omt & om_addr ) {
        return find_dirname( om_addr );
    },
    saved_quad_hashes_, writer_for_clean_skip, storage().compressed(),
    submaps_to_delete, prepared, parallel_jobs, serial_jobs, stats );
    execute_quad_serialize_jobs( parallel_jobs, serial_jobs, prepared, t0, stats );
}
