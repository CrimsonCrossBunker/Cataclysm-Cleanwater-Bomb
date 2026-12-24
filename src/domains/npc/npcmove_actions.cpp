#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "domains/systems/calendar.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/creatures/ai_planner.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const efftype_id effect_lying_down( "lying_down" );
static const npc_class_id NC_EVAC_SHOPKEEP( "NC_EVAC_SHOPKEEP" );
static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );
static const bionic_id bio_hydraulics( "bio_hydraulics" );
static const bionic_id bio_soporific( "bio_soporific" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );

static void execute_npc_do_attack( npc &who, npc_short_term_cache &ai_cache, map &here )
{
    if( who.has_flag( json_flag_CANNOT_ATTACK ) ) {
        who.move_pause();
        return;
    }
    if( !who.is_hallucination() && who.rules.has_flag( ally_rule::use_guns ) &&
        ( !who.is_player_ally() || who.rules.allow_sweep ) &&
        ai_cache.current_attack_evaluation.value() ) {
        const optional_vpart_position mount = here.veh_at( who.pos_bub( here ) );
        if( mount && ( !mount->vehicle().has_owner() || mount->vehicle().is_owned_by( who ) ) ) {
            turret_data turret = ccb::domains::vehicles::interaction::turret_query(
                                     mount->vehicle(), who.pos_abs() );
            if( turret && turret.query() == turret_data::status::ready ) {
                const gun_mode mode = ccb::domains::items::gun_current_mode( *( turret.base() ) );
                const auto effects = turret.ammo_effects();
                if( mode && mode.full_auto() && !mode.flags.count( "NPC_AVOID" ) &&
                    who.can_use( *mode ) && max_aoe_size( effects ) == 0 &&
                    !effects.count( ammo_effect_BOUNCE ) &&
                    ( !who.is_player_ally() || !who.rules.has_flag( ally_rule::use_silent ) ||
                      ccb::domains::items::is_silent( *( mode ) ) ) ) {
                    const auto sweep = find_firearm_sweep(
                                           who, here, ai_cache.current_attack_evaluation.target(),
                                           turret.range(), mode.rpm,
                                           mode.shots_available( calendar::now( who.world() ) ) );
                    const int moves_before_fire = who.get_moves();
                    if( sweep ) {
                        turret.fire( who, &here, sweep->start, &*sweep, true );
                    }
                    if( who.get_moves() < moves_before_fire ) {
                        ai_cache.current_attack.reset();
                        ai_cache.current_attack_evaluation = npc_attack_rating{};
                        return;
                    }
                }
            }
        }
    }
    if( ai_cache.current_attack->is_spell_attack() ) {
        who.autonomous_announce( "cast", _( "I'll cast a spell; keep clear." ) );
    } else if( !ai_cache.current_attack->is_firearm_attack() ) {
        who.autonomous_announce( "attack", _( "I'll engage the enemy." ) );
    }
    ai_cache.current_attack->use( who, ai_cache.current_attack_evaluation.target() );
    ai_cache.current_attack.reset();
    ai_cache.current_attack_evaluation = npc_attack_rating{};
}

