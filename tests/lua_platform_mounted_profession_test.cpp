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
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martialarts.h"
#include "domains/character/pimpl.h"
#include "scripting/lua_platform/lua_platform_vitamins.h"
#include "domains/character/vitamin.h"
#include "scripting/lua_platform/lua_platform_sol.h"


namespace merged_lua_platform_mounted_charge_test
{

TEST_CASE( "lua_platform_mounted_charge_damage_validates_results_and_snapshots",
           "[lua][platform][mounted][charge]" )
{
    namespace platform = cata::lua_platform;
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const auto owner = platform::make_runtime( "charge-damage-test", 4301, lua );
    const auto previous = platform::detail::active_runtimes;
    const on_out_of_scope cleanup( [previous]() {
        platform::set_active_runtimes( previous );
        debug_reset_error_observed();
    } );
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    owner->world_is_ready = true;
    lua["ccb"] = ccb;

    const std::string body = GENERATE(
                                 std::string( "return 1.25" ), std::string( "return -10" ),
                                 std::string( "return 10" ), std::string( "return 'invalid'" ),
                                 std::string( "return 0/0" ), std::string( "return math.huge" ),
                                 std::string( "return 1.1, 1.2" ), std::string( "return" ),
                                 std::string( "error('charge damage sentinel')" ) );
    CAPTURE( body );
    const sol::protected_function_result registration = lua.safe_script( R"lua(
ccb.runtime.handler("damage", function(context)
    assert(context.technique_id == "MOUNTED_CHARGE")
    assert(context.character ~= nil)
    assert(type(context.weapon_id) == "string")
    assert(context.completed_steps == 3)
    assert(context.mount_speed == 123.5)
    assert(type(context.running) == "boolean")
    assert(context.damage_type == "stab")
    assert(math.abs(context.multiplier_per_step - 0.1) < 0.00001)
    assert(context.max_multiplier == 1.5)
)lua" + body + "\nend, 1)", sol::script_pass_on_error );
    REQUIRE( registration.valid() );
    mounted_charge_profile profile;
    profile.max_steps = 15;
    const std::optional<double> multiplier = platform::invoke_mounted_charge_damage_handler(
            "MOUNTED_CHARGE", "charge-damage-test", "damage", get_avatar(), profile, 3, 123.5 );
    if( body == "return 1.25" ) {
        REQUIRE( multiplier.has_value() );
        CHECK( *multiplier == Approx( 1.25 ) );
    } else if( body == "return -10" ) {
        REQUIRE( multiplier.has_value() );
        CHECK( *multiplier == 1.0 );
    } else if( body == "return 10" ) {
        REQUIRE( multiplier.has_value() );
        CHECK( *multiplier == 1.5 );
    } else {
        CHECK_FALSE( multiplier.has_value() );
        CHECK( debug_has_error_been_observed() );
    }
    CHECK( owner->callback_depth == 0 );
    CHECK_FALSE( platform::invoke_mounted_charge_damage_handler(
                     "MOUNTED_CHARGE", "charge-damage-test", "missing", get_avatar(), profile, 3,
                     123.5 ).has_value() );
    owner->world_is_ready = false;
    CHECK_FALSE( platform::invoke_mounted_charge_damage_handler(
                     "MOUNTED_CHARGE", "charge-damage-test", "damage", get_avatar(), profile, 3,
                     123.5 ).has_value() );
}

} // namespace merged_lua_platform_mounted_charge_test

namespace merged_lua_platform_persistent_integer_test
{

namespace
{
class source_less_flexbuffer : public parsed_flexbuffer
{
    public:
        explicit source_less_flexbuffer( const std::shared_ptr<flexbuffer_storage> &storage ) :
            parsed_flexbuffer( storage ) {}

