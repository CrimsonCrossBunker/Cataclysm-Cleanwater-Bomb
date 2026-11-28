#include "legacy_frontends/menus/movement_prompts.h"

#include "action.h"
#include "color.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "distraction_manager.h"
#include "legacy_frontends/input/input.h"
#include "options.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "string_formatter.h"
#include "translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

bool valid_choice_id( const std::vector<ccb::core::ui_prompt_option> &options, const int chosen )
{
    for( const ccb::core::ui_prompt_option &opt : options ) {
        if( opt.enabled && opt.retval == chosen ) {
            return true;
        }
    }
    return false;
}

} // namespace

bool confirm_movement_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

bool confirm_water_affect_items( const water_affect_prompt_data &data )
{
    if( data.dissolved.empty() && data.destroyed.empty() && data.wet.empty() ) {
        return confirm_movement_yn( "avatar_action::check_water_affect_items",
                                    _( "Dive into the water?" ) );
    }

    int menu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "NO", _( "No" ), true },
            { 1, "YES", _( "Yes" ), true }
        };
        auto add_group = [&options]( const std::string & header,
        const std::vector<std::string> &items ) {
            if( items.empty() ) {
                return;
            }
            options.push_back( { -1, "", "", false } );
            options.push_back( { -1, "", header, false } );
            for( const std::string &label : items ) {
                options.push_back( { -1, "", label, false } );
            }
        };
        add_group( _( "Will be dissolved:" ), data.dissolved );
        add_group( _( "Will be destroyed:" ), data.destroyed );
        add_group( _( "Will get wet:" ), data.wet );
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "avatar_action::check_water_affect_items_items",
                                              _( "Diving will destroy the following items.  Proceed?" ),
                                              options,
                                              true );
        if( chosen.has_value() && ( *chosen == 0 || *chosen == 1 ) ) {
            menu_ret = *chosen;
        }
    } else {
        uilist menu;
        menu.title = _( "Diving will destroy the following items.  Proceed?" );
        menu.text = _( "These items are not inside a waterproof container." );
        menu.addentry( 0, true, 'N', _( "No" ) );
        menu.addentry( 1, true, 'Y', _( "Yes" ) );

        auto add_group = [&menu]( const std::string & header_text,
        const std::vector<std::string> &items ) {
            if( items.empty() ) {
                return;
            }
            menu.addentry( -1, false, -1, "" );
            uilist_entry header( -1, false, -1, header_text, c_yellow, c_yellow );
            header.force_color = true;
            menu.entries.push_back( header );
            for( const std::string &label : items ) {
                menu.addentry( -1, false, -1, label );
            }
        };
        add_group( _( "Will be dissolved:" ), data.dissolved );
        add_group( _( "Will be destroyed:" ), data.destroyed );
        add_group( _( "Will get wet:" ), data.wet );
        menu.query();
        menu_ret = menu.ret;
    }

    return menu_ret == 1;
}

bool confirm_non_hostile_melee( const non_hostile_melee_prompt &prompt,
                                const std::function<bool()> &still_distracted )
{
    const bool force_uc = get_option<bool>( "FORCE_CAPITAL_YN" );
    const auto &allow_key = force_uc ? input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;

    while( !still_distracted || still_distracted() ) {
        const std::string prompt_msg = string_format(
                                           force_uc && !is_keycode_mode_supported() ?
                                           pgettext( "non_hostile_melee_query",
                                               "<color_light_red>Really attack the non-hostile %s?  (Case Sensitive)</color>" ) :
                                           pgettext( "non_hostile_melee_query",
                                               "<color_light_red>Really attack the non-hostile %s?</color>" ),
                                           prompt.critter_name );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 0, "YES", _( "Yes" ), true },
                { 1, "NO", _( "No" ), true },
                { 2, "MANAGER", _( "Distraction manager" ), true }
            };
            const std::optional<int> chosen = ccb::core::try_headless_choose(
                                                  "avatar_action::confirm_non_hostile_melee_attack",
                                                  prompt_msg, options, true );
            return chosen.has_value() && *chosen == 0;
        }
        const std::string action = query_popup()
                                   .preferred_keyboard_mode( keyboard_mode::keycode )
                                   .context( "CANCEL_ACTIVITY_OR_IGNORE_QUERY" )
                                   .message( "%s", prompt_msg )
                                   .option( "YES", allow_key )
                                   .option( "NO", allow_key )
                                   .option( "MANAGER", allow_key )
                                   .cursor( 1 )
                                   .query()
                                   .action;

        if( action == "YES" ) {
            return true;
        }
        if( action == "MANAGER" ) {
            get_distraction_manager().show();
            ui_manager::redraw();
            refresh_display();
            continue;
        }
        return false;
    }

    return true;
}

std::optional<bool> query_reprogram_manhack_menu( const std::string &title,
        const std::string &opt_label )
{
    int choice = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "0", opt_label, true }
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "game::reprogram_manhack", title, options, true ) ) {
            choice = *chosen == 0 ? 0 : UILIST_CANCEL;
        }
    } else {
        choice = uilist( title, { opt_label } );
    }
    return choice == 0 ? std::make_optional( true ) : std::nullopt;
}

