#include <array>
#include <sstream>
#include <string>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/combat/kill_statistics.h"
#include "domains/combat/kill_tracker.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/missions/mission.h"
#include "session/multiplayer/mp_client_conn.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "domains/systems/rng.h"
#include "rng_helpers.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"

static const mtype_id mon_lieutenant_shadow( "mon_lieutenant_shadow" );
static const mtype_id mon_zombie( "mon_zombie" );
static const mtype_id mon_zombie_child( "mon_zombie_child" );
static const species_id species_ZOMBIE( "ZOMBIE" );
static const mission_type_id test_mission( "TEST_MISSION_GENERIC_REWARD" );

TEST_CASE( "kill_credit_separates_remote_players_from_native_followers", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    npc &follower = spawn_npc( point_bub_ms( 28, 25 ), "test_talker" );
    clear_character( remote, true );
    remote.setpos( get_map(), tripoint_bub_ms( 25, 25, 0 ) );
    clear_character( follower, true );
    follower.setpos( get_map(), tripoint_bub_ms( 28, 25, 0 ) );
    const restore_on_out_of_scope restore_followers(
        ccb::domains::character::follower_ids( host ) );
    const bool previous_client = cata_mp::is_client_mode();
    cata_mp::set_client_mode( false );
    const on_out_of_scope cleanup( [&]() {
        cata_mp::set_client_mode( previous_client );
        ccb::domains::character::get_kill_statistics( host ).clear();
        clear_npcs();
    } );
    remote.set_value( "mp_proxy", "1" );
    g->add_npc_follower( remote.getID() );
    g->add_npc_follower( follower.getID() );
    ccb::domains::character::get_kill_statistics( host ).clear();
    const int host_xp = host.identity().kill_xp;
    const int remote_xp = remote.identity().kill_xp;
    const int follower_xp = follower.identity().kill_xp;
    kill_tracker collector;
    g->runtime().events()->subscribe( &collector );
    for( Character *killer : std::array<Character *, 3> { &host, &remote, &follower } ) {
        collector.notify( cata::event::make<event_type::character_kills_monster>(
                              killer->getID(), mon_zombie, 17 ) );
    }
    CHECK( ccb::domains::character::get_kill_statistics( host ).kill_count( mon_zombie ) == 2 );
    CHECK( ccb::domains::character::get_kill_statistics( remote ).kill_count( mon_zombie ) == 1 );
    CHECK( ccb::domains::character::get_kill_statistics( follower ).kill_count( mon_zombie ) == 1 );
    CHECK( g->get_kill_tracker().monster_kill_count() == 2 );
    CHECK( host.identity().kill_xp == host_xp + 17 );
    CHECK( remote.identity().kill_xp == remote_xp + 17 );
    CHECK( follower.identity().kill_xp == follower_xp + 17 );
    collector.notify( cata::event::make<event_type::character_kills_character>(
                          remote.getID(), character_id( 700019 ), std::string( "Victim" ),
                          std::string( "test_talker" ) ) );
    CHECK( ccb::domains::character::get_kill_statistics( remote ).npc_kill_count() == 1 );
    CHECK( ccb::domains::character::get_kill_statistics( host ).npc_kill_count() == 0 );
    CHECK( remote.identity().kill_xp == remote_xp + 27 );
    cata_mp::set_client_mode( true );
    collector.notify( cata::event::make<event_type::character_kills_monster>(
                          host.getID(), mon_zombie, 17 ) );
    CHECK( ccb::domains::character::get_kill_statistics( host ).monster_kill_count() == 2 );
    CHECK( host.identity().kill_xp == host_xp + 17 );
}

