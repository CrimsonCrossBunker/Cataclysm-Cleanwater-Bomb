#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "map_helpers_tests.h"
#include "domains/map/map_helpers.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/mtype.h"
#include "session/multiplayer/mp_client_conn.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/worldgen/overmap.h"
#include "overmap_test_helpers.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"

static const itype_id itype_test_rock( "test_rock" );

static const mission_type_id mission_TEST_MISSION_FIND_ITEM( "TEST_MISSION_FIND_ITEM" );
static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );

static const morale_type morale_feeling_good( "morale_feeling_good" );

namespace
{

mission *assign_test_find_item_mission( avatar &dude )
{
    mission *m = get_missions().reserve_new( mission_TEST_MISSION_FIND_ITEM, character_id() );
    if( m->get_assigned_player_id() == dude.getID() ) {
        m->set_assigned_player_id( character_id( -2 ) );
    }
    m->assign( dude );
    return m;
}

} // namespace

TEST_CASE( "offline_mission_failure_runs_the_saved_owner_phase_once_after_return",
           "[mission][save][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_failure( definition.fail );
    const restore_on_out_of_scope restore_rewards( definition.likely_rewards );
    definition.fail = []( mission *, Character & who ) {
        who.add_morale( morale_feeling_good, -10, -50, 60_minutes, 60_minutes );
    };
    mission *task = get_missions().reserve_new( definition.id, character_id() );
    task->assign( remote );
    const int id = task->get_id();
    const npc_lifetime retained = g->npc_lifetimes().track_active( remote );
    REQUIRE( retained.resolve( g->npc_lifetimes() ) == &remote );
    g->npc_lifetimes().retire( remote );
    task->fail();
    REQUIRE( task->has_failed() );
    CHECK( remote.has_morale( morale_feeling_good ) == 0 );
    CHECK( host.has_morale( morale_feeling_good ) == 0 );
    std::ostringstream saved;
    JsonOut out( saved );
    task->serialize( out );
    const JsonObject pending = json_loader::from_string( saved.str() ).get_object();
    pending.allow_omitted_members();
    CHECK( pending.get_bool( "failure_effects_pending" ) );
    mission restored;
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    get_missions().add_existing( restored );
    task = get_missions().find( id );
    REQUIRE( task != nullptr );
    // Merely holding the unloaded native object must not authorize its effects.
    get_missions().process_all();
    CHECK( remote.has_morale( morale_feeling_good ) == 0 );
    g->npc_lifetimes().activate( remote );
    get_missions().process_all();
    CHECK( remote.has_morale( morale_feeling_good ) == -10 );
    CHECK( host.has_morale( morale_feeling_good ) == 0 );
    CHECK( ccb::domains::character::get_failed_missions( remote ) == std::vector<mission *> { task } );
    CHECK( ccb::domains::character::get_failed_missions( host ).empty() );
    get_missions().process_all();
    task->fail( remote );
    CHECK( remote.has_morale( morale_feeling_good ) == -10 );
    CHECK( ccb::domains::character::get_failed_missions( remote ).size() == 1 );
    std::ostringstream completed;
    JsonOut completed_out( completed );
    task->serialize( completed_out );
    const JsonObject done = json_loader::from_string( completed.str() ).get_object();
    done.allow_omitted_members();
    CHECK_FALSE( done.get_bool( "failure_effects_pending" ) );
}

TEST_CASE( "host_item_filter_does_not_hide_remote_mission_inputs", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    host.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission *host_task = assign_test_find_item_mission( host );
    mission *remote_task = get_missions().reserve_new( mission_TEST_MISSION_FIND_ITEM, character_id() );
    remote_task->assign( remote );
    remote.i_add( item( itype_test_rock ) );
    get_missions().process_all();
    CHECK( remote_task->has_succeeded() );
    CHECK( host_task->in_progress() );
    CHECK( ccb::domains::character::get_completed_missions( remote ) == std::vector<mission *> { remote_task } );
    CHECK( ccb::domains::character::get_completed_missions( host ).empty() );
}