        bool is_stale() const override {
            return false;
        }
        std::unique_ptr<std::istream> get_source_stream() const override {
            return nullptr;
        }
        std::filesystem::path get_source_path() const noexcept override {
            return {};
        }
};

JsonValue parse_without_source( const std::string &input )
{
    const std::shared_ptr<parsed_flexbuffer> parsed = flexbuffer_cache::parse_buffer( input );
    const std::shared_ptr<parsed_flexbuffer> source_less =
        std::make_shared<source_less_flexbuffer>( parsed->get_storage() );
    return JsonValue( source_less, flexbuffer_root_from_storage( source_less->get_storage() ),
                      nullptr, 0 );
}
} // namespace

TEST_CASE( "lua_platform_persistent_coordinates_preserve_integer_bounds",
           "[lua][platform][semantic][state]" )
{
    const cata::lua_platform::script_persistent_value value =
        cata::lua_platform::detail::read_persistent_value( json_loader::from_string(
                R"({"type":"tripoint_abs_ms","value":[2147483647,-2147483648,0]})" ).get_object() );
    const cata::lua_platform::script_persistent_tripoint &coordinate =
        std::get<cata::lua_platform::script_persistent_tripoint>( value );
    CHECK( coordinate.value.x == std::numeric_limits<int>::max() );
    CHECK( coordinate.value.y == std::numeric_limits<int>::min() );
    CHECK( coordinate.value.z == 0 );
}

TEST_CASE( "lua_platform_persistent_coordinates_preserve_codec",
           "[lua][platform][semantic][state][persistence]" )
{
    namespace platform = cata::lua_platform;
    const platform::script_persistent_value value = platform::script_persistent_tripoint{
        tripoint( std::numeric_limits<int>::max(), std::numeric_limits<int>::min(), 0 )
    };
    std::ostringstream output;
    JsonOut json( output );
    json.start_object();
    platform::detail::write_persistent_value( json, value );
    json.end_object();
    CHECK( output.str() == R"({"type":"tripoint_abs_ms","value":[2147483647,-2147483648,0]})" );
    const platform::script_persistent_value restored = platform::detail::read_persistent_value(
            json_loader::from_string( output.str() ).get_object() );
    CHECK( restored == value );
}

TEST_CASE( "lua_platform_persistent_coordinates_reject_integer_overflow",
           "[lua][platform][semantic][state]" )
{
    const std::string component = GENERATE( "2147483648", "-2147483649",
                                            "18446744073709551615" );
    const std::string input = R"({"type":"tripoint_abs_ms","value":[)" + component + ",0,0]}";
    CHECK_THROWS( cata::lua_platform::detail::read_persistent_value(
                      json_loader::from_string( input ).get_object() ) );
}

TEST_CASE( "lua_platform_persistent_coordinates_read_source_less_flexbuffers",
           "[lua][platform][semantic][state]" )
{
    const JsonValue root = parse_without_source(
                               R"({"type":"tripoint_abs_ms","value":[2147483647,-2147483648,0]})" );
    const cata::lua_platform::script_persistent_value value =
        cata::lua_platform::detail::read_persistent_value( root.get_object() );
    const cata::lua_platform::script_persistent_tripoint &coordinate =
        std::get<cata::lua_platform::script_persistent_tripoint>( value );
    CHECK( coordinate.value.x == std::numeric_limits<int>::max() );
    CHECK( coordinate.value.y == std::numeric_limits<int>::min() );
    CHECK( coordinate.value.z == 0 );
}

TEST_CASE( "lua_platform_persistent_coordinates_reject_source_less_overflow",
           "[lua][platform][semantic][state]" )
{
    const std::string component = GENERATE( "2147483648", "-2147483649" );
    const JsonValue root = parse_without_source(
                               R"({"type":"tripoint_abs_ms","value":[)" + component + ",0,0]}" );
    CHECK_THROWS( cata::lua_platform::detail::read_persistent_value( root.get_object() ) );
}

} // namespace merged_lua_platform_persistent_integer_test

