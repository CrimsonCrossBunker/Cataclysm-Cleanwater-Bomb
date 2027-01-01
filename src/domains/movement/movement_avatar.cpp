#include "domains/movement/movement_system.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/game/action.h"
#include "domains/character/avatar_action.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/game/legacy_command_bridge.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/item_location.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

namespace ccb::domains::movement
{
namespace
{

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct AvatarStepProfiler {
    double slow_ms = slow_turn_threshold_ms();
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point stage_start;
    double pre_ms = 0.0;
    double walk_ms = 0.0;
    double autopeek_ms = 0.0;
    double tail_ms = 0.0;

    AvatarStepProfiler() {
        if( slow_ms > 0.0 ) {
            started = std::chrono::steady_clock::now();
            stage_start = started;
        }
    }
    void mark( double &slot ) {
        if( slow_ms > 0.0 ) {
            const auto now = std::chrono::steady_clock::now();
            slot += std::chrono::duration<double, std::milli>( now - stage_start ).count();
            stage_start = now;
        }
    }
    ~AvatarStepProfiler() {
        if( slow_ms <= 0.0 ) {
            return;
        }
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        if( total_ms < slow_ms ) {
            return;
        }
        if( pre_ms == 0.0 && walk_ms == 0.0 && autopeek_ms == 0.0 && tail_ms == 0.0 ) {
            pre_ms = total_ms;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow avatar_step_detail: total_ms=" << total_ms
                << " pre_ms=" << pre_ms
                << " walk_ms=" << walk_ms
                << " autopeek_ms=" << autopeek_ms
                << " tail_ms=" << tail_ms;
    }
};

const efftype_id effect_amigara( "amigara" );
const efftype_id effect_berserk( "berserk" );
const efftype_id effect_harnessed( "harnessed" );
const efftype_id effect_pet( "pet" );
const efftype_id effect_psi_stunned( "psi_stunned" );
const efftype_id effect_quadruped_full( "quadruped_full" );
const efftype_id effect_ridden( "ridden" );
const efftype_id effect_stunned( "stunned" );

const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
const flag_id json_flag_WATERWALKING( "WATERWALKING" );

const json_character_flag json_flag_ITEM_WATERPROOFING( "ITEM_WATERPROOFING" );

const furn_str_id furn_f_safe_c( "f_safe_c" );

const move_mode_id move_mode_prone( "prone" );

const ter_str_id ter_t_door_bar_locked( "t_door_bar_locked" );
const ter_str_id ter_t_door_locked( "t_door_locked" );
const ter_str_id ter_t_door_locked_alarm( "t_door_locked_alarm" );
const ter_str_id ter_t_door_locked_interior( "t_door_locked_interior" );
const ter_str_id ter_t_door_locked_peep( "t_door_locked_peep" );
const ter_str_id ter_t_fault( "t_fault" );

const trait_id trait_SHELL2( "SHELL2" );
const trait_id trait_SHELL3( "SHELL3" );

#define dbg(x) DebugLog((x),D_SDL) << __FILE__ << ":" << __LINE__ << ": "

bool prepare_avatar_step_dest( Character &you, map &m, creature_tracker &creatures,
                               const tripoint_rel_ms &d, const bool local_input,
                               tripoint_bub_ms &dest_loc, bool &via_ramp,
                               bool &out_handled_without_move )
{
    out_handled_without_move = false;
    const bool in_shell = you.has_active_mutation( trait_SHELL2 ) ||
                          you.has_active_mutation( trait_SHELL3 );
    ccb::sim::WorldRuntime *const wr = m.world() != nullptr ? m.world() : you.world();
    if( ( local_input && !( wr != nullptr &&
                            ccb::internal::game_split::check_safe_mode_allowed( *wr ) ) ) ||
        in_shell ) {
        if( in_shell ) {
            you.add_msg_if_player( m_warning,
                                   _( "You can't move while in your shell.  Deactivate it to go mobile." ) );
        }
        return false;
    }
    if( you.is_crouching() || you.is_prone() ||
        ( you.has_effect( effect_quadruped_full ) && you.is_running() ) ) {
        m.set_transparency_cache_dirty( you.posz() );
    }
    if( !ccb::domains::character::enough_working_legs( you ) && !you.is_prone() &&
        !( you.get_wielded_item() && you.get_wielded_item()->has_flag( flag_CRUTCHES ) ) ) {
        you.set_movement_mode( move_mode_prone );
        you.add_msg_if_player( m_bad,
                               _( "Your broken legs can't hold your weight and you fall down in pain." ) );
    }

    const tripoint_bub_ms you_pos = you.pos_bub( m );
    if( d.z() == 0 && ( you.has_effect( effect_stunned ) || you.has_effect( effect_psi_stunned ) ) ) {
        dest_loc = tripoint_bub_ms( ccb::sim::random::range( you.world(),  you_pos.x() - 1,
                                    you_pos.x() + 1 ),
                                    ccb::sim::random::range( you.world(),  you_pos.y() - 1, you_pos.y() + 1 ), you.posz() );
    } else {
        dest_loc = you_pos + d;
    }
    if( dest_loc == you.pos_bub() ) {
        out_handled_without_move = true;
        return true;
    }
    if( !m.inbounds( dest_loc ) ) {
        return false;
    }
    via_ramp = false;
    if( m.has_flag( ter_furn_flag::TFLAG_RAMP_UP, dest_loc ) ) {
        dest_loc.z() += 1;
        via_ramp = true;
    } else if( m.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, dest_loc ) ) {
        dest_loc.z() -= 1;
        via_ramp = true;
    }
    if( !m.inbounds( dest_loc ) ) {
        return false;
    }

    if( you.has_effect( effect_berserk ) ) {
        bool retreating = false;
        creatures.for_each_reachable( you, [&]( Creature * critter ) {
            if( retreating || critter == &you || !you.sees( m, *critter ) ||
                critter->attitude_to( you ) != Creature::Attitude::HOSTILE ) {
                return;
            }
            if( rl_dist( dest_loc, critter->pos_bub() ) > rl_dist( you_pos, critter->pos_bub() ) ) {
                retreating = true;
            }
        } );
        if( retreating ) {
            you.add_msg_if_player( m_info, _( "You are too enraged to retreat!" ) );
            return false;
        }
    }
    return true;
}

void update_avatar_facing_and_exertion( Character &you, const tripoint_bub_ms &you_pos,
                                        const tripoint_bub_ms &dest_loc )
{
    const bool is_riding = you.is_mounted();
    if( !is_riding ) {
        ccb::domains::character::set_activity_level( you,  you.enchantment_cache->modify_value(
                    enchant_vals::mod::MOVEMENT_EXERTION_MODIFIER,
                    you.current_movement_mode()->exertion_level() ) );
    } else if( ccb::domains::character::get_steed_type( you ) == steed_type::ANIMAL ) {
        ccb::domains::character::set_activity_level( you,  you.enchantment_cache->modify_value(
                    enchant_vals::mod::MOVEMENT_EXERTION_MODIFIER,
                    you.current_movement_mode()->exertion_level_animal_riding() ) );
    }
    const point_rel_ms new_d = dest_loc.xy() - you_pos.xy();
    if( !ccb::internal::game_split::is_tileset_isometric() ) {
        if( new_d.x() > 0 ) {
            you.facing = FacingDirection::RIGHT;
            if( is_riding ) {
                you.body_state().mounted_creature->facing = FacingDirection::RIGHT;
            }
        } else if( new_d.x() < 0 ) {
            you.facing = FacingDirection::LEFT;
            if( is_riding ) {
                you.body_state().mounted_creature->facing = FacingDirection::LEFT;
            }
        }
    } else {
        if( new_d.x() >= 0 && new_d.y() >= 0 ) {
            you.facing = FacingDirection::RIGHT;
            if( is_riding ) {
                you.body_state().mounted_creature->facing = FacingDirection::RIGHT;
            }
        }
        if( new_d.y() <= 0 && new_d.x() <= 0 ) {
            you.facing = FacingDirection::LEFT;
            if( is_riding ) {
                you.body_state().mounted_creature->facing = FacingDirection::LEFT;
            }
        }
    }
}

bool check_amigara_constraint( Character &you, const map &m, const tripoint_bub_ms &dest_loc )
{
    if( !you.has_effect( effect_amigara ) ) {
        return true;
    }
    int curdist = INT_MAX;
    int newdist = INT_MAX;
    const tripoint_bub_ms minp{ 0, 0, you.posz() };
    const tripoint_bub_ms maxp{ MAPSIZE_X, MAPSIZE_Y, you.posz() };
    for( const tripoint_bub_ms &pt : m.points_in_rectangle( minp, maxp ) ) {
        if( m.ter( pt ) == ter_t_fault ) {
            curdist = std::min( curdist, rl_dist( pt, you.pos_bub() ) );
            newdist = std::min( newdist, rl_dist( pt, dest_loc ) );
        }
    }
    if( newdist > curdist ) {
        you.add_msg_if_player( m_info, _( "You cannot pull yourself away from the faultline…" ) );
        return false;
    }
    return true;
}

bool can_share_subtile_tile_with_npc(
    const Character &you, const map &m, const tripoint_bub_ms &you_pos,
    const tripoint_bub_ms &dest_loc, const npc &np,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const subtile_plan )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;

