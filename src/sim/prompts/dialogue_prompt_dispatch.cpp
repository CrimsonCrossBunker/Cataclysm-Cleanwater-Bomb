#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

// ---------------------------------------------------------------------------
// Dialogue & multiplayer prompt port dispatchers
// ---------------------------------------------------------------------------

bool confirm_dialogue_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_dialogue_yn( source, msg );
        } );
    }
    return false;
}

void notify_dialogue_popup( const char *const source, const std::string &msg, const int flags )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        detail::ui_call( [&]() {
            port->notify_dialogue_popup( source, msg, flags );
        } );
    }
}

int choose_dialogue_menu(
    const char *const source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options,
    int *const out_selected, int *const out_fselected )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        if( *chosen != PROMPT_CANCEL ) {
            if( out_selected != nullptr ) {
                *out_selected = *chosen;
            }
            if( out_fselected != nullptr ) {
                *out_fselected = *chosen;
            }
        }
        return *chosen;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_dialogue_menu( source, config, options, out_selected, out_fselected );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

std::optional<std::string> prompt_dialogue_text(
    const char *const source, const PromptTextInputConfig &config )
{
    bool handled = false;
    const std::string &prompt = config.label.empty() ? config.description : config.label;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, config.default_value, handled );
    if( handled ) {
        return scripted;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_dialogue_text( source, config );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_dialogue_text(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc,
    const std::string &identifier, const bool draw_border )
{
    PromptTextInputConfig cfg;
    cfg.width = width;
    cfg.default_value = default_val;
    cfg.label = label;
    cfg.description = desc;
    cfg.identifier = identifier;
    cfg.draw_border = draw_border;
    cfg.prefer_imgui = true;
    return prompt_dialogue_text( source, cfg );
}

void show_dialogue_static_popup( const std::string &message, const bool on_top )
{
    if( detail::try_scripted_notify( "dialogue::static_popup", message ) ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        detail::ui_call( [&]() {
            port->show_dialogue_static_popup( message, on_top );
        } );
    }
}

std::optional<ccb::protocol::world_coord> prompt_dialogue_look_around(
    const bool center_on_player, const ccb::protocol::world_coord &center, const bool allow_z )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_dialogue_look_around( center_on_player, center, allow_z );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> prompt_dialogue_target_los(
    const ccb::protocol::world_coord &origin_abs, const int range )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_dialogue_target_los( origin_abs, range );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> prompt_dialogue_omt_point(
    const std::string &message, const ccb::protocol::world_coord &target_pos, const int distance )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_dialogue_omt_point( message, target_pos, distance );
        } );
    }
    return std::nullopt;
}

void show_dialogue_npc_om_path( npc &p )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
            detail::ui_call( [&]() {
                port->show_dialogue_npc_om_path( p );
            } );
        }
    }
}

bool confirm_mp_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_mp_yn( source, msg );
        } );
    }
    return false;
}

void notify_mp_popup( const char *const source, const std::string &msg )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        detail::ui_call( [&]() {
            port->notify_mp_popup( source, msg );
        } );
    }
}

int choose_mp_menu(
    const char *const source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options, int *const out_selected )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        if( out_selected != nullptr && *chosen != PROMPT_CANCEL ) {
            *out_selected = *chosen;
        }
        return *chosen;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_mp_menu( source, config, options, out_selected );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

std::optional<std::string> prompt_mp_text(
    const char *const source, const PromptTextInputConfig &config )
{
    bool handled = false;
    const std::string &prompt = config.title.empty() ? config.description : config.title;
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, config.default_value, handled );
    if( handled ) {
        return scripted;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_mp_text( source, config );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_mp_text(
    const char *const source, const int width, const std::string &title,
    const std::string &default_val, const std::string &desc )
{
    PromptTextInputConfig cfg;
    cfg.width = width;
    cfg.title = title;
    cfg.default_value = default_val;
    cfg.description = desc;
    cfg.prefer_imgui = true;
    return prompt_mp_text( source, cfg );
}

MpDialoguePromptResult prompt_mp_dialogue_choice(
    const bool is_computer,
    const bool is_not_conversation,
    const std::string &remote_name,
    const std::string &speaker_name,
    const std::vector<MpDialoguePromptOption> &options,
    const std::function<bool()> &is_actor_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk )
{
    IDialoguePromptPort *const port = dialogue_prompt_port();
    if( port == nullptr || active_scripted_prompt_driver() != nullptr ) {
        std::vector<PromptMenuOption> menu_opts;
        menu_opts.reserve( options.size() );
        for( std::size_t i = 0; i < options.size(); ++i ) {
            menu_opts.emplace_back(
                static_cast<int>( i ),
                std::to_string( i ),
                options[i].text,
                options[i].selectable );
        }
        PromptMenuConfig cfg;
        cfg.title = speaker_name;
        cfg.allow_cancel = true;
        const int chosen = choose_mp_menu( "mp_inventory_activity::dialogue_prompt", cfg, menu_opts );
        MpDialoguePromptResult res;
        if( chosen < 0 ||
            static_cast<std::size_t>( chosen ) >= options.size() ||
            !options[static_cast<std::size_t>( chosen )].selectable ||
            ( confirm_option_risk && !confirm_option_risk( static_cast<std::size_t>( chosen ) ) ) ) {
            res.cancelled = true;
            return res;
        }
        res.cancelled = false;
        res.selected_index = static_cast<std::size_t>( chosen );
        return res;
    }
    return detail::ui_call( [&]() {
        return port->prompt_mp_dialogue_choice(
                   is_computer, is_not_conversation, remote_name, speaker_name,
                   options, is_actor_dead, confirm_option_risk );
    } );
}

void pick_dialogue_map_item_into(
    Character &guy,
    const std::string &title,
    const ccb::protocol::world_coord &center,
    const int min_radius,
    const int max_radius,
    const bool accessible,
    const std::function<bool( const item_location & )> &filter,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        detail::ui_call( [&]() {
            port->pick_dialogue_map_item_into(
                guy, title, center, min_radius, max_radius, accessible, filter, out_selected );
        } );
    }
}

void multipick_dialogue_map_items_into(
    Character &guy,
    const std::string &title,
    const ccb::protocol::world_coord &center,
    const int min_radius,
    const int max_radius,
    const bool accessible,
    const std::function<bool( const item_location & )> &filter,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        detail::ui_call( [&]() {
            port->multipick_dialogue_map_items_into(
                guy, title, center, min_radius, max_radius, accessible, filter, emit_selected );
        } );
    }
}

// ---------------------------------------------------------------------------

} // namespace ccb::sim::prompts
