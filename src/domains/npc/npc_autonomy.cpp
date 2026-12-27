#include "domains/map/map.h"
#include "domains/npc/npc.h"

#include <algorithm>
#include <vector>

#include "activities/activity_type.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/npc_perception_cache.h"
#include "domains/character/stomach.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/map/map_selector.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/translations.h"
#include "domains/items/visitable.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"


namespace
{
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
}

double npc::autonomous_decision_score( const std::string &action, double urgency,
                                       int move_cost, double risk ) const
{
    const auto failed = autonomy.failed_actions.find( action );
    if( failed != autonomy.failed_actions.end() && calendar::now( world() ) < failed->second ) {
        return -1.0;
    }
    const auto serviced = autonomy.serviced_actions.find( action );
    const int waiting = serviced == autonomy.serviced_actions.end() ? 30 :
                        to_seconds<int>( calendar::now( world() ) - serviced->second );
    return npc_autonomy::action_score( urgency, move_cost, risk,
                                       autonomy.decision == action && calendar::now( world() ) < autonomy.decision_until,
                                       waiting );
}

void npc::autonomous_decision_result( const std::string &action, bool succeeded )
{
    if( succeeded ) {
        autonomy.failed_actions.erase( action );
        autonomy.serviced_actions[action] = calendar::now( world() );
        autonomy.decision = action;
        autonomy.decision_until = calendar::now( world() ) + 3_seconds;
    } else {
        autonomy.failed_actions[action] = calendar::now( world() ) + 3_seconds;
        if( autonomy.decision == action ) {
            autonomy.decision.clear();
        }
    }
}

int npc::autonomous_reserved_damage( const Creature &target ) const
{
    if( !is_player_ally() ) {
        return 0;
    }
    int damage = 0;
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    for( const auto &weak : ai_cache.friends ) {
        const auto person = weak.lock();
        const npc *other = person ? dynamic_cast<const npc *>( person.get() ) : nullptr;
        if( !other || other == this || !is_autonomy_teammate( *other ) || other->is_dead_state() ||
            other->in_sleep_state() || other->autonomy.attack_until <= calendar::now( world() ) ||
            other->autonomy.recovering_until > calendar::now( world() ) ||
            other->autonomy.withdrawing_until > calendar::now( world() ) ) {
            continue;
        }
        const auto reserved = other->autonomy.attack_target.lock();
        if( reserved.get() == &target && sees( here, *other ) ) {
            damage += std::clamp( other->autonomy.committed_damage, 0, std::max( 1, target.get_hp() ) );
            if( damage >= target.get_hp() ) {
                break;
            }
        }
    }
    return damage;
}

void npc::autonomous_reserve_attack( const Creature &target, int damage )
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr != nullptr && wr->creatures() != nullptr ) {
        autonomy.attack_target = wr->creatures()->shared_from<Creature>( target );
    } else {
        autonomy.attack_target.reset();
    }
    autonomy.committed_damage = std::max( 0, damage );
    autonomy.attack_until = calendar::now( world() ) + 1_seconds;
}

bool npc::autonomous_position_reserved( const tripoint_abs_ms &position, bool seat ) const
{
    if( !is_player_ally() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( wr->creatures() == nullptr ) {
        return false;
    }
    for( const npc &other : wr->creatures()->all_npcs() ) {
        if( &other == this || !is_autonomy_teammate( other ) || other.is_dead_state() ||
            other.in_sleep_state() || other.attitude != NPCATT_FOLLOW ) {
            continue;
        }
        const auto &goal = seat ? other.autonomy.seat_goal : other.autonomy.tactical_goal;
        const time_point until = seat ? other.autonomy.seat_until : other.autonomy.position_until;
        if( goal && *goal == position && until > calendar::now( world() ) && sees( here, other ) ) {
            return true;
        }
    }
    return false;
}

bool npc::autonomous_action_window( int move_cost, int approach_tiles ) const
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const auto safe_from = [this, &here, move_cost, approach_tiles]( const Creature & enemy ) {
        if( enemy.has_flag( mon_flag_RANGED_ATTACKER ) &&
            here.sees( enemy.pos_bub(), pos_bub(), -1 ) ) {
            return false;
        }
        if( const Character *person = enemy.as_character() ) {
            const item_location weapon = person->get_wielded_item();
            if( weapon && weapon->is_gun() && ccb::domains::items::has_ammo( *( weapon ) ) &&
                here.sees( enemy.pos_bub(), pos_bub(), ccb::domains::items::gun_range( *( weapon ),
                           person ) ) ) {
                return false;
            }
        }
        return npc_autonomy::action_window( rl_dist( pos_bub(), enemy.pos_bub() ) - approach_tiles,
                                            get_speed(), enemy.get_speed(), move_cost );
    };
    const Creature *target = current_target();
    bool threat_known = target && !target->is_dead_state();
    if( threat_known && !safe_from( *target ) ) {
        return false;
    }
    for( const auto &enemy_ref : ai_cache.hostile_guys ) {
        const auto enemy = enemy_ref.lock();
        if( enemy && !enemy->is_dead_state() && enemy.get() != target ) {
            threat_known = true;
            if( !safe_from( *enemy ) ) {
                return false;
            }
        }
    }
    return is_safe() || threat_known;
}

