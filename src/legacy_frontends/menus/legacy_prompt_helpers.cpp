#include "legacy_frontends/menus/legacy_prompt_helpers.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <imgui/imgui.h>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#if defined(TILES)
#include "legacy_frontends/imgui/cata_imgui.h"
#endif
#include "domains/systems/color.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "domains/systems/messages.h"
#include "legacy_frontends/output.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

namespace sp = ccb::sim::prompts;

int resolve_validated_choice(
    const std::optional<int> &chosen,
    const std::vector<ccb::core::ui_prompt_option> &options,
    const bool validate_choice )
{
    if( !chosen.has_value() ) {
        return sp::PROMPT_CANCEL;
    }
    if( !validate_choice ) {
        return *chosen;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : sp::PROMPT_CANCEL;
}

std::vector<ccb::core::ui_prompt_option> to_hook_options(
    const std::vector<sp::PromptMenuOption> &options,
    const bool skip_headers,
    const bool fallback_desc_label )
{
    std::vector<ccb::core::ui_prompt_option> hook_opts;
    hook_opts.reserve( options.size() );
    for( const sp::PromptMenuOption &opt : options ) {
        if( skip_headers && opt.is_header ) {
            continue;
        }
        std::string id = opt.id.empty() ? std::to_string( opt.retval ) : opt.id;
        std::string label = ( fallback_desc_label && opt.label.empty() ) ? opt.desc : opt.label;
        hook_opts.push_back( { opt.retval, std::move( id ), std::move( label ), opt.enabled } );
    }
    return hook_opts;
}

std::string build_prompt_header( const sp::PromptMenuConfig &config )
{
    if( !config.title.empty() && !config.text.empty() && config.title != config.text ) {
        return string_format( "%s\n%s", config.title, config.text );
    }
    return config.title.empty() ? config.text : config.title;
}

void populate_uilist(
    uilist &menu,
    const sp::PromptMenuConfig &config,
    const std::vector<sp::PromptMenuOption> &options )
{
    menu.allow_cancel = config.allow_cancel;
    menu.allow_anykey = config.allow_anykey;
    menu.desc_enabled = config.desc_enabled;
    menu.allow_disabled = config.allow_disabled;
    menu.hilight_disabled = config.hilight_disabled;
    if( !config.title.empty() ) {
        menu.title = config.title;
    }
    if( !config.text.empty() ) {
        menu.text = config.text;
    }
    if( !config.footer_text.empty() ) {
        menu.footer_text = config.footer_text;
    }
    if( !config.input_category.empty() ) {
        menu.input_category = config.input_category;
    }
    for( const sp::PromptMenuOption &opt : options ) {
        const int hotkey = opt.hotkey < 0 ? MENU_AUTOASSIGN : opt.hotkey;
        if( opt.is_header ) {
            menu.addentry( opt.retval, false, 0, opt.label );
            menu.entries.back().force_color = true;
            menu.entries.back().text_color = c_cyan;
            continue;
        }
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
        } else if( opt.use_empty_input_event || opt.action_hotkey >= 0 ) {
            const std::optional<input_event> ev =
                opt.use_empty_input_event
                ? std::make_optional( input_event() )
                : hotkey_for_action( static_cast<action_id>( opt.action_hotkey ), 1 );
            if( !opt.col2.empty() ) {
                menu.addentry_col( opt.retval, opt.enabled, ev, opt.label, opt.col2, opt.desc );
            } else if( !opt.desc.empty() ) {
                menu.addentry_desc( opt.retval, opt.enabled, ev, opt.label, opt.desc );
            } else {
                menu.addentry( opt.retval, opt.enabled, ev, opt.label );
            }
        } else if( !opt.col2.empty() ) {
            if( opt.hotkey > 0 ) {
                const std::optional<input_event> k =
                    input_event( opt.hotkey, input_event_t::keyboard_char );
                menu.addentry_col( opt.retval, opt.enabled, k, opt.label, opt.col2, opt.desc );
            } else {
                menu.addentry_col( opt.retval, opt.enabled, hotkey, opt.label, opt.col2, opt.desc );
            }
        } else if( config.desc_enabled || !opt.desc.empty() ) {
            menu.addentry_desc( opt.retval, opt.enabled, hotkey, opt.label, opt.desc );
        } else {
            menu.addentry( opt.retval, opt.enabled, hotkey, "%s", opt.label );
        }

        if( !menu.entries.empty() ) {
            if( !opt.ctxt.empty() ) {
                menu.entries.back().ctxt = opt.ctxt;
            }
            if( opt.accent == sp::EntryAccentColor::magenta ) {
                menu.entries.back().text_color = c_magenta;
            }
            if( opt.highlight_green ) {
                menu.entries.back().text_color = c_light_green;
                if( menu.selected == 0 && config.initial_selected == 0 ) {
                    menu.selected = static_cast<int>( menu.entries.size() ) - 1;
                }
            }
        }
    }
    if( config.initial_selected > 0 &&
        static_cast<size_t>( config.initial_selected ) < menu.entries.size() ) {
        menu.selected = config.initial_selected;
        menu.fselected = config.initial_selected;
    }
}

