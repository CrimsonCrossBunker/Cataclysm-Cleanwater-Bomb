#include "cata_catch.h"

#include <initializer_list>
#include <memory>
#include <sstream>

#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/calendar.h"
#include "domains/systems/rng.h"
#include "activities/activity_actor_definitions.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapbuffer.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/creatures/mtype.h"
#include "player_helpers.h"
#include "domains/map/submap.h"
#include "domains/systems/widget.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map_vision_ops.h"

namespace
{
struct wire_monster {
    int id;
    const monster *native;
    int hp;
    bool include_effects = false;
};

std::string state_message( std::initializer_list<wire_monster> monsters,
                           std::initializer_list<int> removed = {} )
{
    std::ostringstream out;
    JsonOut json( out );
    json.start_object();
    json.member( "type", "state" );
    json.member( "monsters" );
    json.start_array();
    for( const auto &entry : monsters ) {
        json.start_object();
        json.member( "nid", entry.id );
        json.member( "id", entry.native->type->id.str() );
        json.member( "x", entry.native->pos_abs().x() );
        json.member( "y", entry.native->pos_abs().y() );
        json.member( "z", entry.native->pos_abs().z() );
        json.member( "hp", entry.hp );
        if( entry.include_effects ) {
            json.member( "friendly", static_cast<int>( entry.native->friendly ) );
            json.member( "effects" );
            json.start_array();
            for( const effect &status : entry.native->get_effects() ) {
                json.write( status );
            }
            json.end_array();
        }
        json.end_object();
    }
    json.end_array();
    json.member( "removed_monsters" );
    json.start_array();
    for( const int id : removed ) {
        json.write( id );
    }
    json.end_array();
    json.end_object();
    return out.str();
}
} // namespace

TEST_CASE( "compass_drops_retired_npcs_before_the_next_visibility_update",
           "[multiplayer][replication][compass]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &visible = ccb::domains::character::get_mon_visible( get_avatar() );
    const restore_on_out_of_scope restore_visible( visible );
    auto &east = visible.unique_types[static_cast<int>( cardinal_direction::EAST )];
    east.clear();
    int legend_height = 0;
    const std::string original_legend = display::colorized_compass_legend_text( 80, 30, legend_height );

    SECTION( "retiring a loaded actor removes it from the compass immediately" ) {
        npc &actor = spawn_npc( { 60, 60 }, "test_talker" );
        const character_id id = actor.getID();
        const on_out_of_scope cleanup( [id] {
            g->remove_npc( id );
            overmap_buffer.remove_npc( id );
        } );
        REQUIRE( g->shared_from( actor ) );
        east.push_back( actor.get_safe_reference() );
        REQUIRE_FALSE( display::colorized_compass_text( cardinal_direction::EAST, 10 ).empty() );
        g->remove_npc( id );
        CHECK( east.empty() );
    }
    SECTION( "redraw skips an expired observation from a previous packet" ) {
        {
            npc actor;
            east.push_back( actor.get_safe_reference() );
            REQUIRE_FALSE( display::colorized_compass_text( cardinal_direction::EAST, 10 ).empty() );
        }
        REQUIRE( east.size() == 1 );
    }
    CHECK( display::colorized_compass_text( cardinal_direction::EAST, 10 ).empty() );
    CHECK( display::colorized_compass_legend_text( 80, 30, legend_height ) == original_legend );
}

