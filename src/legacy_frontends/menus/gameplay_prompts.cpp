#include "legacy_frontends/menus/gameplay_prompts.h"

#include <climits>
#include <cmath>
#include <cstddef>

#include "avatar.h"
#if defined(TILES)
    #include "legacy_frontends/imgui/cata_imgui.h"
#endif
#include "color.h"
#include "cursesdef.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/input_popup.h"
#include "options.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "overmap_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "rng.h"
#include "string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"

game_frontend_windows::game_frontend_windows() = default;
game_frontend_windows::~game_frontend_windows() = default;

namespace ccb::legacy_frontends::menus
{

bool is_gameplay_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

bool confirm_gameplay_yn( const char *source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

int confirm_gameplay_ynq( const char *source, const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        ccb::core::ui_prompt_call call;
        call.kind = ccb::core::ui_prompt_kind::confirm_ynq;
        call.source = source;
        call.message = msg;
        call.allow_cancel = true;
        call.options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "QUIT", _( "Quit" ), true }
        };
        const ccb::core::ui_prompt_decision dec = ccb::core::dispatch_ui_prompt( call );
        if( dec.handled ) {
            if( dec.cancelled || dec.selected_id == "QUIT" || dec.selected_retval == 2 ) {
                return 2;
            }
            if( dec.selected_id == "NO" || dec.selected_retval == 1 ) {
                return 1;
            }
            if( dec.accepted || dec.selected_id == "YES" || dec.selected_retval == 0 ) {
                return 0;
            }
            return 2;
        }
    }
    return static_cast<int>( query_ynq( "%s", msg ) );
}

bool notify_gameplay_popup( const char *source, const std::string &msg, const int flags )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        return true;
    }
    popup( msg, static_cast<PopupFlags>( flags ) );
    return false;
}

bool notify_gameplay_popup_getkey( const char *source, const std::string &msg )
{
    return notify_gameplay_popup( source, msg, static_cast<int>( PF_GET_KEY ) );
}

bool notify_gameplay_popup_ontop( const char *source, const std::string &msg )
{
    return notify_gameplay_popup( source, msg, static_cast<int>( PF_ON_TOP ) );
}