    if( np.is_enemy() ) {
        return false;
    }
    std::optional<subtile_step_plan> local_plan;
    const subtile_step_plan *plan_ptr = subtile_plan;
    if( plan_ptr == nullptr && you_pos.z() == dest_loc.z() ) {
        const optional_vpart_position vp_dst = m.veh_at( dest_loc );
        const optional_vpart_position vp_src = m.veh_at( you_pos );
        if( ( vp_dst && vp_dst->vehicle().is_subtile() ) ||
            ( vp_src && vp_src->vehicle().is_subtile() ) ) {
            step_actor_ctx ctx;
            ctx.ch = &you;
            ctx.allow_interior_slide = true;
            ctx.allow_threshold_step = true;
            ctx.assume_inside_if_on_boardable = false;
            local_plan = evaluate_vehicle_step( m, you_pos, dest_loc, ctx );
            plan_ptr = &*local_plan;
        }
    }
    if( plan_ptr == nullptr || plan_ptr->verdict != step_verdict::clear ||
        plan_ptr->target_vehicle == nullptr || plan_ptr->target_part_idx < 0 ||
        plan_ptr->target_part_idx >= plan_ptr->target_vehicle->part_count() ) {
        return false;
    }
    const vehicle &tveh = *plan_ptr->target_vehicle;
    const int npc_part = tveh.find_passenger_part( np );
    return npc_part >= 0 && npc_part != plan_ptr->target_part_idx &&
           tveh.get_passenger( plan_ptr->target_part_idx ) == nullptr;
}

bool handle_avatar_creature_collision( Character &you, map &m, creature_tracker &creatures,
                                       const tripoint_bub_ms &dest_loc, const bool local_input,
                                       bool &out_stop_here,
                                       const ccb::domains::vehicles::subtile::subtile_step_plan *const subtile_plan = nullptr )
{
    out_stop_here = false;
    const tripoint_bub_ms you_pos = you.pos_bub( m );
    if( monster *const mon_ptr = creatures.creature_at<monster>( dest_loc, true ) ) {
        if( ccb::domains::vehicles::subtile::has_subtile_melee_barrier(
                m, you_pos, dest_loc, &you, nullptr ) ) {
            return true;
        }
        monster &critter = *mon_ptr;
        if( critter.is_underwater() && m.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, dest_loc ) ) {
            // Walk over submerged creature below bridge/walkway.
        } else if( critter.friendly == 0 && !critter.has_effect( effect_pet ) ) {
            out_stop_here = true;
            if( you.is_auto_moving() ) {
                you.add_msg_if_player( m_warning, _( "Monster in the way.  Auto move canceled." ) );
                you.add_msg_if_player( m_info, _( "Move into the monster to attack." ) );
                ccb::domains::character::abort_automove( you );
                return false;
            }
            if( !local_input ) {
                return false;
            }
            if( m.world() != nullptr && m.world()->mp_hooks() != nullptr &&
                m.world()->mp_hooks()->is_client_mode( *m.world() ) ) {
                if( avatar_action::confirm_non_hostile_melee_attack( you, critter ) ) {
                    m.world()->mp_hooks()->client_request_melee(
                        *m.world(), ccb::protocol::world_coord{ dest_loc.x(), dest_loc.y(), dest_loc.z() },
                        ccb::protocol::MeleeActionKind::strike );
                }
                return false;
            }
            if( !ccb::domains::character::try_break_relax_gas( you,
                    _( "Your willpower asserts itself, and so do you!" ),
                    _( "You're too pacified to strike anything…" ) ) ) {
                return false;
            }
            if( !avatar_action::confirm_non_hostile_melee_attack( you, critter ) ) {
                return false;
            }
            const int hp_before = critter.get_hp();
            if( !you.melee_attack( critter, true ) ) {
                return false;
            }
            const int dam_dealt = std::max( 0, hp_before - critter.get_hp() );
            if( critter.is_hallucination() ) {
                critter.die( &m, &you );
            }
            ccb::internal::game_split::draw_hit_mon(
                dest_loc, critter, critter.is_dead(), dam_dealt, &you );
            return false;
        } else if( critter.has_flag( mon_flag_IMMOBILE ) || critter.has_effect( effect_harnessed ) ||
                   critter.has_effect( effect_ridden ) || critter.has_flag( json_flag_CANNOT_MOVE ) ) {
            out_stop_here = true;
            you.add_msg_if_player( m_info, _( "You can't displace your %s." ), critter.name() );
            return false;
        }
    }
    if( npc *const np_ = creatures.creature_at<npc>( dest_loc ) ) {
        if( ccb::domains::vehicles::subtile::has_subtile_melee_barrier(
                m, you_pos, dest_loc, &you, np_ ) ||
            can_share_subtile_tile_with_npc( you, m, you_pos, dest_loc, *np_, subtile_plan ) ) {
            return true;
        }
        out_stop_here = true;
        npc &np = *np_;
        if( you.is_auto_moving() ) {
            you.add_msg_if_player( _( "NPC in the way, Auto move canceled." ) );
            you.add_msg_if_player( m_info, _( "Move into the NPC to interact or attack." ) );
            ccb::domains::character::abort_automove( you );
            return false;
        }
        if( !local_input ) {
            return false;
        }
        if( !np.is_enemy() ) {
            ccb::internal::game_split::open_npc_menu( np );
            return false;
        }
        if( m.world() != nullptr && m.world()->mp_hooks() != nullptr &&
            m.world()->mp_hooks()->is_client_mode( *m.world() ) ) {
            m.world()->mp_hooks()->client_request_melee(
                *m.world(), ccb::protocol::world_coord{ dest_loc.x(), dest_loc.y(), dest_loc.z() },
                ccb::protocol::MeleeActionKind::strike );
            return false;
        }
        if( !you.melee_attack( np, true ) ) {
            return false;
        }
        np.make_angry();
        return false;
    }
    return true;
}

