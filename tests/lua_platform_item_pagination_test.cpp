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
static const itype_id itype_battery( "battery" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );

TEST_CASE( "lua_platform_inventory_consume_by_type_matches_native_talker_search",
           "[lua][platform][items][mutation][semantic]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 33 );
    constexpr std::size_t world_generation = 1;
    avatar character;
    if( g != nullptr ) {
        character.bind_world( &g->runtime() );
    }
    character.normalize();
    character.bind_world( &g->runtime() );
    ccb::domains::character::setID( character,  character_id( 6403 ), true );
    item initial_apple( itype_apple );
    character.set_wielded_item( initial_apple );
    REQUIRE( character.has_amount( itype_apple, 1 ) );
    item &apple = *character.get_wielded_item();

    const cata::lua_platform::game_handle character_handle =
        cata::lua_platform::game_handle::from_creature(
            character, { "avatar", character.getID().get_value(), 0, 0, 0, {} },
            runtime, world_generation );
    const cata::lua_platform::game_handle apple_handle =
        cata::lua_platform::game_handle::from_item(
            apple, { "character_inventory", apple.uid().get_value(), 0, 0, 0, {} },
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
    const sol::protected_function consume =
        services["inventory"]["consume_by_type"];

    // Native f_consume_item falls through to has_amount(count) even when a
    // positive requested charge amount is unavailable.
    const std::uint64_t epoch_before_amount =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result amount_result = consume(
                character_handle,
                cata::lua_platform::script_game_id( "item", "apple" ), 1, 9 );
    REQUIRE( amount_result.valid() );
    const sol::table amount_envelope = amount_result.get<sol::table>();
    REQUIRE( amount_envelope["ok"].get<bool>() );
    const sol::table amount_value = amount_envelope["value"].get<sol::table>();
    CHECK( amount_value["matched"].get<bool>() );
    CHECK( amount_value["count"].get<int>() == 1 );
    CHECK( amount_value["charges"].get<int>() == 9 );
    CHECK_FALSE( character.has_amount( itype_apple, 1 ) );
    CHECK( cata::lua_platform::item_holder_mutation_generation() >
           epoch_before_amount );
    CHECK( apple_handle.validation_error(
               runtime, world_generation ).has_value() );

    // A zero count with unavailable charges reaches native has_amount(id, 0),
    // which matches and performs no mutation rather than showing the popup.
    const std::uint64_t epoch_before_zero =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result zero_result = consume(
                character_handle,
                cata::lua_platform::script_game_id( "item", "apple" ), 0, 2 );
    REQUIRE( zero_result.valid() );
    const sol::table zero_envelope = zero_result.get<sol::table>();
    REQUIRE( zero_envelope["ok"].get<bool>() );
    CHECK( zero_envelope["value"].get<sol::table>()
           ["matched"].get<bool>() );
    CHECK( cata::lua_platform::item_holder_mutation_generation() ==
           epoch_before_zero );

    const std::uint64_t epoch_before_out_of_range =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result out_of_range_result = consume(
                character_handle,
                cata::lua_platform::script_game_id( "item", "apple" ),
                static_cast<std::int64_t>( std::numeric_limits<int>::max() ) + 1,
                0 );
    CHECK_FALSE( out_of_range_result.valid() );
    CHECK( cata::lua_platform::item_holder_mutation_generation() ==
           epoch_before_out_of_range );

    // count-by-charges item types move count to charges when charges is zero.
    REQUIRE( item::count_by_charges( itype_battery ) );
    item battery( itype_battery );
    battery.charges = 5;
    character.set_wielded_item( battery );
    item &stored_battery = *character.get_wielded_item();
    const cata::lua_platform::game_handle battery_handle =
        cata::lua_platform::game_handle::from_item(
            stored_battery, { "character_inventory", stored_battery.uid().get_value(), 0, 0, 0, {} },
            runtime, world_generation );
    const std::uint64_t epoch_before_partial_charges =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result battery_result = consume(
                character_handle,
                cata::lua_platform::script_game_id( "item", "battery" ), 2, 0 );
    REQUIRE( battery_result.valid() );
    const sol::table battery_envelope = battery_result.get<sol::table>();
    REQUIRE( battery_envelope["ok"].get<bool>() );
    const sol::table battery_value = battery_envelope["value"].get<sol::table>();
    CHECK( battery_value["matched"].get<bool>() );
    CHECK( battery_value["count"].get<int>() == 0 );
    CHECK( battery_value["charges"].get<int>() == 2 );
    CHECK( character.charges_of( itype_battery ) == 3 );
    CHECK( cata::lua_platform::item_holder_mutation_generation() >
           epoch_before_partial_charges );
    const auto partially_consumed_battery = battery_handle.resolve_item(
            runtime, world_generation );
    REQUIRE( partially_consumed_battery );
    CHECK( partially_consumed_battery.value->charges == 3 );

    const std::uint64_t epoch_before_full_charges =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result full_battery_result = consume(
                character_handle,
                cata::lua_platform::script_game_id( "item", "battery" ), 0, 3 );
    REQUIRE( full_battery_result.valid() );
    const sol::table full_battery_envelope = full_battery_result.get<sol::table>();
    REQUIRE( full_battery_envelope["ok"].get<bool>() );
    CHECK( full_battery_envelope["value"].get<sol::table>()
           ["matched"].get<bool>() );
    CHECK_FALSE( character.has_amount( itype_battery, 1 ) );
    CHECK( cata::lua_platform::item_holder_mutation_generation() >
           epoch_before_full_charges );
    CHECK( battery_handle.validation_error(
               runtime, world_generation ).has_value() );

    // talker_character's in_tools=true path includes ammo stored in tools.
    item tool( itype_soldering_iron_portable );
    item cell( itype_medium_battery_cell );
    cell.ammo_set( itype_battery, 5 );
    REQUIRE( tool.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( tool.ammo_remaining() == 5 );
    character.set_wielded_item( tool );
    item &stored_tool = *character.get_wielded_item();
    const std::uint64_t epoch_before_tool_charges =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result tool_result = consume(
                character_handle,
                cata::lua_platform::script_game_id( "item", "battery" ), 0, 2 );
    REQUIRE( tool_result.valid() );
    const sol::table tool_envelope = tool_result.get<sol::table>();
    REQUIRE( tool_envelope["ok"].get<bool>() );
    CHECK( tool_envelope["value"].get<sol::table>()
           ["matched"].get<bool>() );
    CHECK( stored_tool.ammo_remaining() == 3 );
    CHECK( cata::lua_platform::item_holder_mutation_generation() >
           epoch_before_tool_charges );
    CHECK( write_gate_calls == 6 );

    // Do not invoke the unmatched branch in this headless test: production
    // calls the native modal popup directly, with no Lua notice text limit.
}

TEST_CASE( "lua_platform_item_page_binds_cursor_to_root_and_generations",
           "[lua][platform][items][pagination][semantic]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime active_runtime( owner, 31 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 31 );
    std::size_t active_world = 1;

    avatar character;
    if( g != nullptr ) {
        character.bind_world( &g->runtime() );
    }
    character.normalize();
    character.bind_world( &g->runtime() );
    ccb::domains::character::setID( character,  character_id( 6401 ), true );
    character.inventory_state().inv->add_item(
        item( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() ), false, false, false );
    character.inventory_state().inv->add_item(
        item( itype_2x4, calendar::turn, item::default_charges_tag{}, &g->runtime() ), false, false, false );
    item nested_container( itype_debug_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    REQUIRE( nested_container.put_in(
                 item( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() ), pocket_type::CONTAINER ).success() );
    character.inventory_state().inv->add_item(
        std::move( nested_container ), false, false, false );

    const cata::lua_platform::game_handle character_handle =
        cata::lua_platform::game_handle::from_creature(
            character, { "character", character.getID().get_value(), 0, 0, 0, {} },
            active_runtime, active_world );

    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [&]() {
        return active_runtime;
    };
    const auto current_world = [&]() {
        return active_world;
    };
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_item_api(
    services, current_runtime, current_world, []() {}, []() {}, []() {
        return calendar::turn;
    } );

    const sol::table holder = lua.create_table_with(
                                  "kind", "character",
                                  "character", character_handle,
                                  "slot", "inventory" );
    const sol::table options = lua.create_table_with(
                                   "page_size", 1,
                                   "max_depth", 8,
                                   "recursive", true );
    const sol::table item_services = services["items"];
    const sol::protected_function page = item_services["page"];

    const sol::protected_function_result first_result = page( holder, options );
    REQUIRE( first_result.valid() );
    const sol::table first_envelope = first_result.get<sol::table>();
    REQUIRE( first_envelope["ok"].get<bool>() );
    const sol::table first_page = first_envelope["value"].get<sol::table>();
    REQUIRE( first_page["returned"].get<std::size_t>() == 1 );
    REQUIRE_FALSE( first_page["complete"].get<bool>() );
    REQUIRE( first_page["truncated"].get<bool>() );
    REQUIRE( first_page["stop_reason"].get<std::string>() == "page" );
    REQUIRE( first_page["continuation"].is<sol::table>() );
    const sol::table continuation =
        first_page["continuation"].get<sol::table>();

    const sol::protected_function_result next_result =
        page( holder, options, continuation );
    REQUIRE( next_result.valid() );
    const sol::table next_envelope = next_result.get<sol::table>();
    REQUIRE( next_envelope["ok"].get<bool>() );
    CHECK( next_envelope["value"].get<sol::table>()["returned"].get<std::size_t>() == 1 );

    const sol::protected_function_result reused_result =
        page( holder, options, continuation );
    REQUIRE( reused_result.valid() );
    const sol::table reused_envelope = reused_result.get<sol::table>();
    CHECK_FALSE( reused_envelope["ok"].get<bool>() );
    CHECK( reused_envelope["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_continuation" );

    active_world = 1;
    const sol::protected_function_result second_first_result = page( holder, options );
    REQUIRE( second_first_result.valid() );
    const sol::table second_first = second_first_result.get<sol::table>();
    const sol::table second_value = second_first["value"].get<sol::table>();
    const sol::table second_continuation =
        second_value["continuation"].get<sol::table>();
    active_world = 2;
    const sol::protected_function_result wrong_world_result =
        page( holder, options, second_continuation );
    REQUIRE( wrong_world_result.valid() );
    const sol::table wrong_world = wrong_world_result.get<sol::table>();
    CHECK_FALSE( wrong_world["ok"].get<bool>() );
    CHECK( wrong_world["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_continuation" );

    active_world = 1;
    active_runtime = cata::lua_platform::game_handle_runtime( owner, 31 );
    const sol::protected_function_result owner_first_result = page( holder, options );
    REQUIRE( owner_first_result.valid() );
    const sol::table owner_first = owner_first_result.get<sol::table>();
    REQUIRE( owner_first["ok"].get<bool>() );
    const sol::table owner_value = owner_first["value"].get<sol::table>();
    const sol::table owner_continuation =
        owner_value["continuation"].get<sol::table>();

    active_runtime = other_runtime;
    const sol::protected_function_result wrong_owner_result =
        page( holder, options, owner_continuation );
    REQUIRE( wrong_owner_result.valid() );
    const sol::table wrong_owner = wrong_owner_result.get<sol::table>();
    CHECK_FALSE( wrong_owner["ok"].get<bool>() );
    CHECK( wrong_owner["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_continuation" );

    active_runtime = cata::lua_platform::game_handle_runtime( owner, 31 );
    const sol::protected_function_result third_first_result = page( holder, options );
    REQUIRE( third_first_result.valid() );
    const sol::table third_first = third_first_result.get<sol::table>();
    const sol::table third_value = third_first["value"].get<sol::table>();
    const sol::table mutation_continuation =
        third_value["continuation"].get<sol::table>();
    cata::lua_platform::bump_item_query_mutation_epoch();
    const sol::protected_function_result stale_result =
        page( holder, options, mutation_continuation );
    REQUIRE( stale_result.valid() );
    const sol::table stale_envelope = stale_result.get<sol::table>();
    CHECK_FALSE( stale_envelope["ok"].get<bool>() );
    CHECK( stale_envelope["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_continuation" );

    const sol::table depth_options = lua.create_table_with(
                                         "page_size", 256,
                                         "max_depth", 0,
                                         "recursive", true );
    const sol::protected_function_result depth_result = page( holder, depth_options );
    REQUIRE( depth_result.valid() );
    const sol::table depth_envelope = depth_result.get<sol::table>();
    REQUIRE( depth_envelope["ok"].get<bool>() );
    const sol::table depth_page = depth_envelope["value"].get<sol::table>();
    CHECK_FALSE( depth_page["complete"].get<bool>() );
    CHECK( depth_page["truncated"].get<bool>() );
    CHECK( depth_page["stop_reason"].get<std::string>() == "max_depth" );

    character.inventory_state().inv->clear();
    for( int index = 0; index < 65; ++index ) {
        item entry( itype_rock );
        entry.set_var( "page_entry", index );
        character.inventory_state().inv->add_item( std::move( entry ), false, false, false );
    }
    cata::lua_platform::bump_item_query_mutation_epoch();
    lua.open_libraries( sol::lib::base );
    lua["services"] = services;
    lua["holder"] = holder;
    const sol::protected_function_result default_pages = lua.safe_script( R"(
        local page = services.items.page
        local first = page(holder).value
        assert(first.returned == 64 and not first.complete)
        local cursor = first.continuation
        for _, invalid in ipairs({false, 7, "bad", function() end}) do
            assert(not pcall(page, holder, invalid, cursor))
        end
        local resumed = page(holder, nil, cursor)
        assert(resumed.ok)
        local last = resumed.value
        assert(last.returned == 1 and last.complete and last.continuation == nil)
        local seen = {}
        for _, entry in ipairs(first.items) do seen[entry.uid] = true end
        assert(not seen[last.items[1].uid])
        local reused = page(holder, nil, cursor)
        assert(not reused.ok and reused.error.code == "stale_continuation")
        local unknown = page(holder, nil, {continuation_id=0})
        assert(not unknown.ok and unknown.error.code == "stale_continuation")
    )", sol::script_pass_on_error );
    REQUIRE( default_pages.valid() );
}



#endif // CATA_ENABLE_LUA_PLATFORM
