#include "session/render_snapshot_channel.h"

#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace
{

struct test_render_snapshot {
    std::uint64_t seq = 0;
    std::uint64_t checksum = 0;
    std::array<std::uint64_t, 8> payload{};
    std::vector<int> dynamic_tiles;
    std::string label;
};

void fill_snapshot( test_render_snapshot &snap, const std::uint64_t seq )
{
    snap.seq = seq;
    std::uint64_t sum = seq * 0x9e3779b97f4a7c15ULL;
    for( std::size_t i = 0; i < snap.payload.size(); ++i ) {
        snap.payload[i] = seq * ( i + 3 ) + i;
        sum ^= snap.payload[i] + 0x517cc1b727220a95ULL;
    }
    snap.dynamic_tiles.resize( static_cast<std::size_t>( ( seq % 16 ) + 1 ) );
    for( std::size_t i = 0; i < snap.dynamic_tiles.size(); ++i ) {
        snap.dynamic_tiles[i] = static_cast<int>( seq + i );
        sum ^= static_cast<std::uint64_t>( snap.dynamic_tiles[i] ) * 31ULL;
    }
    snap.label = "frame_" + std::to_string( seq );
    snap.checksum = sum;
}

void verify_snapshot( const test_render_snapshot &snap )
{
    std::uint64_t sum = snap.seq * 0x9e3779b97f4a7c15ULL;
    for( std::size_t i = 0; i < snap.payload.size(); ++i ) {
        assert( snap.payload[i] == snap.seq * ( i + 3 ) + i );
        sum ^= snap.payload[i] + 0x517cc1b727220a95ULL;
    }
    assert( snap.dynamic_tiles.size() == static_cast<std::size_t>( ( snap.seq % 16 ) + 1 ) );
    for( std::size_t i = 0; i < snap.dynamic_tiles.size(); ++i ) {
        assert( snap.dynamic_tiles[i] == static_cast<int>( snap.seq + i ) );
        sum ^= static_cast<std::uint64_t>( snap.dynamic_tiles[i] ) * 31ULL;
    }
    assert( snap.label == "frame_" + std::to_string( snap.seq ) );
    assert( snap.checksum == sum );
}

void test_single_threaded_lifecycle()
{
    ccb::session::TripleBufferChannel<test_render_snapshot> ch;
    assert( !ch.has_pending() );
    assert( !ch.acquire_latest() );
    assert( ch.published_count() == 0 );
    assert( ch.consumed_count() == 0 );

    fill_snapshot( ch.writer_buffer(), 1 );
    assert( ch.publish() == 1 );
    assert( ch.has_pending() );

    // Overwrite unpublished middle slot before consumer reads.
    fill_snapshot( ch.writer_buffer(), 2 );
    assert( ch.publish() == 2 );
    assert( ch.has_pending() );

    assert( ch.acquire_latest() );
    verify_snapshot( ch.reader_buffer() );
    assert( ch.reader_buffer().seq == 2 );
    assert( !ch.has_pending() );
    assert( !ch.acquire_latest() );
    assert( ch.consumed_count() == 1 );

    ch.reset();
    assert( !ch.has_pending() );
    assert( ch.published_count() == 0 );
    assert( ch.reader_buffer().seq == 0 );
}

void test_concurrent_wait_free_spsc()
{
    constexpr std::uint64_t kTotalPublishes = 120000;
    ccb::session::TripleBufferChannel<test_render_snapshot> ch;
    std::atomic<bool> producer_done{ false };
    std::uint64_t last_seen_seq = 0;
    std::uint64_t samples_checked = 0;

    std::thread producer( [&]() {
        for( std::uint64_t seq = 1; seq <= kTotalPublishes; ++seq ) {
            fill_snapshot( ch.writer_buffer(), seq );
            ch.publish();
        }
        producer_done.store( true, std::memory_order_release );
    } );

    while( !producer_done.load( std::memory_order_acquire ) || ch.has_pending() ) {
        if( ch.acquire_latest() ) {
            const test_render_snapshot &snap = ch.reader_buffer();
            verify_snapshot( snap );
            assert( snap.seq > last_seen_seq );
            last_seen_seq = snap.seq;
            ++samples_checked;
        }
    }

    producer.join();
    if( ch.acquire_latest() ) {
        verify_snapshot( ch.reader_buffer() );
        assert( ch.reader_buffer().seq >= last_seen_seq );
        last_seen_seq = ch.reader_buffer().seq;
        ++samples_checked;
    }
    assert( ch.published_count() == kTotalPublishes );
    assert( last_seen_seq == kTotalPublishes );
    assert( samples_checked > 0 );
}

} // namespace

int main()
{
    test_single_threaded_lifecycle();
    test_concurrent_wait_free_spsc();
    std::cout << "render_snapshot_channel_test passed\n";
    return 0;
}