int choose_gameplay_menu( const char *source, const gameplay_menu_config &config,
                          const std::vector<gameplay_menu_option> &options,
                          int *out_selected,
                          std::string *out_ret_act )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> hook_opts;
        hook_opts.reserve( options.size() );
        for( const gameplay_menu_option &opt : options ) {
            hook_opts.push_back( { opt.retval, opt.id, opt.label, opt.enabled } );
        }
        const std::string &prompt = config.title.empty() ? config.text : config.title;
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                source, prompt, hook_opts, config.allow_cancel ) ) {
            const bool valid = std::any_of( hook_opts.begin(), hook_opts.end(),
            [&chosen]( const ccb::core::ui_prompt_option & opt ) {
                return opt.enabled && opt.retval == *chosen;
            } );
            if( valid ) {
                if( out_selected != nullptr ) {
                    *out_selected = *chosen;
                }
                if( out_ret_act != nullptr ) {
                    *out_ret_act = "CONFIRM";
                }
                return *chosen;
            }
        }
        if( out_ret_act != nullptr ) {
            *out_ret_act = "CANCEL";
        }
        return GAMEPLAY_PROMPT_CANCEL;
    }

    uilist menu;
    menu.allow_cancel = config.allow_cancel;
    menu.allow_anykey = config.allow_anykey;
    menu.desc_enabled = config.desc_enabled;
    menu.hilight_disabled = config.hilight_disabled;
    if( !config.title.empty() ) {
        menu.title = config.title;
    }
    if( !config.text.empty() ) {
        menu.text = config.text;
    }
    if( !config.input_category.empty() ) {
        menu.input_category = config.input_category;
    }
    if( config.initial_selected > 0 ) {
        menu.selected = config.initial_selected;
        menu.fselected = config.initial_selected;
    }
    for( const gameplay_menu_option &opt : options ) {
        const int hotkey = opt.hotkey < 0 ? MENU_AUTOASSIGN : opt.hotkey;
        if( !opt.binding.empty() && !config.input_category.empty() ) {
            const auto keys = input_context( config.input_category ).keys_bound_to( opt.binding, 1 );
            menu.additional_actions.emplace_back( opt.binding, translation() );
            menu.entries.emplace_back( opt.retval, opt.enabled,
                                       keys.empty() ? input_event() : keys.front(),
                                       opt.label, opt.desc );
        } else if( opt.header_yellow ) {
            uilist_entry header( opt.retval, opt.enabled, hotkey, opt.label, c_yellow, c_yellow );
            header.force_color = true;
            menu.entries.push_back( header );
        } else if( opt.use_empty_input_event ) {
            menu.addentry_col( opt.retval, opt.enabled, input_event(), opt.label, opt.col2, opt.desc );
        } else if( opt.desc.empty() && opt.col2.empty() ) {
            menu.addentry( opt.retval, opt.enabled, hotkey, opt.label );
        } else {
            menu.addentry_desc( opt.retval, opt.enabled, hotkey, opt.label, opt.desc );
            if( !opt.col2.empty() && !menu.entries.empty() ) {
                menu.entries.back().ctxt = opt.col2;
            }
        }
    }
    ui_manager::redraw();
    menu.query();
    if( out_selected != nullptr ) {
        *out_selected = menu.selected;
    }
    if( out_ret_act != nullptr ) {
        *out_ret_act = menu.ret_act;
    }
    return menu.ret == UILIST_CANCEL ? GAMEPLAY_PROMPT_CANCEL : menu.ret;
}

int choose_gameplay_label( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids,
                           const bool allow_cancel )
{
    std::vector<gameplay_menu_option> opts;
    opts.reserve( labels.size() );
    for( std::size_t i = 0; i < labels.size(); ++i ) {
        const std::string opt_id = i < ids.size() ? ids[i] : std::to_string( i );
        opts.emplace_back( static_cast<int>( i ), opt_id, labels[i], true );
    }
    gameplay_menu_config cfg;
    cfg.title = title;
    cfg.text = title;
    cfg.allow_cancel = allow_cancel;
    return choose_gameplay_menu( source, cfg, opts );
}

std::optional<int> prompt_gameplay_int(
    const char *source, const std::string &title, const int default_val,
    const int width, const std::string &desc )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? title : desc;
        if( const std::optional<double> val = ccb::core::try_headless_number_input(
                source, prompt, static_cast<double>( default_val ) ) ) {
            return static_cast<int>( *val );
        }
        return std::nullopt;
    }
    number_input_popup<int> popup( width, default_val, title );
    if( !desc.empty() ) {
        popup.set_description( desc );
    }
    const int ret = popup.query();
    if( popup.cancelled() ) {
        return std::nullopt;
    }
    return ret;
}

std::optional<int> prompt_gameplay_int_labeled(
    const char *source, const int width, const int default_val,
    const std::string &label, const std::string &desc )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? label : desc;
        if( const std::optional<double> val = ccb::core::try_headless_number_input(
                source, prompt, static_cast<double>( default_val ) ) ) {
            return static_cast<int>( *val );
        }
        return std::nullopt;
    }
    number_input_popup<int> popup( width, default_val );
    popup.set_label( label );
    if( !desc.empty() ) {
        popup.set_description( desc );
    }
    const int ret = popup.query();
    if( popup.cancelled() ) {
        return std::nullopt;
    }
    return ret;
}

