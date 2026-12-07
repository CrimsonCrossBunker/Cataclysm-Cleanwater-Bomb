#define MP_ENABLED

#include "game.h"
#include "domains/game/sim_world.h"

#include "domains/combat/combat_internal.h"
#include "legacy_frontends/input/action_dispatch.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/prompts/session_prompt_port.h"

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
#include "activities/activity_actor_definitions.h"
#include "sim/prompts/inventory_prompt_port.h"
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
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/diary.h"
#include "domains/systems/distraction_manager.h"
#include "domains/game/do_turn.h"
#include "domains/character/character_actions.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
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
#include "domains/map/level_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/combat/melee.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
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
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"

#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "domains/character/char_movement_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

enum class direction : unsigned int;

static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_laserlocked( "laserlocked" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );
static const trait_id trait_PROF_CHURL( "PROF_CHURL" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );
static const trait_id trait_WAYFARER( "WAYFARER" );

bool game::do_regular_action( action_id &act, avatar &player_character,
                              const std::optional<tripoint_bub_ms> &mouse_target )
{
    using namespace ccb::internal::combat_split;

#if defined(__ANDROID__)
    // Android button management is a Java-side screen.  Handle it before
    // touching map/terrain or movement-mode state; the main-menu path can be
    // entered while those world objects are not ready for a regular action.
    if( act == ACTION_MANAGE_ANDROID_EXTRA_BUTTONS ) {
        ccb::sim::session::android_handle_extra_buttons();
        return false;
    }
#endif

#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() ) {
        if( const std::optional<bool> handled = do_regular_action_client_mp_common( *this, act,
            player_character ) ) {
            return *handled;
        }
        if( act == ACTION_LIST_ITEMS ) {
            ccb::domains::game::list_surroundings( runtime() );
            return false;
        }
        if( act == ACTION_PICKUP || act == ACTION_PICKUP_ALL ) {
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                if( act == ACTION_PICKUP_ALL ) {
                    pickup_all();
                } else {
                    pickup();
                }
            } );
            return true;
        }
        if( act == ACTION_DROP || act == ACTION_DIR_DROP ) {
            tripoint_bub_ms drop_pos = player_character.pos_bub();
            if( act == ACTION_DIR_DROP ) {
                const std::optional<ccb::protocol::world_coord> pnt =
                    ccb::sim::prompts::choose_adjacent_tile( _( "Drop where?" ) );
                if( !pnt ) {
                    return true;
                }
                drop_pos = tripoint_bub_ms( pnt->x, pnt->y, pnt->z );
            }
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                drop_in_direction( drop_pos );
            } );
            if( player_character.mind().activity ) {
                add_msg( m_info, _( "Now dropping items, %s to interrupt." ),
                         press_x( ACTION_PAUSE ) );
            }
            return true;
        }
    }

    // Host waiting for client action: allow pure UI actions, block everything else.
    if( cata_mp::is_hosting() && player_character.get_moves() <= 0 ) {
        if( !is_host_ui_action( act ) ) {
            cata_mp::mp_log( "[cdda-mp] HOST-LOCKED-BLOCK: act=" + std::to_string( act ) );
            return false;
        }
        cata_mp::mp_log( "[cdda-mp] HOST-LOCKED-ALLOW: act=" + std::to_string( act ) );
    }
