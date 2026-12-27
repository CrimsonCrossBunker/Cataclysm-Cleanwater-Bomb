#include "domains/movement/movement_system.h"

#include <cmath>
#include <string>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/game_internal.h"
#include "domains/systems/enums.h"
#include "domains/map/gates.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/creatures/monster_pet_ops.h"

namespace ccb::domains::movement
{
namespace
{

const efftype_id effect_bouldering( "bouldering" );
const efftype_id effect_cramped_space( "cramped_space" );
const efftype_id effect_dragging( "dragging" );
const efftype_id effect_grabbed( "grabbed" );
const efftype_id effect_no_sight( "no_sight" );
const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );

const field_type_str_id field_fd_last_known( "fd_last_known" );

void apply_npc_moved_effects( npc &who, map &here, const tripoint_bub_ms &p,
                              ccb::sim::WorldMutationLog *const log )
{
    ccb::domains::character::make_footstep_noise( who );
    const tripoint_bub_ms old_pos = who.pos_bub();
    const tripoint_abs_ms old_abs = here.get_abs( old_pos );
    if( who.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  old_pos );
    }
    who.setpos( here, p );
    if( old_pos.x() - p.x() < 0 ) {
        who.facing = FacingDirection::RIGHT;
    } else {
        who.facing = FacingDirection::LEFT;
    }
    if( who.is_mounted() && who.body_state().mounted_creature->pos_abs() != who.pos_abs() ) {
        who.body_state().mounted_creature->setpos( who.pos_abs() );
        who.body_state().mounted_creature->facing = who.facing;
        who.body_state().mounted_creature->process_triggers();
        ccb::domains::maps::creature_in_field( here,  *who.body_state().mounted_creature );
        ccb::domains::maps::creature_on_trap( here,  *who.body_state().mounted_creature );
    }
    if( here.has_flag( ter_furn_flag::TFLAG_UNSTABLE, who.pos_bub() ) &&
        !ccb::domains::maps::has_vehicle_floor( here,  who.pos_bub() ) ) {
        who.add_effect( effect_bouldering, 1_turns, true );
    } else if( who.has_effect( effect_bouldering ) ) {
        who.remove_effect( effect_bouldering );
    }
    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_SIGHT, who.pos_bub() ) ) {
        who.add_effect( effect_no_sight, 1_turns, true );
    } else if( who.has_effect( effect_no_sight ) ) {
        who.remove_effect( effect_no_sight );
    }
    if( who.rules.has_flag( ally_rule::close_doors ) && who.is_player_ally() &&
        !who.is_hallucination() ) {
        who.assign_activity( close_tile_activity_actor( old_pos ) );
    }
    if( who.rules.has_flag( ally_rule::lock_doors ) && who.is_player_ally() &&
        !who.is_hallucination() ) {
        doors::lock_door( here, who, old_pos );
    }
    if( here.veh_at( p ).standing_part() ) {
        ccb::domains::maps::board_vehicle( here,  p, &who );
    }
    ccb::domains::maps::creature_on_trap( here,  who );
    ccb::domains::maps::creature_in_field( here,  who );
    if( who.will_be_cramped_in_vehicle_tile( here, here.get_abs( p ) ) ) {
        if( !who.has_effect( effect_cramped_space ) ) {
            add_msg_if_player_sees( who, m_warning,
                                    string_format( _( "%s has to really cram their huge body to fit." ),
                                                   who.disp_name() ) );
        }
        who.add_effect( effect_cramped_space, 2_turns, true );
    }
    if( log != nullptr && old_abs != who.pos_abs() ) {
        detail::record_move_mutation( log, who, old_abs, who.pos_abs() );
    }
}

} // namespace

