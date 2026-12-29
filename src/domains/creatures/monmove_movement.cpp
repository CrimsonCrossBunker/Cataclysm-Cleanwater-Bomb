// Monster movement code; essentially, the AI
#include "domains/creatures/monster.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "domains/creatures/behavior.h"
#include "domains/character/bionics.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/gates.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster_destination_plan.h"
#include "domains/creatures/monster_movement_plan.h"
#include "domains/creatures/monster_oracle.h"
#include "domains/creatures/monster_step_selection.h"
#include "domains/creatures/mtype.h"
#include "domains/map/pathfinding.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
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
#include "sim/creatures/ai_planner.h"
#include "sim/world/world_runtime.h"

#include "domains/creatures/monmove_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/map/map.h"

using ccb::internal::monmove_split::target_map;

static const efftype_id effect_countdown( "countdown" );
static const efftype_id effect_dragging( "dragging" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_immobilization( "immobilization" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_operating( "operating" );
static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_stunned( "stunned" );
static const flag_id json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_GRAB_FILTER( "GRAB_FILTER" );

static bool try_monster_scent_or_wander_dest( monster &mon, const map &here,
        tripoint_bub_ms &out_dest )
{
    if( mon.has_flag( mon_flag_SMELLS ) ) {
        mon.unset_dest();
        const tripoint_bub_ms tmp = tripoint_bub_ms( ccb::domains::creatures::scent_move( mon ) );
        if( tmp.x() != -1 ) {
            out_dest = tmp;
            return true;
        }
    }
    if( mon.wandf > 0 && mon.friendly == 0 ) {
        mon.unset_dest();
        if( mon.wander_pos != mon.pos_abs() ) {
            out_dest = here.get_bub( mon.wander_pos );
            return true;
        }
    }
    return false;
}

static void update_monster_move_path( monster &mon, map &here,
                                      std::vector<tripoint_bub_ms> &path,
                                      const tripoint_bub_ms &local_dest,
                                      const std::function<bool()> &can_pf,
                                      const std::function<void()> &reset_pf_cd,
                                      const std::function<void()> &inc_pf_cd )
{
    while( !path.empty() && path.front() == mon.pos_bub() ) {
        path.erase( path.begin() );
    }
    const pathfinding_settings &pf_settings = mon.get_pathfinding_settings();
    if( pf_settings.max_dist < rl_dist( mon.pos_abs(), mon.get_dest() ) ) {
        return;
    }
    if( !path.empty() && rl_dist( mon.pos_bub(), path.front() ) < 2 && path.back() == local_dest ) {
        return;
    }
    monster_motion_profile::frame *const profile = ccb::internal::monmove_split::active_profile( mon );
    if( can_pf() ) {
        monster_motion_profile::increment( profile, monster_motion_profile::counter::routes );
        path = ccb::domains::maps::route( here, mon, pathfinding_target::point( local_dest ) );
        if( path.empty() ) {
            inc_pf_cd();
        }
    } else {
        monster_motion_profile::increment( profile, monster_motion_profile::counter::straight_routes );
        path = ccb::domains::maps::straight_route( here, mon.pos_bub(), local_dest );
        if( !path.empty() && std::any_of( path.begin(), path.end(), mon.get_path_avoid() ) ) {
            path.clear();
        }
    }
    if( !path.empty() ) {
        reset_pf_cd();
    }
}

// General movement.
// Currently, priority goes:
// 1) Special Attack
// 2) Sight-based tracking
// 3) Scent-based tracking
// 4) Sound-based tracking
static bool resolve_monster_move_destination( monster &mon, map &here,
        creature_tracker &creatures, std::vector<tripoint_bub_ms> &path,
        const std::function<bool()> &can_pf,
        const std::function<void()> &reset_pf_cd, const std::function<void()> &inc_pf_cd,
        tripoint_bub_ms &destination, bool &pathed, monster_motion_profile::scope &timing )
{
    namespace profile = monster_motion_profile;
    profile::frame *const active = ccb::internal::monmove_split::active_profile( mon );
    timing.next( profile::stage::move_neighbors );
    bool moved = false;
    bool try_to_move = false;
    for( const tripoint_bub_ms &dest : here.points_in_radius( mon.pos_bub(), 1, 1 ) ) {
        profile::increment( active, profile::counter::neighbor_checks );
        if( dest != mon.pos_bub() && mon.can_move_to( dest ) &&
            creatures.creature_at( dest, true ) == nullptr ) {
            try_to_move = true;
            break;
        }
    }

    timing.next( profile::stage::move_path );
    tripoint_bub_ms local_dest = here.get_bub( mon.get_dest() );
    if( try_to_move ) {
        bool move_without_target = false;
        if( mon.is_wandering() && ccb::domains::creatures::has_intelligence( mon ) && mon.can_see() ) {
            move_without_target = try_monster_scent_or_wander_dest( mon, here, local_dest );
        }
        if( !mon.is_wandering() || move_without_target ) {
            update_monster_move_path( mon, here, path, local_dest, can_pf, reset_pf_cd, inc_pf_cd );
            if( !path.empty() && path.back() == local_dest ) {
                destination = path.front();
                moved = true;
                pathed = true;
            } else {
                destination = local_dest;
                moved = true;
            }
        }
    }
    timing.next( profile::stage::move_scent_sound );
    if( !moved && try_monster_scent_or_wander_dest( mon, here, destination ) ) {
        moved = true;
    }
    return moved;
}

static bool can_monster_z_step( const monster &mon, const map &here,
                                const tripoint_bub_ms &candidate, const bool via_ramp )
{
    bool can_z_move = ccb::domains::maps::valid_move( here, mon.pos_bub(), candidate, false, true,
                      via_ramp );
    if( candidate.z() > mon.pos_abs().z() && !( via_ramp || mon.flies() ) &&
        !( here.has_flag( ter_furn_flag::TFLAG_GOES_UP, mon.pos_bub() ) &&
           !here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, mon.pos_bub() ) ) ) {
        if( !mon.can_climb() || !ccb::domains::maps::has_floor_or_support( here, candidate ) ) {
            if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, mon.pos_bub() ) ||
                !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, candidate ) ) {
                can_z_move = false;
            }
        }
    }
    if( !can_z_move &&
        mon.pos_bub().x() / ( SEEX * 2 ) == candidate.x() / ( SEEX * 2 ) &&
        mon.pos_bub().y() / ( SEEY * 2 ) == candidate.y() / ( SEEY * 2 ) ) {
        const tripoint_bub_ms upper = candidate.z() > mon.pos_abs().z() ? candidate : mon.pos_bub();
        const tripoint_bub_ms lower = candidate.z() > mon.pos_abs().z() ? mon.pos_bub() : candidate;
        if( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, upper ) &&
            here.has_flag( ter_furn_flag::TFLAG_GOES_UP, lower ) ) {
            can_z_move = true;
        }
    }
    return can_z_move;
}

