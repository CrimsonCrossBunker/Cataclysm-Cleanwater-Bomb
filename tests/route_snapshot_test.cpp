#include <algorithm>
#include <atomic>
#include <future>

#include "cata_catch.h"
#include "domains/creatures/monster_batch_policy.h"
#include "domains/map/route_snapshot.h"
#include "session/thread_pool.h"

static route_snapshot open_snapshot()
{
    route_snapshot snapshot;
    snapshot.min = tripoint_bub_ms( 10, 10, 0 );
    snapshot.max = tripoint_bub_ms( 18, 18, 0 );
    snapshot.start = tripoint_bub_ms( 11, 14, 0 );
    snapshot.target = tripoint_bub_ms( 17, 14, 0 );
    snapshot.max_length = 100;
    snapshot.cells.resize( 81 );
    for( auto &cell : snapshot.cells ) {
        cell.entering_cost.fill( 2 );
    }
    return snapshot;
}

TEST_CASE( "snapshot_astar_retains_neighbor_order_and_length_limit", "[pathfinding][threading]" )
{
    auto snapshot = open_snapshot();
    SECTION( "straight corridor" ) {
        const auto result = search_route_snapshot( snapshot );
        REQUIRE( result.path.size() == 6 );
        for( int i = 0; i < 6; ++i ) {
            CHECK( ( result.path[i] == tripoint_bub_ms( 12 + i, 14, 0 ) ) );
        }
    }
    SECTION( "cost over budget has no route" ) {
        snapshot.max_length = 11;
        CHECK( search_route_snapshot( snapshot ).path.empty() );
    }
    SECTION( "target is exempt from avoidance" ) {
        snapshot.cells[snapshot.index( snapshot.target )].avoid = true;
        const auto result = search_route_snapshot( snapshot );
        REQUIRE_FALSE( result.path.empty() );
        CHECK( ( result.path.back() == snapshot.target ) );
        CHECK_FALSE( result.checked_avoid[snapshot.index( snapshot.target )] );
    }
}

TEST_CASE( "snapshot_astar_records_rejected_alternatives", "[pathfinding][threading]" )
{
    auto snapshot = open_snapshot();
    const tripoint_bub_ms wall( 14, 14, 0 );
    snapshot.cells[snapshot.index( wall )].entering_cost.fill( -1 );
    const auto result = search_route_snapshot( snapshot );
    REQUIRE_FALSE( result.path.empty() );
    CHECK( std::find( result.path.begin(), result.path.end(), wall ) == result.path.end() );
    CHECK( result.checked_cost[snapshot.index( wall )] != 0 );

    snapshot.cells[snapshot.index( wall )].avoid = true;
    const auto avoided = search_route_snapshot( snapshot );
    REQUIRE_FALSE( avoided.path.empty() );
    CHECK( avoided.checked_avoid[snapshot.index( wall )] != 0 );
    CHECK( avoided.checked_cost[snapshot.index( wall )] == 0 );
}

TEST_CASE( "snapshot_astar_distinguishes_directional_obstacles", "[pathfinding][threading]" )
{
    auto snapshot = open_snapshot();
    auto &target = snapshot.cells[snapshot.index( snapshot.target )];
    target.entering_cost.fill( -2 );
    // Only entry from the tile immediately below is allowed.
    target.entering_cost[2] = 2;
    const auto result = search_route_snapshot( snapshot );
    REQUIRE( result.path.size() >= 2 );
    CHECK( ( result.path.back() == snapshot.target ) );
    CHECK( ( result.path[result.path.size() - 2] == tripoint_bub_ms( 17, 15, 0 ) ) );
    CHECK( result.checked_cost[snapshot.index( snapshot.target )] & 2 );

    target.entering_cost.fill( -1 );
    CHECK( search_route_snapshot( snapshot ).path.empty() );
}

TEST_CASE( "snapshot_astar_sparse_checks_cover_exactly_the_read_cells", "[pathfinding][threading]" )
{
    auto snapshot = open_snapshot();
    SECTION( "open terrain" ) {}
    SECTION( "avoided alternative" ) {
        snapshot.cells[snapshot.index( tripoint_bub_ms( 14, 14, 0 ) )].avoid = true;
    }
    SECTION( "unreachable target" ) {
        snapshot.cells[snapshot.index( snapshot.target )].entering_cost.fill( -1 );
    }
    SECTION( "length limit" ) {
        snapshot.max_length = 3;
    }
    const auto result = search_route_snapshot( snapshot );
    std::vector<unsigned> visits( snapshot.cells.size() );
    for( const std::size_t index : result.checked_cells ) {
        REQUIRE( index < visits.size() );
        ++visits[index];
    }
    for( std::size_t index = 0; index < visits.size(); ++index ) {
        const bool checked = result.checked_avoid[index] || result.checked_cost[index] != 0;
        CHECK( visits[index] == ( checked ? 1u : 0u ) );
    }
    CHECK( result.checked_cells.size() < snapshot.cells.size() );
}

