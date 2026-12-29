#include "domains/movement/movement_walk_subtile.h"

#include <algorithm>
#include <array>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/game/game_internal.h"
#include "domains/map/map.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/npc/npc.h"
#include "domains/systems/enums.h"
#include "domains/systems/options.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::movement::detail
{

bool is_clear_subtile_plan( const ccb::domains::vehicles::subtile::subtile_step_plan *const plan )
{
    if( plan == nullptr ||
        plan->verdict != ccb::domains::vehicles::subtile::step_verdict::clear ) {
        return false;
    }
    return plan->is_same_tile_slide || plan->is_threshold_step ||
           plan->is_vehicle_entry || plan->is_vehicle_exit ||
           plan->target_part_idx >= 0;
}

const ccb::domains::vehicles::subtile::subtile_step_plan *resolve_active_subtile_walk_plan(
    const Character &who, const map &here, const tripoint_bub_ms &pos,
    const tripoint_bub_ms &dest_loc, const bool furniture_move,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const provided_plan,
    std::optional<ccb::domains::vehicles::subtile::subtile_step_plan> &fallback_plan )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;

    if( provided_plan != nullptr || furniture_move || pos.z() != dest_loc.z() ||
        !here.inbounds( dest_loc ) ) {
        return provided_plan;
    }
    const optional_vpart_position vp_from = here.veh_at( pos );
    const optional_vpart_position vp_to = here.veh_at( dest_loc );
    if( !( ( vp_from && vp_from->vehicle().is_subtile() ) ||
           ( vp_to && vp_to->vehicle().is_subtile() ) ||
           who.body_state().in_vehicle ||
           ccb::domains::vehicles::subtile::has_nearby_subtile_boundary(
               here, pos, dest_loc ) ) ) {
        return nullptr;
    }
    step_actor_ctx ctx;
    ctx.ch = &who;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = false;
    fallback_plan = evaluate_vehicle_step( here, pos, dest_loc, ctx );
    if( fallback_plan->verdict != step_verdict::clear ||
        is_clear_subtile_plan( &*fallback_plan ) ) {
        return &*fallback_plan;
    }
    return nullptr;
}

bool can_share_subtile_vehicle_tile(
    map &here, const Character &who, const Character &occupant,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const plan )
{
    if( !is_clear_subtile_plan( plan ) || plan->target_vehicle == nullptr ||
        plan->target_part_idx < 0 ||
        who.attitude_to( occupant ) == Creature::Attitude::HOSTILE ) {
        return false;
    }
    const vehicle *const tveh = vehicle::find_vehicle_by_uid(
                                    here, plan->target_vehicle->uid().get_value() );
    if( tveh == nullptr || !tveh->is_subtile() ||
        plan->target_part_idx >= tveh->part_count() ) {
        return false;
    }
    const int occ_part = tveh->find_passenger_part( occupant );
    if( occ_part < 0 || occ_part == plan->target_part_idx ) {
        return false;
    }
    const Character *const seat_occ = tveh->get_passenger( plan->target_part_idx );
    return seat_occ == nullptr || seat_occ == &who;
}

bool check_subtile_seat_unoccupied(
    Character &who, map &here, const walk_move_choices *const choices,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const plan )
{
    if( !is_clear_subtile_plan( plan ) || plan->target_vehicle == nullptr ||
        plan->target_part_idx < 0 ) {
        return true;
    }
    vehicle *const tveh = vehicle::find_vehicle_by_uid(
                              here, plan->target_vehicle->uid().get_value() );
    if( tveh == nullptr || plan->target_part_idx >= tveh->part_count() ) {
        return true;
    }
    Character *const seat_occ = tveh->get_passenger( plan->target_part_idx );
    if( seat_occ == nullptr || seat_occ == &who ) {
        return true;
    }
    if( seat_occ->is_npc() && choices == nullptr && who.world() != nullptr &&
        who.world()->primary_avatar() == &who ) {
        ccb::internal::game_split::open_npc_menu( *seat_occ->as_npc() );
    } else {
        who.add_msg_if_player( m_info, _( "That seat is occupied by %s." ),
                               seat_occ->disp_name() );
    }
    return false;
}

bool subtile_destination_floor_ok(
    const map &here, const tripoint_bub_ms &dest_loc,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const plan )
{
    if( !is_clear_subtile_plan( plan ) ) {
        return false;
    }
    if( plan->target_part_idx >= 0 ) {
        return true;
    }
    return here.passable_ter_furn( dest_loc );
}

int compute_subtile_fallback_movecost(
    const map &here, const tripoint_bub_ms &pos, const tripoint_bub_ms &dest_loc,
    const vehicle *const ignored_vehicle, const int modifier, const bool ignore_fields,
    const ccb::domains::vehicles::subtile::subtile_step_plan &plan )
{
    int part_pen = 0;
    if( plan.target_vehicle != nullptr && plan.target_part_idx >= 0 &&
        plan.target_part_idx < plan.target_vehicle->part_count() ) {
        part_pen = plan.target_vehicle->part( plan.target_part_idx ).move_penalty();
    }
    if( plan.is_same_tile_slide ) {
        return std::max( 25, ( part_pen + 2 ) * 25 );
    }
    int c1 = here.move_cost( pos, ignored_vehicle, ignore_fields );
    if( c1 <= 0 ) {
        c1 = 2;
    }
    int c2 = here.move_cost( dest_loc, ignored_vehicle, ignore_fields );
    if( c2 <= 0 ) {
        c2 = plan.target_part_idx >= 0 ? std::max( 2, part_pen + 2 ) : 2;
    }
    static constexpr std::array<int, 4> mults = { 0, 50, 71, 100 };
    const size_t match = trigdist
                         ? static_cast<size_t>( pos.x() != dest_loc.x() ) +
                         static_cast<size_t>( pos.y() != dest_loc.y() ) +
                         static_cast<size_t>( pos.z() != dest_loc.z() )
                         : 1U;
    return std::max( 25, ( c1 + c2 + modifier ) * mults[match] / 2 );
}

