#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/combat/explosion.h"
#include "domains/combat/teleport.h"
#include "domains/game/game_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/map/field.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_lazy_z.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/map/tinymap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/mapgen_internal.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{

void setup_clean_test_world()
{
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    g->clear_zombies();
    clear_vehicles();
    clear_avatar();
    clear_map_without_vision();
    set_time( calendar::turn_zero + 12_hours );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
}

void prefill_field_ring( const tripoint_abs_omt &center_omt,
                         const point_abs_omt *const extra_skip_omt = nullptr )
{
    const tripoint_abs_sm center_sm = project_to<coords::sm>( center_omt ) - point( HALF_MAPSIZE,
                                      HALF_MAPSIZE );
    for( int gx = 0; gx < MAPSIZE; ++gx ) {
        for( int gy = 0; gy < MAPSIZE; ++gy ) {
            const tripoint_abs_sm sm_xy = center_sm + point( gx, gy );
            const tripoint_abs_omt omt_xy = project_to<coords::omt>( sm_xy );
            if( omt_xy.xy() == center_omt.xy() ||
                ( extra_skip_omt != nullptr && omt_xy.xy() == *extra_skip_omt ) ) {
                continue;
            }
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                overmap_buffer.ter_set( { omt_xy.xy(), z },
                                        oter_id( z == 0 ? "field" : ( z < 0 ? "solid_earth" : "open_air" ) ) );
                const tripoint_abs_sm sm_z( sm_xy.xy(), z );
                if( MAPBUFFER.get_submap_if_loaded( sm_z ) == nullptr ) {
                    MAPBUFFER.generate_uniform( sm_z,
                                                ter_str_id( z == 0 ? "t_grass" : ( z < 0 ? "t_rock" : "t_open_air" ) ) );
                }
            }
        }
    }
}

bool omt_z_is_deferred( const tripoint_abs_omt &omt_pos )
{
    const tripoint_abs_sm base = project_to<coords::sm>( omt_pos );
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const submap *const sm = MAPBUFFER.get_submap_if_loaded( base + point_rel_sm{ gx, gy } );
            if( sm == nullptr || !sm->is_deferred_mapgen() ) {
                return false;
            }
        }
    }
    return true;
}

bool omt_z_has_non_deferred( const tripoint_abs_omt &omt_pos )
{
    const tripoint_abs_sm base = project_to<coords::sm>( omt_pos );
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const submap *const sm = MAPBUFFER.get_submap_if_loaded( base + point_rel_sm{ gx, gy } );
            if( sm == nullptr || sm->is_deferred_mapgen() ) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

TEST_CASE( "town_phase_t2_lazy_z_mapgen_defers_and_materializes", "[town][t2][lazyz]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();

    map &here = get_map();
    const tripoint_abs_omt tower_omt( 260, 260, 0 );
    prefill_field_ring( tower_omt );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        overmap_buffer.ter_set( { tower_omt.xy(), z }, oter_id( z < 0 ? "solid_earth" : "open_air" ) );
    }
    overmap_buffer.ter_set( { tower_omt.xy(), 0 }, oter_id( "apartments_con_tower_110_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 1 }, oter_id( "apartments_con_tower_111_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 2 }, oter_id( "apartments_con_tower_113_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 3 }, oter_id( "apartments_con_tower_112_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 4 }, oter_id( "apartments_con_tower_113_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 5 }, oter_id( "apartments_con_tower_112_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 6 }, oter_id( "apartments_con_tower_114_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 7 }, oter_id( "apartments_con_tower_115_south" ) );

    const tripoint_abs_sm load_origin =
        project_to<coords::sm>( tower_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    here.load( load_origin, true, false );

    // Z=0 and Z=+1 generated immediately; upper floors Z=+2..+7 deferred initially.
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 0 } ) );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 1 } ) );
    for( int z = 2; z <= 7; ++z ) {
        CHECK( omt_z_is_deferred( { tower_omt.xy(), z } ) );
    }

    // Write guard materializes Z=+2 before applying a terrain change.
    const tripoint_bub_ms upper_tile( HALF_MAPSIZE_X + 6, HALF_MAPSIZE_Y + 6, 2 );
    here.ter_set( upper_tile, ter_id( "t_wall" ) );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 2 } ) );
    CHECK( here.ter( upper_tile ) == ter_id( "t_wall" ) );

    // Vertical shift materializes target Z=+4 and Z=+5 proactively.
    get_player_character().setpos( here, tripoint_bub_ms( HALF_MAPSIZE_X + 6, HALF_MAPSIZE_Y + 6, 0 ) );
    REQUIRE( ccb::internal::game_split::vertical_shift( g->runtime(), 4 ) );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 4 } ) );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 5 } ) );
    CHECK( omt_z_is_deferred( { tower_omt.xy(), 7 } ) );

    // Non-bubble tinymap load materializes all remaining deferred layers (including Z=+7).
    tinymap tm( &g->runtime() );
    tm.load( tower_omt, true, false );
    for( int z = 0; z <= 7; ++z ) {
        CHECK( omt_z_has_non_deferred( { tower_omt.xy(), z } ) );
    }
}