#endif

    map &here = get_map();

    item_location weapon = player_character.get_wielded_item();
    const bool in_shell = player_character.has_active_mutation( trait_SHELL2 )
                          || player_character.has_active_mutation( trait_SHELL3 );

    const std::map<action_id, std::string> &disabled_mounted = actions_disabled_mounted();
    const std::map<action_id, std::string> &disabled_in_shell = actions_disabled_in_shell();
    const std::map<action_id, std::string> &disabled_while_handless_shapeshifted =
        actions_disabled_in_handless_temporary_shapeshift();

    if( in_shell && disabled_in_shell.count( act ) > 0 ) {
        add_msg( m_info, disabled_in_shell.at( act ) );
        return true;
    }

    if( sim_world().u.has_effect( effect_incorporeal ) && actions_disabled_in_incorporeal().count( act ) > 0 ) {
        add_msg( m_info, _( "You lack the substance to affect anything." ) );
        return true;
    }

    if( sim_world().u.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) &&
        disabled_while_handless_shapeshifted.count( act ) > 0 ) {
        add_msg( m_info, _( "You can't do that while shapeshifted." ) );
        return true;
    }

    if( player_character.is_mounted() && disabled_mounted.count( act ) > 0 ) {
        add_msg( m_info, disabled_mounted.at( act ) );
        return true;
    }

    const std::vector<action_id> &move_mode_actions = actions_move_mode();
    const bool is_actions_move_mode = std::find( move_mode_actions.begin(),
        move_mode_actions.end(), act ) != move_mode_actions.end();
    // Are we performing an action that is not a move mode action?
    int desired_move_mode_cost = 0;
    if( ccb::domains::character::is_waiting_to_change_mode_mode( player_character ) && !is_actions_move_mode ) {
        move_mode_id desired_move = player_character.get_desired_move_mode();
        if( player_character.can_switch_to( desired_move ) ) {
            desired_move_mode_cost = player_character.move_mode_switch_cost( player_character.body_state().move_mode,
                desired_move );
            player_character.set_movement_mode( desired_move );
            if( player_character.body_state().move_mode == desired_move ) {
                player_character.mod_moves( -desired_move_mode_cost );
            } else {
                debugmsg( "Player unable to change from move_mode(%s) to desired_move_mode(%s)",
                          player_character.body_state().move_mode.c_str(), desired_move.c_str() );
            }
        }
    }

    switch( act ) {
        case ACTION_NULL: // dummy entry
        case NUM_ACTIONS: // dummy entry
        case ACTION_ACTIONMENU: // handled above
        case ACTION_MAIN_MENU:
        case ACTION_KEYBINDINGS:
            break;

        case ACTION_TIMEOUT:
#ifdef MP_ENABLED
            if( cata_mp::is_client_mode() && player_character.mind().activity ) {
                break;
            }
#endif
            if( check_safe_mode_allowed( false ) ) {
                ccb::domains::character::pause( player_character );
            }
            break;

        case ACTION_PAUSE:
            if( check_safe_mode_allowed() ) {
                ccb::domains::character::pause( player_character );
            }
            break;

        case ACTION_CYCLE_MOVE:
            ccb::domains::character::cycle_desired_move_mode( player_character );
            break;

        case ACTION_CYCLE_MOVE_REVERSE:
            ccb::domains::character::cycle_desired_move_mode_reverse( player_character );
            break;

        case ACTION_RESET_MOVE:
            ccb::domains::character::set_walk_mode_desired( player_character );
            break;

        case ACTION_TOGGLE_RUN:
            ccb::domains::character::toggle_run_mode_desired( player_character );
            break;

        case ACTION_TOGGLE_CROUCH:
            ccb::domains::character::toggle_crouch_mode_desired( player_character );
            break;

        case ACTION_TOGGLE_PRONE:
            ccb::domains::character::toggle_prone_mode_desired( player_character );
            break;

        case ACTION_OPEN_MOVEMENT:
            action_open_movement_mode_menu();
            break;

        case ACTION_MOVE_FORTH:
        case ACTION_MOVE_FORTH_RIGHT:
        case ACTION_MOVE_RIGHT:
        case ACTION_MOVE_BACK_RIGHT:
        case ACTION_MOVE_BACK:
        case ACTION_MOVE_BACK_LEFT:
        case ACTION_MOVE_LEFT:
        case ACTION_MOVE_FORTH_LEFT:
            if( has_radio_car_binding( player_character ) ) {
                if( const auto binding = read_radio_car_binding( player_character, here ) ) {
                    drive_radio_car( player_character, here,
                                     get_delta_from_movement_action( act, iso_rotate::yes ), *binding );
                } else {
                    disconnect_radio_car( player_character );
                }
            } else if( has_vehicle_control( player_character ) ) {
                // vehicle control uses x for steering and y for ac/deceleration,
                // so no rotation needed
                action_pldrive( get_delta_from_movement_action( act, iso_rotate::no ) );
            } else {
                if( run_avatar_walk_action( act, player_character, here, desired_move_mode_cost,
                                            weapon, sim_world().auto_travel_mode, destination_preview ) ) {
                    return true;
                }
            }
            break;
        case ACTION_MOVE_DOWN:
        case ACTION_MOVE_UP: {
            const int direction = act == ACTION_MOVE_UP ? 1 : -1;
            // Aircraft controls take priority over ladders under the pilot.
            if( vehicle *craft = controlled_vehicle( player_character, here ); craft &&
                ccb::domains::vehicles::kinematics::is_aircraft( *(craft),  here ) ) {
                action_pldrive( tripoint_rel_ms( 0, 0, direction ) );
            } else {
                const auto pending_move = capture_automove_step( player_character, here,
                    player_character.pos_abs() + tripoint_rel_ms( 0, 0, direction ) );
                const character_action_guard mover( player_character );
                const auto move_context = here.get_context_reference();
                const auto choice = ccb::legacy_frontends::menus::run_with_interactive_choices(
                g->runtime(), [&]() {
                    return query_vertical_move( player_character, here, direction );
                } );
                if( choice && mover && move_context ) {
                    execute_vertical_move( player_character, here, *choice );
                }
                if( !mover ) {
                    return true;
                }
                if( pending_move ) {
                    pending_move->finish( player_character, here, !choice );
                }
                if( !move_context ) {
                    return true;
                }
            }
            break;
        }

        case ACTION_OPEN:
            player_character.assign_activity( open_tile_activity_actor( std::nullopt ) );
            break;

        case ACTION_CLOSE:
            if( player_character.is_mounted() ) {
                auto *mon = player_character.body_state().mounted_creature.get();
                if( !mon->has_flag( mon_flag_RIDEABLE_MECH ) ) {
                    add_msg( m_info, _( "You can't close things while you're riding." ) );
                }
            } else {
                action_close( mouse_target );
            }
            break;

        case ACTION_SMASH:
            if( has_vehicle_control( player_character ) ) {
                handbrake( here );
            } else {
                action_smash( mouse_target );
            }
            break;

        case ACTION_EXAMINE:
        case ACTION_EXAMINE_AND_PICKUP:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                if( mouse_target ) {
                    // Examine including item pickup if ACTION_EXAMINE_AND_PICKUP is used
                    examine( *mouse_target, act == ACTION_EXAMINE_AND_PICKUP );
                } else {
                    examine( act == ACTION_EXAMINE_AND_PICKUP );
                }
            } );
            break;

        case ACTION_ADVANCEDINV:
            ccb::sim::prompts::create_advanced_inv();
            break;

        case ACTION_PICKUP:
        case ACTION_PICKUP_ALL:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                if( mouse_target ) {
                    pickup( *mouse_target );
                } else {
                    if( act == ACTION_PICKUP_ALL ) {
                        pickup_all();
                    } else {
                        pickup();
                    }
                }
            } );
            break;

        case ACTION_GRAB:
            action_grab( mouse_target );
            break;
        case ACTION_HAUL:
            action_haul();
            break;
        case ACTION_HAUL_TOGGLE:
            action_haul_toggle();
            break;

        case ACTION_BUTCHER:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                butcher( mouse_target );
            } );
            break;

        case ACTION_CHAT: {
#ifdef MP_ENABLED
            const int pre_chat_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                chat( mouse_target );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_chat_moves );