bool try_avatar_vehicle_or_water_step( Character &you, map &m, map &here,
                                       const tripoint_bub_ms &dest_loc,
                                       const walk_move_choices *const choices,
                                       const bool local_input, const tripoint_abs_ms &origin,
                                       const std::function<bool()> &at_origin,
                                       const character_action_guard &lifetime,
                                       ccb::sim::WorldMutationLog *const log,
                                       bool &out_handled, bool &out_result )
{
    out_handled = false;
    out_result = false;
    const optional_vpart_position vp0 = m.veh_at( you.pos_bub() );
    vehicle *const veh0 = veh_pointer_or_null( vp0 );
    const optional_vpart_position vp1 = m.veh_at( dest_loc );
    vehicle *const veh1 = veh_pointer_or_null( vp1 );
    if( veh0 != nullptr && std::abs( veh0->velocity ) > 100 ) {
        out_handled = true;
        if( veh1 == nullptr ) {
            bool dismount_ok = false;
            if( choices ) {
                dismount_ok = choices->allow_dismount && choices->confirms( m.get_abs( dest_loc ) );
            } else if( local_input ) {
                const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                            you.world(),
                            ccb::protocol::ChoiceSpec::confirm(
                                "move::dismount", _( "Dive from moving vehicle?" ) ) );
                dismount_ok = ans != nullptr && ans->confirmed && !ans->cancelled;
            }
            if( dismount_ok && at_origin() ) {
                ccb::internal::game_split::moving_vehicle_dismount( you, dest_loc );
            }
            return true;
        }
        if( veh1 != veh0 ) {
            you.add_msg_if_player( m_info, _( "There is another vehicle in the way." ) );
            return true;
        }
        if( !vp1.standing_part() ) {
            you.add_msg_if_player( m_info, _( "That part of the vehicle is currently unsafe." ) );
            return true;
        }
        out_handled = false;
    }

    if( you.is_mounted() && !ccb::domains::character::check_mount_will_move( you,  dest_loc ) ) {
        if( you.is_auto_moving() ) {
            ccb::domains::character::abort_automove( you );
        }
        you.mod_moves( -you.get_speed() * 0.2 );
        out_handled = true;
        return true;
    }

    const bool to_swimmable = m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, dest_loc ) &&
                              !m.has_flag_furn( "BRIDGE", dest_loc );
    const bool to_deep_water = m.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, dest_loc ) &&
                               !m.has_flag_furn( "BRIDGE", dest_loc );
    if( to_swimmable && to_deep_water && veh1 == nullptr && !you.has_flag( json_flag_WATERWALKING ) ) {
        out_handled = true;
        if( you.is_mounted() ) {
            auto *mon = you.body_state().mounted_creature.get();
            if( !mon->swims() || mon->get_size() < you.get_size() + 2 ) {
                you.add_msg_if_player( m_warning, _( "The %s cannot swim while it is carrying you!" ),
                                       mon->get_name() );
                return true;
            }
        }
        const bool from_swimmable = m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, you.pos_bub() );
        const bool from_deep_water = m.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, you.pos_bub() );
        const bool from_boat = veh0 != nullptr;
        const bool can_swim = ( from_swimmable && from_deep_water && !from_boat ) ||
                              ( choices ? choices->allow_swimming && choices->confirms( m.get_abs( dest_loc ) )
                                : local_input && confirm_water_affect_items_for( you ) );
        if( can_swim ) {
            if( !at_origin() ) {
                return true;
            }
            if( ( !from_deep_water || from_boat ) && ccb::domains::character::swim_speed( you ) < 500 ) {
                you.add_msg_if_player( _( "You start swimming." ) );
                you.add_msg_if_player( m_info, _( "%s to dive underwater." ), press_x( ACTION_MOVE_DOWN ) );
            }
            avatar_action::swim( here, you, dest_loc, choices );
            detail::record_move_mutation( log, you, origin, you.pos_abs() );
        }
        if( lifetime && you.pos_abs() != origin ) {
            ccb::internal::game_split::on_move_effects( you );
        }
        out_result = true;
        return true;
    }
    return false;
}

