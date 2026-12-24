// Monster movement code; essentially, the AI
#include "domains/creatures/monster.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_goal_policy.h"
#include <algorithm>
#include <optional>
#include <string>

#include "domains/character/bionics.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/map/field.h"
#include "domains/map/gates.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monfaction.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster_destination_plan.h"
#include "domains/creatures/monster_movement_plan.h"
#include "domains/creatures/monster_oracle.h"
#include "domains/creatures/monster_planning_reaction.h"
#include "domains/creatures/monster_target_selection.h"
#include "domains/creatures/mtype.h"
#include "domains/map/pathfinding.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"

#include "domains/creatures/monmove_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

using ccb::internal::monmove_split::target_map;

static const efftype_id effect_docile( "docile" );
static const efftype_id effect_dragging( "dragging" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_monster_locked_on( "monster_locked_on" );
static const efftype_id effect_operating( "operating" );
static const mfaction_str_id monfaction_player( "player" );
static const species_id species_ZOMBIE( "ZOMBIE" );

struct monster_plan {
    explicit monster_plan( const monster &mon );

    // Bots are more intelligent than most living stuff
    bool smart_planning;

    bool fleeing;
    bool docile;

    const bool angers_hostile_weak;
    const bool fears_hostile_weak;
    const bool placate_hostile_weak;
    const int angers_hostile_near;
    const int angers_hostile_seen;

    bool group_morale;
    bool swarms;

    // 8.6f is rating for tank drone 60 tiles away, moose 16 or boomer 33
    float dist;

    int max_sight_range;

    const int angers_mating_season;
    const int angers_cub_threatened;
    const int fears_hostile_near;
    const int fears_hostile_seen;

    Creature *target = nullptr;
};

monster_plan::monster_plan( const monster &mon ) :
    angers_hostile_weak( mon.type->has_anger_trigger( mon_trigger::HOSTILE_WEAK ) ),
    fears_hostile_weak( mon.type->has_fear_trigger( mon_trigger::HOSTILE_WEAK ) ),
    placate_hostile_weak( mon.type->has_placate_trigger( mon_trigger::HOSTILE_WEAK ) ),
    angers_hostile_near( mon.type->has_anger_trigger( mon_trigger::HOSTILE_CLOSE ) ? 5 : 0 ),
    angers_hostile_seen( mon.type->has_anger_trigger( mon_trigger::HOSTILE_SEEN ) ?
                         ccb::sim::random::range( mon.world(), 0, 2 ) : 0 ),
    angers_mating_season( mon.type->has_anger_trigger( mon_trigger::MATING_SEASON ) ? 3 : 0 ),
    angers_cub_threatened( mon.type->has_anger_trigger( mon_trigger::PLAYER_NEAR_BABY ) ? 8 : 0 ),
    fears_hostile_near( mon.type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) ? 5 : 0 ),
    fears_hostile_seen( mon.type->has_fear_trigger( mon_trigger::HOSTILE_SEEN ) ?
                        ccb::sim::random::range( mon.world(), 0, 2 ) : 0 )
{
    smart_planning = mon.has_flag( mon_flag_PRIORITIZE_TARGETS );
    max_sight_range = std::max( mon.type->vision_day, mon.type->vision_night );
    dist = !smart_planning ? max_sight_range : 8.6f;
    fleeing = false;
    docile = mon.friendly != 0 && mon.has_effect( effect_docile );
    swarms = mon.has_flag( mon_flag_SWARMS );
    group_morale = mon.has_flag( mon_flag_GROUP_MORALE ) && mon.morale < mon.type->morale;
}

void ccb::domains::creatures::anger_hostile_seen( monster &mon,  const monster_plan &mon_plan )
{
    if( mon_plan.fleeing ) {
        // runng away, too busy to be angry
        return;
    }

    // Decide that the player is too annoying, less likely than the other triggers
    const monster_planning_reaction reaction = react_to_hostile_sighting( { mon.anger, mon.morale },
            mon_plan.angers_hostile_seen, mon_plan.fleeing );
    if( reaction.draw_aggro &&
        ccb::sim::random::ratio( mon.world(),  reaction.values.anger, reaction.denominator ) ) {
        if( mon_plan.target->world() != nullptr &&
            mon_plan.target == mon_plan.target->world()->primary_avatar() ) {
            add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by seeing you", mon.name() );
        } else {
            add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by seeing %s", mon.name(),
                           mon_plan.target->get_name() );
        }
        mon.aggro_character = true;
    }
}