static void execute_npc_sleep( npc &who, const map &here, const Character &player_character,
                               const std::function<bool( const tripoint_bub_ms & )> &could_move_fn )
{
    ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : here.world();
    cata_assert( rt != nullptr );
    bool keep_existing_path = false;
    if( !who.path.empty() ) {
        const tripoint_bub_ms &dest = who.path.back();
        if( who.is_valid_sleep_candidate( dest ) && ccb::domains::game::is_empty( *rt, dest ) &&
            who.evaluate_sleep_spot( dest ) > INT_MIN ) {
            keep_existing_path = true;
        }
    }
    if( !keep_existing_path ) {
        tripoint_bub_ms best_spot = who.pos_bub();
        int best_sleepy = who.is_valid_sleep_candidate( who.pos_bub() )
                          ? who.evaluate_sleep_spot( best_spot )
                          : INT_MIN;
        std::vector<tripoint_bub_ms> search_positions;
        if( who.is_walking_with() && player_character.body_state().in_vehicle ) {
            const optional_vpart_position player_part_pos = here.veh_at( player_character.pos_bub() );
            if( player_part_pos ) {
                vehicle *player_vehicle = &player_part_pos->vehicle();
                if( player_character.in_sleep_state() || player_vehicle->velocity != 0 ) {
                    for( const vpart_reference &part :
                         player_vehicle->get_avail_parts( VPFLAG_BOARDABLE ) ) {
                        search_positions.push_back( player_vehicle->bub_part_pos( here, part.part() ) );
                    }
                }
            }
        }
        if( search_positions.empty() ) {
            search_positions = closest_points_first( who.pos_bub(), MAX_VIEW_DISTANCE );
        }
        for( const tripoint_bub_ms &p : search_positions ) {
            if( !could_move_fn( p ) || !ccb::domains::game::is_empty( *rt, p ) ) {
                continue;
            }
            if( best_sleepy < comfort_data::COMFORT_VERY_COMFORTABLE - 1 ) {
                const int sleepy = who.evaluate_sleep_spot( p );
                if( sleepy > best_sleepy && who.is_valid_sleep_candidate( p ) ) {
                    best_sleepy = sleepy;
                    best_spot = p;
                }
            }
        }
        who.update_path( best_spot, true );
    }
    if( who.is_walking_with() ) {
        who.complain_about( "napping", 30_minutes, who.chat_snippets().snip_warn_sleep.translated() );
    }
    if( who.path.empty() ) {
        who.move_pause();
        if( !who.in_sleep_state() ) {
            who.activate_bionic_by_id( bio_soporific );
            if( !player_character.in_sleep_state() ) {
                add_msg_if_player_sees( who, _( "%s lies down to sleep." ), who.get_name() );
            }
            if( !( who.world() != nullptr && who.world()->controls() != nullptr ?
                   who.world()->controls()->controlled( who ) : who.has_native_player_control() ) &&
                ccb::domains::character::can_sleep( who ) ) {
                who.fall_asleep();
            } else {
                who.add_effect( effect_lying_down, 30_minutes, false, 1 );
            }
        }
    } else {
        who.move_to_next();
    }
}

static void execute_npc_heal_player( npc &who, npc_short_term_cache &ai_cache )
{
    Character *patient = dynamic_cast<Character *>( who.current_ally() );
    if( !patient || patient->is_dead_state() ) {
        who.autonomy.rescue_patient.reset();
        who.autonomy.rescue_until = calendar::now( who.world() );
        who.move_pause();
        return;
    }
    if( who.is_player_ally() ) {
        if( who.autonomous_patient_reserved( *patient ) ) {
            who.move_pause();
            return;
        }
        who.autonomy.rescue_patient = patient->getID();
        who.autonomy.rescue_until = calendar::now( who.world() ) + 5_seconds;
        ai_cache.can_heal = who.has_healing_options( who.patient_assessment( *patient ) );
        if( !ai_cache.can_heal.any_true() || !who.autonomous_patient_route( *patient ) ) {
            who.autonomy.rescue_patient.reset();
            who.autonomy.rescue_until = calendar::now( who.world() );
            who.autonomous_decision_result( "treat_injury", false );
            who.move_pause();
            return;
        }
    } else {
        who.update_path( patient->pos_bub() );
    }
    if( rl_dist( who.pos_bub(), patient->pos_bub() ) <= 1 || !who.path.empty() ) {
        who.autonomous_announce( "rescue", _( "我来处理你的伤势。" ), true );
    }
    if( rl_dist( who.pos_bub(), patient->pos_bub() ) <= 1 ) {
        who.heal_player( *patient );
    } else if( !who.path.empty() ) {
        std::string talktag = who.chat_snippets().snip_heal_player.translated();
        const ccb::sim::WorldRuntime *const rt = who.world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        parse_tags( talktag, rt->player(), who );
        who.say( string_format( talktag, patient->disp_name() ) );
        who.move_to_next();
    } else {
        who.move_pause();
    }
}