std::optional<std::string> prompt_gameplay_text_imgui(
    const char *source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc,
    const std::string &identifier, const int max_length,
    const bool only_digits, const bool desc_monofont )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? label : desc;
        return ccb::core::try_headless_text_input( source, prompt, default_val );
    }
    string_input_popup_imgui popup( width, default_val, label );
    if( !desc.empty() ) {
        if( desc_monofont ) {
            popup.set_description( desc, c_white, true );
        } else {
            popup.set_description( desc );
        }
    }
    if( !identifier.empty() ) {
        popup.set_identifier( identifier );
    }
    if( max_length > 0 ) {
        popup.set_max_input_length( max_length );
    }
    ( void )only_digits;
    const std::string res = popup.query();
    if( popup.cancelled() ) {
        return std::nullopt;
    }
    return res;
}

std::optional<std::string> prompt_gameplay_text(
    const char *source, const std::string &title,
    const std::string &default_val, const int width,
    const std::string &desc, const int max_length,
    const bool only_digits )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? title : desc;
        return ccb::core::try_headless_text_input( source, prompt, default_val );
    }
    string_input_popup popup;
    if( !title.empty() ) {
        popup.title( title );
    }
    if( !desc.empty() ) {
        popup.description( desc );
    }
    popup.width( width );
    if( !default_val.empty() ) {
        popup.text( default_val );
    }
    if( max_length > 0 ) {
        popup.max_length( max_length );
    }
    if( only_digits ) {
        popup.only_digits( true );
    }
    const std::string res = popup.query_string();
    if( popup.canceled() ) {
        return std::nullopt;
    }
    return res;
}

int prompt_gameplay_getkey( const char *source, const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                source, msg ) ) {
            if( !input->empty() ) {
                return static_cast<int>( static_cast<unsigned char>( ( *input )[0] ) );
            }
        }
        return 0;
    }
    return popup_getkey( "%s", msg );
}

int prompt_terminal_ynq(
    const char *source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        ccb::core::ui_prompt_call call;
        call.kind = ccb::core::ui_prompt_kind::confirm_ynq;
        call.source = source;
        call.message = formatted_text;
        call.allow_cancel = true;
        call.options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "QUIT", _( "Quit" ), true }
        };
        const ccb::core::ui_prompt_decision dec = ccb::core::dispatch_ui_prompt( call );
        if( dec.handled ) {
            if( dec.cancelled || dec.selected_id == "QUIT" || dec.selected_retval == 2 ) {
                return 2;
            }
            if( dec.selected_id == "NO" || dec.selected_retval == 1 ) {
                return 1;
            }
            if( dec.accepted || dec.selected_id == "YES" || dec.selected_retval == 0 ) {
                return 0;
            }
            return 2;
        }
    }

    const bool force_uc = get_option<bool>( "FORCE_CAPITAL_YN" );
    const auto &allow_key = force_uc ? input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;
    input_context ctxt( "YESNOQUIT", keyboard_mode::keycode );
    ctxt.register_action( "YES" );
    ctxt.register_action( "NO" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    const std::string prompt_line = string_format(
                                        force_uc && !is_keycode_mode_supported()
                                        ? pgettext( "query_ynq", "%s %s, %s, %s (Case sensitive)" )
                                        : pgettext( "query_ynq", "%s %s, %s, %s" ),
                                        formatted_text,
                                        ctxt.describe_key_and_name( "YES", allow_key ),
                                        ctxt.describe_key_and_name( "NO", allow_key ),
                                        ctxt.describe_key_and_name( "QUIT", allow_key ) );
    print_prompt( prompt_line );

    while( true ) {
        redraw_terminal();
        const std::string action = ctxt.handle_input();
        if( allow_key( ctxt.get_raw_input() ) ) {
            if( action == "YES" ) {
                return 0;
            }
            if( action == "NO" ) {
                return 1;
            }
            if( action == "QUIT" ) {
                return 2;
            }
        }
    }
}

bool wait_terminal_any_key( const char *source, const std::string &msg,
                            const std::function<void()> &redraw_terminal )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        return true;
    }
    redraw_terminal();
    inp_mngr.wait_for_any_key();
    return true;
}

