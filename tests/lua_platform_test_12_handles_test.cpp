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


static const vproto_id vehicle_prototype_car( "car" );

TEST_CASE( "lua_platform_game_handles_reject_wrong_owner_and_world", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 7 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 7 );
    const cata::lua_platform::game_handle_runtime newer_runtime( owner, 8 );
    monster value;
    value.set_hp( 1 );
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_creature(
            value, { "test_character", 0, 0, 0, 0, {} }, runtime, 11 );

    const std::optional<cata::lua_platform::game_handle_error> wrong_world =
        handle.validation_error( runtime, 12 );
    const std::optional<cata::lua_platform::game_handle_error> wrong_owner =
        handle.validation_error( other_runtime, 11 );
    REQUIRE( wrong_world );
    REQUIRE( wrong_owner );
    CHECK( wrong_world->code == "stale_world" );
    CHECK( wrong_owner->code == "stale_runtime" );
    REQUIRE( handle.validation_error( newer_runtime, 11 ) );
    CHECK( handle.validation_error( newer_runtime, 11 )->code == "stale_runtime" );
    CHECK_FALSE( handle.validation_error( runtime, 11 ) );
}

TEST_CASE( "lua_platform_vehicle_handles_bind_owner_world_and_lifetime",
           "[lua][platform][vehicles]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 41 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 41 );
    vehicle value{ vproto_id() };
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_vehicle(
            value, { "map_vehicle", 0, 10, 20, 0, {} }, runtime, 3 );

    CHECK( handle.kind() == cata::lua_platform::game_handle_kind::vehicle );
    CHECK( handle.locator().stable_id > 0 );
    CHECK_FALSE( handle.validation_error( runtime, 3 ) );

    const std::optional<cata::lua_platform::game_handle_error> wrong_world =
        handle.validation_error( runtime, 4 );
    const std::optional<cata::lua_platform::game_handle_error> wrong_owner =
        handle.validation_error( other_runtime, 3 );
    REQUIRE( wrong_world );
    REQUIRE( wrong_owner );
    CHECK( wrong_world->code == "stale_world" );
    CHECK( wrong_owner->code == "stale_runtime" );

    cata::lua_platform::retire_vehicle_handle_identity( value );
    const std::optional<cata::lua_platform::game_handle_error> retired =
        handle.validation_error( runtime, 3 );
    REQUIRE( retired );
    CHECK( retired->code == "stale_vehicle" );

    // A replacement handle is explicit and live; the retired handle never
    // becomes valid again merely because the native address is unchanged.
    const cata::lua_platform::game_handle replacement =
        cata::lua_platform::game_handle::from_vehicle(
            value, { "map_vehicle", 0, 30, 40, 0, {} }, runtime, 3 );
    CHECK_FALSE( replacement.validation_error( runtime, 3 ) );
    CHECK( replacement.locator().stable_id == handle.locator().stable_id );
}

TEST_CASE( "lua_platform_vehicle_part_handles_require_exact_owner_and_identity",
           "[lua][platform][vehicles]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 42 );
    vehicle first{ vproto_id() };
    vehicle second{ vproto_id() };
    vehicle_part detached_part;

    // A part that is not present in the supplied owner cannot be converted
    // into a resolvable handle; callers must obtain it from vehicles.parts.
    const cata::lua_platform::game_handle invalid =
        cata::lua_platform::game_handle::from_vehicle_part(
            detached_part, first, { "vehicle_part", 0, 0, 0, 0, {} },
            runtime, 7 );
    CHECK( invalid.kind() == cata::lua_platform::game_handle_kind::none );

    const cata::lua_platform::game_handle first_handle =
        cata::lua_platform::game_handle::from_vehicle(
            first, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 7 );
    const cata::lua_platform::game_handle second_handle =
        cata::lua_platform::game_handle::from_vehicle(
            second, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 7 );
    CHECK( first_handle.locator().stable_id != second_handle.locator().stable_id );
}