static int estimate_subtile_bash_rating( const map &here, const tripoint_bub_ms &loc,
        const tripoint_bub_ms &candidate, const std::map<damage_type_id, int> &bash_est )
{
    const optional_vpart_position vp_loc = here.veh_at( loc );
    const optional_vpart_position vp_cand = here.veh_at( candidate );
    if( !( ( vp_loc && vp_loc->vehicle().is_subtile() ) ||
           ( vp_cand && vp_cand->vehicle().is_subtile() ) ||
           ccb::domains::vehicles::subtile::has_nearby_subtile_boundary(
               here, loc, candidate ) ) ) {
        return 0;
    }
    ccb::domains::vehicles::subtile::step_actor_ctx ctx;
    ctx.ch = nullptr;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = true;
    const ccb::domains::vehicles::subtile::subtile_step_plan plan =
        ccb::domains::vehicles::subtile::evaluate_vehicle_step( here, loc, candidate, ctx );
    if( plan.verdict == ccb::domains::vehicles::subtile::step_verdict::clear ||
        plan.target_vehicle == nullptr || plan.blocker_part_idx < 0 ||
        plan.blocker_part_idx >= plan.target_vehicle->part_count() ) {
        return 0;
    }
    const tripoint_bub_ms bash_pos =
        plan.target_vehicle->bub_part_pos( here, plan.blocker_part_idx );
    return ccb::domains::maps::bash_rating( here, bash_est, bash_pos );
}

