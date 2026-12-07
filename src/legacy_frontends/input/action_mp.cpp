#define MP_ENABLED


#include "domains/combat/combat_internal.h"
#include "legacy_frontends/input/action_dispatch.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/input/avatar_action_ui.h"
#include "legacy_frontends/menus/character_ui.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/session/viewport_presentation_port.h"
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
#include "legacy_frontends/legacy_world_globals.h"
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
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"

#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

enum class direction : unsigned int;

static const character_modifier_id
character_modifier_move_mode_move_cost_mod( "move_mode_move_cost_mod" );
static const efftype_id effect_pet( "pet" );
static const flag_id json_flag_MOP( "MOP" );

namespace ccb::internal::combat_split
{

void do_deathcam_action( const action_id &act, avatar &player_character )
{
    switch( act ) {
        case ACTION_CENTER:
            player_character.mind().view_offset.x() = g->driving_view_offset.x();
            player_character.mind().view_offset.y() = g->driving_view_offset.y();
            player_character.mind().view_offset.z() = 0;
            break;

        case ACTION_SHIFT_N:
        case ACTION_SHIFT_NE:
        case ACTION_SHIFT_E:
        case ACTION_SHIFT_SE:
        case ACTION_SHIFT_S:
        case ACTION_SHIFT_SW:
        case ACTION_SHIFT_W:
        case ACTION_SHIFT_NW: {
            static const std::map<action_id, std::pair<point, point>> shift_delta = {
                { ACTION_SHIFT_N, { point::north, point::north_east } },
                { ACTION_SHIFT_NE, { point::north_east, point::east } },
                { ACTION_SHIFT_E, { point::east, point::south_east } },
                { ACTION_SHIFT_SE, { point::south_east, point::south } },
                { ACTION_SHIFT_S, { point::south, point::south_west } },
                { ACTION_SHIFT_SW, { point::south_west, point::west } },
                { ACTION_SHIFT_W, { point::west, point::north_west } },
                { ACTION_SHIFT_NW, { point::north_west, point::north } },
            };
            int soffset = get_option<int>( "MOVE_VIEW_OFFSET" );
            player_character.mind().view_offset += ccb::sim::session::is_tileset_isometric()
                                            ? shift_delta.at( act ).second * soffset
                                            : shift_delta.at( act ).first * soffset;
        }
        break;

        case ACTION_LOOK:
            ccb::sim::prompts::look_around_simple();
            break;

        case ACTION_KEYBINDINGS: // already handled by input context
        default:
            break;
    }
}

void advance_sct_animations( map &here, creature_tracker &creatures, avatar &u )
{
    ccb::sim::session::invalidate_main_ui();

    SCT.advanceAllSteps();

    //Check for creatures on all drawing positions and offset if necessary
    for( auto iter = SCT.vSCT.rbegin(); iter != SCT.vSCT.rend(); ++iter ) {
        const direction oCurDir = iter->getDirection();
        const int width = utf8_width( iter->getText() );
        for( int i = 0; i < width; ++i ) {
            tripoint_bub_ms tmp( iter->getPosX() + i, iter->getPosY(), here.get_abs_sub().z() );
            const Creature *critter = creatures.creature_at( tmp, true );

            if( critter != nullptr && u.sees( here, *critter ) ) {
                i = -1;
                int iPos = iter->getStep() + iter->getStepOffset();
                for( auto iter2 = iter; iter2 != SCT.vSCT.rend(); ++iter2 ) {
                    if( iter2->getDirection() == oCurDir &&
                        iter2->getStep() + iter2->getStepOffset() <= iPos ) {
                        if( iter2->getType() == "hp" ) {
                            iter2->advanceStepOffset();
                        }

                        iter2->advanceStepOffset();
                        iPos = iter2->getStep() + iter2->getStepOffset();
                    }
                }
            }
        }
    }
}

std::optional<bool> do_regular_action_client_mp_common( game &g_inst, action_id &act,
        avatar &player_character )
{
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() ) {
        const bool mp_locked = player_character.get_moves() <= 0;

        // Pure display/UI actions — always free, work even while locked.
        if( act == ACTION_ZOOM_IN ) {
            ccb::sim::session::zoom_in();
            return false;
        }
        if( act == ACTION_ZOOM_OUT ) {
            ccb::sim::session::zoom_out();
            return false;
        }
        if( act == ACTION_LIST_ITEMS ) {
            return std::nullopt;
        }
        if( act == ACTION_MORALE ) {
            character_ui::disp_morale( player_character );
            return false;
        }

        if( act == ACTION_SUICIDE ) {
            add_msg( m_info, _( "Abandoning a character is unavailable to co-op guests." ) );
            return false;
        }

        if( mp_locked ) {
            static const std::set<action_id> menu_allowed_while_locked = {
                ACTION_PICKUP, ACTION_PICKUP_ALL,
                ACTION_BUTCHER, ACTION_LOOT,
                ACTION_CRAFT, ACTION_RECRAFT, ACTION_LONGCRAFT,
                ACTION_DISASSEMBLE,
            };
            static const std::set<action_id> blocked_while_locked = {
                ACTION_WEAR, ACTION_TAKE_OFF, ACTION_WIELD,
                ACTION_EAT, ACTION_OPEN_CONSUME,
                ACTION_DROP, ACTION_DIR_DROP,
                ACTION_UNLOAD, ACTION_UNLOAD_CONTAINER, ACTION_INSERT_ITEM,
                ACTION_MEND, ACTION_SORT_ARMOR,
                ACTION_RELOAD_ITEM, ACTION_RELOAD_WEAPON, ACTION_RELOAD_WIELDED,
                ACTION_USE, ACTION_USE_WIELDED, ACTION_READ,
                ACTION_PASS_ITEM, ACTION_HIGH_FIVE,
                ACTION_CHAT,
                ACTION_FIRE, ACTION_FIRE_BURST, ACTION_FIRE_SWEEP, ACTION_AUTOATTACK, ACTION_ACTIVE_TECHNIQUE,
                ACTION_THROW, ACTION_THROW_WIELDED,
                ACTION_CAST_SPELL, ACTION_RECAST_SPELL,
                ACTION_SMASH,
                ACTION_CONSTRUCT,
                ACTION_GRAB, ACTION_HAUL, ACTION_HAUL_TOGGLE,
                ACTION_OPEN, ACTION_CLOSE, ACTION_PEEK,
                ACTION_EXAMINE, ACTION_EXAMINE_AND_PICKUP,
                ACTION_CONTROL_VEHICLE,
                ACTION_SLEEP, ACTION_WORKOUT, ACTION_WAIT,
            };
            if( menu_allowed_while_locked.count( act ) ) {
                cata_mp::mp_log( "[cdda-mp] CLI-LOCKED-ALLOW: act=" +
                                 std::to_string( act ) );
            } else if( blocked_while_locked.count( act ) ) {
                cata_mp::mp_log( "[cdda-mp] CLI-LOCKED-BLOCK: act=" +
                                 std::to_string( act ) );
                return false;
            }
        }

        const auto mp_dispatch = [&]( const std::string & json ) {
            const bool had_grant = player_character.get_moves() > 0;
            cata_mp::mp_log( std::string( "[cdda-mp] mp_dispatch act=" ) +
                             action_ident( act ) + " path=" +
                             ( had_grant && !cata_mp::is_client_waiting_for_ack() ? "SEND" : "DROP" ) +
                             " moves=" + std::to_string( player_character.get_moves() ) +
                             " ack=" + std::to_string( cata_mp::is_client_waiting_for_ack() ) +
                             " json=" + json.substr( 0, 60 ) );
            if( had_grant && !cata_mp::is_client_waiting_for_ack() ) {
                cata_mp::client_send( cata_mp::client_enrich_action( json ) );
                player_character.set_moves( 0 );
                cata_mp::client_mark_action_sent();
            }
        };

        if( act == ACTION_MOVE_UP || act == ACTION_MOVE_DOWN ) {
            if( mp_locked || cata_mp::is_client_waiting_for_ack() || player_character.mind().activity ) {
                return false;
            }
            map &here = get_map();
            const int direction = act == ACTION_MOVE_UP ? 1 : -1;
            if( vehicle *craft = controlled_vehicle( player_character, here ); craft &&
                ccb::domains::vehicles::kinematics::is_aircraft( *(craft),  here ) ) {
                mp_dispatch( R"({"type":"action","action":"pldrive","dz":)" +
                             std::to_string( direction ) + "}" );
            } else {
                cata_mp::client_query_vertical_move( direction );
            }
            return true;
        }

        if( const point_rel_ms delta = get_delta_from_movement_action( act, iso_rotate::no );
            delta != point_rel_ms::zero ) {
            map &here = get_map();
            if( has_radio_car_binding( player_character ) ) {
                cata_mp::client_drive_radio_car( get_delta_from_movement_action( act, iso_rotate::yes ) );
                return true;
            }
            // Vehicle control mode: route movement to pldrive instead of walk.
            if( cata_mp::client_ctrl_veh() ) {
                cata_mp::mp_log( "[cdda-mp] MOVE-EXIT: ctrl_veh path" );
                if( delta.x() != 0 ) {
                    const std::string json = "{\"type\":\"action\",\"action\":\"pldrive\""
                                             ",\"dx\":" + std::to_string( delta.x() ) +
                                             ",\"dy\":" + std::to_string( delta.y() ) + "}";
                    mp_dispatch( json );
                } else if( delta.y() != 0 ) {
                    mp_dispatch( R"({"type":"action","action":"cruise","dy":)" +
                                 std::to_string( delta.y() ) + "}" );
                }
                return true;
            }

            if( mp_locked || cata_mp::is_client_waiting_for_ack() || player_character.mind().activity ) {
                return false;
            }
            const tripoint_rel_ms direction( get_delta_from_movement_action( act, iso_rotate::yes ), 0 );
            const tripoint_bub_ms target_pos = player_character.pos_bub( here ) + direction;
            if( !here.inbounds( target_pos ) ) {
                return false;
            }
            if( cata_mp::client_auto_mine( here.get_abs( target_pos ) ) ) {
                return true;
            }
            if( Creature *target = get_creature_tracker().creature_at( target_pos, true ) ) {
                npc *person = target->as_npc();
                if( person != nullptr && player_character.is_auto_moving() ) {
                    player_character.add_msg_if_player( _( "NPC in the way, Auto move canceled." ) );
                    ccb::domains::character::abort_automove( player_character );
                    return true;
                }
                if( person != nullptr && !person->is_enemy() ) {
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        g_inst.npc_menu( *person );
                    } );
                    return true;
                }
                const monster *mon = target->as_monster();
                const bool submerged = mon && mon->is_underwater() &&
                                       here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, target_pos );
                if( !submerged && ( !mon || ( mon->friendly == 0 && !mon->has_effect( effect_pet ) ) ) ) {
                    if( player_character.is_auto_moving() ) {
                        player_character.add_msg_if_player( m_warning, _( "Monster in the way.  Auto move canceled." ) );
                        ccb::domains::character::abort_automove( player_character );
                        return true;
                    }
                    const bool attack_ok = !mon ||
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        return avatar_action::confirm_non_hostile_melee_attack( player_character, *mon );
                    } );
                    if( attack_ok ) {
                        cata_mp::client_request_melee( target_pos, cata_mp::melee_action::strike );
                    }
                    return true;
                }
            }
            const auto hazards = g_inst.get_dangerous_tile( player_character, target_pos );
            if( hazards.size() == 1 && hazards.front() == "ledge" ) {
                cata_mp::client_query_ledge_move( here.get_abs( target_pos ) );
                return true;
            }
            const auto choices = ccb::legacy_frontends::input::query_walk(
                                     player_character, here, direction );
            if( choices ) {
                cata_mp::client_walk( direction, *choices );
            } else if( player_character.is_auto_moving() ) {
                ccb::domains::character::abort_automove( player_character );
            }
            return true;
        }
        if( act == ACTION_PAUSE ) {
            if( player_character.mind().activity && player_character.mind().activity.is_interruptible_with_kb() ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    g->cancel_activity_query( _( "Confirm:" ) );
                } );
                return true;
            }
            mp_dispatch( R"({"type":"action","action":"wait"})" );
            return true;
        }
        if( act == ACTION_WAIT ) {
            action_wait();
            return true;
        }
        if( act == ACTION_SMASH && cata_mp::client_ctrl_veh() ) {
            mp_dispatch( R"({"type":"action","action":"handbrake"})" );
            return true;
        }
        if( act == ACTION_SMASH ) {
            action_smash();
            return true;
        }
        if( act == ACTION_OPEN ) {
            const std::optional<ccb::protocol::world_coord> doorpos =
                ccb::sim::prompts::choose_adjacent_tile( _( "Open where?" ), false );
            if( !doorpos ) {
                return true;
            }
            // Submit the target; only the server mutates the door and charges
            // the action. Prediction must not duplicate sounds or gameplay RNG.
            const tripoint_abs_ms abs_target = get_map().get_abs( tripoint_bub_ms( doorpos->x, doorpos->y, doorpos->z ) );
            const std::string json =
                R"({"type":"action","action":"open","x":)" + std::to_string( abs_target.x() ) +
                ",\"y\":" + std::to_string( abs_target.y() ) +
                ",\"z\":" + std::to_string( abs_target.z() ) + "}";
            mp_dispatch( json );
            return true;
        }
        if( act == ACTION_CLOSE ) {
            const std::optional<ccb::protocol::world_coord> doorpos =
                ccb::sim::prompts::choose_adjacent_tile( _( "Close where?" ), false );
            if( !doorpos ) {
                return true;
            }
            // Closing, like opening, is settled by the server only.
            const tripoint_abs_ms abs_target = get_map().get_abs( tripoint_bub_ms( doorpos->x, doorpos->y, doorpos->z ) );
            const std::string json =
                R"({"type":"action","action":"close","x":)" + std::to_string( abs_target.x() ) +
                ",\"y\":" + std::to_string( abs_target.y() ) +
                ",\"z\":" + std::to_string( abs_target.z() ) + "}";
            mp_dispatch( json );
            return true;
        }

        if( act == ACTION_SLEEP ) {
            action_sleep();
            return true;
        }

        if( act == ACTION_LOOK ) {
            const int moves_before = player_character.get_moves();
            ccb::sim::prompts::look_around_simple();
            if( player_character.get_moves() < moves_before ) {
                mp_dispatch( R"({"type":"action","action":"wait"})" );
                return true;
            }
            return false;
        }

        if( act == ACTION_PICKUP || act == ACTION_PICKUP_ALL ||
            act == ACTION_DROP || act == ACTION_DIR_DROP ) {
            return std::nullopt;
        }

        if( act == ACTION_WEAR ) {
            action_wear();
            return true;
        }

        if( act == ACTION_TAKE_OFF ) {
            action_takeoff();
            return true;
        }

        if( act == ACTION_CONTROL_VEHICLE ) {
            cata_mp::client_query_vehicle_control();
            return true;
        }

    }
