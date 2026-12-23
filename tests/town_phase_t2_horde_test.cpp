#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_ai_tier.h"
#include "domains/creatures/scent_map.h"
#include "domains/game/do_turn_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "sim/world/world_runtime.h"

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
    g->runtime().reset_uids();
    if( scent_map *const scents = g->runtime().scent() ) {
        scents->reset();
    }
    set_time( calendar::turn_zero + 12_hours );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
}

} // namespace

TEST_CASE( "town_phase_t2_horde_tiering_and_wake_invariants", "[town][t2][horde]" )
{
    using ccb::domains::creatures::MonsterAiTier;
    using ccb::domains::creatures::MonsterTierTurnContext;
    using ccb::domains::creatures::build_monster_tier_context;
    using ccb::domains::creatures::classify_monster_ai_tier;
    using ccb::domains::creatures::should_run_ai_this_turn;

    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    map &here = get_map();
    Character &you = get_player_character();
    const ter_id t_wall( "t_wall" );
    const ter_id t_floor( "t_floor" );
    const ter_id t_roof( "t_flat_roof" );
    const tripoint_bub_ms center( 66, 66, 0 );
    you.setpos( here, center );

    // Surround occluded distant room at (20, 20, 0) and (20, 20, -1) with opaque walls.
    for( int x = 16; x <= 26; ++x ) {
        for( int y = 16; y <= 26; ++y ) {
            const bool wall = ( x == 16 || x == 26 || y == 16 || y == 26 );
            here.ter_set( tripoint_bub_ms( x, y, 0 ), wall ? t_wall : t_floor );
            here.ter_set( tripoint_bub_ms( x, y, 1 ), wall ? t_wall : t_roof );
        }
    }
    for( int z = -1; z <= 1; ++z ) {
        here.invalidate_map_cache( z );
        ccb::domains::maps::build_map_cache( here, z, true );
    }

    monster &near_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 70, 66, 0 ) );
    near_zed.unset_dest();
    near_zed.wandf = 0;

    monster &mid_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 34, 66, 0 ) );
    for( int y = 60; y <= 72; ++y ) {
        here.ter_set( tripoint_bub_ms( 38, y, 0 ), t_wall );
        here.ter_set( tripoint_bub_ms( 38, y, 1 ), t_wall );
    }
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    mid_zed.unset_dest();
    mid_zed.wandf = 0;

    monster &deep_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 21, 21, 0 ) );
    deep_zed.unset_dest();
    deep_zed.wandf = 0;

    here.ter_set( tripoint_bub_ms( 72, 66, -1 ), t_floor );
    monster &basement_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 72, 66, -1 ) );
    basement_zed.unset_dest();
    basement_zed.wandf = 0;

    here.ter_set( tripoint_bub_ms( 22, 22, -1 ), t_floor );
    monster &far_basement_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 22, 22, -1 ) );
    far_basement_zed.unset_dest();
    far_basement_zed.wandf = 0;

    // Put time on a non-daily turn so daily_tick does not force full.
    set_time( calendar::turn_zero + 100_turns );

    const MonsterTierTurnContext ctx =
        build_monster_tier_context( g->runtime(), you, here );

    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, near_zed ) == MonsterAiTier::full );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, mid_zed ) ==
           MonsterAiTier::distant_occluded );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, deep_zed ) ==
           MonsterAiTier::deep_occluded );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, basement_zed ) ==
           MonsterAiTier::full );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, far_basement_zed ) ==
           MonsterAiTier::deep_occluded );

    // Verify exact deterministic cadence counts over 8 consecutive turns.
    int mid_runs = 0;
    int deep_runs = 0;
    for( int dt = 0; dt < 8; ++dt ) {
        set_time( calendar::turn_zero + 100_turns + time_duration::from_turns( dt ) );
        const MonsterTierTurnContext step_ctx =
            build_monster_tier_context( g->runtime(), you, here );
        if( should_run_ai_this_turn( step_ctx, mid_zed, MonsterAiTier::distant_occluded ) ) {
            ++mid_runs;
        }
        if( should_run_ai_this_turn( step_ctx, deep_zed, MonsterAiTier::deep_occluded ) ) {
            ++deep_runs;
        }
    }
    CHECK( mid_runs == 2 );
    CHECK( deep_runs == 1 );

    // Deferred special-attack cooldowns must catch up cleanly when a deferred monster wakes/acts.
    deep_zed.set_special( "bite_humanoid", 8 );
    CHECK_FALSE( deep_zed.special_available( "bite_humanoid" ) );
    for( int t = 0; t < 7; ++t ) {
        set_time( calendar::now( g->runtime() ) + 1_turns );
        you.set_moves( 0 );
        do_turn_detail::monmove( g->runtime(), you );
    }
    deep_zed.wake_ai_tier( calendar::now( g->runtime() ) + 10_turns );
    set_time( calendar::now( g->runtime() ) + 1_turns );
    you.set_moves( 0 );
    do_turn_detail::monmove( g->runtime(), you );
    CHECK( deep_zed.special_available( "bite_humanoid" ) );
    CHECK( deep_zed.ai_deferred_turns() == 0 );

    // Sound, damage, dest, dragged_foe_id, and adjacent fire must wake deep_zed immediately to full.
    deep_zed.hear_sound( deep_zed.pos_bub( here ) + point( 1, 0 ), 40, 2, false );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, deep_zed ) == MonsterAiTier::full );

    monster &dest_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 22, 21, 0 ) );
    dest_zed.unset_dest();
    dest_zed.wandf = 0;
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, dest_zed ) ==
           MonsterAiTier::deep_occluded );
    dest_zed.set_dest( here.get_abs( tripoint_bub_ms( 24, 21, 0 ) ) );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, dest_zed ) == MonsterAiTier::full );

    monster &drag_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 23, 21, 0 ) );
    drag_zed.unset_dest();
    drag_zed.wandf = 0;
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, drag_zed ) ==
           MonsterAiTier::deep_occluded );
    drag_zed.dragged_foe_id = dest_zed.uid();
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, drag_zed ) == MonsterAiTier::full );

    monster &fire_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 21, 23, 0 ) );
    fire_zed.unset_dest();
    fire_zed.wandf = 0;
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, fire_zed ) ==
           MonsterAiTier::deep_occluded );
    here.add_field( tripoint_bub_ms( 22, 23, 0 ), fd_fire, 1 );
    CHECK( classify_monster_ai_tier( ctx, g->runtime(), here, fire_zed ) == MonsterAiTier::full );

    setup_clean_test_world();
    you.setpos( here, center );
    for( int x = 16; x <= 26; ++x ) {
        for( int y = 16; y <= 26; ++y ) {
            const bool wall = ( x == 16 || x == 26 || y == 16 || y == 26 );
            here.ter_set( tripoint_bub_ms( x, y, 0 ), wall ? t_wall : t_floor );
            here.ter_set( tripoint_bub_ms( x, y, 1 ), wall ? t_wall : t_roof );
        }
    }
    here.invalidate_map_cache( 0 );
    here.invalidate_map_cache( 1 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    ccb::domains::maps::build_map_cache( here, 1, true );
    set_time( calendar::turn_zero + 100_turns );
    monster &dmg_zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 21, 21, 0 ) );
    dmg_zed.unset_dest();
    dmg_zed.wandf = 0;
    const MonsterTierTurnContext dmg_ctx0 =
        build_monster_tier_context( g->runtime(), you, here );
    CHECK( classify_monster_ai_tier( dmg_ctx0, g->runtime(), here, dmg_zed ) ==
           MonsterAiTier::deep_occluded );
    dmg_zed.apply_damage( nullptr, bodypart_id( "torso" ), 5 );
    CHECK( classify_monster_ai_tier( dmg_ctx0, g->runtime(), here, dmg_zed ) ==
           MonsterAiTier::full );

    // Fixed-seed repeatability across 24 turns.
    const std::uint64_t seed_before = 424242;
    const auto run_trace = [&]() {
        setup_clean_test_world();
        map &m = get_map();
        Character &p = get_player_character();
        p.setpos( m, center );
        for( int x = 16; x <= 26; ++x ) {
            for( int y = 16; y <= 26; ++y ) {
                const bool wall = ( x == 16 || x == 26 || y == 16 || y == 26 );
                m.ter_set( tripoint_bub_ms( x, y, 0 ), wall ? t_wall : t_floor );
                m.ter_set( tripoint_bub_ms( x, y, 1 ), wall ? t_wall : t_roof );
            }
        }
        m.ter_set( tripoint_bub_ms( 22, 22, -1 ), t_floor );
        for( int z = -1; z <= 1; ++z ) {
            m.invalidate_map_cache( z );
            ccb::domains::maps::build_map_cache( m, z, true );
        }
        g->runtime().reset_uids();
        rng_set_engine_seed( seed_before );
        std::vector<monster *> zeds;
        zeds.push_back( &spawn_test_monster( "mon_zombie", tripoint_bub_ms( 70, 66, 0 ) ) );
        zeds.push_back( &spawn_test_monster( "mon_zombie", tripoint_bub_ms( 20, 20, 0 ) ) );
        zeds.push_back( &spawn_test_monster( "mon_zombie", tripoint_bub_ms( 22, 22, -1 ) ) );
        for( monster *z : zeds ) {
            z->unset_dest();
            z->wandf = 0;
        }
        set_time( calendar::turn_zero + 200_turns );
        for( int t = 0; t < 24; ++t ) {
            set_time( calendar::now( g->runtime() ) + 1_turns );
            p.set_moves( 0 );
            get_creature_tracker().precompute_all_zones();
            do_turn_detail::monmove( g->runtime(), p );
        }
        std::vector<std::array<int, 4>> out;
        for( const monster *z : zeds ) {
            const tripoint_abs_ms pos = z->pos_abs();
            out.push_back( { pos.x(), pos.y(), pos.z(), z->get_hp() } );
        }
        return out;
    };

    const auto trace_a = run_trace();
    const auto trace_b = run_trace();
    REQUIRE( trace_a.size() == trace_b.size() );
    for( std::size_t i = 0; i < trace_a.size(); ++i ) {
        CAPTURE( i );
        CHECK( trace_a[i][0] == trace_b[i][0] );
        CHECK( trace_a[i][1] == trace_b[i][1] );
        CHECK( trace_a[i][2] == trace_b[i][2] );
        CHECK( trace_a[i][3] == trace_b[i][3] );
    }
}
