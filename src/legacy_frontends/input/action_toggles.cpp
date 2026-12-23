#include "sim/session/sim_ui_marshal_port.h"
#include "domains/game/sim_world.h"
#define MP_ENABLED


#include "domains/combat/combat_internal.h"
#include "domains/game/world_ops.h"
#include "game.h"
#include "legacy_frontends/input/action_dispatch.h"

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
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

#include "domains/game/action.h"
#include "core/android_ui_mode.h" // IWYU pragma: keep
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/character_ui.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/character/diary.h"
#include "domains/systems/distraction_manager.h"
#include "domains/game/do_turn.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/game/gamemode.h"
#include "domains/movement/grab.h"
#include "domains/items/gun_mode.h"
#include "domains/items/hauling.h"
#include "domains/systems/help.h"
#include "domains/systems/input_enums.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/prompts/combat_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/map/level_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/combat/melee.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/movement/move_mode.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/movement/walking.h"
#include "domains/character/sleep.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"

#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/map/map.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
#endif

enum class direction : unsigned int;

namespace ccb::internal::combat_split
{

void action_handle_debug_mode()
{
    ccb::sim::prompts::open_debug_mode_menu();
}

namespace
{

void handle_action_save( game &g_inst )
{
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() ) {
        if( !ccb::sim::prompts::confirm_combat_yn(
                "handle_action", _( "Disconnect from the co-op host?" ) ) ) {
            return;
        }
        if( g_inst.save() ) {
            ccb::domains::game::finalize_avatar_quit( g_inst.runtime(), QUIT_NOSAVED, true );
            cata_mp::mp_notify_session_ending();
        } else {
            add_msg( m_bad, _( "Could not save your exploration memory.  Retry before disconnecting." ) );
        }
        return;
    }
    if( ccb::sim::prompts::confirm_combat_yn( "handle_action", _( "Save and quit?" ) ) &&
        g_inst.save() ) {
        g_inst.discard_dimension_rollback_snapshot();
        cata_mp::mp_notify_session_ending();
        ccb::domains::game::finalize_avatar_quit( g_inst.runtime(), QUIT_SAVED, false );
        cata_mp::mp_log( "[mp-quit] HOST save&quit: saved + notified, g_inst.sim_world().uquit=QUIT_SAVED set" );
    }
#else
    if( ccb::sim::prompts::confirm_combat_yn( "handle_action", _( "Save and quit?" ) ) &&
        g_inst.save() ) {
        g_inst.discard_dimension_rollback_snapshot();
        ccb::domains::game::finalize_avatar_quit( g_inst.runtime(), QUIT_SAVED, false );
    }
#endif
}

bool handle_info_or_menu_action( game &g_inst, action_id act, avatar &player_character,
                                 map &here, std::optional<bool> &early_ret )
{
    switch( act ) {
        case ACTION_PL_INFO:
            ccb::sim::prompts::show_character_info( player_character, true );
            return true;
        case ACTION_MAP:
            if( !here.is_outside( player_character.pos_bub() ) ) {
                uistate.overmap_visible_weather = false;
            }
            if( you_know_where_you_are() ) {
                ccb::sim::prompts::omap_display();
            } else {
                add_msg( m_info, _( "You have no idea where you are." ) );
            }
            return true;
        case ACTION_SKY:
            if( here.is_outside( player_character.pos_bub() ) ) {
                ccb::sim::prompts::omap_display_visible_weather();
            } else {
                add_msg( m_info, _( "You can't see the sky from here." ) );
            }
            return true;
        case ACTION_MISSIONS:
            ccb::sim::prompts::show_missions_list();
            return true;
        case ACTION_DIARY:
            ccb::sim::prompts::show_diary_ui( ccb::domains::character::get_avatar_diary( player_character ) );
            return true;
        case ACTION_FACTIONS:
            ccb::sim::prompts::show_factions_ui( *g_inst.sim_world().faction_manager_ptr );
            return true;
        case ACTION_MORALE:
            character_ui::disp_morale( player_character );
            return true;
        case ACTION_MEDICAL:
            if( ccb::sim::prompts::show_medical_menu( player_character ) ) {
                early_ret = false;
            }
            return true;
        case ACTION_BODYSTATUS:
            ccb::sim::prompts::show_bodygraph( get_player_character(), "" );
            return true;
        case ACTION_MESSAGES:
            Messages::display_messages();
            return true;
        case ACTION_HELP:
            ccb::sim::prompts::show_help_ui( get_help() );
            return true;
        case ACTION_OPTIONS:
            ccb::sim::prompts::show_options_ui( true, false, true );
            return true;
        case ACTION_AUTOPICKUP:
            ccb::sim::prompts::show_auto_pickup_player_ui();
            return true;
        case ACTION_AUTONOTES:
            ccb::sim::prompts::show_auto_note_ui();
            return true;
        case ACTION_SAFEMODE:
            ccb::sim::prompts::show_safemode_ui( get_safemode() );
            return true;
        case ACTION_DISTRACTION_MANAGER:
            ccb::sim::prompts::show_distraction_manager_ui();
            return true;
        case ACTION_COLOR:
            ccb::sim::prompts::show_color_manager_ui( all_colors );
            return true;
        case ACTION_WORLD_MODS: {
            std::vector<std::string> mod_ids;
            mod_ids.reserve( world_generator->current_world->active_mod_order.size() );
            for( const mod_id &id : world_generator->current_world->active_mod_order ) {
                mod_ids.push_back( id.str() );
            }
            ccb::sim::prompts::show_active_world_mods_ui( mod_ids );
            return true;
        }
        case ACTION_EXPORT_BUG_REPORT_ARCHIVE:
            debug_menu::export_save_archive_and_game_report();
            return true;
        case ACTION_DEBUG:
            if( !MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger() ) {
                ccb::sim::prompts::show_debug_menu();
            }
            return true;
        default:
            return false;
    }
}

void cycle_thief_mode( avatar &player_character )
{
    const std::string mode = player_character.get_value( "THIEF_MODE" ).str();
    if( mode == "THIEF_ASK" ) {
        player_character.set_value( "THIEF_MODE", "THIEF_HONEST" );
        //~ Thief mode cycled between THIEF_ASK/THIEF_HONEST/THIEF_STEAL
        add_msg( _( "Thief mode: Always Honest - you will not pick up others' belongings." ) );
    } else if( mode == "THIEF_HONEST" ) {
        player_character.set_value( "THIEF_MODE", "THIEF_STEAL" );
        //~ Thief mode cycled between THIEF_ASK/THIEF_HONEST/THIEF_STEAL
        add_msg( _( "Thief mode: Always Steal - you will pick up others' belongings without prompting." ) );
    } else if( mode == "THIEF_STEAL" ) {
        player_character.set_value( "THIEF_MODE", "THIEF_ASK" );
        //~ Thief mode cycled between THIEF_ASK/THIEF_HONEST/THIEF_STEAL
        add_msg( _( "Thief mode: Default - you will be prompted when picking up owned items." ) );
    } else {
        add_msg( _( "THIEF_MODE CONTAINED BAD VALUE [ %s ]!" ),
                 player_character.get_value( "THIEF_MODE" ).to_string() );
    }
}

void handle_system_toggle_action( game &g_inst, action_id act, avatar &player_character )
{
    switch( act ) {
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
            action_set_next_option( "AUTO_FEATURES" );
            break;
        case ACTION_TOGGLE_AUTO_PULP_BUTCHER:
            action_set_next_option( "AUTO_PULP_BUTCHER" );
            action_auto_features_warn();
            break;
        case ACTION_TOGGLE_AUTO_MINING:
            action_set_next_option( "AUTO_MINING" );
            action_auto_features_warn();
            break;
        case ACTION_TOGGLE_THIEF_MODE:
            cycle_thief_mode( player_character );
            break;
        case ACTION_TOGGLE_AUTO_FORAGING:
            action_set_next_option( "AUTO_FORAGING" );
            action_auto_features_warn();
            break;
        case ACTION_TOGGLE_AUTO_PICKUP:
            action_set_next_option( "AUTO_PICKUP" );
            break;
        case ACTION_TOGGLE_HOUR_TIMER:
            g_inst.toggle_debug_hour_timer();
            break;
        case ACTION_TOGGLE_DEBUG_MODE:
            if( !MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger() ) {
                action_handle_debug_mode();
            }
            break;
        case ACTION_TOGGLE_PREVENT_OCCLUSION:
            action_set_next_option( "PREVENT_OCCLUSION" );
            break;
        case ACTION_ZOOM_IN:
        case ACTION_ZOOM_OUT:
#if defined(TILES)
            if( ccb::sim::session::marshal_to_ui_if_on_sim( [act]() {
                return cata_tiles::handle_render3d_zoom_action( act == ACTION_ZOOM_IN );
            } ) ) {
                g_inst.invalidate_main_ui_adaptor();
                break;
            }
#endif
            if( act == ACTION_ZOOM_IN ) {
                ccb::sim::session::zoom_in();
            } else {
                ccb::sim::session::zoom_out();
            }
            ccb::sim::session::mark_main_ui_resize();
            break;
        default:
            break;
    }
}

} // namespace

std::optional<bool> do_regular_action_toggles_and_system( game &g_inst, action_id &act,
        avatar &player_character, map &here )
{
    std::optional<bool> early_ret;
    if( handle_info_or_menu_action( g_inst, act, player_character, here, early_ret ) ) {
        return early_ret.value_or( true );
    }
    switch( act ) {
        case ACTION_SUICIDE:
            if( ccb::sim::prompts::confirm_combat_yn( "handle_action", _( "Abandon this character?" ) ) &&
                ccb::sim::prompts::confirm_combat_yn(
                    "handle_action", _( "This will kill your character.  Continue?" ) ) ) {
                ccb::domains::game::commit_avatar_suicide( g_inst.runtime() );
            }
            break;
        case ACTION_SAVE:
            handle_action_save( g_inst );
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
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                g_inst.quit_to_last_snapshot();
            } );
            return false;
        case ACTION_ITEMACTION:
            return std::nullopt;
        case ACTION_AUTOATTACK:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                avatar_action::autoattack( player_character, here );
            } );
            break;
        default:
            handle_system_toggle_action( g_inst, act, player_character );
            break;
    }
    return true;
}

} // namespace ccb::internal::combat_split