static monster_step_selection select_monster_move_step( monster &mon, map &here,
        creature_tracker &creatures, const tripoint_bub_ms &destination,
        const bool pathed, const bool can_open_doors )
{
    monster_step_selection selection;
    const bool staggers = mon.has_flag( mon_flag_STUMBLES );
    const bool can_bash = !mon.type->bash_skill.empty();
    const auto consider = [&]( const monster_step_candidate & candidate ) {
        const monster_step_proposal proposal =
            propose_monster_step( selection, candidate, staggers, pathed );
        const bool selected = proposal.select_without_draw ||
                              ( proposal.needs_draw &&
                                ccb::sim::random::ratio( here.world(),  proposal.numerator, proposal.next.switch_chance ) );
        selection = resolve_monster_step( proposal, selected );
        return selected && proposal.stop_if_selected;
    };

    const float distance_to_target = trig_dist( mon.pos_bub(), destination );
    const tripoint_bub_ms loc = mon.pos_bub();
    std::vector<tripoint_bub_ms> options = squares_closer_to( loc, destination );
    if( destination.z() < loc.z() ) {
        options.insert( options.begin(), tripoint_bub_ms( loc.x(), loc.y(), loc.z() - 1 ) );
    }
    for( tripoint_bub_ms &candidate : options ) {
        if( !here.inbounds( candidate ) ) {
            continue;
        }
        bool via_ramp = false;
        int ramp_pos = 0;
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, candidate ) ) {
            via_ramp = true;
            ramp_pos -= 1;
            candidate += tripoint_rel_ms::above;
        } else if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, candidate ) ) {
            via_ramp = true;
            ramp_pos += 1;
            candidate += tripoint_rel_ms::below;
        }
        const tripoint_abs_ms candidate_abs = here.get_abs( candidate );
        const bool is_z_move = candidate.z() != mon.pos_abs().z();
        if( is_z_move && !can_monster_z_step( mon, here, candidate, via_ramp ) ) {
            continue;
        }

        bool bad_choice = false;
        bool melee_blocked = false;
        const Creature *target = creatures.creature_at( candidate, mon.is_hallucination() );
        if( target != nullptr ) {
            if( mon.is_hallucination() != target->is_hallucination() &&
                !( ( target->world() != nullptr && target->world()->controls() != nullptr ) ?
                   target->world()->controls()->controlled( *target ) :
                   ( target->world() != nullptr && target == target->world()->primary_avatar() ) ) ) {
                continue;
            }
            const Creature::Attitude att = mon.attitude_to( *target );
            if( att == Creature::Attitude::HOSTILE &&
                ( !is_z_move || here.on_matching_stairs( mon.pos_bub(), candidate ) ) ) {
                melee_blocked = !is_z_move &&
                                ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                                    here, mon.pos_bub(), candidate, target, &mon );
                if( !melee_blocked ) {
                    consider( { candidate_abs, monster_step_kind::attack } );
                    break;
                }
                bad_choice = true;
            } else {
                if( att == Creature::Attitude::FRIENDLY &&
                    ( target->has_multi_part_anatomy() ||
                      target->has_flag( mon_flag_QUEEN ) ) ) {
                    continue;
                }
                if( !mon.has_flag( mon_flag_ATTACKMON ) && !mon.has_flag( mon_flag_PUSH_MON ) ) {
                    continue;
                }
                bad_choice = true;
            }
        }

        if( can_open_doors &&
            ccb::domains::movement::default_movement_system().probe_monster_door(
                mon, here, candidate ) != ccb::domains::movement::monster_door_probe::none ) {
            consider( { candidate_abs, monster_step_kind::door } );
            continue;
        }
        ccb::domains::creatures::shove_vehicle( mon,  destination, tripoint_bub_ms( candidate ) );
        if( melee_blocked || ( !pathed && !mon.can_move_to( candidate ) ) ) {
            if( !can_bash || mon.has_flag( json_flag_CANNOT_ATTACK ) ) {
                continue;
            }
            if( !melee_blocked && !mon.provocative_sound && mon.is_wandering() &&
                destination == here.get_bub( mon.wander_pos ) ) {
                continue;
            }
            const std::map<damage_type_id, int> bash_est =
                ccb::domains::creatures::bash_estimate( mon );
            int estimate = ccb::domains::maps::bash_rating( here, bash_est, candidate );
            if( estimate <= 0 && !is_z_move ) {
                estimate = estimate_subtile_bash_rating( here, loc, candidate, bash_est );
            }
            if( estimate <= 0 ) {
                continue;
            }
            if( estimate < 5 ) {
                bad_choice = true;
            }
        }
        const float progress = distance_to_target -
                               trig_dist( tripoint_bub_ms( candidate.xy(), candidate.z() + ramp_pos ),
                                          destination );
        if( consider( { candidate_abs, monster_step_kind::weighted, progress, bad_choice } ) ) {
            break;
        }
    }
    return selection;
}

