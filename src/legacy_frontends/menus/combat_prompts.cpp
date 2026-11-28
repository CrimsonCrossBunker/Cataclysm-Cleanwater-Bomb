#include "legacy_frontends/menus/combat_prompts.h"

#include <algorithm>
#include <string>
#include <vector>

#include "action.h"
#include "color.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "debug.h"
#include "legacy_frontends/input/input_context.h"
#include "input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "messages.h"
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

int resolve_validated_choice( const std::optional<int> &chosen,
                              const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen.has_value() ) {
        return COMBAT_PROMPT_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : COMBAT_PROMPT_CANCEL;
}

} // namespace

bool confirm_combat_yn( const char *const source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

void notify_combat_popup( const char *const source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, "%s", msg );
        return;
    }
    popup( "%s", msg );
}

int choose_combat_menu( const char *const source, const combat_menu_config &config,
                        const std::vector<combat_menu_option> &options )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> hook_opts;
        hook_opts.reserve( options.size() );
        for( const combat_menu_option &opt : options ) {
            if( opt.is_header ) {
                continue;
            }
            std::string id = opt.id.empty() ? std::to_string( opt.retval ) : opt.id;
            hook_opts.push_back( { opt.retval, std::move( id ), opt.label, opt.enabled } );
        }
        const std::string prompt = !config.title.empty() && !config.text.empty()
                                   ? string_format( "%s\n%s", config.title, config.text )
                                   : ( config.title.empty() ? config.text : config.title );
        return resolve_validated_choice(
                   ccb::core::try_headless_choose( source, prompt, hook_opts, config.allow_cancel ),
                   hook_opts );
    }

    uilist menu;
    menu.title = config.title;
    menu.text = config.text;
    menu.allow_cancel = config.allow_cancel;
    for( const combat_menu_option &opt : options ) {
        if( opt.is_header ) {
            menu.addentry( opt.retval, false, 0, opt.label );
            menu.entries.back().force_color = true;
            menu.entries.back().text_color = c_cyan;
        } else {
            if( opt.action_hotkey >= 0 ) {
                menu.entries.emplace_back(
                    opt.retval, opt.enabled,
                    hotkey_for_action( static_cast<action_id>( opt.action_hotkey ), 1 ),
                    opt.label );
            } else {
                menu.entries.emplace_back( opt.retval, opt.enabled, opt.hotkey, opt.label );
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
    }
    menu.query();
    return menu.ret;
}

int choose_combat_label( const char *const source, const std::string &title,
                         const std::vector<std::string> &labels,
                         const bool allow_cancel )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<combat_menu_option> options;
        options.reserve( labels.size() );
        for( size_t i = 0; i < labels.size(); ++i ) {
            options.emplace_back( static_cast<int>( i ), std::to_string( i ), labels[i], true );
        }
        combat_menu_config cfg;
        cfg.text = title;
        cfg.allow_cancel = allow_cancel;
        return choose_combat_menu( source, cfg, options );
    }
    uilist menu( title, labels );
    menu.allow_cancel = allow_cancel;
    menu.query();
    return menu.ret;
}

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
        if( *choice == 2 ) {
            return "IGNORE";
        }
        return "YES";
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

        int ret = COMBAT_PROMPT_CANCEL;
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
                    string_format( "%s (%s)", debugmode::filter_name( filter ), active ? _( "ON" ) : _( "OFF" ) ),
                    true
                } );
            }

            ret = resolve_validated_choice(
                      ccb::core::try_headless_choose(
                          "handle_action", _( "Debug Mode Filters" ), options, true ),
                      options );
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
        } while( ret != COMBAT_PROMPT_CANCEL && ++headless_iters < 32 );
        return;
    }

    auto debug_mode_setup = []( uilist_entry & entry ) -> void {
        entry.txt = string_format( _( "Debug Mode (%1$s)" ), debug_mode ? _( "ON" ) : _( "OFF" ) );
        entry.text_color = debug_mode ? c_green : c_light_gray;
    };

    auto debugmode_entry_setup = []( uilist_entry & entry, bool active ) -> void {
        if( active )
    {
        entry.extratxt.txt = entry.hotkey->short_description() + " " + _( "A" );
            entry.extratxt.color = c_white_green;
            entry.text_color = c_green;
        } else
        {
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
    const int reserved_character_d = 'd';
    const int reserved_character_t = 't';

    for( int i = 0; i < debugmode::DF_LAST; ++i ) {
        uilist_entry entry( i + 2, true, assigned_hotkey,
                            "  " + debugmode::filter_name( static_cast<debugmode::debug_filter>( i ) ) );
        assigned_hotkey = ctxt.next_unassigned_hotkey( hotkeys, assigned_hotkey );
        if( assigned_hotkey.sequence.front() == reserved_character_d ||
            assigned_hotkey.sequence.front() == reserved_character_t ) {
            assigned_hotkey = hotkeys.next( assigned_hotkey );
        }

        entry.extratxt.left = 1;

        const bool active = debugmode::enabled_filters.count( static_cast<debugmode::debug_filter>
            ( i ) ) == 1;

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
            if( debug_mode ) {
                add_msg( m_info, _( "Debug mode ON!" ) );
            } else {
                add_msg( m_info, _( "Debug mode OFF!" ) );
            }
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
            const auto filter_iter = debugmode::enabled_filters.find( static_cast<debugmode::debug_filter>
                ( dbmenu.ret - 2 ) );
            const bool active = filter_iter != debugmode::enabled_filters.end();
            debugmode_entry_setup( entry, !active );
            if( active ) {
                debugmode::enabled_filters.erase( filter_iter );
            } else {
                debugmode::enabled_filters.emplace(
                    static_cast<debugmode::debug_filter>( dbmenu.ret - 2 ) );
            }
        }
    } while( dbmenu.ret != UILIST_CANCEL );
}

void redraw_combat_ui()
{
    ui_manager::redraw();
}

} // namespace ccb::legacy_frontends::menus
