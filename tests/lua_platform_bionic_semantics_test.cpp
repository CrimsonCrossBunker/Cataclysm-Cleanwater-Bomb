#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/bionics.h"
#include "cata_catch.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/npc/npc.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

static const bionic_id bio_nl_collar( "bio_nl_collar" );
static const bionic_id bio_nl_collar_deactivated( "bio_nl_collar_deactivated" );

namespace cata::lua_platform
{
class runtime;
}  // namespace cata::lua_platform

TEST_CASE( "lua_platform_bionic_semantics_match_legacy_character_operations",
           "[lua][platform][bionics][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    avatar old_player;
    avatar new_player;
    npc old_npc;
    npc new_npc;
    old_player.normalize();
    new_player.normalize();
    old_npc.normalize();
    new_npc.normalize();
    ccb::domains::character::setID( old_player,  character_id( 4101 ), true );
    ccb::domains::character::setID( new_player,  character_id( 4102 ), true );
    ccb::domains::character::setID( old_npc,  character_id( 4103 ), true );
    ccb::domains::character::setID( new_npc,  character_id( 4104 ), true );
    cata::lua_platform::register_npc_handle_identity( new_npc );
    const on_out_of_scope retire( [&]() {
        cata::lua_platform::retire_npc_handle_identity( new_npc );
    } );
    const bool npc_target = GENERATE( false, true );
    const std::string id = GENERATE( std::string( "bio_batteries" ),
                                     std::string( "bio_power_storage" ) );
    Character &new_target = npc_target ? static_cast<Character &>( new_npc ) : new_player;
    Character &untouched = npc_target ? static_cast<Character &>( new_player ) : new_npc;
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime( "bionic_semantics", 4105, lua );
    const on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    bool completed = false;
    lua.set_function( "accept", [&]( const sol::table & ) {
        const cata::lua_platform::game_handle handle = cata::lua_platform::game_handle::from_creature(
                    new_target, { npc_target ? "npc" : "avatar", new_target.getID().get_value(),
                                  0, 0, 0, {}
                                },
                    cata::lua_platform::detail::runtime_handle_identity( runtime ),
                    cata::lua_platform::runtime_world_generation() );
        sol::table services = ccb["services"];
        const auto query = [&]() {
            sol::protected_function summary = services["bionics"]["summary"];
            sol::protected_function_result call = summary( handle );
            REQUIRE( call.valid() );
            sol::table result = call;
            REQUIRE( result["ok"].get<bool>() );
            sol::table value = result["value"];
            CHECK( value["installed_count"].get<int>() == new_target.num_bionics() );
            CHECK( value["has_capacity"].get<bool>() == ccb::domains::character::has_max_power( new_target ) );
            sol::protected_function has = services["bionics"]["has"];
            call = has( handle, cata::lua_platform::script_game_id( "bionic", id ) );
            REQUIRE( call.valid() );
            result = call;
            REQUIRE( result["ok"].get<bool>() );
            CHECK( new_target.has_bionic( bionic_id( id ) ) == result["value"].get<bool>() );
        };
        query();
        ccb::domains::character::set_max_power_level( new_target, 10_kJ );
        REQUIRE( new_target.num_bionics() == 0 );
        REQUIRE( ccb::domains::character::has_max_power( new_target ) );
        query();
        for( const std::string operation : {
                 "add_bionic", "add_bionic", "lose_bionic", "lose_bionic"
             } ) {
            const bool duplicate = operation == "add_bionic" &&
                                   new_target.has_bionic( bionic_id( id ) ) &&
                                   !bionic_id( id )->dupes_allowed;
            sol::table result;
            const std::string new_diagnostic = capture_debugmsg_during( [&]() {
                sol::protected_function function = services["bionics"][operation == "add_bionic" ?
                                                   "grant" : "remove_type"];
                sol::protected_function_result call = function( handle,
                                                      cata::lua_platform::script_game_id( "bionic", id ) );
                REQUIRE( call.valid() );
                result = call;
                REQUIRE( result["ok"].get<bool>() );
            } );
            if( duplicate ) {
                CHECK( new_diagnostic.find( "already installed" ) != std::string::npos );
                CHECK_FALSE( result["value"]["changed"].get<bool>() );
            } else {
                CHECK( new_diagnostic.empty() );
            }
            CHECK( untouched.num_bionics() == 0 );
            query();
        }
        if( !npc_target && id == "bio_batteries" ) {
            new_target.add_bionic( bio_nl_collar );
            sol::protected_function remove_fn = services["bionics"]["remove_type"];
            sol::protected_function_result remove_call = remove_fn(
                        handle, cata::lua_platform::script_game_id( "bionic", "bio_nl_collar" ) );
            REQUIRE( remove_call.valid() );
            REQUIRE( remove_call.get<sol::table>()["ok"].get<bool>() );
            sol::protected_function grant_fn = services["bionics"]["grant"];
            sol::protected_function_result grant_call = grant_fn(
                        handle, cata::lua_platform::script_game_id( "bionic", "bio_nl_collar_deactivated" ) );
            REQUIRE( grant_call.valid() );
            REQUIRE( grant_call.get<sol::table>()["ok"].get<bool>() );
            CHECK_FALSE( new_target.has_bionic( bio_nl_collar ) );
            CHECK( new_target.has_bionic( bio_nl_collar_deactivated ) );
        }
        completed = true;
    } );
    sol::protected_function_result registered = ccb["runtime"]["handler"]( "accept", lua["accept"] );
    REQUIRE( registered.valid() );
    registered = ccb["runtime"]["on"]( "world_ready", "accept" );
    REQUIRE( registered.valid() );
    cata::lua_platform::runtime_world_ready( true );
    REQUIRE( completed );
}
#endif
