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

void action_pldrive( const tripoint_rel_ms &p )
{
    if( g->check_safe_mode_allowed() ) {
        drive_vehicle( get_avatar(), get_map(), p );
    }
}

void action_pldrive( point_rel_ms d )
{
    action_pldrive( tripoint_rel_ms( d, 0 ) );
}

void action_close( const std::optional<tripoint_bub_ms> &p = std::nullopt )
{
    map &here = get_map();

    std::optional<tripoint_bub_ms> pnt = p;
    if( !pnt ) {
        pnt = choose_adjacent_highlight(
                  here, _( "Close where?" ),
                  pgettext( "no door, gate, etc.", "There is nothing that can be closed nearby." ),
                  ACTION_CLOSE, false );
    }

    if( pnt ) {
        get_player_character().assign_activity( close_tile_activity_actor( *pnt ) );
    }
}

void action_set_next_option( const std::string &option )
{
    get_options().get_option( option ).setNext();
    get_options().save();
    add_msg( _( "Set %s to %s." ),
             get_options().get_option( option ).getMenuText(),
             get_options().get_option( option ).getValueName() );
}

void action_auto_features_warn()
{
    if( !get_option<bool>( "AUTO_FEATURES" ) ) {
        const options_manager::cOpt &auto_features = get_options().get_option( "AUTO_FEATURES" );
        add_msg( _( "Warning: Options > %s > %s > %s set to %s." ),
                 auto_features.getPage(),
                 auto_features.getGroupName(),
                 auto_features.getMenuText(),
                 auto_features.getValueName()  // false in locale
               );
    }
}

// Collect UI choices without changing the world. Local and remote players use
// the same native operation; remote clients wait for its authoritative result.
void action_grab( const std::optional<tripoint_bub_ms> &p = std::nullopt )
{
    avatar &who = get_avatar();
    std::optional<tripoint_bub_ms> target = p;
    if( who.get_grab_type() != object_type::NONE ) {
        target = who.pos_bub();
    } else if( !target ) {
        target = choose_adjacent( _( "Grab where?" ) );
    }
    if( !target ) {
        return;
    }
    const auto choice = query_grab( who, get_map(), *target );
    if( !choice ) {
        return;
    }
#ifdef MP_ENABLED
    if( cata_mp::client_grab( *choice ) ) {
        return;
    }
#endif
    execute_grab( who, get_map(), *choice );
}

void action_haul()
{
    Character &player_character = get_player_character();

    bool hauling = player_character.is_hauling();
    bool autohaul = player_character.is_autohauling();
    std::vector<item_location> &haul_list = player_character.haul_list;
    std::vector<item_location> haulable_items = get_map().get_haulable_items(
            player_character.pos_bub() );
    int haul_qty = haul_list.size();
    std::string &haul_filter = player_character.hauling_filter;


    std::string help_header =
        _( "Select items on current tile to haul with you as you move.\nIf autohaul is enabled, you will automatically add encountered items to the haul.\nYou can set a filter to limit which items are automatically added." );

    std::string status_header;
    if( hauling && autohaul ) {
        if( haul_qty == 0 ) {
            status_header =
                _( "You are currently not hauling any items, but autohaul is enabled, so any new items encountered on the ground will be hauled." );
        } else {
            status_header = string_format(
                                _( "You are currently hauling %d items.\nAutohaul is enabled, so any new items encountered on the ground will be hauled." ),
                                haul_qty );
        }
    }

    if( hauling && !autohaul ) {
        if( haul_qty == 0 ) {
            status_header = _( "You are currently hauling nothing.\nAutohaul is disabled." );
        } else {
            status_header = string_format( _( "You are currently hauling %d items.\nAutohaul is disabled." ),
                                           haul_qty );
        }
    }

    if( !hauling ) {
        status_header =
            _( "You are currently not hauling.  Select items to haul or enable autohaul to start." );
    }

    if( status_header.empty() ) {
        debugmsg( "Failed to construct status header for haul interface" );
    }

    status_header += haul_filter.empty() ? _( "\nAutohaul filter not set." ) : string_format(
                         _( "\nAutohaul filter: %s" ), haul_filter );

    const std::string menu_text = help_header + "\n\n" + status_header;
    const std::string autohaul_label = autohaul ? _( "Disable autohaul" ) : _( "Enable autohaul" );

    int menu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "stop", _( "Stop hauling" ), hauling },
            { 1, "all", _( "Haul everything here" ), !haulable_items.empty() },
            { 2, "select", _( "Choose items to haul" ), !haulable_items.empty() },
            { 3, "autohaul", autohaul_label, true },
            { 4, "filter", _( "Edit autohaul filter" ), true },
            { 9, "cancel", _( "Cancel" ), true },
        };
        menu_ret = resolve_headless_choice(
                       ccb::core::try_headless_choose( "handle_action", menu_text, options, true ),
                       options );
    } else {
        uilist menu;
        menu.text = menu_text;

        input_context ctxt = get_default_mode_input_context();
        std::vector<input_event> haul_keys = ctxt.keys_bound_to( "haul" );
        int haul_key = haul_keys.empty() ? '\\' : haul_keys.front().sequence.front();

        menu.entries.emplace_back( 0, hauling, hauling ? haul_key : 'h', _( "Stop hauling" ) );
        menu.entries.emplace_back( 1, !haulable_items.empty(), !hauling ? haul_key : 'h',
                                   _( "Haul everything here" ) );
        menu.entries.emplace_back( 2, !haulable_items.empty(), 'p', _( "Choose items to haul" ) );
        menu.entries.emplace_back( 3, true, 'a', autohaul_label );
        menu.entries.emplace_back( 4, true, 'f', _( "Edit autohaul filter" ) );
        menu.entries.emplace_back( 9, true, 'c', _( "Cancel" ) );

        menu.query();
        menu_ret = menu.ret;
    }

    hauling_selection choice;
    choice.position = player_character.pos_abs();
    switch( menu_ret ) {
        case 0:
            choice.action = "stop";
            break;
        case 1:
            choice.action = "all";
            break;
        case 2: {
            inventory_haul_selector selector( player_character );
            selector.add_map_items( player_character.pos_bub() );
            selector.apply_selection( player_character.haul_list );
            selector.set_title( _( "Select items to haul" ) );
            selector.set_hint( _( "To select items, type a number before selecting." ) );
            const drop_locations result = selector.execute( true );
            choice.action = "select";
            for( const drop_location &entry : result ) {
                choice.items.push_back( { capture_item_source( player_character, entry.first ), entry.second } );
            }
            break;
        }
        case 3:
            choice.action = "autohaul";
            choice.enable_autohaul = !autohaul;
            break;
        case 4: {
            choice.action = "filter";
            if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                    "handle_action", _( "Filter:" ), player_character.hauling_filter ) ) {
                choice.filter = *res;
            } else if( ccb::core::has_active_ui_prompt_hook() ) {
                choice.filter = player_character.hauling_filter;
            } else {
                string_input_popup_imgui filter_popup( 50, player_character.hauling_filter );
                filter_popup.set_label( _( "Filter:" ) );
                filter_popup.set_description( item_filter_rule_string( item_filter_type::FILTER ), c_white, true );
                filter_popup.set_identifier( "item_filter" );
                choice.filter = filter_popup.query();
            }
            break;
        }
        default:
            return;
    }
