#include "legacy_frontends/menus/mp_prompts.h"
#include "translations.h"
#include "string_formatter.h"
#include "mp_inventory_activity.h"

#include <algorithm>
#include <iterator>

#include "color.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "legacy_frontends/input/input_context.h"
#include "input_enums.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/menus/input_popup.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"

namespace ccb::legacy_frontends::menus
{

bool is_mp_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

bool confirm_mp_yn( const char *source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

void notify_mp_popup( const char *source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        return;
    }
    popup( "%s", msg.c_str() );
}

int choose_mp_menu( const char *source, const mp_menu_config &config,
                    const std::vector<mp_menu_option> &options,
                    int *out_selected )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> hook_opts;
        hook_opts.reserve( options.size() );
        for( const mp_menu_option &opt : options ) {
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
                return *chosen;
            }
        }
        return MP_PROMPT_CANCEL;
    }

    uilist menu;
    menu.allow_cancel = config.allow_cancel;
    menu.desc_enabled = config.desc_enabled;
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
    for( const mp_menu_option &opt : options ) {
        const int hotkey = opt.hotkey < 0 ? MENU_AUTOASSIGN : opt.hotkey;
        if( opt.desc.empty() ) {
            menu.addentry( opt.retval, opt.enabled, hotkey, opt.label );
        } else {
            menu.addentry_desc( opt.retval, opt.enabled, hotkey, opt.label, opt.desc );
        }
    }
    menu.query();
    if( out_selected != nullptr ) {
        *out_selected = menu.selected;
    }
    return menu.ret == UILIST_CANCEL ? MP_PROMPT_CANCEL : menu.ret;
}

std::optional<std::string> prompt_mp_text(
    const char *source, const mp_text_input_config &config )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = config.description.empty() ? config.title : config.description;
        return ccb::core::try_headless_text_input( source, prompt, config.text );
    }
    string_input_popup popup;
    if( !config.title.empty() ) {
        popup.title( config.title );
    }
    if( !config.description.empty() ) {
        popup.description( config.description );
    }
    popup.width( config.width );
    if( !config.text.empty() ) {
        popup.text( config.text );
    }
    if( config.max_length > 0 ) {
        popup.max_length( config.max_length );
    }
    if( config.only_digits ) {
        popup.only_digits( true );
    }
    const std::string res = popup.query_string();
    if( popup.canceled() ) {
        return std::nullopt;
    }
    return res;
}

std::optional<std::string> prompt_mp_text_imgui(
    const char *source, const int width, const std::string &title,
    const std::string &default_val, const std::string &desc )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? title : desc;
        return ccb::core::try_headless_text_input( source, prompt, default_val );
    }
    string_input_popup_imgui popup( width, default_val );
    if( !title.empty() ) {
        popup.set_label( title );
    }
    if( !desc.empty() ) {
        popup.set_description( desc );
    }
    const std::string res = popup.query();
    if( popup.cancelled() ) {
        return std::nullopt;
    }
    return res;
}