#else
    ( void )g_inst;
    ( void )act;
    ( void )player_character;
#endif
    return std::nullopt;
}

bool run_avatar_walk_action( action_id &act, avatar &player_character, map &here,
                             int desired_move_mode_cost, const item_location &weapon,
                             bool auto_travel_mode,
                             std::vector<tripoint_bub_ms> &destination_preview )
{
    const int pre_walk_moves = player_character.get_moves();
    point_rel_ms dest_delta = get_delta_from_movement_action( act, iso_rotate::yes );
    if( auto_travel_mode && !player_character.is_auto_moving() ) {
        const bool use_grab_routing =
            has_grabbed_single_tile_vehicle( player_character, here );
        for( int i = 0; i < SEEX; i++ ) {
            tripoint_bub_ms auto_travel_destination =
                player_character.pos_bub() + dest_delta * ( SEEX - i );
            if( use_grab_routing ) {
                destination_preview = route_with_grab( here, player_character,
                                                       pathfinding_target::point( auto_travel_destination ),
                                                       player_character.get_path_avoid() );
            } else {
                destination_preview =
                    ccb::domains::maps::route( here,  player_character, pathfinding_target::point( auto_travel_destination ) );
            }
            if( !destination_preview.empty() ) {
                destination_preview.erase(
                    destination_preview.begin() + 1, destination_preview.end() );
                ccb::domains::character::set_destination( player_character,  destination_preview );
                break;
            }
        }
        act = ccb::domains::character::get_next_auto_move_direction( player_character );
        const point_rel_ms dest_next = get_delta_from_movement_action( act, iso_rotate::yes );
        if( dest_next == point_rel_ms::zero ) {
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "auto_move: get_next returned zero, aborting.  pos=(%d,%d)",
                           player_character.pos_bub().x(), player_character.pos_bub().y() );
            ccb::domains::character::abort_automove( player_character );
        }
        dest_delta = dest_next;
    }
    const auto pending_move = capture_automove_step( player_character, here,
        player_character.pos_abs() + tripoint_rel_ms( dest_delta, 0 ) );
    const character_action_guard mover( player_character );
    const auto move_context = here.get_context_reference();
    const bool moved = ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return avatar_action::move( player_character, here, tripoint_rel_ms( dest_delta, 0 ) );
    } );
    if( !mover ) {
        return true;
    }
    if( pending_move ) {
        pending_move->finish( player_character, here, !moved );
    }
    if( !move_context ) {
        return true;
    }

    // QQ#183: while auto-moving (auto travel mode or destination
    // travel), pace to the slowest following NPC so the party stays
    // together.  If a follower slower than the avatar has fallen
    // behind, spend the rest of the turn waiting for it to catch up
    // instead of stepping away again.
    if( player_character.is_auto_moving() && !player_character.body_state().in_vehicle ) {
        npc *slowest_follower = nullptr;
        int worst_lag = 0;
        const int player_speed = player_character.get_speed();
        for( npc *guy : g->get_npcs_if( []( const npc & n ) {
        return n.is_walking_with() && n.can_follow_player_now();
        } ) ) {
            if( guy->get_speed() >= player_speed ) {
                continue;
            }
            const int lag = rl_dist( guy->pos_bub(), player_character.pos_bub() );
            if( lag > worst_lag ) {
                worst_lag = lag;
                slowest_follower = guy;
            }
        }
        if( slowest_follower != nullptr ) {
            const int threshold =
                std::max( slowest_follower->desired_follow_radius() + 1, 4 );
            // Only pace while the follower is still on the way; a far-away
            // or stuck follower must not stop travel forever.
            if( worst_lag > threshold && worst_lag < 20 ) {
                player_character.set_moves( 0 );
                add_msg( m_info, _( "You slow down to let %s catch up." ),
                         slowest_follower->get_name() );
            }
        }
    }

    // if we changed move modes this action, refund half the cost of changing move mode
    // if their move action was an easy movement to represent combining the two actions
    if( desired_move_mode_cost > 0 ) {
        const int moves_delta = pre_walk_moves - player_character.get_moves();
        // add 10% to the easy movement threshold to allow for some minor encumbrance
        // add 20% if going prone because it has an extra 20% crawling mod
        const int easy_moves = 110 /
                               ccb::domains::character::get_modifier( player_character,  character_modifier_move_mode_move_cost_mod ) *
                               ( player_character.is_prone() ? 1.2 : 1 );

        if( moves_delta > 0 && moves_delta <= easy_moves ) {
            player_character.mod_moves( desired_move_mode_cost / 2 );
        }
    }

    if( get_option<bool>( "AUTO_FEATURES" ) && get_option<bool>( "AUTO_MOPPING" ) &&
        weapon && weapon->has_flag( json_flag_MOP ) ) {
        const bool is_blind = player_character.is_blind();
        for( const tripoint_bub_ms &point : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
            bool did_mop = false;
            if( is_blind ) {
                // blind character have a 1/3 chance of actually mopping
                if( one_in( 3 ) ) {
                    did_mop = ccb::domains::maps::mop_spills( here,  point );
                } else {
                    did_mop = ccb::domains::maps::terrain_moppable( here,  point );
                }
            } else {
                did_mop = ccb::domains::maps::mop_spills( here,  point );
            }
            // iuse::mop costs 15 moves per use
            if( did_mop ) {
                player_character.mod_moves( -15 );
            }
        }
    }
    return false;
}

} // namespace ccb::internal::combat_split
