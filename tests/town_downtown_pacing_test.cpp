#include <array>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/scent_block.h"
#include "domains/creatures/scent_map.h"
#include "domains/game/game_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "item.h"
#include "domains/items/pocket_type.h"
#include "domains/map/field.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_frontier_pregen.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/systems/vision_preparation.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/sim_thread_bridge.h"
#include "sim/world/world_runtime.h"

namespace
{

void setup_clean_pacing_world()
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

std::map<tripoint_abs_omt, om_vision_level> naive_overmap_seen(
    overmapbuffer &omb, const tripoint_abs_omt &ompos, const int dist, const bool use_trigdist )
{
    std::map<tripoint_abs_omt, om_vision_level> result;
    auto record = [&]( const tripoint_abs_omt & p, om_vision_level level ) {
        tripoint_abs_omt cur = p;
        do {
            auto &slot = result[cur];
            if( static_cast<int>( level ) > static_cast<int>( slot ) ) {
                slot = level;
            }
            --cur.z();
        } while( cur.z() >= 0 );
    };
    result[ompos] = om_vision_level::full;
    const int dist_sq = dist * dist;
    const int half_dist = dist / 2;
    for( const tripoint_abs_omt &p : points_in_radius( ompos, dist ) ) {
        const point_rel_omt delta = p.xy() - ompos.xy();
        const int h_sq = delta.x() * delta.x() + delta.y() * delta.y();
        if( ( use_trigdist && h_sq > dist_sq ) || delta == point_rel_omt() ) {
            continue;
        }
        const point_rel_omt abs_d = delta.abs();
        const int max_d = std::max( abs_d.x(), abs_d.y() );
        const float mult = use_trigdist ? std::sqrt( static_cast<float>( h_sq ) ) / max_d : 1.0f;
        float sight = static_cast<float>( dist );
        for( const tripoint_abs_omt &step : line_to( ompos, p, 0, 0 ) ) {
            if( sight < 0.0f ) {
                break;
            }
            sight -= static_cast<float>( omb.ter( step )->get_see_cost() ) * mult;
        }
        if( sight < 0.0f ) {
            continue;
        }
        const int tiles_from = rl_dist( p, ompos );
        if( tiles_from < half_dist ) {
            record( p, om_vision_level::full );
        } else if( tiles_from < dist ) {
            record( p, om_vision_level::details );
        } else if( tiles_from < dist * 2 ) {
            record( p, om_vision_level::outlines );
        } else {
            record( p, om_vision_level::vague );
        }
    }
    return result;
}

void prefill_tower_ring( const tripoint_abs_omt &center_omt, const point_abs_omt &skip_east )
{
    const tripoint_abs_sm origin = project_to<coords::sm>( center_omt ) -
                                   point( HALF_MAPSIZE, HALF_MAPSIZE );
    for( int gx = 0; gx < MAPSIZE; ++gx ) {
        for( int gy = 0; gy < MAPSIZE; ++gy ) {
            const tripoint_abs_sm sm_xy = origin + point( gx, gy );
            const tripoint_abs_omt omt_xy = project_to<coords::omt>( sm_xy );
            if( omt_xy.xy() == center_omt.xy() || omt_xy.xy() == skip_east ) {
                continue;
            }
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                overmap_buffer.ter_set( { omt_xy.xy(), z },
                                        oter_id( z == 0 ? "field" : ( z < 0 ? "solid_earth" : "open_air" ) ) );
                const tripoint_abs_sm sm_z( sm_xy.xy(), z );
                if( MAPBUFFER.get_submap_if_loaded( sm_z ) == nullptr ) {
                    MAPBUFFER.generate_uniform(
                        sm_z, ter_str_id( z == 0 ? "t_grass" : ( z < 0 ? "t_rock" : "t_open_air" ) ) );
                }
            }
        }
    }
}

bool omt_all_deferred( const tripoint_abs_omt &omt_pos )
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

bool omt_none_deferred( const tripoint_abs_omt &omt_pos )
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

struct external_vision_grids {
    std::array<vision_preparation::light_grid, OVERMAP_LAYERS> transparency{};
    std::array<vision_preparation::floor_grid, OVERMAP_LAYERS> floors{};
    array_of_grids_of<const float> in_views{};
    array_of_grids_of<const bool> floor_views{};

