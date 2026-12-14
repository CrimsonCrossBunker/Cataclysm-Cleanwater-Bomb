#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/pimpl.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/dialogue/talker.h"
#include "domains/items/inventory.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include <item.h>
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_sol.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

static const flag_id json_flag_FIRE( "FIRE" );
static const itype_id itype_bandages( "bandages" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_heavy_battery_cell( "heavy_battery_cell" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );
static const itype_id itype_test_charged_fast_cutter( "test_charged_fast_cutter" );
static const itype_id itype_water_clean( "water_clean" );
static const ter_str_id ter_t_floor( "t_floor" );

TEST_CASE( "lua_platform_item_conditions_match_native_alpha_beta_and_item_talker",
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
    ccb::domains::character::setID( alpha, character_id( 6510 ), true );
    const tripoint_bub_ms alpha_pos( 60, 60, 0 );
    alpha.setpos( here, alpha_pos );
    item &alpha_rock = alpha.inventory_state().inv->add_item(
                           item( itype_rock ), false, false, false );
    REQUIRE( alpha.has_item( alpha_rock ) );
    alpha_rock.set_flag( json_flag_FIRE );
    item &alpha_water = alpha.inventory_state().inv->add_item(
                            item( itype_water_clean ), false, false, false );
    alpha_water.charges = 3;
    item alpha_tool( itype_soldering_iron_portable );
    item alpha_cell( itype_medium_battery_cell );
    alpha_cell.ammo_set( itype_battery, 5 );
    REQUIRE( alpha_tool.put_in( alpha_cell, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( alpha_tool.ammo_remaining() == 5 );
    item &stored_alpha_tool = alpha.inventory_state().inv->add_item(
                                  std::move( alpha_tool ), false, false, false );
    REQUIRE( alpha.has_item( stored_alpha_tool ) );

    npc beta;
    beta.bind_world( here.world() );
    beta.normalize();
    ccb::domains::character::setID( beta, character_id( 6511 ), true );
    cata::lua_platform::register_npc_handle_identity( beta );
    struct cleanup_npc_handle_identity {
        npc &value;
        ~cleanup_npc_handle_identity() {
            cata::lua_platform::retire_npc_handle_identity( value );
        }
    } retire_beta_identity{ beta };
    const tripoint_bub_ms beta_pos( 65, 60, 0 );
    beta.spawn_at_precise( here.get_abs( beta_pos ) );
    item &beta_bandages = beta.inventory_state().inv->add_item(
                              item( itype_bandages ), false, false, false );
    REQUIRE( beta.has_item( beta_bandages ) );
    item &beta_water = beta.inventory_state().inv->add_item(
                           item( itype_water_clean ), false, false, false );
    beta_water.charges = 2;

    REQUIRE( item::count_by_charges( itype_water_clean ) );
    constexpr std::size_t world_generation = 1;
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 65 );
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
    const sol::protected_function has_items = services["inventory"]["has_items"];
    const sol::protected_function category_count = services["inventory"]["category_count"];
    const sol::protected_function has_item_flag = services["inventory"]["has_item_flag"];
    const sol::protected_function has_item_type_flag = services["inventory"]["has_item_type_flag"];

    dialogue native_pair( get_talker_for( alpha ), get_talker_for( beta ) );
    if( g != nullptr ) {
        native_pair.bind_world( &g->runtime() );
    }
    const auto compare_items = [&]( const bool is_npc, const cata::lua_platform::game_handle & target,
                                    const char *item_id, const std::int64_t count,
    const std::int64_t charges ) {
        const talk_predicate native_condition = dialogue_data::has_items(
                str_or_var( std::string( item_id ) ),
                dbl_or_var( static_cast<double>( count ) ),
                dbl_or_var( static_cast<double>( charges ) ),
                is_npc );
        const bool expected = native_condition( native_pair );
        const sol::protected_function_result call = has_items(
                    target, cata::lua_platform::script_game_id( "item", item_id ),
                    count, charges );
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const bool actual = envelope["value"].get<bool>();
        CHECK( actual == expected );
        return actual;
    };

    CHECK( compare_items( false, alpha_handle, "water_clean", 0, 0 ) );
    CHECK( compare_items( false, alpha_handle, "water_clean", 3, 0 ) );
    CHECK_FALSE( compare_items( false, alpha_handle, "water_clean", 4, 0 ) );
    CHECK( compare_items( false, alpha_handle, "water_clean", 1, 2 ) );
    CHECK_FALSE( compare_items( false, alpha_handle, "water_clean", 1, 4 ) );
    CHECK( compare_items( false, alpha_handle, "rock", 1, 0 ) );
    CHECK_FALSE( compare_items( false, alpha_handle, "bandages", 1, 0 ) );
    CHECK( compare_items( false, alpha_handle, "battery", 0, 3 ) );
    CHECK_FALSE( compare_items( false, alpha_handle, "battery", 0, 6 ) );
    CHECK( compare_items( true, beta_handle, "water_clean", 2, 0 ) );
    CHECK_FALSE( compare_items( true, beta_handle, "water_clean", 3, 0 ) );
    CHECK( compare_items( true, beta_handle, "water_clean", 0, 2 ) );
    CHECK( compare_items( true, beta_handle, "bandages", 1, 0 ) );
    CHECK_FALSE( compare_items( true, beta_handle, "rock", 1, 0 ) );

    const auto compare_category = [&]( const bool is_npc,
                                      const cata::lua_platform::game_handle & target,
    const char *category, const std::optional<int> count ) {
        const Character *ch = native_pair.const_actor( is_npc )->get_const_character();
        REQUIRE( ch != nullptr );
        const item_category_id cat_id( category );
        const int native_threshold = count && *count > 1 &&
                                     *count < std::numeric_limits<int>::max() ? *count : 1;
        const bool expected = ch->items_with( [&cat_id]( const item & entry ) {
            return ccb::domains::items::get_category_shallow( entry ).get_id() == cat_id;
        } ).size() >= static_cast<std::size_t>( native_threshold );
        const sol::protected_function_result call = category_count(
                    target, cata::lua_platform::script_game_id( "item_category", category ) );
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const std::size_t matches = envelope["value"].get<std::size_t>();
        const bool actual = matches >= static_cast<std::size_t>( native_threshold );
        CHECK( actual == expected );
        return actual;
    };

    CHECK( compare_category( false, alpha_handle, "food", std::nullopt ) );
    CHECK( compare_category( false, alpha_handle, "food", 0 ) );
    CHECK( compare_category( false, alpha_handle, "food", -1 ) );
    CHECK( compare_category( false, alpha_handle, "food", 1 ) );
    CHECK_FALSE( compare_category( false, alpha_handle, "food", 2 ) );
    CHECK( compare_category( false, alpha_handle, "food", std::numeric_limits<int>::max() ) );
    CHECK( compare_category( true, beta_handle, "food", std::nullopt ) );
    compare_category( true, beta_handle, "food", 2 );

    const auto compare_item_type_flag = [&]( const bool is_npc,
                                            const cata::lua_platform::game_handle & target,
    const char *flag ) {
        const bool expected =
            native_pair.const_actor( is_npc )->has_item_with_flag( flag_id( flag ) );
        const sol::protected_function_result call = has_item_type_flag(
                    target, cata::lua_platform::script_game_id( "json_flag", flag ) );
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const bool actual = envelope["value"].get<bool>();
        CHECK( actual == expected );
        return actual;
    };

    CHECK( compare_item_type_flag( false, alpha_handle, "EATEN_COLD" ) );
    CHECK( compare_item_type_flag( true, beta_handle, "EATEN_COLD" ) );
    CHECK_FALSE( compare_item_type_flag( false, alpha_handle, "FIRE" ) );
    CHECK( compare_item_type_flag( false, alpha_handle, "UNREGISTERED_LUA_PLATFORM_TEST_FLAG" ) );
    const sol::protected_function_result instance_flag_call = has_item_flag(
                alpha_handle, cata::lua_platform::script_game_id( "json_flag", "FIRE" ) );
    REQUIRE( instance_flag_call.valid() );
    const sol::table instance_flag_envelope = instance_flag_call.get<sol::table>();
    REQUIRE( instance_flag_envelope["ok"].get<bool>() );
    CHECK( instance_flag_envelope["value"].get<bool>() );

    const tripoint_bub_ms loaded_tool_pos( 82, 60, 0 );
    const tripoint_bub_ms empty_tool_pos( 85, 60, 0 );
    REQUIRE( ter_t_floor.is_valid() );
    here.ter_set( loaded_tool_pos, ter_t_floor.id() );
    here.ter_set( empty_tool_pos, ter_t_floor.id() );

    item loaded_tool( itype_test_charged_fast_cutter );
    item battery( itype_heavy_battery_cell );
    battery.ammo_set( itype_battery, 100 );
    REQUIRE( loaded_tool.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    item &loaded_on_map = here.add_item( loaded_tool_pos, std::move( loaded_tool ) );
    item &empty_on_map = here.add_item(
                             empty_tool_pos, item( itype_test_charged_fast_cutter ) );
    item_location loaded_location(
        map_cursor( here, here.get_abs( loaded_tool_pos ) ), &loaded_on_map );
    item_location empty_location(
        map_cursor( here, here.get_abs( empty_tool_pos ) ), &empty_on_map );
    REQUIRE( loaded_location );
    REQUIRE( empty_location );
    const cata::lua_platform::game_handle loaded_handle =
        cata::lua_platform::game_handle::from_item(
            loaded_on_map,
    { "map_item", loaded_on_map.uid().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    const cata::lua_platform::game_handle empty_handle =
        cata::lua_platform::game_handle::from_item(
            empty_on_map,
    { "map_item", empty_on_map.uid().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    const sol::protected_function has_ammo = services["items"]["has_ammo"];
    const auto compare_ammo = [&]( item_location & location,
    const cata::lua_platform::game_handle & tool_handle ) {
        const bool expected =
            ccb::domains::items::ammo_sufficient( *location, &alpha );
        const sol::protected_function_result call = has_ammo( tool_handle, alpha_handle );
        REQUIRE( call.valid() );
        const sol::table envelope = call.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const bool actual = envelope["value"].get<bool>();
        CHECK( actual == expected );
        return actual;
    };
    CHECK( compare_ammo( loaded_location, loaded_handle ) );
    CHECK_FALSE( compare_ammo( empty_location, empty_handle ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