TEST_CASE( "town_phase_t2_lazy_z_materializes_in_place_without_invalidating_maptiles",
           "[town][t2][lazyz]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();

    map &here = get_map();
    const tripoint_abs_omt tower_omt( 260, 260, 0 );
    const point_abs_omt east_xy = tower_omt.xy() + point::east;
    prefill_field_ring( tower_omt, &east_xy );
    for( const point_abs_omt &xy : {
             tower_omt.xy(), east_xy
         } ) {
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            overmap_buffer.ter_set( { xy, z }, oter_id( z < 0 ? "solid_earth" : "open_air" ) );
        }
        overmap_buffer.ter_set( { xy, 0 }, oter_id( "apartments_con_tower_110_south" ) );
        overmap_buffer.ter_set( { xy, 1 }, oter_id( "apartments_con_tower_111_south" ) );
        overmap_buffer.ter_set( { xy, 2 }, oter_id( "apartments_con_tower_113_south" ) );
        overmap_buffer.ter_set( { xy, 3 }, oter_id( "apartments_con_tower_112_south" ) );
        overmap_buffer.ter_set( { xy, 4 }, oter_id( "apartments_con_tower_113_south" ) );
        overmap_buffer.ter_set( { xy, 5 }, oter_id( "apartments_con_tower_112_south" ) );
        overmap_buffer.ter_set( { xy, 6 }, oter_id( "apartments_con_tower_114_south" ) );
        overmap_buffer.ter_set( { xy, 7 }, oter_id( "apartments_con_tower_115_south" ) );
    }

    const tripoint_abs_sm load_origin =
        project_to<coords::sm>( tower_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    here.load( load_origin, true, false );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 2 } ) );
    REQUIRE( omt_z_is_deferred( { east_xy, 2 } ) );
    REQUIRE( omt_z_is_deferred( { east_xy, 7 } ) );

    // Hold raw submap* and maptile across add_field and gas_spread_to materialization.
    const tripoint_bub_ms src_pos( HALF_MAPSIZE_X + SEEX * 2 - 1, HALF_MAPSIZE_Y + 6, 2 );
    const tripoint_bub_ms dst_pos = src_pos + tripoint_rel_ms::east;
    const submap *const src_proxy = here.unsafe_get_submap_at( src_pos );
    const submap *const dst_proxy = here.unsafe_get_submap_at( dst_pos );
    REQUIRE( src_proxy != nullptr );
    REQUIRE( dst_proxy != nullptr );
    REQUIRE( src_proxy->is_deferred_mapgen() );
    REQUIRE( dst_proxy->is_deferred_mapgen() );

    maptile src_tile = here.maptile_at( src_pos );
    maptile dst_tile = here.maptile_at( dst_pos );
    const field_type_id smoke( "fd_smoke" );
    REQUIRE( here.add_field( src_pos, smoke, 2, 0_turns, false ) );
    CHECK( here.unsafe_get_submap_at( src_pos ) == src_proxy );
    CHECK_FALSE( src_proxy->is_deferred_mapgen() );
    field_entry *src_entry = src_tile.find_field( smoke );
    REQUIRE( src_entry != nullptr );

    ccb::domains::maps::gas_spread_to( here, *src_entry, dst_tile, dst_pos );
    CHECK( here.unsafe_get_submap_at( dst_pos ) == dst_proxy );
    CHECK_FALSE( dst_proxy->is_deferred_mapgen() );
    CHECK( omt_z_has_non_deferred( { east_xy, 2 } ) );
    CHECK( dst_tile.find_field( smoke ) != nullptr );
    CHECK( here.get_field( dst_pos, smoke ) != nullptr );

    ccb::domains::maps::build_outside_cache( here, 2 );
    ccb::domains::maps::build_map_cache( here, 2, true );

    // add_tree_tops must not mutate still-deferred Z=+7 proxy submaps.
    const tripoint_rel_sm z7_grid( HALF_MAPSIZE + 2, HALF_MAPSIZE, 7 );
    const submap *const z7_proxy = here.get_submap_at_grid( z7_grid );
    REQUIRE( z7_proxy != nullptr );
    REQUIRE( z7_proxy->is_deferred_mapgen() );
    ccb::domains::maps::add_tree_tops( here, z7_grid );
    CHECK( z7_proxy->is_deferred_mapgen() );
    CHECK( z7_proxy->is_uniform() );
}