bool handle_avatar_autopeek( const MovementSystem &sys, Character &you, map &here,
                             const tripoint_bub_ms &dest_loc, const tripoint_abs_ms &old_abs_pos,
                             const tripoint_abs_ms &abs_dest_loc, const bool via_ramp,
                             const bool local_input, ccb::sim::WorldMutationLog *const log )
{
    if( !local_input || you.is_running() || you.pos_abs() != abs_dest_loc ) {
        return true;
    }
    const ccb::internal::game_split::autopeek_outcome outcome =
        ccb::internal::game_split::evaluate_avatar_autopeek( you, here, dest_loc, old_abs_pos );
    if( outcome == ccb::internal::game_split::autopeek_outcome::continue_move ) {
        return true;
    }
    if( outcome == ccb::internal::game_split::autopeek_outcome::revert_move ) {
        sys.execute_walk( you, here.get_bub( old_abs_pos ), via_ramp, false, nullptr, log );
    }
    return false;
}

bool try_avatar_door_or_bump( Character &you, map &m, const tripoint_bub_ms &dest_loc,
                              const walk_move_choices *const choices, const bool local_input,
                              const std::function<bool()> &at_origin,
                              const std::string &door_name )
{
    const optional_vpart_position door_vp = m.veh_at( dest_loc );
    const optional_vpart_position current_vp = m.veh_at( you.pos_bub( m ) );
    if( door_vp ) {
        vehicle &door_vehicle = door_vp->vehicle();
        const bool outside = !current_vp || &current_vp->vehicle() != &door_vehicle ||
                             ( current_vp->vehicle().is_subtile() &&
                               current_vp->vehicle().find_passenger_part( you ) < 0 );
        const int door = ccb::domains::vehicles::interaction::next_part_to_open(
                             door_vehicle, door_vp->part_index(), outside, false );
        if( door >= 0 && !door_vehicle.part( door ).open ) {
            if( choices && door_vehicle.has_owner() && !door_vehicle.is_owned_by( you ) &&
                !choices->permits_theft( door_vehicle ) ) {
                return false;
            }
            const int64_t door_vehicle_id = door_vehicle.uid().get_value();
            if( !door_vehicle.handle_potential_theft( you, false, local_input ) || !at_origin() ) {
                return false;
            }
            const optional_vpart_position refreshed = m.veh_at( dest_loc );
            if( !refreshed || refreshed->vehicle().uid().get_value() != door_vehicle_id ) {
                return false;
            }
            const int current_door =
                ccb::domains::vehicles::interaction::next_part_to_open(
                    refreshed->vehicle(), refreshed->part_index(), outside, false );
            if( current_door < 0 ) {
                return false;
            }
            const std::string vehicle_name = refreshed->vehicle().name;
            const std::string part_name = refreshed->vehicle().part( current_door ).name();
            if( outside ) {
                ccb::domains::vehicles::interaction::open_all_at( refreshed->vehicle(),  m, current_door );
            } else {
                ccb::domains::vehicles::interaction::open( refreshed->vehicle(),  m, current_door );
            }
            if( !at_origin() ) {
                return false;
            }
            you.add_msg_if_player( _( "You open the %1$s's %2$s." ), vehicle_name, part_name );
            you.mod_moves( -you.get_speed() );
            if( you.is_auto_moving() ) {
                ccb::domains::character::defer_move( you,  dest_loc );
            }
            return true;
        }
    }

    if( m.furn( dest_loc ) != furn_f_safe_c &&
        m.open_door( you, dest_loc, !m.is_outside( you.pos_bub() ) ) ) {
        if( !at_origin() ) {
            return false;
        }
        you.mod_moves( -you.get_speed() );
        you.add_msg_if_player( _( "You open the %s." ), door_name );
        if( you.is_auto_moving() ) {
            ccb::domains::character::defer_move( you,  dest_loc );
        }
        return true;
    }

    const bool waste_moves = you.is_blind() || you.has_effect( effect_stunned );
    if( waste_moves || dest_loc.z() != you.posz() ) {
        you.add_msg_if_player( _( "You bump into the %s!" ), ccb::domains::maps::obstacle_name( m,
                               dest_loc ) );
        if( waste_moves ) {
            you.mod_moves( -you.get_speed() );
        }
    } else if( const ter_id &t = m.ter( dest_loc ); t == ter_t_door_bar_locked ) {
        you.add_msg_if_player( _( "You rattle the bars but the door is locked!" ) );
    } else {
        const std::unordered_set<ter_str_id> locked_doors = {
            ter_t_door_locked, ter_t_door_locked_peep,
            ter_t_door_locked_alarm, ter_t_door_locked_interior
        };
        if( locked_doors.find( t.id() ) != locked_doors.end() ) {
            you.add_msg_if_player( _( "That door is locked!" ) );
        }
    }
    return false;
}

