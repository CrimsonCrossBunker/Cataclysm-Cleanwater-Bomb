#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

// ---------------------------------------------------------------------------
// Gameplay prompt port dispatchers
// ---------------------------------------------------------------------------

ScopedGameplayStatusPopup::ScopedGameplayStatusPopup()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            handle_ = detail::ui_call( [&]() {
                return port->make_status_popup();
            } );
        }
    }
}

ScopedGameplayStatusPopup::~ScopedGameplayStatusPopup()
{
    if( handle_ ) {
        detail::ui_call( [&]() {
            handle_.reset();
        } );
    }
}

void ScopedGameplayStatusPopup::update( const std::string &msg, const bool pump_events )
{
    if( handle_ ) {
        detail::ui_call( [&]() {
            handle_->update( msg, pump_events );
        } );
    }
}

ScopedGameplayDeathcamPopup::ScopedGameplayDeathcamPopup( const std::string &msg )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            handle_ = detail::ui_call( [&]() {
                return port->make_deathcam_popup( msg );
            } );
        }
    }
}

ScopedGameplayDeathcamPopup::~ScopedGameplayDeathcamPopup()
{
    if( handle_ ) {
        detail::ui_call( [&]() {
            handle_.reset();
        } );
    }
}

ScopedGameplayWorldGenWait::ScopedGameplayWorldGenWait( const std::string &msg )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            handle_ = detail::ui_call( [&]() {
                return port->make_world_gen_wait( msg );
            } );
        }
    }
}

ScopedGameplayWorldGenWait::~ScopedGameplayWorldGenWait()
{
    if( handle_ ) {
        detail::ui_call( [&]() {
            handle_.reset();
        } );
    }
}

bool confirm_gameplay_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = detail::try_scripted_confirm_yn( source, msg ) ) {
        return *ans;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_gameplay_yn( source, msg );
        } );
    }
    return false;
}

int confirm_gameplay_ynq( const char *const source, const std::string &msg )
{
    if( const std::optional<int> ans = detail::try_scripted_confirm_ynq( source, msg ) ) {
        return *ans;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->confirm_gameplay_ynq( source, msg );
        } );
    }
    return 2;
}

bool notify_gameplay_popup( const char *const source, const std::string &msg, const int flags )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return true;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->notify_gameplay_popup( source, msg, flags );
        } );
    }
    return true;
}

bool notify_gameplay_popup_getkey( const char *const source, const std::string &msg )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return true;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->notify_gameplay_popup_getkey( source, msg );
        } );
    }
    return true;
}

bool notify_gameplay_popup_ontop( const char *const source, const std::string &msg )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return true;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->notify_gameplay_popup_ontop( source, msg );
        } );
    }
    return true;
}

int choose_gameplay_menu(
    const char *const source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options,
    int *const out_selected, std::string *const out_ret_act )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        if( *chosen == PROMPT_CANCEL ) {
            if( out_ret_act != nullptr ) {
                *out_ret_act = "CANCEL";
            }
            return PROMPT_CANCEL;
        }
        if( out_selected != nullptr ) {
            *out_selected = *chosen;
        }
        if( out_ret_act != nullptr ) {
            *out_ret_act = "CONFIRM";
        }
        return *chosen;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_gameplay_menu( source, config, options, out_selected, out_ret_act );
        } );
    }
    const int fallback = detail::non_interactive_menu_fallback( config, options );
    if( out_ret_act != nullptr ) {
        *out_ret_act = ( fallback == PROMPT_CANCEL ) ? "CANCEL" : "CONFIRM";
    }
    return fallback;
}

int choose_gameplay_label(
    const char *const source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<std::string> &ids, const bool allow_cancel )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, ids, allow_cancel ) ) {
        return *chosen;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_gameplay_label( source, title, labels, ids, allow_cancel );
        } );
    }
    return detail::non_interactive_label_fallback( labels, allow_cancel );
}