bool npc::autonomous_patient_reserved( const Character &patient ) const
{
    static const activity_id firstaid( "ACT_FIRSTAID" );
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( wr->creatures() == nullptr ) {
        return false;
    }
    const ccb::domains::npcs::NpcTurnPerceptionCache *const perception_cache =
        ccb::domains::npcs::get_active_npc_perception_cache( wr );
    if( perception_cache != nullptr && perception_cache->active_map == &here ) {
        if( !perception_cache->any_rescue_active ) {
            return false;
        }
        for( const ccb::domains::npcs::NpcSnapshotEntry &entry : perception_cache->live_npcs ) {
            if( entry.rescue_patient && *entry.rescue_patient == patient.getID() &&
                entry.guy != this && !entry.dead_state &&
                is_autonomy_teammate( *entry.guy ) && sees( here, *entry.guy ) &&
                ( calendar::now( wr ) < entry.guy->autonomy.rescue_until ||
                  entry.guy->Character::has_activity( firstaid ) ) ) {
                return true;
            }
        }
        return false;
    }
    for( const npc &other : wr->creatures()->all_npcs() ) {
        if( other.autonomy.rescue_patient &&
            *other.autonomy.rescue_patient == patient.getID() &&
            &other != this && !other.is_dead_state() && is_autonomy_teammate( other ) &&
            sees( here, other ) &&
            ( calendar::now( wr ) < other.autonomy.rescue_until ||
              other.Character::has_activity( firstaid ) ) ) {
            return true;
        }
    }
    return false;
}

bool npc::autonomous_patient_route( const Character &patient )
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( patient.is_dead_state() || patient.body_state().in_vehicle || patient.posz() != posz() ||
        !sees( here, patient ) || sees_dangerous_field( patient.pos_bub() ) ||
        is_no_go_position( patient.pos_abs() ) ) {
        return false;
    }
    if( rl_dist( pos_bub(), patient.pos_bub() ) <= 1 ) {
        path.clear();
        return true;
    }
    if( has_flag( json_flag_CANNOT_MOVE ) || rules.has_flag( ally_rule::hold_the_line ) ||
        rules.engagement == combat_engagement::NO_MOVE ||
        rules.engagement == combat_engagement::FREE_FIRE ) {
        return false;
    }
    const auto safe_route = [&]() {
        return !path.empty() && rl_dist( path.back(), patient.pos_bub() ) == 1 &&
        std::all_of( path.begin(), path.end(), [this, &here]( const auto & p ) {
            return here.inbounds( p ) && !sees_dangerous_field( p ) &&
                   !is_no_go_position( here.get_abs( p ) );
        } );
    };
    if( safe_route() && ccb::domains::game::is_empty( *wr, path.front() ) ) {
        return true;
    }
    const auto previous_path = path;
    std::vector<tripoint_bub_ms> candidates;
    for( const tripoint_bub_ms &p : here.points_in_radius( patient.pos_bub(), 1 ) ) {
        if( p != patient.pos_bub() && ccb::domains::game::is_empty( *wr, p ) && could_move_onto( p ) &&
            !sees_dangerous_field( p ) && !is_no_go_position( here.get_abs( p ) ) ) {
            candidates.push_back( p );
        }
    }
    std::stable_sort( candidates.begin(), candidates.end(), [this]( const auto & a, const auto & b ) {
        return rl_dist( pos_bub(), a ) < rl_dist( pos_bub(), b );
    } );
    for( const tripoint_bub_ms &destination : candidates ) {
        if( update_path( destination, true ) && safe_route() ) {
            return true;
        }
    }
    path = previous_path;
    return false;
}

