#include "domains/character/avatar_action.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/game/game_internal.h"
#include "domains/iexamine/iexamine.h"
#include "domains/map/gates.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"

namespace
{

struct subtile_door_opts {
    bool check_part_has_lock = false;
    bool open_all = false;
    bool query_locked_object = false;
    bool elock_that_phrasing = false;
    bool generic_locked_msg = false;
};

bool authorize_subtile_veh( Character &you, vehicle &veh, const walk_move_choices *const choices,
                            const bool local_input, const std::function<bool()> &at_origin )
{
    if( choices && veh.has_owner() && !veh.is_owned_by( you ) && !choices->permits_theft( veh ) ) {
        return false;
    }
    return veh.handle_potential_theft( you, false, local_input ) && at_origin();
}

void report_locked_subtile_door( Character &you, map &m, vehicle &veh, const int door_part,
                                 const tripoint_bub_ms &dest_loc,
                                 const subtile_door_opts &opts )
{
    if( veh.try_unlock_with_key( you, &dest_loc ) ) {
        return;
    }
    const tripoint_bub_ms door_pos = veh.bub_part_pos( m, door_part );
    if( doors::can_unlock_door( m, you, door_pos ) ) {
        doors::unlock_door( m, you, door_pos );
        return;
    }
    if( opts.query_locked_object && you.world() != nullptr && !you.is_npc() &&
        you.world()->primary_character() == &you && !you.is_auto_moving() ) {
        iexamine::locked_object( you, door_pos );
        return;
    }
    const std::string &dname = veh.part( door_part ).name();
    if( veh.part_has_electronic_lock( door_part ) ) {
        const char *fmt = opts.elock_that_phrasing
                          ? _( "That %s has an electronic lock; you need its paired car key fob or an electrohack." )
                          : _( "The %s is electronically locked.  Use a paired car key fob or an electrohack." );
        you.add_msg_if_player( m_info, fmt, dname );
    } else if( opts.generic_locked_msg ) {
        you.add_msg_if_player( m_info, _( "That door is locked!" ) );
    } else {
        you.add_msg_if_player( m_info, _( "The %s is locked." ), dname );
    }
}

bool try_subtile_door_step( Character &you, map &m, const tripoint_bub_ms &refresh_pos,
                            const tripoint_bub_ms &dest_loc, vehicle &veh, const int door_part,
                            const walk_move_choices *const choices, const bool local_input,
                            const std::function<bool()> &at_origin,
                            const subtile_door_opts &opts, bool &out_result )
{
    const int64_t vid = veh.uid().get_value();
    if( !authorize_subtile_veh( you, veh, choices, local_input, at_origin ) ) {
        out_result = false;
        return true;
    }
    const optional_vpart_position refreshed = m.veh_at( refresh_pos );
    if( !refreshed || refreshed->vehicle().uid().get_value() != vid ) {
        out_result = false;
        return true;
    }
    vehicle &rveh = refreshed->vehicle();
    const bool locked = rveh.part( door_part ).locked &&
                        ( !opts.check_part_has_lock ||
                          ccb::domains::vehicles::interaction::part_has_lock( rveh, door_part ) );
    if( locked ) {
        report_locked_subtile_door( you, m, rveh, door_part, dest_loc, opts );
        out_result = false;
        return true;
    }
    const std::string vname = rveh.name;
    const std::string dname = rveh.part( door_part ).name();
    if( opts.open_all ) {
        ccb::domains::vehicles::interaction::open_all_at( rveh, m, door_part );
    } else {
        ccb::domains::vehicles::interaction::open( rveh, m, door_part );
    }
    you.add_msg_if_player( _( "You open the %1$s's %2$s." ), vname, dname );
    you.mod_moves( -you.get_speed() );
    if( you.is_auto_moving() ) {
        ccb::domains::character::defer_move( you, dest_loc );
    }
    out_result = true;
    return true;
}

bool can_step_onto_subtile_entry_tile( Character &you, map &m, const tripoint_bub_ms &dest_loc )
{
    if( !m.passable_ter_furn( dest_loc ) ) {
        return false;
    }
    const std::vector<field_type_id> impassable_fields =
        ccb::domains::maps::get_impassable_field_type_ids_at( m, dest_loc );
    return impassable_fields.empty() || you.is_immune_fields( impassable_fields );
}

void unboard_other_vehicle_if_present( Character &you, map &m, const tripoint_bub_ms &you_pos,
                                       const int64_t veh0_uid )
{
    const optional_vpart_position prev_vp = m.veh_at( you_pos );
    if( !prev_vp || prev_vp->vehicle().uid().get_value() != veh0_uid ) {
        return;
    }
    vehicle &prev_veh = prev_vp->vehicle();
    const int prev_part = prev_veh.find_passenger_part( you );
    if( prev_part >= 0 && prev_veh.get_passenger( prev_part ) == &you ) {
        ccb::domains::maps::unboard_vehicle( m, vpart_reference( prev_veh, prev_part ), &you );
    }
}

bool try_subtile_external_entry( Character &you, map &m, const tripoint_bub_ms &you_pos,
                                 const tripoint_bub_ms &dest_loc, vehicle *const veh0,
                                 vehicle &veh1, const int entry_seat,
                                 const walk_move_choices *const choices, const bool local_input,
                                 const std::function<bool()> &at_origin, bool &out_result )
{
    // Sub-tile raycasting already proved a clear doorway path to entry_seat; handle
    // boarding directly when an unrelated obstacle shares the rounded 1m world tile.
    if( ( veh0 != nullptr && std::abs( veh0->velocity ) > 100 ) ||
        you.get_grab_type() != object_type::NONE ||
        !can_step_onto_subtile_entry_tile( you, m, dest_loc ) ) {
        return false;
    }
    if( you.is_mounted() ) {
        you.add_msg_if_player( m_warning, _( "You cannot board a vehicle whilst riding." ) );
        out_result = false;
        return true;
    }
    Character *const occupant = veh1.get_passenger( entry_seat );
    if( occupant != nullptr && occupant != &you ) {
        if( occupant->is_npc() && local_input ) {
            ccb::internal::game_split::open_npc_menu( *occupant->as_npc() );
        } else {
            you.add_msg_if_player( m_info, _( "That seat is occupied by %s." ),
                                   occupant->disp_name() );
        }
        out_result = false;
        return true;
    }
    const int64_t vid = veh1.uid().get_value();
    const int64_t veh0_uid = veh0 != nullptr ? veh0->uid().get_value() : 0;
    const bool was_in_veh0 = veh0 != nullptr && veh0 != &veh1 && you.body_state().in_vehicle;
    if( !authorize_subtile_veh( you, veh1, choices, local_input, at_origin ) ) {
        out_result = false;
        return true;
    }
    const optional_vpart_position refreshed = m.veh_at( dest_loc );
    if( !refreshed || refreshed->vehicle().uid().get_value() != vid ||
        !can_step_onto_subtile_entry_tile( you, m, dest_loc ) ) {
        out_result = false;
        return true;
    }
    vehicle &rveh = refreshed->vehicle();
    int live_door = -1;
    bool live_solid = false;
    const int live_seat = rveh.find_entry_seat_and_door(
                              you_pos, m, dest_loc, live_door, live_solid );
    if( live_seat < 0 || live_door >= 0 || live_solid || !rveh.can_stand_on_part( live_seat ) ||
        rveh.bub_part_pos( m, live_seat ) != dest_loc ) {
        out_result = false;
        return true;
    }
    Character *const live_occ = rveh.get_passenger( live_seat );
    if( live_occ != nullptr && live_occ != &you ) {
        you.add_msg_if_player( m_info, _( "That seat is occupied by %s." ),
                               live_occ->disp_name() );
        out_result = false;
        return true;
    }
    if( was_in_veh0 ) {
        unboard_other_vehicle_if_present( you, m, you_pos, veh0_uid );
    }
    const bool diag = trigdist && you_pos.x() != dest_loc.x() && you_pos.y() != dest_loc.y();
    const int move_cost = std::max(
                              25, ccb::domains::character::run_cost(
                                  you, rveh.part( live_seat ).move_penalty() + 4, diag, dest_loc ) );
    you.mod_moves( -move_cost );
    ccb::domains::character::burn_move_stamina( you, move_cost );
    ccb::domains::character::make_footstep_noise( you );
    ccb::domains::maps::board_vehicle_part( m, rveh, live_seat, &you );
    out_result = true;
    return true;
}

bool try_subtile_interior_slide( Character &you, map &m, vehicle &veh0, const int from_part,
                                 const int interior_target, const tripoint_bub_ms &dest_loc,
                                 const walk_move_choices *const choices, const bool local_input,
                                 const std::function<bool()> &at_origin, bool &out_result )
{
    Character *const occupant = veh0.get_passenger( interior_target );
    if( occupant != nullptr && occupant != &you ) {
        if( occupant->is_npc() && local_input ) {
            ccb::internal::game_split::open_npc_menu( *occupant->as_npc() );
        } else {
            you.add_msg_if_player( m_info, _( "That seat is occupied by %s." ),
                                   occupant->disp_name() );
        }
        out_result = false;
        return true;
    }
    if( !authorize_subtile_veh( you, veh0, choices, local_input, at_origin ) ) {
        out_result = false;
        return true;
    }
    const int move_cost = std::max(
                              25, ccb::domains::character::run_cost(
                                  you, veh0.part( interior_target ).move_penalty() + 4, false, dest_loc ) );
    you.mod_moves( -move_cost );
    const bool was_moving = veh0.is_moving();
    const bool had_ctrl = you.body_state().controlling_vehicle;
    ccb::domains::maps::unboard_vehicle( m, vpart_reference( veh0, from_part ), &you );
    if( !was_moving ) {
        veh0.skidding = false;
    }
    ccb::domains::maps::board_vehicle_part( m, veh0, interior_target, &you );
    if( !was_moving && had_ctrl && veh0.player_in_control( m, you ) ) {
        you.body_state().controlling_vehicle = true;
    }
    out_result = true;
    return true;
}

bool try_from_inside_subtile( Character &you, map &m, const tripoint_bub_ms &you_pos,
                              const tripoint_bub_ms &dest_loc, const point_rel_ms &move_dir,
                              vehicle *const veh0, vehicle *const veh1,
                              const optional_vpart_position &vp1,
                              const walk_move_choices *const choices, const bool local_input,
                              const std::function<bool()> &at_origin, bool &out_result )
{
    const int from_part = veh0->find_passenger_part( you );
    if( from_part < 0 ) {
        return false;
    }
    int interior_door = -1;
    const int interior_target = veh0->find_interior_move_target( from_part, move_dir, interior_door );
    if( interior_target >= 0 ) {
        return try_subtile_interior_slide( you, m, *veh0, from_part, interior_target, dest_loc,
                                           choices, local_input, at_origin, out_result );
    }
    if( interior_door >= 0 ) {
        return try_subtile_door_step( you, m, you_pos, dest_loc, *veh0, interior_door,
                                      choices, local_input, at_origin,
                                      subtile_door_opts{ false, false, false, false, false },
                                      out_result );
    }
    if( veh1 == veh0 && vp1.standing_part() ) {
        you.add_msg_if_player( m_info, _( "Something is blocking your movement inside the %s." ),
                               veh0->name );
        out_result = false;
        return true;
    }
    if( std::abs( veh0->velocity ) <= 100 ) {
        bool blocked_solid = false;
        const int exit_door = veh0->find_exit_door_or_blocker( from_part, move_dir, blocked_solid );
        if( exit_door >= 0 ) {
            return try_subtile_door_step( you, m, you_pos, dest_loc, *veh0, exit_door,
                                          choices, local_input, at_origin,
                                          subtile_door_opts{ true, false, false, false, false },
                                          out_result );
        }
        if( blocked_solid ) {
            you.add_msg_if_player( m_info, _( "You cannot exit through the %s here." ), veh0->name );
            out_result = false;
            return true;
        }
    }
    return false;
}

} // namespace

