#include "activities/travel_activity.h"

#include <stdexcept>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/enums.h"
#include "domains/map/map_query_ops.h"
#include "domains/worldgen/overmap_travel_path.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"

static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );

const activity_id &travel_activity_actor::get_type() const
{
    return ACT_TRAVELLING;
}

void travel_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = 0;
    act.moves_left = calendar::INDEFINITELY_LONG;
}

void travel_activity_actor::do_turn( player_activity &act, Character &who )
{
    const ccb::domains::worldgen::overmap_path_sync_result sync_status =
        ccb::domains::worldgen::sync_or_replan_overmap_travel_path(
            who, /*driving=*/false, /*pop_current_origin=*/true, /*require_seen_dest=*/false );
    if( sync_status == ccb::domains::worldgen::overmap_path_sync_result::no_path ||
        sync_status == ccb::domains::worldgen::overmap_path_sync_result::already_at_destination ) {
        who.add_msg_if_player( m_info, _( "You have reached your destination." ) );
        act.set_to_null();
        ccb::sim::prompts::omap_force_quit();
        return;
    }
    if( sync_status == ccb::domains::worldgen::overmap_path_sync_result::unreachable ) {
        who.add_msg_if_player( m_warning, _( "You cannot reach that destination." ) );
        act.set_to_null();
        ccb::sim::prompts::omap_force_quit();
        return;
    }

    const tripoint_abs_omt next_omt = who.mind().omt_path.back();
    constexpr int waypoint_radius = 2;
    tripoint_abs_ms waypoint;
    if( who.mind().omt_path.size() == 1 ) {
        // if next omt is the final one, target its midpoint
        waypoint = midpoint( project_bounds<coords::ms>( next_omt ) );
    } else {
        // keep the target radius inside the next OMT near its closest edge
        const tripoint_abs_ms cur_omt_mid = midpoint( project_bounds<coords::ms>
                                            ( who.pos_abs_omt() ) );
        half_open_cuboid<tripoint_abs_ms> bounds = project_bounds<coords::ms>( next_omt );
        const tripoint_rel_ms margin( waypoint_radius, waypoint_radius, 0 );
        bounds.p_min += margin;
        bounds.p_max -= margin;
        waypoint = clamp( cur_omt_mid, bounds );
    }
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    map &here = who.world()->current_map();
    const tripoint_bub_ms centre_sub = ccb::domains::maps::get_bub( here, waypoint );
    const std::vector<tripoint_bub_ms> route_to =
        ccb::domains::maps::route( here, who,
                                   pathfinding_target::radius( centre_sub, waypoint_radius ) );
    if( !route_to.empty() ) {
        ccb::domains::character::set_destination(
            who, route_to, player_activity( travel_activity_actor() ) );
    } else {
        who.add_msg_if_player( m_warning, _( "You cannot reach that destination." ) );
        ccb::sim::prompts::omap_force_quit();
    }
    act.set_to_null();
}

void travel_activity_actor::finish( player_activity &act, Character & )
{
    act.set_to_null();
}

std::unique_ptr<activity_actor> travel_activity_actor::clone() const
{
    return std::make_unique<travel_activity_actor>( *this );
}

void travel_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.end_object();
}

std::unique_ptr<activity_actor> travel_activity_actor::deserialize( JsonValue & )
{
    return std::make_unique<travel_activity_actor>();
}