bool npc::autonomous_target_reserved( const item &it ) const
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( wr->creatures() == nullptr ) {
        return false;
    }
    for( const npc &other : wr->creatures()->all_npcs() ) {
        if( &other != this && !other.is_dead() && is_autonomy_teammate( other ) &&
            ( ( other.fetching_item && other.wanted_item && &*other.wanted_item == &it ) ||
              ( calendar::now( world() ) < other.autonomy.weapon_goal_until &&
                other.autonomy.weapon_goal && &*other.autonomy.weapon_goal == &it ) ) &&
            sees( here, other ) ) {
            return true;
        }
    }
    return false;
}

int npc::autonomous_care_priority( const Character &patient )
{
    const healing_options need = patient_assessment( patient );
    if( !need.any_true() ) {
        return 0;
    }
    int lowest_hp = 100;
    for( const bodypart_id &part : patient.get_all_body_parts( get_body_part_flags::only_main ) ) {
        const int maximum = patient.get_part_hp_max( part );
        if( maximum > 0 ) {
            lowest_hp = std::min( lowest_hp, patient.get_part_hp_cur( part ) * 100 / maximum );
        }
    }
    return npc_autonomy::care_priority( lowest_hp, need.bleed, need.infect, need.bite );
}

Character *npc::autonomous_triage_patient()
{
    if( !is_player_ally() || attitude != NPCATT_FOLLOW || body_state_.in_vehicle || mind_.activity ||
        in_sleep_state() || !is_safe() ) {
        return nullptr;
    }
    Character *best = nullptr;
    int best_score = 0;
    healing_options best_options;
    best_options.clear_all();
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const auto consider = [&]( Character & patient ) {
        if( patient.is_dead_state() || ( &patient != this &&
                                         ( patient.body_state().in_vehicle || patient.posz() != posz() ||
                                           rl_dist( pos_bub(), patient.pos_bub() ) > 4 || !sees( here, patient ) ||
                                           autonomous_patient_reserved( patient ) ) ) ) {
            return;
        }
        if( &patient != this && rl_dist( pos_bub(), patient.pos_bub() ) > 1 &&
            ( !here.clear_path( pos_bub(), patient.pos_bub(), 4, 1, 100 ) ||
              is_no_go_position( patient.pos_abs() ) || sees_dangerous_field( patient.pos_bub() ) ) ) {
            return;
        }
        const healing_options options = has_healing_options( patient_assessment( patient ) );
        if( !options.any_true() ) {
            return;
        }
        item &medical = get_healing_item( options );
        if( medical.is_null() || medical.is_filthy() ||
            !craft_reservation::usable_by_automation( world(), medical ) ||
            !ccb::domains::items::ammo_sufficient( medical,  this ) ) {
            return;
        }
        const int score = autonomous_care_priority( patient ) * 10 -
                          rl_dist( pos_bub(), patient.pos_bub() );
        if( score > best_score ) {
            best = &patient;
            best_score = score;
            best_options = options;
        }
    };
    consider( *this );
    if( Character *leader = follower_leader() ) {
        consider( *leader );
    }
    if( wr->creatures() != nullptr ) {
        for( npc &other : wr->creatures()->all_npcs() ) {
            if( &other != this && is_autonomy_teammate( other ) ) {
                consider( other );
            }
        }
    }
    if( best ) {
        ai_cache.can_heal = best_options;
    }
    return best;
}

bool npc::autonomous_announce( const std::string &action, const std::string &line, bool urgent )
{
    const Character *leader = follower_leader();
    // Use native speech only when the leader is nearby; never break an explicit silence order.
    if( !leader || !is_player_ally() || is_dead_state() || is_hallucination() || in_sleep_state() ||
        ccb::domains::character::is_mute( *this ) || ( !urgent && leader->in_sleep_state() ) ||
        rules.has_flag( ally_rule::use_silent ) ||
        ( !urgent && !rules.has_flag( ally_rule::allow_complain ) ) ||
        posz() != leader->posz() || rl_dist( pos_bub(), leader->pos_bub() ) > 12 ) {
        return false;
    }
    const time_duration spacing = urgent ? 2_seconds : 10_seconds;
    const auto previous = autonomy.announced_actions.find( action );
    if( ( autonomy.announcement_checked != calendar::before_time_starts &&
          calendar::now( world() ) - autonomy.announcement_checked < spacing ) ||
        ( previous != autonomy.announced_actions.end() &&
          calendar::now( world() ) - previous->second < 1_minutes ) ) {
        return false;
    }
    autonomy.announcement_checked = calendar::now( world() );
    autonomy.announced_actions[action] = calendar::now( world() );
    say( line );
    return true;
}