static void execute_npc_follow_embarked( npc &who, const map &here,
        const std::function<bool( const tripoint_bub_ms & )> &could_move_fn )
{
    const Character *leader = who.follower_leader();
    if( !leader || !leader->body_state().in_vehicle ) {
        who.move_pause();
        return;
    }
    if( !who.body_state().in_vehicle && !who.sees( here, *leader ) ) {
        who.look_for_player( *leader );
        return;
    }
    const optional_vpart_position vp = here.veh_at( leader->pos_bub() );
    if( !vp ) {
        debugmsg( "Following an embarked player with no vehicle at their location?" );
        who.move_pause();
        return;
    }
    vehicle *const veh = &vp->vehicle();
    if( veh->velocity != 0 ) {
        who.move_pause();
        return;
    }

    tripoint_rel_ms last_dest = tripoint_rel_ms::min;
    if( !who.path.empty() && veh_pointer_or_null( here.veh_at( who.path.back() ) ) == veh ) {
        last_dest = here.veh_at( who.path.back() )->mount_pos3();
    }

    int my_spot = -1;
    std::vector<std::pair<int, int>> seats;
    for( const vpart_reference &part_ref : veh->get_avail_parts( VPFLAG_BOARDABLE ) ) {
        const Character *passenger = veh->get_passenger( part_ref.part_index() );
        if( passenger != &who && passenger != nullptr ) {
            continue;
        }
        const vehicle_part &pt = part_ref.part();
        const tripoint_bub_ms target_bub = veh->bub_part_pos( here, pt );
        const tripoint_abs_ms absolute_seat = here.get_abs( target_bub );
        const auto failed = who.autonomy.failed_seats.find( absolute_seat );
        if( passenger != &who &&
            ( who.autonomous_position_reserved( absolute_seat, true ) ||
              ( pt.crew( who.world() ) && pt.crew( who.world() )->getID() != who.getID() ) ||
              ( failed != who.autonomy.failed_seats.end() && failed->second > calendar::now( who.world() ) ) ) ) {
            continue;
        }
        const bool avail_seat = pt.is_seat() && could_move_fn( target_bub ) &&
                                ( !pt.crew( who.world() ) || pt.crew( who.world() )->getID() == who.getID() );
        int priority = 0;
        if( part_ref.mount_pos3() == last_dest ) {
            priority = 4;
        } else if( avail_seat ) {
            priority = pt.crew( who.world() ) && pt.crew( who.world() )->getID() == who.getID() ? 3 : 2;
        } else if( part_ref.is_inside() ) {
            priority = 1;
        }
        if( passenger == &who ) {
            my_spot = priority;
        }
        seats.emplace_back( priority, static_cast<int>( part_ref.part_index() ) );
    }

    if( my_spot >= 2 ) {
        who.autonomy.seat_goal.reset();
        who.move_pause();
        return;
    }
    std::sort( seats.begin(), seats.end(),
    []( const std::pair<int, int> &l, const std::pair<int, int> &r ) {
        return l.first > r.first;
    } );
    if( seats.empty() ) {
        who.move_pause();
        return;
    }

    bool boarding = false;
    const size_t try_max = std::min<size_t>( 4, seats.size() );
    for( size_t i = 0; i < try_max; i++ ) {
        if( seats[i].first <= my_spot ) {
            break;
        }
        const tripoint_bub_ms pp = veh->bub_part_pos( here, seats[i].second );
        who.update_path( pp, true );
        if( !who.path.empty() ) {
            who.autonomy.seat_goal = here.get_abs( pp );
            who.autonomy.seat_until = calendar::now( who.world() ) + 3_seconds;
            who.autonomous_announce( "board", _( "I'll take an available seat." ) );
            who.move_to_next();
            boarding = true;
            break;
        }
        if( who.autonomy.failed_seats.size() >= 64 ) {
            who.autonomy.failed_seats.clear();
        }
        who.autonomy.failed_seats[here.get_abs( pp )] = calendar::now( who.world() ) + 10_seconds;
    }
    if( !boarding ) {
        who.autonomy.seat_goal.reset();
        who.autonomous_announce( "board_blocked", _( "I can't reach a seat; please wait for me." ) );
        who.move_pause();
    }
}