TEST_CASE( "reentrant_mission_start_does_not_revive_or_reuse_a_finished_task",
           "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_start( definition.start );
    bool remove = false;
    SECTION( "completion_inside_start_stays_complete" ) {}
    SECTION( "removal_inside_start_does_not_dereference_the_removed_instance" ) {
        remove = true;
    }
    int starts = 0;
    definition.start = [&]( mission * task, Character & who ) {
        ++starts;
        CHECK( who.getID() == remote.getID() );
        if( remove ) {
            ccb::domains::character::remove_active_mission( who,  *task );
        } else {
            task->wrap_up( who );
        }
    };
    mission *task = get_missions().reserve_new( definition.id, character_id() );
    const int id = task->get_id();
    task->assign( remote );
    CHECK( starts == 1 );
    CHECK( remote.get_active_missions().empty() );
    if( remove ) {
        CHECK( get_missions().find( id, true ) == nullptr );
    } else {
        REQUIRE( get_missions().find( id ) == task );
        CHECK( task->has_succeeded() );
        CHECK( remote.has_morale( morale_feeling_good ) == 10 );
    }
    CHECK( host.has_morale( morale_feeling_good ) == 0 );
}

TEST_CASE( "mission_target_origin_comes_from_the_dialogue_character", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    REQUIRE( host.pos_abs_omt() != remote.pos_abs_omt() );
    dialogue conversation( get_talker_for( remote ), nullptr );
    const mission_target_params target;
    CHECK( mission_util::get_om_terrain_pos( target, conversation ) == remote.pos_abs_omt() );
    dialogue missing_owner;
    CHECK( mission_util::get_om_terrain_pos( target, missing_owner ).is_invalid() );
}