TEST_CASE( "lua_platform_vehicle_part_handles_fail_closed_on_remove_and_replace",
           "[lua][platform][vehicles]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 44 );
    vehicle first{ vehicle_prototype_car };
    vehicle second{ vehicle_prototype_car };
    REQUIRE( first.part_count() > 0 );
    REQUIRE( second.part_count() > 0 );

    const cata::lua_platform::game_handle first_handle =
        cata::lua_platform::game_handle::from_vehicle(
            first, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 8 );
    const cata::lua_platform::game_handle second_handle =
        cata::lua_platform::game_handle::from_vehicle(
            second, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 8 );
    vehicle_part &part = first.part( 0 );
    const cata::lua_platform::game_handle part_handle =
        cata::lua_platform::game_handle::from_vehicle_part(
            part, first, { "vehicle_part", 0, 0, 0, 0, {} }, runtime, 8 );
    REQUIRE( part_handle.kind() == cata::lua_platform::game_handle_kind::vehicle_part );
    CHECK( part_handle.resolve_vehicle_part_for_vehicle(
               first_handle, runtime, 8 ).value == &part );

    const std::optional<cata::lua_platform::game_handle_error> wrong_vehicle =
        part_handle.resolve_vehicle_part_for_vehicle(
            second_handle, runtime, 8 ).error;
    REQUIRE( wrong_vehicle );
    CHECK( wrong_vehicle->code == "wrong_vehicle" );

    part.removed = true;
    const std::optional<cata::lua_platform::game_handle_error> removed =
        part_handle.resolve_vehicle_part( runtime, 8 ).error;
    REQUIRE( removed );
    CHECK( removed->code == "stale_vehicle_part" );

    part.removed = false;
    const std::int64_t old_uid = part.get_base().uid().get_value();
    part.set_base( item( part.info().base_item, calendar::turn_zero, item::default_charges_tag{},
                         g != nullptr ? &g->runtime() : nullptr ) );
    CHECK( part.get_base().uid().get_value() != old_uid );
    const std::optional<cata::lua_platform::game_handle_error> replaced =
        part_handle.resolve_vehicle_part( runtime, 8 ).error;
    REQUIRE( replaced );
    CHECK( replaced->code == "stale_vehicle_part" );

    const cata::lua_platform::game_handle replacement_handle =
        cata::lua_platform::game_handle::from_vehicle_part(
            part, first, { "vehicle_part", 0, 0, 0, 0, {} }, runtime, 8 );
    CHECK( replacement_handle.kind() ==
           cata::lua_platform::game_handle_kind::vehicle_part );
    CHECK( replacement_handle.resolve_vehicle_part_for_vehicle(
               first_handle, runtime, 8 ).value == &part );
}

TEST_CASE( "lua_platform_vehicle_handles_fail_closed_after_unload",
           "[lua][platform][vehicles]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 45 );
    std::optional<cata::lua_platform::game_handle> stale;
    {
        vehicle value{ vproto_id() };
        stale = cata::lua_platform::game_handle::from_vehicle(
                    value, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 9 );
        CHECK_FALSE( stale->validation_error( runtime, 9 ) );
    }
    const std::optional<cata::lua_platform::game_handle_error> error =
        stale->validation_error( runtime, 9 );
    REQUIRE( error );
    CHECK( error->code == "destroyed" );
}

TEST_CASE( "lua_platform_vehicle_api_has_no_implicit_vehicle_selector",
           "[lua][platform][vehicles]" )
{
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_vehicle_api(
        services,
    []() {
        return cata::lua_platform::game_handle_runtime();
    },
    []() {
        return std::size_t( 1 );
    },
    []() {},
    []() {} );

    const sol::table vehicles = services["vehicles"];
    REQUIRE( vehicles.valid() );
    CHECK( vehicles["parts"].valid() );
    CHECK( vehicles["set_part_enabled"].valid() );
    CHECK( vehicles["open_part_service"].valid() );
    CHECK_FALSE( vehicles["marked_service_vehicle"].valid() );
    CHECK_FALSE( vehicles["current"].valid() );
    CHECK_FALSE( vehicles["nearest"].valid() );
}

TEST_CASE( "lua_platform_vehicle_mutations_use_the_platform_write_gate",
           "[lua][platform][vehicles]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 46 );
    vehicle value{ vproto_id() };
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_vehicle(
            value, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 10 );

    sol::state lua;
    sol::table services = lua.create_table();
    bool write_called = false;
    cata::lua_platform::install_game_handle_api(
    lua, services, [&]() {
        return runtime;
    }, []() {
        return std::size_t( 10 );
    }, []() {} );
    cata::lua_platform::install_vehicle_api(
    services, [&]() {
        return runtime;
    }, []() {
        return std::size_t( 10 );
    }, []() {}, [&]() {
        write_called = true;
    } );

    const sol::table vehicles = services["vehicles"];
    const sol::protected_function rename = vehicles["rename"];
    const sol::protected_function_result result = rename( handle, "explicit" );
    REQUIRE( result.valid() );
    CHECK( write_called );
}

