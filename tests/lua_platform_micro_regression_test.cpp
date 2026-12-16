#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include <algorithm>
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <istream>
#include <limits>
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include <memory>
#include "domains/npc/npc.h"
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include "domains/systems/type_id.h"
#include <utility>
#include <variant>
#include <vector>

#include "cata_catch.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/messages.h"
#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "avatar.h"
#include "domains/character/character_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "lua_platform_test_support.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/character/bodypart.h"
#include "domains/items/flag.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_registry.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martialarts.h"
#include "domains/character/pimpl.h"
#include "scripting/lua_platform/lua_platform_vitamins.h"
#include "domains/character/vitamin.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{
class runtime;
} // namespace cata::lua_platform

namespace merged_lua_platform_bounded_output_test
{

TEST_CASE( "lua_platform_state_output_stops_at_its_byte_limit",
           "[lua][platform][state]" )
{
    cata::lua_platform::detail::bounded_state_output_buffer storage( 4, "bounded output sentinel" );
    std::ostream output( &storage );
    output.exceptions( std::ios::badbit | std::ios::failbit );
    output.write( "ab", 2 );
    output.put( 'c' );
    output.write( "d", 1 );
    CHECK( storage.str() == "abcd" );
    CHECK_THROWS_WITH( output.put( 'e' ), "bounded output sentinel" );
    CHECK( storage.str() == "abcd" );
    output.clear();
    output.write( "", 0 );
    CHECK_THROWS_AS( output.write( "extra", 5 ), std::invalid_argument );
    CHECK( storage.str() == "abcd" );
}

TEST_CASE( "lua_platform_state_output_counts_binary_bytes_and_rejects_whole_chunks",
           "[lua][platform][state]" )
{
    cata::lua_platform::detail::bounded_state_output_buffer storage( 4, "bounded output sentinel" );
    std::ostream output( &storage );
    output.exceptions( std::ios::badbit | std::ios::failbit );
    output.write( "a\0b", 3 );
    CHECK( storage.str() == std::string( "a\0b", 3 ) );
    CHECK_THROWS_AS( output.write( "cd", 2 ), std::invalid_argument );
    CHECK( storage.str().size() == 3 );
    output.clear();
    output.put( 'c' );
    CHECK( storage.str() == std::string( "a\0bc", 4 ) );
}

TEST_CASE( "lua_platform_oversized_encoded_state_does_not_touch_its_destination",
           "[lua][platform][state]" )
{
    namespace platform = cata::lua_platform;
    platform::script_persistent_state state;
    // Raw values fit the 512 KiB state allowance, but JSON escapes exceed the
    // existing 1 MiB codec limit. Only three 64 KiB raw values are needed.
    for( const char *key : {
             "one", "two", "three"
         } ) {
        platform::assign_persistent_value( state, key,
                                           std::string( platform::persistent_state_max_string_bytes, '\x01' ) );
    }
    std::ostringstream destination;
    destination << "previous output";
    CHECK_THROWS_AS( platform::write_persistent_state( destination, state ), std::invalid_argument );
    CHECK( destination.str() == "previous output" );
}

} // namespace merged_lua_platform_bounded_output_test

namespace merged_lua_platform_callback_diagnostic_test
{

TEST_CASE( "lua_platform_callback_errors_name_the_trigger_and_continue_dispatch",
           "[lua][platform][runtime][callbacks]" )
{
    cata::lua_platform::clear_active_runtimes();
    Messages::clear_messages();
    REQUIRE_FALSE( debug_has_error_been_observed() );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> runtime =
        cata::lua_platform::make_runtime( "callback-diagnostic-owner", 1902, lua );
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
        Messages::clear_messages();
        debug_reset_error_observed();
    } );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    lua.set_function( "failing_callback", []() {
        throw std::runtime_error( "callback diagnostic sentinel" );
    } );
    int later_calls = 0;
    lua.set_function( "later_callback", [&later_calls]() {
        ++later_calls;
    } );
    for( const char *handler : {
             "failing_callback", "later_callback"
         } ) {
        const sol::protected_function_result registered =
            ccb["runtime"]["handler"]( handler, lua[handler] );
        REQUIRE( registered.valid() );
        const sol::protected_function_result event_subscription =
            ccb["runtime"]["on"]( "world_ready", handler );
        REQUIRE( event_subscription.valid() );
        const sol::protected_function_result hook_subscription =
            ccb["runtime"]["hook"]( "on_craft_result", handler );
        REQUIRE( hook_subscription.valid() );
    }
    REQUIRE_FALSE( debug_has_error_been_observed() );
    cata::lua_platform::runtime_world_ready( true );
    CHECK( debug_has_error_been_observed() );
    debug_reset_error_observed();
    CHECK( later_calls == 1 );
    REQUIRE_FALSE( debug_has_error_been_observed() );
    cata::lua_platform::dispatch_runtime_hook( "on_craft_result" );
    CHECK( debug_has_error_been_observed() );
    debug_reset_error_observed();
    CHECK( later_calls == 2 );
    const auto messages = Messages::recent_messages( 10 );
    for( const char *context : {
             "event world_ready", "hook on_craft_result"
         } ) {
        const auto error = std::find_if( messages.begin(), messages.end(),
        [context]( const auto & entry ) {
            return entry.second.find( context ) != std::string::npos;
        } );
        REQUIRE( error != messages.end() );
        CHECK( error->second.find( "callback-diagnostic-owner:failing_callback" ) !=
               std::string::npos );
        CHECK( error->second.find( "callback diagnostic sentinel" ) != std::string::npos );
    }
}

} // namespace merged_lua_platform_callback_diagnostic_test