TEST_CASE( "mp_monster_spell_state_updates_the_same_replica",
           "[multiplayer][replication][mp_spell_owned]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        get_creature_tracker().clear();
    } );
    cata_mp::set_client_mode( true );
    cata_mp::mp_store_pending_welcome(
        R"({"type":"welcome","world_id":"11111111111111111111111111111111"})" );
    session.host_observation.mp_remote_pos = get_avatar().pos_abs();
    const tripoint_bub_ms location( 62, 60, 0 );
    const mtype_id zombie_type( "mon_test_zombie" );
    const mtype_id changed_type( "mon_zombie" );
    const efftype_id stunned( "stunned" );
    auto mirror = make_shared_fast<monster>( get_map(), zombie_type, location );
    REQUIRE( get_creature_tracker().add( mirror ) );
    REQUIRE( cata_mp::client_apply_message( state_message( { { 81, mirror.get(), 70 } } ) ) );
    REQUIRE( session.replication.client.monsters.find( 81 ) == mirror.get() );

    monster host( get_map(), changed_type, location );
    host.friendly = 15;
    host.add_effect( stunned, 4_turns );
    const auto rng = rng_get_engine();
    const std::string transformed = state_message( { { 81, &host, 38, true } } );
    REQUIRE( cata_mp::client_apply_message( transformed ) );
    REQUIRE( session.replication.client.monsters.find( 81 ) == mirror.get() );
    CHECK( mirror->type->id == changed_type );
    CHECK( mirror->friendly == 15 );
    CHECK( mirror->get_hp() == 38 );
    CHECK( mirror->get_effect_dur( stunned ) == 4_turns );
    CHECK( rng_get_engine() == rng );

    REQUIRE( cata_mp::client_apply_message( transformed ) );
    CHECK( mirror->get_effect_dur( stunned ) == 4_turns );
    host.clear_effects();
    host.friendly = 0;
    REQUIRE( cata_mp::client_apply_message( state_message( { { 81, &host, 38, true } } ) ) );
    CHECK_FALSE( mirror->has_effect( stunned ) );
    CHECK( mirror->friendly == 0 );

    REQUIRE( cata_mp::client_apply_message( state_message( {}, { 81 } ) ) );
    CHECK( session.replication.client.monsters.find( 81 ) == nullptr );
    CHECK( get_map().i_at( location ).empty() );
}

TEST_CASE( "mp_client_pins_authority_world_independently_of_local_world",
           "[multiplayer][world_identity][regression]" )
{
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
    } );
    const world_id local = world_generator->current_world->identity();
    const std::string remote_id( 32, local.str() == std::string( 32, '1' ) ? '2' : '1' );
    cata_mp::set_client_mode( true );
    cata_mp::mp_store_pending_welcome( "{\"type\":\"welcome\",\"world_id\":\"" + remote_id + "\"}" );
    CHECK( session.admission.host_world.str() == remote_id );
    CHECK( session.admission.host_world != local );
    const auto pending = session.admission.pending_welcome;
    const auto seed = g->get_seed();
    CHECK_FALSE( cata_mp::client_apply_message(
                     R"({"type":"welcome","world_id":"33333333333333333333333333333333","seed":999})" ) );
    CHECK_FALSE( cata_mp::client_apply_message( R"({"type":"welcome","seed":999})" ) );
    CHECK_THROWS( cata_mp::mp_store_pending_welcome( R"({"type":"welcome","world_id":"bad"})" ) );
    CHECK( session.admission.pending_welcome == pending );
    CHECK( session.admission.host_world.str() == remote_id );
    CHECK( g->get_seed() == seed );
    CHECK( world_generator->current_world->identity() == local );
    session.reset();
    CHECK_FALSE( session.admission.host_world.valid() );
}

TEST_CASE( "mp_client_exits_replica_without_switching_to_solo",
           "[multiplayer][client_replication][regression]" )
{
    auto &session = g->multiplayer_session();
    session.reset();
    const restore_on_out_of_scope restore_quit( g->sim_world().uquit );
    avatar &guest = get_avatar();
    const int previous_moves = guest.get_moves();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        guest.set_moves( previous_moves );
    } );
    g->sim_world().uquit = QUIT_NO;
    guest.set_moves( 100 );
    cata_mp::set_client_mode( true );
    const std::string packet = GENERATE(
                                   R"({"type":"session_ending","from":"host"})",
                                   R"({"type":"state","connected":false})",
                                   R"({"type":"inventory_update"})" );
    REQUIRE( cata_mp::client_apply_message( packet ) );
    CHECK( cata_mp::is_client_mode() );
    CHECK( guest.get_moves() == 0 );
    CHECK( g->sim_world().uquit == QUIT_NOSAVED );
    CHECK_FALSE( session.client_turn.exit_reason.empty() );
    CHECK_FALSE( cata_mp::client_apply_message( packet ) );
}