    explicit external_vision_grids( unsigned seed ) {
        std::mt19937 rng( seed );
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            for( int x = 0; x < MAPSIZE_X; ++x ) {
                for( int y = 0; y < MAPSIZE_Y; ++y ) {
                    const unsigned v = rng();
                    transparency[z][x][y] = v % 11 == 0 ? LIGHT_TRANSPARENCY_SOLID :
                                            v % 7 == 0 ? 0.75f : LIGHT_TRANSPARENCY_OPEN_AIR;
                    floors[z][x][y] = v % 13 == 0;
                }
            }
            in_views[z] = &transparency[z];
            floor_views[z] = &floors[z];
        }
    }
};

void check_ptrs_cleared( const vision_preparation::snapshot &snap )
{
    CHECK_FALSE( snap.use_external_ptrs );
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        CHECK( snap.transparency_ptrs[z] == nullptr );
        CHECK( snap.floor_ptrs[z] == nullptr );
    }
}

} // namespace

TEST_CASE( "town_downtown_overmap_seen_matches_naive_and_caches", "[town][pacing][overmap]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_trig( trigdist );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_pacing_world();
    } );

    setup_clean_pacing_world();
    MAPBUFFER.clear();
    clear_overmaps();
    ccb::sim::WorldRuntime &wr = g->runtime();
    overmapbuffer &omb = *wr.overmaps();

    const auto force_set_unseen = [&omb]( const tripoint_abs_omt & pt ) {
        auto pair = omb.get_om_global( pt );
        if( pair.om != nullptr ) {
            pair.om->set_seen( pair.local, om_vision_level::unseen, /*force=*/true );
        }
    };
    const int setup_radius = 20;
    // Place player right at an OM corner (180, 180) so radius crosses 4 overmaps.
    const tripoint_abs_omt base_omt( OMAPX, OMAPY, 0 );
    for( int dx = -setup_radius; dx <= setup_radius; ++dx ) {
        for( int dy = -setup_radius; dy <= setup_radius; ++dy ) {
            const point_abs_omt p = base_omt.xy() + point( dx, dy );
            const bool blocker = ( std::abs( dx ) == 3 && dy >= -2 && dy <= 2 ) ||
                                 ( dx == -2 && dy == -4 );
            omb.ter_set( { p, 0 }, oter_id( blocker ? "forest_thick" : "field" ) );
            omb.ter_set( { p, 1 }, oter_id( "open_air" ) );
        }
    }

    for( const bool use_trig : {
             false, true
         } ) {
        for( const int zlev : {
                 0, 1
             } ) {
            trigdist = use_trig;
            const tripoint_abs_omt ompos( base_omt.xy(), zlev );
            g->sim_world().u.setpos( get_map(), tripoint_bub_ms( 60, 60, zlev ) );
            g->sim_world().u.set_pos_abs_only( project_to<coords::ms>( ompos ) );
            const int dist = ccb::domains::character::overmap_modified_sight_range(
                                 g->sim_world().u, ccb::domains::game::light_level( wr, zlev ) );
            const int clr_r = std::max( setup_radius, dist + 1 );
            for( int dx = -clr_r; dx <= clr_r; ++dx ) {
                for( int dy = -clr_r; dy <= clr_r; ++dy ) {
                    for( int z = 0; z <= 1; ++z ) {
                        force_set_unseen( { base_omt.xy() + point( dx, dy ), z } );
                    }
                }
            }
            const auto expected = naive_overmap_seen( omb, ompos, dist, use_trig );
            ccb::domains::game::update_overmap_seen( wr, true );

            for( const tripoint_abs_omt &p : points_in_radius( ompos, dist ) ) {
                for( int z = 0; z <= zlev; ++z ) {
                    const tripoint_abs_omt check_pt( p.xy(), z );
                    const auto it = expected.find( check_pt );
                    const om_vision_level exp_lvl = it != expected.end() ?
                                                    it->second : om_vision_level::unseen;
                    CHECK( omb.seen( check_pt ) == exp_lvl );
                }
            }
        }
    }

    // Cache hit with force=false must skip redundant recompute; force=true and reset invalidate.
    const tripoint_abs_omt probe_pt( base_omt.xy(), 1 );
    force_set_unseen( probe_pt );
    ccb::domains::game::update_overmap_seen( wr, false );
    CHECK( omb.seen( probe_pt ) == om_vision_level::unseen );

    ccb::domains::game::update_overmap_seen( wr, true );
    CHECK( omb.seen( probe_pt ) == om_vision_level::full );
    CHECK( wr.transient_state().overmap_seen_cache_valid );

    ccb::domains::game::reset_game_state( wr );
    CHECK_FALSE( wr.transient_state().overmap_seen_cache_valid );
}