namespace merged_lua_platform_due_task_cancel_test
{

TEST_CASE( "lua_platform_due_task_can_be_cancelled_by_an_earlier_callback",
           "[lua][platform][tasks]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<platform::runtime> owner = platform::make_runtime( "due-cancel", 2012, lua );
    const on_out_of_scope cleanup( []() {
        platform::clear_active_runtimes();
    } );
    platform::install_runtime_api( owner, lua, ccb );
    lua["ccb"] = ccb;
    // The first callback cancels a sibling and adds a task for a later pass.
    const sol::protected_function_result setup = lua.safe_script( R"lua(
ran_first = 0
ran_cancelled = 0
ran_last = 0
ran_new = 0
ccb.runtime.handler("first", function()
    ran_first = ran_first + 1
    assert(ccb.tasks.get(cancel_id).handler == "cancelled")
    assert(ccb.tasks.list().total == 2)
    assert(ccb.tasks.cancel(cancel_id))
    assert(ccb.tasks.get(cancel_id) == nil)
    ccb.tasks.after(0, "new")
end)
ccb.runtime.handler("cancelled", function() ran_cancelled = ran_cancelled + 1 end)
ccb.runtime.handler("last", function()
    ran_last = ran_last + 1
    assert(ran_first == 1 and ran_cancelled == 0 and ran_new == 0)
end)
ccb.runtime.handler("new", function() ran_new = ran_new + 1 end)
)lua", sol::script_pass_on_error );
    REQUIRE( setup.valid() );
    platform::set_active_runtimes( { owner } );
    platform::runtime_world_ready( true );
    const sol::protected_function_result scheduled = lua.safe_script( R"lua(
ccb.tasks.after(0, "first")
cancel_id = ccb.tasks.after(0, "cancelled")
ccb.tasks.after(0, "last")
)lua", sol::script_pass_on_error );
    REQUIRE( scheduled.valid() );
    platform::runtime_process_tasks();
    CHECK( lua["ran_first"].get<int>() == 1 );
    CHECK( lua["ran_cancelled"].get<int>() == 0 );
    CHECK( lua["ran_last"].get<int>() == 1 );
    CHECK( lua["ran_new"].get<int>() == 0 );
    REQUIRE( owner->tasks.size() == 1 );
    CHECK( owner->tasks.front().handler_id == "new" );
    platform::runtime_process_tasks();
    CHECK( lua["ran_new"].get<int>() == 1 );
    CHECK( owner->tasks.empty() );
}

} // namespace merged_lua_platform_due_task_cancel_test

namespace merged_lua_platform_gameplay_math_semantics_test
{

TEST_CASE( "lua_platform_gameplay_math_requires_ordinary_lua",
           "[lua][platform][gameplay][numeric_migration]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();

    avatar alpha;
    alpha.normalize();
    ccb::domains::character::setID( alpha,  character_id( 6511 ), true );
    alpha.set_value( "lua_math_composition_source", 5.25 );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::table );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<platform::runtime> owner = platform::make_runtime(
            "gameplay_math_removed", 6512, lua );
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    const on_out_of_scope clear_runtimes( []() {
        platform::clear_active_runtimes();
    } );
    owner->world_is_ready = true;

    const std::size_t world_generation = platform::detail::runtime_world_generation_storage();
    lua["ccb"] = ccb;
    lua["actor"] = platform::game_handle::from_creature(
                       alpha, { "avatar", 6511, 0, 0, 0, {} },
                       owner->handle_runtime(), world_generation );