TEST_CASE( "mp_client_applies_terrain_after_following_a_distant_authoritative_position",
           "[multiplayer][client_replication][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        clear_overmaps();
    } );
    const restore_on_out_of_scope restore_quit( g->sim_world().uquit );
    g->sim_world().uquit = QUIT_NO;
    cata_mp::set_client_mode( true );
    map &here = get_map();
    const tripoint_bub_ms local( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 );
    get_avatar().setpos( here, local, false );
    const tripoint_abs_sm start = get_avatar().pos_abs_sm();
    const auto state = []( const tripoint_abs_ms & position ) {
        return R"({"type":"state","connected":true,"pos":{"x":)" + std::to_string( position.x() ) +
               ",\"y\":" + std::to_string( position.y() ) + ",\"z\":" +
               std::to_string( position.z() ) + "}}";
    };
    REQUIRE( cata_mp::client_apply_message( state( get_avatar().pos_abs() ) ) );
    const tripoint_abs_sm destination = start + point_rel_sm( MAPSIZE + 2, 0 );
    const tripoint_abs_ms absolute = project_to<coords::ms>( destination );
    REQUIRE_FALSE( here.inbounds( absolute ) );
    auto existing = std::make_unique<submap>();
    existing->set_all_ter( ter_str_id( "t_floor" ).id(), true );
    existing->last_touched = calendar::turn - 1_days;
    const time_point last_touched = existing->last_touched;
    REQUIRE( MAPBUFFER.add_submap( destination, existing ) );
    const std::string prefix = R"({"type":"map_sync","z":0,"pal":["t_wall","f_null"],"subs":[{"sx":)" +
                               std::to_string( destination.x() ) + ",\"sy\":" +
                               std::to_string( destination.y() );
    CHECK( cata_mp::client_apply_message( prefix + R"(,"t":[[99999999,0]],"f":[[144,1]]}]})" ) );
    CHECK( session.replication.client.pending_terrain.empty() );
    REQUIRE( cata_mp::client_apply_message( prefix + R"(,"t":[[144,0]],"f":[[144,1]]}]})" ) );
    REQUIRE( session.replication.client.pending_terrain.count( destination ) == 1 );
    REQUIRE( cata_mp::client_apply_message( state( absolute + point::east ) ) );
    CHECK( get_avatar().pos_abs() == absolute + point::east );
    CHECK( here.ter( here.get_bub( absolute ) ) == ter_str_id( "t_wall" ).id() );
    CHECK( MAPBUFFER.lookup_submap( destination )->last_touched == last_touched );
    CHECK( session.replication.client.pending_terrain.empty() );
}

TEST_CASE( "mp_client_new_admission_does_not_import_retained_monster_ids",
           "[multiplayer][client_replication][entity_identity][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        get_creature_tracker().clear();
    } );
    cata_mp::set_client_mode( true );
    cata_mp::mp_store_pending_welcome(
        R"({"type":"welcome","world_id":"11111111111111111111111111111111"})" );
    session.host_observation.mp_remote_pos = get_avatar().pos_abs();
    auto first = make_shared_fast<monster>( get_map(), mtype_id( "mon_test_zombie" ),
                                            tripoint_bub_ms( 62, 60, 0 ) );
    auto second = make_shared_fast<monster>( get_map(), mtype_id( "mon_test_zombie" ),
                  tripoint_bub_ms( 66, 60, 0 ) );
    REQUIRE( get_creature_tracker().add( first ) );
    REQUIRE( get_creature_tracker().add( second ) );
    REQUIRE( cata_mp::client_apply_message( state_message( {{ 5, first.get(), 70 },
        { 6, second.get(), 60 }} ) ) );
    REQUIRE( session.replication.client.monsters.find( 5 ) == first.get() );
    REQUIRE( session.replication.client.monsters.find( 6 ) == second.get() );
    // A queued welcome within the same connection must not erase live bindings.
    REQUIRE( cata_mp::client_apply_message(
                 R"({"type":"welcome","world_id":"11111111111111111111111111111111","world":"first"})" ) );
    CHECK( session.replication.client.monsters.find( 5 ) == first.get() );
    // A new successful connection probe resets replication before its first
    // state, even when these native monsters have not been destroyed/reloaded.
    cata_mp::mp_store_pending_welcome(
        R"({"type":"welcome","world_id":"22222222222222222222222222222222","world":"next"})" );
    REQUIRE( session.replication.client.monsters.known_id( *first ) == 0 );
    REQUIRE( cata_mp::client_apply_message( state_message( {{ 5, second.get(), 40 }} ) ) );
    CHECK( session.replication.client.monsters.find( 5 ) == second.get() );
    CHECK( second->get_hp() == 40 );
    CHECK( first->get_hp() == 70 );
    CHECK_FALSE( get_creature_tracker().is_present( first.get() ) );
    // Omission from a delta is not a removal; an old host's ID cannot kill it.
    REQUIRE( cata_mp::client_apply_message( state_message( {}, { 6 } ) ) );
    CHECK( get_creature_tracker().is_present( second.get() ) );
    CHECK( session.replication.client.monsters.find( 5 ) == second.get() );
    session.reset();
    CHECK( session.replication.client.monsters.known_id( *second ) == 0 );
    CHECK_FALSE( cata_mp::client_apply_message( state_message( {{ 5, second.get(), 1 }} ) ) );
    CHECK( second->get_hp() == 40 );
}