std::optional<tripoint_abs_omt> prompt_gameplay_omt_point(
    const std::string &message, const int z_level )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    const tripoint_abs_omt picked( ui::omap::choose_point( message, z_level ) );
    if( picked.is_invalid() ) {
        return std::nullopt;
    }
    return picked;
}

std::optional<int> prompt_gameplay_query_int(
    const char *source, const std::string &msg, const bool show_default,
    const int default_val )
{
    int val = default_val;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<double> num = ccb::core::try_headless_number_input(
                source, msg, static_cast<double>( default_val ) ) ) {
            if( std::isfinite( *num ) && *num >= static_cast<double>( INT_MIN ) &&
                *num <= static_cast<double>( INT_MAX ) ) {
                return static_cast<int>( *num );
            }
        }
        return std::nullopt;
    }
    if( query_int( val, show_default, "%s", msg ) ) {
        return val;
    }
    return std::nullopt;
}

void wait_gameplay_any_key()
{
    if( !ccb::core::has_active_ui_prompt_hook() ) {
        inp_mngr.wait_for_any_key();
    }
}

bool navigate_gameplay_list( const std::string &action, int &val, const int page_delta,
                             const int size, const bool wrap )
{
    return navigate_ui_list( action, val, page_delta, size, wrap );
}

int choose_gameplay_point_menu(
    const char *source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<tripoint_bub_ms> &locations )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<gameplay_menu_option> options;
        options.reserve( labels.size() );
        for( size_t idx = 0; idx < labels.size(); ++idx ) {
            options.emplace_back( static_cast<int>( idx ), std::to_string( idx ), labels[idx] );
        }
        gameplay_menu_config cfg;
        cfg.title = title;
        cfg.allow_cancel = true;
        return choose_gameplay_menu( source, cfg, options );
    }
    uilist menu;
    int num = 0;
    for( const std::string &lbl : labels ) {
        menu.addentry( num++, true, MENU_AUTOASSIGN, "%s", lbl );
    }
    pointmenu_cb callback( locations );
    menu.callback = &callback;
    menu.query();
    return menu.ret;
}

int choose_gameplay_point_menu(
    const char *source, const gameplay_menu_config &config,
    const std::vector<gameplay_menu_option> &options,
    const std::vector<tripoint_bub_ms> &locations )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return choose_gameplay_menu( source, config, options );
    }
    uilist menu;
    menu.allow_cancel = config.allow_cancel;
    menu.allow_anykey = config.allow_anykey;
    menu.desc_enabled = config.desc_enabled;
    menu.hilight_disabled = config.hilight_disabled;
    if( !config.title.empty() ) {
        menu.title = config.title;
    }
    if( !config.text.empty() ) {
        menu.text = config.text;
    }
    if( config.initial_selected > 0 ) {
        menu.selected = config.initial_selected;
        menu.fselected = config.initial_selected;
    }
    for( const gameplay_menu_option &opt : options ) {
        const int hotkey = opt.hotkey < 0 ? MENU_AUTOASSIGN : opt.hotkey;
        if( opt.desc.empty() ) {
            menu.addentry( opt.retval, opt.enabled, hotkey, "%s", opt.label );
        } else {
            menu.addentry_desc( opt.retval, opt.enabled, hotkey, opt.label, opt.desc );
        }
    }
    pointmenu_cb callback( locations );
    menu.callback = &callback;
    menu.query();
    return menu.ret;
}