monster_door_probe MovementSystem::probe_monster_door( monster &mon, map &here,
        const tripoint_bub_ms &candidate ) const
{
    if( here.open_door( mon, candidate, !here.is_outside( mon.pos_bub() ), true ) ) {
        return monster_door_probe::opened;
    }
    if( doors::can_unlock_door( here, mon, candidate ) ) {
        doors::unlock_door( here, mon, candidate );
        return monster_door_probe::unlocked;
    }
    return monster_door_probe::none;
}

monster_movement_result MovementSystem::execute_monster_step( monster &mon, map &here,
        const tripoint_abs_ms &next_step, const tripoint_bub_ms &destination,
        const bool pacified, const bool can_open_doors, const tripoint_abs_ms &drag_to,
        Character *const dragged_foe,
        ccb::sim::WorldMutationLog *const log ) const
{
    const tripoint_abs_ms old_abs = mon.pos_abs();
    monster_movement_plan movement_plan( mon, here,
    { next_step, destination, pacified, can_open_doors } );
    const monster_movement_result result = movement_plan.commit( movement_plan.proposal(), here );
    if( result == monster_movement_result::stale ||
        result == monster_movement_result::cancelled ) {
        return result;
    }
    if( result == monster_movement_result::blocked ) {
        mon.mod_moves( -mon.get_speed() );
    }
    creature_tracker *const creatures = here.world() != nullptr ? here.world()->creatures() : nullptr;
    if( mon.has_effect( effect_dragging ) && dragged_foe != nullptr ) {
        if( !dragged_foe->has_effect( effect_grabbed ) ) {
            mon.remove_effect( effect_dragging );
        } else if( creatures != nullptr && drag_to != mon.pos_abs() &&
                   creatures->creature_at( drag_to ) == nullptr ) {
            dragged_foe->move_to( drag_to );
        }
    }
    if( log != nullptr && old_abs != mon.pos_abs() ) {
        const tripoint_abs_ms new_abs = mon.pos_abs();
        const protocol::entity_ref ref =
            protocol::entity_ref::from_monster( static_cast<std::uint64_t>( mon.uid().get_value() ) );
        log->entity_changed( ref );
        ccb::sim::DomainEvent ev;
        ev.kind = ccb::sim::DomainEventKind::entity_moved;
        ev.actor = ref;
        ev.from_pos = protocol::world_coord{ old_abs.x(), old_abs.y(), old_abs.z() };
        ev.to_pos = protocol::world_coord{ new_abs.x(), new_abs.y(), new_abs.z() };
        ev.tag = new_abs.to_string_writable();
        log->emit( std::move( ev ) );
    }
    return result;
}