static void run_monster_turn_specials(
    monster &mon, std::map<std::string, mon_special_attack, std::less<>> &special_attacks,
    const bool pacified, monster_motion_profile::scope &timing )
{
    if( mon.is_dead_state() ) {
        return;
    }
    namespace profile = monster_motion_profile;
    timing.next( profile::stage::move_behavior );
    const behavior::node_t *const root_goal = mon.type->get_goals();
    if( root_goal != nullptr && !root_goal->is_empty() ) {
        behavior::monster_oracle_t oracle( &mon );
        behavior::tree goals;
        goals.add( root_goal );
        const std::string action = goals.tick( &oracle );
        const auto attack = mon.type->special_attacks.find( action );
        if( attack != mon.type->special_attacks.end() && attack->second->call( mon ) &&
            special_attacks.count( action ) != 0 ) {
            mon.reset_special( action );
        }
    }
    timing.next( profile::stage::move_specials );

    if( mon.has_flag( json_flag_CANNOT_ATTACK ) ) {
        return;
    }
    for( const auto &sp_type : mon.type->special_attacks ) {
        if( mon.is_dead_state() ) {
            return;
        }
        const auto local_iter = special_attacks.find( sp_type.first );
        if( local_iter == special_attacks.end() || !local_iter->second.enabled ) {
            continue;
        }
        if( local_iter->second.cooldown == 0 && !pacified && !mon.is_hallucination() &&
            sp_type.second->call( mon ) && special_attacks.count( sp_type.first ) != 0 ) {
            mon.reset_special( sp_type.first );
        }
    }
}

static monster_attitude resolve_monster_current_attitude(
    const monster &mon, const Character &player_character )
{
    monster_attitude current_attitude = mon.attitude( nullptr );
    if( mon.is_wandering() ) {
        return current_attitude;
    }
    if( mon.get_dest() == player_character.pos_abs() ) {
        return mon.attitude( &player_character );
    }
    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    for( const npc &guy : rt->creatures()->all_npcs() ) {
        if( mon.get_dest() == guy.pos_abs() ) {
            current_attitude = mon.attitude( &guy );
        }
    }
    return current_attitude;
}

static void populate_monster_idle_attitude_snapshot(
    const monster &mon, const map &here, const Character &player_character,
    const std::vector<tripoint_abs_ms> &patrol_route,
    const monster_attitude current_attitude, const bool seeking_shelter,
    ccb::sim::creatures::MonsterPerceptionSnapshot &snap )
{
    if( ccb::domains::creatures::is_pet_follow( mon ) || ( mon.friendly != 0 &&
            mon.has_effect( effect_led_by_leash ) ) ) {
        const int dist = rl_dist( mon.pos_abs(), mon.get_dest() );
        snap.pet_or_leashed_close_to_player =
            ( dist <= 1 || ( dist <= 2 && !mon.has_effect( effect_led_by_leash ) &&
                             mon.sees( here, player_character ) ) ) &&
            mon.get_dest() == player_character.pos_abs() &&
            mon.pos_abs().z() == player_character.pos_abs().z();
    } else {
        snap.idle_attitude_or_within_tracking =
            ( current_attitude == MATT_IGNORE && patrol_route.empty() && !seeking_shelter ) ||
            ( ( current_attitude == MATT_FOLLOW ||
                ( mon.has_flag( mon_flag_KEEP_DISTANCE ) && current_attitude != MATT_FLEE ) ) &&
              rl_dist( mon.pos_abs(), mon.get_dest() ) <= mon.type->tracking_distance );
    }
}