bool is_imgui_clear_pending_local()
{
#if defined(TILES)
    return cataimgui::clear_pending();
#else
    return false;
#endif
}

class LegacyItemBannerHandle final : public sp::IScopedBannerHandle
{
    public:
        explicit LegacyItemBannerHandle( const std::string &initial_msg ) {
            if( ccb::core::has_active_ui_prompt_hook() ) {
                add_msg( m_info, "%s", initial_msg );
            } else {
                popup_box_.emplace();
                popup_box_->on_top( true );
                popup_box_->message( "%s", initial_msg );
            }
        }

        void set_message( const std::string &msg ) override {
            if( ccb::core::has_active_ui_prompt_hook() ) {
                add_msg( m_info, "%s", msg );
            } else if( popup_box_ ) {
                popup_box_->message( "%s", msg );
            }
        }

    private:
        std::optional<static_popup> popup_box_;
};

class LegacyStatusPopupHandle final : public sp::IScopedStatusPopupHandle
{
    public:
        void update( const std::string &msg, const bool pump_events ) override {
            popup_.message( "%s", msg );
            ui_manager::redraw();
            refresh_display();
            if( pump_events ) {
                inp_mngr.pump_events();
            }
        }

    private:
        static_popup popup_;
};

class LegacyDeathcamPopupHandle final : public sp::IScopedUiGuardHandle
{
    public:
        explicit LegacyDeathcamPopupHandle( const std::string &msg ) {
            popup_.wait_message( c_red, "%s", msg ).on_top( true );
        }

    private:
        static_popup popup_;
};

class LegacyWorldGenWaitHandle final : public sp::IScopedUiGuardHandle
{
    public:
        explicit LegacyWorldGenWaitHandle( const std::string &msg ) {
            popup_.message( "%s", msg );
            ui_manager::redraw();
            refresh_display();
        }

    private:
        background_pane background_;
        static_popup popup_;
};

} // namespace

bool is_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

bool confirm_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

int confirm_ynq( const char *const source, const std::string &msg )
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

bool notify_popup( const char *const source, const std::string &msg, const int flags,
                   const bool headless_add_msg, const bool headless_warning )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        if( headless_add_msg ) {
            add_msg( headless_warning ? m_warning : m_info, "%s", msg );
        }
        return true;
    }
    if( flags != 0 ) {
        popup( msg, static_cast<PopupFlags>( flags ) );
    } else {
        popup( "%s", msg );
    }
    return false;
}