bool MovementSystem::execute_npc_step( npc &who, map &here, const tripoint_bub_ms &p,
                                       const tripoint_bub_ms &dest_pos, const bool no_bashing,
                                       bool &out_aborted,
                                       ccb::sim::WorldMutationLog *const log ) const
{
    out_aborted = false;
    const tripoint_bub_ms pos = who.pos_bub();
    bool moved = false;
    Character *const player_character = who.world() != nullptr ? who.world()->primary_character() :
                                        ( here.world() != nullptr ? here.world()->primary_character() : nullptr );
    if( p.z() != pos.z() ) {
        if( who.is_mounted() ) {
            who.move_pause();
            out_aborted = true;
            return false;
        }
        who.mod_moves( -who.get_speed() );
        moved = true;
    } else if( player_character != nullptr && who.has_effect( effect_stumbled_into_invisible ) &&
               ccb::domains::maps::has_field_at( here,  p, field_fd_last_known ) &&
               !who.sees( here, *player_character ) &&
               who.attitude_to( *player_character ) == Creature::Attitude::HOSTILE ) {
        who.attack_air( p );
        who.move_pause();
    } else if( here.passable_through( p ) && !here.has_flag( ter_furn_flag::TFLAG_DOOR, p ) ) {
        const bool diag = trigdist && pos.x() != p.x() && pos.y() != p.y();
        if( who.is_mounted() ) {
            const double base_moves = ccb::domains::character::run_cost( who,
                                      ccb::domains::maps::combined_movecost( here,  pos, p ), diag, p ) *
                                      100.0 / ccb::domains::character::mount_speed( who );
            const double encumb_moves = who.get_weight() / 4800.0_gram;
            who.mod_moves( -static_cast<int>( std::ceil( base_moves + encumb_moves ) ) );
            if( who.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
                ccb::domains::creatures::use_mech_power( *who.body_state().mounted_creature,  1_kJ );
            }
        } else {
            who.mod_moves( -ccb::domains::character::run_cost( who,
                           ccb::domains::maps::combined_movecost( here,  pos, p ), diag, p ) );
        }
        moved = true;
    } else if( here.open_door( who, p, !here.is_outside( pos ), true ) ) {
        if( !who.is_hallucination() ) {
            here.open_door( who, p, !here.is_outside( pos ) );
            who.mod_moves( -who.get_speed() );
        } else {
            who.mod_moves( -who.get_speed() );
            moved = true;
        }
    } else if( doors::can_unlock_door( here, who, dest_pos ) ) {
        if( !who.is_hallucination() ) {
            if( !doors::unlock_door( here, who, dest_pos ) ) {
                who.path.clear();
                who.set_moves( 0 );
            }
        } else {
            who.mod_moves( -who.get_speed() );
            moved = true;
        }
    } else if( who.get_dex() > 1 && here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_CLIMBABLE, p ) ) {
        const int climb = who.get_dex();
        if( ccb::sim::random::chance( who.world(),  climb ) ) {
            who.add_msg_if_npc( m_neutral, _( "%1$s tries to climb the %2$s but slips." ), who.get_name(),
                                here.tername( p ) );
            who.mod_moves( -who.get_speed() * 4 );
        } else {
            who.add_msg_if_npc( m_neutral, _( "%1$s climbs over the %2$s." ), who.get_name(),
                                here.tername( p ) );
            who.mod_moves( ( -who.get_speed() * 5 ) - ( ccb::sim::random::range( who.world(),  0,
                           climb ) * 20 ) );
            moved = true;
        }
    } else if( !no_bashing && !who.smash_ability().empty() &&
               ccb::domains::maps::is_bashable( here,  p ) &&
               ccb::domains::maps::bash_rating( here,  who.smash_ability(), p ) > 0 &&
               !craft_reservation::bashing_would_break_reservation( here, who, p ) ) {
        who.mod_moves( -who.get_speed() * 0.8 );
        ccb::domains::maps::bash( here,  p, who.smash_ability() );
    } else {
        if( who.get_attitude() == NPCATT_MUG ||
            who.get_attitude() == NPCATT_KILL ||
            who.get_attitude() == NPCATT_WAIT_FOR_LEAVE ) {
            who.set_attitude( NPCATT_FLEE_TEMP );
        }
        who.set_moves( 0 );
    }

    if( moved ) {
        apply_npc_moved_effects( who, here, p, log );
    }
    return moved;
}

bool MovementSystem::try_displace_friendly_npc( Character &who, creature_tracker &creatures,
        map &here, const tripoint_bub_ms &stairs, std::string &out_crit_name,
        bool &out_player_displace ) const
{
    npc *guy = creatures.creature_at<npc>( stairs, true );
    if( guy == nullptr || guy == &who ) {
        return false;
    }
    out_crit_name = guy->get_name();
    const character_action_guard blocker_lifetime( *guy );
    const tripoint_bub_ms old_pos = guy->pos_bub( here );
    if( !guy->is_enemy() ) {
        guy->move_away_from( stairs, true );
        if( !blocker_lifetime ) {
            return true;
        }
        if( old_pos == guy->pos_bub( here ) ) {
            out_player_displace = true;
        } else {
            who.add_msg_if_player( _( "%s moves out of the way for you." ), guy->get_name() );
        }
    } else {
        out_player_displace = true;
    }
    return true;
}

} // namespace ccb::domains::movement
