extern "C" {
}
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/systems/translation.h"
#include <cstddef>
#include <functional>

#include "scripting/lua_platform/lua_platform_runtime_internal.h"


#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/items/item_category.h"
#include "domains/items/itype.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
// Sol instantiates the bound member signatures, which need the complete ID type.
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: keep
#include "scripting/lua_platform/lua_platform_canvas.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/npc/npc_opinion.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/rt_dialogue/rt_dialogue_internal.h"

namespace cata::lua_platform
{
using namespace rt_dialogue_detail;

namespace
{

void require_presentation_callback( const std::weak_ptr<runtime> &weak )
{
    detail::require_live_runtime( weak, "Platform presentation" );
    const std::shared_ptr<runtime> owner = weak.lock();
    require_hook_purity( owner.get(), "presentation" );
    if( !detail::runtime_callback_is_active( weak ) ) {
        throw std::runtime_error(
            "Platform presentation is only available inside a runtime callback" );
    }
}

void install_dialogue_table_api(
    sol::state &lua,
    sol::table &ccb,
    const std::weak_ptr<runtime> &weak )
{
    sol::table dialogue_api = lua.create_table();
    dialogue_api.set_function( "register_topic", [weak]( const sol::table & descriptor ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        return register_platform_dialogue_topic( *owner, descriptor );
    } );
    dialogue_api.set_function( "extend_topic", [weak]( const sol::table & descriptor ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        return extend_platform_dialogue_topic( *owner, descriptor );
    } );
    dialogue_api.set_function( "limits", []( sol::this_state state ) {
        sol::state_view lua_state( state );
        return lua_state.create_table_with(
                   "topics", maximum_platform_dialogue_topics,
                   "extensions", maximum_platform_dialogue_extensions,
                   "responses_per_topic",
                   maximum_platform_dialogue_responses_per_topic,
                   "repeat_responses_per_topic",
                   maximum_platform_dialogue_repeat_responses_per_topic,
                   "id_bytes", 256,
                   "text_bytes", 4096 );
    } );
    ccb["dialogue"] = std::move( dialogue_api );
}

void install_presentation_canvas_api(
    sol::table &presentation,
    const std::weak_ptr<runtime> &weak )
{
    presentation.set_function( "canvas", [weak](
                                   const sol::table & options, sol::protected_function draw ) {
        require_presentation_callback( weak );
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "Platform canvas requires a ready world" );
        }
        const std::string title = options.get_or( "title", std::string( "Canvas" ) );
        require_presentation_text( title, "canvas title", 256 );
        const int width = canvas_dimension( options, "width", 960 );
        const int height = canvas_dimension( options, "height", 720 );
        const int fps = canvas_fps( options, "fps", 60 );
        if( width < 1 || width > 2048 || height < 1 || height > 2048 || !draw.valid() ) {
            throw std::invalid_argument( "canvas requires a callback and dimensions within 1..2048" );
        }
        const bool allow_quit = options.get_or( "allow_quit", true );
        const std::string music = options.get_or( "music", std::string() );
        const std::string asset = music.empty() ? std::string() :
                                  presentation_asset_path( *owner, music );
        if( !ccb::sim::prompts::canvas_ui_available() ) {
            return false;
        }
        const auto &runtimes = detail::active_runtime_values();
        if( std::any_of( runtimes.begin(), runtimes.end(), []( const std::shared_ptr<runtime> &rt ) {
            return rt && rt->presentation_canvas_open;
        } ) ) {
            throw std::runtime_error( "Platform canvases cannot be nested" );
        }
        const restore_on_out_of_scope<bool> restore_open( owner->presentation_canvas_open );
        owner->presentation_canvas_open = true;
        const std::size_t generation = detail::active_world_generation;
        return ccb::sim::prompts::run_platform_canvas_window_ui(
                   title, width, height, allow_quit, asset,
                   [&owner, generation, &draw]( const ccb::sim::prompts::ScriptingCanvasFrameParams & params,
                                                bool & keep_open, std::string & error_message ) {
            if( !owner->world_is_ready || generation != detail::active_world_generation ) {
                error_message = "stale Platform canvas world";
                keep_open = false;
                return;
            }
            const canvas_input_state frame_input{
                params.input.keys_down, params.input.keys_pressed,
                params.input.mouse_x, params.input.mouse_y, params.input.mouse_inside,
                params.input.mouse_left_down, params.input.mouse_left_pressed,
                params.input.mouse_right_down, params.input.mouse_right_pressed
            };
            const auto frame = std::make_shared<platform_canvas_context>(
                                   params.width, params.height, params.elapsed_ms,
                                   params.delta_ms, params.origin_x, params.origin_y,
                                   params.scale, frame_input );
            const on_out_of_scope invalidate_frame( [&]() {
                frame->invalidate();
            } );
            detail::callback_scope callback_scope( *owner );
            const sol::protected_function_result result = draw( frame );
            if( !result.valid() ) {
                const sol::error error = result;
                error_message = error.what();
                keep_open = false;
            } else if( !frame->is_open() ) {
                keep_open = false;
            }
        }, fps );
    } );
}

