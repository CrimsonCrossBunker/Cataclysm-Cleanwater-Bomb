#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/frontend_lifecycle.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <imgui/imgui.h>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "avatar.h"
#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/systems/distraction_manager.h"
#include "domains/character/player_session_state.h"
#include "game.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/spellbook_callback.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "domains/systems/magic.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

namespace sp = ccb::sim::prompts;

bool valid_choice_id( const std::vector<ccb::core::ui_prompt_option> &options, const int chosen )
{
    for( const ccb::core::ui_prompt_option &opt : options ) {
        if( opt.enabled && opt.retval == chosen ) {
            return true;
        }
    }
    return false;
}

std::shared_ptr<dialogue_window> g_active_mp_dialogue_win;

sp::MpDialoguePromptResult run_mp_dialogue_prompt_ui_impl(
    dialogue_window &d_win,
    const std::string &speaker_name,
    const std::vector<sp::MpDialoguePromptOption> &options,
    const std::function<bool()> &is_avatar_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk )
{
    sp::MpDialoguePromptResult result;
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
        for( const sp::MpDialoguePromptOption &opt : options ) {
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
        if( options.size() == 1 && options[0].selectable ) {
            return 0;
        }
        for( std::size_t i = 0; i < options.size(); ++i ) {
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

} // namespace

std::string prompt_combat_filter_imgui( const char *const source, const int width,
                                        const std::string &default_val,
                                        const std::string &label,
                                        const std::string &identifier )
{
    if( const std::optional<std::string> res =
            ccb::core::try_headless_text_input( source, label, default_val ) ) {
        return *res;
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return default_val;
    }
    string_input_popup_imgui filter_popup( width, default_val );
    filter_popup.set_label( label );
    filter_popup.set_description( item_filter_rule_string( item_filter_type::FILTER ), c_white, true );
    if( !identifier.empty() ) {
        filter_popup.set_identifier( identifier );
    }
    return filter_popup.query();
}

std::string prompt_slow_weapon_warning( const char *const source, const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "IGNORE", _( "Ignore" ), true }
        };
        const std::optional<int> choice = ccb::core::try_headless_choose(
                                              source, msg, options, true );
        if( !choice.has_value() || *choice < 0 || *choice == 1 ) {
            return "NO";
        }
        return *choice == 2 ? "IGNORE" : "YES";
    }
    return query_popup()
           .context( "CANCEL_ACTIVITY_OR_IGNORE_QUERY" )
           .message( "%s", msg )
           .option( "YES" )
           .option( "NO" )
           .option( "IGNORE" )
           .query()
           .action;
}