TEST_CASE( "mp_monster_replica_uses_host_hp_and_despawns_without_death_effects",
           "[multiplayer][client_replication][entity_identity][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        get_creature_tracker().clear();
    } );
    cata_mp::set_client_mode( true );
    cata_mp::mp_store_pending_welcome(
        R"({"type":"welcome","world_id":"11111111111111111111111111111111"})" );
    session.host_observation.mp_remote_pos = get_avatar().pos_abs();
    auto original = make_shared_fast<monster>( get_map(), mtype_id( "mon_test_zombie" ),
                    tripoint_bub_ms( 62, 60, 0 ) );
    REQUIRE( get_creature_tracker().add( original ) );
    REQUIRE( cata_mp::client_apply_message( state_message( {{ 17, original.get(), 70 }} ) ) );
    original->set_hp( 50 );
    JsonValue value = json_loader::from_string( cata_mp::client_enrich_action(
                          R"({"type":"action","action":"wait"})" ) );
    JsonObject action = value.get_object();
    action.allow_omitted_members();
    CHECK_FALSE( action.has_member( "client_monster_hits" ) );

    REQUIRE( cata_mp::client_apply_message( state_message( {{ 17, original.get(), 65 }} ) ) );
    CHECK( original->get_hp() == 65 );
    REQUIRE( cata_mp::client_apply_message( state_message( {} ) ) );
    CHECK( session.replication.client.monsters.find( 17 ) == original.get() );

    map &here = get_map();
    const tripoint_bub_ms tile = original->pos_bub();
    const size_t item_count = here.i_at( tile ).size();
    const auto rng = rng_get_engine();
    const bool hp_removal = GENERATE( false, true );
    const std::string gone = hp_removal ? state_message( {{ 17, original.get(), 0 }} ) :
        state_message( {}, { 17 } );
    REQUIRE( cata_mp::client_apply_message( gone ) );
    CHECK( session.replication.client.monsters.find( 17 ) == nullptr );
    CHECK_FALSE( get_creature_tracker().is_present( original.get() ) );
    CHECK( original->get_hp() == 65 );
    CHECK( here.i_at( tile ).size() == item_count );
    CHECK( rng_get_engine() == rng );
    REQUIRE( cata_mp::client_apply_message( gone ) );
    CHECK( here.i_at( tile ).size() == item_count );
}

TEST_CASE( "mp_client_duplicate_wire_ids_do_not_rebind_another_monster",
           "[multiplayer][client_replication][entity_identity][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        get_creature_tracker().clear();
    } );
    cata_mp::set_client_mode( true );
    cata_mp::mp_store_pending_welcome(
        R"({"type":"welcome","world_id":"11111111111111111111111111111111"})" );
    session.host_observation.mp_remote_pos = get_avatar().pos_abs();
    auto original = make_shared_fast<monster>( get_map(), mtype_id( "mon_test_zombie" ),
                    tripoint_bub_ms( 62, 60, 0 ) );
    REQUIRE( get_creature_tracker().add( original ) );
    REQUIRE( cata_mp::client_apply_message( state_message( {{ 17, original.get(), 70 }} ) ) );
    REQUIRE( cata_mp::client_apply_message( state_message( {{ 17, original.get(), 50 },
        { 17, original.get(), 1 }, { 0, original.get(), 2 }, { -1, original.get(), 3 }} ) ) );
    CHECK( original->get_hp() == 50 );
    CHECK( get_creature_tracker().size() == 1 );
    CHECK( session.replication.client.monsters.find( 17 ) == original.get() );
}