int choose_gameplay_point_menu(
    const char *const source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<ccb::protocol::world_coord> &locations )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_labels( source, title, labels, {}, true ) ) {
        return *chosen;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_gameplay_point_menu( source, title, labels, locations );
        } );
    }
    return detail::non_interactive_label_fallback( labels, true );
}

int choose_gameplay_point_menu(
    const char *const source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options,
    const std::vector<ccb::protocol::world_coord> &locations )
{
    if( const std::optional<int> chosen =
            detail::try_scripted_choose_menu( source, config, options ) ) {
        return *chosen;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_gameplay_point_menu( source, config, options, locations );
        } );
    }
    return detail::non_interactive_menu_fallback( config, options );
}

std::optional<int> prompt_gameplay_int(
    const char *const source, const std::string &title, const int default_val,
    const int width, const std::string &desc )
{
    bool handled = false;
    const std::string &prompt = desc.empty() ? title : desc;
    std::optional<int> scripted = detail::try_scripted_int_input(
                                      source, prompt, static_cast<double>( default_val ), handled );
    if( handled ) {
        return scripted;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_gameplay_int( source, title, default_val, width, desc );
        } );
    }
    return std::nullopt;
}

std::optional<int> prompt_gameplay_int_labeled(
    const char *const source, const int width, const int default_val,
    const std::string &label, const std::string &desc )
{
    bool handled = false;
    const std::string &prompt = desc.empty() ? label : desc;
    std::optional<int> scripted = detail::try_scripted_int_input(
                                      source, prompt, static_cast<double>( default_val ), handled );
    if( handled ) {
        return scripted;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_gameplay_int_labeled( source, width, default_val, label, desc );
        } );
    }
    return std::nullopt;
}

std::optional<int> prompt_gameplay_query_int(
    const char *const source, const std::string &msg,
    const bool show_default, const int default_val )
{
    bool handled = false;
    std::optional<int> scripted = detail::try_scripted_int_input(
                                      source, msg, static_cast<double>( default_val ), handled );
    if( handled ) {
        return scripted;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_gameplay_query_int( source, msg, show_default, default_val );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_gameplay_text(
    const char *const source, const PromptTextInputConfig &config )
{
    bool handled = false;
    const std::string &prompt = !config.description.empty()
                                ? config.description
                                : ( config.label.empty() ? config.title : config.label );
    std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, prompt, config.default_value, handled );
    if( handled ) {
        return scripted;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_gameplay_text( source, config );
        } );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_gameplay_text(
    const char *const source, const std::string &title,
    const std::string &default_val, const int width,
    const std::string &desc, const int max_length, const bool only_digits )
{
    PromptTextInputConfig cfg;
    cfg.title = title;
    cfg.default_value = default_val;
    cfg.width = width;
    cfg.description = desc;
    cfg.max_length = max_length;
    cfg.only_digits = only_digits;
    cfg.prefer_imgui = false;
    return prompt_gameplay_text( source, cfg );
}

std::optional<std::string> prompt_gameplay_text_imgui(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc,
    const std::string &identifier, const int max_length,
    const bool only_digits, const bool desc_monofont )
{
    PromptTextInputConfig cfg;
    cfg.width = width;
    cfg.default_value = default_val;
    cfg.label = label;
    cfg.description = desc;
    cfg.identifier = identifier;
    cfg.max_length = max_length;
    cfg.only_digits = only_digits;
    cfg.desc_monofont = desc_monofont;
    cfg.prefer_imgui = true;
    return prompt_gameplay_text( source, cfg );
}

int prompt_gameplay_getkey( const char *const source, const std::string &msg )
{
    bool handled = false;
    const std::optional<std::string> scripted =
        detail::try_scripted_text_input( source, msg, {}, handled );
    if( handled ) {
        if( scripted.has_value() && !scripted->empty() ) {
            return static_cast<int>( static_cast<unsigned char>( ( *scripted )[0] ) );
        }
        return 0;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_gameplay_getkey( source, msg );
        } );
    }
    return 0;
}