std::optional<int> try_choose_headless_menu(
    const char *const source, const std::string &prompt,
    const std::vector<sp::PromptMenuOption> &options,
    const bool allow_cancel,
    const bool skip_headers,
    const bool fallback_desc_label,
    const bool validate_choice )
{
    if( !ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    const std::vector<ccb::core::ui_prompt_option> hook_opts =
        to_hook_options( options, skip_headers, fallback_desc_label );
    return resolve_validated_choice(
               ccb::core::try_headless_choose( source, prompt, hook_opts, allow_cancel ),
               hook_opts, validate_choice );
}

int choose_menu( const char *const source,
                 const sp::PromptMenuConfig &config,
                 const std::vector<sp::PromptMenuOption> &options,
                 int *const out_selected,
                 int *const out_fselected,
                 std::string *const out_ret_act,
                 const bool redraw_before,
                 const bool validate_headless_choice )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string prompt = build_prompt_header( config );
        const int chosen = try_choose_headless_menu(
                               source, prompt, options, config.allow_cancel,
                               /*skip_headers=*/true, /*fallback_desc_label=*/true,
                               validate_headless_choice ).value_or( sp::PROMPT_CANCEL );
        if( chosen != sp::PROMPT_CANCEL ) {
            if( out_selected != nullptr ) {
                *out_selected = chosen;
            }
            if( out_fselected != nullptr ) {
                *out_fselected = chosen;
            }
            if( out_ret_act != nullptr ) {
                *out_ret_act = "CONFIRM";
            }
            return chosen;
        }
        if( out_ret_act != nullptr ) {
            *out_ret_act = "CANCEL";
        }
        return sp::PROMPT_CANCEL;
    }

    uilist menu;
    populate_uilist( menu, config, options );
    std::vector<tripoint_bub_ms> bub_points;
    std::optional<pointmenu_cb> cb;
    if( !config.points.empty() ) {
        bub_points.reserve( config.points.size() );
        for( const ccb::protocol::world_coord &wc : config.points ) {
            bub_points.emplace_back( wc.x, wc.y, wc.z );
        }
        cb.emplace( bub_points );
        menu.callback = &*cb;
    }
    if( redraw_before ) {
        ui_manager::redraw();
    }
    menu.query();
    if( out_selected != nullptr ) {
        *out_selected = menu.selected;
    }
    if( out_fselected != nullptr ) {
        *out_fselected = menu.fselected;
    }
    if( out_ret_act != nullptr ) {
        *out_ret_act = menu.ret_act;
    }
    return menu.ret == UILIST_CANCEL ? sp::PROMPT_CANCEL : menu.ret;
}

int choose_label( const char *const source, const std::string &title,
                  const std::vector<std::string> &labels,
                  const std::vector<std::string> &ids,
                  const bool allow_cancel,
                  const bool set_both_title_and_text )
{
    std::vector<sp::PromptMenuOption> opts;
    opts.reserve( labels.size() );
    for( std::size_t i = 0; i < labels.size(); ++i ) {
        const std::string opt_id = ( i < ids.size() && !ids[i].empty() )
                                   ? ids[i] : std::to_string( i );
        opts.emplace_back( static_cast<int>( i ), opt_id, labels[i], true );
    }
    sp::PromptMenuConfig cfg;
    if( set_both_title_and_text ) {
        cfg.title = title;
        cfg.text = title;
    } else {
        cfg.text = title;
    }
    cfg.allow_cancel = allow_cancel;
    return choose_menu( source, cfg, opts );
}