TEST_CASE( "town_downtown_char_light_cache_threshold_and_stale_sm", "[town][pacing][lightmap]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    setup_clean_pacing_world();
    set_time( calendar::turn_zero ); // Night: dark ambient so flashlight dominates.
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    avatar &you = get_avatar();

    const tripoint_bub_ms p1( 60, 60, 0 );
    const tripoint_bub_ms p2( 61, 60, 0 );
    const tripoint_bub_ms p3( 72, 60, 0 );
    you.setpos( here, p1 );

    // Without active light (> LIGHT_AMBIENT_LOW), moving must not dirty lightmap.
    ccb::domains::maps::build_map_cache( here, 0, false );
    CHECK_FALSE( here.get_cache( 0 ).lightmap_dirty );
    you.setpos( here, p2 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    CHECK_FALSE( here.get_cache( 0 ).lightmap_dirty );

    // Active flashlight must dirty lightmap on move and leave zero stale sm hotspot at old pos.
    item lamp( itype_id( "flashlight_on" ) );
    item battery( itype_id( "medium_battery_cell" ) );
    battery.ammo_set( battery.ammo_default(), 100 );
    REQUIRE( lamp.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( you.wield( lamp ) );
    REQUIRE( ccb::domains::character::active_light( you ) > LIGHT_AMBIENT_LOW );

    ccb::domains::maps::build_map_cache( here, 0, true );
    CHECK( here.get_cache( 0 ).lightmap_dirty );
    ccb::domains::maps::build_map_cache( here, 0, false );
    const float lit_at_p2 = here.ambient_light_at( p2 );
    CHECK( lit_at_p2 > LIGHT_AMBIENT_LOW );

    you.setpos( here, p3 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    CHECK( here.get_cache( 0 ).lightmap_dirty );
    ccb::domains::maps::build_map_cache( here, 0, false );
    const float moved_lm_p2 = here.get_cache( 0 ).lm[p2.x()][p2.y()].max();
    const float moved_sm_p2 = here.get_cache( 0 ).sm[p2.x()][p2.y()];
    const float lit_at_p3 = here.ambient_light_at( p3 );
    CHECK( lit_at_p3 > LIGHT_AMBIENT_LOW );

    ccb::domains::maps::set_lightmap_cache_dirty( here, 0 );
    ccb::domains::maps::generate_lightmap( here, 0 );
    CHECK( moved_lm_p2 == here.get_cache( 0 ).lm[p2.x()][p2.y()].max() );
    CHECK( moved_sm_p2 == here.get_cache( 0 ).sm[p2.x()][p2.y()] );
}

TEST_CASE( "town_downtown_vision_zero_copy_and_ptr_clear", "[town][pacing][vision][preparation]" )
{
    const restore_on_out_of_scope restore_trig( trigdist );
    const bool circular = GENERATE( false, true );
    const auto direction = GENERATE( vertical_direction::UP, vertical_direction::DOWN,
                                     vertical_direction::BOTH );
    external_vision_grids ext_a( 20261224U );
    external_vision_grids ext_b( 991234U );
    vision_preparation::frame frame( 4 );

    auto run_once = [&]( const external_vision_grids & ext ) {
        trigdist = circular;
        auto expected = std::make_unique<vision_preparation::output>();
        auto actual = std::make_unique<vision_preparation::output>();
        array_of_grids_of<float> exp_views{};
        array_of_grids_of<float> act_views{};
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            exp_views[z] = &( *expected )[z];
            act_views[z] = &( *actual )[z];
        }
        const tripoint_bub_ms origin( MAPSIZE_X / 2, MAPSIZE_Y / 2, 0 );
        cast_zlight<float, sight_calc, sight_check, accumulate_transparency>(
            exp_views, ext.in_views, ext.floor_views, origin, 0, 1.0f, direction );

        auto lease = frame.try_acquire( MAX_VIEW_DISTANCE );
        REQUIRE( lease );
        vision_preparation::snapshot &snap = frame.capture();
        snap.origin = origin;
        snap.offset_distance = 0;
        snap.numerator = 1.0f;
        snap.direction = direction;
        snap.trig_distance = circular;
        snap.use_external_ptrs = true;
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            snap.transparency_ptrs[z] = &ext.transparency[z];
            snap.floor_ptrs[z] = &ext.floors[z];
        }
        REQUIRE( frame.prepare() );
        CHECK( frame.used_workers() );
        check_ptrs_cleared( snap );
        REQUIRE( frame.apply( act_views, lease ) );
        vision_preparation::cast_vertical(
            act_views, ext.in_views, ext.floor_views, origin, 0, 1.0f, direction, circular );
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            CHECK( std::memcmp( &( *expected )[z], &( *actual )[z],
                                sizeof( ( *expected )[z] ) ) == 0 );
        }
    };

    run_once( ext_a );

    // Cancellation path must also clear external pointers before returning.
    {
        auto lease = frame.try_acquire( MAX_VIEW_DISTANCE );
        REQUIRE( lease );
        vision_preparation::snapshot &snap = frame.capture();
        snap.use_external_ptrs = true;
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            snap.transparency_ptrs[z] = &ext_a.transparency[z];
            snap.floor_ptrs[z] = &ext_a.floors[z];
        }
        frame.cancel();
        CHECK_FALSE( frame.prepare() );
        check_ptrs_cleared( snap );
    }

    // Immediate reuse with a distinct external grid must remain bit-exact.
    run_once( ext_b );
}

