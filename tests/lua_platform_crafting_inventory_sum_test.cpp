#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/pimpl.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/enums.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include <item.h>
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_crafting.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include <sim/world/world_runtime.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "domains/character/char_crafting_ops.h"

static const faction_id faction_no_faction( "no_faction" );
static const faction_id faction_tacoma_commune( "tacoma_commune" );
static const itype_id itype_apple( "apple" );
static const itype_id itype_bandages( "bandages" );
static const itype_id itype_rock( "rock" );
static const recipe_id recipe_cudgel_test_no_tools( "cudgel_test_no_tools" );
static const recipe_id
recipe_faction_base_bare_bones_NPC_camp_0( "faction_base_bare_bones_NPC_camp_0" );
static const ter_str_id ter_t_floor( "t_floor" );
static const vproto_id vehicle_prototype_test_cargo_space( "test_cargo_space" );

TEST_CASE( "lua_platform_inventory_has_items_sum_matches_native_condition",
           "[lua][platform][items][semantic]" )
{
    clear_avatar();
    clear_vehicles();
    clear_map_without_vision();
    struct cleanup_map_state {
        ~cleanup_map_state() {
            clear_vehicles();
            clear_map_without_vision();
            clear_avatar();
        }
    } cleanup;

    map &here = get_map();
    avatar &alpha = get_avatar();
    alpha.normalize();
    ccb::domains::character::setID( alpha, character_id( 6490 ), true );
    const tripoint_bub_ms alpha_pos( 60, 60, 0 );
    alpha.setpos( here, alpha_pos );
    item alpha_rock( itype_rock );
    REQUIRE( alpha.Character::wield( alpha_rock, std::nullopt, false ) );

    npc beta;
    beta.bind_world( here.world() );
    beta.normalize();
    ccb::domains::character::setID( beta, character_id( 6491 ), true );
    cata::lua_platform::register_npc_handle_identity( beta );
    struct cleanup_npc_handle_identity {
        npc &value;
        ~cleanup_npc_handle_identity() {
            cata::lua_platform::retire_npc_handle_identity( value );
        }
    } retire_beta_identity{ beta };
    REQUIRE( beta.get_faction_id() == faction_no_faction );
    const tripoint_bub_ms beta_pos( 65, 60, 0 );
    beta.spawn_at_precise( here.get_abs( beta_pos ) );
    item beta_apple( itype_apple );
    REQUIRE( beta.Character::wield( beta_apple, std::nullopt, false ) );

    const tripoint_bub_ms alpha_vehicle_pos( 90, 60, 0 );
    const tripoint_bub_ms beta_vehicle_pos( 95, 60, 0 );
    const tripoint_bub_ms unrelated_vehicle_pos( 100, 60, 0 );
    REQUIRE( ter_t_floor.is_valid() );
    for( const tripoint_bub_ms &pos : {
             alpha_vehicle_pos, beta_vehicle_pos,
             unrelated_vehicle_pos
         } ) {
        here.ter_set( pos, ter_t_floor.id() );
    }

    vehicle *alpha_vehicle = here.add_vehicle(
                                 vehicle_prototype_test_cargo_space, alpha_vehicle_pos,
                                 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( alpha_vehicle != nullptr );
    alpha_vehicle->set_owner( alpha.get_faction_id() );
    std::optional<vpart_reference> alpha_cargo =
        here.veh_at( alpha_vehicle_pos ).cargo();
    REQUIRE( alpha_cargo.has_value() );
    alpha_cargo->vehicle().add_item( here, alpha_cargo->part(), item( itype_apple ) );
    alpha_cargo->vehicle().add_item( here, alpha_cargo->part(), item( itype_apple ) );

    vehicle *beta_vehicle = here.add_vehicle(
                                vehicle_prototype_test_cargo_space, beta_vehicle_pos,
                                0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( beta_vehicle != nullptr );
    beta_vehicle->set_owner( beta.get_faction_id() );
    std::optional<vpart_reference> beta_cargo =
        here.veh_at( beta_vehicle_pos ).cargo();
    REQUIRE( beta_cargo.has_value() );
    beta_cargo->vehicle().add_item( here, beta_cargo->part(), item( itype_rock ) );

    vehicle *unrelated_vehicle = here.add_vehicle(
                                     vehicle_prototype_test_cargo_space,
                                     unrelated_vehicle_pos,
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( unrelated_vehicle != nullptr );
    REQUIRE( g->runtime().factions()->is_valid( faction_tacoma_commune ) );
    REQUIRE( faction_tacoma_commune != alpha.get_faction_id() );
    REQUIRE( faction_tacoma_commune != beta.get_faction_id() );
    unrelated_vehicle->set_owner( faction_tacoma_commune );
    std::optional<vpart_reference> unrelated_cargo =
        here.veh_at( unrelated_vehicle_pos ).cargo();
    REQUIRE( unrelated_cargo.has_value() );
    unrelated_cargo->vehicle().add_item( here, unrelated_cargo->part(),
                                         item( itype_bandages ) );

    constexpr std::size_t world_generation = 1;
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 64 );
    const cata::lua_platform::game_handle alpha_handle =
        cata::lua_platform::game_handle::from_creature(
            alpha,
    { "avatar", alpha.getID().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    const cata::lua_platform::game_handle beta_handle =
        cata::lua_platform::game_handle::from_creature(
            beta,
    { "npc", beta.getID().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [&]() {
        return runtime;
    };
    const auto current_world = []() {
        return world_generation;
    };
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_item_api(
    services, current_runtime, current_world, []() {}, []() {}, []() {
        return calendar::turn;
    } );
    const sol::protected_function has_items_sum =
        services["inventory"]["has_items_sum"];

    dialogue native_dialogue( get_talker_for( alpha ), get_talker_for( beta ) );
    if( g != nullptr ) {
        native_dialogue.bind_world( &g->runtime() );
    }
    const auto compare_sum = [&]( const bool is_npc,
                                  const cata::lua_platform::game_handle & target,
    std::initializer_list<std::pair<const char *, double>> requested ) {
        sol::table entries = lua.create_table();
        std::size_t index = 1;
        for( const auto &entry : requested ) {
            sol::table row = lua.create_table();
            row["item"] = cata::lua_platform::script_game_id( "item", entry.first );
            row["amount"] = entry.second;
            entries[index++] = row;
        }
        const Character *ch = native_dialogue.const_actor( is_npc )->get_const_character();
        REQUIRE( ch != nullptr );
        temp_crafting_inventory available_inventory = ch->crafting_inventory( ch->pos_bub(), pickup_range );
        std::set<vehicle *> vehicles_found;
        for( const wrapped_vehicle &wv : here.get_vehicles() ) {
            if( wv.v->owner == ch->get_faction_id() ) {
                for( const tripoint_abs_ms &veh_pt : wv.v->get_points() ) {
                    if( optional_vpart_position vp = here.veh_at( veh_pt ) ) {
                        vp->form_inventory( here, available_inventory, vehicles_found );
                    }
                }
            }
        }
        double coverage = 0.0;
        for( const auto &entry : requested ) {
            const itype_id item_id( entry.first );
            const double count_present = available_inventory.amount_of( item_id );
            const double charges_present = available_inventory.charges_of( item_id );
            coverage += std::max( count_present, charges_present ) / entry.second;
        }
        const bool expected = coverage >= 1.0;
        const sol::protected_function_result call = has_items_sum( target, entries );
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const bool actual = envelope["value"].get<bool>();
        CHECK( actual == expected );
        return actual;
    };

    CHECK( compare_sum( false, alpha_handle, { { "apple", 2.0 } } ) );
    CHECK( compare_sum( false, alpha_handle, { { "rock", 1.0 } } ) );
    CHECK( compare_sum( false, alpha_handle, { { "apple", 4.0 }, { "rock", 2.0 } } ) );
    CHECK( compare_sum( true, beta_handle, { { "rock", 1.0 } } ) );
    CHECK( compare_sum( true, beta_handle, { { "apple", 1.0 } } ) );
    CHECK_FALSE( compare_sum( true, beta_handle, { { "apple", 2.0 } } ) );
    CHECK( compare_sum( true, beta_handle, { { "rock", 2.0 }, { "apple", 2.0 } } ) );
    CHECK_FALSE( compare_sum( false, alpha_handle, { { "bandages", 1.0 } } ) );
    CHECK_FALSE( compare_sum( true, beta_handle, { { "bandages", 1.0 } } ) );
}

TEST_CASE( "lua_platform_recipe_mutations_match_native_talk_effects",
           "[lua][platform][recipes][mutation][semantic]" )
{
    clear_avatar();
    struct cleanup_avatar_state {
        ~cleanup_avatar_state() {
            clear_avatar();
        }
    } cleanup;

    avatar &alpha = get_avatar();
    alpha.normalize();
    ccb::domains::character::setID( alpha, character_id( 6498 ), true );

    npc beta;
    beta.bind_world( alpha.world() );
    beta.normalize();
    ccb::domains::character::setID( beta, character_id( 6499 ), true );
    cata::lua_platform::register_npc_handle_identity( beta );
    struct cleanup_npc_handle_identity {
        npc &value;
        ~cleanup_npc_handle_identity() {
            cata::lua_platform::retire_npc_handle_identity( value );
        }
    } retire_beta_identity{ beta };

    REQUIRE( recipe_cudgel_test_no_tools.is_valid() );
    REQUIRE( recipe_faction_base_bare_bones_NPC_camp_0.is_valid() );
    const recipe &regular = recipe_cudgel_test_no_tools.obj();
    const recipe &never_learn = recipe_faction_base_bare_bones_NPC_camp_0.obj();
    REQUIRE( regular.category.is_valid() );
    REQUIRE_FALSE( regular.subcategory.empty() );
    REQUIRE( never_learn.never_learn );

    constexpr std::size_t world_generation = 67;
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 67 );
    const cata::lua_platform::game_handle alpha_handle =
        cata::lua_platform::game_handle::from_creature(
            alpha,
    { "avatar", alpha.getID().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    const cata::lua_platform::game_handle beta_handle =
        cata::lua_platform::game_handle::from_creature(
            beta,
    { "npc", beta.getID().get_value(), 0, 0, 0, {} },
    runtime, world_generation );

    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [&]() {
        return runtime;
    };
    const auto current_world = []() {
        return world_generation;
    };
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_crafting_api(
    services, current_runtime, current_world, []() {}, []() {} );

    const sol::protected_function learn = services["recipes"]["learn"];
    const sol::protected_function forget = services["recipes"]["forget"];
    const sol::protected_function forget_category =
        services["recipes"]["forget_category"];
    const auto service_after = []( sol::protected_function_result & call ) {
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const sol::table value = envelope["value"].get<sol::table>();
        return value["after"].get<bool>();
    };

    dialogue native_pair( get_talker_for( alpha ), get_talker_for( beta ) );
    if( g != nullptr ) {
        native_pair.bind_world( &g->runtime() );
    }
    ccb::domains::character::forget_recipe( alpha,  &regular );
    native_pair.actor( false )->learn_recipe( recipe_cudgel_test_no_tools );
    const bool native_avatar_learned = alpha.knows_recipe( &regular );
    REQUIRE( native_avatar_learned );
    ccb::domains::character::forget_recipe( alpha,  &regular );
    sol::protected_function_result avatar_learn_call = learn(
                alpha_handle,
                cata::lua_platform::script_game_id( "recipe", recipe_cudgel_test_no_tools.str() ), false );
    CHECK( service_after( avatar_learn_call ) == native_avatar_learned );
    CHECK( alpha.knows_recipe( &regular ) == native_avatar_learned );

    alpha.learn_recipe( &regular );
    native_pair.actor( false )->forget_recipe( recipe_cudgel_test_no_tools );
    const bool native_avatar_forgotten = alpha.knows_recipe( &regular );
    REQUIRE_FALSE( native_avatar_forgotten );
    alpha.learn_recipe( &regular );
    sol::protected_function_result avatar_forget_call = forget(
                alpha_handle,
                cata::lua_platform::script_game_id( "recipe", recipe_cudgel_test_no_tools.str() ) );
    CHECK( service_after( avatar_forget_call ) == native_avatar_forgotten );
    CHECK( alpha.knows_recipe( &regular ) == native_avatar_forgotten );

    ccb::domains::character::forget_recipe( alpha,  &never_learn );
    native_pair.actor( false )->learn_recipe( recipe_faction_base_bare_bones_NPC_camp_0 );
    const bool native_never_learned = alpha.knows_recipe( &never_learn );
    REQUIRE_FALSE( native_never_learned );
    sol::protected_function_result never_learn_call = learn(
                alpha_handle,
                cata::lua_platform::script_game_id( "recipe", recipe_faction_base_bare_bones_NPC_camp_0.str() ),
                false );
    CHECK_FALSE( service_after( never_learn_call ) );
    CHECK( alpha.knows_recipe( &never_learn ) == native_never_learned );

    ccb::domains::character::forget_recipe( beta,  &regular );
    native_pair.actor( true )->learn_recipe( recipe_cudgel_test_no_tools );
    const bool native_npc_learned = beta.knows_recipe( &regular );
    REQUIRE( native_npc_learned );
    ccb::domains::character::forget_recipe( beta,  &regular );
    sol::protected_function_result npc_learn_call = learn(
                beta_handle,
                cata::lua_platform::script_game_id( "recipe", recipe_cudgel_test_no_tools.str() ), false );
    CHECK( service_after( npc_learn_call ) == native_npc_learned );
    CHECK( beta.knows_recipe( &regular ) == native_npc_learned );

    beta.learn_recipe( &regular );
    native_pair.actor( true )->forget_recipe( recipe_cudgel_test_no_tools );
    const bool native_npc_forgotten = beta.knows_recipe( &regular );
    REQUIRE_FALSE( native_npc_forgotten );
    beta.learn_recipe( &regular );
    sol::protected_function_result npc_forget_call = forget(
                beta_handle,
                cata::lua_platform::script_game_id( "recipe", recipe_cudgel_test_no_tools.str() ) );
    CHECK( service_after( npc_forget_call ) == native_npc_forgotten );
    CHECK( beta.knows_recipe( &regular ) == native_npc_forgotten );

    ccb::domains::character::forget_recipe( alpha,  &regular );
    dialogue avatar_beta_pair( get_talker_for( beta ), get_talker_for( alpha ) );
    if( g != nullptr ) {
        avatar_beta_pair.bind_world( &g->runtime() );
    }
    avatar_beta_pair.actor( true )->learn_recipe( recipe_cudgel_test_no_tools );
    const bool native_avatar_beta_learned = alpha.knows_recipe( &regular );
    REQUIRE( native_avatar_beta_learned );
    ccb::domains::character::forget_recipe( alpha,  &regular );
    sol::protected_function_result avatar_beta_learn_call = learn(
                alpha_handle,
                cata::lua_platform::script_game_id( "recipe", recipe_cudgel_test_no_tools.str() ), false );
    CHECK( service_after( avatar_beta_learn_call ) == native_avatar_beta_learned );
    CHECK( alpha.knows_recipe( &regular ) == native_avatar_beta_learned );

    const cata::lua_platform::script_game_id category_id(
        "crafting_category", regular.category.str() );
    alpha.learn_recipe( &regular );
    for( const recipe *def : recipes_from_cat( ccb::domains::character::get_learned_recipes( alpha ),
            regular.category, "", alpha.world() ).first ) {
        ccb::domains::character::forget_recipe( alpha,  def );
    }
    REQUIRE_FALSE( alpha.knows_recipe( &regular ) );
    alpha.learn_recipe( &regular );
    sol::protected_function_result category_forget_call = forget_category(
                alpha_handle, category_id );
    REQUIRE( category_forget_call.valid() );
    const sol::table category_envelope = category_forget_call.get<sol::table>();
    CHECK( category_envelope["ok"].get<bool>() );
    CHECK_FALSE( alpha.knows_recipe( &regular ) );

    alpha.learn_recipe( &regular );
    for( const recipe *def : recipes_from_cat( ccb::domains::character::get_learned_recipes( alpha ),
            regular.category, regular.subcategory, alpha.world() ).first ) {
        ccb::domains::character::forget_recipe( alpha,  def );
    }
    REQUIRE_FALSE( alpha.knows_recipe( &regular ) );
    alpha.learn_recipe( &regular );
    sol::protected_function_result subcategory_forget_call = forget_category(
                alpha_handle, category_id, regular.subcategory );
    REQUIRE( subcategory_forget_call.valid() );
    const sol::table subcategory_envelope =
        subcategory_forget_call.get<sol::table>();
    CHECK( subcategory_envelope["ok"].get<bool>() );
    CHECK_FALSE( alpha.knows_recipe( &regular ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