static void execute_resolved_monster_move(
    monster &mon, map &here, creature_tracker &creatures,
    const ccb::sim::creatures::MonsterPerceptionSnapshot &snap,
    const tripoint_bub_ms &destination, bool moved, const bool pathed,
    const bool pacified, const tripoint_abs_ms &drag_to, Character *dragged_foe,
    std::vector<tripoint_bub_ms> &path, const Character &player_character,
    monster_motion_profile::scope &timing )
{
    tripoint_abs_ms next_step;
    const bool can_open_doors = mon.has_flag( mon_flag_CAN_OPEN_DOORS ) && !mon.is_hallucination();
    if( moved ) {
        const monster_step_selection selection =
            select_monster_move_step( mon, here, creatures, destination, pathed, can_open_doors );
        moved = selection.selected;
        next_step = selection.destination;
    }
    timing.next( monster_motion_profile::stage::move_commit );
    if( moved ) {
        const ccb::protocol::WorldCommand move_cmd = ccb::sim::creatures::make_ai_walk_command(
                    ccb::protocol::ActorRef::from_monster( snap.monster_uid ),
                    snap.self_pos, { next_step.x(), next_step.y(), next_step.z() } );
        static_cast<void>( move_cmd );
        const monster_movement_result result =
            ccb::domains::movement::default_movement_system().execute_monster_step(
                mon, here, next_step, destination, pacified, can_open_doors, drag_to, dragged_foe );
        if( result == monster_movement_result::stale ||
            result == monster_movement_result::cancelled ) {
            return;
        }
    } else {
        mon.set_moves( 0 );
        ccb::domains::creatures::stumble_voluntary( mon );
        path.clear();
    }
    if( mon.has_effect( effect_led_by_leash ) &&
        rl_dist( mon.pos_abs(), player_character.pos_abs() ) > 2 ) {
        mon.remove_effect( effect_led_by_leash );
        ccb::sim::messages::push( player_character.world(),  m_info, _( "You lose hold of a leash." ) );
    }
}

static void update_monster_move_facing( monster &mon, const tripoint_bub_ms &destination )
{
    const point_rel_ms new_d( destination.xy() - mon.pos_bub().xy() );
    if( !ccb::sim::session::is_tileset_isometric() ) {
        if( new_d.x() < 0 ) {
            mon.facing = FacingDirection::LEFT;
        } else if( new_d.x() > 0 ) {
            mon.facing = FacingDirection::RIGHT;
        }
        return;
    }
    if( new_d.y() <= 0 && new_d.x() <= 0 ) {
        mon.facing = FacingDirection::LEFT;
    }
    if( new_d.x() >= 0 && new_d.y() >= 0 ) {
        mon.facing = FacingDirection::RIGHT;
    }
}

static bool check_monster_vehicle_move_gate(
    monster &mon, const map &here, ccb::sim::creatures::MonsterPerceptionSnapshot &snap )
{
    const optional_vpart_position ovp = here.veh_at( mon.pos_bub() );
    if( mon.has_effect( effect_harnessed ) ) {
        if( !ovp.part_with_feature( "ANIMAL_CTRL", true ) ) {
            mon.remove_effect( effect_harnessed );
        } else {
            snap.harnessed_in_vehicle = true;
        }
    }
    const std::optional<vpart_reference> vp_boardable = ovp.part_with_feature( "BOARDABLE", true );
    if( vp_boardable && mon.friendly != 0 ) {
        const vehicle &veh = vp_boardable->vehicle();
        if( veh.is_moving() && veh.get_monster( here, vp_boardable->part_index() ) ) {
            snap.friendly_in_moving_vehicle = true;
        }
    }
    if( snap.harnessed_in_vehicle || snap.friendly_in_moving_vehicle ) {
        const auto gate = ccb::sim::creatures::plan_monster_turn_gate( snap );
        if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::wait_zero_moves ) {
            mon.set_moves( 0 );
            return true;
        }
    }
    return false;
}