TEST_CASE( "town_phase_t3_saved_omt_restores_missing_uniform_levels_without_mapgen",
           "[town][t3][lazyz]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();

    map &here = get_map();
    const tripoint_abs_omt saved_omt( 280, 280, 0 );
    const tripoint_abs_omt fresh_omt( 284, 280, 0 );
    for( const tripoint_abs_omt &omt : {
             saved_omt, fresh_omt
         } ) {
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            overmap_buffer.ter_set( { omt.xy(), z },
                                    oter_id( z == 0 ? "field" : ( z < 0 ? "solid_earth" : "open_air" ) ) );
        }
    }

    // Fresh ungenerated OMT must still report incomplete so mapgen runs normally.
    CHECK_FALSE( ccb::domains::maps::is_omt_already_generated_for_pregen(
                     here, MAPBUFFER, fresh_omt, 0 ) );
    CHECK_FALSE( ccb::domains::maps::restore_saved_omt_missing_levels_without_mapgen(
                     here, MAPBUFFER, fresh_omt, 0 ) );

    // Saved OMT with only ground level resident and uniform upper/lower Z-levels omitted
    // must be recognized as already generated and restore uniform Z-levels directly.
    const tripoint_abs_sm base_sm = project_to<coords::sm>( saved_omt );
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            MAPBUFFER.generate_uniform( base_sm + point_rel_sm{ gx, gy }, ter_str_id( "t_grass" ) );
        }
    }
    REQUIRE( MAPBUFFER.get_submap_if_loaded( tripoint_abs_sm( base_sm.xy(), -5 ) ) == nullptr );
    REQUIRE( MAPBUFFER.get_submap_if_loaded( tripoint_abs_sm( base_sm.xy(), 5 ) ) == nullptr );

    CHECK( ccb::domains::maps::is_omt_already_generated_for_pregen(
               here, MAPBUFFER, saved_omt, 0 ) );
    CHECK( MAPBUFFER.get_submap_if_loaded( tripoint_abs_sm( base_sm.xy(), -5 ) ) == nullptr );
    CHECK( MAPBUFFER.get_submap_if_loaded( tripoint_abs_sm( base_sm.xy(), 5 ) ) == nullptr );

    REQUIRE( ccb::domains::maps::restore_saved_omt_missing_levels_without_mapgen(
                 here, MAPBUFFER, saved_omt, 0 ) );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int gx = 0; gx <= 1; ++gx ) {
            for( int gy = 0; gy <= 1; ++gy ) {
                CHECK( MAPBUFFER.get_submap_if_loaded(
                           tripoint_abs_sm( base_sm.xy() + point( gx, gy ), z ) ) != nullptr );
            }
        }
    }
}

