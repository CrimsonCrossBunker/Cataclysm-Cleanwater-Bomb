#include "domains/character/char_inventory_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vision_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/items/item_uid.h"
#include "domains/creatures/monster_uid.h"
#include "domains/npc/npc_opinion.h"
#include "domains/character/pimpl.h"
#include "domains/systems/ret_val.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/dialogue/talker.h"
#include "domains/npc/faction.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_effects.h"
#include "scripting/lua_platform/lua_platform_factions.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_proficiencies.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"

static const efftype_id effect_currently_busy( "currently_busy" );
static const faction_id faction_hells_raiders( "hells_raiders" );
static const faction_id faction_your_followers( "your_followers" );
static const proficiency_id proficiency_prof_carving( "prof_carving" );

TEST_CASE( "lua_migrated_social_conditions_match_native_talker_slots",
           "[lua][platform][npc][conditions][semantic]" )
{
    clear_avatar();
    clear_npcs();
    clear_map_without_vision();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
        clear_avatar();
        clear_map_without_vision();
    } );
    avatar &player = get_avatar();
    npc &alpha = spawn_npc( player.pos_bub().xy() + point::south, "thug" );
    npc &beta = spawn_npc( player.pos_bub().xy() + point::north, "thug" );
    alpha.set_fac( faction_your_followers );
    beta.set_fac( faction_hells_raiders );
    alpha.set_attitude( NPCATT_FOLLOW );
    beta.set_attitude( NPCATT_KILL );
    beta.assigned_camp = tripoint_abs_omt{ 31, 32, 0 };
    beta.rules.set_flag( ally_rule::allow_pick_up );
    beta.rules.set_flag( ally_rule::allow_bash );
    beta.rules.set_specific_override_state( ally_rule::allow_bash, false );
    alpha.op_of_u.owed = 3;
    beta.op_of_u.owed = 8;
    faction *alpha_faction = alpha.get_faction();
    faction *beta_faction = beta.get_faction();
    REQUIRE( alpha_faction != nullptr );
    REQUIRE( beta_faction != nullptr );
    REQUIRE( alpha_faction != beta_faction );
    const int previous_alpha_trust = alpha_faction->trusts_u;
    const int previous_beta_trust = beta_faction->trusts_u;
    const on_out_of_scope restore_trust( [alpha_faction, beta_faction,
                   previous_alpha_trust, previous_beta_trust]() {
        alpha_faction->trusts_u = previous_alpha_trust;
        beta_faction->trusts_u = previous_beta_trust;
    } );
    alpha_faction->trusts_u = 1;
    beta_faction->trusts_u = 8;

    dialogue context( get_talker_for( alpha ), get_talker_for( beta ) );
    const auto owed_condition = []( const const_dialogue & d ) {
        const npc *n = d.const_actor( true )->get_const_npc();
        const Character *u = d.const_actor( false )->get_const_character();
        return n != nullptr && u != nullptr && n->opinion_of( u->getID() ).owed >= 8;
    };
    const auto trust_condition = []( const const_dialogue & d ) {
        const faction *f = d.const_actor( true )->get_const_npc() != nullptr ?
                           d.const_actor( true )->get_const_npc()->get_faction() : nullptr;
        return f != nullptr && f->trusts_u >= 8;
    };
    const talk_predicate friend_condition = dialogue_data::actor_state( "friendly", false );
    const talk_predicate npc_friend_condition = dialogue_data::actor_state( "friendly", true );
    const talk_predicate npc_hostile_condition = dialogue_data::actor_state( "hostile", true );
    const auto npc_pickup_rule_condition = []( const const_dialogue & d ) {
        const npc *n = d.const_actor( true )->get_const_npc();
        return n != nullptr && n->rules.has_flag( ally_rule::allow_pick_up );
    };
    const auto npc_bash_rule_condition = []( const const_dialogue & d ) {
        const npc *n = d.const_actor( true )->get_const_npc();
        return n != nullptr && n->rules.has_flag( ally_rule::allow_bash );
    };
    const auto npc_unknown_rule_condition = []( const const_dialogue & ) {
        return false;
    };
    const auto npc_bash_override_condition = []( const const_dialogue & d ) {
        const npc *n = d.const_actor( true )->get_const_npc();
        return n != nullptr && n->rules.has_override_enable( ally_rule::allow_bash );
    };
    const auto npc_assigned_camp_condition = []( const const_dialogue & d ) {
        const npc *n = d.const_actor( true )->get_const_npc();
        return n != nullptr && n->assigned_camp.has_value();
    };
    const auto npc_unknown_override_condition = []( const const_dialogue & ) {
        return false;
    };

    namespace platform = cata::lua_platform;
    sol::state lua;
    sol::table services = lua.create_table();
    const platform::game_handle_runtime_owner_ptr owner =
        platform::make_game_handle_runtime_owner();
    const platform::game_handle_runtime runtime{ owner, 1 };
    const auto current_world = []() {
        return std::size_t( 1 );
    };
    platform::install_value_type_api( lua, services, []() {} );
    platform::install_game_handle_api( lua, services, [runtime]() {
        return runtime;
    }, current_world, []() {} );
    platform::install_npc_api( services, [runtime]() {
        return runtime;
    }, current_world, []() {}, []() {}, []() {} );
    platform::install_faction_api( services, [runtime]() {
        return runtime;
    }, current_world, []() {}, []() {} );
    platform::install_proficiency_api( services, [runtime]() {
        return runtime;
    }, current_world, []() {}, []() {} );
    platform::register_npc_handle_identity( alpha );
    platform::register_npc_handle_identity( beta );
    const platform::game_handle alpha_handle = platform::game_handle::from_creature(
                alpha, { "npc", alpha.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    const platform::game_handle beta_handle = platform::game_handle::from_creature(
                beta, { "npc", beta.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    const auto npc_proficiency_condition = []( const const_dialogue & d ) {
        return d.const_actor( true )->knows_proficiency( proficiency_prof_carving );
    };
    const sol::protected_function has_proficiency =
        services["proficiencies"]["has_id_text"];
    const auto platform_knows_proficiency = [&]( const platform::game_handle & handle ) {
        const sol::protected_function_result call = has_proficiency( handle,
                proficiency_prof_carving.str() );
        REQUIRE( call.valid() );
        const sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    };
    alpha.add_proficiency( proficiency_prof_carving, true );
    ccb::domains::character::lose_proficiency( beta,  proficiency_prof_carving );
    CHECK_FALSE( npc_proficiency_condition( context ) );
    CHECK( platform_knows_proficiency( alpha_handle ) );
    CHECK_FALSE( platform_knows_proficiency( beta_handle ) );
    CHECK( npc_proficiency_condition( context ) ==
           platform_knows_proficiency( beta_handle ) );
    const std::string unknown_proficiency = "prof_unregistered_npc_condition_test";
    CHECK_FALSE( proficiency_id( unknown_proficiency ).is_valid() );
    const sol::protected_function_result unknown_proficiency_call =
        has_proficiency( beta_handle, unknown_proficiency );
    REQUIRE( unknown_proficiency_call.valid() );
    const sol::table unknown_proficiency_result = unknown_proficiency_call;
    REQUIRE( unknown_proficiency_result["ok"].get<bool>() );
    CHECK_FALSE( unknown_proficiency_result["value"].get<bool>() );
    ccb::domains::character::lose_proficiency( alpha,  proficiency_prof_carving );
    beta.add_proficiency( proficiency_prof_carving, true );
    CHECK( npc_proficiency_condition( context ) );
    CHECK_FALSE( platform_knows_proficiency( alpha_handle ) );
    CHECK( platform_knows_proficiency( beta_handle ) );
    CHECK( npc_proficiency_condition( context ) ==
           platform_knows_proficiency( beta_handle ) );

    const sol::protected_function get_npc = services["npcs"]["get"];
    sol::protected_function_result alpha_call = get_npc( alpha_handle );
    REQUIRE( alpha_call.valid() );
    const sol::table alpha_result = alpha_call;
    REQUIRE( alpha_result["ok"].get<bool>() );
    const sol::table alpha_snapshot = alpha_result["value"];
    sol::protected_function_result beta_call = get_npc( beta_handle );
    REQUIRE( beta_call.valid() );
    const sol::table beta_result = beta_call;
    REQUIRE( beta_result["ok"].get<bool>() );
    const sol::table beta_snapshot = beta_result["value"];
    CHECK( npc_assigned_camp_condition( context ) ==
           beta_snapshot["has_assigned_camp"].get<bool>() );
    beta.assigned_camp.reset();
    const bool native_without_assignment = npc_assigned_camp_condition( context );
    const sol::protected_function_result beta_without_assignment_call =
        get_npc( beta_handle );
    REQUIRE( beta_without_assignment_call.valid() );
    const sol::table beta_without_assignment_result = beta_without_assignment_call;
    REQUIRE( beta_without_assignment_result["ok"].get<bool>() );
    CHECK( native_without_assignment ==
           beta_without_assignment_result["value"]["has_assigned_camp"].get<bool>() );
    const dialogue camp_avatar_beta_context( get_talker_for( alpha ),
            get_talker_for( player ) );
    CHECK_FALSE( npc_assigned_camp_condition( camp_avatar_beta_context ) );
    const sol::protected_function ai_rules = services["npcs"]["ai_rules"];
    const sol::protected_function_result beta_rules_call = ai_rules( beta_handle );
    REQUIRE( beta_rules_call.valid() );
    const sol::table beta_rules_result = beta_rules_call;
    REQUIRE( beta_rules_result["ok"].get<bool>() );
    const sol::table beta_ai_rules = beta_rules_result["value"];
    const sol::protected_function for_character =
        services["factions"]["for_character"];
    sol::protected_function_result alpha_faction_call = for_character( alpha_handle );
    REQUIRE( alpha_faction_call.valid() );
    const sol::table alpha_faction_result = alpha_faction_call;
    REQUIRE( alpha_faction_result["ok"].get<bool>() );
    const sol::table alpha_faction_snapshot = alpha_faction_result["value"];
    sol::protected_function_result faction_call = for_character( beta_handle );
    REQUIRE( faction_call.valid() );
    const sol::table faction_result = faction_call;
    REQUIRE( faction_result["ok"].get<bool>() );
    const sol::table faction_snapshot = faction_result["value"];

    const bool owed_from_platform =
        beta_snapshot["opinion"]["owed"].get<int>() >= 8;
    const bool trust_from_platform =
        faction_snapshot["reputation"]["trusts"].get<int>() >= 8;
    const bool friend_from_platform =
        alpha_snapshot["friendly"].get<bool>();
    const sol::table beta_allies = beta_ai_rules["allies"];
    const sol::table beta_overrides = beta_ai_rules["overrides"];
    const auto contains_rule = []( const sol::table & rules,
    const std::string & name ) {
        for( std::size_t index = 1; index <= rules.size(); ++index ) {
            if( rules[index].get<std::string>() == name ) {
                return true;
            }
        }
        return false;
    };
    const sol::object bash_override =
        beta_overrides.get<sol::object>( "allow_bash" );
    const sol::object unknown_override =
        beta_overrides.get<sol::object>( "UNKNOWN_RULE" );
    CHECK( beta_snapshot["opinion"]["owed"].get<int>() == 8 );
    CHECK( alpha_faction_snapshot["reputation"]["trusts"].get<int>() == 1 );
    CHECK( faction_snapshot["reputation"]["trusts"].get<int>() == 8 );
    const dialogue player_debt_context( get_talker_for( player ), get_talker_for( beta ) );
    CHECK( owed_condition( player_debt_context ) == owed_from_platform );
    CHECK_FALSE( owed_condition( context ) );
    CHECK( beta.opinion_of( alpha.getID() ).owed == 0 );
    CHECK( owed_from_platform );
    CHECK( trust_condition( context ) == trust_from_platform );
    CHECK( trust_from_platform );
    CHECK( friend_condition( context ) == friend_from_platform );
    CHECK( friend_from_platform );
    // Native npc_friend passes get_player_character(); the Platform NPC
    // snapshot computes friendly against get_avatar(). Both currently name g->u.
    CHECK( static_cast<Character *>( &player ) == &get_player_character() );
    CHECK_FALSE( beta_snapshot["friendly"].get<bool>() );
    CHECK( npc_friend_condition( context ) ==
           beta_snapshot["friendly"].get<bool>() );
    CHECK( npc_hostile_condition( context ) ==
           beta_snapshot["enemy"].get<bool>() );
    CHECK( npc_hostile_condition( context ) );
    CHECK( npc_pickup_rule_condition( context ) ==
           contains_rule( beta_allies, "allow_pick_up" ) );
    CHECK( npc_pickup_rule_condition( context ) );
    CHECK( npc_bash_rule_condition( context ) ==
           contains_rule( beta_allies, "allow_bash" ) );
    CHECK_FALSE( npc_bash_rule_condition( context ) );
    CHECK( bash_override.get_type() != sol::type::nil );
    CHECK_FALSE( bash_override.as<bool>() );
    CHECK( npc_bash_override_condition( context ) ==
           ( bash_override.get_type() != sol::type::nil ) );
    CHECK( npc_bash_override_condition( context ) );
    CHECK( unknown_override.get_type() == sol::type::nil );
    CHECK( npc_unknown_rule_condition( context ) ==
           contains_rule( beta_allies, "UNKNOWN_RULE" ) );
    CHECK_FALSE( npc_unknown_rule_condition( context ) );
    CHECK( npc_unknown_override_condition( context ) ==
           ( unknown_override.get_type() != sol::type::nil ) );
    CHECK_FALSE( npc_unknown_override_condition( context ) );

    dialogue avatar_beta_context( get_talker_for( alpha ),
                                  get_talker_for( player ) );
    CHECK_FALSE( npc_friend_condition( avatar_beta_context ) );
    CHECK_FALSE( npc_hostile_condition( avatar_beta_context ) );
    CHECK_FALSE( npc_pickup_rule_condition( avatar_beta_context ) );
    CHECK_FALSE( npc_bash_override_condition( avatar_beta_context ) );

    monster &monster_beta = spawn_test_monster(
                                "mon_zombie", player.pos_bub() + tripoint::east );
    dialogue monster_beta_context( get_talker_for( alpha ),
                                   get_talker_for( monster_beta ) );
    CHECK_FALSE( npc_proficiency_condition( monster_beta_context ) );
    // The generated interlocutor lowerer has the matching Character-subtype
    // guard, so native talker::knows_proficiency's default false result is
    // returned before the Character-only Platform service is called.
    CHECK_FALSE( npc_friend_condition( monster_beta_context ) );
    CHECK_FALSE( npc_hostile_condition( monster_beta_context ) );
    CHECK_FALSE( npc_pickup_rule_condition( monster_beta_context ) );
    CHECK_FALSE( npc_bash_override_condition( monster_beta_context ) );

    beta.set_attitude( NPCATT_FOLLOW );
    sol::protected_function_result following_call = get_npc( beta_handle );
    REQUIRE( following_call.valid() );
    const sol::table following_result = following_call;
    REQUIRE( following_result["ok"].get<bool>() );
    const sol::table following_snapshot = following_result["value"];
    CHECK( npc_friend_condition( context ) ==
           following_snapshot["friendly"].get<bool>() );
    CHECK( npc_friend_condition( context ) );
    CHECK( npc_hostile_condition( context ) ==
           following_snapshot["enemy"].get<bool>() );
    CHECK_FALSE( npc_hostile_condition( context ) );
}

TEST_CASE( "lua_migrated_npc_nearby_and_service_conditions_match_native",
           "[lua][platform][npc][conditions][semantic]" )
{
    clear_avatar();
    clear_npcs();
    clear_map_without_vision();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
        clear_avatar();
        clear_map_without_vision();
    } );

    avatar &player = get_avatar();
    ccb::domains::maps::build_map_cache( get_map(),  player.pos_bub().z() );
    npc &beta = spawn_npc( player.pos_bub().xy() + point::east, "thug" );
    npc &far_role = spawn_npc( player.pos_bub().xy() + point( 49, 0 ), "thug" );
    monster &monster_beta = spawn_test_monster(
                                "mon_zombie", player.pos_bub() + tripoint::north );
    beta.companion_mission_role_id = "scout";
    far_role.companion_mission_role_id = "out_of_range";
    player.identity().cash = 101;
    dialogue context( get_talker_for( player ), get_talker_for( beta ) );
    const auto role_condition = [&]( const const_dialogue & d ) {
        const Creature *origin = d.const_actor( false )->get_const_creature();
        if( origin == nullptr ) {
            return false;
        }
        return !g->runtime().creatures()->get_npcs_if( [&]( const npc & candidate ) {
            return candidate.posz() == origin->posz() &&
                   candidate.companion_mission_role_id == "scout" &&
                   rl_dist( origin->pos_abs(), candidate.pos_abs() ) <= 48;
        } ).empty();
    };
    const auto see_condition = []( const const_dialogue & d ) {
        const Creature *observer = d.const_actor( true )->get_const_creature();
        const Creature *subject = d.const_actor( false )->get_const_creature();
        return observer != nullptr && subject != nullptr && observer->sees( get_map(), *subject );
    };
    const auto service_condition = []( const const_dialogue & d ) {
        return !d.const_actor( true )->has_effect( effect_currently_busy, bodypart_str_id::NULL_ID() ) &&
               d.const_actor( false )->cash() >= 100.5;
    };

    namespace platform = cata::lua_platform;
    sol::state lua;
    sol::table services = lua.create_table();
    const platform::game_handle_runtime_owner_ptr owner =
        platform::make_game_handle_runtime_owner();
    const platform::game_handle_runtime runtime{ owner, 1 };
    const auto current_world = []() {
        return std::size_t( 1 );
    };
    platform::install_value_type_api( lua, services, []() {} );
    platform::install_game_handle_api( lua, services, [runtime]() {
        return runtime;
    }, current_world, []() {} );
    platform::install_npc_api( services, [runtime]() {
        return runtime;
    }, current_world, []() {}, []() {}, []() {} );
    platform::install_creature_api( services, [runtime]() {
        return runtime;
    }, current_world, []() {}, []() {} );
    platform::install_effect_api( services, [runtime]() {
        return runtime;
    }, current_world, []() {}, []() {} );
    platform::register_npc_handle_identity( beta );
    const platform::game_handle avatar_handle = platform::game_handle::from_creature(
                player, { "avatar", player.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    const platform::game_handle beta_handle = platform::game_handle::from_creature(
                beta, { "npc", beta.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    const tripoint_abs_ms monster_position = get_map().get_abs( monster_beta.pos_bub() );
    const platform::game_handle monster_handle = platform::game_handle::from_creature(
                monster_beta, { "monster", monster_beta.uid().get_value(),
                                monster_position.x(), monster_position.y(), monster_position.z(), {}
                              },
                runtime, 1 );
    const on_out_of_scope retire_beta( [&]() {
        platform::retire_npc_handle_identity( beta );
    } );

    const auto role_nearby_from_platform = [&]() {
        const sol::protected_function has_role_nearby =
            services["npcs"]["has_role_nearby"];
        const sol::protected_function_result call =
            has_role_nearby( avatar_handle, "scout", 48 );
        REQUIRE( call.valid() );
        const sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    };
    const auto sees_alpha_from_platform = [&]( const platform::game_handle & observer ) {
        const sol::protected_function can_see = services["creatures"]["can_see"];
        const sol::protected_function_result call =
            can_see( observer, avatar_handle );
        REQUIRE( call.valid() );
        const sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    };
    const auto service_from_platform = [&](
                                           const platform::game_handle & interlocutor,
    const double minimum_cash ) {
        const sol::protected_function has_effect = services["effects"]["has"];
        const sol::protected_function_result busy_call = has_effect(
                    interlocutor,
                    platform::script_game_id( "effect", "currently_busy" ) );
        REQUIRE( busy_call.valid() );
        const sol::table busy_result = busy_call;
        REQUIRE( busy_result["ok"].get<bool>() );
        const sol::protected_function snapshot = services["characters"]["snapshot"];
        const sol::protected_function_result cash_call = snapshot( avatar_handle );
        REQUIRE( cash_call.valid() );
        const sol::table cash_result = cash_call;
        REQUIRE( cash_result["ok"].get<bool>() );
        const sol::table cash_snapshot = cash_result["value"];
        return !busy_result["value"].get<bool>() &&
               cash_snapshot["cash"].get<int>() >= minimum_cash;
    };

    CHECK( role_condition( context ) == role_nearby_from_platform() );
    CHECK( role_condition( context ) );
    CHECK( see_condition( context ) == sees_alpha_from_platform( beta_handle ) );
    dialogue monster_context( get_talker_for( player ), get_talker_for( monster_beta ) );
    CHECK( see_condition( monster_context ) == sees_alpha_from_platform( monster_handle ) );
    CHECK( service_condition( monster_context ) ==
           service_from_platform( monster_handle, 100.5 ) );
    CHECK( service_condition( monster_context ) );

    beta.add_effect( effect_currently_busy, 10_turns, body_part_arm_l.id(), false, 1, true );
    CHECK( service_condition( context ) == service_from_platform( beta_handle, 100.5 ) );
    CHECK_FALSE( service_condition( context ) );
    beta.remove_effect( effect_currently_busy, body_part_arm_l.id() );
    CHECK( service_condition( context ) == service_from_platform( beta_handle, 100.5 ) );
    CHECK( service_condition( context ) );
    player.identity().cash = 100;
    CHECK( service_condition( context ) == service_from_platform( beta_handle, 100.5 ) );
    CHECK_FALSE( service_condition( context ) );

    beta.companion_mission_role_id.clear();
    far_role.companion_mission_role_id = "scout";
    CHECK( role_condition( context ) == role_nearby_from_platform() );
    CHECK_FALSE( role_condition( context ) );
}
#endif