int prompt_terminal_ynq(
    const char *const source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal )
{
    if( const std::optional<int> ans =
            detail::try_scripted_confirm_ynq( source, formatted_text ) ) {
        return *ans;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_terminal_ynq( source, formatted_text, print_prompt, redraw_terminal );
        } );
    }
    return 2;
}

bool wait_terminal_any_key(
    const char *const source, const std::string &msg,
    const std::function<void()> &redraw_terminal )
{
    if( detail::try_scripted_notify( source, msg ) ) {
        return true;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->wait_terminal_any_key( source, msg, redraw_terminal );
        } );
    }
    return true;
}

std::optional<ccb::protocol::world_coord> prompt_gameplay_omt_point(
    const std::string &message, const int z_level )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_gameplay_omt_point( message, z_level );
        } );
    }
    return std::nullopt;
}

void wait_gameplay_any_key()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->wait_gameplay_any_key();
            } );
        }
    }
}

std::string prompt_cancel_activity_or_ignore(
    const std::string &text, const std::string &stop_phrase )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = text + " " + stop_phrase;
        cfg.allow_cancel = false;
        const std::vector<PromptMenuOption> opts = {
            { 0, "YES", "Yes" },
            { 1, "NO", "No" },
            { 2, "MANAGER", "Manager" },
            { 3, "IGNORE", "Ignore" }
        };
        const int chosen = detail::try_scripted_choose_menu(
                               "gameplay::cancel_activity_or_ignore_query", cfg, opts ).value_or( 1 );
        if( chosen == 0 ) {
            return "YES";
        }
        if( chosen == 2 ) {
            return "MANAGER";
        }
        if( chosen == 3 ) {
            return "IGNORE";
        }
        return "NO";
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->prompt_cancel_activity_or_ignore( text, stop_phrase );
        } );
    }
    return "NO";
}

void prompt_portal_storm_ack( const std::string &text )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        PromptMenuConfig cfg;
        cfg.title = text;
        cfg.allow_cancel = false;
        const std::vector<PromptMenuOption> opts = {
            { 0, "YES0", "Yes" },
            { 1, "YES1", "Yes" },
            { 2, "YES2", "Yes" }
        };
        ( void )detail::try_scripted_choose_menu( "gameplay::portal_storm_query", cfg, opts );
        return;
    }
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        detail::ui_call( [&]() {
            port->prompt_portal_storm_ack( text );
        } );
    }
}

void with_gameplay_static_popup(
    const std::string &msg, const std::function<void()> &fn,
    const bool on_top, const bool wait_msg )
{
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        detail::ui_call( [&]() {
            port->with_gameplay_static_popup( msg, fn, on_top, wait_msg );
        } );
        return;
    }
    if( fn ) {
        fn();
    }
}

void show_gameplay_wait_spinner( const std::string &msg )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->show_gameplay_wait_spinner( msg );
            } );
        }
    }
}

void show_gameplay_scrollable_text( const std::string &title, const std::string &text )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->show_gameplay_scrollable_text( title, text );
            } );
        }
    }
}

void copy_text_to_clipboard( const std::string &text )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->copy_text_to_clipboard( text );
            } );
        }
    }
}

void redraw_gameplay_ui()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->redraw_gameplay_ui();
            } );
        }
    }
}

void redraw_invalidated_gameplay_ui()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->redraw_invalidated_gameplay_ui();
            } );
        }
    }
}

int gameplay_ui_stack_depth()
{
    if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->gameplay_ui_stack_depth();
        } );
    }
    return 0;
}

void show_messages_dialog_view(
    const std::vector<GameplayMessageView> &history_newest_first,
    const std::vector<std::pair<int, const char *>> &msg_types,
    const bool log_from_top )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayPromptPort *const port = gameplay_prompt_port() ) {
            detail::ui_call( [&]() {
                port->show_messages_dialog_view( history_newest_first, msg_types, log_from_top );
            } );
        }
    }
}

} // namespace ccb::sim::prompts
