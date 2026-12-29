#include "domains/character/avatar_action.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/iexamine/iexamine.h"
#include "domains/map/gates.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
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
    bool is_outside = false;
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
                                 const tripoint_bub_ms &dest_loc, const subtile_door_opts &opts )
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

bool try_subtile_door_step( Character &you, map &m,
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
    vehicle *const rveh = vehicle::find_vehicle_by_uid( m, vid );
    if( rveh == nullptr || door_part < 0 || door_part >= rveh->part_count() ) {
        out_result = false;
        return true;
    }
    if( opts.is_outside && rveh->part( door_part ).info().has_flag( "OPENCLOSE_INSIDE" ) ) {
        you.add_msg_if_player( m_info, _( "That %s can only be opened from the inside." ),
                               rveh->part( door_part ).name() );
        out_result = false;
        return true;
    }
    const bool locked = rveh->part( door_part ).locked &&
                        ( !opts.check_part_has_lock ||
                          ccb::domains::vehicles::interaction::part_has_lock( *rveh, door_part ) );
    if( locked ) {
        report_locked_subtile_door( you, m, *rveh, door_part, dest_loc, opts );
        out_result = false;
        return true;
    }
    const std::string vname = rveh->name;
    const std::string dname = rveh->part( door_part ).name();
    if( opts.open_all ) {
        ccb::domains::vehicles::interaction::open_all_at( *rveh, m, door_part );
    } else {
        ccb::domains::vehicles::interaction::open( *rveh, m, door_part );
    }
    you.add_msg_if_player( _( "You open the %1$s's %2$s." ), vname, dname );
    you.mod_moves( -you.get_speed() );
    if( you.is_auto_moving() ) {
        ccb::domains::character::defer_move( you, dest_loc );
    }
    out_result = true;
    return true;
}

bool handle_subtile_blocked_door(
    Character &you, map &m, const tripoint_bub_ms &dest_loc,
    vehicle *const veh0, vehicle *const veh1, vehicle *const target_veh,
    const bool inside_veh0, const int blocker_part_idx,
    const walk_move_choices *const choices, const bool local_input,
    const std::function<bool()> &at_origin, bool &out_result )
{
    if( target_veh == nullptr || blocker_part_idx < 0 ||
        blocker_part_idx >= target_veh->part_count() ) {
        return false;
    }
    const bool is_inside_target = inside_veh0 && veh0 == target_veh;
    if( !is_inside_target &&
        target_veh->part( blocker_part_idx ).info().has_flag( "OPENCLOSE_INSIDE" ) ) {
        you.add_msg_if_player( m_info, _( "That %s can only be opened from the inside." ),
                               target_veh->part( blocker_part_idx ).name() );
        out_result = false;
        return true;
    }
    if( is_inside_target && veh1 != target_veh && std::abs( target_veh->velocity ) > 100 ) {
        return false;
    }
    const subtile_door_opts interior_opts{ false, false, false, false, false, false };
    const subtile_door_opts exit_opts{ true, false, false, false, false, false };
    const subtile_door_opts entry_opts{ true, true, true, true, true, true };
    const subtile_door_opts opts = is_inside_target
                                   ? ( veh1 == target_veh ? interior_opts : exit_opts )
                                   : entry_opts;
    return try_subtile_door_step( you, m, dest_loc, *target_veh, blocker_part_idx,
                                  choices, local_input, at_origin, opts, out_result );
}

bool handle_subtile_blocked_solid(
    Character &you, vehicle *const veh0, vehicle *const veh1,
    const optional_vpart_position &vp1, const bool inside_veh0, bool &out_result )
{
    if( inside_veh0 ) {
        if( veh1 != veh0 && std::abs( veh0->velocity ) > 100 ) {
            return false;
        }
        if( veh1 == veh0 && vp1.standing_part() ) {
            you.add_msg_if_player( m_info,
                                   _( "Something is blocking your movement inside the %s." ),
                                   veh0->name );
        } else if( veh1 != veh0 ) {
            you.add_msg_if_player( m_info, _( "You cannot exit through the %s here." ),
                                   veh0->name );
        }
        out_result = false;
        return true;
    }
    if( veh1 != nullptr && veh1->is_subtile() ) {
        if( vp1.standing_part() ) {
            you.add_msg_if_player( m_info, _( "There is no open door on this side of the %s." ),
                                   veh1->name );
            out_result = false;
            return true;
        }
        return false;
    }
    if( veh0 == nullptr && veh1 == nullptr ) {
        // Prevent diagonal hull clipping between two adjacent fringe tiles.
        out_result = false;
        return true;
    }
    return false;
}

} // namespace

namespace avatar_action
{

bool handle_subtile_vehicle_step(
    Character &you, map &m, const tripoint_bub_ms &you_pos,
    const tripoint_bub_ms &dest_loc,
    const walk_move_choices *const choices, const bool local_input,
    const std::function<bool()> &at_origin, bool &out_result,
    std::optional<ccb::domains::vehicles::subtile::subtile_step_plan> *const out_plan )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;

    if( out_plan != nullptr ) {
        out_plan->reset();
    }
    if( you_pos.z() != dest_loc.z() ) {
        return false;
    }

    const optional_vpart_position vp0 = m.veh_at( you_pos );
    vehicle *const veh0 = veh_pointer_or_null( vp0 );
    const optional_vpart_position vp1 = m.veh_at( dest_loc );
    vehicle *const veh1 = veh_pointer_or_null( vp1 );

    step_actor_ctx ctx;
    ctx.ch = &you;
    ctx.allow_interior_slide = true;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = false;

    const subtile_step_plan plan = evaluate_vehicle_step( m, you_pos, dest_loc, ctx );
    const bool plan_involves_subtile =
        plan.target_vehicle != nullptr || plan.verdict != step_verdict::clear ||
        plan.is_same_tile_slide || plan.is_threshold_step ||
        plan.is_vehicle_entry || plan.is_vehicle_exit;
    if( !plan_involves_subtile ) {
        return false;
    }

    const bool inside_veh0 = veh0 != nullptr && veh0->is_subtile() &&
                             veh0->find_passenger_part( you ) >= 0;
    vehicle *const target_veh =
        plan.target_vehicle != nullptr
        ? vehicle::find_vehicle_by_uid( m, plan.target_vehicle->uid().get_value() )
        : nullptr;

    if( plan.verdict == step_verdict::blocked_door ) {
        return handle_subtile_blocked_door( you, m, dest_loc, veh0, veh1, target_veh,
                                            inside_veh0, plan.blocker_part_idx,
                                            choices, local_input, at_origin, out_result );
    }
    if( plan.verdict == step_verdict::blocked_solid ||
        plan.verdict == step_verdict::blocked_window ) {
        return handle_subtile_blocked_solid( you, veh0, veh1, vp1, inside_veh0, out_result );
    }
    if( plan.verdict == step_verdict::clear &&
        ( plan.is_same_tile_slide || plan.is_threshold_step ||
          plan.is_vehicle_entry || plan.is_vehicle_exit || plan.target_part_idx >= 0 ) ) {
        if( out_plan != nullptr ) {
            *out_plan = plan;
        }
    }
    return false;
}

} // namespace avatar_action
