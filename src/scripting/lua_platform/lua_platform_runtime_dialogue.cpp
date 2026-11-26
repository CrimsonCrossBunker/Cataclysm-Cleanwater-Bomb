#include <coordinates.h>
extern "C" {
#include <lua.h>
}
#include <lua_platform_handle.h>
#include <lua_platform_hooks.h>
#include <lua_platform_runtime.h>
#include <point.h>
#include <translation.h>
#include <cstddef>
#include <exception>
#include <functional>
#include <initializer_list>
#include <map>
#include <ostream>
#include <unordered_map>

#include "lua_platform_runtime_internal.h"

#include "lua_platform_sol.h"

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

#include "cata_scope_helpers.h"
#include "catacharset.h"
#include "core/ui_prompt_hook.h"
#include "debug.h"
#include "dialogue.h"
#include "mission_dialogue.h"
#include "dialogue_helpers.h"
#include "item_category.h"
#include "itype.h"
#include "lua_platform_bindings_coords.h"
// Sol instantiates the bound member signatures, which need the complete ID type.
#include "lua_platform_bindings_values.h" // IWYU pragma: keep
#include "lua_platform_canvas.h"
#include "lua_platform_dialogue.h"
#include "lua_platform_npc_services.h"
#include "math_parser_diag_value.h"
#include "npc_opinion.h"
#include "scripting/lua_platform/rt_dialogue/dialogue_ui_bridge.h"
#include "sounds.h"
#include "talker.h"
#include "type_id.h"

#include "scripting/lua_platform/rt_dialogue/rt_dialogue_internal.h"

namespace cata::lua_platform
{
using namespace rt_dialogue_detail;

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

