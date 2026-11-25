#define MP_ENABLED

#include "game.h"

#include "combat_internal.h"

#include <coordinates.h>
#include <creature.h>
#include <enums.h>
#include <item_location.h>
#include <item_source.h>
#include <map_scale_constants.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <safe_reference.h>
#include <type_id.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "advanced_inv.h"
#include "android_ui_mode.h" // IWYU pragma: keep
#include "auto_note.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodygraph.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "construction.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "debug.h"
#include "debug_menu.h"
#include "diary.h"
#include "distraction_manager.h"
#include "do_turn.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "flag.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gamemode.h"
#include "grab.h"
#include "gun_mode.h"
#include "hauling.h"
#include "help.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory_ui.h"
#include "item.h"
#include "itype.h"
#include "iuse.h"
#include "level_cache.h"
#include "live_view.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "melee.h"
#include "mapsharing.h"
#include "math_parser_diag_value.h"
#include "mdarray.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "panels.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "ret_val.h"
#include "point.h"
#include "popup.h"
#include "profiling.h"
#include "radio_car_control.h"
#include "ranged.h"
#include "rng.h"
#include "safemode_ui.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "walking.h"
#include "sleep.h"
#include "sling.h"
#include "sounds.h"
#include "string_formatter.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"

#include "mp_client_conn.h"
#include "mp_equipment.h"
#include "mp_gamestate.h"
#include "mp_melee.h"
#include "npc.h"

enum class direction : unsigned int;

namespace ccb::internal::combat_split
{

void action_handle_debug_mode()
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        bool toggle_value = true;
        for( int i = 0; i < debugmode::DF_LAST; ++i ) {
            if( debugmode::enabled_filters.count( static_cast<debugmode::debug_filter>( i ) ) == 1 ) {
                toggle_value = false;
                break;
            }
        }

        int ret = UILIST_CANCEL;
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