void ccb::domains::creatures::anger_mating_season( monster &mon,  const monster_plan &mon_plan )
{
    if( mon_plan.angers_mating_season > 0 && mon.anger <= 30 ) {
        if( ccb::domains::creatures::mating_angry( mon ) ) {
            const monster_planning_reaction reaction = react_to_mating_season( { mon.anger, mon.morale },
                    mon_plan.angers_mating_season, true );
            mon.anger = reaction.values.anger;
            if( reaction.draw_aggro &&
                ccb::sim::random::ratio( mon.world(),  mon.anger, reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by season", mon.name() );
                mon.aggro_character = true;
            }
        }
    }
}

void ccb::domains::creatures::anger_cub_threatened( monster &mon,  monster_plan &mon_plan )
{
    if( mon_plan.angers_cub_threatened < 0 ) {
        // return early, not angered by cubs being threatened
        return;
    }

    // This monster protects no cubs of its own, so the per-tmp `is_baby` check
    // below (which depends only on THIS monster's baby_type, not on tmp) can
    // never be true: the loop body would touch nothing. Skip the whole O(M)
    // scan over all_monsters() — a no-op for the vast majority of monsters
    // (e.g. zombies), which turns a per-monster O(M) into O(M^2) in hordes.
    // Behaviour is bit-for-bit identical: no anger/morale/aggro writes, no
    // rate_target calls, no RNG consumed.
    if( mon.type->baby_type.baby_monster.is_null() &&
        mon.type->baby_type.baby_monster_group.is_null() ) {
        return;
    }

    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( monster &tmp : rt->creatures()->all_monsters() ) {
        bool is_baby = false;
        if( !mon.type->baby_type.baby_monster.is_null() ) {
            is_baby = mon.type->baby_type.baby_monster == tmp.type->id;
        }
        if( !mon.type->baby_type.baby_monster_group.is_null() ) {
            is_baby = MonsterGroupManager::IsMonsterInGroup( mon.type->baby_type.baby_monster_group,
                      tmp.type->id );
        }
        if( is_baby ) {
            // baby nearby; is the player too close?
            mon_plan.dist = tmp.rate_target( *mon_plan.target, mon_plan.dist, mon_plan.smart_planning );
            if( mon_plan.dist <= 3 ) {
                //proximity to baby; monster gets furious and less likely to flee
                const monster_planning_values reaction = react_to_threatened_cub( { mon.anger, mon.morale },
                        mon_plan.angers_cub_threatened );
                mon.anger = reaction.anger;
                mon.morale = reaction.morale;
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by threatening %s",
                               mon.name(),
                               tmp.name() );
                mon.aggro_character = true;
            }
        }
    }
}

bool ccb::domains::creatures::mating_angry( const monster &mon )
{
    bool mating_angry = false;
    season_type season = season_of_year( mon.world(), calendar::now( mon.world() ) );
    for( const std::string &elem : mon.type->baby_flags ) {
        if( ( season == SUMMER && elem == "SUMMER" ) ||
            ( season == WINTER && elem == "WINTER" ) ||
            ( season == SPRING && elem == "SPRING" ) ||
            ( season == AUTUMN && elem == "AUTUMN" ) ) {
            mating_angry = true;
            break;
        }
    }
    return mating_angry;
}

static bool sees_level( const map &here, const std::bitset<OVERMAP_LAYERS> &seen_levels,
                        const int z )
{
    return here.inbounds_z( z ) && seen_levels.test( here.layer_for_z( z ) );
}

