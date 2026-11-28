#include "legacy_frontends/menus/dialogue_prompts.h"

#include <algorithm>
#include <climits>
#include <cstddef>

#include "avatar.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "game.h"
#include "legacy_frontends/menus/input_popup.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "overmap_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "ranged.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/uilist.h"

namespace ccb::legacy_frontends::menus
{

bool is_dialogue_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

bool confirm_dialogue_yn( const char *source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

void notify_dialogue_popup( const char *source, const std::string &msg, const int flags )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        return;
    }
    popup( msg, static_cast<PopupFlags>( flags ) );
}

int choose_dialogue_menu( const char *source, const dialogue_menu_config &config,
                          const std::vector<dialogue_menu_option> &options,
                          int *out_selected,
                          int *out_fselected )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> hook_opts;
        hook_opts.reserve( options.size() );
        for( const dialogue_menu_option &opt : options ) {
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
                if( out_fselected != nullptr ) {
                    *out_fselected = *chosen;
                }
                return *chosen;
            }
        }
        return DIALOGUE_PROMPT_CANCEL;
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
    if( !config.footer_text.empty() ) {
        menu.footer_text = config.footer_text;
    }
    if( config.initial_selected > 0 ) {
        menu.selected = config.initial_selected;
        menu.fselected = config.initial_selected;
    }
    for( const dialogue_menu_option &opt : options ) {
        const int hotkey = opt.hotkey < 0 ? MENU_AUTOASSIGN : opt.hotkey;
        if( opt.desc.empty() && opt.col2.empty() ) {
            menu.addentry( opt.retval, opt.enabled, hotkey, opt.label );
        } else {
            menu.addentry_desc( opt.retval, opt.enabled, hotkey, opt.label, opt.desc );
            if( !opt.col2.empty() && !menu.entries.empty() ) {
                menu.entries.back().ctxt = opt.col2;
            }
        }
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
    if( out_fselected != nullptr ) {
        *out_fselected = menu.fselected;
    }
    return menu.ret == UILIST_CANCEL ? DIALOGUE_PROMPT_CANCEL : menu.ret;
}

std::optional<std::string> prompt_dialogue_text_imgui(
    const char *source, const int width, const std::string &default_val,
    const std::string &label, const std::string &desc,
    const std::string &identifier, const bool draw_border )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string &prompt = desc.empty() ? label : desc;
        return ccb::core::try_headless_text_input( source, prompt, default_val );
    }
    string_input_popup_imgui popup( width, default_val );
    if( !label.empty() ) {
        popup.set_label( label );
    }
    if( !desc.empty() ) {
        popup.set_description( desc );
    }
    if( !identifier.empty() ) {
        popup.set_identifier( identifier );
    }
    ( void )draw_border;
    const std::string res = popup.query();
    if( popup.cancelled() ) {
        return std::nullopt;
    }
    return res;
}

void show_dialogue_static_popup( const std::string &message, const bool on_top )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return;
    }
    static_popup popup;
    popup.on_top( on_top );
    popup.message( "%s", message );
}

std::optional<tripoint_bub_ms> prompt_dialogue_look_around(
    const bool center_on_player, const tripoint_bub_ms &center, const bool allow_z )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    if( center_on_player ) {
        return g->look_around();
    }
    tripoint_bub_ms mutable_center = center;
    const look_around_params params = { true, mutable_center, center, false, true, true, allow_z };
    return g->look_around( params ).position;
}

std::optional<tripoint_bub_ms> prompt_dialogue_target_los(
    const tripoint_abs_ms &origin_abs, const int range )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    avatar dummy;
    dummy.set_pos_abs_only( origin_abs );
    const target_handler::trajectory traj = target_handler::mode_select_only( dummy, range );
    if( !traj.empty() ) {
        return traj.back();
    }
    return std::nullopt;
}

std::optional<tripoint_abs_omt> prompt_dialogue_omt_point(
    const std::string &message, const tripoint_abs_omt &target_pos, const int distance )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    const bool is_distance_set = distance != INT_MAX;
    if( is_distance_set ) {
        ui::omap::range_mark( target_pos, distance );
    }
    const tripoint_abs_omt pick =
        ui::omap::choose_point( message, target_pos, false, distance );
    if( is_distance_set ) {
        ui::omap::range_mark( target_pos, distance, false );
    }
    if( pick != tripoint_abs_omt::invalid ) {
        return pick;
    }
    return std::nullopt;
}

} // namespace ccb::legacy_frontends::menus
