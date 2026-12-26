#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "legacy_frontends/avatar.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/systems/flexbuffer_json.h"
#include "legacy_frontends/game.h"
#include "domains/items/inventory.h"
#include <item.h>
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_crafting.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_vehicles.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include <sim/world/world_runtime.h>
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "player_helpers.h"


static const itype_id itype_2x4( "2x4" );
static const itype_id itype_apple( "apple" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_unknown_remove_type_test_( "__unknown_remove_type_test__" );

TEST_CASE( "lua_platform_game_handles_fail_closed_after_owner_retirement", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 3 );
    item value;
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_item(
            value, { "retired_item", value.uid().get_value(), 0, 0, 0, {} }, runtime, 1 );
    CHECK( runtime.has_live_owner() );

    owner->retire();

    CHECK_FALSE( runtime.has_live_owner() );
    CHECK_FALSE( runtime.is_active_match( runtime ) );
    const std::optional<cata::lua_platform::game_handle_error> error =
        handle.validation_error( runtime, 1 );
    REQUIRE( error );
    CHECK( error->code == "stale_runtime" );
}

TEST_CASE( "lua_platform_game_handles_reject_destroyed_items", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 5 );
    std::optional<cata::lua_platform::game_handle> handle;
    {
        item value;
        handle = cata::lua_platform::game_handle::from_item(
                     value, { "destroyed_item", value.uid().get_value(), 0, 0, 0, {} },
                     runtime, 1 );
        const std::optional<cata::lua_platform::game_handle_error> before_destroy =
            handle->validation_error( runtime, 1 );
        REQUIRE( before_destroy );
        CHECK( before_destroy->code == "invalid_item" );
    }

    const std::optional<cata::lua_platform::game_handle_error> error =
        handle->validation_error( runtime, 1 );
    REQUIRE( error );
    CHECK( error->code == "destroyed" );
}

TEST_CASE( "lua_platform_item_handles_reject_null_item_instances", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 12 );
    item value;
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_item(
            value, { "null_item", value.uid().get_value(), 0, 0, 0, {} },
            runtime, 1 );

    const std::optional<cata::lua_platform::game_handle_error> error =
        handle.validation_error( runtime, 1 );
    REQUIRE( error );
    CHECK( error->code == "invalid_item" );
}