TEST_CASE( "kill_mission_thresholds_and_progress_use_the_assigned_character",
           "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( remote, true );
    remote.setpos( get_map(), tripoint_bub_ms( 25, 25, 0 ) );
    remote.set_value( "mp_proxy", "1" );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        ccb::domains::character::get_kill_statistics( host ).clear();
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( test_mission.obj() );
    const restore_on_out_of_scope restore_goal( definition.goal );
    const restore_on_out_of_scope restore_count( definition.monster_kill_goal );
    const restore_on_out_of_scope restore_type( definition.monster_type );
    const restore_on_out_of_scope restore_species( definition.monster_species );
    definition.goal = GENERATE( MGOAL_KILL_MONSTER_TYPE, MGOAL_KILL_MONSTER_SPEC );
    definition.monster_kill_goal = 2;
    definition.monster_type = mon_zombie;
    definition.monster_species = species_id( "ZOMBIE" );
    ccb::domains::character::get_kill_statistics( host ).reset( { { mon_zombie, 7 } }, {} );
    ccb::domains::character::get_kill_statistics( remote ).reset( { { mon_zombie, 1 } }, {} );
    mission *host_task = get_missions().reserve_new( definition.id, character_id() );
    mission *remote_task = get_missions().reserve_new( definition.id, character_id() );
    host_task->assign( host );
    remote_task->assign( remote );
    kill_tracker collector;
    g->runtime().events()->subscribe( &collector );
    for( int i = 0; i < 2; ++i ) {
        collector.notify( cata::event::make<event_type::character_kills_monster>(
                              remote.getID(), mon_zombie, 0 ) );
    }
    CHECK( remote_task->is_complete( character_id(), remote ) );
    CHECK_FALSE( host_task->is_complete( character_id(), host ) );
    CHECK_FALSE( remote_task->is_complete( character_id(), host ) );
    CHECK( ccb::domains::character::get_kill_statistics( host ).kill_count( mon_zombie ) == 7 );
}

TEST_CASE( "kill_history_load_replaces_records_without_replaying_rewards", "[save][multiplayer]" )
{
    clear_avatar();
    clear_map();
    npc &owner = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( owner, true );
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    ccb::domains::character::get_kill_statistics( owner ).reset( { { mon_zombie, 4 } }, { "One", "Two" } );
    owner.identity().kill_xp = 45;
    std::ostringstream saved;
    JsonOut out( saved );
    owner.serialize( out );
    npc restored;
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    const std::string reload_diagnostic = capture_debugmsg_during( [&]() {
        restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    } );
    CHECK( reload_diagnostic.empty() );
    CHECK( ccb::domains::character::get_kill_statistics( restored ).kill_count( mon_zombie ) == 4 );
    CHECK( ccb::domains::character::get_kill_statistics( restored ).npc_kill_count() == 2 );
    CHECK( restored.identity().kill_xp == 45 );
    const std::string rng_before = capture_rng_state();
    std::ostringstream portable;
    JsonOut portable_out( portable );
    ccb::domains::character::store_player_state( owner,  portable_out );
    restored.load_player_state( json_loader::from_string( portable.str() ).get_object() );
    CHECK( capture_rng_state() == rng_before );
    CHECK( ccb::domains::character::get_kill_statistics( restored ).kill_count( mon_zombie ) == 4 );
    CHECK( restored.identity().kill_xp == 45 );
    kill_statistics old_save;
    const JsonObject legacy = json_loader::from_string(
                                  R"({ "kills": { "mon_zombie": 9 }, "npc_kills": [ "Legacy" ] })" ).get_object();
    old_save.deserialize( legacy );
    old_save.deserialize( legacy );
    CHECK( old_save.kill_count( mon_zombie ) == 9 );
    CHECK( old_save.npc_kill_count() == 1 );
    const auto revision = old_save.revision();
    CHECK_THROWS_AS( old_save.deserialize( json_loader::from_string(
            R"({ "kills": { "mon_zombie": 100 }, "npc_kills": 3 })" ).get_object() ), JsonError );
    CHECK( old_save.kill_count( mon_zombie ) == 9 );
    CHECK( old_save.revision() == revision );
}

TEST_CASE( "kill_statistics_ignores_invalid_monster_ids_in_queries", "[save][kill_tracker]" )
{
    REQUIRE_FALSE( mon_lieutenant_shadow.is_valid() );
    REQUIRE( mon_zombie_child.is_valid() );
    kill_statistics stats;
    stats.reset( { { mon_zombie, 3 }, { mon_zombie_child, 2 } }, {} );
    stats.record_monster( mon_lieutenant_shadow );
    const std::string diagnostic = capture_debugmsg_during( [&]() {
        CHECK( stats.guilt_kill_count( mon_zombie_child ) == 2 );
        CHECK( stats.guilt_kill_count( mon_zombie ) == 3 );
        CHECK( stats.guilt_kill_count( mon_lieutenant_shadow ) == 1 );
        CHECK( stats.kill_count( species_ZOMBIE ) == 5 );
        CHECK( stats.monster_kill_count() == 6 );
    } );
    CHECK( diagnostic.empty() );
}
