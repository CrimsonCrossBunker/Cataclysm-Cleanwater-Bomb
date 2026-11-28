#include "legacy_frontends/menus/iexamine_prompts.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "legacy_frontends/ui_prompt_hook.h"
#include "input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "messages.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/uilist.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

int resolve_validated_choice( const std::optional<int> &chosen,
                              const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen.has_value() ) {
        return IEXAMINE_PROMPT_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : IEXAMINE_PROMPT_CANCEL;
}

std::vector<ccb::core::ui_prompt_option> to_hook_options(
    const std::vector<iexamine_menu_option> &options )
{
    std::vector<ccb::core::ui_prompt_option> hook_opts;
    hook_opts.reserve( options.size() );
    for( const iexamine_menu_option &opt : options ) {
        std::string id = opt.id.empty() ? std::to_string( opt.retval ) : opt.id;
        std::string label = !opt.label.empty() ? opt.label : opt.desc;
        hook_opts.push_back( { opt.retval, std::move( id ), std::move( label ), opt.enabled } );
    }
    return hook_opts;
}

} // namespace

bool is_iexamine_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

bool confirm_iexamine_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

void notify_iexamine_popup( const char *const source, const std::string &msg,
                            const bool pf_none, const bool warning )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( warning ? m_warning : m_info, "%s", msg );
        return;
    }
    if( pf_none ) {
        popup( msg, PF_NONE );
    } else {
        popup( "%s", msg );
    }
}

std::optional<int> try_choose_headless_iexamine_menu(
    const char *const source, const std::string &prompt,
    const std::vector<iexamine_menu_option> &options,
    const bool allow_cancel )
{
    if( !ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    const std::vector<ccb::core::ui_prompt_option> hook_opts = to_hook_options( options );
    return resolve_validated_choice(
               ccb::core::try_headless_choose( source, prompt, hook_opts, allow_cancel ),
               hook_opts );
}

int choose_iexamine_menu( const char *const source, const iexamine_menu_config &config,
                          const std::vector<iexamine_menu_option> &options,
                          int *const out_selected )
{
    const std::string prompt = !config.title.empty() && !config.text.empty()
                               ? string_format( "%s\n%s", config.title, config.text )
                               : ( config.title.empty() ? config.text : config.title );
    if( const std::optional<int> headless_ret =
            try_choose_headless_iexamine_menu( source, prompt, options, config.allow_cancel ) ) {
        return *headless_ret;
    }

    uilist menu;
    menu.title = config.title;
    menu.text = config.text;
    menu.allow_cancel = config.allow_cancel;
    menu.desc_enabled = config.desc_enabled;
    for( const iexamine_menu_option &opt : options ) {
        if( opt.use_empty_input_event ) {
            if( !opt.col2.empty() ) {
                menu.addentry_col( opt.retval, opt.enabled, input_event(),
                                   opt.label, opt.col2, opt.desc );
            } else if( !opt.desc.empty() ) {
                menu.addentry_desc( opt.retval, opt.enabled, input_event(),
                                    opt.label, opt.desc );
            } else {
                menu.addentry( opt.retval, opt.enabled, input_event(), opt.label );
            }
        } else {
            if( !opt.col2.empty() ) {
                menu.addentry_col( opt.retval, opt.enabled, opt.hotkey,
                                   opt.label, opt.col2, opt.desc );
            } else if( !opt.desc.empty() ) {
                menu.addentry_desc( opt.retval, opt.enabled, opt.hotkey,
                                    opt.label, opt.desc );
            } else {
                menu.addentry( opt.retval, opt.enabled, opt.hotkey, "%s", opt.label );
            }
        }
    }
    if( config.initial_selected > 0 &&
        static_cast<size_t>( config.initial_selected ) < menu.entries.size() ) {
        menu.selected = config.initial_selected;
    }
    std::optional<pointmenu_cb> cb;
    if( !config.points.empty() ) {
        cb.emplace( config.points );
        menu.callback = &*cb;
    }
    menu.query();
    if( out_selected != nullptr ) {
        *out_selected = menu.selected;
    }
    return menu.ret == UILIST_CANCEL ? IEXAMINE_PROMPT_CANCEL : menu.ret;
}

int choose_iexamine_label( const char *const source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<iexamine_menu_option> options;
        options.reserve( labels.size() );
        for( size_t i = 0; i < labels.size(); ++i ) {
            std::string opt_id = i < ids.size() && !ids[i].empty()
                                 ? ids[i] : std::to_string( i );
            options.emplace_back( static_cast<int>( i ), std::move( opt_id ), labels[i], true );
        }
        return choose_iexamine_menu( source, iexamine_menu_config{ "", title, true, false, 0, {} },
                                     options );
    }
    uilist menu( title, labels );
    return menu.ret == UILIST_CANCEL ? IEXAMINE_PROMPT_CANCEL : menu.ret;
}

std::optional<int> prompt_iexamine_query_int(
    const char *const source, const std::string &prompt,
    int default_val, const bool force )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> val = ccb::core::try_headless_number_input(
                                              source, prompt, static_cast<double>( default_val ) );
        if( !val || !std::isfinite( *val ) || *val < 0.0 ||
            *val > static_cast<double>( INT_MAX ) ) {
            return std::nullopt;
        }
        return static_cast<int>( *val );
    }
    if( !query_int( default_val, force, "%s", prompt ) ) {
        return std::nullopt;
    }
    return default_val;
}

std::optional<std::string> prompt_iexamine_text_imgui(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &identifier )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return ccb::core::try_headless_text_input( source, label, default_val );
    }
    string_input_popup_imgui popup_box( width );
    if( !label.empty() ) {
        popup_box.set_label( label );
    }
    if( !default_val.empty() ) {
        popup_box.set_text( default_val );
    }
    if( !identifier.empty() ) {
        popup_box.set_identifier( identifier );
    }
    std::string result = popup_box.query();
    if( popup_box.cancelled() ) {
        return std::nullopt;
    }
    return result;
}

} // namespace ccb::legacy_frontends::menus