TEST_CASE( "town_phase_t2_lazy_z_materializes_on_bash_explosion_falling_and_save_reload",
           "[town][t2][lazyz]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();

    map &here = get_map();
    const tripoint_abs_omt tower_omt( 264, 264, 0 );
    prefill_field_ring( tower_omt );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        overmap_buffer.ter_set( { tower_omt.xy(), z }, oter_id( z < 0 ? "solid_earth" : "open_air" ) );
    }
    overmap_buffer.ter_set( { tower_omt.xy(), 0 }, oter_id( "apartments_con_tower_110_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 1 }, oter_id( "apartments_con_tower_111_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 2 }, oter_id( "apartments_con_tower_113_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 3 }, oter_id( "apartments_con_tower_112_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 4 }, oter_id( "apartments_con_tower_113_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 5 }, oter_id( "apartments_con_tower_112_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 6 }, oter_id( "apartments_con_tower_114_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 7 }, oter_id( "apartments_con_tower_115_south" ) );

    const tripoint_abs_sm load_origin =
        project_to<coords::sm>( tower_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    here.load( load_origin, true, false );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 2 } ) );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 3 } ) );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 4 } ) );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 5 } ) );

    // (a) Bash materializes deferred Z=+2.
    const tripoint_bub_ms bash_pt( HALF_MAPSIZE_X + 6, HALF_MAPSIZE_Y + 6, 2 );
    ccb::domains::maps::bash( here, bash_pt, 40 );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 2 } ) );

    // (b) Explosion materializes deferred Z=+3.
    const tripoint_bub_ms exp_pt( HALF_MAPSIZE_X + 6, HALF_MAPSIZE_Y + 6, 3 );
    explosion_handler::explosion( nullptr, &here, exp_pt, 30.0f );
    explosion_handler::process_explosions( g->runtime() );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 3 } ) );

    // (c) Dropping through open air on Z=+5 materializes deferred Z=+4 below.
    const tripoint_bub_ms fall_pt( HALF_MAPSIZE_X + 8, HALF_MAPSIZE_Y + 8, 5 );
    here.furn_set( fall_pt, furn_str_id::NULL_ID() );
    here.ter_set( fall_pt, ter_id( "t_open_air" ) );
    REQUIRE( omt_z_has_non_deferred( { tower_omt.xy(), 5 } ) );
    ccb::domains::maps::drop_everything( here, fall_pt );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 4 } ) );

    // (d) Save/reload roundtrip keeps materialized edit and does not corrupt deferred upper layers.
    const tripoint_bub_ms edit_pt( HALF_MAPSIZE_X + 5, HALF_MAPSIZE_Y + 5, 2 );
    here.ter_set( edit_pt, ter_id( "t_concrete_wall" ) );
    const tripoint_abs_ms edit_abs = here.get_abs( edit_pt );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 7 } ) );
    const tripoint_abs_sm edit_sm = project_to<coords::sm>( edit_abs );
    MAPBUFFER.save( false );
    MAPBUFFER.clear();
    here.load( load_origin, false, false );
    const submap *const reloaded = MAPBUFFER.lookup_submap( edit_sm );
    REQUIRE( reloaded != nullptr );
    CHECK( here.ter( edit_pt ) == ter_id( "t_concrete_wall" ) );
    CHECK( reloaded->get_ter( project_to<coords::sm>( edit_abs ) == edit_sm ?
                              point_sm_ms( edit_abs.x() - edit_sm.x() * SEEX,
                                           edit_abs.y() - edit_sm.y() * SEEY ) :
                              point_sm_ms::zero ) == ter_id( "t_concrete_wall" ) );
}

