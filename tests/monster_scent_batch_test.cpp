#include "cata_catch.h"
#include "domains/creatures/monster_scent_batch.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "session/thread_pool.h"

TEST_CASE( "monster_scent_batch_rejects_changed_scent", "[monster][threading][scent]" )
{
    override_option enabled( "MULTITHREADING_ENABLED", "true" );
    clear_map();
    map &here = get_map();
    scent_map &scents = get_scent();
    scents.reset();
    const tripoint_bub_ms source( 40, 40, here.get_abs_sub().z() );
    scents.set( source, 50 );
    monster_scent_batch batch;
    // Exercise publication with an expensive observation; timing policy itself
    // is checked deterministically in monster_batch_policy_test.cpp.
    for( int i = 0; i < 64; ++i ) {
        monster_scent_batch::observe_serial( here, 1000 );
    }
    for( int x = 30; x < 62; ++x ) {
        for( int y = 30; y < 46; ++y ) {
            batch.add( tripoint_bub_ms( x, y, source.z() ) );
        }
    }
    batch.prepare( here, scents );
    const auto directions = monster_scent_batch::directions( here, scents, source, 10 );
    if( get_thread_pool().num_workers() < 2 ) {
        CHECK_FALSE( directions );
        return;
    }
    REQUIRE( directions );
    for( int x = 30; x < 62; ++x ) {
        for( int y = 30; y < 46; ++y ) {
            REQUIRE( monster_scent_batch::directions( here, scents,
                     tripoint_bub_ms( x, y, source.z() ), 10 ) );
        }
    }
    REQUIRE( directions->size() == 1 );
    CHECK( directions->front() == source );
    SECTION( "changing scent invalidates published rankings" ) {
        scents.set( source, 70 );
    }
    SECTION( "reset invalidates published rankings" ) {
        scents.reset();
    }
    SECTION( "decay invalidates published rankings" ) {
        scents.decay();
    }
    SECTION( "loading scent invalidates published rankings" ) {
        scents.deserialize( scents.serialize() );
    }
    SECTION( "shifting scent invalidates published rankings" ) {
        scents.shift( point_rel_ms( 1, 0 ) );
    }
    CHECK_FALSE( monster_scent_batch::directions( here, scents, source, 10 ) );
    scents.reset();
}

TEST_CASE( "monster_scent_batch_skips_sparse_work", "[monster][threading][scent]" )
{
    override_option enabled( "MULTITHREADING_ENABLED", "true" );
    clear_map();
    map &here = get_map();
    scent_map &scents = get_scent();
    monster_scent_batch batch;
    const tripoint_bub_ms source( 40, 40, here.get_abs_sub().z() );
    for( int x = 30; x < 70; ++x ) {
        batch.add( tripoint_bub_ms( x, 40, source.z() ) );
    }
    batch.prepare( here, scents );
    CHECK_FALSE( monster_scent_batch::directions( here, scents, source, 10 ) );
}

TEST_CASE( "scent_map_update_clamps_near_bubble_edges", "[monster][scent][regression]" )
{
    clear_map();
    map &here = get_map();
    scent_map &scents = get_scent();
    scents.reset();
    const int z = here.get_abs_sub().z();

    const tripoint_bub_ms nw_seed( 1, 1, z );
    const tripoint_bub_ms edge_seed( 38, 50, z );
    const tripoint_bub_ms se_seed( MAPSIZE_X - 2, MAPSIZE_Y - 2, z );
    scents.set( nw_seed, 500 );
    scents.set( edge_seed, 500 );
    scents.set( se_seed, 500 );

    scents.update( tripoint_bub_ms( 0, 0, z ), here );
    CHECK( scents.get( tripoint_bub_ms( 2, 1, z ) ) > 0 );

    scents.update( tripoint_bub_ms( 38, 50, z ), here );
    CHECK( scents.get( tripoint_bub_ms( 39, 50, z ) ) > 0 );

    scents.update( tripoint_bub_ms( MAPSIZE_X - 1, MAPSIZE_Y - 1, z ), here );
    CHECK( scents.get( tripoint_bub_ms( MAPSIZE_X - 3, MAPSIZE_Y - 2, z ) ) > 0 );

    const int nw_before = scents.get( nw_seed );
    const int edge_before = scents.get( edge_seed );
    const int se_before = scents.get( se_seed );
    scents.update( tripoint_bub_ms( -50, -50, z ), here );
    scents.update( tripoint_bub_ms( MAPSIZE_X + 50, MAPSIZE_Y + 50, z ), here );
    CHECK( scents.get( nw_seed ) == nw_before );
    CHECK( scents.get( edge_seed ) == edge_before );
    CHECK( scents.get( se_seed ) == se_before );

    scents.reset();
    CHECK( scents.get( nw_seed ) == 0 );
    CHECK( scents.get( edge_seed ) == 0 );
    CHECK( scents.get( se_seed ) == 0 );
}