static void plan_monster_npc_targets( monster &mon, const map &here,
                                      const std::bitset<OVERMAP_LAYERS> &seen_levels,
                                      monster_plan &mon_plan, int &valid_targets )
{
    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    monster_motion_profile::frame *const profile = rt->active_monster_motion_profile();
    for( npc &who : rt->creatures()->all_npcs() ) {
        monster_motion_profile::increment( profile, monster_motion_profile::counter::npc_visits );
        const mf_attitude faction_att = mon.faction.obj().attitude( who.get_monster_faction() );
        if( faction_att == MFA_NEUTRAL || faction_att == MFA_FRIENDLY ||
            !sees_level( here, seen_levels, who.posz() ) ) {
            continue;
        }
        const float rating = mon.rate_target( who, mon_plan.dist, mon_plan.smart_planning );
        const bool fleeing_from = mon.is_fleeing( who );
        monster_target_selection selection( { mon_plan.dist, valid_targets, mon_plan.fleeing },
                                            monster_target_kind::npc, rating, fleeing_from, faction_att == MFA_HATE );
        while( selection.request() != monster_target_request::none ) {
            bool accepted = false;
            switch( selection.request() ) {
                case monster_target_request::tie_attack:
                case monster_target_request::replacement_attack:
                    accepted = mon.attitude( &who ) == MATT_ATTACK;
                    break;
                case monster_target_request::tie_follow:
                    accepted = mon.attitude( &who ) == MATT_FOLLOW;
                    break;
                case monster_target_request::tie_draw:
                    accepted = ccb::sim::random::chance( who.world(),  selection.tie_chance() );
                    break;
                case monster_target_request::none:
                    break;
            }
            selection.answer( accepted );
        }
        const monster_target_choice choice = selection.result();
        if( choice.selected ) {
            mon_plan.target = &who;
        }
        mon_plan.dist = choice.state.best;
        valid_targets = choice.state.valid_targets;
        mon_plan.fleeing = choice.state.fleeing;
        if( rating <= 5 ) {
            const monster_planning_reaction near_reaction = react_to_near_hostile( { mon.anger, mon.morale },
                    mon_plan.angers_hostile_near, mon_plan.fears_hostile_near );
            mon.anger = near_reaction.values.anger;
            if( near_reaction.draw_aggro &&
                ccb::sim::random::ratio( who.world(),  mon.anger, near_reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by proximity to %s",
                               mon.name(), who.identity().name );
                mon.aggro_character = true;
            }
            mon.morale = near_reaction.values.morale;
            ccb::domains::creatures::anger_mating_season( mon,  mon_plan );
        }
        const monster_planning_values seen_reaction = react_to_seen_hostile( { mon.anger, mon.morale },
                mon_plan.angers_hostile_seen, mon_plan.fears_hostile_seen, mon_plan.fleeing,
                valid_targets != 0 );
        mon.anger = seen_reaction.anger;
        if( !mon_plan.fleeing && valid_targets != 0 ) {
            mon.morale = seen_reaction.morale;
            ccb::domains::creatures::anger_hostile_seen( mon,  mon_plan );
        }
    }
}

