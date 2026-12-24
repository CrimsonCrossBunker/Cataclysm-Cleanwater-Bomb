#include "domains/systems/vision_preparation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <numeric>
#include <future>
#include <limits>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>

#include "domains/systems/cata_assert.h"
#include "domains/systems/profiling.h"
#include "session/thread_pool.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace
{

std::uint64_t thread_id_bits() noexcept
{
    const std::thread::id id = std::this_thread::get_id();
    static_assert( sizeof( id ) <= sizeof( std::uint64_t ),
                   "std::thread::id exceeds 64-bit token" );
    static_assert( std::is_trivially_copyable_v<std::thread::id>,
                   "std::thread::id must be trivially copyable" );
    std::uint64_t bits = 0;
    std::memcpy( &bits, &id, sizeof( id ) );
    return bits;
}

template<typename BoxT>
BoxT compute_chunk_box( const vision_preparation::snapshot &values,
                        const unsigned begin, const unsigned end ) noexcept
{
    BoxT box{};
    const int radius = MAX_VIEW_DISTANCE - values.offset_distance;
    if( radius <= 0 || begin >= end ) {
        return box;
    }
    const int oz = values.origin.z() + OVERMAP_DEPTH;
    const int ox = values.origin.x();
    const int oy = values.origin.y();
    int z_lo = OVERMAP_LAYERS;
    int z_hi = -1;
    int x_lo = MAPSIZE_X;
    int x_hi = -1;
    int y_lo = MAPSIZE_Y;
    int y_hi = -1;
    for( unsigned segment = begin; segment < end; ++segment ) {
        const bool down = values.direction == vertical_direction::DOWN ||
                          ( values.direction == vertical_direction::BOTH && segment < 8 );
        const int sz_lo = down ? std::max( 0, oz - radius ) : std::max( 0, oz );
        const int sz_hi = down ? std::min( OVERMAP_LAYERS - 1, oz ) :
                          std::min( OVERMAP_LAYERS - 1, oz + radius );
        const unsigned oct = segment & 7U;
        const int sx_lo = ( oct & 2U ) != 0 ? std::max( 0, ox - radius ) : std::max( 0, ox );
        const int sx_hi = ( oct & 2U ) != 0 ? std::min( MAPSIZE_X - 1, ox ) :
                          std::min( MAPSIZE_X - 1, ox + radius );
        const int sy_lo = ( oct & 4U ) != 0 ? std::max( 0, oy - radius ) : std::max( 0, oy );
        const int sy_hi = ( oct & 4U ) != 0 ? std::min( MAPSIZE_Y - 1, oy ) :
                          std::min( MAPSIZE_Y - 1, oy + radius );
        if( sz_lo <= sz_hi && sx_lo <= sx_hi && sy_lo <= sy_hi ) {
            z_lo = std::min( z_lo, sz_lo );
            z_hi = std::max( z_hi, sz_hi );
            x_lo = std::min( x_lo, sx_lo );
            x_hi = std::max( x_hi, sx_hi );
            y_lo = std::min( y_lo, sy_lo );
            y_hi = std::max( y_hi, sy_hi );
        }
    }
    if( z_lo <= z_hi && x_lo <= x_hi && y_lo <= y_hi ) {
        box.z_lo = z_lo;
        box.z_hi = z_hi;
        box.x_lo = x_lo;
        box.x_hi = x_hi;
        box.y_lo = y_lo;
        box.y_hi = y_hi;
    }
    return box;
}

} // namespace

