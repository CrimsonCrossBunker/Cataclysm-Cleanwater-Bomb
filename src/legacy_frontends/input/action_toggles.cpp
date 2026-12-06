#include "domains/game/sim_world.h"
#define MP_ENABLED


#include "domains/combat/combat_internal.h"
#include "game.h"
#include "legacy_frontends/input/action_dispatch.h"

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
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "construction.h"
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
#include "input_enums.h"
#include "itype.h"
#include "iuse.h"
#include "sim/prompts/combat_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "level_cache.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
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
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "ret_val.h"
#include "point.h"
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
#include "legacy_frontends/uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "worldfactory.h"

#include "mp_client_conn.h"
#include "mp_equipment.h"
#include "mp_gamestate.h"
#include "mp_melee.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

enum class direction : unsigned int;

namespace ccb::internal::combat_split
{

void action_handle_debug_mode()
{
    ccb::sim::prompts::open_debug_mode_menu();
}

std::optional<bool> do_regular_action_toggles_and_system( game &g_inst, action_id &act,
        avatar &player_character, map &here )
{
    switch( act ) {
        case ACTION_SUICIDE: {
            if( ccb::sim::prompts::confirm_combat_yn(
                    "handle_action", _( "Abandon this character?" ) ) ) {
                if( ccb::sim::prompts::confirm_combat_yn(
                        "handle_action", _( "This will kill your character.  Continue?" ) ) ) {
                    player_character.set_moves( 0 );
                    ccb::domains::character::place_corpse( player_character,  &here );
                    g_inst.sim_world().uquit = QUIT_SUICIDE;
                }
            }
            break;
        }

        case ACTION_SAVE:
#ifdef MP_ENABLED
            if( cata_mp::is_client_mode() ) {
                if( ccb::sim::prompts::confirm_combat_yn(
                        "handle_action", _( "Disconnect from the co-op host?" ) ) ) {
                    if( g_inst.save() ) {
                        ccb::domains::character::use_local_map_memory( player_character );
                        player_character.set_moves( 0 );
                        g_inst.sim_world().uquit = QUIT_NOSAVED;
                        cata_mp::mp_notify_session_ending();
                    } else {
                        add_msg( m_bad, _( "Could not save your exploration memory.  Retry before disconnecting." ) );
                    }
                }
            } else {
                if( ccb::sim::prompts::confirm_combat_yn(
                        "handle_action", _( "Save and quit?" ) ) ) {
                    if( g_inst.save() ) {
                        g_inst.discard_dimension_rollback_snapshot();
                        cata_mp::mp_notify_session_ending();
                        player_character.set_moves( 0 );
                        g_inst.sim_world().uquit = QUIT_SAVED;
                        cata_mp::mp_log( "[mp-quit] HOST save&quit: saved + notified, g_inst.sim_world().uquit=QUIT_SAVED set" );
                    }
                }
            }
#else
            {
                if( ccb::sim::prompts::confirm_combat_yn(
                        "handle_action", _( "Save and quit?" ) ) ) {
                    if( g_inst.save() ) {
                        g_inst.discard_dimension_rollback_snapshot();
                        player_character.set_moves( 0 );
                        g_inst.sim_world().uquit = QUIT_SAVED;
                    }
                }
            }
#endif
            break;

        case ACTION_QUICKSAVE:
            g_inst.quicksave();
#ifdef MP_ENABLED
            cata_mp::mp_after_quicksave();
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
            ccb::sim::prompts::show_character_info( player_character, true );
            break;

        case ACTION_MAP:
            if( !here.is_outside( player_character.pos_bub() ) ) {
                uistate.overmap_visible_weather = false;
            }
            if( you_know_where_you_are() ) {
                ccb::sim::prompts::omap_display();
            } else {
                add_msg( m_info, _( "You have no idea where you are." ) );
            }
            break;

        case ACTION_SKY:
            if( here.is_outside( player_character.pos_bub() ) ) {
                ccb::sim::prompts::omap_display_visible_weather();
            } else {
                add_msg( m_info, _( "You can't see the sky from here." ) );
            }
            break;

        case ACTION_MISSIONS:
            ccb::sim::prompts::show_missions_list();
            break;

        case ACTION_DIARY:
            ccb::sim::prompts::show_diary_ui( ccb::domains::character::get_avatar_diary( player_character ) );
            break;

        case ACTION_FACTIONS:
            ccb::sim::prompts::show_factions_ui( *g_inst.sim_world().faction_manager_ptr );
            break;

        case ACTION_MORALE:
            ccb::domains::character::disp_morale( player_character );
            break;

        case ACTION_MEDICAL:
            if( ccb::sim::prompts::show_medical_menu( player_character ) ) {
                return false;
            }
            break;

        case ACTION_BODYSTATUS:
            ccb::sim::prompts::show_bodygraph( get_player_character(), "" );
            break;

        case ACTION_MESSAGES:
            Messages::display_messages();
            break;

        case ACTION_HELP:
            ccb::sim::prompts::show_help_ui( get_help() );
            break;

        case ACTION_OPTIONS:
            ccb::sim::prompts::show_options_ui( true, false, true );
            break;

        case ACTION_AUTOPICKUP:
            ccb::sim::prompts::show_auto_pickup_player_ui();
            break;

        case ACTION_AUTONOTES:
            ccb::sim::prompts::show_auto_note_ui();
            break;

        case ACTION_SAFEMODE:
            ccb::sim::prompts::show_safemode_ui( get_safemode() );
            break;

        case ACTION_DISTRACTION_MANAGER:
            ccb::sim::prompts::show_distraction_manager_ui();
            break;

        case ACTION_COLOR:
            ccb::sim::prompts::show_color_manager_ui( all_colors );
            break;

        case ACTION_WORLD_MODS: {
            std::vector<std::string> mod_ids;
            mod_ids.reserve( world_generator->current_world->active_mod_order.size() );
            for( const mod_id &id : world_generator->current_world->active_mod_order ) {
                mod_ids.push_back( id.str() );
            }
            ccb::sim::prompts::show_active_world_mods_ui( mod_ids );
            break;
        }

        case ACTION_EXPORT_BUG_REPORT_ARCHIVE:
            debug_menu::export_save_archive_and_game_report();
            break;

        case ACTION_DEBUG:
            if( MAP_SHARING::isCompetitive() && !MAP_SHARING::isDebugger() ) {
                break;    //don't do anything when sharing and not debugger
            }
            ccb::sim::prompts::show_debug_menu();
            break;

        case ACTION_TOGGLE_FULLSCREEN:
            ccb::sim::session::toggle_fullscreen();
            break;

        case ACTION_TOGGLE_PIXEL_MINIMAP:
            ccb::sim::session::toggle_pixel_minimap();
            break;

        case ACTION_TOGGLE_PANEL_ADM:
            ccb::sim::prompts::show_panel_adm_ui();
            break;

        case ACTION_RELOAD_TILESET:
            ccb::sim::session::reload_tileset();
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
            ccb::sim::session::zoom_in();
            ccb::sim::session::mark_main_ui_resize();
            break;

        case ACTION_ZOOM_OUT:
            ccb::sim::session::zoom_out();
            ccb::sim::session::mark_main_ui_resize();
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
