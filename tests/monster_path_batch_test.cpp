#include <array>
#include <vector>

#include "cata_catch.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_path_batch.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"

TEST_CASE( "monster_path_batch_matches_live_search_and_rejects_stale_map",
           "[monster][pathfinding][threading]" )
{
    override_option enabled( "MULTITHREADING_ENABLED", "true" );
    clear_map();
    map &here = get_map();
    const ter_str_id floor( "t_floor" );
    const ter_str_id wall( "t_wall" );
    for( int x = 35; x < 100; ++x ) {
        for( int y = 35; y < 100; ++y ) {
            here.ter_set( tripoint_bub_ms( x, y, 0 ), floor );
        }
    }
    for( int y = 50; y <= 70; ++y ) {
        here.ter_set( tripoint_bub_ms( 65, y, 0 ), wall );
    }
    std::vector<monster> owners;
    owners.reserve( 32 );
    for( int i = 0; i < 32; ++i ) {
        owners.emplace_back( here, mtype_id( "mon_feral_human_pipe" ),
                             tripoint_bub_ms( 60, 60 + i % 4, 0 ) );
    }
    const auto target = pathfinding_target::point( tripoint_bub_ms( 70, 60, 0 ) );
    // Warm the cost estimate with real serial searches, not invented timings.
    for( const monster &owner : owners ) {
        ccb::domains::maps::route( here, owner, target );
    }
    monster_path_batch batch;
    for( const monster &owner : owners ) {
        batch.add( owner, target.center );
    }
    batch.prepare( here );

    SECTION( "a sparse batch never captures speculative maps" ) {
        monster_path_batch sparse;
        for( int i = 0; i < 4; ++i ) {
            sparse.add( owners[i], target.center );
        }
        sparse.prepare( here );
        CHECK( sparse.prepared_count() == 0 );
    }
    SECTION( "unchanged inputs give the same path as the original route" ) {
        for( const monster &owner : owners ) {
            const auto original = ccb::domains::maps::route(
                                      here, owner.pos_bub(), target,
                                      owner.get_pathfinding_settings(), owner.get_path_avoid() );
            const auto prepared = monster_path_batch::take( here, owner, target );
            if( prepared ) {
                CHECK( ( *prepared == original ) );
            } else {
                CHECK( ( ccb::domains::maps::route( here, owner, target ) == original ) );
            }
            CHECK_FALSE( monster_path_batch::take( here, owner, target ) );
        }
    }
    SECTION( "an opened alternative invalidates the snapshot" ) {
        here.ter_set( tripoint_bub_ms( 65, 60, 0 ), floor );
        CHECK_FALSE( monster_path_batch::take( here, owners.front(), target ) );
    }
    SECTION( "a different destination keeps the original search" ) {
        CHECK_FALSE( monster_path_batch::take( here, owners.front(),
                                               pathfinding_target::point( tripoint_bub_ms( 71, 60, 0 ) ) ) );
    }
    SECTION( "a new ledge cannot consume a same-level snapshot" ) {
        here.ter_set( tripoint_bub_ms( 61, 60, 0 ), ter_str_id( "t_open_air" ) );
        CHECK_FALSE( monster_path_batch::take( here, owners.front(), target ) );
    }
    SECTION( "movement invalidates the old start position" ) {
        owners.front().set_pos_abs_only( here.get_abs( tripoint_bub_ms( 59, 60, 0 ) ) );
        CHECK_FALSE( monster_path_batch::take( here, owners.front(), target ) );
    }
    SECTION( "one batch serves creatures beyond both old count limits" ) {
        std::vector<monster> crowd;
        crowd.reserve( 96 );
        for( int i = 0; i < 96; ++i ) {
            crowd.emplace_back( here, mtype_id( "mon_feral_human_pipe" ),
                                tripoint_bub_ms( 60, 60 + i % 4, 0 ) );
        }
        monster_path_batch larger_batch;
        for( const monster &owner : crowd ) {
            larger_batch.add( owner, target.center );
        }
        larger_batch.prepare( here );
        CHECK( larger_batch.prepared_count() <= crowd.size() );
        CHECK( larger_batch.used_count() == 0 );
        for( const monster &owner : crowd ) {
            const auto prepared = monster_path_batch::take( here, owner, target );
            const auto expected = ccb::domains::maps::route(
                                      here, owner.pos_bub(), target,
                                      owner.get_pathfinding_settings(), owner.get_path_avoid() );
            if( prepared ) {
                CHECK( ( *prepared == expected ) );
            } else {
                CHECK( ( ccb::domains::maps::route( here, owner, target ) == expected ) );
            }
        }
        CHECK( larger_batch.used_count() == larger_batch.prepared_count() );
    }
}