bool npc::autonomous_maintenance_allowed() const
{
    return is_player_ally() && ( attitude == NPCATT_FOLLOW || is_guarding() ||
                                 ( assigned_camp && mission == NPC_MISSION_CAMP_RESIDENT &&
                                   pos_abs_omt() == *assigned_camp ) );
}

bool npc::autonomous_follow_maintenance()
{
    const Character *leader = follower_leader();
    if( !autonomous_maintenance_allowed() || body_state_.in_vehicle ||
        mind_.activity || in_sleep_state() || !is_safe() || sees_dangerous_field( pos_bub() ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const bool together = leader && attitude == NPCATT_FOLLOW && !leader->body_state().in_vehicle &&
                          sees( here, *leader ) &&
                          rl_dist( pos_bub(), leader->pos_bub() ) <= 4;
    if( autonomy.plan.task != npc_autonomy_task::none && autonomous_continue_plan() ) {
        return true;
    }
    if( fetching_item ) {
        if( together && wanted_item && rl_dist( wanted_item_pos, leader->pos_bub() ) <= 4 ) {
            autonomous_announce( "pickup", _( "I'll collect the supplies we need." ) );
            pick_up_item();
            return true;
        }
        fetching_item = false;
        wanted_item = {};
    }
    if( calendar::now( world() ) - autonomy.maintenance_checked < 2_seconds ) {
        return false;
    }
    autonomy.maintenance_checked = calendar::now( world() );
    refresh_autonomous_inventory();
    const item_location weapon = get_wielded_item();
    // Restore the ability to fight before optional housekeeping, even when separated.
    if( weapon && weapon->is_gun() && !ccb::domains::items::ammo_sufficient( *( weapon ),  this ) &&
        autonomous_reload_step() ) {
        return true;
    }
    if( together && autonomous_weapon_step() ) {
        return true;
    }
    struct candidate {
        const char *action;
        int task;
        double score;
    };
    const bool tracks_food = ccb::domains::character::needs_food( *this );
    const bool supplies_missing = ( tracks_food &&
                                    ( autonomy.food_kcal < autonomy.food_target / 2 ||
                                      autonomy.water_quench < autonomy.water_target / 2 ) ) ||
                                  autonomy.healing_units == 0;
    const bool loaded = weapon && weapon->is_gun() &&
                        ccb::domains::items::ammo_sufficient( *( weapon ),  this );
    const double priorities[] = { has_new_items ? 0.55 : 0.25, loaded ? 0.35 : 0.65,
                                  0.30, 0.15, supplies_missing ? 0.60 : 0.20
                                };
    const char *actions[] = { "equipment", "reload", "supplies", "organize", "pickup" };
    std::vector<candidate> choices;
    for( int offset = 0; offset < 5; ++offset ) {
        const int task = ( autonomy.maintenance_cursor + offset ) % 5;
        if( ( task == 2 || task == 4 ) && !together ) {
            continue;
        }
        autonomy.serviced_actions.try_emplace( actions[task], calendar::now( world() ) - 30_seconds );
        choices.push_back( { actions[task], task,
                             autonomous_decision_score( actions[task], priorities[task],
                                     task == 0 ? 300 : 100 ) } );
    }
    std::stable_sort( choices.begin(), choices.end(), []( const candidate & a, const candidate & b ) {
        return a.score > b.score;
    } );
    for( const candidate &choice : choices ) {
        if( choice.score < 0 ) {
            continue;
        }
        bool acted = false;
        switch( choice.task ) {
            case 0:
                if( has_new_items || calendar::now( world() ) - autonomy.equipment_checked >=
                    npc_autonomy::cadence( 30_seconds, getID().get_value() ) ) {
                    autonomy.equipment_checked = calendar::now( world() );
                    has_new_items = false;
                    acted = autonomous_equipment_step() || wield_better_weapon();
                    has_new_items = acted;
                }
                break;
            case 1:
                acted = autonomous_reload_step();
                break;
            case 2:
                acted = autonomous_supply_step();
                break;
            case 3:
                acted = autonomous_organize_step();
                break;
            case 4:
                if( rules.has_flag( ally_rule::allow_pick_up ) &&
                    calendar::now( world() ) - autonomy.loot_checked >=
                    npc_autonomy::cadence( 2_seconds, getID().get_value() ) ) {
                    autonomy.loot_checked = calendar::now( world() );
                    find_item();
                    if( fetching_item ) {
                        autonomy.reason = _( "Collecting useful supplies nearby." );
                        autonomous_announce( "pickup", _( "I'll collect the supplies we need." ) );
                        pick_up_item();
                        acted = true;
                    }
                }
                break;
        }
        autonomous_decision_result( choice.action, acted );
        if( acted ) {
            autonomy.maintenance_cursor = ( choice.task + 1 ) % 5;
            return true;
        }
    }
    autonomy.reason = together ? _( "Following the team and watching for threats." ) :
                      _( "Rejoining the team with my equipment ready." );
    return false;
}

tripoint_bub_ms npc::autonomous_follow_position()
{
    Character *companion = follower_leader();
    if( !companion ) {
        path.clear();
        return pos_bub();
    }
    const tripoint_bub_ms leader = companion->pos_bub();
    const int distance = std::clamp( follow_distance(), 1, 3 );
    std::vector<std::pair<int, tripoint_bub_ms>> candidates;
    const auto &leader_route = ccb::domains::character::get_auto_move_route( *( companion ) );
    std::vector<tripoint_bub_ms> reserved_positions;
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( wr->creatures() != nullptr ) {
        for( const npc &other : wr->creatures()->all_npcs() ) {
            if( &other != this && is_autonomy_teammate( other ) && !other.path.empty() &&
                sees( here, other ) ) {
                reserved_positions.push_back( other.path.back() );
            }
        }
    }
    const auto available = [&]( const tripoint_bub_ms & p ) {
        return p != leader && rl_dist( p, leader ) <= distance && could_move_onto( p ) &&
               !is_no_go_position( here.get_abs( p ) ) && !sees_dangerous_field( p ) &&
               ( p == pos_bub() || ccb::domains::game::is_empty( *wr, p ) ) &&
               std::find( leader_route.begin(), leader_route.end(), p ) == leader_route.end() &&
               std::find( reserved_positions.begin(), reserved_positions.end(), p ) ==
               reserved_positions.end();
    };
    if( autonomy.follow_goal && calendar::now( world() ) - autonomy.follow_checked < 2_seconds ) {
        const tripoint_bub_ms cached = here.get_bub( *autonomy.follow_goal );
        if( available( cached ) ) {
            if( cached == pos_bub() ) {
                path.clear();
                return cached;
            }
            const bool reusable = !path.empty() && path.back() == cached &&
                                  rl_dist( pos_bub(), path.front() ) == 1 &&
                                  ccb::domains::game::is_empty( *wr, path.front() ) &&
            std::all_of( path.begin(), path.end(), [this, &here]( const auto & p ) {
                return could_move_onto( p ) && !sees_dangerous_field( p ) &&
                       !is_no_go_position( here.get_abs( p ) );
            } );
            if( reusable || update_path( cached, true ) ) {
                return cached;
            }
        }
    }
    autonomy.follow_checked = calendar::now( world() );
    for( const tripoint_bub_ms &p : here.points_in_radius( leader, distance ) ) {
        if( !available( p ) ) {
            continue;
        }
        const int score = rl_dist( pos_bub(), p ) * 10 +
                          ( here.has_flag( ter_furn_flag::TFLAG_DOOR, p ) ? 30 : 0 );
        candidates.emplace_back( score, p );
    }
    std::stable_sort( candidates.begin(), candidates.end(), []( const auto & a, const auto & b ) {
        return a.first < b.first;
    } );
    for( const auto &candidate : candidates ) {
        if( update_path( candidate.second, true ) ) {
            autonomy.follow_goal = here.get_abs( candidate.second );
            return candidate.second;
        }
    }
    path.clear();
    autonomy.follow_goal.reset();
    return pos_bub();
}