TEST_CASE( "town_downtown_spread_gas_respects_deferred_z", "[town][pacing][lazyz]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_pacing_world();
    } );

    setup_clean_pacing_world();
    MAPBUFFER.clear();
    clear_overmaps();
    map &here = get_map();
    const tripoint_abs_omt tower_omt( 260, 260, 0 );
    const point_abs_omt east_xy = tower_omt.xy() + point::east;
    prefill_tower_ring( tower_omt, east_xy );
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
    here.load( project_to<coords::sm>( tower_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE ), true, false );
    REQUIRE( omt_all_deferred( { tower_omt.xy(), 2 } ) );
    REQUIRE( omt_all_deferred( { east_xy, 2 } ) );

    auto box_gas_tile = [&]( const tripoint_bub_ms & p ) -> field_entry * {
        here.ter_set( p + tripoint_rel_ms::below, ter_id( "t_floor" ) );
        here.ter_set( p, ter_id( "t_floor" ) );
        for( int dx = -1; dx <= 1; ++dx )
        {
            for( int dy = -1; dy <= 1; ++dy ) {
                if( dx != 0 || dy != 0 ) {
                    here.ter_set( p + point( dx, dy ), ter_id( "t_wall" ) );
                }
            }
        }
        const field_type_id smoke( "fd_smoke" );
        here.add_field( p, smoke, 3, 0_turns, false );
        return here.get_field( p, smoke );
    };

    const tripoint_bub_ms west_gas( HALF_MAPSIZE_X + 6, HALF_MAPSIZE_Y + 6, 1 );
    const tripoint_bub_ms east_gas( HALF_MAPSIZE_X + SEEX * 2 + 6, HALF_MAPSIZE_Y + 6, 1 );
    field_entry *west_fe = box_gas_tile( west_gas );
    field_entry *east_fe = box_gas_tile( east_gas );
    REQUIRE( west_fe != nullptr );
    REQUIRE( east_fe != nullptr );

    const oter_id tower_ter( "apartments_con_tower_111_south" );
    scent_block west_sblk( tripoint_bub_sm( west_gas.x() / SEEX, west_gas.y() / SEEY, 1 ),
                           get_scent() );
    scent_block east_sblk( tripoint_bub_sm( east_gas.x() / SEEX, east_gas.y() / SEEY, 1 ),
                           get_scent() );

    // Player far away (> 12 tiles) + no TFLAG_GOES_UP: z=2 must remain deferred.
    get_player_character().setpos( here, west_gas + point( 0, 20 ) );
    for( int i = 0; i < 8; ++i ) {
        ccb::domains::maps::spread_gas( here, *west_fe, west_gas, 100, 0_turns, west_sblk, tower_ter );
    }
    CHECK( omt_all_deferred( { tower_omt.xy(), 2 } ) );

    // Real upward opening (TFLAG_GOES_UP) far from player must materialize z=2.
    here.ter_set( west_gas, ter_id( "t_stairs_up" ) );
    ccb::domains::maps::spread_gas( here, *west_fe, west_gas, 100, 0_turns, west_sblk, tower_ter );
    CHECK( omt_none_deferred( { tower_omt.xy(), 2 } ) );

    // Player within rl_dist <= 12 on east tower (even without TFLAG_GOES_UP) materializes z=2.
    get_player_character().setpos( here, east_gas + point( 4, 0 ) );
    ccb::domains::maps::spread_gas( here, *east_fe, east_gas, 100, 0_turns, east_sblk, tower_ter );
    CHECK( omt_none_deferred( { east_xy, 2 } ) );
}