TEST_CASE( "town_phase_t2_lazy_z_transparent_shaft_cascades_and_teleport_materializes",
           "[town][t2][lazyz]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        ccb::internal::mapgen_split::queued_points.clear();
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();

    map &here = get_map();
    const tripoint_abs_omt shaft_omt( 270, 270, 0 );
    prefill_field_ring( shaft_omt );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        overmap_buffer.ter_set( { shaft_omt.xy(), z },
                                oter_id( z < 0 ? "solid_earth" : "open_air" ) );
    }
    overmap_buffer.ter_set( { shaft_omt.xy(), 0 }, oter_id( "LIXA_surface_2a_north" ) );
    overmap_buffer.ter_set( { shaft_omt.xy(), -1 }, oter_id( "LIXA_stairshaft_1c_north" ) );
    overmap_buffer.ter_set( { shaft_omt.xy(), -2 }, oter_id( "LIXA_stairshaft_2c_north" ) );
    overmap_buffer.ter_set( { shaft_omt.xy(), -3 }, oter_id( "LIXA_workfloor_2a_north" ) );

    const tripoint_abs_sm load_origin =
        project_to<coords::sm>( shaft_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    here.load( load_origin, true, false );

    // Transparent shaft floor must cascade downward across deferred underground levels.
    CHECK( omt_z_has_non_deferred( { shaft_omt.xy(), 0 } ) );
    CHECK( omt_z_has_non_deferred( { shaft_omt.xy(), -1 } ) );
    CHECK( omt_z_has_non_deferred( { shaft_omt.xy(), -2 } ) );
    CHECK( omt_z_has_non_deferred( { shaft_omt.xy(), -3 } ) );

    // Reloading with only z=0 resident (transparent shaft floor) must cascade missing levels.
    const tripoint_abs_omt saved_shaft_omt( 274, 270, 0 );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        overmap_buffer.ter_set( { saved_shaft_omt.xy(), z },
                                oter_id( z < 0 ? "solid_earth" : "open_air" ) );
    }
    overmap_buffer.ter_set( { saved_shaft_omt.xy(), 0 }, oter_id( "LIXA_surface_2a_north" ) );
    overmap_buffer.ter_set( { saved_shaft_omt.xy(), -1 }, oter_id( "LIXA_stairshaft_1c_north" ) );
    overmap_buffer.ter_set( { saved_shaft_omt.xy(), -2 }, oter_id( "LIXA_stairshaft_2c_north" ) );
    overmap_buffer.ter_set( { saved_shaft_omt.xy(), -3 }, oter_id( "LIXA_workfloor_2a_north" ) );
    const tripoint_abs_sm saved_shaft_sm = project_to<coords::sm>( saved_shaft_omt );
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            MAPBUFFER.generate_uniform( saved_shaft_sm + point_rel_sm{ gx, gy },
                                        ter_str_id( "t_infinite_shaft_rooved" ) );
        }
    }
    REQUIRE( ccb::domains::maps::restore_saved_omt_missing_levels_without_mapgen(
                 here, MAPBUFFER, saved_shaft_omt, 0 ) );
    CHECK( omt_z_has_non_deferred( { saved_shaft_omt.xy(), -1 } ) );
    CHECK( omt_z_has_non_deferred( { saved_shaft_omt.xy(), -2 } ) );
    CHECK( omt_z_has_non_deferred( { saved_shaft_omt.xy(), -3 } ) );

    // map::rotate must rotate queued_points once and preserve unrelated OMTs and Z-levels.
    tinymap rot_map( &g->runtime() );
    rot_map.load( shaft_omt, false, false );
    const tripoint_abs_ms local_pt = rot_map.get_abs( tripoint_omt_ms( 6, 1, 0 ) );
    const tripoint_abs_ms other_z_pt = rot_map.get_abs( tripoint_omt_ms( 6, 1, -3 ) );
    const tripoint_abs_ms other_pt =
        project_to<coords::ms>( tripoint_abs_omt( shaft_omt.xy() + point( 5, 5 ), 0 ) );
    ccb::internal::mapgen_split::queued_points.clear();
    ccb::internal::mapgen_split::queued_points["target"] = local_pt;
    ccb::internal::mapgen_split::queued_points["other_z"] = other_z_pt;
    ccb::internal::mapgen_split::queued_points["other"] = other_pt;
    ccb::domains::maps::rotate( *rot_map.cast_to_map(), 1 );
    const tripoint_abs_ms expected_pt =
        rot_map.get_abs( tripoint_omt_ms( point_omt_ms( 6, 1 ).rotate( 1, { SEEX * 2, SEEY * 2 } ), 0 ) );
    CHECK( ccb::internal::mapgen_split::queued_points.count( "other" ) == 1 );
    CHECK( ccb::internal::mapgen_split::queued_points["other"] == other_pt );
    CHECK( ccb::internal::mapgen_split::queued_points.count( "other_z" ) == 1 );
    CHECK( ccb::internal::mapgen_split::queued_points["other_z"] == other_z_pt );
    CHECK( ccb::internal::mapgen_split::queued_points["target"] == expected_pt );

    // teleport_to_point must materialize a deferred lazy-Z destination before collision check.
    const tripoint_abs_omt tower_omt( 290, 290, 0 );
    prefill_field_ring( tower_omt );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        overmap_buffer.ter_set( { tower_omt.xy(), z },
                                oter_id( z < 0 ? "solid_earth" : "open_air" ) );
    }
    overmap_buffer.ter_set( { tower_omt.xy(), 0 }, oter_id( "apartments_con_tower_110_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 1 }, oter_id( "apartments_con_tower_111_south" ) );
    overmap_buffer.ter_set( { tower_omt.xy(), 2 }, oter_id( "apartments_con_tower_113_south" ) );
    const tripoint_abs_sm tower_load =
        project_to<coords::sm>( tower_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    here.load( tower_load, true, false );
    REQUIRE( omt_z_is_deferred( { tower_omt.xy(), 2 } ) );
    const tripoint_bub_ms dest_bub( HALF_MAPSIZE_X + 6, HALF_MAPSIZE_Y + 6, 2 );
    CHECK( teleport::teleport_to_point(
               get_player_character(), dest_bub, false, false, false, true, false ) );
    CHECK( omt_z_has_non_deferred( { tower_omt.xy(), 2 } ) );
}