TEST_CASE( "client_turn_packets_do_not_execute_activities_or_replay_a_grant",
           "[multiplayer][turn_coordination][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const restore_on_out_of_scope restore_time( calendar::turn );
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        clear_avatar();
    } );
    cata_mp::set_client_mode( true );
    avatar &actor = get_avatar();
    actor.assign_activity( wait_activity_actor( 100_seconds ) );
    const auto packet = []( int turn, int sequence, int moves, bool partial = false ) {
        std::ostringstream text;
        JsonOut out( text );
        out.start_object();
        out.member( "type", "state" );
        out.member( "calendar_turn", turn );
        out.member( "grant_seq", sequence );
        out.member( "moves", moves );
        out.member( "free", partial );
        out.end_object();
        return text.str();
    };
    REQUIRE( cata_mp::client_apply_message( packet( 1000, 41, 100 ) ) );
    CHECK( actor.mind().activity.moves_left == 10000 );
    CHECK( actor.get_moves() == 100 );
    CHECK_FALSE( cata_mp::should_advance_calendar() );
    CHECK( cata_mp::client_begin_simulation_turn() );
    CHECK_FALSE( cata_mp::client_begin_simulation_turn() );
    actor.set_moves( 0 );
    cata_mp::client_mark_action_sent();
    REQUIRE( cata_mp::client_apply_message( packet( 1000, 41, 100 ) ) );
    CHECK( actor.get_moves() == 0 );
    CHECK( cata_mp::is_client_waiting_for_ack() );
    REQUIRE( cata_mp::client_apply_message( packet( 1000, 41, 0 ) ) );
    CHECK_FALSE( cata_mp::is_client_waiting_for_ack() );
    REQUIRE( cata_mp::client_apply_message( packet( 1001, 42, 100 ) ) );
    REQUIRE( cata_mp::client_apply_message( packet( 1000, 41, 0 ) ) );
    CHECK( calendar::turn == time_point( 1001 ) );
    CHECK( actor.get_moves() == 100 );
    CHECK( cata_mp::client_begin_simulation_turn() );
    REQUIRE( cata_mp::client_apply_message( packet( 1001, 42, 30, true ) ) );
    CHECK( actor.get_moves() == 30 );
    CHECK_FALSE( cata_mp::client_begin_simulation_turn() );
    REQUIRE( cata_mp::client_apply_message( packet( 1002, 42, -50 ) ) );
    CHECK( cata_mp::client_begin_simulation_turn() );
    CHECK( actor.get_moves() == -50 );
    CHECK( actor.mind().activity.moves_left == 10000 );
}

TEST_CASE( "client_autoattack_submits_intent_without_local_damage_or_rng", "[multiplayer][melee]" )
{
    clear_avatar();
    clear_map();
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const restore_on_out_of_scope restore_time( calendar::turn );
    calendar::turn = calendar::turn_zero + 12_hours;
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        get_creature_tracker().clear();
        clear_avatar();
    } );
    cata_mp::set_client_mode( true );
    avatar &actor = get_avatar();
    actor.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    monster source( get_map(), mtype_id( "mon_test_zombie" ), tripoint_bub_ms( 61, 60, 0 ) );
    REQUIRE( cata_mp::client_apply_message( state_message( { { 81, &source, 100 } } ) ) );
    monster *target = session.replication.client.monsters.find( 81 );
    REQUIRE( target );
    session.client_turn.client_last_grant_seq = 41;
    actor.set_moves( 100 );
    ccb::domains::maps::build_map_cache( get_map(),  0 );
    const int stamina = actor.get_stamina();
    const auto rng = rng_get_engine();
    avatar_action::autoattack( actor, get_map() );
    CHECK( target->get_hp() == 100 );
    CHECK( actor.get_stamina() == stamina );
    CHECK( rng_get_engine() == rng );
    CHECK( actor.get_moves() == 0 );
    CHECK( cata_mp::is_client_waiting_for_ack() );
}

