#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/items/flag.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_admission.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_queue.h"
#include "mp_test_helpers.h"
#include "session/multiplayer/mp_throw.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/movement/walking.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

namespace
{

struct mp_replay_fixture {
    restore_on_out_of_scope<time_point> restore_time{ calendar::turn };
    restore_on_out_of_scope<cata_default_random_engine> restore_rng{ rng_get_engine() };

    cata_mp::world_session &session;
    npc &remote;
    avatar &host;
    cata_mp::pickup_client_state client_pickup;
    int64_t activity_seq = 0;

    mp_replay_fixture()
        : session( g->multiplayer_session() )
        , remote( init_remote() )
        , host( get_avatar() ) {
        host.setpos( get_map(), tripoint_bub_ms( 90, 90, 0 ) );
        host.set_moves( 1000 );
    }

    ~mp_replay_fixture() {
        session.reset();
        cata_mp::get_mp_queue().clear();
        clear_npcs();
        get_creature_tracker().clear();
        get_missions().clear_all();
        clear_avatar();
        clear_map();
    }

    npc &init_remote() {
        clear_avatar();
        clear_map();
        session.reset();
        cata_mp::get_mp_queue().clear();
        rng_set_engine_seed( 54321 );

        map &here = get_map();
        for( int x = 55; x <= 70; ++x ) {
            for( int y = 55; y <= 70; ++y ) {
                here.ter_set( tripoint_bub_ms( x, y, 0 ), ter_id( "t_floor" ) );
            }
        }
        set_time( calendar::turn_zero + 12_hours );

        npc &actor = spawn_npc( { 60, 60 }, "test_talker" );
        clear_character( actor, true );
        REQUIRE( actor.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
        actor.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
        const cata_mp::player_id owner( std::string( 32, '7' ) );
        actor.set_value( "mp_proxy", std::string( "1" ) );
        actor.set_value( "mp_player_id", owner.str() );
        cata_mp::remote_player_session &peer = make_test_remote( session );
        peer.actor.bind_player( actor, owner, g->npc_lifetimes(),
                                g->player_controls().claim( owner, actor ) );
        peer.connected = true;
        peer.turn.remote_moves = 1000;
        peer.turn.granted_this_turn = true;
        actor.set_moves( 1000 );
        actor.set_stamina( actor.get_stamina_max() );
        return actor;
    }

    cata_mp::remote_player_session &peer() {
        return only_test_remote( session );
    }

    void push_and_process( const std::string &wire ) {
        REQUIRE( cata_mp::get_mp_queue().push( {
            cata_mp::mp_event::type::action, "replay_client", wire, peer().admission
        } ) );
        cata_mp::process_mp_events();
    }

    void advance_turn( int moves = 1000 ) {
        next_test_remote_turn( peer() );
        peer().turn.remote_moves = moves;
        remote.set_moves( moves );
    }

    std::string build_inventory_activity( const std::string &operation,
                                          const std::function<void( JsonOut & )> &extra = {},
                                          std::optional<std::string> activity = std::nullopt ) {
        std::ostringstream oss;
        JsonOut out( oss );
        out.start_object();
        out.member( "type", "action" );
        out.member( "action", "inventory_activity" );
        out.member( "request", ++activity_seq );
        out.member( "operation", operation );
        out.member( "activity",
                    activity.value_or( std::to_string( remote.mind().activity.identity_generation() ) ) );
        out.member( "inventory_revision", peer().pickup.revision );
        out.member( "grant_seq", peer().turn.grant_seq );
        if( extra ) {
            extra( out );
        }
        out.end_object();
        return oss.str();
    }

    void sync_client_inventory( Character &client_replica ) {
        const std::string update = cata_mp::make_inventory_update( remote, peer().pickup );
        JsonValue parsed = json_loader::from_string( update );
        JsonObject obj = parsed.get_object();
        obj.allow_omitted_members();
        REQUIRE( cata_mp::apply_inventory_update( client_replica, obj, client_pickup ) );
        CHECK( client_pickup.revision == peer().pickup.revision );
    }
};

} // namespace

TEST_CASE( "mp_scripted_replay_covers_core_gameplay_loop_and_invariants",
           "[refactor_safety][mp_replay]" )
{
    mp_replay_fixture fx;
    map &here = get_map();
    avatar client_mirror;
    clear_character( client_mirror, true );
    REQUIRE( client_mirror.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );

    // 1. Movement via inventory_activity("walk") through mp_queue.
    {
        const tripoint_abs_ms origin = fx.remote.pos_abs();
        const tripoint_bub_ms dest = fx.remote.pos_bub() + tripoint::east;
        const tripoint_abs_ms host_origin = fx.host.pos_abs();
        walk_move_choices choices;
        choices.destination = here.get_abs( dest );

        const std::string walk_msg = fx.build_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "walk" );
            out.member( "origin", origin );
            out.member( "direction", tripoint_rel_ms::east );
            out.member( "mode", "walk" );
            out.member( "choices", choices );
        } );
        fx.push_and_process( walk_msg );
        CHECK( fx.remote.pos_abs() == here.get_abs( dest ) );
        CHECK( fx.remote.get_moves() < 1000 );
        CHECK( fx.host.pos_abs() == host_origin );

        // Replay of the exact same walk request must be a no-op.
        const int moves_after_walk = fx.remote.get_moves();
        fx.push_and_process( walk_msg );
        CHECK( fx.remote.pos_abs() == here.get_abs( dest ) );
        CHECK( fx.remote.get_moves() == moves_after_walk );
    }

    // 2. Pickup via make_pickup_request -> mp_queue -> host/client inventory sync.
    {
        fx.advance_turn();
        fx.sync_client_inventory( client_mirror );
        item &nails = here.add_item_or_charges( fx.remote.pos_bub(),
                                                item( itype_id( "nail" ), calendar::turn, 20 ) );
        item &shirt = here.add_item_or_charges( fx.remote.pos_bub(), item( itype_id( "tshirt" ) ) );
        item &knife = here.add_item_or_charges( fx.remote.pos_bub(),
                                                item( itype_id( "knife_combat" ) ) );

        Pickup::selection sel;
        sel.targets.emplace_back( map_cursor( here, fx.remote.pos_bub() ), &nails );
        sel.quantities.push_back( 10 );
        sel.targets.emplace_back( map_cursor( here, fx.remote.pos_bub() ), &shirt );
        sel.quantities.push_back( 0 );
        sel.targets.emplace_back( map_cursor( here, fx.remote.pos_bub() ), &knife );
        sel.quantities.push_back( 0 );

        const std::optional<std::string> pickup_wire =
            cata_mp::make_pickup_request( sel, here, fx.client_pickup );
        REQUIRE( pickup_wire.has_value() );

        const int64_t rev_before = fx.peer().pickup.revision;
        fx.push_and_process( test_granted_action( *pickup_wire, fx.peer().turn.grant_seq ) );
        CHECK( fx.peer().pickup.revision > rev_before );
        CHECK( fx.remote.charges_of( itype_id( "nail" ) ) == 10 );
        CHECK( nails.charges == 10 );
        CHECK( fx.host.charges_of( itype_id( "nail" ) ) == 0 );

        REQUIRE_FALSE( fx.peer().pickup.last_result.empty() );
        JsonValue ack_val = json_loader::from_string( fx.peer().pickup.last_result );
        JsonObject ack_obj = ack_val.get_object();
        ack_obj.allow_omitted_members();
        REQUIRE( cata_mp::apply_pickup_result( client_mirror, ack_obj, fx.client_pickup ) );
        CHECK( client_mirror.charges_of( itype_id( "nail" ) ) == 10 );
        CHECK( fx.client_pickup.revision == fx.peer().pickup.revision );
    }

    const auto find_carried_loc = []( Character & who, const itype_id & type ) -> item_location {
for( const item_location & loc : who.all_items_loc() )
    {
        if( loc && loc->typeId() == type ) {
                return loc;
            }
        }
        return item_location::nowhere;
    };

    // 3. Wear & wield via "equipment" intents through mp_queue + combat_result client sync.
    {
        fx.advance_turn();
        const item_location shirt_loc = find_carried_loc( fx.remote, itype_id( "tshirt" ) );
        REQUIRE( shirt_loc );
        const cata_mp::equipment_intent wear_intent =
            cata_mp::make_equipment_intent( fx.remote, shirt_loc, "wear" );
        const auto send_equip = [&]( const cata_mp::equipment_intent & intent ) {
            std::ostringstream oss;
            JsonOut out( oss );
            out.start_object();
            out.member( "type", "action" );
            out.member( "action", "equipment" );
            out.member( "equipment", intent );
            out.member( "inventory_revision", fx.peer().pickup.revision );
            out.member( "grant_seq", fx.peer().turn.grant_seq );
            out.end_object();
            fx.push_and_process( oss.str() );
        };
        send_equip( wear_intent );
        CHECK( fx.remote.amount_worn( itype_id( "tshirt" ) ) == 1 );

        fx.advance_turn();
        const item_location knife_loc = find_carried_loc( fx.remote, itype_id( "knife_combat" ) );
        REQUIRE( knife_loc );
        const cata_mp::equipment_intent wield_intent =
            cata_mp::make_equipment_intent( fx.remote, knife_loc, "wield" );
        send_equip( wield_intent );
        REQUIRE( fx.remote.get_wielded_item() );
        CHECK( fx.remote.get_wielded_item()->typeId() == itype_id( "knife_combat" ) );

        const std::string result = cata_mp::make_combat_result( fx.remote, fx.peer().pickup );
        JsonValue res_val = json_loader::from_string( result );
        JsonObject res_obj = res_val.get_object();
        res_obj.allow_omitted_members();
        REQUIRE( cata_mp::apply_combat_result( client_mirror, res_obj, fx.client_pickup ) );
        CHECK( client_mirror.amount_worn( itype_id( "tshirt" ) ) == 1 );
        REQUIRE( client_mirror.get_wielded_item() );
        CHECK( client_mirror.get_wielded_item()->typeId() == itype_id( "knife_combat" ) );
        CHECK( fx.host.amount_worn( itype_id( "tshirt" ) ) == 0 );
    }

    // 4. Melee attack via mp_queue + entity_ids validation.
    {
        fx.advance_turn();
        auto zombie = make_shared_fast<monster>( get_map(), mtype_id( "mon_test_zombie" ),
            fx.remote.pos_bub() + tripoint::east );
        zombie->set_hp( 200 );
        REQUIRE( get_creature_tracker().add( zombie ) );
        cata_mp::serialize_remote_player_state( fx.peer() );
        const uint32_t mon_nid = fx.session.replication.entity_ids.known_id( *zombie );
        REQUIRE( mon_nid != 0 );

        std::ostringstream oss;
        JsonOut out( oss );
        out.start_object();
        out.member( "type", "action" );
        out.member( "action", "melee" );
        out.member( "mode", "strike" );
        out.member( "origin", fx.remote.pos_abs() );
        out.member( "target", zombie->pos_abs() );
        out.member( "target_monster", mon_nid );
        out.member( "grant_seq", fx.peer().turn.grant_seq );
        out.member( "inventory_revision", fx.peer().pickup.revision );
        out.end_object();

        const std::string melee_wire = oss.str();
        fx.remote.set_skill_level( skill_id( "melee" ), 5 );
        fx.push_and_process( melee_wire );
        CHECK( zombie->get_hp() < 200 );
        const int hp_after_hit = zombie->get_hp();

        // Replaying with a consumed grant or stale state must not hit twice.
        fx.push_and_process( melee_wire );
        CHECK( zombie->get_hp() == hp_after_hit );
        get_creature_tracker().remove( *zombie );
    }

    // 5. Firearm & throw via mp_queue.
    {
        fx.advance_turn();
        item pistol( itype_id( "glock_19" ) );
        pistol.set_flag( flag_id( "NEVER_JAMS" ) );
        pistol.ammo_set( itype_id( "9mm" ), 10 );
        fx.remote.set_wielded_item( pistol );
        fx.remote.set_skill_level( skill_id( "gun" ), 5 );
        fx.remote.set_skill_level( skill_id( "pistol" ), 5 );
        fx.remote.body_state().recoil = 0;
        fx.sync_client_inventory( client_mirror );
        const int64_t gun_uid = fx.remote.get_wielded_item()->uid().get_value();

        auto target_mon = make_shared_fast<monster>( get_map(), mtype_id( "mon_test_zombie" ),
            fx.remote.pos_bub() + tripoint( 3, 0, 0 ) );
        target_mon->set_hp( 200 );
        REQUIRE( get_creature_tracker().add( target_mon ) );

        int64_t fire_seq = 0;
        const auto send_fire = [&]( const std::string & op ) {
            std::ostringstream oss;
            JsonOut out( oss );
            out.start_object();
            out.member( "action", "firearm" );
            out.member( "request", ++fire_seq );
            out.member( "operation", op );
            out.member( "weapon", gun_uid );
            out.member( "mode", ccb::domains::items::gun_get_mode_id( *(fx.remote.get_wielded_item()) ) );
            out.member( "origin", fx.remote.pos_abs() );
            out.member( "target", target_mon->pos_abs() );
            out.member( "grant_seq", fx.peer().turn.grant_seq );
            out.member( "inventory_revision", fx.peer().pickup.revision );
            out.end_object();
            fx.push_and_process( oss.str() );
        };
        send_fire( "prepare" );
        REQUIRE( fx.peer().firearm.weapon == gun_uid );
        send_fire( "FIRE" );
        CHECK( fx.remote.get_wielded_item()->ammo_remaining() == 9 );
        fx.sync_client_inventory( client_mirror );
        REQUIRE( client_mirror.get_wielded_item() );
        CHECK( client_mirror.get_wielded_item()->ammo_remaining() == 9 );

        // Throw a stone/throwing stack from inventory.
        fx.advance_turn();
        fx.remote.i_add( item( itype_id( "test_throwing_stack" ), calendar::turn, 5 ) );
        const item_location stack_loc = find_carried_loc( fx.remote, itype_id( "test_throwing_stack" ) );
        REQUIRE( stack_loc );
        const cata_mp::throw_intent throw_req =
            cata_mp::make_throw_intent( fx.remote, stack_loc );
        fx.sync_client_inventory( client_mirror );

        std::ostringstream oss;
        JsonOut out( oss );
        out.start_object();
        out.member( "type", "action" );
        out.member( "action", "throw" );
        out.member( "method", "hand" );
        out.member( "origin", throw_req.origin );
        out.member( "target", target_mon->pos_abs() );
        out.member( "blind_from", std::optional<tripoint_abs_ms>() );
        out.member( "source", "carried" );
        out.member( "source_position", throw_req.item.position );
        out.member( "path", throw_req.item.path );
        out.member( "wielded", throw_req.wielded );
        out.member( "disposition" );
        out.start_object();
        out.member( "action", "drop" );
        out.member( "container", 0 );
        out.member( "pocket", 0 );
        out.end_object();
        out.member( "inventory_revision", fx.peer().pickup.revision );
        out.member( "grant_seq", fx.peer().turn.grant_seq );
        out.end_object();
        fx.push_and_process( oss.str() );
        CHECK( fx.remote.charges_of( itype_id( "test_throwing_stack" ) ) == 4 );
        get_creature_tracker().remove( *target_mon );
    }

    // 6. Crafting via inventory_activity("craft") + step completion + client sync.
    {
        fx.advance_turn( 200 );
        fx.remote.remove_weapon();
        const recipe_id recipe( "cudgel_test_charged_fast_stepless" );
        REQUIRE( recipe.is_valid() );
        fx.remote.learn_recipe( &recipe.obj() );
        fx.remote.set_skill_level( recipe->skill_used, recipe->difficulty );
        fx.remote.set_knowledge_level( recipe->skill_used, recipe->difficulty );
        for( const auto &req_skill : recipe->required_skills ) {
            fx.remote.set_skill_level( req_skill.first, req_skill.second );
            fx.remote.set_knowledge_level( req_skill.first, req_skill.second );
        }
        item_location material = here.add_item_or_charges_ret_loc(
                                     fx.remote.pos_bub(), item( itype_id( "2x4" ) ) );
        here.add_item_or_charges( fx.remote.pos_bub(),
                                  tool_with_ammo( itype_id( "soldering_iron_portable" ), 100 ) );
        fx.remote.invalidate_crafting_inventory();
        craft_command cmd( &recipe.obj(), 1, false, &fx.remote, std::nullopt );
        REQUIRE( cmd.prepare() );
        REQUIRE( cmd.prepare_owned_start() );
        fx.sync_client_inventory( client_mirror );

        const std::string start_craft = fx.build_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "craft" );
            out.member( "selection" );
            cmd.serialize_selection( out );
        } );
        fx.push_and_process( start_craft );
        REQUIRE( cata_mp::owns_inventory_activity( fx.remote ) );
        REQUIRE( fx.remote.mind().activity.targets.size() == 1 );
        CHECK_FALSE( material );

        for( int step = 0; step < 50 && fx.remote.mind().activity; ++step ) {
            fx.advance_turn( 200 );
            fx.push_and_process( fx.build_inventory_activity( "step" ) );
        }
        CHECK_FALSE( fx.remote.mind().activity );
        CHECK( fx.remote.items_with( []( const item & it ) {
            return it.typeId() == itype_id( "cudgel" );
        } ).size() >= 1 );

        fx.sync_client_inventory( client_mirror );
        CHECK( client_mirror.items_with( []( const item & it ) {
            return it.typeId() == itype_id( "cudgel" );
        } ).size() >= 1 );
        CHECK( fx.host.items_with( []( const item & it ) {
            return it.typeId() == itype_id( "cudgel" );
        } ).empty() );
    }

    // 7. Dialogue via inventory_activity("dialogue") -> mission acceptance -> client mission sync.
    {
        fx.advance_turn();
        ccb::domains::character::reset_all_missions( fx.host );
        ccb::domains::character::reset_all_missions( fx.remote );
        get_missions().clear_all();

        npc &provider = spawn_npc( { 62, 60 }, "test_talker" );
        provider.setpos( here, fx.remote.pos_bub() + tripoint::east );
        provider.set_hunger( 0 );
        provider.set_thirst( 0 );
        provider.set_sleepiness( 0 );
        provider.chatbin.first_topic = "TALK_MISSION_LIST";

        const mission_type_id test_mission_id( "TEST_MISSION_GENERIC_REWARD" );
        mission_type &def = const_cast<mission_type &>( test_mission_id.obj() );
        const restore_on_out_of_scope restore_start( def.start );
        const restore_on_out_of_scope restore_dlg( def.dialogue );
        def.start = []( mission *, Character & ) {};
        def.dialogue["offer"] = to_translation( "Replay offer." );
        def.dialogue["accepted"] = to_translation( "Replay accepted." );
        mission *task = get_missions().reserve_new( test_mission_id, provider.getID() );
        REQUIRE( task != nullptr );
        provider.chatbin.missions = { task };

        const std::string start_dlg = fx.build_inventory_activity( "start", [&]( JsonOut & out ) {
            out.member( "kind", "dialogue" );
            out.member( "target_npc", provider.getID().get_value() );
            out.member( "target", provider.pos_abs() );
        } );
        JsonValue start_val = json_loader::from_string( start_dlg );
        JsonObject start_req_obj = start_val.get_object();
        start_req_obj.allow_omitted_members();
        const std::string start_reply = cata_mp::execute_inventory_activity_request(
                                            fx.remote, here, start_req_obj,
                                            fx.peer().inventory_activity, fx.peer().pickup, true );
        REQUIRE( fx.peer().inventory_activity.dialogue_session != nullptr );

        JsonValue start_reply_val = json_loader::from_string( start_reply );
        JsonObject start_reply_obj = start_reply_val.get_object();
        start_reply_obj.allow_omitted_members();
        const std::string dlg_activity_id = start_reply_obj.get_string( "activity" );
        cata_mp::dialogue_view_prompt current_prompt;
        start_reply_obj.read( "dialogue_prompt", current_prompt, true );
        REQUIRE_FALSE( current_prompt.options.empty() );

        const auto choose_dlg = [&]( int response_index ) {
            const std::string req = fx.build_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "dialogue_session", static_cast<int64_t>( current_prompt.session_id ) );
                out.member( "response_revision",
                            static_cast<int64_t>( current_prompt.response_revision ) );
                out.member( "response_index", response_index );
            }, dlg_activity_id );
            JsonValue val = json_loader::from_string( req );
            JsonObject obj = val.get_object();
            obj.allow_omitted_members();
            const std::string reply = cata_mp::execute_inventory_activity_request(
                                          fx.remote, here, obj, fx.peer().inventory_activity,
                                          fx.peer().pickup, true );
            JsonValue reply_val = json_loader::from_string( reply );
            JsonObject reply_obj = reply_val.get_object();
            reply_obj.allow_omitted_members();
            if( reply_obj.has_object( "dialogue_prompt" ) ) {
                reply_obj.read( "dialogue_prompt", current_prompt, true );
            }
            return reply;
        };

        // Select "Tell me about it." -> "I'll do it!" -> close dialogue.
        choose_dlg( 0 );
        const std::string accept_reply = choose_dlg( 0 );
        CHECK( task->get_assigned_player_id() == fx.remote.getID() );
        CHECK( fx.remote.get_active_missions() == std::vector<mission *> { task } );
        CHECK( fx.host.get_active_missions().empty() );

        JsonValue accept_val = json_loader::from_string( accept_reply );
        JsonObject accept_obj = accept_val.get_object();
        accept_obj.allow_omitted_members();
        REQUIRE( accept_obj.has_object( "missions" ) );
        cata_mp::apply_mission_view( accept_obj.get_object( "missions" ), client_mirror );
        CHECK( client_mirror.get_active_missions() == std::vector<mission *> { task } );

        cata_mp::dialogue_view_prompt prompt;
        accept_obj.read( "dialogue_prompt", prompt, true );
        int quit_idx = -1;
        for( size_t i = 0; i < prompt.options.size(); ++i ) {
            if( prompt.options[i].quit_candidate ) {
                quit_idx = static_cast<int>( i );
                break;
            }
        }
        REQUIRE( quit_idx >= 0 );
        choose_dlg( quit_idx );
        CHECK( fx.peer().inventory_activity.dialogue_session == nullptr );
    }
}
