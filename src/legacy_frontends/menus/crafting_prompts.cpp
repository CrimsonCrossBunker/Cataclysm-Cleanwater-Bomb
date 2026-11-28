#include "legacy_frontends/menus/crafting_prompts.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "color.h"
#include "crafting_gui.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/input/input_context.h"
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
        return CRAFTING_PROMPT_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : CRAFTING_PROMPT_CANCEL;
}

std::vector<ccb::core::ui_prompt_option> to_hook_options(
    const std::vector<crafting_menu_option> &options )
{
    std::vector<ccb::core::ui_prompt_option> hook_opts;
    hook_opts.reserve( options.size() );
    for( const crafting_menu_option &opt : options ) {
        std::string id = opt.id.empty() ? std::to_string( opt.retval ) : opt.id;
        std::string label = !opt.label.empty() ? opt.label : opt.desc;
        hook_opts.push_back( { opt.retval, std::move( id ), std::move( label ), opt.enabled } );
    }
    return hook_opts;
}

} // namespace

bool is_crafting_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

bool confirm_crafting_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

void notify_crafting_popup( const char *const source, const std::string &msg, const bool pf_none )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, "%s", msg );
        return;
    }
    if( pf_none ) {
        popup( msg, PF_NONE );
    } else {
        popup( "%s", msg );
    }
}

std::optional<int> try_choose_headless_crafting_menu(
    const char *const source, const std::string &prompt,
    const std::vector<crafting_menu_option> &options,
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

int choose_crafting_menu( const char *const source, const crafting_menu_config &config,
                          const std::vector<crafting_menu_option> &options )
{
    const std::string prompt = !config.title.empty() && !config.text.empty()
                               ? string_format( "%s\n%s", config.title, config.text )
                               : ( config.title.empty() ? config.text : config.title );
    if( const std::optional<int> headless_ret =
            try_choose_headless_crafting_menu( source, prompt, options, config.allow_cancel ) ) {
        return *headless_ret;
    }

    uilist menu;
    menu.title = config.title;
    menu.text = config.text;
    menu.allow_cancel = config.allow_cancel;
    menu.desc_enabled = config.desc_enabled;
    for( const crafting_menu_option &opt : options ) {
        std::optional<input_event> ev_hotkey;
        if( opt.use_empty_input_event ) {
            ev_hotkey = input_event();
        } else if( opt.action_hotkey >= 0 ) {
            ev_hotkey = hotkey_for_action( static_cast<action_id>( opt.action_hotkey ), 1 );
        }
        if( ev_hotkey.has_value() || opt.action_hotkey >= 0 ) {
            if( !opt.col2.empty() ) {
                menu.addentry_col( opt.retval, opt.enabled, ev_hotkey, opt.label, opt.col2, opt.desc );
            } else if( !opt.desc.empty() ) {
                menu.addentry_desc( opt.retval, opt.enabled, ev_hotkey, opt.label, opt.desc );
            } else {
                menu.addentry( opt.retval, opt.enabled, ev_hotkey, opt.label );
            }
        } else {
            if( !opt.col2.empty() ) {
                menu.addentry_col( opt.retval, opt.enabled, opt.hotkey, opt.label, opt.col2, opt.desc );
            } else if( !opt.desc.empty() ) {
                menu.addentry_desc( opt.retval, opt.enabled, opt.hotkey, opt.label, opt.desc );
            } else {
                menu.addentry( opt.retval, opt.enabled, opt.hotkey, "%s", opt.label );
            }
        }
        if( opt.color == crafting_entry_color::magenta && !menu.entries.empty() ) {
            menu.entries.back().text_color = c_magenta;
        }
    }
    if( config.initial_selected > 0 &&
        static_cast<size_t>( config.initial_selected ) < menu.entries.size() ) {
        menu.selected = config.initial_selected;
    }
    menu.query();
    return menu.ret == UILIST_CANCEL ? CRAFTING_PROMPT_CANCEL : menu.ret;
}

std::optional<std::string> prompt_crafting_text_imgui(
    const char *const source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc,
    const std::string &identifier )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return ccb::core::try_headless_text_input( source, label, default_val );
    }
    string_input_popup_imgui popup_box( width );
    if( !label.empty() ) {
        popup_box.set_label( label );
    }
    if( !desc.empty() ) {
        popup_box.set_description( desc );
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

const recipe *select_camp_crafting_recipe(
    int &batch_size_out,
    Character *crafter,
    temp_crafting_inventory *inventory_override )
{
    return select_crafter_and_crafting_recipe(
               batch_size_out, recipe_id(), crafter, "", true, inventory_override ).second;
}

std::pair<Character *, const recipe *> select_crafting_recipe(
    int &batch_size_out,
    const recipe_id &goto_recipe,
    Character *crafter,
    const std::string &filterstring )
{
    return select_crafter_and_crafting_recipe(
               batch_size_out, goto_recipe, crafter, filterstring );
}

} // namespace ccb::legacy_frontends::menus
