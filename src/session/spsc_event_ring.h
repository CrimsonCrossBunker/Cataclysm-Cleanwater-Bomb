#pragma once
#ifndef CATA_SRC_SESSION_SPSC_EVENT_RING_H
#define CATA_SRC_SESSION_SPSC_EVENT_RING_H

#include <atomic>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace ccb::session
{

/**
 * Lock-free fixed-capacity single-producer single-consumer (SPSC) ring buffer.
 * Producer pushes without blocking; consumer drains without holding any lock.
 */
template<typename T, std::size_t CapacityPow2 = 256>
class SpscEventRing
{
        static_assert( ( CapacityPow2 & ( CapacityPow2 - 1 ) ) == 0 && CapacityPow2 >= 2,
                       "CapacityPow2 must be a power of two >= 2" );

    public:
        bool try_push( T &&item ) noexcept( std::is_nothrow_move_assignable_v<T> ) {
            const std::size_t head = head_.load( std::memory_order_relaxed );
            const std::size_t next = ( head + 1U ) & kMask;
            if( next == tail_.load( std::memory_order_acquire ) ) {
                return false;
            }
            ring_[head] = std::move( item );
            head_.store( next, std::memory_order_release );
            return true;
        }

        bool try_push( const T &item ) {
            const std::size_t head = head_.load( std::memory_order_relaxed );
            const std::size_t next = ( head + 1U ) & kMask;
            if( next == tail_.load( std::memory_order_acquire ) ) {
                return false;
            }
            ring_[head] = item;
            head_.store( next, std::memory_order_release );
            return true;
        }

        bool try_pop( T &out ) noexcept( std::is_nothrow_move_assignable_v<T> ) {
            const std::size_t tail = tail_.load( std::memory_order_relaxed );
            if( tail == head_.load( std::memory_order_acquire ) ) {
                return false;
            }
            out = std::move( ring_[tail] );
            tail_.store( ( tail + 1U ) & kMask, std::memory_order_release );
            return true;
        }

        template<typename Fn>
        std::size_t drain( Fn &&fn ) {
            std::size_t count = 0;
            std::size_t tail = tail_.load( std::memory_order_relaxed );
            const std::size_t head = head_.load( std::memory_order_acquire );
            while( tail != head ) {
                T item = std::move( ring_[tail] );
                tail = ( tail + 1U ) & kMask;
                tail_.store( tail, std::memory_order_release );
                fn( std::move( item ) );
                ++count;
            }
            return count;
        }

        void clear_consumer() noexcept {
            tail_.store( head_.load( std::memory_order_acquire ), std::memory_order_release );
        }

        bool empty() const noexcept {
            return head_.load( std::memory_order_acquire ) ==
                   tail_.load( std::memory_order_acquire );
        }

    private:
        static constexpr std::size_t kMask = CapacityPow2 - 1U;
        T ring_[CapacityPow2] {};
        alignas( 64 ) std::atomic<std::size_t> head_{ 0 };
        alignas( 64 ) std::atomic<std::size_t> tail_{ 0 };
};

} // namespace ccb::session

#endif // CATA_SRC_SESSION_SPSC_EVENT_RING_H