#endif
            break;
        }

        case ACTION_PEEK:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                if( mouse_target ) {
                    peek( *mouse_target );
                } else {
                    peek();
                }
            } );
            break;

        case ACTION_LIST_ITEMS:
            ccb::domains::game::list_surroundings( runtime() );
            break;

        case ACTION_ZONES:
            if( !cata_mp::client_query_zones() ) {
                ccb::sim::prompts::display_zone_manager_ui();
            }
            break;

        case ACTION_LOOT:
            ccb::sim::prompts::display_zone_actions_ui();
            break;

        case ACTION_INVENTORY:
            ccb::sim::prompts::inv_common();
            break;

        case ACTION_COMPARE:
            ccb::sim::prompts::inv_compare( std::nullopt );
            break;

        case ACTION_ORGANIZE:
            ccb::sim::prompts::inv_swap_letters();
            break;

        case ACTION_OPEN_CONSUME:
            if( !avatar_action::eat_here( player_character ) ) {
                open_consume_item_menu();
            }
            break;

        case ACTION_UNLOAD_CONTAINER: {
            // You CAN drop things to your own tile while in the shell.
#ifdef MP_ENABLED
            const int pre_unload_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                unload_container( mouse_target );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_unload_moves );
#endif
            break;
        }

        case ACTION_DROP: {
#ifdef MP_ENABLED
            const int pre_drop_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                drop_in_direction( player_character.pos_bub() );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_drop_moves );