std::string prompt_cancel_activity_or_ignore(
    const std::string &text, const std::string &stop_phrase )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string prompt_msg = string_format(
                                           pgettext( "cancel_activity_or_ignore_query", "%s %s" ),
                                           text, stop_phrase );
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "MANAGER", _( "Manager" ), true },
            { 3, "IGNORE", _( "Ignore" ), true }
        };
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "game::cancel_activity_or_ignore_query", prompt_msg, options, false );
        if( !chosen.has_value() || *chosen < 0 || *chosen == 1 ) {
            return "NO";
        }
        if( *chosen == 0 ) {
            return "YES";
        }
        if( *chosen == 2 ) {
            return "MANAGER";
        }
        if( *chosen == 3 ) {
            return "IGNORE";
        }
        return "NO";
    }
    const bool force_uc = get_option<bool>( "FORCE_CAPITAL_YN" );
    const auto &allow_key = force_uc ? input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;
    return query_popup()
           .preferred_keyboard_mode( keyboard_mode::keycode )
           .context( "CANCEL_ACTIVITY_OR_IGNORE_QUERY" )
           .message( force_uc && !is_keycode_mode_supported() ?
                     pgettext( "cancel_activity_or_ignore_query",
                               "<color_light_red>%s %s (Case Sensitive)</color>" ) :
                     pgettext( "cancel_activity_or_ignore_query",
                               "<color_light_red>%s %s</color>" ),
                     text, stop_phrase )
           .option( "YES", allow_key )
           .option( "NO", allow_key )
           .option( "MANAGER", allow_key )
           .option( "IGNORE", allow_key )
           .query()
           .action;
}

void prompt_portal_storm_ack( const std::string &text )
{
    static const std::vector<nc_color> color_list = {
        c_light_red, c_red, c_green, c_light_green,
        c_blue, c_light_blue, c_yellow
    };
    const nc_color color = random_entry( color_list );

    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES0", _( "Yes" ), true },
            { 1, "YES1", _( "Yes" ), true },
            { 2, "YES2", _( "Yes" ), true }
        };
        ( void )ccb::core::try_headless_choose(
            "game::portal_storm_query", text, options, false );
        return;
    }
    query_popup()
    .context( "YES_QUERY" )
    .message( "%s", text )
    .option( "YES0" )
    .option( "YES1" )
    .option( "YES2" )
    .default_color( color )
    .query();
}

void with_gameplay_static_popup(
    const std::string &msg, const std::function<void()> &fn,
    const bool on_top, const bool wait_msg )
{
    static_popup popup;
    if( on_top ) {
        popup.on_top( true );
    }
    if( wait_msg ) {
        popup.wait_message( "%s", msg );
    } else {
        popup.message( "%s", msg );
    }
    ui_manager::redraw();
    refresh_display();
    fn();
}

void show_gameplay_wait_spinner( const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return;
    }
    ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
    static_popup pop;
    pop.on_top( true ).wait_message( "%s", msg );
    ui_manager::redraw();
    refresh_display();
    inp_mngr.pump_events();
}

void show_gameplay_progress_popup( game &g_inst, const std::string &wait_message )
{
    std::unique_ptr<static_popup> &wait_popup = game_windows( g_inst ).wait_popup;
    if( !wait_popup ) {
        wait_popup = std::make_unique<static_popup>();
    }
    wait_popup->on_top( true ).wait_message( "%s", wait_message );
}

void reset_gameplay_wait_popup( game &g_inst )
{
    game_windows( g_inst ).wait_popup.reset();
}

void redraw_gameplay_ui()
{
    ui_manager::redraw();
}

void redraw_invalidated_gameplay_ui()
{
    ui_manager::redraw_invalidated();
}

int gameplay_ui_stack_depth()
{
    return static_cast<int>( ui_adaptor::ui_stack_size() );
}

void copy_text_to_clipboard( const std::string &text )
{
    ImGui::SetClipboardText( text.c_str() );
}

bool is_imgui_clear_pending()
{
#if defined(TILES)
    return cataimgui::clear_pending();
#else
    return false;
#endif
}

void show_gameplay_wait_overlay( game &g_inst, const std::string &wait_message )
{
    ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
    show_gameplay_progress_popup( g_inst, wait_message );
    ui_manager::redraw();
    refresh_display();
}

struct scoped_gameplay_status_popup::impl {
    static_popup popup;
};