SubtileWalkBoardState prepare_subtile_walk_board_state(
    Character &who, map &here, const tripoint_bub_ms &pos,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const subtile_plan )
{
    SubtileWalkBoardState st;
    st.has_clear_subtile = is_clear_subtile_plan( subtile_plan );
    st.is_same_tile_slide = st.has_clear_subtile && subtile_plan->is_same_tile_slide;
    st.target_veh_uid = ( st.has_clear_subtile && subtile_plan->target_vehicle != nullptr )
                        ? subtile_plan->target_vehicle->uid().get_value()
                        : 0;
    st.target_part_idx = st.has_clear_subtile ? subtile_plan->target_part_idx : -1;
    st.had_ctrl = who.body_state().controlling_vehicle;

    if( who.body_state().in_vehicle ) {
        if( const optional_vpart_position vp_old = here.veh_at( pos );
            vp_old && vp_old->vehicle().is_subtile() ) {
            vehicle &old_veh = vp_old->vehicle();
            st.old_part_idx = old_veh.find_passenger_part( who );
            if( st.old_part_idx >= 0 ) {
                st.old_veh_uid = old_veh.uid().get_value();
                st.old_veh_was_moving = old_veh.is_moving();
            }
        }
    }

    if( st.has_clear_subtile && !st.is_same_tile_slide &&
        st.old_veh_uid != 0 && st.old_part_idx >= 0 ) {
        vehicle *const old_veh = vehicle::find_vehicle_by_uid( here, st.old_veh_uid );
        if( old_veh != nullptr && st.old_part_idx < old_veh->part_count() ) {
            const bool old_is_boardable =
                old_veh->part( st.old_part_idx ).info().has_flag( VPFLAG_BOARDABLE );
            if( !old_is_boardable || st.old_veh_uid != st.target_veh_uid ||
                st.target_part_idx < 0 ) {
                ccb::domains::maps::unboard_vehicle(
                    here, vpart_reference( *old_veh, st.old_part_idx ), &who );
                if( !st.old_veh_was_moving ) {
                    old_veh->skidding = false;
                }
                st.pre_unboarded_old = true;
            }
        }
    }
    return st;
}

void restore_subtile_walk_on_abort(
    Character &who, map &here, const SubtileWalkBoardState &st )
{
    if( !st.pre_unboarded_old || st.old_veh_uid == 0 || st.old_part_idx < 0 || who.is_mounted() ) {
        return;
    }
    vehicle *const old_veh = vehicle::find_vehicle_by_uid( here, st.old_veh_uid );
    if( old_veh == nullptr || st.old_part_idx >= old_veh->part_count() ||
        !old_veh->can_stand_on_part( st.old_part_idx ) ) {
        return;
    }
    ccb::domains::maps::board_vehicle_part( here, *old_veh, st.old_part_idx, &who );
    if( !st.old_veh_was_moving && st.had_ctrl && old_veh->player_in_control( here, who ) ) {
        who.body_state().controlling_vehicle = true;
    }
}

void finalize_subtile_walk_board_state(
    Character &who, map &here, const SubtileWalkBoardState &st,
    const ccb::domains::vehicles::subtile::subtile_step_plan *const subtile_plan,
    ccb::sim::WorldMutationLog *const log )
{
    if( st.has_clear_subtile && st.target_veh_uid != 0 && st.target_part_idx >= 0 &&
        !who.is_mounted() ) {
        if( st.is_same_tile_slide && st.old_veh_uid != 0 && st.old_part_idx >= 0 &&
            st.old_part_idx != st.target_part_idx ) {
            if( vehicle *const old_veh = vehicle::find_vehicle_by_uid( here, st.old_veh_uid );
                old_veh != nullptr && st.old_part_idx < old_veh->part_count() ) {
                ccb::domains::maps::unboard_vehicle(
                    here, vpart_reference( *old_veh, st.old_part_idx ), &who );
                if( !st.old_veh_was_moving ) {
                    old_veh->skidding = false;
                }
            }
        }
        if( vehicle *const target_veh = vehicle::find_vehicle_by_uid( here, st.target_veh_uid );
            target_veh != nullptr && st.target_part_idx < target_veh->part_count() &&
            target_veh->can_stand_on_part( st.target_part_idx ) ) {
            ccb::domains::maps::board_vehicle_part( here, *target_veh, st.target_part_idx, &who );
            if( !st.old_veh_was_moving && st.had_ctrl && st.old_veh_uid == st.target_veh_uid &&
                target_veh->player_in_control( here, who ) ) {
                who.body_state().controlling_vehicle = true;
            }
        }
        if( st.is_same_tile_slide && log != nullptr ) {
            log->entity_changed( protocol::entity_ref::from_character( who.getID().get_value() ) );
        }
        return;
    }
    if( st.has_clear_subtile && subtile_plan->is_vehicle_exit && st.target_part_idx < 0 &&
        who.body_state().in_vehicle ) {
        if( const optional_vpart_position vp_now = here.veh_at( who.pos_bub( here ) ) ) {
            const int p_now = vp_now->vehicle().find_passenger_part( who );
            if( p_now >= 0 ) {
                ccb::domains::maps::unboard_vehicle(
                    here, vpart_reference( vp_now->vehicle(), p_now ), &who );
            }
        }
        who.body_state().in_vehicle = false;
        who.body_state().controlling_vehicle = false;
    }
}

} // namespace ccb::domains::movement::detail