void open_debug_mode_menu()
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        bool toggle_value = true;
        for( int i = 0; i < debugmode::DF_LAST; ++i ) {
            if( debugmode::enabled_filters.count( static_cast<debugmode::debug_filter>( i ) ) == 1 ) {
                toggle_value = false;
                break;
            }
        }
        int ret = sp::PROMPT_CANCEL;
        int headless_iters = 0;
        do {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( 2 + debugmode::DF_LAST );
            options.push_back( {
                0,
                "debug_mode",
                string_format( _( "Debug Mode (%1$s)" ), debug_mode ? _( "ON" ) : _( "OFF" ) ),
                true
            } );
            options.push_back( { 1, "toggle_all", _( "Toggle all filters" ), true } );
            for( int i = 0; i < debugmode::DF_LAST; ++i ) {
                const auto filter = static_cast<debugmode::debug_filter>( i );
                const bool active = debugmode::enabled_filters.count( filter ) == 1;
                options.push_back( {
                    i + 2,
                    string_format( "filter_%d", i ),
                    string_format( "%s (%s)", debugmode::filter_name( filter ),
                                   active ? _( "ON" ) : _( "OFF" ) ),
                    true
                } );
            }
            const std::optional<int> chosen = ccb::core::try_headless_choose(
                                                  "handle_action", _( "Debug Mode Filters" ), options, true );
            ret = ( chosen && valid_choice_id( options, *chosen ) ) ? *chosen : sp::PROMPT_CANCEL;
            if( ret == 0 ) {
                debug_mode = !debug_mode;
            } else if( ret == 1 ) {
                debugmode::enabled_filters.clear();
                if( toggle_value ) {
                    for( int i = 0; i < debugmode::DF_LAST; ++i ) {
                        debugmode::enabled_filters.emplace( static_cast<debugmode::debug_filter>( i ) );
                    }
                }
                toggle_value = !toggle_value;
            } else if( ret > 1 && ret < 2 + debugmode::DF_LAST ) {
                const auto filter = static_cast<debugmode::debug_filter>( ret - 2 );
                const auto filter_iter = debugmode::enabled_filters.find( filter );
                if( filter_iter != debugmode::enabled_filters.end() ) {
                    debugmode::enabled_filters.erase( filter_iter );
                } else {
                    debugmode::enabled_filters.emplace( filter );
                }
            }
        } while( ret != sp::PROMPT_CANCEL && ++headless_iters < 32 );
        return;
    }

    auto debug_mode_setup = []( uilist_entry & entry ) -> void {
        entry.txt = string_format( _( "Debug Mode (%1$s)" ), debug_mode ? _( "ON" ) : _( "OFF" ) );
        entry.text_color = debug_mode ? c_green : c_light_gray;
    };

    auto debugmode_entry_setup = []( uilist_entry & entry, const bool active ) -> void {
        if( active ) {
            entry.extratxt.txt = entry.hotkey->short_description() + " " + _( "A" );
            entry.extratxt.color = c_white_green;
            entry.text_color = c_green;
        } else {
            entry.extratxt.txt = entry.hotkey->short_description() + " ";
            entry.extratxt.color = c_unset;
            entry.text_color = c_light_gray;
        }
    };

    input_context ctxt( "DEFAULTMODE" );
    ctxt.register_action( "debug_mode" );

    uilist dbmenu;
    dbmenu.allow_anykey = true;
    dbmenu.title = _( "Debug Mode Filters" );
    dbmenu.text = string_format( _( "Press [%1$s] to quickly toggle debug mode." ),
                                 ctxt.get_desc( "debug_mode" ) );
    dbmenu.entries.reserve( 1 + debugmode::DF_LAST );

    dbmenu.addentry( 0, true, 'd', " " );
    debug_mode_setup( dbmenu.entries[0] );

    dbmenu.addentry( 1, true, 't', _( "Toggle all filters" ) );
    bool toggle_value = true;
    const hotkey_queue &hotkeys = hotkey_queue::alpha_digits();
    input_event assigned_hotkey = ctxt.first_unassigned_hotkey( hotkeys );
    for( int i = 0; i < debugmode::DF_LAST; ++i ) {
        uilist_entry entry( i + 2, true, assigned_hotkey,
                            "  " + debugmode::filter_name( static_cast<debugmode::debug_filter>( i ) ) );
        assigned_hotkey = ctxt.next_unassigned_hotkey( hotkeys, assigned_hotkey );
        if( assigned_hotkey.sequence.front() == 'd' || assigned_hotkey.sequence.front() == 't' ) {
            assigned_hotkey = hotkeys.next( assigned_hotkey );
        }
        entry.extratxt.left = 1;
        const bool active = debugmode::enabled_filters.count(
                                static_cast<debugmode::debug_filter>( i ) ) == 1;
        if( toggle_value && active ) {
            toggle_value = false;
        }
        debugmode_entry_setup( entry, active );
        dbmenu.entries.push_back( entry );
    }

    do {
        dbmenu.query();
        if( ctxt.input_to_action( dbmenu.ret_evt ) == "debug_mode" ) {
            debug_mode = !debug_mode;
            add_msg( m_info, debug_mode ? _( "Debug mode ON!" ) : _( "Debug mode OFF!" ) );
            break;
        }
        if( dbmenu.ret == 0 ) {
            debug_mode = !debug_mode;
            debug_mode_setup( dbmenu.entries[0] );
        } else if( dbmenu.ret == 1 ) {
            debugmode::enabled_filters.clear();
            for( int i = 0; i < debugmode::DF_LAST; ++i ) {
                debugmode_entry_setup( dbmenu.entries[i + 2], toggle_value );
                if( toggle_value ) {
                    debugmode::enabled_filters.emplace( static_cast<debugmode::debug_filter>( i ) );
                }
            }
            toggle_value = !toggle_value;
        } else if( dbmenu.ret > 1 ) {
            uilist_entry &entry = dbmenu.entries[dbmenu.ret];
            const auto filter = static_cast<debugmode::debug_filter>( dbmenu.ret - 2 );
            const auto filter_iter = debugmode::enabled_filters.find( filter );
            const bool active = filter_iter != debugmode::enabled_filters.end();
            debugmode_entry_setup( entry, !active );
            if( active ) {
                debugmode::enabled_filters.erase( filter_iter );
            } else {
                debugmode::enabled_filters.emplace( filter );
            }
        }
    } while( dbmenu.ret != UILIST_CANCEL );
}