namespace vision_preparation
{
bool should_prepare( int radius, double horizontal_cost_ms, unsigned workers,
                     bool owner_allows_workers )
{
    return owner_allows_workers && workers >= 2 && radius >= 32 &&
           std::isfinite( horizontal_cost_ms ) && horizontal_cost_ms >= 2.0;
}

frame::lease::lease( frame *owner, std::uint64_t generation ) :
    owner_( owner ), generation_( generation ) {}
frame::lease::lease( lease &&other ) noexcept :
    owner_( std::exchange( other.owner_, nullptr ) ), generation_( other.generation_ ) {}
frame::lease::~lease()
{
    if( owner_ ) {
        owner_->leased_ = false;
    }
}
frame::lease::operator bool() const noexcept
{
    return owner_ != nullptr;
}
frame::frame( unsigned workers ) : owner_thread_( thread_id_bits() )
{
    // Never create a nested pool from a worker. Use the caller's serial fallback.
    if( workers == 0 || is_pool_worker_thread() ) {
        return;
    }
    try {
        std::shared_ptr<cata_thread_pool> pool = get_compute_pool();
        workers_ = std::min( { workers, 4U, pool->num_workers() } );
        pool_ = std::move( pool );
    } catch( const std::system_error & ) {
        // cata_thread_pool joins partially started workers before throwing.
    } catch( const std::bad_alloc & ) {
    }
}
frame::~frame() = default;
void frame::assert_owner() const
{
    cata_assert( !is_pool_worker_thread() &&
                 ( owner_thread_ == thread_id_bits() || ccb::sim::session::on_sim_owner_thread() ) );
}
frame::lease frame::try_acquire( int radius )
{
    if( is_pool_worker_thread() && worker_count() == 0 ) {
        return lease( nullptr, 0 );
    }
    assert_owner();
    if( leased_ || worker_count() == 0 || radius < 32 ) {
        return lease( nullptr, 0 );
    }
    leased_ = true;
    used_workers_ = false;
    ready_generation_ = 0;
    cancelled_.store( false, std::memory_order_relaxed );
    return lease( this, ++generation_ );
}
snapshot &frame::capture()
{
    assert_owner();
    cata_assert( leased_ && ready_generation_ == 0 );
    if( !snapshot_ ) {
        snapshot_ = make_compute<snapshot>();
    }
    return *snapshot_;
}
static void clear_external_ptrs( snapshot &snap )
{
    snap.use_external_ptrs = false;
    snap.transparency_ptrs.fill( nullptr );
    snap.floor_ptrs.fill( nullptr );
}
bool frame::prepare( const bool capture_floor_blocked )
{
    assert_owner();
    cata_assert( leased_ && snapshot_ );
    ready_generation_ = 0;
    used_workers_ = false;
    captured_floor_blocked_ = capture_floor_blocked;
    horizontal_costs_ms_.fill( 0.0 );
    chunk_touched_out_z_.fill( 0U );
    chunk_touched_blocked_z_.fill( 0U );
    if( cancelled_.load( std::memory_order_relaxed ) ) {
        clear_external_ptrs( *snapshot_ );
        return false;
    }
    const unsigned segments = snapshot_->direction == vertical_direction::BOTH ? 16 : 8;
    const unsigned chunks = std::min( worker_count(), segments );
    prepared_chunks_ = chunks;
    std::array<std::future<void>, 4> pending;
    unsigned submitted = 0;
    bool failed = false;
    try {
        // Allocation precedes dispatch; block addresses remain stable until all
        // futures are drained, including partial-enqueue/worker exceptions.
        while( outputs_.size() < chunks ) {
            outputs_.push_back( make_compute<output>() );
        }
        if( capture_floor_blocked ) {
            while( floor_blocked_outputs_.size() < chunks ) {
                floor_blocked_outputs_.push_back( make_compute<output>() );
            }
        }
        CATA_PROFILE_SCOPE_NAMED( "vision.queue" );
        std::shared_ptr<cata_thread_pool> pool =
            std::static_pointer_cast<cata_thread_pool>( pool_ );
        for( unsigned chunk = 0; chunk < chunks; ++chunk ) {
            const unsigned begin = segments * chunk / chunks;
            const unsigned end = segments * ( chunk + 1 ) / chunks;
            const snapshot &values = *snapshot_;
            const chunk_box box = compute_chunk_box<chunk_box>( values, begin, end );
            chunk_boxes_[chunk] = box;
            output &block = *outputs_[chunk];
            output *const floor_block = capture_floor_blocked ?
                                        floor_blocked_outputs_[chunk].get() : nullptr;
            pending[submitted] = pool->submit_returning( [this, &values, &block, floor_block, begin, end, chunk,
            box]() {
                CATA_PROFILE_SCOPE_NAMED( "vision.worker_compute" );
                if( box.empty() ) {
                    return;
                }
                array_of_grids_of<float> out;
                array_of_grids_of<float> floor_blocked;
                array_of_grids_of<const float> in;
                array_of_grids_of<const bool> floors;
                for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                    out[z] = &block[z];
                    if( floor_block != nullptr ) {
                        floor_blocked[z] = &( *floor_block )[z];
                    }
                    in[z] = values.use_external_ptrs ? values.transparency_ptrs[z] :
                            &values.transparency[z];
                    floors[z] = values.use_external_ptrs ? values.floor_ptrs[z] :
                                &values.floors[z];
                }
                constexpr float neg_inf = -std::numeric_limits<float>::infinity();
                const int y_count = box.y_hi - box.y_lo + 1;
                for( int z = box.z_lo; z <= box.z_hi; ++z ) {
                    for( int x = box.x_lo; x <= box.x_hi; ++x ) {
                        std::fill_n( &block[z][x][box.y_lo], y_count, neg_inf );
                    }
                    if( floor_block != nullptr ) {
                        for( int x = box.x_lo; x <= box.x_hi; ++x ) {
                            std::fill_n( &( *floor_block )[z][x][box.y_lo], y_count, neg_inf );
                        }
                    }
                }
                const std::chrono::steady_clock::time_point start =
                    std::chrono::steady_clock::now();
                std::uint32_t touched_out = 0U;
                std::uint32_t touched_blk = 0U;
                for( unsigned segment = begin; segment < end; ++segment ) {
                    if( cancelled_.load( std::memory_order_relaxed ) ) {
                        break;
                    }
                    cast_horizontal( out, in, floors, values, segment,
                                     floor_block != nullptr ? &floor_blocked : nullptr,
                                     &touched_out, floor_block != nullptr ? &touched_blk : nullptr );
                }
                chunk_touched_out_z_[chunk] = touched_out;
                chunk_touched_blocked_z_[chunk] = touched_blk;
                horizontal_costs_ms_[chunk] = std::chrono::duration<double, std::milli>(
                                                  std::chrono::steady_clock::now() - start ).count();
            } );
            ++submitted;
        }
    } catch( ... ) {
        failed = true;
        cancelled_.store( true, std::memory_order_relaxed );
    }
    {
        CATA_PROFILE_SCOPE_NAMED( "vision.wait" );
        // Never return/rethrow with a worker still reading snapshot_/outputs_.
        for( unsigned i = 0; i < submitted; ++i ) {
            try {
                pending[i].get();
            } catch( ... ) {
                failed = true;
                cancelled_.store( true, std::memory_order_relaxed );
            }
        }
    }
    clear_external_ptrs( *snapshot_ );
    if( failed || cancelled_.load( std::memory_order_relaxed ) ) {
        return false;
    }
    used_workers_ = true;
    ready_generation_ = generation_;
    return true;
}
bool frame::apply( const array_of_grids_of<float> &out, const lease &request,
                   const array_of_grids_of<float> *floor_blocked_out,
                   std::uint32_t *out_touched_z_mask,
                   std::uint32_t *out_touched_blocked_z_mask )
{
    assert_owner();
    if( request.owner_ != this || request.generation_ != generation_ ||
        ready_generation_ != generation_ || cancelled_.load( std::memory_order_relaxed ) ) {
        return false;
    }
    if( floor_blocked_out != nullptr &&
        ( !captured_floor_blocked_ || floor_blocked_outputs_.size() < prepared_chunks_ ) ) {
        return false;
    }
    CATA_PROFILE_SCOPE_NAMED( "vision.merge" );
    std::uint32_t total_out_mask = 0U;
    std::uint32_t total_blk_mask = 0U;
    // Fixed block order retains max's left-operand treatment of ties/NaN and
    // cumulative origin/camera visibility already stored by the owner.
    for( unsigned chunk = 0; chunk < prepared_chunks_; ++chunk ) {
        const chunk_box &box = chunk_boxes_[chunk];
        if( box.empty() ) {
            continue;
        }
        const std::uint32_t out_mask = chunk_touched_out_z_[chunk];
        const std::uint32_t blk_mask = chunk_touched_blocked_z_[chunk];
        total_out_mask |= out_mask;
        total_blk_mask |= blk_mask;
        if( out_mask == 0U && ( floor_blocked_out == nullptr || blk_mask == 0U ) ) {
            continue;
        }
        const int y_lo = box.y_lo;
        const int y_count = box.y_hi - y_lo + 1;
        for( int z = box.z_lo; z <= box.z_hi; ++z ) {
            const std::uint32_t z_bit = std::uint32_t{ 1 } << z;
            if( ( out_mask & z_bit ) != 0U ) {
                const light_grid &source = ( *outputs_[chunk] )[z];
                light_grid &dst_grid = *out[z];
                for( int x = box.x_lo; x <= box.x_hi; ++x ) {
                    float *const dst = &dst_grid[x][y_lo];
                    const float *const src = &source[x][y_lo];
                    for( int i = 0; i < y_count; ++i ) {
                        dst[i] = std::max( dst[i], src[i] );
                    }
                }
            }
            if( floor_blocked_out != nullptr && ( blk_mask & z_bit ) != 0U ) {
                const light_grid &floor_source = ( *floor_blocked_outputs_[chunk] )[z];
                light_grid &wall_grid = *( *floor_blocked_out )[z];
                for( int x = box.x_lo; x <= box.x_hi; ++x ) {
                    float *const wall = &wall_grid[x][y_lo];
                    const float *const fsrc = &floor_source[x][y_lo];
                    for( int i = 0; i < y_count; ++i ) {
                        wall[i] = std::max( wall[i], fsrc[i] );
                    }
                }
            }
        }
    }
    if( out_touched_z_mask != nullptr ) {
        *out_touched_z_mask |= total_out_mask;
    }
    if( out_touched_blocked_z_mask != nullptr ) {
        *out_touched_blocked_z_mask |= total_blk_mask;
    }
    return true;
}
void frame::invalidate()
{
    assert_owner();
    ++generation_;
    ready_generation_ = 0;
}
void frame::cancel() noexcept
{
    cancelled_.store( true, std::memory_order_relaxed );
}
unsigned frame::worker_count() const
{
    return workers_;
}
bool frame::used_workers() const
{
    return used_workers_;
}
double frame::horizontal_cost_ms() const
{
    assert_owner();
    cata_assert( used_workers_ );
    return std::accumulate( horizontal_costs_ms_.begin(), horizontal_costs_ms_.end(), 0.0 );
}
} // namespace vision_preparation