TEST_CASE( "lua_platform_item_transform_retires_old_handle_and_reissues_identity",
           "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 13 );
    item value( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    const cata::lua_platform::game_handle old_handle =
        cata::lua_platform::game_handle::from_item(
            value, { "character_carried", value.uid().get_value(), 0, 0, 0, {} },
            runtime, 1 );

    CHECK_FALSE( old_handle.validation_error( runtime, 1 ) );
    cata::lua_platform::retire_item_handle_identity( value );

    const std::optional<cata::lua_platform::game_handle_error> stale =
        old_handle.validation_error( runtime, 1 );
    REQUIRE( stale );
    CHECK( stale->code == "stale_item" );

    const cata::lua_platform::game_handle replacement =
        cata::lua_platform::game_handle::from_item(
            value, { "character_carried", value.uid().get_value(), 0, 0, 0, {} },
            runtime, 1 );
    CHECK_FALSE( replacement.validation_error( runtime, 1 ) );
}

TEST_CASE( "lua_platform_item_holder_resolution_rejects_wrong_character",
           "[lua][platform][items]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 14 );
    avatar character;
    if( g != nullptr ) {
        character.bind_world( &g->runtime() );
    }
    character.normalize();
    ccb::domains::character::setID( character,  character_id( 6400 ), true );
    item value( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    const cata::lua_platform::game_handle character_handle =
        cata::lua_platform::game_handle::from_creature(
            character, { "character_inventory", 0, 0, 0, 0, {} },
            runtime, 1 );
    const cata::lua_platform::game_handle item_handle =
        cata::lua_platform::game_handle::from_item(
            value, { "character_inventory", value.uid().get_value(), 0, 0, 0, {} },
            runtime, 1 );

    Character *resolved_character = nullptr;
    item *resolved_item = nullptr;
    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK_FALSE( cata::lua_platform::resolve_exact_item_for_character(
                     character_handle, item_handle, runtime, 1,
                     resolved_character, resolved_item, error ) );
    REQUIRE( error );
    CHECK( error->code == "not_owned" );
    CHECK( resolved_character == &character );
    CHECK( resolved_item == nullptr );
}

TEST_CASE( "lua_platform_item_page_is_the_only_public_traversal_entry",
           "[lua][platform][items][pagination]" )
{
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_item_api(
        services,
    []() {
        return cata::lua_platform::game_handle_runtime();
    },
    []() {
        return std::size_t( 1 );
    },
    []() {},
    []() {},
    []() {
        return calendar::turn;
    } );

    const sol::table items = services["items"];
    REQUIRE( items.valid() );
    CHECK( items["page"].valid() );
    CHECK_FALSE( items["pockets"].valid() );
    CHECK_FALSE( items["contents"].valid() );

    const sol::table inventory = services["inventory"];
    REQUIRE( inventory.valid() );
    CHECK( inventory["remove_type"].valid() );
    CHECK_FALSE( inventory["find"].valid() );
    CHECK_FALSE( inventory["list"].valid() );
    CHECK_FALSE( inventory["filter"].valid() );
}

TEST_CASE( "lua_platform_inventory_remove_type_matches_character_removal_scope",
           "[lua][platform][items][mutation][semantic]" )
{
    // Native f_remove_item_with delegates through talker_character directly
    // to Character::remove_items_with; this service does the same, preserving
    // that method's inventory, worn, wielded, and nested-item traversal.
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 32 );
    constexpr std::size_t world_generation = 1;

    avatar native_character;
    if( g != nullptr ) {
        native_character.bind_world( &g->runtime() );
    }
    native_character.normalize();
    native_character.bind_world( &g->runtime() );
    ccb::domains::character::setID( native_character,  character_id( 6401 ), true );
    item &native_inventory_match = native_character.inventory_state().inv->add_item(
                                       item( itype_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() ), false, false,
                                       false );
    item native_nested_container( itype_debug_backpack, calendar::turn, item::default_charges_tag{},
                                  &g->runtime() );
    REQUIRE( native_nested_container.put_in(
                 item( itype_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() ),
                 pocket_type::CONTAINER ).success() );
    item &native_inventory_container = native_character.inventory_state().inv->add_item(
                                           std::move( native_nested_container ),
                                           false, false, false );
    item *native_nested_match = nullptr;
    for( item *contained : native_inventory_container.all_items_top() ) {
        if( contained->typeId() == itype_backpack ) {
            native_nested_match = contained;
        }
    }
    REQUIRE( native_nested_match != nullptr );
    item native_worn_match( itype_backpack );
    const auto native_worn = native_character.wear_item(
                                 native_worn_match, false, false, true, true );
    REQUIRE( native_worn.has_value() );
    REQUIRE( native_character.has_item( native_inventory_match ) );
    REQUIRE( native_character.has_item( native_inventory_container ) );
    REQUIRE( native_character.has_item( *native_nested_match ) );
    REQUIRE( native_character.has_item( **native_worn ) );
    item native_wielded_match( itype_rock );
    REQUIRE( native_character.Character::wield(
                 native_wielded_match, std::nullopt, false ) );
    item_location native_wielded_location = native_character.get_wielded_item();
    REQUIRE( native_wielded_location );
    item *native_wielded_item = native_wielded_location.get_item();
    REQUIRE( native_wielded_item != nullptr );
    REQUIRE( native_character.has_item( *native_wielded_item ) );

    const auto native_backpacks = native_character.remove_items_with(
    []( const item & entry ) {
        return entry.typeId() == itype_backpack;
    } );
    CHECK( native_backpacks.size() == 3 );
    CHECK_FALSE( native_character.is_wearing( itype_backpack ) );
    CHECK_FALSE( native_character.has_amount( itype_backpack, 1 ) );
    const auto native_rocks = native_character.remove_items_with(
    []( const item & entry ) {
        return entry.typeId() == itype_rock;
    } );
    CHECK( native_rocks.size() == 1 );
    CHECK_FALSE( native_character.has_weapon() );
    native_character.inventory_state().inv->add_item( item( itype_2x4 ), false, false, false );
    const auto native_unknown = native_character.remove_items_with(
    []( const item & entry ) {
        return entry.typeId() == itype_unknown_remove_type_test_;
    } );
    CHECK( native_unknown.empty() );
    CHECK( native_character.has_amount( itype_2x4, 1 ) );

    avatar character;
    if( g != nullptr ) {
        character.bind_world( &g->runtime() );
    }
    character.normalize();
    character.bind_world( &g->runtime() );
    ccb::domains::character::setID( character,  character_id( 6402 ), true );

    item &inventory_match = character.inventory_state().inv->add_item(
                                item( itype_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() ), false, false,
                                false );
    item nested_container( itype_debug_backpack, calendar::turn, item::default_charges_tag{},
                           &g->runtime() );
    REQUIRE( nested_container.put_in(
                 item( itype_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() ),
                 pocket_type::CONTAINER ).success() );
    item &nested_inventory_container = character.inventory_state().inv->add_item(
                                           std::move( nested_container ), false, false, false );
    item *nested_inventory_match = nullptr;
    for( item *contained : nested_inventory_container.all_items_top() ) {
        if( contained->typeId() == itype_backpack ) {
            nested_inventory_match = contained;
        }
    }
    REQUIRE( nested_inventory_match != nullptr );
    item worn_match( itype_backpack );
    const auto worn = character.wear_item(
                          worn_match, false, false, true, true );
    REQUIRE( worn.has_value() );
    item wielded_match( itype_rock );
    REQUIRE( character.Character::wield(
                 wielded_match, std::nullopt, false ) );

    const cata::lua_platform::game_handle character_handle =
        cata::lua_platform::game_handle::from_creature(
            character, { "avatar", character.getID().get_value(), 0, 0, 0, {} },
            runtime, world_generation );
    const cata::lua_platform::game_handle removed_item_handle =
        cata::lua_platform::game_handle::from_item(
            inventory_match,
    { "character_inventory", inventory_match.uid().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    const cata::lua_platform::game_handle nested_item_handle =
        cata::lua_platform::game_handle::from_item(
            *nested_inventory_match,
    { "character_inventory", nested_inventory_match->uid().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    item_location wielded_location = character.get_wielded_item();
    REQUIRE( wielded_location );
    item *wielded_item = wielded_location.get_item();
    REQUIRE( wielded_item != nullptr );
    REQUIRE( character.has_item( inventory_match ) );
    REQUIRE( character.has_item( nested_inventory_container ) );
    REQUIRE( character.has_item( *nested_inventory_match ) );
    REQUIRE( character.has_item( **worn ) );
    REQUIRE( character.has_item( *wielded_item ) );
    const cata::lua_platform::game_handle wielded_item_handle =
        cata::lua_platform::game_handle::from_item(
            *wielded_item,
    { "character_wielded", wielded_item->uid().get_value(), 0, 0, 0, {} },
    runtime, world_generation );

    sol::state lua;
    sol::table services = lua.create_table();
    int write_gate_calls = 0;
    const auto current_runtime = [&]() {
        return runtime;
    };
    const auto current_world = [&]() {
        return world_generation;
    };
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_item_api(
    services, current_runtime, current_world, []() {}, [&]() {
        ++write_gate_calls;
    }, []() {
        return calendar::turn;
    } );

    const sol::protected_function remove_type =
        services["inventory"]["remove_type"];
    const sol::protected_function_result backpack_result = remove_type(
                character_handle,
                cata::lua_platform::script_game_id( "item", "backpack" ) );
    REQUIRE( backpack_result.valid() );
    const sol::table backpack_envelope = backpack_result.get<sol::table>();
    REQUIRE( backpack_envelope["ok"].get<bool>() );
    const sol::table backpack_value =
        backpack_envelope["value"].get<sol::table>();
    CHECK( backpack_value["removed"].get<std::size_t>() ==
           native_backpacks.size() );
    CHECK_FALSE( character.is_wearing( itype_backpack ) );
    CHECK_FALSE( character.has_amount( itype_backpack, 1 ) );
    CHECK( removed_item_handle.validation_error(
               runtime, world_generation ).has_value() );
    CHECK( nested_item_handle.validation_error(
               runtime, world_generation ).has_value() );

    const sol::protected_function_result wielded_result = remove_type(
                character_handle,
                cata::lua_platform::script_game_id( "item", "rock" ) );
    REQUIRE( wielded_result.valid() );
    const sol::table wielded_envelope = wielded_result.get<sol::table>();
    REQUIRE( wielded_envelope["ok"].get<bool>() );
    CHECK( wielded_envelope["value"].get<sol::table>()
           ["removed"].get<std::size_t>() == native_rocks.size() );
    CHECK_FALSE( character.has_weapon() );
    CHECK( wielded_item_handle.validation_error(
               runtime, world_generation ).has_value() );

    character.inventory_state().inv->add_item( item( itype_2x4 ), false, false, false );
    const std::uint64_t before_unknown_id =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result unknown_result = remove_type(
                character_handle,
                cata::lua_platform::script_game_id(
                    "item", itype_unknown_remove_type_test_.str() ) );
    REQUIRE( unknown_result.valid() );
    const sol::table unknown_envelope = unknown_result.get<sol::table>();
    REQUIRE( unknown_envelope["ok"].get<bool>() );
    CHECK( unknown_envelope["value"].get<sol::table>()
           ["removed"].get<std::size_t>() == native_unknown.size() );
    CHECK( cata::lua_platform::item_holder_mutation_generation() ==
           before_unknown_id );
    CHECK( character.has_amount( itype_2x4, 1 ) );

    avatar &avatar_decoy = character;
    item &avatar_decoy_apple = avatar_decoy.inventory_state().inv->add_item(
                                   item( itype_apple ), false, false, false );
    REQUIRE( avatar_decoy.has_item( avatar_decoy_apple ) );
    npc native_npc;
    if( g != nullptr ) {
        native_npc.bind_world( &g->runtime() );
    }
    native_npc.normalize();
    native_npc.bind_world( &g->runtime() );
    ccb::domains::character::setID( native_npc,  character_id( 6410 ), true );
    item &native_npc_apple = native_npc.inventory_state().inv->add_item(
                                 item( itype_apple, calendar::turn, item::default_charges_tag{}, &g->runtime() ), false, false,
                                 false );
    REQUIRE( native_npc.has_item( native_npc_apple ) );
    const auto native_npc_removed = native_npc.remove_items_with(
    []( const item & entry ) {
        return entry.typeId() == itype_apple;
    } );
    CHECK( native_npc_removed.size() == 1 );

    npc platform_npc;
    if( g != nullptr ) {
        platform_npc.bind_world( &g->runtime() );
    }
    platform_npc.normalize();
    platform_npc.bind_world( &g->runtime() );
    ccb::domains::character::setID( platform_npc,  character_id( 6411 ), true );
    item &platform_npc_apple = platform_npc.inventory_state().inv->add_item(
                                   item( itype_apple, calendar::turn, item::default_charges_tag{}, &g->runtime() ), false, false,
                                   false );
    REQUIRE( platform_npc.has_item( platform_npc_apple ) );
    cata::lua_platform::register_npc_handle_identity( platform_npc );
    const cata::lua_platform::game_handle npc_handle =
        cata::lua_platform::game_handle::from_creature(
            platform_npc, { "npc", platform_npc.getID().get_value(), 0, 0, 0, {} },
            runtime, world_generation );
    const sol::protected_function_result npc_result = remove_type(
                npc_handle, cata::lua_platform::script_game_id( "item", "apple" ) );
    REQUIRE( npc_result.valid() );
    const sol::table npc_envelope = npc_result.get<sol::table>();
    REQUIRE( npc_envelope["ok"].get<bool>() );
    CHECK( npc_envelope["value"].get<sol::table>()
           ["removed"].get<std::size_t>() == native_npc_removed.size() );
    CHECK_FALSE( platform_npc.has_amount( itype_apple, 1 ) );
    CHECK( avatar_decoy.has_amount( itype_apple, 1 ) );
    CHECK( write_gate_calls == 4 );
    cata::lua_platform::retire_npc_handle_identity( platform_npc );
}

TEST_CASE( "lua_platform_carried_items_excludes_null_weapon_when_unarmed", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 21 );
    constexpr std::size_t world_generation = 1;

    avatar character;
    if( g != nullptr ) {
        character.bind_world( &g->runtime() );
    }
    character.normalize();
    character.bind_world( &g->runtime() );
    ccb::domains::character::setID( character, character_id( 6412 ), true );

    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [&]() {
        return runtime;
    };
    const auto current_world = [&]() {
        return world_generation;
    };
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_item_api(
    services, current_runtime, current_world, []() {}, []() {}, []() {
        return calendar::turn;
    } );

    const cata::lua_platform::game_handle character_handle =
        cata::lua_platform::game_handle::from_creature(
            character, { "avatar", character.getID().get_value(), 0, 0, 0, {} },
            runtime, world_generation );
    const sol::protected_function carried_items =
        services["inventory"]["carried_items"];
    const sol::protected_function item_snapshot =
        services["items"]["snapshot"];

    const auto expect_carried_count = [&]( const std::size_t expected ) {
        const std::vector<item_location> native_items = character.all_items_loc();
        CHECK( native_items.size() == expected );
        for( const item_location &loc : native_items ) {
            CHECK( loc );
            CHECK_FALSE( loc->is_null() );
        }
        const sol::protected_function_result call = carried_items( character_handle );
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const sol::table items = envelope["value"].get<sol::table>();
        REQUIRE( items.size() == expected );
        for( std::size_t i = 1; i <= expected; ++i ) {
            const cata::lua_platform::game_handle handle =
                items[i].get<cata::lua_platform::game_handle>();
            CHECK_FALSE( handle.validation_error( runtime, world_generation ).has_value() );
            const sol::protected_function_result snap_call = item_snapshot( handle );
            REQUIRE( snap_call.valid() );
            const sol::table snap_env = snap_call.get<sol::table>();
            CHECK( snap_env["ok"].get<bool>() );
        }
    };

    REQUIRE_FALSE( character.has_weapon() );
    expect_carried_count( 0 );

    item worn_pack( itype_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    REQUIRE( worn_pack.put_in(
                 item( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() ),
                 pocket_type::CONTAINER ).success() );
    const auto worn = character.wear_item( worn_pack, false, false, true, true );
    REQUIRE( worn.has_value() );
    REQUIRE_FALSE( character.has_weapon() );
    expect_carried_count( 2 );

    item wielded_stick( itype_2x4, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    REQUIRE( character.Character::wield( wielded_stick, std::nullopt, false ) );
    REQUIRE( character.has_weapon() );
    expect_carried_count( 3 );

    character.remove_weapon();
    REQUIRE_FALSE( character.has_weapon() );
    expect_carried_count( 2 );
}


#endif // CATA_ENABLE_LUA_PLATFORM
