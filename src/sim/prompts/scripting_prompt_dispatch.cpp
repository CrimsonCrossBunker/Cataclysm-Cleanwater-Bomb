#include "sim/prompts/prompt_port_registry.h"

#include <cstddef>

namespace ccb::sim::prompts
{

std::optional<ccb::protocol::world_coord> choose_scripting_map_square(
    const ccb::protocol::world_coord &center,
    const std::string &message,
    const bool allow_vertical )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_scripting_map_square( center, message, allow_vertical );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_scripting_visible_map_square(
    const std::string &message,
    const int range )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_scripting_visible_map_square( message, range );
        } );
    }
    return std::nullopt;
}

std::optional<std::pair<ccb::protocol::world_coord, ccb::protocol::world_coord>>
        choose_scripting_area(
            const ccb::protocol::world_coord &center,
            const std::string &message,
            const bool allow_vertical )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_scripting_area( center, message, allow_vertical );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_scripting_overmap_point(
    const std::string &message,
    const ccb::protocol::world_coord &center,
    const std::optional<int> &distance )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_scripting_overmap_point( message, center, distance );
        } );
    }
    return std::nullopt;
}

bool confirm_scripting_interaction( const char *const source, const std::string &message )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, message ) ) {
        return *ans;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_scripting_interaction( source, message );
        } );
    }
    return false;
}

std::optional<std::string> prompt_scripting_text_input(
    const char *const source, const PromptTextInputConfig &spec )
{
    bool handled = false;
    const std::string &prompt = spec.label.empty() ? spec.title : spec.label;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, spec.default_value, handled );
    if( handled ) {
        return scripted;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_scripting_text_input( source, spec );
        } );
    }
    return std::nullopt;
}

std::optional<int> prompt_scripting_number_input(
    const char *const source, const std::string &description, const int default_value )
{
    bool handled = false;
    std::optional<int> scripted = detail::try_scripted_int_input(
                                      source, description, static_cast<double>( default_value ),
                                      handled );
    if( handled ) {
        return scripted;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_scripting_number_input( source, description, default_value );
        } );
    }
    return std::nullopt;
}

int choose_scripting_menu(
    const char *const source,
    const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        return *chosen;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_scripting_menu( source, config, options );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

int choose_scripting_simple_menu(
    const char *const source,
    const std::string &title,
    const std::vector<std::string> &labels,
    const bool allow_cancel )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, {}, allow_cancel ) ) {
        return *chosen;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_scripting_simple_menu( source, title, labels, allow_cancel );
        } );
    }
    return detail::non_interactive_label_fallback( labels, allow_cancel );
}

void notify_scripting_popup( const char *const source, const std::string &message )
{
    if( detail::try_scripted_notify( source, message ) ) {
        return;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->notify_scripting_popup( source, message );
        } );
    }
}

void choose_scripting_inventory_item_into(
    Character &who,
    const std::string &title,
    const std::function<bool( const item_location & )> &filter,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->choose_scripting_inventory_item_into( who, title, filter, out_selected );
        } );
    }
}

void choose_scripting_inventory_items_into(
    Character &who,
    const std::string &title,
    const std::function<bool( const item_location & )> &filter,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->choose_scripting_inventory_items_into( who, title, filter, emit_selected );
        } );
    }
}

void choose_scripting_map_inventory_items_into(
    Character &who,
    const std::string &title,
    const std::vector<ccb::protocol::world_coord> &positions,
    const bool accessible,
    const bool multiple,
    const std::function<bool( const item_location & )> &filter,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->choose_scripting_map_inventory_items_into(
                who, title, positions, accessible, multiple, filter, emit_selected );
        } );
    }
}

void canvas_draw_rect_ui(
    const float x, const float y, const float w, const float h,
    const float r, const float g, const float b, const float a )
{
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->canvas_draw_rect_ui( x, y, w, h, r, g, b, a );
        } );
    }
}

