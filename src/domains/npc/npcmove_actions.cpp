#include "npc_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

static const efftype_id effect_lying_down( "lying_down" );
static const npc_class_id NC_EVAC_SHOPKEEP( "NC_EVAC_SHOPKEEP" );
static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );
static const bionic_id bio_hydraulics( "bio_hydraulics" );
static const bionic_id bio_soporific( "bio_soporific" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );

void npc::execute_action( npc_action action )
{
    int oldmoves = moves;
    tripoint_bub_ms tar = pos_bub();
    Creature *cur = current_target();
    if( action == npc_flee ) {
        tar = good_escape_direction( false );
    } else if( cur != nullptr ) {
        tar = cur->pos_bub();
    }
    /*
      debugmsg("%s ran execute_action() with target = %d! Action %s",
               name, target, ccb::internal::npc_split::npc_action_name(action));
    */

    Character &player_character = get_player_character();
    map &here = get_map();
    switch( action ) {
        case npc_do_attack:
            if( has_flag( json_flag_CANNOT_ATTACK ) ) {
                move_pause();
                break;
            }
            if( !is_hallucination() && rules.has_flag( ally_rule::use_guns ) &&
                ( !is_player_ally() || rules.allow_sweep ) &&
                ai_cache.current_attack_evaluation.value() ) {
                const optional_vpart_position mount = here.veh_at( pos_bub( here ) );
                if( mount && ( !mount->vehicle().has_owner() || mount->vehicle().is_owned_by( *this ) ) ) {
                    turret_data turret = ccb::domains::vehicles::interaction::turret_query( mount->vehicle(),  pos_abs() );
                    if( turret && turret.query() == turret_data::status::ready ) {
                        const gun_mode mode = ccb::domains::items::gun_current_mode( *(turret.base()) );
                        const auto effects = turret.ammo_effects();
                        if( mode && mode.full_auto() && !mode.flags.count( "NPC_AVOID" ) &&
                            can_use( *mode ) && max_aoe_size( effects ) == 0 &&
                            !effects.count( ammo_effect_BOUNCE ) &&
                            ( !is_player_ally() || !rules.has_flag( ally_rule::use_silent ) ||
                              ccb::domains::items::is_silent( *(mode) ) ) ) {
                            const auto sweep = find_firearm_sweep( *this, here,
                                                                   ai_cache.current_attack_evaluation.target(), turret.range(), mode.rpm,
                                                                   mode.shots_available( calendar::turn ) );
                            const int moves_before_fire = get_moves();
                            if( sweep ) {
                                turret.fire( *this, &here, sweep->start, &*sweep, true );
                            }
                            if( get_moves() < moves_before_fire ) {
                                ai_cache.current_attack.reset();
                                ai_cache.current_attack_evaluation = npc_attack_rating{};
                                break;
                            }
                        }
                    }
                }
            }
            if( ai_cache.current_attack->is_spell_attack() ) {
                autonomous_announce( "cast", _( "I'll cast a spell; keep clear." ) );
            } else if( !ai_cache.current_attack->is_firearm_attack() ) {
                autonomous_announce( "attack", _( "I'll engage the enemy." ) );
            }
            ai_cache.current_attack->use( *this, ai_cache.current_attack_evaluation.target() );
            ai_cache.current_attack.reset();
            ai_cache.current_attack_evaluation = npc_attack_rating{};
            break;
        case npc_pause:
            move_pause();
            break;
        case npc_worker_downtime:
            worker_downtime();
            break;
        case npc_reload: {
            if( !get_wielded_item() ) {
                debugmsg( "NPC tried to reload without weapon" );
            }
            do_reload( get_wielded_item() );
        }
        break;

        case npc_investigate_sound: {
            tripoint_bub_ms cur_pos = pos_bub();
            update_path( here.get_bub( tripoint_abs_ms( ai_cache.s_abs_pos ) ) );
            move_to_next();
            if( pos_bub() == cur_pos ) {
                ai_cache.stuck += 1;
            }
        }
        break;

        case npc_return_to_guard_pos: {
            const tripoint_abs_ms effective = ai_cache.guard_pos ? *ai_cache.guard_pos
                                              : ( guard_pos ? *guard_pos : pos_abs() );
            const tripoint_bub_ms local_guard_pos = here.get_bub( effective );
            update_path( local_guard_pos );
            if( pos_bub() == local_guard_pos || path.empty() ) {
                move_pause();
                ai_cache.guard_pos = std::nullopt;
                // Persistent guard_pos stays; regen_ai_cache re-fills cache next turn.
                path.clear();
            } else {
                move_to_next();
            }
        }
        break;

        case npc_sleep: {
            // TODO: Allow stims when not too tired
            // If we already have a path to a good sleep spot, keep following
            // it instead of re-searching. Re-searching every turn causes
            // oscillation when two beds are equidistant.
            bool keep_existing_path = false;
            if( !path.empty() ) {
                const tripoint_bub_ms &dest = path.back();
                if( is_valid_sleep_candidate( dest ) && g->is_empty( dest ) &&
                    evaluate_sleep_spot( dest ) > INT_MIN ) {
                    keep_existing_path = true;
                }
            }

            if( !keep_existing_path ) {
                // Find a nice spot to sleep
                tripoint_bub_ms best_spot = pos_bub();
                int best_sleepy = is_valid_sleep_candidate( pos_bub() )
                                  ? evaluate_sleep_spot( best_spot )
                                  : INT_MIN;

                // first build a list of positions to search
                std::vector<tripoint_bub_ms> search_positions;

                if( is_walking_with() && player_character.body_state().in_vehicle ) {
                    const optional_vpart_position player_part_pos = here.veh_at( player_character.pos_bub() );
                    if( player_part_pos ) {
                        vehicle *player_vehicle = &player_part_pos->vehicle();
                        if( player_character.in_sleep_state() || player_vehicle->velocity != 0 ) {
                            for( const vpart_reference &part : player_vehicle->get_avail_parts( VPFLAG_BOARDABLE ) ) {
                                search_positions.push_back( player_vehicle->bub_part_pos( here, part.part() ) );
                            }
                        }
                    }
                }

                if( search_positions.empty() ) {
                    search_positions = closest_points_first( pos_bub(), MAX_VIEW_DISTANCE );
                }

                // then search through all positions to find the best sleep spot
                for( const tripoint_bub_ms &p : search_positions ) {
                    if( !could_move_onto( p ) || !g->is_empty( p ) ) {
                        continue;
                    }

                    // For non-mutants, very_comfortable-1 is the expected value of an ideal normal bed.
                    if( best_sleepy < comfort_data::COMFORT_VERY_COMFORTABLE - 1 ) {
                        const int sleepy = evaluate_sleep_spot( p );
                        if( sleepy > best_sleepy && is_valid_sleep_candidate( p ) ) {
                            best_sleepy = sleepy;
                            best_spot = p;
                        }
                    }
                }

                update_path( best_spot, true );
            }

            if( is_walking_with() ) {
                complain_about( "napping", 30_minutes, chat_snippets().snip_warn_sleep.translated() );
            }
            // TODO: Handle empty path better
            if( path.empty() ) {
                move_pause();
                if( !in_sleep_state() ) {
                    activate_bionic_by_id( bio_soporific );
                    if( !player_character.in_sleep_state() ) {
                        add_msg_if_player_sees( *this, _( "%s lies down to sleep." ), get_name() );
                    }
                    // NPCs check can_sleep() for hard blockers (meth, stim)
                    // but fall asleep directly on success. The lying_down ->
                    // can_sleep() rng retry cycle is for the player who gets
                    // "you try to sleep but can't" feedback. Without direct
                    // fall_asleep(), NPC sleepiness keeps incrementing while
                    // they lie awake (recovery only runs while asleep).
                    if( !capabilities().requires_prompts && ccb::domains::character::can_sleep( *this ) ) {
                        fall_asleep();
                    } else {
                        add_effect( effect_lying_down, 30_minutes, false, 1 );
                    }
                }
            } else {
                move_to_next();
            }
        }
        break;

        case npc_pickup:
            pick_up_item();
            break;

        case npc_heal:
            heal_self();
            break;

        case npc_use_painkiller:
            use_painkiller();
            break;

        case npc_drop_items:
            /* NPCs can't choose this action anymore, but at least it works */
            ccb::domains::character::drop_invalid_inventory( *this );
            /* drop_items is still broken
             * drop_items( weight_carried() - weight_capacity(),
             *             volume_carried() - volume_capacity() );
             */
            move_pause();
            break;

        case npc_flee:
            autonomous_announce( "retreat", _( "I need to fall back!" ), true );
            if( path.empty() ) {
                move_to( tar );
            } else {
                move_to_next();
            }
            break;

        case npc_reach_attack:
            if( can_use_offensive_cbm() ) {
                activate_bionic_by_id( bio_hydraulics );
            }
            ccb::domains::character::reach_attack( *this,  tar );
            break;
        case npc_melee:
            update_path( tar );
            if( path.size() > 1 ) {
                move_to_next();
            } else if( path.size() == 1 ) {
                if( cur != nullptr ) {
                    if( can_use_offensive_cbm() ) {
                        activate_bionic_by_id( bio_hydraulics );
                    }
                    melee_attack( *cur, true );
                }
            } else {
                look_for_player( player_character );
            }
            break;

        case npc_aim:
            aim( Target_attributes( pos_bub(), tar ) );
            break;

        case npc_shoot: {
            if( !get_wielded_item() ) {
                debugmsg( "NPC tried to shoot without weapon" );
            }
            gun_mode mode = ccb::domains::items::gun_current_mode( *(get_wielded_item()) );
            if( !mode ) {
                debugmsg( "NPC tried to shoot without valid mode" );
                break;
            }
            aim( Target_attributes( pos_bub(), tar ) );
            if( is_hallucination() ) {
                pretend_fire( mode );
            } else {
                fire_gun( here, tar, mode );
                // "discard" the fake bio weapon after shooting it
                if( ccb::domains::character::is_using_bionic_weapon( *this ) ) {
                    discharge_cbm_weapon();
                }
            }
            break;
        }

        case npc_look_for_player: {
            const Character *leader = is_walking_with() ? follower_leader() : &player_character;
            if( !leader ) {
                move_pause();
                break;
            }
            if( saw_player_recently() && last_player_seen_pos &&
                sees( here, here.get_bub( *last_player_seen_pos ) ) ) {
                update_path( here.get_bub( *last_player_seen_pos ) );
                move_to_next();
            } else {
                look_for_player( *leader );
            }
            break;
        }

        case npc_heal_player: {
            Character *patient = dynamic_cast<Character *>( current_ally() );
            if( !patient || patient->is_dead_state() ) {
                autonomy.rescue_patient.reset();
                autonomy.rescue_until = calendar::turn;
                move_pause();
                break;
            }
            if( patient ) {
                if( is_player_ally() ) {
                    if( autonomous_patient_reserved( *patient ) ) {
                        move_pause();
                        break;
                    }
                    autonomy.rescue_patient = patient->getID();
                    autonomy.rescue_until = calendar::turn + 5_seconds;
                }
                if( is_player_ally() ) {
                    ai_cache.can_heal = has_healing_options( patient_assessment( *patient ) );
                    if( !ai_cache.can_heal.any_true() || !autonomous_patient_route( *patient ) ) {
                        autonomy.rescue_patient.reset();
                        autonomy.rescue_until = calendar::turn;
                        autonomous_decision_result( "treat_injury", false );
                        move_pause();
                        break;
                    }
                } else {
                    update_path( patient->pos_bub() );
                }
                if( rl_dist( pos_bub(), patient->pos_bub() ) <= 1 || !path.empty() ) {
                    autonomous_announce( "rescue", _( "我来处理你的伤势。" ), true );
                }
                if( rl_dist( pos_bub(), patient->pos_bub() ) <= 1 ) {
                    heal_player( *patient );
                } else if( !path.empty() ) {
                    std::string talktag = chat_snippets().snip_heal_player.translated();
                    parse_tags( talktag, get_player_character(), *this );
                    say( string_format( talktag, patient->disp_name() ) );
                    move_to_next();
                } else {
                    move_pause();
                }
            }
            break;
        }
        case npc_follow_player: {
            const Character *leader = follower_leader();
            if( !leader ) {
                move_pause();
                break;
            }
            if( is_player_ally() && !body_state_.in_vehicle && !sees( here, *leader ) ) {
                look_for_player( *leader );
                break;
            }
            if( autonomous_follow_maintenance() ) {
                break;
            }
            if( is_player_ally() && !body_state_.in_vehicle && !leader->body_state().in_vehicle ) {
                // The selected follow position already has a validated path.
                autonomous_follow_position();
            } else {
                update_path( leader->pos_bub() );
            }
            if( path.empty() ||
                ( ( !is_player_ally() || body_state_.in_vehicle || leader->body_state().in_vehicle ) &&
                  static_cast<int>( path.size() ) <= follow_distance() &&
                  leader->posz() == posz() ) ) {
                // We're close enough to u.
                move_pause();
            } else {
                move_to_next();
            }
            // TODO: Make it only happen when it's safe
            complain();
            break;

        }
        case npc_follow_embarked: {
            const Character *leader = follower_leader();
            if( !leader || !leader->body_state().in_vehicle ) {
                move_pause();
                break;
            }
            if( !body_state_.in_vehicle && !sees( here, *leader ) ) {
                look_for_player( *leader );
                break;
            }
            const optional_vpart_position vp = here.veh_at( leader->pos_bub() );
            if( !vp ) {
                debugmsg( "Following an embarked player with no vehicle at their location?" );
                // TODO: change to wait? - for now pause
                move_pause();
                break;
            }
            vehicle *const veh = &vp->vehicle();
            // Defensive: BT predicate may have committed embark on a parked
            // vehicle that started moving before this action ran. Wait.
            if( veh->velocity != 0 ) {
                move_pause();
                break;
            }

            // Try to find the last destination
            // This is mount point, not actual position
            tripoint_rel_ms last_dest = tripoint_rel_ms::min;
            if( !path.empty() && veh_pointer_or_null( here.veh_at( path[path.size() - 1] ) ) == veh ) {
                last_dest = here.veh_at( path.back() )->mount_pos3();
            }

            // Prioritize last found path, then seats
            // Don't change spots if ours is nice
            int my_spot = -1;
            std::vector<std::pair<int, int> > seats;
            for( const vpart_reference &vp : veh->get_avail_parts( VPFLAG_BOARDABLE ) ) {
                const Character *passenger = veh->get_passenger( vp.part_index() );
                if( passenger != this && passenger != nullptr ) {
                    continue;
                }
                // A seat is available if we can move there and it's either unassigned or assigned to us
                auto available_seat = [&]( const vehicle_part & pt ) {
                    tripoint_bub_ms target = veh->bub_part_pos( here, pt );
                    if( !pt.is_seat() ) {
                        return false;
                    }
                    if( !could_move_onto( target ) ) {
                        return false;
                    }
                    const npc *who = pt.crew();
                    return !who || who->getID() == getID();
                };

                const vehicle_part &pt = vp.part();
                const tripoint_abs_ms absolute_seat = here.get_abs( veh->bub_part_pos( here, pt ) );
                const auto failed = autonomy.failed_seats.find( absolute_seat );
                if( passenger != this &&
                    ( autonomous_position_reserved( absolute_seat, true ) ||
                      ( pt.crew() && pt.crew()->getID() != getID() ) ||
                      ( failed != autonomy.failed_seats.end() && failed->second > calendar::turn ) ) ) {
                    continue;
                }

                int priority = 0;

                if( vp.mount_pos3() == last_dest ) {
                    // Shares mount point with last known path
                    // We probably wanted to go there in the last turn
                    priority = 4;

                } else if( available_seat( pt ) ) {
                    // Assuming player "owns" a sensible vehicle seats should be in good spots to occupy
                    // Prefer our assigned seat if we have one
                    const npc *who = pt.crew();
                    priority = who && who->getID() == getID() ? 3 : 2;

                } else if( vp.is_inside() ) {
                    priority = 1;
                }

                if( passenger == this ) {
                    my_spot = priority;
                }

                seats.emplace_back( priority, static_cast<int>( vp.part_index() ) );
            }

            if( my_spot >= 2 ) {
                autonomy.seat_goal.reset();
                // We won't get any better, so don't try
                move_pause();
                break;
            }

            std::sort( seats.begin(), seats.end(),
            []( const std::pair<int, int> &l, const std::pair<int, int> &r ) {
                return l.first > r.first;
            } );

            if( seats.empty() ) {
                // TODO: be angry at player, switch to wait or leave - for now pause
                move_pause();
                break;
            }

            // Only check few best seats - pathfinding can get expensive
            bool boarding = false;
            const size_t try_max = std::min<size_t>( 4, seats.size() );
            for( size_t i = 0; i < try_max; i++ ) {
                if( seats[i].first <= my_spot ) {
                    // We have a nicer spot than this
                    break;
                }

                const int cur_part = seats[i].second;

                tripoint_bub_ms pp = veh->bub_part_pos( here, cur_part );
                update_path( pp, true );
                if( !path.empty() ) {
                    autonomy.seat_goal = here.get_abs( pp );
                    autonomy.seat_until = calendar::turn + 3_seconds;
                    autonomous_announce( "board", _( "I'll take an available seat." ) );
                    move_to_next();
                    boarding = true;
                    break;
                }
                if( autonomy.failed_seats.size() >= 64 ) {
                    autonomy.failed_seats.clear();
                }
                autonomy.failed_seats[here.get_abs( pp )] = calendar::turn + 10_seconds;
            }
            if( !boarding ) {
                autonomy.seat_goal.reset();
                autonomous_announce( "board_blocked", _( "I can't reach a seat; please wait for me." ) );
                move_pause();
            }
        }

        break;
        case npc_talk_to_player:
            get_avatar().talk_to( get_talker_for( this ) );
            set_moves( 0 );
            break;

        case npc_mug_player:
            mug_player( player_character );
            break;

        case npc_goto_to_this_pos: {
            update_path( here.get_bub( *goto_to_this_pos ) );
            move_to_next();

            if( pos_abs() == *goto_to_this_pos ) {
                goto_to_this_pos = std::nullopt;
            }
            break;
        }

        case npc_goto_destination:
            go_to_omt_destination();
            break;

        case npc_avoid_friendly_fire:
            avoid_friendly_fire();
            break;

        case npc_escape_explosion:
            escape_explosion();
            break;

        case npc_player_activity:
            do_player_activity();
            break;

        case npc_undecided:
            complain();
            move_pause();
            break;

        case npc_noop:
            add_msg_debug( debugmode::DF_NPC, "%s skips turn (noop)", disp_name() );
            if( oldmoves == moves ) {
                move_pause();
            }
            break;

        default:
            debugmsg( "Unknown NPC action (%d)", action );
    }

    if( oldmoves == moves ) {
        add_msg_debug( debugmode::DF_NPC, "NPC didn't use its moves.  Action %s (%d).",
                       ccb::internal::npc_split::npc_action_name( action ), action );
    }
}

void npc::witness_thievery( item *it )
{
    known_stolen_item = it;
    // Shopkeep is behind glass
    if( myclass == NC_EVAC_SHOPKEEP ) {
        return;
    }
    set_attitude( NPCATT_RECOVER_GOODS );
}