namespace
{

Character *find_dragged_foe( monster &mon )
{
    // Make sure they're actually dragging someone.
    if( !mon.dragged_foe_id.is_valid() || !mon.has_effect( effect_dragging ) ) {
        mon.dragged_foe_id = character_id();
        return nullptr;
    }

    // Dragged critters may die or otherwise become invalid, which is why we look
    // them up each time. Luckily, monsters dragging critters is relatively rare,
    // so this check should happen infrequently.
    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    Character *dragged_foe = rt->creatures()->critter_by_id<Character>( mon.dragged_foe_id );

    if( dragged_foe == nullptr ) {
        // Target no longer valid.
        mon.dragged_foe_id = character_id();
        mon.remove_effect( effect_dragging );
    }

    return dragged_foe;
}

// Nursebot surgery code
void nursebot_operate( monster &mon, Character *dragged_foe )
{
    // No dragged foe, nothing to do.
    if( dragged_foe == nullptr || !mon.has_dest() ) {
        return;
    }

    // Nothing to do if they can't operate, or they don't think they're dragging.
    if( !( mon.type->has_special_attack( "OPERATE" ) && mon.has_effect( effect_dragging ) ) ) {
        return;
    }

    ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr && rt->primary_character() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    map &here = target_map( mon );
    if( rl_dist( mon.pos_abs(), mon.get_dest() ) == 1 &&
        !here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, here.get_bub( mon.get_dest() ) ) &&
        !mon.has_effect( effect_operating ) ) {
        if( dragged_foe->has_effect( effect_grabbed ) && !mon.has_effect( effect_countdown ) &&
            ( creatures.creature_at( mon.get_dest() ) == nullptr ||
              creatures.creature_at( mon.get_dest() ) == dragged_foe ) ) {
            ccb::sim::messages::push( here.world(),  m_bad,
                                      _( "The %1$s slowly but firmly puts %2$s down onto the Autodoc couch." ), mon.name(),
                                      dragged_foe->disp_name() );

            dragged_foe->move_to( mon.get_dest() );

            // There's still time to get away
            mon.add_effect( effect_countdown, 2_turns );
            ccb::sim::messages::push( here.world(),  m_bad,
                                      _( "The %s produces a syringe full of some translucent liquid." ), mon.name() );
        } else if( creatures.creature_at( mon.get_dest() ) != nullptr &&
                   mon.has_effect( effect_dragging ) ) {
            sounds::sound( here.world(), mon.pos_bub(), 8, sounds::sound_t::electronic_speech,
                           string_format(
                               _( "a soft robotic voice say, \"Please step away from the Autodoc, this patient needs immediate care.\"" ) ) );
            // TODO: Make it able to push NPC/player
            ccb::domains::creatures::push_to( mon, here.get_bub( mon.get_dest() ), 4, 0 );
        }
    }
    if( mon.get_effect_dur( effect_countdown ) == 1_turns && !mon.has_effect( effect_operating ) ) {
        if( dragged_foe->has_effect( effect_grabbed ) ) {

            const bionic_collection &collec = *dragged_foe->body_state().my_bionics;
            cata_assert( !collec.empty() );
            const int index = ccb::sim::random::range( here.world(),  0, collec.size() - 1 );
            const bionic *const target_cbm = &collec[index];
            const bionic &real_target =
                target_cbm->is_included()
                ? **dragged_foe->find_bionic_by_uid( target_cbm->get_parent_uid() )
                : *target_cbm;

            //8 intelligence*4 + 8 first aid*4 + 3 computer *3 + 4 electronic*1 = 77
            const float adjusted_skill = static_cast<float>( 77 ) - std::min( static_cast<float>( 40 ),
                                         static_cast<float>( 77 ) - static_cast<float>( 77 ) / static_cast<float>( 10.0 ) );

            dragged_foe->cancel_activity();
            ccb::domains::character::uninstall_bionic( rt->player(), real_target, mon, *dragged_foe,
                    adjusted_skill );

            // Remove target grab
            for( const effect &eff : dragged_foe->get_effects_with_flag( json_flag_GRAB ) ) {
                dragged_foe->remove_effect( eff.get_id() );
            }
            // And our own grab filters
            for( const effect &eff : mon.get_effects_with_flag( json_flag_GRAB_FILTER ) ) {
                mon.remove_effect( eff.get_id() );
            }
            mon.dragged_foe_id = character_id();

        }
    }
}

} // namespace