bool try_auto_mine_step( Character &you, map &m, const tripoint_bub_ms &dest_loc,
                         const bool local_input, const std::function<bool()> &at_origin )
{
    auto *const opts = you.world() != nullptr ? you.world()->options() : nullptr;
    if( !local_input || !ccb::internal::game_split::has_no_seen_monsters( *m.world() ) ||
        !options_manager::get_option<bool>( opts, "AUTO_FEATURES" ) ||
        !options_manager::get_option<bool>( opts, "AUTO_MINING" ) ) {
        return false;
    }
    const std::string method = automatic_mining_method( you, m, m.get_abs( dest_loc ) );
    if( method.empty() ) {
        return false;
    }
    const tripoint_abs_ms abs_dest = m.get_abs( dest_loc );
    if( m.world() != nullptr && m.world()->mp_hooks() != nullptr &&
        m.world()->mp_hooks()->client_auto_mine(
            *m.world(), ccb::protocol::world_coord{ abs_dest.x(), abs_dest.y(), abs_dest.z() } ) ) {
        return true;
    }
    you.invoke_item( &*you.get_wielded_item(), method, dest_loc );
    if( at_origin() && you.mind().activity ) {
        ccb::domains::character::defer_move( you, dest_loc );
    }
    return true;
}

bool try_avatar_open_step_door( Character &you, map &m, const tripoint_bub_ms &dest_loc,
                                const std::function<bool()> &at_origin,
                                const std::string &door_name, bool &out_result )
{
    const optional_vpart_position vp0 = m.veh_at( you.pos_bub() );
    vehicle *const veh0 = veh_pointer_or_null( vp0 );
    const optional_vpart_position vp1 = m.veh_at( dest_loc );
    vehicle *const veh1 = veh_pointer_or_null( vp1 );
    const bool outside_vehicle = veh0 == nullptr || veh0 != veh1 ||
                                 ( veh0->is_subtile() && veh0->find_passenger_part( you ) < 0 );
    bool veh_closed_door = false;
    if( veh1 != nullptr ) {
        const int dpart = ccb::domains::vehicles::interaction::next_part_to_open(
                              *veh1, vp1->part_index(), outside_vehicle, false );
        veh_closed_door = dpart >= 0 && !veh1->part( dpart ).open;
    }
    if( m.passable_ter_furn( dest_loc ) && ccb::domains::character::is_walking( you ) &&
        !veh_closed_door && m.open_door( you, dest_loc, !m.is_outside( you.pos_bub() ) ) ) {
        if( !at_origin() ) {
            out_result = false;
            return true;
        }
        you.mod_moves( -you.get_speed() );
        you.add_msg_if_player( _( "You open the %s." ), door_name );
        if( you.is_auto_moving() ) {
            ccb::domains::character::defer_move( you, dest_loc );
        }
        out_result = true;
        return true;
    }
    return false;
}