void install_presentation_prompt_apis(
    sol::table &presentation,
    const std::weak_ptr<runtime> &weak )
{
    presentation.set_function( "play_sound", [weak](
                                   const std::string & file, const sol::optional<int> &volume ) {
        require_presentation_callback( weak );
        const int loudness = volume.value_or( 100 );
        if( loudness < 0 || loudness > 128 ) {
            throw std::invalid_argument( "presentation sound volume must be within 0..128" );
        }
        sfx::play_sound_file( presentation_asset_path( *weak.lock(), file ), loudness, true );
    } );
    presentation.set_function( "notice", [weak]( const std::string & message ) {
        require_presentation_callback( weak );
        require_presentation_text( message, "notice" );
        ccb::sim::prompts::presentation_notice_ui(
            "lua_platform::presentation.notice", message );
    } );
    presentation.set_function( "notice_any_key", [weak](
                                   const std::string & message ) {
        require_presentation_callback( weak );
        require_presentation_text( message, "any-key notice" );
        return ccb::sim::prompts::presentation_notice_any_key_ui(
                   "lua_platform::presentation.notice_any_key", message );
    } );
    presentation.set_function( "notice_top", [weak](
                                   const std::string & message ) {
        require_presentation_callback( weak );
        require_presentation_text( message, "top notice" );
        return ccb::sim::prompts::presentation_notice_top_ui(
                   "lua_platform::presentation.notice_top", message );
    } );
    presentation.set_function( "notice_large", [weak](
                                   const std::string & message ) {
        require_presentation_callback( weak );
        require_presentation_text( message, "large notice" );
        return ccb::sim::prompts::presentation_notice_large_ui(
                   "lua_platform::presentation.notice_large", message );
    } );
    presentation.set_function( "confirm", [weak]( const std::string & question ) {
        require_presentation_callback( weak );
        require_presentation_text( question, "confirmation question" );
        return ccb::sim::prompts::presentation_confirm_ui(
                   "lua_platform::presentation.confirm", question );
    } );
    presentation.set_function( "choose", [weak](
                                   sol::this_state state, const std::string & prompt, const sol::table & entries ) {
        require_presentation_callback( weak );
        require_presentation_text( prompt, "choice prompt" );
        const std::shared_ptr<runtime> owner = weak.lock();
        const std::vector<ccb::sim::prompts::ScriptingPresentationChoice> choices =
            presentation_choices_from_lua( entries, owner ? owner->world_runtime : nullptr );
        sol::state_view lua_state( state );
        const int selected = ccb::sim::prompts::presentation_choose_ui(
                                 "lua_platform::presentation.choose", prompt, choices );
        if( selected < 0 || static_cast<std::size_t>( selected ) >= choices.size() ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, choices[selected].id );
    } );
    presentation.set_function( "input_text", [weak](
                                   sol::this_state state, const std::string & prompt,
                                   const sol::optional<sol::table> &options ) {
        require_presentation_callback( weak );
        require_presentation_text( prompt, "input prompt", 4096 );
        std::string initial;
        std::string description;
        std::int64_t width = 0;
        std::int64_t maximum = 1024;
        bool only_digits = false;
        if( options ) {
            initial = options->get_or( "initial", std::string() );
            description = options->get_or( "description", std::string() );
            width = options->get_or<std::int64_t>( "width", 0 );
            maximum = options->get_or<std::int64_t>( "max_length", 1024 );
            only_digits = options->get_or( "only_digits", false );
        }
        if( initial.size() > 32768 || initial.find( '\0' ) != std::string::npos ||
            description.size() > 32768 || description.find( '\0' ) != std::string::npos ||
            width < 0 || width > 240 || maximum <= 0 || maximum > 32768 ) {
            throw std::invalid_argument( "presentation input options exceed native limits" );
        }
        sol::state_view lua_state( state );
        const std::optional<std::string> entered =
            ccb::sim::prompts::presentation_input_text_ui(
                "lua_platform::presentation.input_text", prompt, initial, description,
                static_cast<int>( width ), static_cast<int>( maximum ), only_digits );
        if( !entered ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, *entered );
    } );
}

} // namespace