int choose_point_menu( const char *const source, const std::string &title,
                       const std::vector<std::string> &labels,
                       const std::vector<tripoint_bub_ms> &locations,
                       const bool set_menu_text )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<sp::PromptMenuOption> options;
        options.reserve( labels.size() );
        for( std::size_t i = 0; i < labels.size(); ++i ) {
            options.emplace_back( static_cast<int>( i ), std::to_string( i ), labels[i], true );
        }
        sp::PromptMenuConfig cfg;
        cfg.title = title;
        cfg.allow_cancel = true;
        return choose_menu( source, cfg, options );
    }
    uilist menu;
    if( set_menu_text ) {
        menu.text = title;
    } else if( !title.empty() ) {
        menu.title = title;
    }
    for( std::size_t i = 0; i < labels.size(); ++i ) {
        menu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, "%s", labels[i] );
    }
    pointmenu_cb callback( locations );
    menu.callback = &callback;
    menu.query();
    return menu.ret == UILIST_CANCEL ? sp::PROMPT_CANCEL : menu.ret;
}

int choose_point_menu( const char *const source,
                       const sp::PromptMenuConfig &config,
                       const std::vector<sp::PromptMenuOption> &options,
                       const std::vector<tripoint_bub_ms> &locations )
{
    sp::PromptMenuConfig cfg = config;
    cfg.points.clear();
    cfg.points.reserve( locations.size() );
    for( const tripoint_bub_ms &pt : locations ) {
        cfg.points.push_back( ccb::protocol::world_coord{ pt.x(), pt.y(), pt.z() } );
    }
    return choose_menu( source, cfg, options );
}

std::optional<int> prompt_int( const char *const source, const std::string &title,
                               const int default_val, const int width,
                               const std::string &desc, const bool round_headless )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? title : desc;
        const std::optional<double> val = ccb::core::try_headless_number_input(
                                              source, prompt, static_cast<double>( default_val ) );
        if( !val ) {
            return std::nullopt;
        }
        return round_headless ? static_cast<int>( std::llround( *val ) )
               : static_cast<int>( *val );
    }
    number_input_popup<int> popup_box( width, default_val, title );
    if( !desc.empty() ) {
        popup_box.set_description( desc );
    }
    const int ret = popup_box.query();
    if( popup_box.cancelled() ) {
        return std::nullopt;
    }
    return ret;
}

std::optional<int> prompt_int_labeled( const char *const source, const int width,
                                       const int default_val, const std::string &label,
                                       const std::string &desc )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? label : desc;
        if( const std::optional<double> val = ccb::core::try_headless_number_input(
                source, prompt, static_cast<double>( default_val ) ) ) {
            return static_cast<int>( *val );
        }
        return std::nullopt;
    }
    number_input_popup<int> popup_box( width, default_val );
    popup_box.set_label( label );
    if( !desc.empty() ) {
        popup_box.set_description( desc );
    }
    const int ret = popup_box.query();
    if( popup_box.cancelled() ) {
        return std::nullopt;
    }
    return ret;
}

std::optional<int> prompt_query_int( const char *const source, const std::string &msg,
                                     const bool show_default, int default_val,
                                     const bool clamp_non_negative )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> num = ccb::core::try_headless_number_input(
                                              source, msg, static_cast<double>( default_val ) );
        if( !num || !std::isfinite( *num ) ) {
            return std::nullopt;
        }
        const double min_bound = clamp_non_negative ? 0.0 : static_cast<double>( INT_MIN );
        if( *num < min_bound || *num > static_cast<double>( INT_MAX ) ) {
            return std::nullopt;
        }
        return static_cast<int>( *num );
    }
    if( !query_int( default_val, show_default, "%s", msg ) ) {
        return std::nullopt;
    }
    return default_val;
}

std::optional<std::string> prompt_text_imgui(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc,
    const std::string &identifier, const int max_length,
    const bool only_digits, const bool desc_monofont )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = !desc.empty() ? desc : label;
        return ccb::core::try_headless_text_input( source, prompt, default_val );
    }
    if( only_digits ) {
        sp::PromptTextInputConfig cfg;
        cfg.width = width;
        cfg.default_value = default_val;
        cfg.title = label;
        cfg.description = desc;
        cfg.identifier = identifier;
        cfg.max_length = max_length;
        cfg.only_digits = true;
        cfg.prefer_imgui = false;
        return prompt_text( source, cfg );
    }
    string_input_popup_imgui popup_box( width, default_val, label );
    if( !desc.empty() ) {
        if( desc_monofont ) {
            popup_box.set_description( desc, c_white, true );
        } else {
            popup_box.set_description( desc );
        }
    }
    if( !identifier.empty() ) {
        popup_box.set_identifier( identifier );
    }
    if( max_length > 0 ) {
        popup_box.set_max_input_length( max_length );
    }
    const std::string res = popup_box.query();
    if( popup_box.cancelled() ) {
        return std::nullopt;
    }
    return res;
}