    platform::detail::callback_scope active_callback( *owner );
    const sol::protected_function_result result = lua.safe_script( R"(
        local services = ccb.services
        assert(services.gameplay.math == nil)

        local source = services.variables.get_number(
            actor, "lua_math_composition_source", { strict = true })
        assert(source.ok and source.value.exists and source.value.value == 5.25)

        local computed = source.value.value * 2 + math.sqrt(4)
        assert(computed == 12.5)

        local stored = services.variables.set(
            actor, "lua_math_composition_result", computed,
            { include_before = false })
        assert(stored.ok)
        local result = services.variables.get_number(
            actor, "lua_math_composition_result", { strict = true })
        assert(result.ok and result.value.exists and result.value.value == computed)
    )", sol::script_pass_on_error );
    if( !result.valid() ) {
        const sol::error error = result;
        INFO( error.what() );
    }
    REQUIRE( result.valid() );
}

} // namespace merged_lua_platform_gameplay_math_semantics_test

namespace merged_lua_platform_item_group_order_test
{

TEST_CASE( "lua_platform_item_group_native_order", "[lua][items]" )
{
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    cata::lua_platform::install_item_api(
    services, []() {
        return cata::lua_platform::game_handle_runtime();
    },
    []() {
        return std::size_t( 1 );
    }, []() {}, []() {}, []() {
        return calendar::turn;
    } );
    const item_group_id group( "forest" );
    std::vector<std::string> native;
    for( const itype *entry : item_group::every_possible_item_from( group ) ) {
        REQUIRE( entry != nullptr );
        native.push_back( entry->get_id().str() );
    }
    REQUIRE( native.size() > 1 );
    std::vector<std::string> sorted = native;
    std::sort( sorted.begin(), sorted.end() );
    sorted.erase( std::unique( sorted.begin(), sorted.end() ), sorted.end() );
    sol::protected_function list = services["items"]["possible_from_group"];
    const cata::lua_platform::script_game_id id( "item_group", group.str() );
    for( const std::string &order : {
             std::string( "native" ), std::string(),
             std::string( "id" )
         } ) {
        sol::table options = lua.create_table();
        if( !order.empty() ) {
            options["order"] = order;
        }
        sol::protected_function_result call = order.empty() ? list( id ) : list( id, options );
        REQUIRE( call.valid() );
        sol::table page = call;
        sol::table items = page["items"];
        const auto &expected = order == "native" ? native : sorted;
        CHECK( page["total"].get<std::size_t>() == expected.size() );
        REQUIRE( items.size() == expected.size() );
        for( std::size_t index = 0; index < expected.size(); ++index ) {
            CHECK( items[index + 1].get<cata::lua_platform::script_game_id>().value() ==
                   expected[index] );
        }
    }
    sol::table invalid = lua.create_table();
    invalid["order"] = "invalid";
    CHECK_FALSE( list( id, invalid ).valid() );
    invalid["order"] = true;
    CHECK_FALSE( list( id, invalid ).valid() );
    invalid["order"] = sol::nil;
    invalid["limit"] = 1;
    CHECK_FALSE( list( id, invalid ).valid() );
}

} // namespace merged_lua_platform_item_group_order_test

namespace merged_lua_platform_item_patch_fingerprint_test
{

TEST_CASE( "lua_platform_item_patch_fingerprint_distinguishes_omitted_fields",
           "[lua][platform][content][reload]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    const platform::mod_source source {
        "item-patch-fingerprint", files.root, files.root / std::filesystem::u8path( "main.lua" )
    };
    const auto fingerprint = [&]( const std::string & field ) {
        files.write( std::filesystem::u8path( "main.lua" ), "local ccb = require('ccb')\n"
                                              "ccb.content.add(ccb.content.Item { id = 'lua_patch_fingerprint_item', "
                                              "copy_from = 'rock', " + field + " })\n" );
        std::string error;
        const bool prepared = platform::prepare_mods( { source }, error );
        INFO( error );
        REQUIRE( prepared );
        const std::string result = platform::prepared_content_fingerprint();
        platform::discard_prepared_mods();
        return result;
    };
    const std::string inherited = fingerprint( "" );
    REQUIRE_FALSE( inherited.empty() );
    CHECK( fingerprint( "" ) == inherited );
    // These explicit values equal the C++ defaults of omitted fields, but
    // applying them replaces rather than inherits the source item's values.
    for( const char *field : {
             "name = ''", "description = ''", "symbol = '?'", "mass_grams = 0",
             "volume_ml = 0", "price_cents = 0", "price_postapoc_cents = 0",
             "color = 'white'"
         } ) {
        INFO( field );
        const std::string overridden = fingerprint( field );
        CHECK( overridden != inherited );
        CHECK( fingerprint( field ) == overridden );
    }
}

} // namespace merged_lua_platform_item_patch_fingerprint_test


#endif // CATA_ENABLE_LUA_PLATFORM