void monster::move()
{
    namespace profile = monster_motion_profile;
    profile::scope timing( ccb::internal::monmove_split::active_profile( *this ),
                           profile::stage::move_setup );
    if( ccb::domains::creatures::is_weather_frozen( *this ) ||
        ccb::domains::creatures::is_weather_dormant( *this ) ) {
        moves = 0;
        return;
    }
    map &here = target_map( *this );
    add_msg_debug( debugmode::DF_MONMOVE, "Monster %s starting monmove::move, remaining moves %d",
                   name(), moves );
    if( wandf > 0 ) {
        wandf--;
    }
    if( is_hallucination() && ccb::sim::random::chance( here.world(),  25 ) ) {
        die( &here, nullptr );
        return;
    }
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->player();
    const tripoint_abs_ms drag_to = pos_abs();
    const bool pacified = has_effect( effect_pacified );

    run_monster_turn_specials( *this, special_attacks, pacified, timing );

    timing.next( profile::stage::move_effects );
    Character *dragged_foe = find_dragged_foe( *this );
    nursebot_operate( *this, dragged_foe );
    gravity_check();
    if( is_dead() || ccb::domains::creatures::die_if_drowning( *this,  pos_bub(), 10 ) || moves < 0 ) {
        return;
    }

    ccb::sim::creatures::MonsterPerceptionSnapshot snap;
    snap.monster_uid = static_cast<std::uint64_t>( std::max<int64_t>( 0, uid().get_value() ) );
    snap.self_pos = { pos_abs().x(), pos_abs().y(), pos_abs().z() };
    snap.moves = moves;
    snap.dead = is_dead();
    snap.move_effects_ok = move_effects( false );
    snap.immobile_or_cannot_move = has_flag( mon_flag_IMMOBILE ) ||
                                   has_flag( mon_flag_RIDEABLE_MECH ) ||
                                   has_flag( json_flag_CANNOT_MOVE );
    snap.immobilized_effect = has_effect( effect_immobilization );
    snap.stunned = has_effect( effect_stunned ) || has_effect( effect_psi_stunned );

    auto gate = ccb::sim::creatures::plan_monster_turn_gate( snap );
    if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::wait_zero_moves ) {
        moves = 0;
        return;
    }
    if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::stumble_involuntary ) {
        ccb::domains::creatures::stumble_involuntary( *this );
        moves = 0;
        return;
    }

    if( friendly > 0 ) {
        --friendly;
    }
    if( check_monster_vehicle_move_gate( *this, here, snap ) ) {
        return;
    }

    timing.next( profile::stage::move_attitude );
    const monster_attitude current_attitude =
        resolve_monster_current_attitude( *this, player_character );
    bool moved_below = false;
    const bool seeking_shelter =
        ccb::domains::creatures::seek_weather_shelter_in_move( *this,  here,
                current_attitude == MATT_IGNORE, moved_below );
    if( moved_below ) {
        return;
    }
    populate_monster_idle_attitude_snapshot(
        *this, here, player_character, patrol_route, current_attitude, seeking_shelter, snap );
    gate = ccb::sim::creatures::plan_monster_turn_gate( snap );
    if( gate.directive == ccb::sim::creatures::MonsterPlanDirective::stumble_voluntary ) {
        moves = 0;
        ccb::domains::creatures::stumble_voluntary( *this );
        return;
    }

    creature_tracker &creatures = *rt->creatures();
    tripoint_bub_ms destination;
    bool pathed = false;
    const bool moved = resolve_monster_move_destination(
    *this, here, creatures, path, [this]() {
        return can_pathfind();
    }, [this]() {
        reset_pathfinding_cd();
    }, [this]() {
        increment_pathfinding_cd();
    }, destination, pathed, timing );

    timing.next( profile::stage::move_selection );
    update_monster_move_facing( *this, destination );
    execute_resolved_monster_move(
        *this, here, creatures, snap, destination, moved, pathed, pacified,
        drag_to, dragged_foe, path, player_character, timing );
}