static void plan_monster_reachable_and_swarm( monster &mon, map &here,
        const std::bitset<OVERMAP_LAYERS> &seen_levels, monster_plan &mon_plan,
        int &valid_targets, int &turns_since_target, monster_motion_profile::scope &timing )
{
    namespace profile = monster_motion_profile;
    constexpr int max_turns_for_rate_limiting = 1800;
    constexpr double max_turns_to_skip = 600.0;
    const float rate_limiting_factor =
        1.0 - logarithmic_range( 0, max_turns_for_rate_limiting, turns_since_target );
    const int turns_to_skip = max_turns_to_skip * rate_limiting_factor;
    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    profile::frame *const active = rt->active_monster_motion_profile();
    creature_tracker &tracker = *rt->creatures();
    if( mon.friendly == 0 && ( turns_to_skip == 0 || turns_since_target % turns_to_skip == 0 ) ) {
        tracker.for_each_reachable( mon, [&mon]( const mfaction_id & other ) {
            const mf_attitude faction_att = mon.faction->attitude( other );
            return !( faction_att == MFA_NEUTRAL || faction_att == MFA_FRIENDLY );
        },
        [&mon, &here, &seen_levels, &mon_plan, &valid_targets, active]( Creature * other ) {
            profile::increment( active, profile::counter::hostile_visits );
            if( !sees_level( here, seen_levels, other->posz() ) ) {
                return;
            }
            if( other->script_actor_kind() != "monster" ) {
                return;
            }
            const float rating = mon.rate_target( *other, mon_plan.dist, mon_plan.smart_planning );
            monster_target_selection selection( { mon_plan.dist, valid_targets, mon_plan.fleeing },
                                                monster_target_kind::reachable_monster, rating );
            if( selection.request() == monster_target_request::tie_draw ) {
                selection.answer( ccb::sim::random::chance( mon.world(),  selection.tie_chance() ) );
            }
            const monster_target_choice choice = selection.result();
            if( choice.selected ) {
                mon_plan.target = other;
            }
            mon_plan.dist = choice.state.best;
            valid_targets = choice.state.valid_targets;
            if( rating <= 5 ) {
                const monster_planning_reaction near_reaction = react_to_near_hostile( { mon.anger, mon.morale },
                        mon_plan.angers_hostile_near, mon_plan.fears_hostile_near );
                mon.anger = near_reaction.values.anger;
                mon.morale = near_reaction.values.morale;
            }
            const monster_planning_values seen_reaction = react_to_seen_hostile( { mon.anger, mon.morale },
                    mon_plan.angers_hostile_seen, mon_plan.fears_hostile_seen, mon_plan.fleeing,
                    valid_targets != 0 );
            mon.anger = seen_reaction.anger;
            if( !mon_plan.fleeing && valid_targets != 0 ) {
                mon.morale = seen_reaction.morale;
            }
        } );
    }

    timing.next( profile::stage::plan_vehicle );
    if( !mon_plan.target ) {
        const std::set<tripoint_bub_ms> target_vehicles =
            ccb::domains::maps::get_moving_vehicle_targets( here, mon, MAX_VIEW_DISTANCE );
        if( !target_vehicles.empty() && !mon.get_pathfinding_settings().avoid_dangerous_fields ) {
            const tripoint_bub_ms target_pt = random_entry( here.world(),  target_vehicles );
            const optional_vpart_position vp = here.veh_at( target_pt );
            Character *driver = vp ? vp->vehicle().get_driver( here ) : nullptr;
            if( driver ) {
                mon_plan.target = driver;
                mon_plan.dist = mon.rate_target( *driver, mon_plan.dist, mon_plan.smart_planning );
            }
        }
    }

    turns_since_target = mon_plan.target == nullptr
                         ? std::min( turns_since_target + 1, max_turns_for_rate_limiting )
                         : 0;

    timing.next( profile::stage::plan_group );
    const mfaction_id actual_faction = mon.friendly == 0 ?
                                       static_cast<const mfaction_id &>( mon.faction ) : monfaction_player;
    mon_plan.swarms = mon_plan.swarms && mon_plan.target == nullptr;
    if( mon_plan.group_morale || mon_plan.swarms ) {
        tracker.for_each_reachable( mon, [actual_faction]( const mfaction_id & other ) {
            return actual_faction == other;
        },
        [&mon, &here, &seen_levels, &mon_plan, active]( Creature * other ) {
            profile::increment( active, profile::counter::group_visits );
            if( !sees_level( here, seen_levels, other->posz() ) ) {
                return;
            }
            if( other->script_actor_kind() != "monster" ) {
                return;
            }
            const float rating = mon.rate_target( *other, mon_plan.dist, mon_plan.smart_planning );
            mon.morale = morale_after_group_observation( mon.morale, rating, mon_plan.group_morale );
            const monster_swarm_action swarm_action = choose_monster_swarm_action( rating,
                    mon_plan.dist, mon.wandf, mon_plan.swarms );
            if( mon_plan.swarms ) {
                if( swarm_action == monster_swarm_action::disperse ) {
                    mon.wander_pos = mon.pos_abs();
                    while( mon.wander_pos == mon.pos_abs() ) {
                        mon.wander_pos += point( ccb::sim::random::range( mon.world(),  -3, 3 ),
                                                 ccb::sim::random::range( mon.world(),  -3, 3 ) );
                    }
                    mon.wandf = 2;
                    mon_plan.target = nullptr;
                } else if( swarm_action == monster_swarm_action::follow_ally ) {
                    mon_plan.target = other;
                    mon_plan.dist = rating;
                }
            }
        } );
    }
}

