#include <cstdint>
#include <memory>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/game/do_turn_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/items/inventory.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_perception_cache.h"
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

const efftype_id eff_invisibility( "invisibility" );
const faction_id fac_free_merchants( "free_merchants" );
const faction_id fac_hells_raiders( "hells_raiders" );
const faction_id fac_old_guard( "old_guard" );
const faction_id fac_your_followers( "your_followers" );
const ter_str_id ter_floor_tile( "t_floor" );

void reset_perception_world()
{
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    clear_npcs();
    g->clear_zombies();
    clear_vehicles();
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_floor_tile );
    set_time( calendar::turn_zero + 12_hours );
    rng_set_engine_seed( 1169u );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
    avatar &you = get_avatar();
    you.setpos( get_map(), tripoint_bub_ms( 50, 50, 0 ) );
    you.set_moves( 0 );
    ccb::domains::maps::build_map_cache( get_map(), 0, false );
    get_map().update_visibility_cache( 0 );
}

npc &spawn_npc_at( const tripoint_bub_ms &pos, const faction_id &fac )
{
    npc &guy = spawn_npc( pos.xy(), "guard" );
    guy.setpos( get_map(), pos );
    guy.set_fac( fac );
    guy.set_attitude( NPCATT_NULL );
    guy.set_mission( NPC_MISSION_GUARD );
    guy.guard_pos = guy.pos_abs();
    guy.set_ai_guard_pos( guy.pos_abs() );
    guy.remove_weapon();
    guy.inventory_state().inv->clear();
    guy.set_moves( 100 );
    return guy;
}

bool live_monsters_contains( const ccb::domains::npcs::NpcTurnPerceptionCache &pc,
                             const monster *target )
{
    for( const auto &entry : pc.live_monsters ) {
        if( entry.critter == target ) {
            return true;
        }
    }
    return false;
}

