#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "avatar.h"
#include "domains/dialogue/dialogue.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_support.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_interaction.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/lua_platform_interaction_ui.h"
#include "domains/npc/npc.h"
#include "domains/systems/rng.h"
#include "domains/systems/translation.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

TEST_CASE( "lua_platform_text_missing_participants_match_native_avatar_fallback",
           "[lua][platform][dialogue][messages][semantic]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope
    restore_rng( [saved_rng]() { // NOLINT(cata-determinism): restore the saved engine, not a new seed.
        rng_get_engine() = saved_rng;
    } );
    avatar &player = get_avatar();
    const std::string key = "ccb_text_fallback_4861";
    const diag_value *previous = player.maybe_get_value( key );
    const std::optional<diag_value> saved_label = previous ? std::make_optional(
            *previous ) : std::nullopt;
    player.set_value( key, "avatar fallback" );
    const on_out_of_scope restore_label( [&]() {
        if( saved_label ) {
            player.set_value( key, *saved_label );
        } else {
            player.remove_value( key );
        }
    } );
    avatar local_alpha;
    if( g != nullptr ) {
        local_alpha.bind_world( &g->runtime() );
    }
    npc local_beta;
    if( g != nullptr ) {
        local_beta.bind_world( &g->runtime() );
    }
    local_alpha.normalize();
    local_beta.normalize();
    ccb::domains::character::setID( local_alpha,  character_id( 4861 ), true );
    ccb::domains::character::setID( local_beta,  character_id( 4862 ), true );
    local_alpha.set_value( key, "local alpha" );
    local_beta.set_value( key, "local NPC" );
    platform::register_npc_handle_identity( local_beta );
    const on_out_of_scope retire_beta( [&]() {
        platform::retire_npc_handle_identity( local_beta );
    } );
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "text_missing_participants", 4863, lua );
    const on_out_of_scope cleanup_runtime( []() {
        platform::clear_active_runtimes();
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );
    lua["ccb"] = ccb;
    const auto handle_for = [&]( Character * actor ) -> sol::object {
        if( actor == nullptr )
        {
            return sol::make_object( lua, sol::nil );
        }
        return sol::make_object( lua, platform::game_handle::from_creature(
        *actor, { actor == &local_beta ? "npc" : "avatar", actor->getID().get_value(), 0, 0, 0, {} },
        platform::detail::runtime_handle_identity( runtime ), platform::runtime_world_generation() ) );
    };
    const std::string text = "<u_val:" + key + "> / <npc_val:" + key + "> / <context_val:number>";
    lua["text"] = text;
    const sol::protected_function_result loaded = lua.safe_script( R"(
        return function(alpha,beta,data)
            ccb.services.random.native_int(0,0)
            local result=ccb.services.text.expand_for(text,alpha,beta,nil,data,true)
            assert(result.ok)
            data.output=result.value
            return data.output
        end
    )", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    const sol::protected_function assign = loaded.get<sol::protected_function>();
    talk_effect_t native_assignment;
    native_assignment.set_effect( talk_effect_fun_t(
                                      dialogue_action::set_string(
                                          var_info( var_type::context, "output" ),
                                          { str_or_var( text ) }, true ) ) );
    struct participants {
        Character *alpha;
        Character *beta;
    };
    for( const participants pair : {
             participants{ &local_alpha, nullptr }, participants{ &local_beta, nullptr },
             participants{ nullptr, &local_beta }, participants{ nullptr, nullptr },
             participants{ &local_beta, &local_alpha }
         } ) {
        dialogue native( pair.alpha ? get_talker_for( *pair.alpha ) : nullptr,
                         pair.beta ? get_talker_for( *pair.beta ) : nullptr );
        if( g != nullptr ) {
            native.bind_world( &g->runtime() );
        }
        native.set_value( "number", 41.0 );
        for( const unsigned int seed : {
                 4864U, 4865U
             } ) {
            CAPTURE( pair.alpha == nullptr, pair.beta == nullptr, seed );
            native.remove_value( "output" );
            rng_set_engine_seed( seed );
            for( const talk_effect_fun_t &effect : native_assignment.effects ) {
                effect( native );
            }
            const std::string expected = native.get_value( "output" ).str();
            CHECK( native.has_alpha == ( pair.alpha != nullptr ) );
            CHECK( native.has_beta == ( pair.beta != nullptr ) );
            const cata_default_random_engine native_rng_after = rng_get_engine(); // NOLINT(cata-determinism)
            sol::table data = lua.create_table();
            data["number"] = 41.0;
            rng_set_engine_seed( seed );
            platform::detail::callback_scope callback( *runtime );
            const sol::protected_function_result result = assign(
                        handle_for( pair.alpha ), handle_for( pair.beta ), data );
            REQUIRE( result.valid() );
            CHECK( result.get<std::string>() == expected );
            CHECK( data["output"].get<std::string>() == expected );
            CHECK( rng_get_engine() == native_rng_after );
        }
    }
    const sol::protected_function expand_for = ccb["services"]["text"]["expand_for"];
    const cata_default_random_engine before_stale = rng_get_engine(); // NOLINT(cata-determinism)
    const sol::object stale_beta = handle_for( &local_beta );
    platform::retire_npc_handle_identity( local_beta );
    const sol::protected_function_result rejected = expand_for(
                text, handle_for( &local_alpha ), stale_beta, sol::nil, sol::nil, true );
    REQUIRE( rejected.valid() );
    const sol::table error = rejected.get<sol::table>();
    CHECK_FALSE( error["ok"].get<bool>() );
    CHECK( rng_get_engine() == before_stale );
}