static void commit_monster_plan_goal( monster &mon, map &here, Character &player_character,
                                      const monster_plan &mon_plan,
                                      const std::vector<tripoint_abs_ms> &patrol_route,
                                      int &next_patrol_point )
{
    const auto follow_goal = [&]( Creature & target ) {
        monster_destination_plan goal( mon, target, here );
        return goal.commit( propose_monster_destination( goal.view() ), here );
    };
    const auto point_goal = [&]( const tripoint_abs_ms & destination, monster_point_goal kind ) {
        monster_destination_plan goal( mon, here, destination, kind );
        return goal.commit( propose_monster_destination( goal.view() ), here );
    };

    if( mon.has_effect( effect_dragging ) ) {
        if( mon.type->has_special_attack( "OPERATE" ) ) {
            bool found_path_to_couch = false;
            tripoint_bub_ms tmp( mon.pos_bub() + point( 12, 12 ) );
            tripoint_bub_ms couch_loc;
            for( const tripoint_bub_ms &couch_pos :
                 ccb::domains::maps::find_furnitures_with_flag_in_radius(
                     here, mon.pos_bub(), 10, ter_furn_flag::TFLAG_AUTODOC_COUCH ) ) {
                if( here.clear_path( mon.pos_bub(), couch_pos, 10, 0, 100 ) &&
                    rl_dist( mon.pos_bub(), couch_pos ) < rl_dist( mon.pos_bub(), tmp ) ) {
                    tmp = couch_pos;
                    found_path_to_couch = true;
                    couch_loc = couch_pos;
                }
            }
            if( !found_path_to_couch ) {
                mon.anger = 0;
                mon.remove_effect( effect_dragging );
            } else {
                point_goal( here.get_abs( couch_loc ), monster_point_goal::furniture );
            }
        }
    } else if( mon_plan.target != nullptr ) {
        const Creature::Attitude att_to_target = mon.attitude_to( *mon_plan.target );
        monster_destination_plan destination_plan( mon, *mon_plan.target, here,
                att_to_target == Creature::Attitude::HOSTILE, mon_plan.fleeing );
        const auto destination = propose_monster_destination( destination_plan.view() );
        if( !destination_plan.commit( destination, here ) ) {
            return;
        }
        if( ( mon_plan.angers_hostile_weak || mon_plan.fears_hostile_weak ||
              mon_plan.placate_hostile_weak ) &&
            att_to_target != Creature::Attitude::FRIENDLY ) {
            const int hp_per = mon_plan.target->hp_percentage();
            const monster_planning_reaction reaction = react_to_weak_target( { mon.anger, mon.morale },
                    hp_per, mon_plan.angers_hostile_weak, mon_plan.fears_hostile_weak,
                    mon_plan.placate_hostile_weak );
            mon.anger = reaction.values.anger;
            mon.morale = reaction.values.morale;
            if( reaction.draw_aggro &&
                ccb::sim::random::ratio( player_character.world(),  mon.anger, reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by %s's weakness",
                               mon.name(), mon_plan.target->disp_name() );
                mon.aggro_character = true;
            }
        }
    } else if( !patrol_route.empty() ) {
        tripoint_abs_ms next_stop = patrol_route.at( next_patrol_point );
        if( patrol_route.size() > 1 && rl_dist( next_stop, mon.pos_abs() ) < 2 ) {
            next_patrol_point = choose_monster_patrol_index( next_patrol_point, patrol_route.size(), true );
            next_stop = patrol_route.at( next_patrol_point );
        }
        point_goal( next_stop, monster_point_goal::patrol );
    } else if( mon.friendly != 0 && mon.has_effect( effect_led_by_leash ) &&
               mon.pos_abs().z() == mon.get_dest().z() ) {
        if( !follow_goal( player_character ) ) {
            return;
        }
        if( mon.friendly > 0 && ccb::sim::random::chance( player_character.world(),  3 ) ) {
            mon.friendly--;
        }
    } else if( mon.friendly > 0 && ccb::sim::random::chance( player_character.world(),  3 ) ) {
        mon.friendly--;
    } else if( ccb::domains::creatures::is_pet_follow( mon ) && mon.sees( here, player_character ) &&
               ( mon.pos_abs().z() == player_character.pos_abs().z() ||
                 mon.pos_abs().z() == mon.get_dest().z() ) ) {
        follow_goal( player_character );
    }
}