bool confirm_water_affect_items( const sp::WaterAffectPromptData &data )
{
    if( data.dissolved.empty() && data.destroyed.empty() && data.wet.empty() ) {
        return confirm_yn( "avatar_action::check_water_affect_items", _( "Dive into the water?" ) );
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
                                              options, true );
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

bool confirm_non_hostile_melee( const sp::NonHostileMeleePrompt &prompt,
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

bool query_vertical_move_options(
    const std::string &title,
    const std::vector<sp::VerticalPromptOptionView> &options,
    const std::function<bool()> &unchanged,
    const std::function<bool( const std::string & )> &char_confirm,
    const std::function<bool()> &resolve_unwield,
    sp::VerticalPromptDecision &out_decision )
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
    const sp::VerticalPromptOptionView &option = options[selected];
    if( !option.enabled ) {
        return false;
    }
    sp::VerticalPromptDecision decision;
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
        if( const std::optional<tripoint_rel_ms> dir = choose_direction(
                _( "Select a direction to push grabbed object towards." ) ) ) {
            decision.drag_direction = ccb::protocol::world_coord{ dir->x(), dir->y(), dir->z() };
        }
    }
    if( !unchanged() ) {
        return false;
    }
    out_decision = decision;
    return true;
}

std::optional<tripoint_rel_ms> prompt_push_direction( const std::string &msg,
        const bool allow_vertical )
{
    return choose_direction( msg, allow_vertical );
}

bool run_autopeek_prompt( const std::function<bool()> &look_around_fn )
{
    input_context ctxt( "LOOK" );
#if defined(__ANDROID__)
    ctxt.set_hud_scene( "gameplay.look", _( "Look around" ) );
#endif
    static_popup popup_box;
    popup_box.message( "%s " + colorize( _( "to go back." ), c_light_gray ) +
                       "\n%s " + colorize( _( "to move anyway." ), c_light_gray ),
                       ctxt.get_desc( "QUIT" ),
                       ctxt.get_desc( "CONFIRM" ) ).on_top( true );
    ui_manager::redraw();
    return look_around_fn ? look_around_fn() : false;
}

int choose_spellbook_spell( const char *const source, const std::string &title,
                            const std::vector<std::string> &spell_ids,
                            const std::vector<sp::PromptMenuOption> &options )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return try_choose_headless_menu(
                   source, title, options, true, false, false, false ).value_or( sp::PROMPT_CANCEL );
    }
    spellbook_callback sp_cb;
    for( const std::string &sp_id_str : spell_ids ) {
        sp_cb.add_spell( spell_id( sp_id_str ) );
    }
    std::vector<uilist_entry> entries;
    entries.reserve( options.size() );
    for( const sp::PromptMenuOption &opt : options ) {
        uilist_entry entry( opt.label );
        entry.ctxt = opt.ctxt;
        entry.enabled = opt.enabled;
        entries.emplace_back( std::move( entry ) );
    }
    uilist spellbook_uilist;
    spellbook_uilist.entries = std::move( entries );
    spellbook_uilist.desired_bounds = {
        -1.0, -1.0, 80 * ImGui::CalcTextSize( "X" ).x, 24 * ImGui::GetTextLineHeightWithSpacing()
    };
    spellbook_uilist.callback = &sp_cb;
    spellbook_uilist.title = title;
    spellbook_uilist.query();
    return spellbook_uilist.ret;
}

void browse_item_descriptions( const char *const menu_source, const char *const desc_source,
                               const std::string &title,
                               const std::vector<std::string> &labels,
                               const std::vector<std::string> &descriptions )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( labels.size() );
        for( size_t i = 0; i < labels.size(); ++i ) {
            options.push_back( { static_cast<int>( i ), std::to_string( i ), labels[i], true } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                menu_source, title, options, true ) ) {
            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < descriptions.size() ) {
                const std::string &desc = descriptions[*chosen];
                ccb::core::try_headless_notify_popup( desc_source, desc );
                add_msg( m_info, "%s", desc );
            }
        }
        return;
    }
    uilist pmenu;
    pmenu.text = title;
    for( size_t i = 0; i < labels.size(); ++i ) {
        pmenu.addentry( static_cast<int>( i ), true, -1, labels[i].c_str() );
    }
    while( true ) {
        pmenu.query();
        const int choice = pmenu.ret;
        if( choice < 0 || static_cast<size_t>( choice ) >= descriptions.size() ) {
            break;
        }
        popup( "%s", descriptions[choice].c_str() );
    }
}

