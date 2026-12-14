#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "avatar.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/talker.h"
#include "domains/items/item_uid.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_variable_test_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"

using namespace cata::lua_platform_test;
using cata::lua_platform::game_handle;
using cata::lua_platform::game_handle_runtime;

static const itype_id itype_rock( "rock" );

namespace
{

struct item_identity_cleanup {
    item &value;

    ~item_identity_cleanup() {
        cata::lua_platform::retire_item_handle_identity( value );
    }
};

struct vehicle_identity_cleanup {
    vehicle &value;

    ~vehicle_identity_cleanup() {
        cata::lua_platform::retire_vehicle_handle_identity( value );
    }
};

struct native_owner_case {
    const char *name;
    cata::lua_platform::game_handle handle;
    std::function<const diag_value *( const std::string & )> get;
};

std::vector<std::string> native_boundary_keys()
{
    std::string multibyte;
    for( int index = 0; index < 43; ++index ) {
        multibyte.append( "\xE7\x95\x8C", 3 );
    }
    return {
        "",
        std::string( 129, 'k' ),
        std::move( multibyte ),
        "line\nbreak",
        std::string( "nul\0key", 7 )
    };
}

} // namespace

TEST_CASE( "lua_platform_native_variable_keys_keep_native_string_range",
           "[lua][platform][semantic][variables]" )
{
    global_values_restore restore_global_values;
    avatar player;
    if( g != nullptr ) {
        player.bind_world( &g->runtime() );
    }
    player.normalize();
    ccb::domains::character::setID( player,  character_id( 4911 ), true );
    item item_value( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    vehicle vehicle_value{ vproto_id() };
    item_identity_cleanup retire_item{ item_value };
    vehicle_identity_cleanup retire_vehicle{ vehicle_value };

    variable_api_fixture fixture;
    const game_handle player_handle = cata::lua_platform::game_handle::from_creature(
                                          player, { "avatar", player.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    const game_handle item_handle = cata::lua_platform::game_handle::from_item(
                                        item_value, { "character_inventory", item_value.uid().get_value(), 0, 0, 0, {} },
                                        fixture.runtime, 1 );
    const game_handle vehicle_handle = cata::lua_platform::game_handle::from_vehicle(
                                           vehicle_value, { "map_vehicle", 0, 0, 0, 0, {} }, fixture.runtime, 1 );

    const std::array<native_owner_case, 3> owners = {{
            {
                "creature", player_handle, [&player]( const std::string & key )
                {
                    return player.maybe_get_value( key );
                }
            },
            {
                "item", item_handle, [&item_value]( const std::string_view key )
                {
                    return item_value.maybe_get_value( key );
                }
            },
            {
                "vehicle", vehicle_handle, [&vehicle_value]( const std::string & key )
                {
                    return vehicle_value.maybe_get_value( key );
                }
            }
        }
    };

    const sol::protected_function get = fixture.variables["get"];
    const sol::protected_function get_string = fixture.variables["get_string"];
    const sol::protected_function get_number = fixture.variables["get_number"];
    const sol::protected_function get_tripoint = fixture.variables["get_tripoint"];
    const sol::protected_function set = fixture.variables["set"];
    const sol::protected_function remove = fixture.variables["remove"];
    const sol::protected_function get_global = fixture.variables["get_global"];
    const sol::protected_function set_global = fixture.variables["set_global"];
    const sol::protected_function remove_global = fixture.variables["remove_global"];
    const sol::protected_function copy = fixture.variables["copy"];
    const sol::protected_function resolve = fixture.variables["resolve"];
    const sol::protected_function set_resolved = fixture.variables["set_resolved"];
    sol::table context = fixture.lua.create_table();
    sol::table strict = fixture.lua.create_table();
    strict["strict"] = true;

    const std::vector<std::string> keys = native_boundary_keys();
    REQUIRE( keys[1].size() == 129 );
    REQUIRE( keys[2].size() == 129 );
    REQUIRE( keys[4].size() == 7 );
    for( const native_owner_case &owner : owners ) {
        for( std::size_t key_index = 0; key_index < keys.size(); ++key_index ) {
            const std::string &key = keys[key_index];
            INFO( "native owner: " << owner.name << ", key index: " << key_index <<
                  ", key bytes: " << key.size() );

            for( const double number : {
                     -3.9, 0.0, 3.9, 2147483647.0, -2147483648.0
                     } ) {
                require_success( set( owner.handle, key, number ) );
                REQUIRE( owner.get( key ) != nullptr );
                const double expected = owner.get( key )->dbl();
                CHECK( require_value( get_number( owner.handle, key ) )["value"].get<double>() == expected );
                CHECK( require_value( get_number( owner.handle, key,
                                                  strict ) )["value"].get<double>() == expected );
            }
            for( const tripoint &position : {
                     tripoint::zero, tripoint( -25, 49, -3 ),
                     tripoint( std::numeric_limits<int>::min(),
                               std::numeric_limits<int>::max(), 0 )
                 } ) {
                require_success( set( owner.handle, key, cata::lua_platform::script_tripoint_coord::from_native(
                                          coords::origin::abs, coords::scale::map_square, position ) ) );
                REQUIRE( owner.get( key ) != nullptr );
                const sol::table result = require_value( get_tripoint( owner.handle, key ) );
                CHECK( result["exists"].get<bool>() );
                CHECK( result["value"].get<cata::lua_platform::script_tripoint_coord>().to_native() ==
                       owner.get( key )->tripoint().raw() );
            }
            const std::string owner_value = std::string( "owner-" ) + owner.name;
            require_success( set( owner.handle, key, owner_value ) );
            REQUIRE( owner.get( key ) != nullptr );
            CHECK( owner.get( key )->str() == owner_value );
            CHECK( require_value( get( owner.handle, key ) )["value"].get<std::string>() ==
                   owner_value );
            CHECK( require_value( get_string( owner.handle, key ) )["value"].get<std::string>() ==
                   owner_value );

            const std::string long_value = std::string( "native\0string", 13 ) +
                                           std::string( 10000, 'v' );
            require_success( set( owner.handle, key, long_value ) );
            CHECK( require_value( get_string( owner.handle, key ) )["value"].get<std::string>() ==
                   long_value );
            require_success( set( owner.handle, key, owner_value ) );

            CHECK( require_value( resolve( context, owner.handle, "u", key ) )[
            "value"].get<std::string>() == owner_value );
            require_success( set_resolved( context, owner.handle, "u", key, "resolved-owner" ) );
            CHECK( owner.get( key )->str() == "resolved-owner" );

            require_success( copy( owner.handle, key, sol::nil, key ) );
            CHECK( require_value( get_global( key ) )["value"].get<std::string>() ==
                   "resolved-owner" );
            CHECK( require_value( resolve( context, sol::nil, "global", key ) )[
            "value"].get<std::string>() == "resolved-owner" );

            require_success( set_global( key, "global-value" ) );
            CHECK( require_value( get_global( key ) )["value"].get<std::string>() ==
                   "global-value" );
            require_success( set_resolved( context, sol::nil, "global", key,
                                           "resolved-global" ) );
            CHECK( require_value( resolve( context, sol::nil, "global", key ) )[
            "value"].get<std::string>() == "resolved-global" );

            require_success( copy( sol::nil, key, owner.handle, key ) );
            CHECK( require_value( get( owner.handle, key ) )["value"].get<std::string>() ==
                   "resolved-global" );
            const sol::table removed_owner = require_value( remove( owner.handle, key ) );
            CHECK( removed_owner["removed"].get<bool>() );
            CHECK( owner.get( key ) == nullptr );
            const sol::table missing_owner = require_value( get_string( owner.handle, key ) );
            CHECK_FALSE( missing_owner["exists"].get<bool>() );
            CHECK( missing_owner["value"].get<sol::object>().get_type() == sol::type::nil );
            const sol::table removed_global = require_value( remove_global( key ) );
            CHECK( removed_global["removed"].get<bool>() );
            CHECK( get_globals().maybe_get_global_value( key ) == nullptr );
        }
    }
}
TEST_CASE( "lua_platform_variable_string_reads_preserve_handle_errors",
           "[lua][platform][semantic][variables]" )
{
    avatar player;
    if( g != nullptr ) {
        player.bind_world( &g->runtime() );
    }
    player.normalize();
    ccb::domains::character::setID( player,  character_id( 4913 ), true );
    variable_api_fixture fixture;
    const sol::protected_function get_string = fixture.variables["get_string"];
    const sol::protected_function get_tripoint = fixture.variables["get_tripoint"];
    const game_handle current = cata::lua_platform::game_handle::from_creature(
                                    player, { "avatar", player.getID().get_value(), 0, 0, 0, {} },
                                    fixture.runtime, 1 );
    const game_handle wrong_kind;
    require_error( get_string( wrong_kind, "key" ), "wrong_kind" );
    require_error( get_tripoint( wrong_kind, "key" ), "wrong_kind" );

    const game_handle_runtime stale_runtime( fixture.runtime_owner, 2 );
    const game_handle stale = cata::lua_platform::game_handle::from_creature(
                                  player, { "avatar", player.getID().get_value(), 0, 0, 0, {} },
                                  stale_runtime, 1 );
    require_error( get_string( stale, "key" ), "stale_runtime" );
    require_error( get_tripoint( stale, "key" ), "stale_runtime" );

    item item_value( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    item_identity_cleanup retire_item{ item_value };
    const game_handle item_handle = cata::lua_platform::game_handle::from_item(
                                        item_value, { "character_inventory", item_value.uid().get_value(), 0, 0, 0, {} },
                                        fixture.runtime, 1 );
    cata::lua_platform::retire_item_handle_identity( item_value );
    require_error( get_string( item_handle, "key" ), "stale_item" );
    require_error( get_tripoint( item_handle, "key" ), "stale_item" );
    CHECK_FALSE( current.validation_error( fixture.runtime, 1 ) );
}
TEST_CASE( "lua_platform_native_variable_long_keys_survive_var_indirection",
           "[lua][platform][semantic][variables]" )
{
    global_values_restore restore_global_values;
    avatar player;
    if( g != nullptr ) {
        player.bind_world( &g->runtime() );
    }
    player.normalize();
    ccb::domains::character::setID( player,  character_id( 4912 ), true );
    variable_api_fixture fixture;
    const game_handle player_handle = cata::lua_platform::game_handle::from_creature(
                                          player, { "avatar", player.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    const std::string long_key( 129, 'v' );
    sol::table context = fixture.lua.create_table();
    context["actor_reference"] = std::string( "u_" ) + long_key;
    context["global_reference"] = long_key;
    player.set_value( long_key, "actor-before" );
    get_globals().set_global_value( long_key, diag_value( "global-before" ) );

    const sol::protected_function resolve = fixture.variables["resolve"];
    const sol::protected_function set_resolved = fixture.variables["set_resolved"];
    const sol::protected_function get = fixture.variables["get"];
    const sol::protected_function get_global = fixture.variables["get_global"];

    CHECK( require_value( resolve( context, player_handle, "var", "actor_reference" ) )[
            "value"].get<std::string>() == "actor-before" );
    require_success( set_resolved( context, player_handle, "var", "actor_reference",
                                   "actor-after" ) );
    CHECK( require_value( get( player_handle, long_key ) )["value"].get<std::string>() ==
           "actor-after" );

    CHECK( require_value( resolve( context, sol::nil, "var", "global_reference" ) )[
            "value"].get<std::string>() == "global-before" );
    require_success( set_resolved( context, sol::nil, "var", "global_reference",
                                   "global-after" ) );
    CHECK( require_value( get_global( long_key ) )["value"].get<std::string>() ==
           "global-after" );
}
TEST_CASE( "lua_platform_native_non_nul_variable_keys_round_trip_in_save_json",
           "[lua][platform][semantic][variables]" )
{
    const std::array<std::string, 2> keys = {{
            "line\nbreak",
            std::string( 129, 's' )
        }
    };
    avatar creature;
    if( g != nullptr ) {
        creature.bind_world( &g->runtime() );
    }
    creature.normalize();
    for( std::size_t index = 0; index < keys.size(); ++index ) {
        creature.set_value( keys[index], diag_value( "saved-creature-" + std::to_string( index ) ) );
    }

    std::ostringstream creature_json;
    {
        JsonOut json( creature_json );
        creature.serialize( json );
    }
    const JsonObject creature_record = json_loader::from_string( creature_json.str() ).get_object();
    // This gate reads only variable keys from the full native avatar snapshot.
    creature_record.allow_omitted_members();
    global_variables::impl_t restored_creature_values;
    REQUIRE( creature_record.read( "values", restored_creature_values ) );
    for( std::size_t index = 0; index < keys.size(); ++index ) {
        const auto creature_value = restored_creature_values.find( keys[index] );
        REQUIRE( creature_value != restored_creature_values.end() );
        CHECK( creature_value->second.str() == "saved-creature-" + std::to_string( index ) );
    }

    global_variables globals;
    for( std::size_t index = 0; index < keys.size(); ++index ) {
        globals.set_global_value( keys[index], diag_value( "saved-global-" + std::to_string( index ) ) );
    }
    std::ostringstream global_json;
    {
        JsonOut json( global_json );
        json.start_object();
        globals.serialize( json );
        json.end_object();
    }
    const JsonObject global_record = json_loader::from_string( global_json.str() ).get_object();
    global_variables::impl_t restored_global_values;
    REQUIRE( global_record.read( "global_vals", restored_global_values ) );
    for( std::size_t index = 0; index < keys.size(); ++index ) {
        const auto global_value = restored_global_values.find( keys[index] );
        REQUIRE( global_value != restored_global_values.end() );
        CHECK( global_value->second.str() == "saved-global-" + std::to_string( index ) );
    }
}
TEST_CASE( "lua_platform_strict_numeric_reads_distinguish_type_failure_missing_and_zero",
           "[lua][platform][semantic][variables][math]" )
{
    global_values_restore restore_global_values;
    variable_api_fixture fixture;
    const sol::protected_function read_global = fixture.variables["get_global_number"];
    const sol::protected_function read_context = fixture.variables["get_context_number"];
    const sol::protected_function read_owner = fixture.variables["get_number"];
    sol::table strict = fixture.lua.create_table();
    strict["strict"] = true;
    sol::table permissive = fixture.lua.create_table();
    permissive["strict"] = false;
    const auto make_value = []( const int shape ) -> std::optional<diag_value> {
        switch( shape )
        {
            case 0:
                return std::nullopt;
            case 1:
                return diag_value{};
            case 2:
                return diag_value( 0.0 );
            case 3:
                return diag_value( -3.9 );
            case 4:
                return diag_value( std::string( "7.9" ) );
            case 5:
                return diag_value( diag_array( 5000, diag_value( 4.0 ) ) );
            case 6:
                return diag_value( tripoint_abs_ms( -3, 4, 5 ) );
            case 7:
                return diag_value( diag_value::legacy_value( "7.9" ) );
            default:
                return diag_value( diag_value::legacy_value( "not-a-number" ) );
        }
    };
    const std::vector<std::string> keys = { "", std::string( 10000, 'k' ), std::string( "raw\0key", 7 ) };
    for( const bool context_scope : {
             false, true
         } ) {
        for( const std::string &key : keys ) {
            for( int shape = 0; shape < ( context_scope ? 7 : 9 ); ++shape ) {
                CAPTURE( context_scope, key.size(), shape );
                const std::optional<diag_value> native_value = make_value( shape );
                double expected = 0.0;
                std::string type_error;
                const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                    if( native_value ) {
                        try {
                            expected = native_value->dbl( const_dialogue{} );
                        } catch( const std::runtime_error &error ) {
                            type_error = error.what();
                        }
                    }
                } );
                get_globals().remove_global_value( key );
                sol::table data = fixture.lua.create_table();
                if( context_scope ) {
                    if( shape == 1 ) {
                        data.raw_set( key, fixture.services["types"]["null"].get<sol::object>() );
                    } else if( shape == 2 || shape == 3 ) {
                        data.raw_set( key, native_value->dbl() );
                    } else if( shape == 4 ) {
                        data.raw_set( key, native_value->str() );
                    } else if( shape == 5 ) {
                        // Contents need not be convertible or acyclic: only
                        // the native outer array type determines this error.
                        sol::table cycle = fixture.lua.create_table();
                        cycle["self"] = cycle;
                        data.raw_set( key, cycle );
                    } else if( shape == 6 ) {
                        data.raw_set( key, cata::lua_platform::script_tripoint_coord::from_native(
                                          coords::origin::abs, coords::scale::map_square,
                                          native_value->tripoint().raw() ) );
                    }
                } else if( native_value ) {
                    // Legacy conversion caches belong to each independent
                    // comparison; do not reuse the oracle's converted value.
                    get_globals().set_global_value( key, *make_value( shape ) );
                }
                sol::protected_function_result call;
                const std::string actual_diagnostic = capture_debugmsg_during( [&]() {
                    call = context_scope ? read_context( data, key, strict ) : read_global( key, strict );
                } );
                CHECK( actual_diagnostic == native_diagnostic );
                if( type_error.empty() ) {
                    const sol::table value = require_value( call );
                    CHECK( value["exists"].get<bool>() == native_value.has_value() );
                    if( native_value ) {
                        CHECK( value["value"].get<double>() == expected );
                    } else {
                        CHECK( value["value"].get<sol::object>().get_type() == sol::type::nil );
                    }
                } else {
                    const sol::table error = require_error( call, "variable_type_mismatch" );
                    CHECK( error["message"].get<std::string>() == type_error );
                    CHECK( actual_diagnostic.empty() );
                    // Existing callers retain the diagnostic-and-zero mode.
                    const std::string permissive_diagnostic = capture_debugmsg_during( [&]() {
                        const sol::table value = context_scope ? require_value( read_context( data, key, permissive ) ) :
                                                 require_value( read_global( key, permissive ) );
                        CHECK( value["exists"].get<bool>() );
                        CHECK( value["value"].get<double>() == 0.0 );
                    } );
                    CHECK_FALSE( permissive_diagnostic.empty() );
                }
            }
        }
    }
    sol::table data = fixture.lua.create_table();
    for( const bool flag : {
             false, true
         } ) {
        data["flag"] = flag;
        CHECK( require_value( read_context( data, "flag", strict ) )["value"].get<double>() ==
               ( flag ? 1.0 : 0.0 ) );
    }
    CHECK_FALSE( require_value( read_context( sol::nil, "missing", strict ) )["exists"].get<bool>() );
    require_error( read_owner( game_handle{}, "key", strict ), "wrong_kind" );
    avatar alpha;
    if( g != nullptr ) {
        alpha.bind_world( &g->runtime() );
    }
    alpha.normalize();
    ccb::domains::character::setID( alpha,  character_id( 4913 ), true );
    const game_handle owner = game_handle::from_creature(
                                  alpha, { "avatar", alpha.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    CHECK_FALSE( require_value( read_owner( owner, "missing", strict ) )["exists"].get<bool>() );
    alpha.set_value( "wrong", diag_value( std::string( "9" ) ) );
    require_error( read_owner( owner, "wrong", strict ), "variable_type_mismatch" );
    const game_handle_runtime old_generation( fixture.runtime_owner, 2 );
    const game_handle stale = game_handle::from_creature(
                                  alpha, { "avatar", alpha.getID().get_value(), 0, 0, 0, {} }, old_generation, 1 );
    require_error( read_owner( stale, "wrong", strict ), "stale_runtime" );
    for( const sol::object &bad : {
             sol::make_object( fixture.lua, 1.0 ), sol::make_object( fixture.lua, "true" ),
             sol::make_object( fixture.lua, fixture.lua.create_table() )
         } ) {
        sol::table options = fixture.lua.create_table();
        options["strict"] = bad;
        CHECK_FALSE( read_global( "missing", options ).valid() );
        CHECK_FALSE( read_context( data, "missing", options ).valid() );
        CHECK_FALSE( read_owner( game_handle{}, "missing", options ).valid() );
    }
}
TEST_CASE( "native_invalid_legacy_number_diagnostic_names_value_and_requested_type",
           "[lua][platform][semantic][variables][math]" )
{
    for( const bool strict : {
             false, true
         } ) {
        diag_value stored( diag_value::legacy_value( "not-a-number" ) );
        const std::string diagnostic = capture_debugmsg_during( [&]() {
            // Native legacy conversion uses its diagnostic-and-zero path even
            // inside a strict read; each independent value owns its cache.
            CHECK( ( strict ? stored.dbl( const_dialogue{} ) : stored.dbl() ) == 0.0 );
        } );
        CHECK( diagnostic.find( "Could not convert legacy value \"not-a-number\" to a double" ) !=
               std::string::npos );
    }
}
TEST_CASE( "native_variable_reads_distinguish_const_and_mutable_dialogues",
           "[lua][platform][semantic][variables]" )
{
    avatar alpha;
    if( g != nullptr ) {
        alpha.bind_world( &g->runtime() );
    }
    alpha.set_value( "key", diag_value( 11.0 ) );
    dialogue conversation( get_talker_for( alpha ), nullptr );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    const_dialogue read_only_conversation( get_talker_for( alpha ), nullptr );
    if( g != nullptr ) {
        read_only_conversation.bind_world( &g->runtime() );
    }
    const var_info info{ var_type::npc, "key" };
    const diag_value *read = nullptr;
    const std::string read_diagnostic = capture_debugmsg_during( [&]() {
        read = maybe_read_var_value( info, read_only_conversation );
    } );
    CHECK( read == nullptr );
    CHECK( read_diagnostic.find( "invalid beta talker" ) != std::string::npos );
    const std::string fallback_diagnostic = capture_debugmsg_during( [&]() {
        read = maybe_read_var_value( info, conversation );
    } );
    REQUIRE( read != nullptr );
    CHECK( read->dbl() == 11.0 );
    CHECK( fallback_diagnostic.find( "invalid beta talker" ) != std::string::npos );
    const std::string guarded_write_diagnostic = capture_debugmsg_during( [&]() {
        write_var_value( var_type::npc, "key", &conversation, diag_value( 33.0 ) );
    } );
    CHECK( alpha.get_value( "key" ).dbl() == 11.0 );
    CHECK( guarded_write_diagnostic.find( "invalid beta talker" ) != std::string::npos );
    const std::string write_diagnostic = capture_debugmsg_during( [&]() {
        conversation.actor( true )->set_value( "key", diag_value( 22.0 ) );
    } );
    CHECK( alpha.get_value( "key" ).dbl() == 22.0 );
    CHECK( write_diagnostic.find( "invalid beta talker" ) != std::string::npos );
}

#endif // defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