static void execute_npc_follow_player( npc &who, const map &here )
{
    const Character *leader = who.follower_leader();
    if( !leader ) {
        who.move_pause();
        return;
    }
    if( who.is_player_ally() && !who.body_state().in_vehicle && !who.sees( here, *leader ) ) {
        who.look_for_player( *leader );
        return;
    }
    if( who.autonomous_follow_maintenance() ) {
        return;
    }
    if( who.is_player_ally() && !who.body_state().in_vehicle && !leader->body_state().in_vehicle ) {
        who.autonomous_follow_position();
    } else {
        who.update_path( leader->pos_bub() );
    }
    if( who.path.empty() ||
        ( ( !who.is_player_ally() || who.body_state().in_vehicle || leader->body_state().in_vehicle ) &&
          static_cast<int>( who.path.size() ) <= who.follow_distance() &&
          leader->posz() == who.posz() ) ) {
        who.move_pause();
    } else {
        who.move_to_next();
    }
    who.complain();
}

static void execute_npc_combat_action( npc &who, map &here, const npc_action action,
                                       const tripoint_bub_ms &tar, Creature *cur,
                                       Character &player_character )
{
    const auto actor_ref = ccb::protocol::ActorRef::from_character( who.getID().get_value() );
    const ccb::protocol::world_coord origin_wc{ who.pos_abs().x(), who.pos_abs().y(), who.pos_abs().z() };
    const tripoint_abs_ms tar_abs = here.get_abs( tar );
    const ccb::protocol::world_coord target_wc{ tar_abs.x(), tar_abs.y(), tar_abs.z() };

    switch( action ) {
        case npc_reach_attack: {
            const auto cmd = ccb::sim::creatures::make_ai_melee_command(
                                 actor_ref, origin_wc, target_wc,
                                 ccb::protocol::MeleeActionKind::reach );
            static_cast<void>( cmd );
            if( who.can_use_offensive_cbm() ) {
                who.activate_bionic_by_id( bio_hydraulics );
            }
            ccb::domains::character::reach_attack( who, tar );
            break;
        }
        case npc_melee:
            who.update_path( tar );
            if( who.path.size() > 1 ) {
                who.move_to_next();
            } else if( who.path.size() == 1 ) {
                if( cur != nullptr ) {
                    const auto cmd = ccb::sim::creatures::make_ai_melee_command(
                                         actor_ref, origin_wc, target_wc );
                    static_cast<void>( cmd );
                    if( who.can_use_offensive_cbm() ) {
                        who.activate_bionic_by_id( bio_hydraulics );
                    }
                    who.melee_attack( *cur, true );
                }
            } else {
                who.look_for_player( player_character );
            }
            break;
        case npc_aim:
            who.aim( Target_attributes( who.world(), who.pos_bub(), tar ) );
            break;
        case npc_shoot: {
            if( !who.get_wielded_item() ) {
                debugmsg( "NPC tried to shoot without weapon" );
            }
            gun_mode mode = ccb::domains::items::gun_current_mode( *( who.get_wielded_item() ) );
            if( !mode ) {
                debugmsg( "NPC tried to shoot without valid mode" );
                break;
            }
            who.aim( Target_attributes( who.world(), who.pos_bub(), tar ) );
            if( who.is_hallucination() ) {
                who.pretend_fire( mode );
            } else {
                who.fire_gun( here, tar, mode );
                if( ccb::domains::character::is_using_bionic_weapon( who ) ) {
                    who.discharge_cbm_weapon();
                }
            }
            break;
        }
        default:
            break;
    }
}