static mp_dialogue_prompt_result run_mp_dialogue_prompt_ui(
    dialogue_window &d_win,
    const std::string &speaker_name,
    const std::vector<mp_dialogue_prompt_option> &options,
    const std::function<bool()> &is_avatar_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk )
{
    mp_dialogue_prompt_result result;
    ui_adaptor ui;
    const auto resize_cb = [&]( ui_adaptor & ui ) {
        d_win.resize( ui );
    };
    ui.on_screen_resize( resize_cb );
    resize_cb( ui );

    input_context ctxt( "DIALOGUE_CHOOSE_RESPONSE" );
    d_win.set_up_scrolling( ctxt );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "QUIT" );

    std::vector<talk_data> response_lines;
    std::vector<input_event> response_hotkeys;
    const auto generate_response_lines = [&]() {
#if defined(__ANDROID__)
        ctxt.get_registered_manual_keys().clear();
#endif
        const hotkey_queue &queue = hotkey_queue::alphabets();
        response_lines.clear();
        response_hotkeys.clear();
        input_event evt = ctxt.first_unassigned_hotkey( queue );
        for( const mp_dialogue_prompt_option &opt : options ) {
            talk_data td;
            td.color = color_from_string( opt.color, report_color_error::no );
            td.hotkey_desc = evt.short_description();
            td.text = opt.text;
            response_lines.push_back( td );
            response_hotkeys.push_back( evt );
#if defined(__ANDROID__)
            ctxt.register_manual_key( evt.get_first_input(), td.text );
#endif
            evt = ctxt.next_unassigned_hotkey( queue, evt );
        }
        d_win.set_responses( response_lines );
    };
    generate_response_lines();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        d_win.draw( speaker_name );
    } );

    const auto best_quit_response = [&]() -> std::size_t {
        if( options.size() == 1 && options[0].selectable )
        {
            return 0;
        }
        for( std::size_t i = 0; i < options.size(); ++i )
        {
            if( options[i].selectable && options[i].quit_candidate ) {
                return i;
            }
        }
        return options.size();
    };

    std::size_t response_ind = response_hotkeys.size();
    bool okay = false;
    do {
        std::string action;
        do {
            ui_manager::redraw();
            action = ctxt.handle_input();
            if( is_avatar_dead && is_avatar_dead() ) {
                result.cancelled = true;
                return result;
            }
            const input_event evt = ctxt.get_raw_input();
            if( evt.type == input_event_t::error || evt.type == input_event_t::timeout ) {
                continue;
            }
            d_win.handle_scrolling( action, ctxt );
            if( !d_win.is_computer && !d_win.is_not_conversation && !d_win.is_remote &&
                ( action == "LOOK_AT" || action == "SIZE_UP_STATS" ||
                  action == "ASSESS_PERSONALITY" || action == "YELL" ||
                  action == "CHECK_OPINION" ) ) {
                result.special_action = action;
                return result;
            }
            if( action == "HELP_KEYBINDINGS" ) {
                generate_response_lines();
            } else if( action == "CONFIRM" ) {
                response_ind = d_win.sel_response;
                if( response_ind >= options.size() || !options[response_ind].selectable ) {
                    action = "NONE";
                }
            } else if( action == "ANY_INPUT" ) {
                const auto hotkey_it = std::find( response_hotkeys.begin(),
                                                  response_hotkeys.end(), evt );
                response_ind = std::distance( response_hotkeys.begin(), hotkey_it );
                if( response_ind >= options.size() || !options[response_ind].selectable ) {
                    action = "NONE";
                }
            } else if( action == "QUIT" ) {
                response_ind = best_quit_response();
            }
        } while( response_ind >= response_hotkeys.size() ||
                 ( action != "ANY_INPUT" && action != "QUIT" && action != "CONFIRM" ) );
        okay = !confirm_option_risk || confirm_option_risk( response_ind );
    } while( !okay );

    result.selected_index = response_ind;
    return result;
}

namespace
{
std::shared_ptr<dialogue_window> g_active_mp_dialogue_win;
} // namespace

void sync_active_mp_dialogue_window(
    const bool reset, const cata_mp::dialogue_view_prompt &prompt )
{
    if( reset || !g_active_mp_dialogue_win ) {
        g_active_mp_dialogue_win = std::make_shared<dialogue_window>();
    }
    dialogue_window &ui = *g_active_mp_dialogue_win;
    ui.is_computer = prompt.is_computer;
    ui.is_not_conversation = prompt.is_not_conversation;
    ui.is_remote = prompt.is_remote;
    ui.remote_name = prompt.remote_name;
    if( !prompt.player_response.empty() ) {
        ui.add_history_separator();
        ui.add_to_history( prompt.player_response, _( "You" ), c_light_blue );
    }
    if( prompt.append_challenge ) {
        ui.add_history_separator();
        std::string challenge = prompt.challenge;
        if( challenge.empty() || ( challenge.front() != '*' && challenge.front() != '&' ) ) {
            challenge = string_format( _( "\"%s\"" ), challenge );
        }
        challenge = uppercase_first_letter( challenge );
        ui.clear_history_highlights();
        if( !challenge.empty() && challenge.front() == '&' ) {
            ui.add_to_history( challenge.substr( 1 ) );
        } else if( !challenge.empty() && challenge.front() == '*' ) {
            ui.add_to_history(
                string_format( pgettext( "npc does something", "%s %s" ),
                               prompt.speaker_name, challenge.substr( 1 ) ) );
        } else {
            ui.add_to_history(
                challenge, prompt.speaker_name,
                color_from_string( prompt.speaker_color, report_color_error::no ) );
        }
    }
}

void clear_active_mp_dialogue_window()
{
    g_active_mp_dialogue_win.reset();
}

mp_dialogue_prompt_result run_active_mp_dialogue_prompt_ui(
    const bool is_computer,
    const bool is_not_conversation,
    const std::string &remote_name,
    const std::string &speaker_name,
    const std::vector<mp_dialogue_prompt_option> &options,
    const std::function<bool()> &is_avatar_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk )
{
    if( !g_active_mp_dialogue_win ) {
        g_active_mp_dialogue_win = std::make_shared<dialogue_window>();
        g_active_mp_dialogue_win->is_computer = is_computer;
        g_active_mp_dialogue_win->is_not_conversation = is_not_conversation;
        if( !remote_name.empty() ) {
            g_active_mp_dialogue_win->is_remote = true;
            g_active_mp_dialogue_win->remote_name = remote_name;
        }
    }
    return run_mp_dialogue_prompt_ui(
               *g_active_mp_dialogue_win, speaker_name, options,
               is_avatar_dead, confirm_option_risk );
}

} // namespace ccb::legacy_frontends::menus