std::optional<std::string> prompt_text( const char *const source,
                                        const sp::PromptTextInputConfig &config )
{
    if( config.prefer_imgui ) {
        const std::string &label = !config.label.empty() ? config.label : config.title;
        return prompt_text_imgui(
                   source, config.width, config.default_value, label,
                   config.description, config.identifier, config.max_length,
                   config.only_digits, config.desc_monofont );
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = !config.description.empty()
                                    ? config.description
                                    : ( !config.title.empty() ? config.title : config.label );
        return ccb::core::try_headless_text_input( source, prompt, config.default_value );
    }
    string_input_popup popup_box;
    if( !config.title.empty() ) {
        popup_box.title( config.title );
    }
    if( !config.description.empty() ) {
        popup_box.description( config.description );
    }
    popup_box.width( config.width );
    if( !config.default_value.empty() ) {
        popup_box.text( config.default_value );
    }
    if( config.max_length > 0 ) {
        popup_box.max_length( config.max_length );
    }
    if( !config.identifier.empty() ) {
        popup_box.identifier( config.identifier );
    }
    if( config.only_digits ) {
        popup_box.only_digits( true );
    }
    const std::string res = popup_box.query_string();
    if( popup_box.canceled() ) {
        return std::nullopt;
    }
    return res;
}

int prompt_getkey( const char *const source, const std::string &msg )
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

void wait_any_key()
{
    if( !ccb::core::has_active_ui_prompt_hook() ) {
        inp_mngr.wait_for_any_key();
    }
}

bool navigate_list( const std::string &action, int &val, const int page_delta,
                    const int size, const bool wrap )
{
    return navigate_ui_list( action, val, page_delta, size, wrap );
}

void copy_text_to_clipboard( const std::string &text )
{
    ImGui::SetClipboardText( text.c_str() );
}

void with_gameplay_static_popup(
    const std::string &msg, const std::function<void()> &fn,
    const bool on_top, const bool wait_msg )
{
    static_popup popup_box;
    if( on_top ) {
        popup_box.on_top( true );
    }
    if( wait_msg ) {
        popup_box.wait_message( "%s", msg );
    } else {
        popup_box.message( "%s", msg );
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

void show_gameplay_wait_overlay( game &g_inst, const std::string &wait_message )
{
    if( is_imgui_clear_pending_local() ) {
        ui_manager::redraw();
    }
    ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
    show_gameplay_progress_popup( g_inst, wait_message );
    ui_manager::redraw();
    refresh_display();
}

std::unique_ptr<sp::IScopedBannerHandle> make_legacy_item_banner( const std::string &initial_msg )
{
    return std::make_unique<LegacyItemBannerHandle>( initial_msg );
}

std::unique_ptr<sp::IScopedStatusPopupHandle> make_legacy_status_popup()
{
    return std::make_unique<LegacyStatusPopupHandle>();
}

std::unique_ptr<sp::IScopedUiGuardHandle> make_legacy_deathcam_popup( const std::string &msg )
{
    return std::make_unique<LegacyDeathcamPopupHandle>( msg );
}

std::unique_ptr<sp::IScopedUiGuardHandle> make_legacy_world_gen_wait( const std::string &msg )
{
    return std::make_unique<LegacyWorldGenWaitHandle>( msg );
}

} // namespace ccb::legacy_frontends::menus