TEST_CASE( "lua_platform_text_input_preparation_preserves_native_limits_and_provider_order",
           "[lua][platform][interaction][semantic]" )
{
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::table, sol::lib::string );
    const std::string raw_text = std::string( 10000, 'x' ) + '\0' + "tail";
    lua["raw_text"] = raw_text;
    const sol::protected_function_result loaded = lua.safe_script( R"(
        calls={}
        local function text(name)
            return function() calls[#calls+1]=name;return raw_text end
        end
        return text('label'), {default=raw_text, width_text=raw_text,
            description=text('description'), identifier=text('identifier')}
    )", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    const sol::object label = loaded.get<sol::object>( 0 );
    sol::table options = loaded.get<sol::table>( 1 );
    auto popup = cata::lua_platform::prepare_game_text_input_popup( label, options );
    REQUIRE( popup != nullptr );
    string_input_popup_imgui native_popup( static_cast<int>( 40 + raw_text.size() ), raw_text );
    CHECK( popup->get_max_input_length() == native_popup.get_max_input_length() );
    CHECK( popup->get_max_input_length() == 0 );
    const sol::table calls = lua["calls"];
    REQUIRE( calls.size() == 3 );
    CHECK( calls[1].get<std::string>() == "label" );
    CHECK( calls[2].get<std::string>() == "description" );
    CHECK( calls[3].get<std::string>() == "identifier" );
    for( const int width : {
             std::numeric_limits<int>::min(), 0, 9, 241, 10000,
             std::numeric_limits<int>::max()
         } ) {
        CAPTURE( width );
        options["width"] = width;
        auto wide = cata::lua_platform::prepare_game_text_input_popup(
                        sol::make_object( lua, "" ), options );
        CHECK( wide->get_max_input_length() == 0 );
    }
    for( const std::string_view malformed : {
             "return {default=1}", "return {width_text=false}", "return {width=0.5}",
             "return {width=2147483648}", "return {description={}}", "return {identifier=false}",
             "return {unknown=true}", "return {description=function()return 1 end}",
             "return {identifier=function()error('provider failed')end}"
         } ) {
        INFO( malformed );
        const sol::protected_function_result result = lua.safe_script( malformed,
                sol::script_pass_on_error );
        REQUIRE( result.valid() );
        CHECK_THROWS( cata::lua_platform::prepare_game_text_input_popup(
                          sol::make_object( lua, "" ), result.get<sol::table>() ) );
    }
    sol::table services = lua.create_table();
    bool actions_requested = false;
    cata::lua_platform::install_game_interaction_api(
    services, [&]() {
        actions_requested = true;
    }, []() {
        return false;
    } );
    lua["services"] = services;
    const sol::protected_function_result rejected = lua.safe_script( R"(
        local ok,err=pcall(services.interaction.input_text,function()
            error('provider must not run outside callback')
        end)
        assert(not ok and string.find(err,'only available from an active callback',1,true))
    )", sol::script_pass_on_error );
    REQUIRE( rejected.valid() );
    CHECK( actions_requested );
    // Preparation intentionally does not query input. Confirm/cancel still
    // require the native UI acceptance gate; this is not interactive proof.
}