TEST_CASE( "character_death_releases_only_its_own_active_missions", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( remote, true );
    const bool original_client = cata_mp::is_client_mode();
    cata_mp::set_client_mode( false );
    const on_out_of_scope cleanup( [&]() {
        cata_mp::set_client_mode( original_client );
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission *host_task = get_missions().reserve_new(
                             mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    mission *remote_task = get_missions().reserve_new(
                               mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    host_task->assign( host );
    remote_task->assign( remote );
    const bool remote_dies = GENERATE( false, true );
    Character &dying = remote_dies ? static_cast<Character &>( remote ) : host;
    mission *finished = get_missions().reserve_new(
                            mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    finished->assign( dying );
    finished->wrap_up( dying );
    REQUIRE( finished->has_succeeded() );
    const bool replica = GENERATE( false, true );
    cata_mp::set_client_mode( replica );
    get_missions().on_creature_death( dying );
    CHECK( host_task->is_assigned() == ( replica || remote_dies ) );
    CHECK( remote_task->is_assigned() == ( replica || !remote_dies ) );
    CHECK( finished->get_assigned_player_id() == dying.getID() );
    CHECK( finished->has_succeeded() );
    CHECK( host_task->in_progress() );
    CHECK( remote_task->in_progress() );
}

TEST_CASE( "npc_death_callbacks_cannot_fail_replacement_missions", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &giver = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_failure( definition.fail );
    const restore_on_out_of_scope restore_goal( definition.goal );
    definition.goal = MGOAL_RECRUIT_NPC;
    std::vector<mission> replacements;
    for( int i = 0; i < 2; ++i ) {
        mission *task = get_missions().reserve_new( definition.id, giver.getID() );
        task->set_target_npc_id( giver.getID() );
        task->assign( host );
        replacements.push_back( *task );
    }
    int failures = 0;
    definition.fail = [&]( mission *, Character & who ) {
        CHECK( &who == &host );
        ++failures;
        ccb::domains::character::reset_all_missions( who );
        get_missions().clear_all();
        // Same IDs and potentially reused addresses are different incarnations.
        for( const mission &replacement : replacements ) {
            get_missions().add_existing( replacement );
        }
        clear_npcs();
    };
    giver.die( &get_map(), nullptr );
    CHECK( failures == 1 );
    for( const mission &replacement : replacements ) {
        const mission *current = get_missions().find( replacement.get_id() );
        REQUIRE( current );
        CHECK( current->identity_generation() != replacement.identity_generation() );
        CHECK( current->in_progress() );
    }
}

TEST_CASE( "monster_mission_death_snapshot_survives_callback_removal", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_failure( definition.fail );
    const restore_on_out_of_scope restore_goal( definition.goal );
    definition.goal = MGOAL_FIND_MONSTER;
    std::unique_ptr<monster> target = std::make_unique<monster>( mtype_id( "mon_zombie" ) );
    std::vector<mission> replacements;
    for( int i = 0; i < 2; ++i ) {
        mission *task = get_missions().reserve_new( definition.id, character_id() );
        task->assign( host );
        target->mission_ids.insert( task->get_id() );
        replacements.push_back( *task );
    }
    const bool destroy_target = GENERATE( false, true );
    int failures = 0;
    definition.fail = [&]( mission *, Character & who ) {
        ++failures;
        REQUIRE( target );
        CHECK( target->mission_ids.size() == 2 );
        target->mission_ids.clear();
        ccb::domains::character::reset_all_missions( who );
        get_missions().clear_all();
        for( const mission &replacement : replacements ) {
            get_missions().add_existing( replacement );
        }
        if( destroy_target ) {
            target.reset();
        }
    };
    get_missions().on_creature_death( *target );
    CHECK( failures == 1 );
    for( const mission &replacement : replacements ) {
        const mission *current = get_missions().find( replacement.get_id() );
        REQUIRE( current );
        CHECK( current->identity_generation() != replacement.identity_generation() );
        CHECK( current->in_progress() );
    }
}

TEST_CASE( "nemesis_hordes_persist_and_follow_their_own_quest_owner",
           "[mission][multiplayer][save]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_goal( definition.goal );
    definition.goal = MGOAL_KILL_NEMESIS;
    mission *host_task = get_missions().reserve_new( definition.id, character_id() );
    mission *remote_task = get_missions().reserve_new( definition.id, character_id() );
    host_task->assign( host );
    remote_task->assign( remote );
    auto region = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    overmap_test_helper::place_nemesis( *region, tripoint_abs_omt( 5, 5, 0 ), host_task->get_id() );
    overmap_test_helper::place_nemesis( *region, tripoint_abs_omt( 15, 15, 0 ), remote_task->get_id() );
    overmap_test_helper::place_nemesis( *region, tripoint_abs_omt( 25, 25, 0 ) );
    const tripoint_abs_sm host_position( 40, 40, 0 );
    const tripoint_abs_sm remote_position( 60, 60, 0 );
    overmap_test_helper::signal_nemesis( *region, host_position, host.getID() );
    overmap_test_helper::signal_nemesis( *region, remote_position, remote.getID() );
    REQUIRE( overmap_test_helper::groups( *region ).size() == 3 );
    for( const auto &entry : overmap_test_helper::groups( *region ) ) {
        const mongroup &group = entry.second;
        const bool is_remote = group.nemesis_mission_id == remote_task->get_id();
        CHECK( group.nemesis_target == ( is_remote ? remote_position.xy() : host_position.xy() ) );
        CHECK( group.nemesis_targets( remote.getID(), &g->runtime() ) == is_remote );
        CHECK( group.nemesis_targets( host.getID(), &g->runtime() ) == !is_remote );
        std::ostringstream saved;
        JsonOut out( saved );
        group.serialize( out );
        mongroup loaded;
        loaded.deserialize( json_loader::from_string( saved.str() ).get_object() );
        CHECK( loaded.nemesis_mission_id == group.nemesis_mission_id );
        CHECK( loaded.nemesis_targets( remote.getID(), &g->runtime() ) == is_remote );
        loaded.deserialize( json_loader::from_string(
                                R"({ "type": "GROUP_NEMESIS", "horde_behaviour": "nemesis" })" ).get_object() );
        CHECK( loaded.nemesis_mission_id == -1 );
        CHECK( loaded.nemesis_targets( host.getID(), &g->runtime() ) );
        CHECK_FALSE( loaded.nemesis_targets( remote.getID(), &g->runtime() ) );
    }

    // Guarantee each native movement decision succeeds, so this detects the
    // former first-group-only loop without a probabilistic retry test.
    mtype &walker = const_cast<mtype &>( mtype_id( "mon_zombie" ).obj() );
    const restore_on_out_of_scope restore_speed( walker.speed );
    walker.speed = 201;
    for( auto &entry : overmap_test_helper::groups( *region ) ) {
        mongroup &group = entry.second;
        group.monsters.emplace_back( walker.id );
        region->ter_set( project_to<coords::omt>( group.rel_pos() ), oter_str_id( "road_ns" ).id() );
    }
    overmap_test_helper::move_nemesis( *region );
    for( const auto &entry : overmap_test_helper::groups( *region ) ) {
        const mongroup &group = entry.second;
        if( group.nemesis_mission_id == host_task->get_id() ) {
            CHECK( group.abs_pos == tripoint_abs_sm( 11, 11, 0 ) );
        } else if( group.nemesis_mission_id == remote_task->get_id() ) {
            CHECK( group.abs_pos == tripoint_abs_sm( 31, 31, 0 ) );
        }
        CHECK( entry.first == group.rel_pos() );
    }
    CHECK( overmap_test_helper::remove_nemesis( *region, remote.getID() ) );
    REQUIRE( overmap_test_helper::groups( *region ).size() == 2 );
    for( const auto &entry : overmap_test_helper::groups( *region ) ) {
        CHECK_FALSE( entry.second.nemesis_targets( remote.getID(), &g->runtime() ) );
        CHECK( entry.second.nemesis_targets( host.getID(), &g->runtime() ) );
    }
    host_task->set_assigned_player_id( character_id() );
    overmap_test_helper::move_nemesis( *region );
    REQUIRE( overmap_test_helper::groups( *region ).size() == 1 );
    CHECK( overmap_test_helper::groups( *region ).begin()->second.nemesis_mission_id == -1 );
}

TEST_CASE( "nemesis_materialization_and_death_keep_the_assigned_player", "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    const on_out_of_scope cleanup( [&]() {
        overmap_buffer.remove_nemesis( remote.getID() );
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
        clear_map();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_goal( definition.goal );
    const restore_on_out_of_scope restore_kill_goal( definition.monster_kill_goal );
    definition.goal = MGOAL_KILL_NEMESIS;
    const bool recurring_offline = GENERATE( false, true );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_hours;
    definition.monster_kill_goal = recurring_offline ? 2 : 1;
    mission *host_task = get_missions().reserve_new( definition.id, character_id() );
    mission *remote_task = get_missions().reserve_new( definition.id, character_id() );
    host_task->assign( host );
    remote_task->assign( remote );
    const int remote_id = remote_task->get_id();
    mongroup group( mongroup_id( "GROUP_NEMESIS" ), tripoint_abs_sm::zero, 0 );
    group.horde = true;
    group.behaviour = mongroup::horde_behaviour::nemesis;
    group.nemesis_mission_id = remote_id;
    group.monsters.emplace_back( mtype_id( "mon_zombie_nemesis" ) );
    map_meddler::spawn_monsters_submap_group( get_map(), tripoint_rel_sm( 2, 2, 0 ), group, true );
    monster *spawned = nullptr;
    for( monster &candidate : g->all_monsters() ) {
        if( candidate.is_nemesis() && candidate.mission_ids.count( remote_id ) != 0 ) {
            REQUIRE( spawned == nullptr );
            spawned = &candidate;
        }
    }
    REQUIRE( spawned );
    monster dead = spawned->copy_for_persistence();
    const tripoint_abs_sm stored_at = project_to<coords::sm>( spawned->pos_abs_omt() );
    overmap_buffer.despawn_monster( *spawned );
    g->remove_zombie( *spawned );
    bool found_stored = false;
    for( const mongroup *stored : overmap_buffer.groups_at( stored_at ) ) {
        if( stored->nemesis_mission_id == remote_id ) {
            found_stored = true;
            CHECK( stored->nemesis_targets( remote.getID(), &g->runtime() ) );
            CHECK_FALSE( stored->nemesis_targets( host.getID(), &g->runtime() ) );
        }
    }
    REQUIRE( found_stored );
    overmap_buffer.remove_nemesis( remote.getID() );
    const npc_lifetime retained = g->npc_lifetimes().track_active( remote );
    REQUIRE( retained.resolve( g->npc_lifetimes() ) == &remote );
    if( recurring_offline ) {
        g->npc_lifetimes().retire( remote );
    }
    get_missions().on_creature_death( dead );
    CHECK_FALSE( host_task->is_complete( character_id(), host ) );
    if( recurring_offline ) {
        std::ostringstream saved;
        JsonOut out( saved );
        remote_task->serialize( out );
        const JsonObject object = json_loader::from_string( saved.str() ).get_object();
        CHECK( object.get_bool( "nemesis_respawn_pending" ) );
        mission restored;
        restored.deserialize( object );
        get_missions().add_existing( restored );
        remote_task = get_missions().find( remote_id );
        REQUIRE( remote_task );
        get_missions().process_all(); // The offline owner cannot spawn a host's pursuer.
        CHECK( remote_task->in_progress() );
        remote_task->set_deadline( calendar::turn - 1_turns );
        remote_task->process();
        CHECK( remote_task->has_failed() );
        std::ostringstream terminal;
        JsonOut terminal_out( terminal );
        remote_task->serialize( terminal_out );
        CHECK_FALSE( json_loader::from_string( terminal.str() ).get_object().get_bool(
                         "nemesis_respawn_pending" ) );
    } else {
        CHECK( remote_task->is_complete( character_id(), remote ) );
        // Only unbound old monsters use the legacy local mission association.
        monster legacy( mtype_id( "mon_zombie_nemesis" ) );
        get_missions().on_creature_death( legacy );
        CHECK( host_task->is_complete( character_id(), host ) );
    }
    remote_task->set_assigned_player_id( character_id() );
    overmap_buffer.despawn_monster( dead );
    for( const mongroup *stored : overmap_buffer.groups_at( stored_at ) ) {
        CHECK( stored->nemesis_mission_id != remote_id );
    }
    group.monsters.emplace_back( mtype_id( "mon_zombie_nemesis" ) );
    map_meddler::spawn_monsters_submap_group( get_map(), tripoint_rel_sm( 2, 2, 0 ), group, true );
    for( const monster &candidate : g->all_monsters() ) {
        CHECK( candidate.mission_ids.count( remote_id ) == 0 );
    }
}

TEST_CASE( "dead_mission_giver_still_runs_the_surviving_owners_failure_phase",
           "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    npc &giver = spawn_npc( point_bub_ms( 28, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_failure( definition.fail );
    const restore_on_out_of_scope restore_rewards( definition.likely_rewards );
    definition.fail = []( mission *, Character & who ) {
        who.add_morale( morale_feeling_good, -10, -50, 60_minutes, 60_minutes );
    };
    mission *task = get_missions().reserve_new( definition.id, giver.getID() );
    task->assign( remote );
    giver.set_all_parts_hp_cur( 0 );
    giver.die( &get_map(), nullptr );
    REQUIRE( giver.is_dead() );
    CHECK( task->has_failed() );
    CHECK( remote.has_morale( morale_feeling_good ) == -10 );
    CHECK( host.has_morale( morale_feeling_good ) == 0 );
    CHECK( ccb::domains::character::get_failed_missions( remote ) == std::vector<mission *> { task } );
    task->process();
    CHECK( remote.has_morale( morale_feeling_good ) == -10 );
}