bool run_phasing_or_bump_tail( Character &you, map &m, const tripoint_bub_ms &dest_loc,
                               const walk_move_choices *const choices, const bool local_input,
                               const std::function<bool()> &at_origin,
                               const tripoint_abs_ms &old_abs_pos, const bool via_ramp,
                               const std::string &door_name, ccb::sim::WorldMutationLog *const log )
{
    if( !at_origin() ) {
        return false;
    }
    if( ccb::internal::game_split::phasing_move_enchant(
            you, dest_loc, you.calculate_by_enchantment( 0, enchant_vals::mod::PHASE_DISTANCE ) ) ) {
        detail::record_move_mutation( log, you, old_abs_pos, you.pos_abs() );
        return true;
    }
    if( !at_origin() ) {
        return false;
    }
    if( ccb::internal::game_split::phasing_move( you, dest_loc, via_ramp ) ) {
        detail::record_move_mutation( log, you, old_abs_pos, you.pos_abs() );
        return true;
    }
    if( !at_origin() ) {
        return false;
    }
    return try_avatar_door_or_bump( you, m, dest_loc, choices, local_input, at_origin, door_name );
}

} // namespace

bool confirm_water_affect_items_for( Character &you )
{
    if( you.has_effect( effect_stunned ) || you.has_effect( effect_psi_stunned ) ) {
        return true;
    }
    std::vector<std::string> dissolved;
    std::vector<std::string> destroyed;
    std::vector<std::string> wet;
    for( item_location &loc : you.all_items_loc() ) {
        if( you.has_flag( json_flag_ITEM_WATERPROOFING ) ) {
            break;
        }
        if( loc->has_flag( flag_WATER_DISSOLVE ) && !loc.protected_from_liquids() ) {
            dissolved.push_back( loc->display_name() );
        } else if( loc->has_flag( flag_WATER_BREAK ) && !loc->is_broken() &&
                   !loc.protected_from_liquids() ) {
            destroyed.push_back( loc->display_name() );
        } else if( loc->has_flag( flag_WATER_BREAK_ACTIVE ) && !loc->is_broken() &&
                   !loc.protected_from_liquids() ) {
            wet.push_back( loc->display_name() );
        }
    }
    std::string prompt;
    if( dissolved.empty() && destroyed.empty() && wet.empty() ) {
        prompt = _( "Dive into the water?" );
    } else {
        prompt = _( "Entering the water will affect carried items.  Dive into the water anyway?" );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                you.world(),
                ccb::protocol::ChoiceSpec::confirm( "move::water_affect_items", std::move( prompt ) ) );
    if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
        if( ans != nullptr ) {
            you.add_msg_if_player( _( "You back away from the water." ) );
        }
        return false;
    }
    return true;
}

