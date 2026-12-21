#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

// ---------------------------------------------------------------------------
// Combat prompt port dispatchers
// ---------------------------------------------------------------------------

bool confirm_combat_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( ICombatPromptPort *const port = combat_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_combat_yn( source, msg );
        } );
    }
    return false;
}

void notify_combat_popup( const char *const source, const std::string &msg )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return;
    }
    if( ICombatPromptPort *const port = combat_prompt_port() ) {
        detail::ui_call( [&]() {
            port->notify_combat_popup( source, msg );
        } );
    }
}

int choose_combat_menu( const char *const source, const PromptMenuConfig &config,
                        const std::vector<PromptMenuOption> &options )
{
    if( const std::optional<int> chosen = detail::try_scripted_choose_menu( source, config,
                                          options ) ) {
        return *chosen;
    }
    if( ICombatPromptPort *const port = combat_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_combat_menu( source, config, options );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

int choose_combat_label( const char *const source, const std::string &title,
                         const std::vector<std::string> &labels, const bool allow_cancel )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, {}, allow_cancel ) ) {
        return *chosen;
    }
    if( ICombatPromptPort *const port = combat_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_combat_label( source, title, labels, allow_cancel );
        } );
    }
    return detail::non_interactive_label_fallback( labels, allow_cancel );
}

std::string prompt_combat_filter_text(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &identifier )
{
    bool handled = false;
    const std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, label, default_val, handled );
    if( handled ) {
        return scripted.value_or( std::string() );
    }
    if( ICombatPromptPort *const port = combat_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_combat_filter_text( source, width, default_val, label, identifier );
        } );
    }
    return default_val;
}

std::string prompt_slow_weapon_warning( const char *const source, const std::string &msg )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = msg;
        cfg.allow_cancel = true;
        const std::vector<PromptMenuOption> opts = {
            { 0, "YES", "Yes" },
            { 1, "NO", "No" },
            { 2, "IGNORE", "Ignore" }
        };
        const int chosen =
            detail::try_scripted_choose_menu( source, cfg, opts ).value_or( 1 );
        if( chosen == 0 ) {
            return "YES";
        }
        if( chosen == 2 ) {
            return "IGNORE";
        }
        return "NO";
    }
    if( ICombatPromptPort *const port = combat_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_slow_weapon_warning( source, msg );
        } );
    }
    return "NO";
}

void open_debug_mode_menu()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( ICombatPromptPort *const port = combat_prompt_port() ) {
            detail::ui_call( [&]() {
                port->open_debug_mode_menu();
            } );
        }
    }
}

void redraw_combat_ui()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( ICombatPromptPort *const port = combat_prompt_port() ) {
            detail::ui_call( [&]() {
                port->redraw_combat_ui();
            } );
        }
    }
}

// ---------------------------------------------------------------------------
// Movement prompt port dispatchers
// ---------------------------------------------------------------------------

bool confirm_movement_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_movement_yn( source, msg );
        } );
    }
    return false;
}

bool confirm_water_affect_items( const WaterAffectPromptData &data )
{
    if( const std::optional<bool> ans =
            detail::try_scripted_confirm_yn( "movement::water_affect_items", "Wet items?" ) ) {
        return *ans;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_water_affect_items( data );
        } );
    }
    return false;
}

bool confirm_non_hostile_melee( const NonHostileMeleePrompt &prompt,
                                const std::function<bool()> &still_distracted )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn(
                                            "movement::non_hostile_melee", prompt.critter_name ) ) {
        return *ans;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_non_hostile_melee( prompt, still_distracted );
        } );
    }
    return false;
}

std::optional<bool> query_reprogram_manhack_menu( const std::string &title,
        const std::string &opt_label )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = title;
        cfg.allow_cancel = true;
        const std::vector<PromptMenuOption> opts = {
            { 0, "REPROGRAM", opt_label },
            { 1, "STEP", "Step" }
        };
        const int chosen =
            detail::try_scripted_choose_menu( "movement::manhack", cfg, opts ).value_or( PROMPT_CANCEL );
        if( chosen == 0 ) {
            return true;
        }
        if( chosen == 1 ) {
            return false;
        }
        return std::nullopt;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->query_reprogram_manhack_menu( title, opt_label );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> select_movement_point(
    const ccb::protocol::world_coord &origin,
    const std::vector<ccb::protocol::world_coord> &pts, const bool up )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->select_movement_point( origin, pts, up );
        } );
    }
    return std::nullopt;
}

bool query_vertical_move_options(
    const std::string &title,
    const std::vector<VerticalPromptOptionView> &options,
    const std::function<bool()> &unchanged,
    const std::function<bool( const std::string & )> &char_confirm,
    const std::function<bool()> &resolve_unwield,
    VerticalPromptDecision &out_decision )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->query_vertical_move_options(
                       title, options, unchanged, char_confirm, resolve_unwield, out_decision );
        } );
    }
    return false;
}

std::optional<ccb::protocol::world_coord> prompt_push_direction( const std::string &msg )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_push_direction( msg );
        } );
    }
    return std::nullopt;
}

bool run_autopeek_prompt( const std::function<bool()> &look_around_fn )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->run_autopeek_prompt( look_around_fn );
        } );
    }
    return false;
}

std::optional<ccb::protocol::world_coord> choose_adjacent_point(
    const std::string &message, const bool allow_vertical )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IMovementPromptPort *const port = movement_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_adjacent_point( message, allow_vertical );
        } );
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------

} // namespace ccb::sim::prompts
