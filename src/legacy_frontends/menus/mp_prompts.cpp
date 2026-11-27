#include "legacy_frontends/menus/mp_prompts.h"

#include <algorithm>

#include "legacy_frontends/ui_prompt_hook.h"
#include "input_popup.h"
#include "output.h"
#include "popup.h"
#include "string_input_popup.h"
#include "uilist.h"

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

} // namespace ccb::legacy_frontends::menus