static bool resolve_avatar_subtile_and_door_precheck(
    Character &you, map &m, creature_tracker &creatures, const tripoint_bub_ms &dest_loc,
    const walk_move_choices *const choices, const bool local_input, const tripoint_abs_ms &origin,
    const std::function<bool()> &at_origin, const character_action_guard &lifetime,
    ccb::sim::WorldMutationLog *const log,
    const std::optional<ccb::domains::vehicles::subtile::subtile_step_plan> &subtile_plan,
    tripoint_bub_ms &effective_dest, bool &is_same_tile_slide, bool &has_clear_subtile,
    std::string &door_name, bool &out_result )
{
    has_clear_subtile =
        subtile_plan.has_value() &&
        subtile_plan->verdict == ccb::domains::vehicles::subtile::step_verdict::clear;
    is_same_tile_slide = has_clear_subtile && subtile_plan->is_same_tile_slide;
    effective_dest = has_clear_subtile
                     ? ( subtile_plan->is_threshold_step ? subtile_plan->landing_tile
                         : ( is_same_tile_slide ? you.pos_bub( m ) : dest_loc ) )
                     : dest_loc;
    if( has_clear_subtile && subtile_plan->is_threshold_step && effective_dest != dest_loc ) {
        bool threshold_stop = false;
        if( !m.inbounds( effective_dest ) ||
            !handle_avatar_creature_collision(
                you, m, creatures, effective_dest, local_input, threshold_stop,
                &*subtile_plan ) ||
            threshold_stop ) {
            out_result = false;
            return true;
        }
    }
    if( !is_same_tile_slide ) {
        bool vw_handled = false;
        bool vw_result = false;
        if( try_avatar_vehicle_or_water_step(
                you, m, m, effective_dest, choices, local_input, origin,
                at_origin, lifetime, log, vw_handled, vw_result ) &&
            vw_handled ) {
            out_result = vw_result;
            return true;
        }
    }
    door_name = ccb::domains::maps::obstacle_name( m, effective_dest );
    if( !is_same_tile_slide && !has_clear_subtile ) {
        bool step_door_result = false;
        if( try_avatar_open_step_door(
                you, m, effective_dest, at_origin, door_name, step_door_result ) ) {
            out_result = step_door_result;
            return true;
        }
    }
    return false;
}

protocol::CommandResult MovementSystem::execute( const protocol::WorldCommand &cmd,
        Character &actor, map &here, ccb::sim::WorldMutationLog *const log ) const
{
    const auto *walk = std::get_if<protocol::WalkMoveCmd>( &cmd.payload );
    if( walk == nullptr ) {
        return protocol::CommandResult::rejected( "unsupported_movement_command" );
    }
    if( cmd.actor.is_valid() &&
        cmd.actor.entity != protocol::entity_ref::from_character( actor.getID().get_value() ) ) {
        return protocol::CommandResult::rejected( "actor_mismatch" );
    }
    const walk_move_choices choices = ccb::domains::game::from_walk_move_cmd( *walk );
    const tripoint_abs_ms before = actor.pos_abs();
    const bool ok = execute_avatar_step( actor, here,
                                         tripoint_rel_ms( walk->dx, walk->dy, walk->dz ),
                                         &choices, log );
    if( !ok && actor.pos_abs() == before ) {
        return protocol::CommandResult::rejected( "movement_blocked" );
    }
    return protocol::CommandResult::applied( 0 );
}

