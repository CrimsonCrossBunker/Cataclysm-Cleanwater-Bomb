#pragma once
#ifndef CATA_SRC_SESSION_RENDER_SNAPSHOT_CHANNEL_H
#define CATA_SRC_SESSION_RENDER_SNAPSHOT_CHANNEL_H

#include <array>
#include <atomic>
#include <cstdint>

namespace ccb::session
{

/**
 * Wait-free single-producer / single-consumer triple-buffer snapshot channel.
 *
 * The producer mutates writer_buffer() freely and calls publish() to hand it
 * off via a single acq_rel atomic exchange. The consumer calls acquire_latest()
 * (also a single acq_rel atomic exchange when new data is present) and reads
 * reader_buffer() without ever blocking on or holding a mutex shared with the
 * producer.
 */
template<typename SnapshotT>
class TripleBufferChannel
{
    public:
        static constexpr std::uint8_t kIndexMask = 0x03U;
        static constexpr std::uint8_t kDirtyFlag = 0x04U;

        TripleBufferChannel() noexcept = default;

        TripleBufferChannel( const TripleBufferChannel & ) = delete;
        TripleBufferChannel &operator=( const TripleBufferChannel & ) = delete;

        SnapshotT &writer_buffer() noexcept {
            return slots_[write_idx_];
        }
        const SnapshotT &writer_buffer() const noexcept {
            return slots_[write_idx_];
        }

        std::uint64_t publish() noexcept {
            const std::uint8_t prev = middle_.exchange(
                                          static_cast<std::uint8_t>( write_idx_ | kDirtyFlag ),
                                          std::memory_order_acq_rel );
            write_idx_ = static_cast<std::uint8_t>( prev & kIndexMask );
            return published_count_.fetch_add( 1, std::memory_order_release ) + 1;
        }

        bool has_pending() const noexcept {
            return ( middle_.load( std::memory_order_acquire ) & kDirtyFlag ) != 0;
        }

        bool acquire_latest() noexcept {
            if( ( middle_.load( std::memory_order_relaxed ) & kDirtyFlag ) == 0 ) {
                return false;
            }
            const std::uint8_t prev = middle_.exchange( read_idx_, std::memory_order_acq_rel );
            read_idx_ = static_cast<std::uint8_t>( prev & kIndexMask );
            if( ( prev & kDirtyFlag ) != 0 ) {
                consumed_count_.fetch_add( 1, std::memory_order_relaxed );
                return true;
            }
            return false;
        }

        const SnapshotT &reader_buffer() const noexcept {
            return slots_[read_idx_];
        }
        SnapshotT &reader_buffer() noexcept {
            return slots_[read_idx_];
        }

        std::uint64_t published_count() const noexcept {
            return published_count_.load( std::memory_order_acquire );
        }
        std::uint64_t consumed_count() const noexcept {
            return consumed_count_.load( std::memory_order_relaxed );
        }

        void reset() noexcept {
            for( SnapshotT &slot : slots_ ) {
                slot = SnapshotT{};
            }
            read_idx_ = 0;
            write_idx_ = 1;
            middle_.store( 2U, std::memory_order_release );
            published_count_.store( 0, std::memory_order_release );
            consumed_count_.store( 0, std::memory_order_relaxed );
        }

    private:
        std::array<SnapshotT, 3> slots_{};
        std::uint8_t read_idx_ = 0;
        std::uint8_t write_idx_ = 1;
        std::atomic<std::uint8_t> middle_{ 2U };
        std::atomic<std::uint64_t> published_count_{ 0 };
        std::atomic<std::uint64_t> consumed_count_{ 0 };
};

} // namespace ccb::session

#endif // CATA_SRC_SESSION_RENDER_SNAPSHOT_CHANNEL_H