void canvas_draw_text_ui(
    const float x, const float y, const std::string &value,
    const float r, const float g, const float b, const float a )
{
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->canvas_draw_text_ui( x, y, value, r, g, b, a );
        } );
    }
}

bool canvas_draw_sprite_ui(
    const std::string &id, const float x, const float y, const float w, const float h )
{
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->canvas_draw_sprite_ui( id, x, y, w, h );
        } );
    }
    return false;
}

bool canvas_draw_button_ui(
    const std::string &id, const std::string &label,
    const float x, const float y, const float w, const float h, const bool request_focus )
{
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->canvas_draw_button_ui( id, label, x, y, w, h, request_focus );
        } );
    }
    return false;
}

bool canvas_ui_available()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->canvas_ui_available();
        } );
    }
    return false;
}

bool run_platform_canvas_window_ui(
    const std::string &title,
    const int width,
    const int height,
    const bool allow_quit,
    const std::string &music_asset,
    const ScriptingCanvasFrameCallback &on_frame,
    const int fps )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->run_platform_canvas_window_ui(
                       title, width, height, allow_quit, music_asset, on_frame, fps );
        } );
    }
    return false;
}

void presentation_notice_ui( const char *const source, const std::string &message )
{
    if( detail::try_scripted_notify( source, message ) ) {
        return;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        detail::ui_call( [&]() {
            port->presentation_notice_ui( source, message );
        } );
    }
}

int presentation_notice_any_key_ui( const char *const source, const std::string &message )
{
    if( detail::try_scripted_notify( source, message ) ) {
        return 0;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->presentation_notice_any_key_ui( source, message );
        } );
    }
    return 0;
}

int presentation_notice_top_ui( const char *const source, const std::string &message )
{
    if( detail::try_scripted_notify( source, message ) ) {
        return 0;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->presentation_notice_top_ui( source, message );
        } );
    }
    return 0;
}

int presentation_notice_large_ui( const char *const source, const std::string &message )
{
    if( detail::try_scripted_notify( source, message ) ) {
        return 0;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->presentation_notice_large_ui( source, message );
        } );
    }
    return 0;
}

bool presentation_confirm_ui( const char *const source, const std::string &question )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, question ) ) {
        return *ans;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->presentation_confirm_ui( source, question );
        } );
    }
    return false;
}

int presentation_choose_ui(
    const char *const source,
    const std::string &prompt,
    const std::vector<ScriptingPresentationChoice> &choices )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = prompt;
        cfg.allow_cancel = true;
        std::vector<PromptMenuOption> opts;
        opts.reserve( choices.size() );
        for( std::size_t idx = 0; idx < choices.size(); ++idx ) {
            const ScriptingPresentationChoice &choice = choices[idx];
            if( !choice.description.empty() ) {
                cfg.desc_enabled = true;
            }
            std::string opt_id = choice.id.empty() ? std::to_string( idx ) : choice.id;
            opts.emplace_back(
                static_cast<int>( idx ), std::move( opt_id ), choice.label,
                choice.enabled, -1, choice.description );
        }
        const int chosen =
            detail::try_scripted_choose_menu( source, cfg, opts ).value_or( PROMPT_CANCEL );
        if( chosen < 0 || static_cast<std::size_t>( chosen ) >= choices.size() ||
            !choices[static_cast<std::size_t>( chosen )].enabled ) {
            return -1;
        }
        return chosen;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->presentation_choose_ui( source, prompt, choices );
        } );
    }
    return -1;
}

std::optional<std::string> presentation_input_text_ui(
    const char *const source,
    const std::string &prompt,
    const std::string &initial,
    const std::string &description,
    const int width,
    const int maximum,
    const bool only_digits )
{
    bool handled = false;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, initial, handled );
    if( handled ) {
        return scripted;
    }
    if( IScriptingPromptPort *const port = scripting_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->presentation_input_text_ui(
                       source, prompt, initial, description, width, maximum, only_digits );
        } );
    }
    return std::nullopt;
}

} // namespace ccb::sim::prompts