            ret = resolve_headless_choice(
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
        } while( ret != UILIST_CANCEL && ++headless_iters < 32 );
        return;
    }

    auto debug_mode_setup = []( uilist_entry & entry ) -> void {
        entry.txt = string_format( _( "Debug Mode (%1$s)" ), debug_mode ? _( "ON" ) : _( "OFF" ) );
        entry.text_color = debug_mode ? c_green : c_light_gray;
    };

    // returns if entry became active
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
    int reserved_character_d = 'd';
    int reserved_character_t = 't';

    for( int i = 0; i < debugmode::DF_LAST; ++i ) {
        uilist_entry entry( i + 2, true, assigned_hotkey,
                            "  " + debugmode::filter_name( static_cast<debugmode::debug_filter>( i ) ) );
        assigned_hotkey = ctxt.next_unassigned_hotkey( hotkeys, assigned_hotkey );
        // Skip d and t, special cased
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

std::optional<bool> do_regular_action_toggles_and_system( game &g_inst, action_id &act,
        avatar &player_character, map &here )
{
    switch( act ) {
        case ACTION_SUICIDE: {
            const std::string abandon_msg = _( "Abandon this character?" );
            const std::optional<bool> abandon_ans = ccb::core::try_headless_confirm_yn(
                    "handle_action", abandon_msg );
            if( abandon_ans ? *abandon_ans : query_yn( abandon_msg ) ) {
                const std::string kill_msg = _( "This will kill your character.  Continue?" );
                const std::optional<bool> kill_ans = ccb::core::try_headless_confirm_yn(
                        "handle_action", kill_msg );
                if( kill_ans ? *kill_ans : query_yn( kill_msg ) ) {
                    player_character.set_moves( 0 );
                    player_character.place_corpse( &here );
                    g_inst.uquit = QUIT_SUICIDE;
                }
            }
            break;
        }

        case ACTION_SAVE:
#ifdef MP_ENABLED
            if( cata_mp::is_client_mode() ) {
                const std::string disconnect_msg = _( "Disconnect from the co-op host?" );
                const std::optional<bool> disconnect_ans = ccb::core::try_headless_confirm_yn(
                        "handle_action", disconnect_msg );
                if( disconnect_ans ? *disconnect_ans : query_yn( disconnect_msg ) ) {
                    if( g_inst.save() ) {
                        player_character.use_local_map_memory();
                        player_character.set_moves( 0 );
                        g_inst.uquit = QUIT_NOSAVED;
                        cata_mp::mp_notify_session_ending();
                    } else {
                        add_msg( m_bad, _( "Could not save your exploration memory.  Retry before disconnecting." ) );
                    }
                }
            } else {
                const std::string save_msg = _( "Save and quit?" );
                const std::optional<bool> save_ans = ccb::core::try_headless_confirm_yn(
                        "handle_action", save_msg );
                if( save_ans ? *save_ans : query_yn( save_msg ) ) {
                    if( g_inst.save() ) {
                        g_inst.discard_dimension_rollback_snapshot();
                        cata_mp::mp_notify_session_ending();
                        player_character.set_moves( 0 );
                        g_inst.uquit = QUIT_SAVED;
                        cata_mp::mp_log( "[mp-quit] HOST save&quit: saved + notified, g_inst.uquit=QUIT_SAVED set" );
                    }
                }
            }
#else
            {
                const std::string save_msg = _( "Save and quit?" );
                const std::optional<bool> save_ans = ccb::core::try_headless_confirm_yn(
                        "handle_action", save_msg );
                if( save_ans ? *save_ans : query_yn( save_msg ) ) {
                    if( g_inst.save() ) {
                        g_inst.discard_dimension_rollback_snapshot();
                        player_character.set_moves( 0 );
                        g_inst.uquit = QUIT_SAVED;
                    }
                }
            }
#endif
            break;

        case ACTION_QUICKSAVE:
            g_inst.quicksave();
#ifdef MP_ENABLED
            cata_mp::mp_after_g_inst.quicksave();
#endif
            return false;

        case ACTION_QUICKLOAD:
            g_inst.quickload();
            return false;

        case ACTION_SNAPSHOT_MENU:
            g_inst.snapshot_menu();
            return false;

        case ACTION_QUIT_TO_SNAPSHOT:
            g_inst.quit_to_last_snapshot();
            return false;

        case ACTION_PL_INFO:
            player_character.disp_info( true );
            break;

        case ACTION_MAP:
            if( !here.is_outside( player_character.pos_bub() ) ) {
                uistate.overmap_visible_weather = false;
            }
            if( g_inst.you_know_where_you_are() ) {
                ui::omap::display();
            } else {
                add_msg( m_info, _( "You have no idea where you are." ) );
            }
            break;

        case ACTION_SKY:
            if( here.is_outside( player_character.pos_bub() ) ) {
                ui::omap::display_visible_weather();
            } else {
                add_msg( m_info, _( "You can't see the sky from here." ) );
            }
            break;

        case ACTION_MISSIONS:
            g_inst.list_missions();
            break;

        case ACTION_DIARY:
            diary::show_diary_ui( player_character.get_avatar_diary() );
            break;

        case ACTION_FACTIONS:
            g_inst.faction_manager_ptr->display();
            break;

        case ACTION_MORALE:
            player_character.disp_morale();
            break;

        case ACTION_MEDICAL:
            if( player_character.disp_medical() ) {
                return false;
            }
            break;

        case ACTION_BODYSTATUS:
            display_bodygraph( get_player_character() );
            break;

        case ACTION_MESSAGES:
            Messages::display_messages();
            break;

        case ACTION_HELP:
            get_help().display_help();
            break;

        case ACTION_OPTIONS:
            get_options().show( true );
            break;

        case ACTION_AUTOPICKUP:
            get_auto_pickup().show();
            break;

        case ACTION_AUTONOTES:
            get_auto_notes_settings().show_gui();
            break;

        case ACTION_SAFEMODE:
            get_safemode().show();
            break;

        case ACTION_DISTRACTION_MANAGER:
            get_distraction_manager().show();
            break;

        case ACTION_COLOR:
            all_colors.show_gui();
            break;

        case ACTION_WORLD_MODS:
            world_generator->show_active_world_mods( world_generator->active_world->active_mod_order );
            break;

        case ACTION_EXPORT_BUG_REPORT_ARCHIVE:
            debug_menu::export_save_archive_and_game_report();
            break;

        case ACTION_DEBUG:
            if( MAP_SHARING::isCompetitive() && !MAP_SHARING::isDebugger() ) {
                break;    //don't do anything when sharing and not debugger
            }
            debug_menu::debug();
            break;

        case ACTION_TOGGLE_FULLSCREEN:
            g_inst.toggle_fullscreen();
            break;

        case ACTION_TOGGLE_PIXEL_MINIMAP:
            g_inst.toggle_pixel_minimap();
            break;

        case ACTION_TOGGLE_PANEL_ADM:
            panel_manager::get_manager().show_adm();
            break;

        case ACTION_RELOAD_TILESET:
            g_inst.reload_tileset();
            break;

        case ACTION_TOGGLE_AUTO_FEATURES:
            // Set Auto Features to x
            action_set_next_option( "AUTO_FEATURES" );
            break;

        case ACTION_TOGGLE_AUTO_PULP_BUTCHER:
            // Set Auto pulp or butcher to x
            action_set_next_option( "AUTO_PULP_BUTCHER" );
            action_auto_features_warn();
            break;

        case ACTION_TOGGLE_AUTO_MINING:
            // Set Auto Mining to x
            action_set_next_option( "AUTO_MINING" );
            action_auto_features_warn();
            break;

        case ACTION_TOGGLE_THIEF_MODE:
            if( player_character.get_value( "THIEF_MODE" ).str() == "THIEF_ASK" ) {
                player_character.set_value( "THIEF_MODE", "THIEF_HONEST" );
                //~ Thief mode cycled between THIEF_ASK/THIEF_HONEST/THIEF_STEAL
                add_msg( _( "Thief mode: Always Honest - you will not pick up others' belongings." ) );
            } else if( player_character.get_value( "THIEF_MODE" ).str() == "THIEF_HONEST" ) {
                player_character.set_value( "THIEF_MODE", "THIEF_STEAL" );
                //~ Thief mode cycled between THIEF_ASK/THIEF_HONEST/THIEF_STEAL
                add_msg( _( "Thief mode: Always Steal - you will pick up others' belongings without prompting." ) );
            } else if( player_character.get_value( "THIEF_MODE" ).str() == "THIEF_STEAL" ) {
                player_character.set_value( "THIEF_MODE", "THIEF_ASK" );
                //~ Thief mode cycled between THIEF_ASK/THIEF_HONEST/THIEF_STEAL
                add_msg( _( "Thief mode: Default - you will be prompted when picking up owned items." ) );
            } else {
                // ERROR
                add_msg( _( "THIEF_MODE CONTAINED BAD VALUE [ %s ]!" ),
                         player_character.get_value( "THIEF_MODE" ).to_string() );
            }
            break;

        case ACTION_TOGGLE_AUTO_FORAGING:
            // Set Auto Foraging to x
            action_set_next_option( "AUTO_FORAGING" );
            action_auto_features_warn();
            break;

        case ACTION_TOGGLE_AUTO_PICKUP:
            // Set Auto pickup enabled to x
            action_set_next_option( "AUTO_PICKUP" );
            break;

        case ACTION_TOGGLE_HOUR_TIMER:
            g_inst.toggle_debug_hour_timer();
            break;

        case ACTION_TOGGLE_DEBUG_MODE:
            if( MAP_SHARING::isCompetitive() && !MAP_SHARING::isDebugger() ) {
                break;    //don't do anything when sharing and not debugger
            }
            action_handle_debug_mode();
            break;

        case ACTION_TOGGLE_PREVENT_OCCLUSION:
            action_set_next_option( "PREVENT_OCCLUSION" );
            break;

        case ACTION_ZOOM_IN:
            g_inst.zoom_in();
            g_inst.mark_main_ui_adaptor_resize();
            break;

        case ACTION_ZOOM_OUT:
            g_inst.zoom_out();
            g_inst.mark_main_ui_adaptor_resize();
            break;

        case ACTION_ITEMACTION:
            return std::nullopt;

        case ACTION_AUTOATTACK:
            avatar_action::autoattack( player_character, here );
            break;

        default:
            break;
    }
    return true;
}

} // namespace ccb::internal::combat_split