#ifdef MP_ENABLED
    if( cata_mp::client_hauling( choice ) ) {
        return;
    }
#endif
    execute_hauling( player_character, get_map(), choice );
}

void action_haul_toggle()
{
    Character &who = get_player_character();
    hauling_selection choice;
    choice.position = who.pos_abs();
    choice.action = who.is_hauling() ? "stop" : "all";
    choice.enable_autohaul = !who.is_hauling();
#ifdef MP_ENABLED
    if( cata_mp::client_hauling( choice ) ) {
        return;
    }
#endif
    execute_hauling( who, get_map(), choice );
}

void action_smash( const std::optional<tripoint_bub_ms> &p = std::nullopt )
{
    const bool allow_floor_bash = debug_mode && !cata_mp::is_client_mode();
    std::optional<tripoint_bub_ms> smashp_ = p;
    if( !smashp_ ) {
        smashp_ = choose_adjacent( _( "Smash where?" ),
                                   allow_floor_bash );
    }
    if( !smashp_ ) {
        return;
    }
    tripoint_bub_ms smashp = *smashp_;
    if( cata_mp::is_client_mode() ) {
        cata_mp::client_start_smash( smashp );
        return;
    }

    map &here = get_map();
    if( !melee::has_revivable_corpse( here, smashp ) &&
        !g->warn_player_maybe_anger_local_faction( true ) ) {
        return;
    }

    avatar &player_character = get_avatar();
    Character::smash_result res = player_character.smash( here, smashp );
    if( res.did_smash && !res.success && res.can_smash ) {
        const std::string prompt_msg = _( "Keep smashing until destroyed?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "handle_action", prompt_msg );
        if( ans ? *ans : query_yn( prompt_msg ) ) {
            player_character.assign_activity( bash_activity_actor( smashp ) );
        }
    }
}

} // namespace ccb::internal::combat_split

void game::execute_contextual_action( const action_id action, const tripoint_bub_ms &target )
{
    map &here = get_map();
    avatar &player_character = get_avatar();

    if( !can_interact_at( action, here, target ) ) {
        add_msg( m_info, _( "That action is no longer available at the selected tile." ) );
        return;
    }

    const bool vertical_action = action == ACTION_MOVE_UP || action == ACTION_MOVE_DOWN;
    if( ( vertical_action && target != player_character.pos_bub() ) ||
        ( !vertical_action && square_dist( target.xy(), player_character.pos_bub().xy() ) > 1 ) ) {
        add_msg( m_info, _( "You are no longer close enough to perform that action." ) );
        return;
    }

    switch( action ) {
        case ACTION_OPEN:
            player_character.assign_activity( open_tile_activity_actor( target ) );
            break;
        case ACTION_CLOSE:
            if( player_character.is_mounted() &&
                !player_character.mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
                add_msg( m_info, _( "You can't close things while you're riding." ) );
            } else {
                ccb::internal::combat_split::action_close( target );
            }
            break;
        case ACTION_EXAMINE:
            examine( target );
            break;
        case ACTION_PICKUP:
            pickup( target );
            break;
        case ACTION_BUTCHER:
            butcher( target );
            break;
        case ACTION_CHAT:
            chat( target );
            break;
        case ACTION_MOVE_UP:
        case ACTION_MOVE_DOWN: {
            const int direction = action == ACTION_MOVE_UP ? 1 : -1;
            if( !cata_mp::client_query_vertical_move( direction ) ) {
                if( const auto choice = query_vertical_move( player_character, here, direction ) ) {
                    execute_vertical_move( player_character, here, *choice );
                }
            }
            break;
        }
        default:
            add_msg( m_info, _( "That action cannot be queued." ) );
            break;
    }
}