scoped_gameplay_status_popup::scoped_gameplay_status_popup()
    : pimpl_( std::make_unique<impl>() )
{
}

scoped_gameplay_status_popup::~scoped_gameplay_status_popup() = default;

void scoped_gameplay_status_popup::update( const std::string &msg, const bool pump_events )
{
    pimpl_->popup.message( "%s", msg );
    ui_manager::redraw();
    refresh_display();
    if( pump_events ) {
        inp_mngr.pump_events();
    }
}

struct scoped_gameplay_deathcam_popup::impl {
    static_popup popup;
};

scoped_gameplay_deathcam_popup::scoped_gameplay_deathcam_popup( const std::string &msg )
    : pimpl_( std::make_unique<impl>() )
{
    pimpl_->popup.wait_message( c_red, "%s", msg ).on_top( true );
}

scoped_gameplay_deathcam_popup::~scoped_gameplay_deathcam_popup() = default;

int autodrive_overlay_color_code( const autodrive_overlay_color c )
{
    switch( c ) {
        case autodrive_overlay_color::red:
            return catacurses::red;
        case autodrive_overlay_color::green:
            return catacurses::green;
        case autodrive_overlay_color::yellow:
            return catacurses::yellow;
        case autodrive_overlay_color::bright_yellow:
            return 8 + catacurses::yellow;
        case autodrive_overlay_color::cyan:
            return catacurses::cyan;
        case autodrive_overlay_color::white:
            return catacurses::white;
    }
    return catacurses::white;
}

void show_blood_test_results( const std::vector<std::string> &effect_descriptions,
                              const std::vector<nc_color> &colors )
{
    const int win_w = 46;
    size_t win_h = 0;
    catacurses::window w;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        win_h = std::min( static_cast<size_t>( TERMY ),
                          std::max<size_t>( 1, effect_descriptions.size() ) + 2 );
        w = catacurses::newwin( win_h, win_w,
                                point( ( TERMX - win_w ) / 2, ( TERMY - win_h ) / 2 ) );
        ui.position_from_window( w );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w, c_red, string_format( " %s ", _( "Blood Test Results" ) ) );
        if( effect_descriptions.empty() ) {
            trim_and_print( w, point( 2, 1 ), win_w - 3, c_white, _( "No effects." ) );
        } else {
            for( size_t line = 1; line < ( win_h - 1 ) && line <= effect_descriptions.size(); ++line ) {
                trim_and_print( w, point( 2, line ), win_w - 3, colors[line - 1], effect_descriptions[line - 1] );
            }
        }
        wnoutrefresh( w );
    } );
    input_context ctxt( "BLOOD_TEST_RESULTS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    bool stop = false;
    // Display new messages
    g->invalidate_main_ui_adaptor();
    while( !stop ) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "CONFIRM" || action == "QUIT" ) {
            stop = true;
        }
    }
}

struct scoped_gameplay_world_gen_wait::impl {
    background_pane background;
    static_popup popup;
};

scoped_gameplay_world_gen_wait::scoped_gameplay_world_gen_wait( const std::string &msg )
    : pimpl_( std::make_unique<impl>() )
{
    pimpl_->popup.message( "%s", msg );
    ui_manager::redraw();
    refresh_display();
}

scoped_gameplay_world_gen_wait::~scoped_gameplay_world_gen_wait() = default;

void show_gameplay_scrollable_text( const std::string &title, const std::string &text )
{
    const auto new_win = []() {
        return catacurses::newwin( FULL_SCREEN_HEIGHT, FULL_SCREEN_WIDTH,
                                   point( std::max( 0, ( TERMX - FULL_SCREEN_WIDTH ) / 2 ),
                                          std::max( 0, ( TERMY - FULL_SCREEN_HEIGHT ) / 2 ) ) );
    };
    scrollable_text( new_win, title, text );
}

} // namespace ccb::legacy_frontends::menus
