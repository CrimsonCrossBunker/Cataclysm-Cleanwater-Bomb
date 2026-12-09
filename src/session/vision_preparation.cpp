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
    cata_assert( owner_thread_ == thread_id_bits() );
}
frame::lease frame::try_acquire( int radius )
{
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
bool frame::prepare( const bool capture_floor_blocked )
{
    assert_owner();
    cata_assert( leased_ && snapshot_ );
    ready_generation_ = 0;
    used_workers_ = false;
    captured_floor_blocked_ = capture_floor_blocked;
    horizontal_costs_ms_.fill( 0.0 );
    if( cancelled_.load( std::memory_order_relaxed ) ) {
        return false;
    }
    const unsigned segments = snapshot_->direction == vertical_direction::BOTH ? 16 : 8;
    const unsigned chunks = std::min( worker_count(), segments );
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
            output &block = *outputs_[chunk];
            output *const floor_block = capture_floor_blocked ?
                                        floor_blocked_outputs_[chunk].get() : nullptr;
            pending[submitted] = pool->submit_returning( [this, &values, &block, floor_block, begin, end, chunk]() {
                CATA_PROFILE_SCOPE_NAMED( "vision.worker_compute" );
                array_of_grids_of<float> out;
                array_of_grids_of<float> floor_blocked;
                array_of_grids_of<const float> in;
                array_of_grids_of<const bool> floors;
                for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                    for( int x = 0; x < MAPSIZE_X; ++x ) {
                        for( int y = 0; y < MAPSIZE_Y; ++y ) {
                            block[z][x][y] = -std::numeric_limits<float>::infinity();
                            if( floor_block != nullptr ) {
                                ( *floor_block )[z][x][y] = -std::numeric_limits<float>::infinity();
                            }
                        }
                    }
                    out[z] = &block[z];
                    if( floor_block != nullptr ) {
                        floor_blocked[z] = &( *floor_block )[z];
                    }
                    in[z] = &values.transparency[z];
                    floors[z] = &values.floors[z];
                }
                const std::chrono::steady_clock::time_point start =
                    std::chrono::steady_clock::now();
                for( unsigned segment = begin; segment < end; ++segment ) {
                    if( cancelled_.load( std::memory_order_relaxed ) ) {
                        break;
                    }
                    cast_horizontal( out, in, floors, values, segment,
                                     floor_block != nullptr ? &floor_blocked : nullptr );
                }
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
    if( failed || cancelled_.load( std::memory_order_relaxed ) ) {
        return false;
    }
    used_workers_ = true;
    ready_generation_ = generation_;
    return true;
}
bool frame::apply( const array_of_grids_of<float> &out, const lease &request,
                   const array_of_grids_of<float> *floor_blocked_out )
{
    assert_owner();
    if( request.owner_ != this || request.generation_ != generation_ ||
        ready_generation_ != generation_ || cancelled_.load( std::memory_order_relaxed ) ) {
        return false;
    }
    if( floor_blocked_out != nullptr &&
        ( !captured_floor_blocked_ || floor_blocked_outputs_.size() < worker_count() ) ) {
        return false;
    }
    CATA_PROFILE_SCOPE_NAMED( "vision.merge" );
    // Fixed block order retains max's left-operand treatment of ties/NaN and
    // cumulative origin/camera visibility already stored by the owner.
    for( unsigned chunk = 0; chunk < worker_count(); ++chunk ) {
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            const light_grid &source = ( *outputs_[chunk] )[z];
            const light_grid *floor_source = floor_blocked_out != nullptr ?
                                             &( *floor_blocked_outputs_[chunk] )[z] : nullptr;
            for( int x = 0; x < MAPSIZE_X; ++x ) {
                for( int y = 0; y < MAPSIZE_Y; ++y ) {
                    ( *out[z] )[x][y] = std::max( ( *out[z] )[x][y], source[x][y] );
                    if( floor_source != nullptr ) {
                        float &wall = ( *( *floor_blocked_out )[z] )[x][y];
                        wall = std::max( wall, ( *floor_source )[x][y] );
                    }
                }
            }
        }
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