namespace merged_lua_platform_profession_test
{

namespace
{
struct profession_test_mod : platform_lua_test_directory {
    ~profession_test_mod() {
        cata::lua_platform::shutdown();
    }
    cata::lua_platform::mod_source source( const std::string &id ) const {
        return { id, root, root / "main.lua" };
    }
};
} // namespace

TEST_CASE( "lua_platform_profession_resolves_staged_traits",
           "[lua][platform][content][profession]" )
{
    cata::lua_platform::shutdown();
    profession_test_mod files;
    const bool invalid_variant = GENERATE( false, true );
    files.write( "main.lua", std::string( R"lua(
local ccb = require("ccb")
local profession = ccb.content.Profession {
    id = "platform_staged_trait_profession", name = "Staged trait profession",
    description = "Exercises same-transaction trait references.", points = 0,
}
profession:trait("platform_staged_trait", ")lua" ) +
                 ( invalid_variant ? "missing" : "golden" ) + R"lua(")
profession:forbid_trait("platform_staged_forbidden")
ccb.content.add(profession)
-- Deliberately declare the referenced mutations after the profession.
local mutation = ccb.content.Mutation {
    id = "platform_staged_trait", name = "Staged trait",
    description = "A mutation declared in the same transaction.",
}
mutation:variant { id = "golden", name = "Golden", description = "Golden fur.", weight = 1 }
ccb.content.add(mutation)
ccb.content.add(ccb.content.Mutation {
    id = "platform_staged_forbidden", name = "Forbidden staged trait",
    description = "A forbidden mutation declared in the same transaction.",
})
)lua" );
    std::string error;
    REQUIRE( cata::lua_platform::prepare_mods( { files.source( "profession_staged_traits" ) },
            error ) );
    CAPTURE( error );
    REQUIRE( cata::lua_platform::apply_prepared_content( error ) );
    const profession_id id( "platform_staged_trait_profession" );
    REQUIRE( id.is_valid() );
    if( invalid_variant ) {
        CHECK_FALSE( cata::lua_platform::validate_finalized_prepared_content( error ) );
        CHECK( error.find( "invalid finalized trait" ) != std::string::npos );
    } else {
        REQUIRE( cata::lua_platform::validate_finalized_prepared_content( error ) );
        const auto traits = id->get_locked_traits();
        REQUIRE( traits.size() == 1 );
        CHECK( traits.front().trait == trait_id( "platform_staged_trait" ) );
        CHECK( traits.front().variant == "golden" );
        CHECK( id->get_forbidden_traits().count( trait_id( "platform_staged_forbidden" ) ) == 1 );
    }
    cata::lua_platform::discard_prepared_mods();
    CHECK_FALSE( id.is_valid() );
    CHECK_FALSE( trait_id( "platform_staged_trait" ).is_valid() );
    CHECK_FALSE( trait_id( "platform_staged_forbidden" ).is_valid() );
}

TEST_CASE( "lua_platform_profession_rejects_invalid_trait_references",
           "[lua][platform][content][profession]" )
{
    cata::lua_platform::shutdown();
    profession_test_mod files;
    std::string references;
    SECTION( "unknown starting trait" ) {
        references = "profession:trait('platform_missing_trait', '')";
    }
    SECTION( "unknown forbidden trait" ) {
        references = "profession:forbid_trait('platform_missing_trait')";
    }
    SECTION( "duplicate staged trait" ) {
        references = "profession:trait('platform_staged_trait', '')\n"
                     "profession:trait('platform_staged_trait', '')";
    }
    SECTION( "contradictory staged trait" ) {
        references = "profession:trait('platform_staged_trait', '')\n"
                     "profession:forbid_trait('platform_staged_trait')";
    }
    files.write( "main.lua", std::string( R"lua(
local ccb = require("ccb")
ccb.content.add(ccb.content.Mutation {
    id = "platform_staged_trait", name = "Staged trait", description = "Test trait.",
})
local profession = ccb.content.Profession {
    id = "platform_invalid_trait_profession", name = "Invalid trait profession",
    description = "Must be rejected without publishing content.", points = 0,
}
)lua" ) + references + "\nccb.content.add(profession)\n" );
    std::string error;
    const bool prepared = cata::lua_platform::prepare_mods(
    { files.source( "profession_invalid_traits" ) }, error );
    const bool applied = prepared && cata::lua_platform::apply_prepared_content( error );
    CHECK_FALSE( applied );
    CHECK( error.find( "trait" ) != std::string::npos );
    cata::lua_platform::discard_prepared_mods();
    CHECK_FALSE( profession_id( "platform_invalid_trait_profession" ).is_valid() );
    CHECK_FALSE( trait_id( "platform_staged_trait" ).is_valid() );
}

} // namespace merged_lua_platform_profession_test

namespace merged_lua_platform_recurring_turn_range_test
{

TEST_CASE( "lua_platform_character_recurrence_rejects_unrepresentable_saved_turns",
           "[lua][platform][runtime][recurring]" )
{
    cata::lua_platform::clear_active_runtimes();
    sol::state lua;
    sol::table ccb = lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> runtime =
        cata::lua_platform::make_runtime( "recurring-turn-range", 1903, lua );
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    int effect_calls = 0;
    int interval_calls = 0;
    bool first_schedule = false;
    lua.set_function( "effect", [&effect_calls]() {
        ++effect_calls;
    } );
    lua.set_function( "interval", [&interval_calls, &first_schedule]( const sol::table & payload ) {
        ++interval_calls;
        first_schedule = payload["first_schedule"].get<bool>();
        return 10;
    } );
    for( const char *handler : {
             "effect", "interval"
         } ) {
        const sol::protected_function_result registered =
            ccb["runtime"]["handler"]( handler, lua[handler] );
        REQUIRE( registered.valid() );
    }
    const sol::protected_function_result policy =
        ccb["runtime"]["character_recurring"]( "effect", "interval" );
    REQUIRE( policy.valid() );
    REQUIRE( runtime->character_recurring_handlers.size() == 1 );
    const std::string due_variable = runtime->character_recurring_handlers.front().due_variable;
    cata::lua_platform::runtime_world_ready( true );
    npc actor;
    actor.normalize();
    ccb::domains::character::setID( actor,  character_id( 1903 ), true );

    const double upper_bound =
        -static_cast<double>( std::numeric_limits<std::int64_t>::min() );
    SECTION( "rounded maximum does not become a negative due turn" ) {
        actor.set_value( due_variable, upper_bound );
        cata::lua_platform::runtime_process_character_recurring( actor );
        CHECK( effect_calls == 0 );
        CHECK( interval_calls == 1 );
        CHECK( first_schedule );
    }
    SECTION( "largest representable in-range double remains a future due turn" ) {
        actor.set_value( due_variable, std::nextafter( upper_bound, 0.0 ) );
        cata::lua_platform::runtime_process_character_recurring( actor );
        CHECK( effect_calls == 0 );
        CHECK( interval_calls == 0 );
    }
    SECTION( "fractional due state is rescheduled without invoking the effect" ) {
        actor.set_value( due_variable, 0.5 );
        cata::lua_platform::runtime_process_character_recurring( actor );
        CHECK( effect_calls == 0 );
        CHECK( interval_calls == 1 );
        CHECK( first_schedule );
    }
}

} // namespace merged_lua_platform_recurring_turn_range_test

namespace merged_lua_platform_registry_order_test
{

TEST_CASE( "lua_platform_registry_native_order_pages", "[lua][registry]" )
{
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    cata::lua_platform::install_registry_api( lua, services, []() {}, []() {} );
    for( const std::string &kind : {
             std::string( "body_part" ), std::string( "json_flag" )
         } ) {
        std::vector<std::string> native;
        if( kind == "body_part" ) {
            for( const body_part_type &entry : body_part_type::get_all() ) {
                native.push_back( entry.id.str() );
            }
        } else {
            for( const json_flag &entry : json_flag::get_all() ) {
                native.push_back( entry.id.str() );
            }
        }
        REQUIRE_FALSE( native.empty() );
        std::vector<std::string> sorted = native;
        std::sort( sorted.begin(), sorted.end() );
        for( const bool typed : {
                 false, true
             } ) {
            sol::table api = typed ? services["registry"]["definitions"].get<sol::table>() :
                             services["registry"].get<sol::table>();
            sol::protected_function list = api["list"];
            // Alternate orders against the same catalog to exercise cached indexes.
            for( const std::string &order : {
                     std::string( "native" ), std::string(), std::string( "id" ), std::string( "native" )
                 } ) {
                const auto &expected = order == "native" ? native : sorted;
                for( std::size_t offset = 0; offset < expected.size(); offset += 17 ) {
                    sol::table options = lua.create_table();
                    if( !order.empty() ) {
                        options["order"] = order;
                    }
                    options["offset"] = offset;
                    options["limit"] = 17;
                    sol::protected_function_result call = list( kind, options );
                    REQUIRE( call.valid() );
                    sol::table page = call;
                    sol::table entries = page["entries"];
                    REQUIRE( entries.size() == std::min<std::size_t>( 17, expected.size() - offset ) );
                    for( std::size_t index = 1; index <= entries.size(); ++index ) {
                        sol::table entry = entries[index];
                        const std::string id = typed ? entry["id"].get<cata::lua_platform::script_game_id>().value() :
                                               entry["id"].get<std::string>();
                        CHECK( id == expected[offset + index - 1] );
                    }
                }
            }
            sol::table invalid = lua.create_table();
            invalid["order"] = "invalid";
            CHECK_FALSE( list( kind, invalid ).valid() );
            invalid["order"] = 1;
            CHECK_FALSE( list( kind, invalid ).valid() );
        }
    }
}

} // namespace merged_lua_platform_registry_order_test


#endif // CATA_ENABLE_LUA_PLATFORM