std::string prompt_yes_no_always_never( const char *const source, const std::string &msg,
                                        const bool force_capital_yn )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "ALWAYS", _( "Always" ), true },
            { 3, "NEVER", _( "Never" ), true }
        };
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              source, msg, options, false );
        if( !chosen.has_value() || *chosen < 0 || *chosen == 1 ) {
            return "NO";
        }
        if( *chosen == 0 ) {
            return "YES";
        }
        if( *chosen == 2 ) {
            return "ALWAYS";
        }
        if( *chosen == 3 ) {
            return "NEVER";
        }
        return "NO";
    }
    const auto &allow_key = force_capital_yn ?
                            input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;
    return query_popup()
           .preferred_keyboard_mode( keyboard_mode::keycode )
           .allow_cancel( false )
           .context( "YES_NO_ALWAYS_NEVER" )
           .message( "%s", force_capital_yn && !is_keycode_mode_supported()
                     ? msg + _( "  (Case sensitive)" )
                     : msg )
           .option( "YES", allow_key )
           .option( "NO", allow_key )
           .option( "ALWAYS", allow_key )
           .option( "NEVER", allow_key )
           .cursor( 1 )
           .query()
           .action;
}

std::string prompt_friends_me_cancel( const char *const source, const std::string &msg )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "FRIENDS", _( "Friends" ), true },
            { 1, "ME", _( "Me" ), true },
            { 2, "CANCEL", _( "Cancel" ), true },
        };
        const int chosen = ccb::core::try_headless_choose( source, msg, options, true ).value_or( 2 );
        if( chosen == 0 ) {
            return "FRIENDS";
        }
        if( chosen == 1 ) {
            return "ME";
        }
        return "CANCEL";
    }
    return query_popup()
           .context( "FRIENDS_ME_CANCEL" )
           .message( "%s", msg )
           .option( "FRIENDS" )
           .option( "ME" )
           .option( "CANCEL" )
           .query()
           .action;
}

void show_dialogue_static_popup( const std::string &message, const bool on_top )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return;
    }
    static_popup popup_box;
    popup_box.on_top( on_top );
    popup_box.message( "%s", message );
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
    ccb::domains::character::set_pos_abs_only( dummy, origin_abs );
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
    return pick != tripoint_abs_omt::invalid ? std::optional<tripoint_abs_omt>( pick ) : std::nullopt;
}

int prompt_terminal_ynq(
    const char *const source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return confirm_ynq( source, formatted_text );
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

bool wait_terminal_any_key( const char *const source, const std::string &msg,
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
    return picked.is_invalid() ? std::nullopt : std::optional<tripoint_abs_omt>( picked );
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
        ( void )ccb::core::try_headless_choose( "game::portal_storm_query", text, options, false );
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
                trim_and_print( w, point( 2, line ), win_w - 3, colors[line - 1],
                                effect_descriptions[line - 1] );
            }
        }
        wnoutrefresh( w );
    } );
    input_context ctxt( "BLOOD_TEST_RESULTS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    bool stop = false;
    g->invalidate_main_ui_adaptor();
    while( !stop ) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "CONFIRM" || action == "QUIT" ) {
            stop = true;
        }
    }
}

void show_gameplay_scrollable_text( const std::string &title, const std::string &text )
{
    const auto new_win = []() {
        return catacurses::newwin( FULL_SCREEN_HEIGHT, FULL_SCREEN_WIDTH,
                                   point( std::max( 0, ( TERMX - FULL_SCREEN_WIDTH ) / 2 ),
                                          std::max( 0, ( TERMY - FULL_SCREEN_HEIGHT ) / 2 ) ) );
    };
    scrollable_text( new_win, title, text );
}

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

std::shared_ptr<dialogue_window> active_mp_dialogue_window()
{
    return g_active_mp_dialogue_win;
}

sp::MpDialoguePromptResult run_active_mp_dialogue_prompt_ui(
    const bool is_computer,
    const bool is_not_conversation,
    const std::string &remote_name,
    const std::string &speaker_name,
    const std::vector<sp::MpDialoguePromptOption> &options,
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
    return run_mp_dialogue_prompt_ui_impl(
               *g_active_mp_dialogue_win, speaker_name, options,
               is_avatar_dead, confirm_option_risk );
}

} // namespace ccb::legacy_frontends::menus