    const auto require_presentation = [weak]() {
        require_live_runtime( weak, "Platform presentation" );
        if( !runtime_callback_is_active( weak ) ) {
            throw std::runtime_error(
                "Platform presentation is only available inside a runtime callback" );
        }
    };
    sol::table presentation = lua.create_table();
    presentation.set_function( "canvas", [weak, require_presentation](
    const sol::table & options, sol::protected_function draw ) {
        require_presentation();
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "Platform canvas requires a ready world" );
        }
        const std::string title = options.get_or( "title", std::string( "Canvas" ) );
        require_presentation_text( title, "canvas title", 256 );
        const int width = canvas_dimension( options, "width", 960 );
        const int height = canvas_dimension( options, "height", 720 );
        if( width < 1 || width > 2048 || height < 1 || height > 2048 || !draw.valid() ) {
            throw std::invalid_argument( "canvas requires a callback and dimensions within 1..2048" );
        }
        const bool allow_quit = options.get_or( "allow_quit", true );
        const std::string music = options.get_or( "music", std::string() );
        const std::string asset = music.empty() ? std::string() :
                                  presentation_asset_path( *owner, music );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            ( void )allow_quit;
            ( void )asset;
            return false;
        }
        if( !canvas_ui_available() ) {
            return false;
        }
        static bool canvas_open = false;
        if( canvas_open ) {
            throw std::runtime_error( "Platform canvases cannot be nested" );
        }
        const restore_on_out_of_scope<bool> restore_open( canvas_open );
        canvas_open = true;
        const std::size_t generation = detail::active_world_generation;
        return run_platform_canvas_window_ui(
                   title, width, height, allow_quit, asset,
                   [&owner, generation, &draw]( const std::shared_ptr<platform_canvas_context> &frame,
        bool & keep_open, std::string & error_message ) {
            if( !owner->world_is_ready || generation != detail::active_world_generation ) {
                error_message = "stale Platform canvas world";
                keep_open = false;
                return;
            }
            detail::callback_scope callback_scope( *owner );
            const sol::protected_function_result result = draw( frame );
            if( !result.valid() ) {
                const sol::error error = result;
                error_message = error.what();
                keep_open = false;
            } else if( !frame->is_open() ) {
                keep_open = false;
            }
        } );
    } );
    presentation.set_function( "play_sound", [weak, require_presentation](
    const std::string & file, const sol::optional<int> &volume ) {
        require_presentation();
        const int loudness = volume.value_or( 100 );
        if( loudness < 0 || loudness > 128 ) {
            throw std::invalid_argument( "presentation sound volume must be within 0..128" );
        }
        sfx::play_sound_file( presentation_asset_path( *weak.lock(), file ), loudness, true );
    } );
    presentation.set_function( "notice", [require_presentation]( const std::string & message ) {
        require_presentation();
        require_presentation_text( message, "notice" );
        if( !ccb::core::try_headless_notify_popup( "lua_platform_runtime_dialogue::notice", message ) ) {
            presentation_notice_ui( message );
        }
    } );
    presentation.set_function( "notice_any_key", [require_presentation](
    const std::string & message ) {
        require_presentation();
        require_presentation_text( message, "any-key notice" );
        if( ccb::core::try_headless_notify_popup(
                "lua_platform_runtime_dialogue::notice_any_key", message ) ) {
            return UNKNOWN_UNICODE;
        }
        return presentation_notice_any_key_ui( message );
    } );
    presentation.set_function( "notice_top", [require_presentation](
    const std::string & message ) {
        require_presentation();
        require_presentation_text( message, "top notice" );
        if( ccb::core::try_headless_notify_popup(
                "lua_platform_runtime_dialogue::notice_top", message ) ) {
            return UNKNOWN_UNICODE;
        }
        return presentation_notice_top_ui( message );
    } );
    presentation.set_function( "notice_large", [require_presentation](
    const std::string & message ) {
        require_presentation();
        require_presentation_text( message, "large notice" );
        if( ccb::core::try_headless_notify_popup(
                "lua_platform_runtime_dialogue::notice_large", message ) ) {
            return UNKNOWN_UNICODE;
        }
        return presentation_notice_large_ui( message );
    } );
    presentation.set_function( "confirm", [require_presentation]( const std::string & question ) {
        require_presentation();
        require_presentation_text( question, "confirmation question" );
        if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "lua_platform_runtime_dialogue::confirm", question ) ) {
            return *ans;
        }
        return presentation_confirm_ui( question );
    } );
    presentation.set_function( "choose", [require_presentation](
    sol::this_state state, const std::string & prompt, const sol::table & entries ) {
        require_presentation();
        require_presentation_text( prompt, "choice prompt" );
        const std::vector<presentation_choice_ui_entry> choices =
            presentation_choices_from_lua( entries );
        sol::state_view lua_state( state );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( choices.size() );
            for( std::size_t index = 0; index < choices.size(); ++index ) {
                options.push_back( {
                    static_cast<int>( index ),
                    choices[index].id,
                    choices[index].label,
                    choices[index].enabled
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "lua_platform_runtime_dialogue::choose", prompt, options, true ) ) {
                if( *chosen >= 0 && static_cast<std::size_t>( *chosen ) < choices.size() &&
                    choices[static_cast<std::size_t>( *chosen )].enabled ) {
                    return sol::make_object( lua_state,
                                             choices[static_cast<std::size_t>( *chosen )].id );
                }
            }
            return sol::make_object( lua_state, sol::lua_nil );
        }
        const int selected = presentation_choose_ui( prompt, choices );
        if( selected < 0 || static_cast<std::size_t>( selected ) >= choices.size() ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, choices[selected].id );
    } );
    presentation.set_function( "input_text", [require_presentation](
                                   sol::this_state state, const std::string & prompt,
    const sol::optional<sol::table> &options ) {
        require_presentation();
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
        if( ccb::core::has_active_ui_prompt_hook() ) {
            if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                    "lua_platform_runtime_dialogue::input_text", prompt, initial ) ) {
                return sol::make_object( lua_state, *res );
            }
            return sol::make_object( lua_state, sol::lua_nil );
        }
        const std::optional<std::string> entered = presentation_input_text_ui(
                prompt, initial, description,
                static_cast<int>( width ), static_cast<int>( maximum ), only_digits );
        if( !entered ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, *entered );
    } );
    ccb["presentation"] = std::move( presentation );

}
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