TEST_CASE( "town_downtown_frontier_pregen_leading_edge", "[town][pacing][frontier]" )
{
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        MAPBUFFER.clear();
        clear_overmaps();
        get_map().load( tripoint_abs_sm::zero, false, false );
        setup_clean_pacing_world();
    } );

    setup_clean_pacing_world();
    MAPBUFFER.clear();
    clear_overmaps();
    ccb::sim::WorldRuntime &wr = g->runtime();
    const tripoint_abs_sm origin( 200, 200, 0 );
    for( int dy = -6; dy <= MAPSIZE + 6; ++dy ) {
        for( int dx = -6; dx <= MAPSIZE + 6; ++dx ) {
            const point_abs_omt omt = project_to<coords::omt>( origin.xy() + point( dx, dy ) );
            overmap_buffer.ter_set( { omt, 0 }, oter_id( "field" ) );
        }
    }
    get_map().load( origin, true, false );

    for( const point &dir : {
             point( 1, 0 ), point( -1, 0 ), point( 0, 1 ), point( 0, -1 )
         } ) {
        int generated = 0;
        for( int step = 0; step < 32; ++step ) {
            const int n = ccb::domains::maps::pregenerate_frontier_omts(
                              wr, dir.x, dir.y, true, 1, 200.0 );
            generated += n;
            if( n == 0 ) {
                break;
            }
        }
        INFO( "dir=" << dir.x << "," << dir.y );
        CHECK( generated > 0 );
        CHECK( ccb::domains::maps::pregenerate_frontier_omts( wr, dir.x, dir.y, true, 1, 200.0 ) == 0 );
    }
}

TEST_CASE( "town_downtown_sim_thread_bridge_repeat_coalescing",
           "[town][pacing][sim_thread_bridge]" )
{
    ccb::session::SimThreadBridge bridge;
    bridge.set_top_level_input_state( true, false );

    auto make_key = []( const char *action, bool ui_sync, bool repeat ) {
        ccb::sim::session::QueuedGameplayInput ev;
        ev.action = action;
        ev.requires_ui_sync = ui_sync;
        ev.is_repeat = repeat;
        return ev;
    };

    // First hot tap queues; 10 consecutive hot repeats coalesce to keep queue depth == 1.
    REQUIRE( bridge.push_gameplay_input_from_ui( make_key( "RIGHT", false, false ) ) );
    CHECK( bridge.has_queued_hot_gameplay_input() );
    for( int i = 0; i < 10; ++i ) {
        CHECK( bridge.push_gameplay_input_from_ui( make_key( "RIGHT", false, true ) ) );
    }
    ccb::sim::session::QueuedGameplayInput popped;
    REQUIRE( bridge.try_pop_gameplay_input_from_sim( popped ) );
    CHECK( popped.action == "RIGHT" );
    CHECK_FALSE( bridge.try_pop_gameplay_input_from_sim( popped ) );
    CHECK_FALSE( bridge.has_queued_hot_gameplay_input() );

    // All non-repeat hot taps are preserved.
    for( int i = 0; i < 3; ++i ) {
        REQUIRE( bridge.push_gameplay_input_from_ui( make_key( "UP", false, false ) ) );
    }
    int taps = 0;
    while( bridge.try_pop_gameplay_input_from_sim( popped ) ) {
        CHECK( popped.action == "UP" );
        ++taps;
    }
    CHECK( taps == 3 );

    // Non-hot UI/menu keys are never dropped even with hot input queued and is_repeat=true.
    REQUIRE( bridge.push_gameplay_input_from_ui( make_key( "LEFT", false, false ) ) );
    REQUIRE( bridge.push_gameplay_input_from_ui( make_key( "INVENTORY", true, false ) ) );
    REQUIRE( bridge.push_gameplay_input_from_ui( make_key( "INVENTORY", true, true ) ) );
    std::vector<std::string> actions;
    while( bridge.try_pop_gameplay_input_from_sim( popped ) ) {
        actions.push_back( popped.action );
    }
    REQUIRE( actions.size() == 3 );
    CHECK( actions[0] == "LEFT" );
    CHECK( actions[1] == "INVENTORY" );
    CHECK( actions[2] == "INVENTORY" );
}