namespace avatar_action
{

bool handle_subtile_vehicle_step( Character &you, map &m, const tripoint_bub_ms &you_pos,
                                  const tripoint_bub_ms &dest_loc,
                                  const walk_move_choices *const choices, const bool local_input,
                                  const std::function<bool()> &at_origin, bool &out_result )
{
    const optional_vpart_position vp0 = m.veh_at( you_pos );
    vehicle *const veh0 = veh_pointer_or_null( vp0 );
    const optional_vpart_position vp1 = m.veh_at( dest_loc );
    vehicle *const veh1 = veh_pointer_or_null( vp1 );
    const point_rel_ms move_dir = dest_loc.xy() - you_pos.xy();

    if( veh0 != nullptr && veh0->is_subtile() &&
        try_from_inside_subtile( you, m, you_pos, dest_loc, move_dir, veh0, veh1, vp1,
                                 choices, local_input, at_origin, out_result ) ) {
        return true;
    }
    const bool outside_vehicle = veh0 == nullptr || veh0 != veh1 ||
                                 ( veh0->is_subtile() && veh0->find_passenger_part( you ) < 0 );
    if( outside_vehicle && veh1 != nullptr && veh1->is_subtile() ) {
        int entry_door = -1;
        bool blocked_solid = false;
        const int entry_seat = veh1->find_entry_seat_and_door( you_pos, m, dest_loc,
                               entry_door, blocked_solid );
        if( entry_door >= 0 ) {
            return try_subtile_door_step( you, m, dest_loc, dest_loc, *veh1, entry_door,
                                          choices, local_input, at_origin,
                                          subtile_door_opts{ true, true, true, true, true },
                                          out_result );
        }
        if( entry_seat >= 0 && vp1.obstacle_at_part() &&
            try_subtile_external_entry( you, m, you_pos, dest_loc, veh0, *veh1, entry_seat,
                                        choices, local_input, at_origin, out_result ) ) {
            return true;
        }
        if( entry_seat < 0 && blocked_solid && vp1.standing_part() ) {
            you.add_msg_if_player( m_info, _( "There is no open door on this side of the %s." ),
                                   veh1->name );
            out_result = false;
            return true;
        }
    }
    return false;
}

} // namespace avatar_action
