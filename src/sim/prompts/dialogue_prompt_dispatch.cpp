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
        return port->confirm_dialogue_yn( source, msg );
    }
    return false;
}

void notify_dialogue_popup( const char *const source, const std::string &msg, const int flags )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        port->notify_dialogue_popup( source, msg, flags );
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
        return port->choose_dialogue_menu( source, config, options, out_selected, out_fselected );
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
        return port->prompt_dialogue_text( source, config );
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
        port->show_dialogue_static_popup( message, on_top );
    }
}

std::optional<ccb::protocol::world_coord> prompt_dialogue_look_around(
    const bool center_on_player, const ccb::protocol::world_coord &center, const bool allow_z )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return port->prompt_dialogue_look_around( center_on_player, center, allow_z );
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
        return port->prompt_dialogue_target_los( origin_abs, range );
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
        return port->prompt_dialogue_omt_point( message, target_pos, distance );
    }
    return std::nullopt;
}

void show_dialogue_npc_om_path( npc &p )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
            port->show_dialogue_npc_om_path( p );
        }
    }
}

bool confirm_mp_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return port->confirm_mp_yn( source, msg );
    }
    return false;
}

void notify_mp_popup( const char *const source, const std::string &msg )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        port->notify_mp_popup( source, msg );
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
        return port->choose_mp_menu( source, config, options, out_selected );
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
        return port->prompt_mp_text( source, config );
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

MpDialoguePromptResult run_mp_dialogue_prompt_ui(
    const DialogueSessionId session_id,
    const std::string &speaker_name,
    const std::vector<MpDialoguePromptOption> &options,
    const std::function<bool()> &is_actor_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk )
{
    if( session_id == 0 || active_scripted_prompt_driver() != nullptr ) {
        MpDialoguePromptResult res;
        res.cancelled = true;
        return res;
    }
    if( IDialoguePromptPort *const port = dialogue_prompt_port() ) {
        return port->run_mp_dialogue_prompt_ui(
                   session_id, speaker_name, options, is_actor_dead, confirm_option_risk );
    }
    MpDialoguePromptResult res;
    res.cancelled = true;
    return res;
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
        port->pick_dialogue_map_item_into(
            guy, title, center, min_radius, max_radius, accessible, filter, out_selected );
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
        port->multipick_dialogue_map_items_into(
            guy, title, center, min_radius, max_radius, accessible, filter, emit_selected );
    }
}

// ---------------------------------------------------------------------------

} // namespace ccb::sim::prompts
