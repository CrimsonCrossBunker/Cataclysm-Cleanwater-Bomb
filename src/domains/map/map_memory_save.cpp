#include "domains/map/map_memory.h"
#include "domains/map/map_memory_internal.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/coordinate_conversions.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/zzip_stack.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

#define dbg(x) DebugLog((x),D_MMAP) << __FILE__ << ":" << __LINE__ << ": "

namespace
{

constexpr std::size_t kParallelMmRegionSerializeMinJobs = 4U;

using ccb::internal::map_memory_split::find_mm_dir;
using ccb::internal::map_memory_split::find_region_filename;
using ccb::internal::map_memory_split::kMmSize;
using ccb::internal::map_memory_split::mmr_to_sm_copy;
using ccb::internal::map_memory_split::reg_coord_pair;
using ccb::internal::map_memory_split::world_compression_enabled;

bool region_is_dirty( const mm_region &reg )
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

void retain_or_drop_mm_region(
    std::map<tripoint_abs_sm, shared_ptr_fast<mm_submap>> &submaps,
    const tripoint &regp,
    mm_region &reg,
    const rectangle<point_abs_sm> &rect_keep,
    const bool written )
{
    const tripoint_abs_sm regp_sm( mmr_to_sm_copy( regp ) );
    const half_open_rectangle<point_abs_sm> rect_reg(
        regp_sm.xy(),
        regp_sm.xy() + point( MM_REG_SIZE, MM_REG_SIZE ) );
    // Preserve distant regions too if the write failed, so save can retry.
    if( written && !rect_reg.overlaps( rect_keep ) ) {
        dbg( D_INFO ) << "Dropping mm_region " << regp << " [" << regp_sm << "]";
        return;
    }
    dbg( D_INFO ) << "Keeping mm_region " << regp << " [" << regp_sm << "]";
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

struct dirty_mm_job {
    const tripoint *regp = nullptr;
    const mm_region *reg = nullptr;
    std::shared_ptr<std::string> payload;
    std::string worker_error;
};

void serialize_dirty_mm_regions(
    const std::map<tripoint, mm_region> &regions,
    std::vector<dirty_mm_job> &jobs )
{
    jobs.reserve( regions.size() );
    for( const auto &it : regions ) {
        if( !it.second.is_empty() && region_is_dirty( it.second ) ) {
            jobs.push_back( dirty_mm_job{ &it.first, &it.second, nullptr, {} } );
        }
    }
    if( jobs.empty() ) {
        return;
    }
    auto run_job = [&]( dirty_mm_job & job ) {
        try {
            job.payload = std::make_shared<std::string>();
            job.payload->reserve( 8192U );
            JsonOut jsout( *job.payload, false );
            job.reg->serialize( jsout );
        } catch( const std::exception &err ) {
            job.payload.reset();
            job.worker_error = err.what();
        } catch( ... ) {
            job.payload.reset();
            job.worker_error = "unknown map memory serialization error";
        }
    };
    if( jobs.size() >= kParallelMmRegionSerializeMinJobs ) {
        ccb::sim::parallel_for_compute_indices(
            static_cast<int>( jobs.size() ),
        [&]( const int idx ) {
            run_job( jobs[static_cast<std::size_t>( idx )] );
        } );
    } else {
        for( dirty_mm_job &job : jobs ) {
            run_job( job );
        }
    }
    for( const dirty_mm_job &job : jobs ) {
        if( !job.worker_error.empty() ) {
            throw std::runtime_error( job.worker_error );
        }
    }
}

void collect_dirty_batch_submaps(
    const mm_region &reg,
    std::vector<std::pair<shared_ptr_fast<mm_submap>, std::uint64_t>> &out )
{
    for( size_t y = 0; y < MM_REG_SIZE; y++ ) {
        for( size_t x = 0; x < MM_REG_SIZE; x++ ) {
            if( reg.submaps[x][y] && reg.submaps[x][y]->is_dirty() ) {
                out.emplace_back( reg.submaps[x][y], reg.submaps[x][y]->dirty_revision() );
            }
        }
    }
}

bool write_mm_region_payload(
    const tripoint &regp, std::shared_ptr<std::string> mm_payload, const cata_path &dirname,
    const bool compressed, ccb::domains::savegame::ISaveWriterPort *const async_sink,
    const std::shared_ptr<zzip_stack> &z,
    std::vector<ccb::domains::savegame::zzip_entry_op> &async_stack_ops,
    std::function<void()> on_drained )
{
    const std::filesystem::path mm_filename =
        std::filesystem::u8path( find_region_filename( regp ) );
    if( compressed ) {
        if( async_sink != nullptr ) {
            async_stack_ops.push_back( { mm_filename, std::move( mm_payload ), false, false } );
            return true;
        }
        return z && z->add_file( mm_filename, *mm_payload );
    }
    if( async_sink != nullptr ) {
        return async_sink->enqueue_file_write(
                   ( dirname / mm_filename ).get_unrelative_path(),
                   std::move( mm_payload ), true, std::move( on_drained ) );
    }
    const cata_path path = dirname / mm_filename;
    const std::string descr = string_format(
                                  _( "memory map region for (%d,%d,%d)" ),
                                  regp.x, regp.y, regp.z );
    return write_to_file( path, [&]( std::ostream & fout ) -> void {
        fout.write( mm_payload->data(), static_cast<std::streamsize>( mm_payload->size() ) );
    }, descr.c_str() );
}

void record_pending_batch(
    std::vector<map_memory::pending_async_mm_batch> &pending_batches,
    std::shared_ptr<std::atomic<bool>> committed,
    const std::map<tripoint, mm_region> &regions,
    const mm_region *single_region )
{
    map_memory::pending_async_mm_batch batch;
    batch.committed = std::move( committed );
    if( single_region != nullptr ) {
        collect_dirty_batch_submaps( *single_region, batch.submaps );
    } else {
        for( const auto &it : regions ) {
            if( !it.second.is_empty() && region_is_dirty( it.second ) ) {
                collect_dirty_batch_submaps( it.second, batch.submaps );
            }
        }
    }
    pending_batches.push_back( std::move( batch ) );
}

void prune_pending_async_batches(
    std::vector<map_memory::pending_async_mm_batch> &pending_batches,
    ccb::domains::savegame::async_save_writer *const existing_writer )
{
    if( pending_batches.empty() ) {
        return;
    }
    const bool writer_idle_with_err =
        existing_writer != nullptr &&
        ( existing_writer->has_failed_entries() ||
          ( existing_writer->inspect().queued_ops == 0 &&
            existing_writer->inspect().in_flight_ops == 0 ) );
    pending_batches.erase(
        std::remove_if( pending_batches.begin(), pending_batches.end(),
    [&]( map_memory::pending_async_mm_batch & batch ) {
        if( batch.committed && batch.committed->load( std::memory_order_acquire ) ) {
            for( const auto &[sm, rev] : batch.submaps ) {
                if( sm ) {
                    sm->mark_clean_if_revision( rev );
                }
            }
            return true;
        }
        if( writer_idle_with_err ) {
            for( const auto &[sm, rev] : batch.submaps ) {
                if( sm ) {
                    sm->mark_dirty();
                }
            }
            return true;
        }
        return false;
    } ), pending_batches.end() );
}

} // namespace

bool map_memory::save( const tripoint_abs_ms &pos, const ccb::sim::WorldRuntime *world )
{
    const tripoint_abs_sm sm_center = coord_pair( pos ).sm;
    const cata_path dirname = private_store ? *private_store : find_mm_dir( world );
    if( !assure_dir_exist( dirname ) ) {
        return false;
    }
    const bool compressed = !private_store && world_compression_enabled( world );

    ccb::domains::savegame::async_save_writer *const existing_writer =
        ccb::domains::savegame::find_async_save_writer(
            const_cast<ccb::sim::WorldRuntime *>( world ) );
    prune_pending_async_batches( pending_async_batches_, existing_writer );
    clear_cache();

    dbg( D_INFO ) << "N submaps before save: " << submaps.size();
    std::map<tripoint, mm_region> regions;
    for( auto &it : submaps ) {
        const reg_coord_pair p( it.first );
        regions[p.reg].submaps[p.sm_loc.x()][p.sm_loc.y()] = it.second;
    }

    constexpr point MM_HSIZE_P = point( kMmSize / 2, kMmSize / 2 );
    rectangle<point_abs_sm> rect_keep( sm_center.xy() - MM_HSIZE_P, sm_center.xy() + MM_HSIZE_P );
    dbg( D_INFO ) << "[SAVE] Saving memory map around " << sm_center << ". Keeping submaps within " <<
                  rect_keep.p_min << "->" << rect_keep.p_max;

    // Serialize BEFORE swapping/clearing `submaps` so any exception leaves memory intact.
    std::vector<dirty_mm_job> jobs;
    serialize_dirty_mm_regions( regions, jobs );

    bool result = true;
    ccb::domains::savegame::ISaveWriterPort *const async_sink =
        ccb::domains::savegame::active_async_file_sink();
    const std::filesystem::path mmr_dict =
        ( PATH_INFO::world_base_save_path( world ) / "mmr.dict" ).get_unrelative_path();

    std::shared_ptr<zzip_stack> z;
    std::vector<ccb::domains::savegame::zzip_entry_op> async_stack_ops;
    if( compressed && async_sink == nullptr ) {
        if( existing_writer != nullptr &&
            !existing_writer->flush_path( dirname.get_unrelative_path() ) ) {
            result = false;
        }
        z = zzip_stack::load( dirname.get_unrelative_path(), mmr_dict );
    }
    std::map<tripoint_abs_sm, shared_ptr_fast<mm_submap>> next_submaps;
    std::size_t job_idx = 0;
    for( auto &it : regions ) {
        bool written = true;
        const bool dirty_region = !it.second.is_empty() && region_is_dirty( it.second );
        std::shared_ptr<std::atomic<bool>> reg_committed;
        if( dirty_region ) {
            std::function<void()> on_drained;
            if( !compressed && async_sink != nullptr ) {
                reg_committed = std::make_shared<std::atomic<bool>>( false );
                on_drained = [reg_committed]() {
                    reg_committed->store( true, std::memory_order_release );
                };
            }
            written = write_mm_region_payload(
                          it.first, std::move( jobs[job_idx++].payload ), dirname, compressed,
                          async_sink, z, async_stack_ops, std::move( on_drained ) );
            result = written && result;
        }
        if( compressed && async_sink != nullptr ) {
            continue;
        }
        if( !compressed && async_sink != nullptr && dirty_region ) {
            if( written && reg_committed ) {
                record_pending_batch( pending_async_batches_, std::move( reg_committed ),
                                      regions, &it.second );
            }
            retain_or_drop_mm_region( next_submaps, it.first, it.second, rect_keep, false );
            continue;
        }
        retain_or_drop_mm_region( next_submaps, it.first, it.second, rect_keep, written );
    }
    if( compressed && async_sink != nullptr ) {
        bool batch_queued = true;
        std::shared_ptr<std::atomic<bool>> batch_committed;
        if( !async_stack_ops.empty() ) {
            batch_committed = std::make_shared<std::atomic<bool>>( false );
            batch_queued = async_sink->enqueue_zzip_stack_batch(
                               dirname.get_unrelative_path(), mmr_dict,
                               std::move( async_stack_ops ), 3.0,
            [batch_committed]() {
                batch_committed->store( true, std::memory_order_release );
            } );
            result = batch_queued && result;
        }
        if( batch_queued && batch_committed ) {
            record_pending_batch( pending_async_batches_, std::move( batch_committed ),
                                  regions, nullptr );
        }
        for( auto &it : regions ) {
            const bool dirty_region = !it.second.is_empty() && region_is_dirty( it.second );
            retain_or_drop_mm_region( next_submaps, it.first, it.second, rect_keep, !dirty_region );
        }
    }
    submaps.swap( next_submaps );
    if( z ) {
        z->compact( 3.0 );
    }

    dbg( D_INFO ) << "[SAVE] Done.";
    dbg( D_INFO ) << "N submaps after save: " << submaps.size();
    return result;
}