TEST_CASE( "lua_platform_vehicle_part_service_rejects_invalid_requests_before_ui",
           "[lua][platform][vehicles][vehicle_service]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 47 );
    std::size_t active_world = 11;
    vehicle target{ vproto_id() };
    const cata::lua_platform::game_handle vehicle_handle =
        cata::lua_platform::game_handle::from_vehicle(
            target, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, active_world );
    npc mechanic;
    if( g != nullptr ) {
        mechanic.bind_world( &g->runtime() );
    }
    mechanic.normalize();
    ccb::domains::character::setID( mechanic,  character_id( 1220 ), true );
    mechanic.set_value( "vehicle_part_service_status", "unchanged" );
    const cata::lua_platform::game_handle mechanic_handle =
        cata::lua_platform::game_handle::from_creature(
            mechanic, { "npc", 1220, 0, 0, 0, {} }, runtime, active_world );

    sol::state lua;
    sol::table services = lua.create_table();
    bool allow_write = true;
    bool write_called = false;
    cata::lua_platform::install_game_handle_api(
    lua, services, [&]() {
        return runtime;
    }, [&]() {
        return active_world;
    }, []() {} );
    cata::lua_platform::install_vehicle_api(
    services, [&]() {
        return runtime;
    }, [&]() {
        return active_world;
    }, []() {}, [&]() {
        write_called = true;
        if( !allow_write ) {
            throw std::runtime_error( "Part service requires a writable runtime phase" );
        }
    } );
    const sol::protected_function open = services["vehicles"]["open_part_service"];
    REQUIRE( open.valid() );
    const auto check_error = [&]( const cata::lua_platform::game_handle & vehicle,
                                  const cata::lua_platform::game_handle & provider,
    const std::string & code ) {
        const sol::protected_function_result result = open( vehicle, provider );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() == code );
    };

    SECTION( "read_only_phase_rejects_before_resolving_or_opening_ui" ) {
        allow_write = false;
        const sol::protected_function_result result = open( vehicle_handle, mechanic_handle );
        REQUIRE_FALSE( result.valid() );
        const sol::error error = result;
        CHECK( std::string( error.what() ).find( "Part service requires a writable runtime phase" ) !=
               std::string::npos );
    }
    SECTION( "vehicle_must_be_an_explicit_vehicle_handle" ) {
        check_error( mechanic_handle, mechanic_handle, "wrong_kind" );
    }
    SECTION( "mechanic_must_be_an_explicit_creature_handle" ) {
        check_error( vehicle_handle, vehicle_handle, "wrong_kind" );
    }
    SECTION( "mechanic_must_be_an_npc" ) {
        monster creature;
        creature.set_hp( 1 );
        const cata::lua_platform::game_handle creature_handle =
            cata::lua_platform::game_handle::from_creature(
                creature, { "test_creature", 0, 0, 0, 0, {} }, runtime, active_world );
        check_error( vehicle_handle, creature_handle, "wrong_subtype" );
    }
    SECTION( "retired_vehicle_identity_is_rejected" ) {
        cata::lua_platform::retire_vehicle_handle_identity( target );
        check_error( vehicle_handle, mechanic_handle, "stale_vehicle" );
    }
    SECTION( "replaced_mechanic_identity_is_rejected" ) {
        ccb::domains::character::setID( mechanic,  character_id( 1221 ), true );
        check_error( vehicle_handle, mechanic_handle, "stale_identity" );
    }
    SECTION( "replaced_world_is_rejected" ) {
        ++active_world;
        check_error( vehicle_handle, mechanic_handle, "stale_world" );
    }
    SECTION( "invalid_repair_and_install_multipliers_are_rejected" ) {
        for( const double multiplier : {
                 -1.0, 0.0, 1000.1, std::numeric_limits<double>::infinity(),
                 std::numeric_limits<double>::quiet_NaN()
                 } ) {
            CAPTURE( multiplier );
            CHECK_FALSE( open( vehicle_handle, mechanic_handle, multiplier, 1.0 ).valid() );
            CHECK_FALSE( open( vehicle_handle, mechanic_handle, 1.0, multiplier ).valid() );
        }
    }
    CHECK( write_called );
    CHECK( target.maybe_get_value( "vehicle_part_repair_target" ) == nullptr );
    CHECK( mechanic.get_value( "vehicle_part_service_status" ).str() == "unchanged" );
    CHECK( mechanic.maybe_get_value( "vehicle_part_repair_price_multiplier" ) == nullptr );
    CHECK( mechanic.maybe_get_value( "vehicle_part_install_price_multiplier" ) == nullptr );
}

TEST_CASE( "lua_platform_vehicle_cargo_requires_part_handle_not_index",
           "[lua][platform][vehicles][items]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 43 );
    vehicle value{ vproto_id() };
    const cata::lua_platform::game_handle vehicle_handle =
        cata::lua_platform::game_handle::from_vehicle(
            value, { "map_vehicle", 0, 0, 0, 0, {} }, runtime, 1 );

    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_game_handle_api(
    lua, services, [&]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {} );
    cata::lua_platform::install_item_api(
    services, [&]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {}, []() {}, []() {
        return calendar::turn;
    } );

    const sol::table item_services = services["items"];
    REQUIRE( item_services.valid() );
    const sol::protected_function page = item_services["page"];
    const sol::table typed_holder = lua.create_table_with(
                                        "kind", "vehicle_cargo",
                                        "vehicle", vehicle_handle,
                                        // Deliberately wrong kind: the
                                        // resolver must reject it, not scan.
                                        "part", vehicle_handle );
    const sol::protected_function_result wrong_part = page( typed_holder );
    REQUIRE( wrong_part.valid() );
    const sol::table wrong_part_envelope = wrong_part.get<sol::table>();
    CHECK_FALSE( wrong_part_envelope["ok"].get<bool>() );
    CHECK( wrong_part_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "wrong_kind" );

    const sol::table index_holder = lua.create_table_with(
                                        "kind", "vehicle_cargo",
                                        "vehicle", vehicle_handle,
                                        "part_index", 0 );
    const sol::protected_function_result old_index = page( index_holder );
    CHECK_FALSE( old_index.valid() );
}


#endif // CATA_ENABLE_LUA_PLATFORM