TEST_CASE( "mp_client_handles_avatarless_server_roster_and_culls_local_npcs",
           "[multiplayer][client_replication][dedicated_server][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        clear_npcs();
        get_creature_tracker().clear();
    } );
    cata_mp::set_client_mode( true );
    npc &stray = spawn_npc( { 64, 60 }, "test_talker" );
    const character_id stray_id = stray.getID();
    npc p1;
    p1.bind_world( &g->runtime() );
    p1.normalize();
    p1.identity().name = "PeerOne";
    p1.spawn_at_precise( get_map().get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );
    npc p2;
    p2.bind_world( &g->runtime() );
    p2.normalize();
    p2.identity().name = "PeerTwo";
    p2.spawn_at_precise( get_map().get_abs( tripoint_bub_ms( 62, 60, 0 ) ) );

    std::ostringstream oss;
    JsonOut out( oss );
    out.start_object();
    out.member( "type", "state" );
    out.member( "host_has_avatar", false );
    out.member( "host_player", "" );
    out.member( "host_actor_id", -1 );
    out.member( "self_player", std::string( 32, '1' ) );
    out.member( "self_actor_id", 10 );
    out.member( "players" );
    out.start_array();
    cata_mp::peer_observation obs;
    std::string base1;
    std::string base2;
    cata_mp::mp_roster_entry m1{ 11, std::string( 32, '2' ), 20, "PeerOne", p1.pos_abs(), 80, 80, 0, "walk", "", 0, 14, true, false };
    cata_mp::mp_roster_entry m2{ 12, std::string( 32, '3' ), 21, "PeerTwo", p2.pos_abs(), 75, 80, 0, "walk", "", 0, 29, false, true };
    cata_mp::write_player_view( out, cata_mp::player_id( std::string( 32, '2' ) ), p1, obs, base1,
                                &m1 );
    cata_mp::write_player_view( out, cata_mp::player_id( std::string( 32, '3' ) ), p2, obs, base2,
                                &m2 );
    out.end_array();
    out.end_object();

    REQUIRE( cata_mp::client_apply_message( oss.str() ) );
    CHECK_FALSE( cata_mp::mp_client_host_has_avatar( session ) );
    CHECK_FALSE( session.client_host_spawned );
    CHECK( session.initial_state_culled );
    CHECK( ccb::internal::mp_split::mp_host_view_actor( g->runtime() ) == nullptr );
    CHECK( session.client_player_views.size() == 2 );
    const auto roster = cata_mp::mp_client_roster_snapshot( session );
    REQUIRE( roster.size() == 3 );
    for( const auto &entry : roster ) {
        CHECK_FALSE( entry.is_host );
    }
    ccb::internal::mp_split::mp_cull_local_npcs( g->runtime() );
    CHECK( g->critter_by_id<npc>( stray_id ) == nullptr );
    CHECK( session.client_player_views.size() == 2 );
}

TEST_CASE( "mp_client_handles_structured_reject_and_server_shutdown",
           "[multiplayer][client_replication][dedicated_server][regression]" )
{
    auto &session = g->multiplayer_session();
    const restore_on_out_of_scope restore_quit( g->sim_world().uquit );
    const on_out_of_scope cleanup( [&]() {
        session.reset();
    } );
    session.reset();
    g->sim_world().uquit = QUIT_NO;
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_apply_message(
                 R"({"type":"reject","code":"mod_mismatch","reason":"Missing mod ccb"})" ) );
    CHECK( cata_mp::mp_client_reject_code( session ) == "mod_mismatch" );
    CHECK( cata_mp::mp_client_disconnect_reason( session ) == "Missing mod ccb" );
    CHECK( g->sim_world().uquit == QUIT_NOSAVED );

    session.reset();
    g->sim_world().uquit = QUIT_NO;
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_apply_message(
                 R"({"type":"server_shutdown","reason":"Maintenance window"})" ) );
    CHECK( cata_mp::mp_client_disconnect_reason( session ) == "Maintenance window" );
    CHECK( g->sim_world().uquit == QUIT_NOSAVED );
}