bool live_npcs_contains( const ccb::domains::npcs::NpcTurnPerceptionCache &pc,
                         const npc *target )
{
    for( const auto &entry : pc.live_npcs ) {
        if( entry.guy == target ) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE( "npc_perception_cache_real_monmove_invalidation", "[npc][ai][regression]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
    const restore_on_out_of_scope restore_wind( get_weather().windspeed );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        reset_perception_world();
    } );

    reset_perception_world();
    map &here = get_map();
    avatar &you = get_avatar();

    SECTION( "same-turn death excludes dead monster and dead npc inside perception scope" ) {
        npc &observer = spawn_npc_at( tripoint_bub_ms( 60, 60, 0 ), fac_free_merchants );
        npc &ally = spawn_npc_at( tripoint_bub_ms( 58, 60, 0 ), fac_old_guard );
        monster &zed = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 63, 60, 0 ) );
        ally.set_moves( 0 );
        zed.set_moves( 0 );

        // Run a real monmove pass to warm caches cleanly.
        get_creature_tracker().precompute_all_zones();
        do_turn_detail::monmove( g->runtime(), you );
        REQUIRE( observer.get_ai_danger() > 0.0f );

        const std::uint64_t mon_rev_before = get_creature_tracker().monster_revision();
        const std::uint64_t npc_rev_before = get_creature_tracker().npc_revision();
        {
            ccb::domains::npcs::NpcTurnPerceptionScope scope( g->runtime(), here );
            ccb::domains::npcs::NpcTurnPerceptionCache *const pc =
                ccb::domains::npcs::get_active_npc_perception_cache( &g->runtime() );
            REQUIRE( pc != nullptr );
            REQUIRE( live_monsters_contains( *pc, &zed ) );
            REQUIRE( live_npcs_contains( *pc, &ally ) );

            zed.die( &here, &observer );
            ally.die( &here, &observer );
            CHECK( get_creature_tracker().monster_revision() > mon_rev_before );
            CHECK( get_creature_tracker().npc_revision() > npc_rev_before );

            scope.sync_after_npc_turn( g->runtime(), here, observer, false );
            CHECK_FALSE( live_monsters_contains( *pc, &zed ) );
            CHECK_FALSE( live_npcs_contains( *pc, &ally ) );
            observer.regen_ai_cache();
            CHECK( observer.get_ai_danger() == 0.0f );
        }
        g->cleanup_dead();
    }

    SECTION( "cross-npc hostility flip and shove inside scope rebuild snapshot" ) {
        npc &observer = spawn_npc_at( tripoint_bub_ms( 60, 60, 0 ), fac_free_merchants );
        npc &bystander = spawn_npc_at( tripoint_bub_ms( 64, 60, 0 ), fac_old_guard );
        npc &actor = spawn_npc_at( tripoint_bub_ms( 63, 60, 0 ), fac_old_guard );

        observer.regen_ai_cache();
        REQUIRE( observer.get_ai_danger() == 0.0f );

        ccb::domains::npcs::NpcTurnPerceptionScope scope( g->runtime(), here );
        // Simulate actor shoving bystander and bystander turning hostile during actor's turn.
        bystander.setpos( here, tripoint_bub_ms( 65, 60, 0 ) );
        bystander.set_fac( fac_hells_raiders );
        scope.sync_after_npc_turn( g->runtime(), here, actor, true );

        observer.regen_ai_cache();
        CHECK( observer.get_ai_danger() > 0.0f );
        CHECK( observer.get_ai_target().lock().get() == &bystander );
    }

    SECTION( "stationary monster turning hostile invalidates danger cache in monmove" ) {
        npc &observer = spawn_npc_at( tripoint_bub_ms( 60, 60, 0 ), fac_your_followers );
        observer.set_moves( 100 );
        monster &zed = spawn_test_monster( "mon_wolf", tripoint_bub_ms( 63, 60, 0 ) );
        zed.anger = 100;
        zed.friendly = -1;
        zed.set_moves( 0 );

        get_creature_tracker().precompute_all_zones();
        do_turn_detail::monmove( g->runtime(), you );
        REQUIRE( observer.get_ai_danger() == 0.0f );

        const std::uint64_t friend_rev_before = get_creature_tracker().friendliness_revision();
        zed.friendly = 0;
        CHECK( get_creature_tracker().friendliness_revision() > friend_rev_before );

        observer.set_moves( 100 );
        zed.set_moves( 0 );
        calendar::turn += 1_turns;
        get_creature_tracker().precompute_all_zones();
        do_turn_detail::monmove( g->runtime(), you );
        CHECK( observer.get_ai_danger() > 0.0f );
    }

    SECTION( "invisibility wearing off invalidates sees_player and danger cache in monmove" ) {
        npc &observer = spawn_npc_at( tripoint_bub_ms( 60, 60, 0 ), fac_free_merchants );
        npc &stalker = spawn_npc_at( tripoint_bub_ms( 63, 60, 0 ), fac_hells_raiders );
        observer.set_moves( 100 );
        stalker.set_moves( 0 );
        stalker.add_effect( eff_invisibility, 10_minutes );
        you.setpos( here, tripoint_bub_ms( 58, 60, 0 ) );
        you.add_effect( eff_invisibility, 10_minutes );

        ccb::domains::maps::build_map_cache( here, 0, false );
        get_creature_tracker().precompute_all_zones();
        do_turn_detail::monmove( g->runtime(), you );
        CHECK_FALSE( observer.sees( here, stalker ) );
        CHECK_FALSE( observer.sees( here, you ) );
        CHECK( observer.get_ai_danger() == 0.0f );

        // Remove invisibility and ensure real monmove immediately detects stalker and player.
        stalker.remove_effect( eff_invisibility );
        you.remove_effect( eff_invisibility );
        observer.set_moves( 100 );
        stalker.set_moves( 0 );
        calendar::turn += 1_turns;
        get_creature_tracker().precompute_all_zones();
        do_turn_detail::monmove( g->runtime(), you );
        CHECK( observer.sees( here, stalker ) );
        CHECK( observer.sees( here, you ) );
        CHECK( observer.get_ai_danger() > 0.0f );
    }
}