static bool execute_npc_navigation_action( npc &who, npc_short_term_cache &ai_cache,
        const map &here, const npc_action action, const tripoint_bub_ms &tar,
        const Character &player_character )
{
    switch( action ) {
        case npc_investigate_sound: {
            const tripoint_bub_ms cur_pos = who.pos_bub();
            who.update_path( here.get_bub( tripoint_abs_ms( ai_cache.s_abs_pos ) ) );
            who.move_to_next();
            if( who.pos_bub() == cur_pos ) {
                ai_cache.stuck += 1;
            }
            return true;
        }
        case npc_return_to_guard_pos: {
            const tripoint_abs_ms effective = ai_cache.guard_pos ? *ai_cache.guard_pos
                                              : ( who.guard_pos ? *who.guard_pos : who.pos_abs() );
            const tripoint_bub_ms local_guard_pos = here.get_bub( effective );
            who.update_path( local_guard_pos );
            if( who.pos_bub() == local_guard_pos || who.path.empty() ) {
                who.move_pause();
                ai_cache.guard_pos = std::nullopt;
                who.path.clear();
            } else {
                who.move_to_next();
            }
            return true;
        }
        case npc_flee:
            who.autonomous_announce( "retreat", _( "I need to fall back!" ), true );
            if( who.path.empty() ) {
                who.move_to( tar );
            } else {
                who.move_to_next();
            }
            return true;
        case npc_look_for_player: {
            const Character *leader = who.is_walking_with() ? who.follower_leader() : &player_character;
            if( !leader ) {
                who.move_pause();
            } else if( who.saw_player_recently() && who.last_player_seen_pos &&
                       who.sees( here, here.get_bub( *who.last_player_seen_pos ) ) ) {
                who.update_path( here.get_bub( *who.last_player_seen_pos ) );
                who.move_to_next();
            } else {
                who.look_for_player( *leader );
            }
            return true;
        }
        case npc_goto_to_this_pos:
            who.update_path( here.get_bub( *who.goto_to_this_pos ) );
            who.move_to_next();
            if( who.pos_abs() == *who.goto_to_this_pos ) {
                who.goto_to_this_pos = std::nullopt;
            }
            return true;
        case npc_goto_destination:
            who.go_to_omt_destination();
            return true;
        default:
            return false;
    }
}

void npc::execute_action( npc_action action )
{
    const int oldmoves = moves;
    tripoint_bub_ms tar = pos_bub();
    Creature *cur = current_target();
    if( action == npc_flee ) {
        tar = good_escape_direction( false );
    } else if( cur != nullptr ) {
        tar = cur->pos_bub();
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr &&
                 rt->active_map_context() != nullptr );
    Character &player_character = rt->player();
    map &here = rt->current_map();
    const auto could_move_fn = [this]( const tripoint_bub_ms & p ) {
        return could_move_onto( p );
    };

    if( execute_npc_navigation_action( *this, ai_cache, here, action, tar, player_character ) ) {
        if( oldmoves == moves ) {
            add_msg_debug( debugmode::DF_NPC, "NPC didn't use its moves.  Action %s (%d).",
                           ccb::internal::npc_split::npc_action_name( action ), action );
        }
        return;
    }

    switch( action ) {
        case npc_do_attack:
            execute_npc_do_attack( *this, ai_cache, here );
            break;
        case npc_pause:
            move_pause();
            break;
        case npc_worker_downtime:
            worker_downtime();
            break;
        case npc_reload:
            if( !get_wielded_item() ) {
                debugmsg( "NPC tried to reload without weapon" );
            }
            do_reload( get_wielded_item() );
            break;
        case npc_sleep:
            execute_npc_sleep( *this, here, player_character, could_move_fn );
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
            ccb::domains::character::drop_invalid_inventory( *this );
            move_pause();
            break;
        case npc_reach_attack:
        case npc_melee:
        case npc_aim:
        case npc_shoot:
            execute_npc_combat_action( *this, here, action, tar, cur, player_character );
            break;
        case npc_heal_player:
            execute_npc_heal_player( *this, ai_cache );
            break;
        case npc_follow_player:
            execute_npc_follow_player( *this, here );
            break;
        case npc_follow_embarked:
            execute_npc_follow_embarked( *this, here, could_move_fn );
            break;
        case npc_talk_to_player:
            cata_assert( rt->primary_avatar() != nullptr );
            ccb::domains::character::talk_to( rt->u(), talker::create( this ) );
            set_moves( 0 );
            break;
        case npc_mug_player:
            mug_player( player_character );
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