std::optional<tripoint_bub_ms> select_point_menu( const tripoint_bub_ms &origin,
        const std::vector<tripoint_bub_ms> &pts, const bool up )
{
    if( pts.empty() ) {
        return std::nullopt;
    }
    if( pts.size() == 1 ) {
        return pts[0];
    }

    const std::string title = _( "Climb where?" );
    std::vector<std::string> labels;
    labels.reserve( pts.size() );
    for( const tripoint_bub_ms &pt : pts ) {
        const std::string &dir_arrow = direction_arrow( direction_from( origin.xy(), pt.xy() ) );
        const std::string &dir_name = direction_name( direction_from( origin.xy(), pt.xy() ) );
        const std::string &up_or_down = up ? _( "Climb up %s (%s)" ) : _( "Climb down %s (%s)" );
        labels.push_back( string_format( up_or_down, dir_name, dir_arrow ) );
    }

    int ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( labels.size() );
        for( size_t idx = 0; idx < labels.size(); ++idx ) {
            options.push_back( {
                static_cast<int>( idx ), std::to_string( idx ), labels[idx], true
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "game::point_selection_menu", title, options, true ) ) {
            if( valid_choice_id( options, *chosen ) ) {
                ret = *chosen;
            }
        }
    } else {
        uilist pmenu;
        pmenu.title = title;
        int num = 0;
        for( const std::string &label : labels ) {
            pmenu.addentry( num++, true, MENU_AUTOASSIGN, "%s", label );
        }
        pmenu.query();
        ret = pmenu.ret;
    }

    if( ret < 0 || static_cast<size_t>( ret ) >= pts.size() ) {
        return std::nullopt;
    }
    return pts[static_cast<size_t>( ret )];
}

bool query_vertical_move_options( const std::string &title,
                                  const std::vector<vertical_prompt_option_view> &options,
                                  const std::function<bool()> &unchanged,
                                  const std::function<bool( const std::string & )> &char_confirm,
                                  const std::function<bool()> &resolve_unwield,
                                  vertical_prompt_decision &out_decision )
{
    if( options.empty() ) {
        return false;
    }
    size_t selected = 0;
    if( options.size() != 1 || !options.front().enabled ) {
        uilist menu;
        menu.text = title;
        for( size_t i = 0; i < options.size(); ++i ) {
            menu.addentry( i, options[i].enabled, MENU_AUTOASSIGN, options[i].label );
        }
        menu.query();
        if( !unchanged() || menu.ret < 0 || static_cast<size_t>( menu.ret ) >= options.size() ) {
            return false;
        }
        selected = static_cast<size_t>( menu.ret );
    }
    const vertical_prompt_option_view &option = options[selected];
    if( !option.enabled ) {
        return false;
    }
    vertical_prompt_decision decision;
    decision.selected_index = selected;
    const auto confirm = [&]( const std::string & message ) {
        return char_confirm( message ) && unchanged();
    };
    if( !option.confirmation.empty() && !confirm( option.confirmation ) ) {
        return false;
    }
    decision.allow_one_way = option.one_way;
    if( option.unwield && ( !resolve_unwield || !resolve_unwield() || !unchanged() ) ) {
        return false;
    }
    if( option.blocker ) {
        if( !confirm( _( "There is someone on the stairs.  Attempt to push past?" ) ) ) {
            return false;
        }
        decision.allow_blocker = true;
    }
    if( option.danger ) {
        if( !confirm( _( "There appears to be a dangerous field at your destination.  Continue?" ) ) ) {
            return false;
        }
        decision.allow_danger = true;
    }
    if( option.detach_vine ) {
        decision.detach_vine = char_confirm(
                                   _( "Detach a vine?  It'll hurt, but you'll be able to climb back up…" ) );
        if( !unchanged() ) {
            return false;
        }
    }
    if( option.drag ) {
        decision.drag_direction = choose_direction(
                                      _( "Select a direction to push grabbed object towards." ) );
    }
    if( !unchanged() ) {
        return false;
    }
    out_decision = decision;
    return true;
}

std::optional<tripoint_rel_ms> prompt_push_direction( const std::string &msg )
{
    return choose_direction( msg );
}

bool run_autopeek_prompt( const std::function<bool()> &look_around_fn )
{
    input_context ctxt( "LOOK" );
#if defined(__ANDROID__)
    ctxt.set_hud_scene( "gameplay.look", _( "Look around" ) );
#endif
    static_popup popup;
    popup.message( "%s " + colorize( _( "to go back." ), c_light_gray ) +
                   "\n%s " + colorize( _( "to move anyway." ), c_light_gray ),
                   ctxt.get_desc( "QUIT" ),
                   ctxt.get_desc( "CONFIRM" ) ).on_top( true );
    ui_manager::redraw();
    return look_around_fn ? look_around_fn() : false;
}

} // namespace ccb::legacy_frontends::menus