void detail::install_runtime_dialogue_presentation_api(
    const std::shared_ptr<runtime> &value, sol::state &lua, sol::table &ccb )
{
    const std::weak_ptr<runtime> weak = value;
    ccb.new_usertype<platform_canvas_context>(
        "PlatformCanvasContext", sol::no_constructor,
        "width", sol::property( &platform_canvas_context::width ),
        "height", sol::property( &platform_canvas_context::height ),
        "elapsed_ms", sol::property( &platform_canvas_context::elapsed_ms ),
        "delta_ms", sol::property( &platform_canvas_context::delta_ms ),
        "is_open", &platform_canvas_context::is_open,
        "close", &platform_canvas_context::close,
        "key_down", []( const platform_canvas_context & context, const std::string & key ) {
        return context.key_down( key );
    },
        "key_pressed", []( const platform_canvas_context & context, const std::string & key ) {
        return context.key_pressed( key );
    },
        "mouse", []( sol::this_state state, const platform_canvas_context & context ) {
        const canvas_mouse_state m = context.mouse();
        sol::state_view lua_state( state );
        return lua_state.create_table_with(
                   "x", m.x,
                   "y", m.y,
                   "inside", m.inside,
                   "left_down", m.left_down,
                   "left_pressed", m.left_pressed,
                   "right_down", m.right_down,
                   "right_pressed", m.right_pressed );
    },
        "rect", &platform_canvas_context::rect,
        "text", &platform_canvas_context::text,
        "sprite", &platform_canvas_context::sprite,
        "button", []( platform_canvas_context & context, const std::string & id,
                      const std::string & label, const float x, const float y,
                      const float w, const float h, const sol::optional<bool> &focus ) {
        return context.button( id, label, x, y, w, h, focus.value_or( false ) );
    } );
    ccb["PlatformCanvasContext"] = sol::lua_nil;
    ccb.new_usertype<platform_dialogue_context>(
        "PlatformDialogueContext", sol::no_constructor,
        "valid", &platform_dialogue_context::valid,
        "generation", &platform_dialogue_context::generation,
        "topic", &platform_dialogue_context::topic,
        "topic_item", &platform_dialogue_context::topic_item,
        "sample_technique", &platform_dialogue_context::sample_technique,
        "has_speaker", &platform_dialogue_context::has_speaker,
        "has_interlocutor", &platform_dialogue_context::has_interlocutor,
        "interlocutor_at_safe_space",
        &platform_dialogue_context::interlocutor_at_safe_space,
        "assigned_mission_count",
        &platform_dialogue_context::assigned_mission_count,
        "clear_selected_mission",
        &platform_dialogue_context::clear_selected_mission,
        "succeed_selected_mission",
        &platform_dialogue_context::succeed_selected_mission,
        "fail_selected_mission",
        &platform_dialogue_context::fail_selected_mission,
        "end_interlocutor_conversation",
        &platform_dialogue_context::end_interlocutor_conversation,
        "start_trade", &platform_dialogue_context::start_trade,
        "set_speaker_variable_string", &platform_dialogue_context::set_speaker_variable_string,
        "set_interlocutor_variable_string",
        &platform_dialogue_context::set_interlocutor_variable_string,
        "grant_item_to_speaker",
        &platform_dialogue_context::grant_item_to_speaker,
        "purchase_pet", &platform_dialogue_context::purchase_pet,
        "has_interlocutor_effect",
        &platform_dialogue_context::has_interlocutor_effect,
        "by_radio", &platform_dialogue_context::by_radio,
        "has_reason", &platform_dialogue_context::has_reason,
        "reason", &platform_dialogue_context::reason,
        "offer_item_to_interlocutor",
        &platform_dialogue_context::offer_item_to_interlocutor,
        "trial_chance",
        []( const platform_dialogue_context & context,
            const std::string & kind, const int difficulty,
            const sol::optional<std::string> &skill ) {
        return context.trial_chance(
                   kind, difficulty,
                   skill.value_or( std::string() ) );
    },
        "roll_trial",
        []( const platform_dialogue_context & context,
            const std::string & kind, const int difficulty,
            const sol::optional<std::string> &skill ) {
        return context.roll_trial(
                   kind, difficulty,
                   skill.value_or( std::string() ) );
    },
        "expand_text",
        []( const platform_dialogue_context & context,
            const std::string & text,
            const sol::optional<std::string> &item_id ) {
        return context.expand_text(
                   text, item_id.value_or( std::string() ) );
    },
        "gendered_text", &platform_dialogue_context::gendered_text,
        "speaker", &platform_dialogue_context::speaker,
        "interlocutor", &platform_dialogue_context::interlocutor,
        "get", &platform_dialogue_context::get,
        "get_string", &platform_dialogue_context::get_string,
        "get_number", &platform_dialogue_context::get_number,
        "speaker_variable_string", &platform_dialogue_context::speaker_variable_string,
        "interlocutor_variable_string", &platform_dialogue_context::interlocutor_variable_string,
        "set", &platform_dialogue_context::set,
        "remove", &platform_dialogue_context::remove,
        "set_conditional", &platform_dialogue_context::set_conditional,
        "evaluate_conditional", &platform_dialogue_context::evaluate_conditional );
    ccb["PlatformDialogueContext"] = sol::lua_nil;

    install_dialogue_table_api( lua, ccb, weak );

    sol::table presentation = lua.create_table();
    install_presentation_canvas_api( presentation, weak );
    install_presentation_prompt_apis( presentation, weak );
    ccb["presentation"] = std::move( presentation );
}
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