TEST_CASE( "snapshot_astar_parallel_results_match_serial", "[pathfinding][threading]" )
{
    cata_thread_pool pool( 4 );
    std::atomic<int> worker_tasks{ 0 };
    std::vector<route_snapshot> snapshots;
    for( int i = 0; i < 128; ++i ) {
        auto snapshot = open_snapshot();
        snapshot.euclidean = i % 2 != 0;
        snapshot.cells[snapshot.index( tripoint_bub_ms( 14, 13 + i % 3, 0 ) )].entering_cost.fill( -1 );
        snapshots.push_back( std::move( snapshot ) );
    }
    std::vector<std::future<route_snapshot_result>> tasks;
    for( const auto &snapshot : snapshots ) {
        tasks.push_back( pool.submit_returning( [&snapshot, &worker_tasks]() {
            if( is_pool_worker_thread() ) {
                worker_tasks.fetch_add( 1, std::memory_order_relaxed );
            }
            return search_route_snapshot( snapshot );
        } ) );
    }
    for( std::size_t i = 0; i < tasks.size(); ++i ) {
        const auto expected = search_route_snapshot( snapshots[i] );
        const auto actual = tasks[i].get();
        CHECK( ( actual.path == expected.path ) );
        CHECK( ( actual.checked_avoid == expected.checked_avoid ) );
        CHECK( ( actual.checked_cost == expected.checked_cost ) );
        CHECK( ( actual.checked_cells == expected.checked_cells ) );
    }
    CHECK( worker_tasks.load() > 0 );
}

TEST_CASE( "snapshot_batches_preserve_complex_terrain_at_different_sizes",
           "[pathfinding][threading]" )
{
    for( int terrain = 0; terrain < 4; ++terrain ) {
        route_snapshot snapshot;
        snapshot.min = tripoint_bub_ms( 0, 0, 0 );
        snapshot.max = tripoint_bub_ms( 25, 25, 0 );
        snapshot.start = tripoint_bub_ms( 1, 1, 0 );
        snapshot.target = tripoint_bub_ms( 23, 23, 0 );
        snapshot.max_length = 1000;
        snapshot.cells.resize( 26 * 26 );
        for( int x = 0; x <= 25; ++x ) {
            for( int y = 0; y <= 25; ++y ) {
                auto &cell = snapshot.cells[snapshot.index( tripoint_bub_ms( x, y, 0 ) )];
                cell.entering_cost.fill( 2 );
                if( terrain == 1 && x % 5 == 0 && y != ( x % 10 == 0 ? 3 : 21 ) ) {
                    cell.entering_cost.fill( -1 );
                } else if( terrain == 2 ) {
                    cell.entering_cost.fill( 2 + ( x * 7 + y * 3 ) % 13 );
                } else if( terrain == 3 && x == 12 ) {
                    cell.entering_cost.fill( -1 );
                }
            }
        }
        const auto expected = search_route_snapshot( snapshot );
        CHECK( expected.path.empty() == ( terrain == 3 ) );
        for( const std::size_t count : {
                 16, 128, 512
             } ) {
            for( const std::size_t workers : {
                     1, 4
                 } ) {
                cata_thread_pool pool( workers );
                const auto chunks = monster_batch_policy::chunks( count, workers, 8, 200 );
                std::vector<route_snapshot_result> results( count );
                std::vector<std::future<void>> tasks;
                for( std::size_t chunk = 0; chunk < chunks; ++chunk ) {
                    tasks.push_back( pool.submit_returning( [ &, chunk]() {
                        for( std::size_t i = count * chunk / chunks; i < count * ( chunk + 1 ) / chunks; ++i ) {
                            results[i] = search_route_snapshot( snapshot );
                        }
                    } ) );
                }
                for( auto &task : tasks ) {
                    task.get();
                }
                for( const auto &actual : results ) {
                    CHECK( ( actual.path == expected.path ) );
                    CHECK( ( actual.checked_cost == expected.checked_cost ) );
                    CHECK( ( actual.checked_avoid == expected.checked_avoid ) );
                }
            }
        }
    }
}