void monster::plan()
{
    namespace profile = monster_motion_profile;
    profile::frame *const active = ccb::internal::monmove_split::active_profile( *this );
    profile::scope timing( active, profile::stage::plan_setup );
    if( ccb::domains::creatures::is_weather_frozen( *this ) ||
        ccb::domains::creatures::is_weather_dormant( *this ) ) {
        return;
    }
    CATA_PROFILE_SCOPE();
    monster_plan mon_plan( *this );

    map &here = target_map( *this );
    const std::bitset<OVERMAP_LAYERS> seen_levels =
        ccb::domains::maps::get_inter_level_visibility( here, posz() );
    const monster_attitude mood = attitude();
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->player();
    timing.next( profile::stage::plan_player );
    if( has_flag( mon_flag_LOCKS_ON ) &&
        sees( here, player_character.pos_bub( here ), true ) ) {
        add_effect( effect_monster_locked_on, 2_minutes );
    }

    if( friendly == 0 && sees_level( here, seen_levels, player_character.posz() ) &&
        sees( here, player_character ) ) {
        mon_plan.dist = rate_target_impl( player_character, mon_plan.dist, mon_plan.smart_planning, true );
        mon_plan.fleeing = mon_plan.fleeing || is_fleeing( player_character );
        mon_plan.target = &player_character;
        anger = react_to_seen_hostile( { anger, morale }, mon_plan.angers_hostile_seen, 0,
                                       mon_plan.fleeing, true ).anger;
        ccb::domains::creatures::anger_hostile_seen( *this,  mon_plan );
        if( mon_plan.dist <= 5 ) {
            const monster_planning_reaction near_reaction = react_to_near_hostile( { anger, morale },
                    mon_plan.angers_hostile_near, mon_plan.fears_hostile_near );
            anger = near_reaction.values.anger;
            if( near_reaction.draw_aggro &&
                ccb::sim::random::ratio( player_character.world(),  anger, near_reaction.denominator ) ) {
                add_msg_debug( debugmode::DF_MONSTER, "%s's character aggro triggered by proximity", name() );
                aggro_character = true;
            }
            morale = near_reaction.values.morale;
            ccb::domains::creatures::anger_mating_season( *this,  mon_plan );
        }
        ccb::domains::creatures::anger_cub_threatened( *this,  mon_plan );
    } else if( friendly != 0 && !mon_plan.docile ) {
        timing.next( profile::stage::plan_friendly );
        const auto consider = [&]( monster & tmp ) {
            profile::increment( active, profile::counter::friendly_visits );
            if( tmp.friendly == 0 && tmp.attitude_to( *this ) == Attitude::HOSTILE &&
                sees_level( here, seen_levels, tmp.posz() ) ) {
                const float rating = rate_target( tmp, mon_plan.dist, mon_plan.smart_planning );
                const monster_target_choice choice = monster_target_selection(
                { mon_plan.dist, 0, mon_plan.fleeing },
                monster_target_kind::friendly_monster, rating ).result();
                if( choice.selected ) {
                    mon_plan.target = &tmp;
                }
                mon_plan.dist = choice.state.best;
            }
        };
        std::vector<shared_ptr_fast<monster>> candidates;
        if( rt->creatures()->nearby_monster_targets(
                here.get_abs( ccb::domains::maps::observer_position( here, *this ) ), candidates ) ) {
            for( const auto &candidate : candidates ) {
                if( !candidate->is_dead() ) {
                    consider( *candidate );
                }
            }
        } else {
            for( monster &tmp : rt->creatures()->all_monsters() ) {
                consider( tmp );
            }
        }
    }

    if( mon_plan.docile ) {
        if( friendly != 0 && mon_plan.target != nullptr ) {
            monster_destination_plan goal_plan( *this, *mon_plan.target, here );
            goal_plan.commit( propose_monster_destination( goal_plan.view() ), here );
        }
        return;
    }

    timing.next( profile::stage::plan_npcs );
    int valid_targets = ( mon_plan.target == nullptr ) ? 0 : 1;
    plan_monster_npc_targets( *this, here, seen_levels, mon_plan, valid_targets );
    timing.next( profile::stage::plan_hostile );
    mon_plan.fleeing = mon_plan.fleeing || ( mood == MATT_FLEE );
    plan_monster_reachable_and_swarm( *this, here, seen_levels, mon_plan, valid_targets,
                                      turns_since_target, timing );

    timing.next( profile::stage::plan_goal );
    if( type->has_special_attack( "OPERATE" ) && has_effect( effect_operating ) ) {
        friendly = 100;
        for( Creature *critter : ccb::domains::maps::get_creatures_in_radius( here, pos_bub(), 6 ) ) {
            anger = critter->in_species( species_ZOMBIE ) ? 100 : 0;
        }
    }

    commit_monster_plan_goal( *this, here, player_character, mon_plan, patrol_route,
                              next_patrol_point );
}