bool MovementSystem::execute_avatar_step( Character &you, map &m, const tripoint_rel_ms &d,
        const walk_move_choices *const choices, ccb::sim::WorldMutationLog *const log ) const
{
    AvatarStepProfiler prof;
    const character_action_guard lifetime( you );
    if( !lifetime || ( choices && ( d.z() != 0 || std::abs( d.x() ) > 1 ||
                                    std::abs( d.y() ) > 1 || d == tripoint_rel_ms::zero ) ) ) {
        return false;
    }
    const bool local_input = !choices && you.world() != nullptr &&
                             you.world()->primary_avatar() == &you;
    const tripoint_abs_ms origin = you.pos_abs();
    const uint64_t route_generation = ccb::domains::character::destination_generation( you );
    const auto movement_context = m.get_context_reference();
    const auto mount = you.body_state().mounted_creature;
    const auto at_origin = [&]() {
        return lifetime && movement_context && you.pos_abs() == origin &&
               you.body_state().mounted_creature == mount &&
               ccb::domains::character::destination_generation( you ) == route_generation;
    };
    if( m.world() == nullptr || m.world()->creatures() == nullptr ) {
        return false;
    }
    creature_tracker &creatures = *m.world()->creatures();

    tripoint_bub_ms dest_loc;
    bool via_ramp = false;
    bool handled = false;
    if( !prepare_avatar_step_dest( you, m, creatures, d, local_input, dest_loc, via_ramp, handled ) ) {
        return false;
    }
    if( handled ) {
        return true;
    }
    if( try_auto_mine_step( you, m, dest_loc, local_input, at_origin ) ) {
        return true;
    }

    const tripoint_bub_ms you_pos = you.pos_bub( m );
    update_avatar_facing_and_exertion( you, you_pos, dest_loc );
    if( !check_amigara_constraint( you, m, dest_loc ) ) {
        return false;
    }
    dbg( D_PEDANTIC_INFO ) << "game:plmove: From (" <<
                           you_pos.x() << "," << you_pos.y() << "," << you_pos.z() << ") to (" <<
                           dest_loc.x() << "," << dest_loc.y() << "," << dest_loc.z() << ")";
    if( ( local_input && you.world() != nullptr &&
          ccb::domains::game::disable_robot( *you.world(), dest_loc ) ) || !at_origin() ) {
        return false;
    }

    const Creature *const target_critter = creatures.creature_at( dest_loc );
    const bool attacking = target_critter != nullptr &&
                           !ccb::domains::vehicles::subtile::has_subtile_melee_barrier(
                               m, you_pos, dest_loc, &you, target_critter->as_character() );
    if( !you.move_effects( attacking ) ) {
        if( lifetime ) {
            you.set_moves( 0 );
        }
        return false;
    }
    bool stop_collision = false;
    if( !at_origin() ||
        !handle_avatar_creature_collision(
            you, m, creatures, dest_loc, local_input, stop_collision ) ||
        stop_collision ) {
        return false;
    }
    if( you.has_flag( json_flag_CANNOT_MOVE ) ) {
        you.add_msg_if_player( m_bad, _( "You cannot move!" ) );
        return false;
    }

    bool subtile_result = false;
    std::optional<ccb::domains::vehicles::subtile::subtile_step_plan> subtile_plan;
    if( avatar_action::handle_subtile_vehicle_step( you, m, you.pos_bub( m ), dest_loc,
            choices, local_input, at_origin, subtile_result, &subtile_plan ) ) {
        return subtile_result;
    }
    tripoint_bub_ms effective_dest = dest_loc;
    bool is_same_tile_slide = false;
    bool has_clear_subtile = false;
    std::string door_name;
    bool precheck_result = false;
    if( resolve_avatar_subtile_and_door_precheck(
            you, m, creatures, dest_loc, choices, local_input, origin, at_origin, lifetime, log,
            subtile_plan, effective_dest, is_same_tile_slide, has_clear_subtile, door_name,
            precheck_result ) ) {
        return precheck_result;
    }

    const tripoint_abs_ms old_abs_pos = you.pos_abs();
    const tripoint_abs_ms abs_dest_loc = m.get_abs( effective_dest );
    prof.mark( prof.pre_ms );
    if( execute_walk( you, effective_dest, via_ramp, false, choices, log, false,
                      has_clear_subtile ? &*subtile_plan : nullptr ) ) {
        prof.mark( prof.walk_ms );
        if( !lifetime ) {
            return false;
        }
        const bool peek_ok = is_same_tile_slide || handle_avatar_autopeek(
                                 *this, you, m, effective_dest, old_abs_pos, abs_dest_loc,
                                 via_ramp, local_input, log );
        prof.mark( prof.autopeek_ms );
        return peek_ok;
    }
    prof.mark( prof.walk_ms );
    const bool tail_ok = run_phasing_or_bump_tail(
                             you, m, dest_loc, choices, local_input, at_origin,
                             old_abs_pos, via_ramp, door_name, log );
    prof.mark( prof.tail_ms );
    return tail_ok;
}

} // namespace ccb::domains::movement