#endif
            break;
        }
        case ACTION_DIR_DROP: {
            std::optional<tripoint_bub_ms> pnt = mouse_target;
            if( !pnt ) {
                if( const std::optional<ccb::protocol::world_coord> wc =
                        ccb::sim::prompts::choose_adjacent_tile( _( "Drop where?" ) ) ) {
                    pnt = tripoint_bub_ms( wc->x, wc->y, wc->z );
                }
            }
            if( pnt ) {
                if( *pnt != player_character.pos_bub() && in_shell ) {
                    add_msg( m_info, _( "You can't drop things to another tile while you're in your shell." ) );
                } else {
                    // MP-HOOK: verify - non-animation branch timeout and MP poll hooks
#ifdef MP_ENABLED
                    const int pre_drop_moves = player_character.get_moves();
#endif
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        drop_in_direction( *pnt );
                    } );
#ifdef MP_ENABLED
                    cata_mp::mp_client_post_action( pre_drop_moves );
#endif
                }
            }
            break;
        }
        case ACTION_CONTROL_VEHICLE:
            if( player_character.is_mounted() ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    ccb::domains::character::dismount( player_character );
                } );
            } else if( player_character.has_trait( trait_WAYFARER ) ) {
                add_msg( m_info, _( "You refuse to take control of this vehicle." ) );
            } else {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    control_vehicle( mouse_target );
                } );
            }
            break;

        case ACTION_TOGGLE_AUTO_TRAVEL_MODE:
            sim_world().auto_travel_mode = !sim_world().auto_travel_mode;
            add_msg( m_info, sim_world().auto_travel_mode ? _( "Auto travel mode ON!" ) : _( "Auto travel mode OFF!" ) );
            break;

        case ACTION_TOGGLE_SAFEMODE:
            if( sim_world().safe_mode == SAFE_MODE_OFF ) {
                set_safe_mode( SAFE_MODE_ON );
                sim_world().mostseen = 0;
                add_msg( m_info, _( "Safe mode ON!" ) );
            } else {
                sim_world().turnssincelastmon = 0_turns;
                set_safe_mode( SAFE_MODE_OFF );
                add_msg( m_info, get_option<bool>( "AUTOSAFEMODE" )
                         ? _( "Safe mode OFF!  (Auto safe mode still enabled!)" ) : _( "Safe mode OFF!" ) );
            }
            if( player_character.has_effect( effect_laserlocked ) ) {
                player_character.remove_effect( effect_laserlocked );
                sim_world().safe_mode_warning_logged = false;
            }
            break;

        case ACTION_TOGGLE_AUTOSAFE: {
            // Set Auto reactivate safe mode to x
            action_set_next_option( "AUTOSAFEMODE" );
            break;
        }

        case ACTION_IGNORE_ENEMY:
            if( sim_world().safe_mode == SAFE_MODE_STOP ) {
                add_msg( m_info, _( "Ignoring enemy!" ) );
                for( auto &elem : ccb::domains::character::get_mon_visible( player_character ).new_seen_mon ) {
                    monster &critter = *elem;
                    critter.ignoring = rl_dist( player_character.pos_bub(), critter.pos_bub() );
                }
                set_safe_mode( SAFE_MODE_ON );
            } else if( player_character.has_effect( effect_laserlocked ) ) {
                if( player_character.has_trait( trait_PROF_CHURL ) ) {
                    add_msg( m_warning, _( "You make the sign of the cross." ) );
                } else {
                    add_msg( m_info, _( "Ignoring laser targeting!" ) );
                }
                player_character.remove_effect( effect_laserlocked );
                sim_world().safe_mode_warning_logged = false;
            }
            break;

        case ACTION_WHITELIST_ENEMY:
            if( sim_world().safe_mode == SAFE_MODE_STOP && !get_safemode().empty() ) {
                get_safemode().add_rule( get_safemode().lastmon_whitelist, Creature::Attitude::ANY, 0,
                                         rule_state::WHITELISTED );
                add_msg( m_info, _( "Creature whitelisted: %s" ), get_safemode().lastmon_whitelist );
                set_safe_mode( SAFE_MODE_ON );
                sim_world().mostseen = 0;
            } else {
                ccb::sim::prompts::show_safemode_ui( get_safemode() );
            }
            break;

        case ACTION_WORKOUT:
            player_character.assign_activity( workout_activity_actor( player_character.pos_bub() ) );
            break;

        case ACTION_ITEMACTION:
            ccb::sim::prompts::item_action_menu_default();
            break;

        default:
            if( const std::optional<bool> handled = do_regular_action_items_and_combat( *this, act,
                player_character, weapon, here ) ) {
                return *handled;
            }
            if( const std::optional<bool> handled = do_regular_action_toggles_and_system( *this, act,
                player_character, here ) ) {
                return *handled;
            }
            break;
    }

    return true;
}