TEST_CASE( "lua_platform_interaction_menu_preserves_native_rows_and_text",
           "[lua][platform][interaction]" )
{
    ccb::core::scripted_ui_prompt_handler prompt_handler;
    const ccb::core::scoped_ui_prompt_hook prompt_hook( &prompt_handler );
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    const std::string long_text = std::string( 5000, 'x' ) + std::string( "\0tail", 5 );
    const std::vector<std::string> keys = {
        "a", "!", " ", std::string( 1, '\0' ), std::string( 1, static_cast<char>( 255 ) )
    };
    sol::table entries = lua.create_table();
    std::vector<std::string> expected_ids;
    uilist native_menu;
    for( int index = 0; index < 300; ++index ) {
        const std::string id = index == 0 ? "" : long_text + std::to_string( index );
        const std::string label = index % 2 == 0 ? "" : long_text;
        const std::string description = index % 3 == 0 ? long_text : "";
        const bool enabled = index % 4 != 0;
        sol::table row = lua.create_table();
        row["id"] = id;
        row["label"] = label;
        row["description"] = description;
        row["enabled"] = enabled;
        int native_key = MENU_AUTOASSIGN;
        if( index < static_cast<int>( keys.size() ) ) {
            row["hotkey"] = keys[index];
            // Match the native menu's char promotion, including a byte with its high bit set.
            native_key = static_cast<int>
                         ( keys[index].front() ); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
        }
        entries[index + 1] = row;
        expected_ids.push_back( id );
        native_menu.entries.emplace_back( index, enabled, native_key, label, description );
    }
    sol::table options = lua.create_table();
    options["title"] = long_text;
    options["allow_cancel"] = false;
    options["highlight_disabled"] = true;
    options["show_descriptions"] = true;
    native_menu.text = long_text;
    native_menu.allow_cancel = false;
    native_menu.hilight_disabled = true;
    native_menu.desc_enabled = true;

    uilist platform_menu;
    const std::vector<std::string> ids = cata::lua_platform::prepare_game_interaction_menu(
            platform_menu, entries, options );
    CHECK( ids == expected_ids );
    REQUIRE( platform_menu.entries.size() == native_menu.entries.size() );
    CHECK( platform_menu.text == native_menu.text );
    CHECK( platform_menu.allow_cancel == native_menu.allow_cancel );
    CHECK( platform_menu.hilight_disabled == native_menu.hilight_disabled );
    CHECK( platform_menu.desc_enabled == native_menu.desc_enabled );
    for( std::size_t index = 0; index < native_menu.entries.size(); ++index ) {
        INFO( index );
        const uilist_entry &actual = platform_menu.entries[index];
        const uilist_entry &expected = native_menu.entries[index];
        CHECK( actual.retval == expected.retval );
        CHECK( actual.enabled == expected.enabled );
        CHECK( actual.hotkey == expected.hotkey );
        CHECK( actual.txt == expected.txt );
        CHECK( actual.desc == expected.desc );
    }

    sol::table empty_descriptions = lua.create_table();
    sol::table empty_row = lua.create_table();
    empty_row["id"] = "";
    empty_row["label"] = "";
    empty_row["description"] = "";
    empty_descriptions[1] = empty_row;
    options["title"] = "";
    for( const bool show : {
             false, true
         } ) {
        options["show_descriptions"] = show;
        uilist menu;
        cata::lua_platform::prepare_game_interaction_menu( menu, empty_descriptions, options );
        CHECK( menu.text.empty() );
        CHECK( menu.desc_enabled == show );
    }
    uilist default_menu;
    cata::lua_platform::prepare_game_interaction_menu(
        default_menu, empty_descriptions, sol::nullopt );
    CHECK_FALSE( default_menu.desc_enabled );
    CHECK( default_menu.entries.front().hotkey == uilist_entry( "" ).hotkey );
}

TEST_CASE( "lua_platform_interaction_menu_rejects_invalid_shapes_before_query",
           "[lua][platform][interaction]" )
{
    ccb::core::scripted_ui_prompt_handler prompt_handler;
    const ccb::core::scoped_ui_prompt_hook prompt_hook( &prompt_handler );
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::string );
    const std::vector<std::string_view> invalid_entries = {
        "return {}", "return {{id = 'x'}}", "return {{id = 1, label = 'x'}}",
        "return {{id = 'x', label = 'x', hotkey = ''}}",
        "return {{id = 'x', label = 'x', hotkey = 'ab'}}",
        "return {{id = 'x', label = 'x', description = 1}}",
        "return {{id = 'x', label = 'x', enabled = 1}}",
        "return {{id = 'x', label = 'x'}, {id = 'x', label = 'y'}}"
    };
    for( const std::string_view invalid : invalid_entries ) {
        INFO( invalid );
        const sol::protected_function_result result = lua.safe_script(
                    invalid, sol::script_pass_on_error );
        REQUIRE( result.valid() );
        const sol::table entries = result.get<sol::table>();
        uilist menu;
        CHECK_THROWS_AS( cata::lua_platform::prepare_game_interaction_menu(
                             menu, entries, sol::nullopt ), std::invalid_argument );
    }
    sol::table entries = lua.create_table();
    sol::table row = lua.create_table();
    row["id"] = "x";
    row["label"] = "x";
    entries[1] = row;
    const std::vector<std::string_view> invalid_options = {
        "return {title = 1}", "return {show_descriptions = 1}", "return {unknown = true}"
    };
    for( const std::string_view invalid : invalid_options ) {
        INFO( invalid );
        const sol::protected_function_result result = lua.safe_script(
                    invalid, sol::script_pass_on_error );
        REQUIRE( result.valid() );
        const sol::table options = result.get<sol::table>();
        uilist menu;
        CHECK_THROWS_AS( cata::lua_platform::prepare_game_interaction_menu(
                             menu, entries, options ), std::invalid_argument );
    }
    sol::table services = lua.create_table();
    bool actions_requested = false;
    cata::lua_platform::install_game_interaction_api(
    services, [&actions_requested]() {
        actions_requested = true;
    }, []() {
        return false;
    } );
    lua["services"] = services;
    const sol::protected_function_result outside_callback = lua.safe_script( R"(
        local ok, err = pcall(services.interaction.choose, {{id = 'x', label = 'x'}})
        assert(not ok and string.find(err, 'only available from an active callback'))
    )", sol::script_pass_on_error );
    REQUIRE( outside_callback.valid() );
    CHECK( actions_requested );
}
#endif
