#include "domains/worldgen/overmap_travel_path.h"

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_types.h"
#include "sim/world/world_runtime.h"

namespace
{
const flag_id json_flag_LEVITATION( "LEVITATION" );

const vehicle *resolve_driven_vehicle( const Character &who, map &here,
                                       const vehicle *explicit_veh )
{
    if( explicit_veh != nullptr ) {
        return explicit_veh;
    }
    const optional_vpart_position vp = here.veh_at( who.pos_bub() );
    if( !vp.has_value() ) {
        return nullptr;
    }
    return &vp->vehicle();
}
} // namespace

namespace ccb::domains::worldgen
{

bool is_overmap_travel_direct( const Character &who ) noexcept
{
    const ccb::domains::character::PlayerSessionState *const ps =
        ccb::domains::character::player_session_ptr( who );
    return ps != nullptr && ps->overmap_travel_direct;
}

bool is_overmap_travel_driving( const Character &who ) noexcept
{
    const ccb::domains::character::PlayerSessionState *const ps =
        ccb::domains::character::player_session_ptr( who );
    return ps != nullptr && ps->overmap_travel_driving;
}

bool is_overmap_travel_avoid_cities( const Character &who ) noexcept
{
    const ccb::domains::character::PlayerSessionState *const ps =
        ccb::domains::character::player_session_ptr( who );
    return ps != nullptr && ps->overmap_travel_avoid_cities;
}

void set_overmap_travel_metadata( Character &who, const bool direct, const bool driving )
{
    ccb::domains::character::PlayerSessionState *ps =
        ccb::domains::character::player_session_ptr( who );
    if( ps == nullptr && !direct && !driving ) {
        return;
    }
    ps = &ccb::domains::character::player_session( who );
    ps->overmap_travel_direct = direct;
    ps->overmap_travel_driving = driving;
}

void set_overmap_travel_avoid_cities( Character &who, const bool avoid_cities )
{
    ccb::domains::character::PlayerSessionState *ps =
        ccb::domains::character::player_session_ptr( who );
    if( ps == nullptr && !avoid_cities ) {
        return;
    }
    ps = &ccb::domains::character::player_session( who );
    ps->overmap_travel_avoid_cities = avoid_cities;
}

bool is_controlling_vehicle_for_overmap_travel( const Character &who ) noexcept
{
    return who.body_state().in_vehicle && who.body_state().controlling_vehicle;
}

tripoint_abs_omt current_overmap_travel_origin( const Character &who, const bool driving,
        const vehicle *const explicit_veh )
{
    if( driving ) {
        if( explicit_veh != nullptr ) {
            return explicit_veh->pos_abs_omt();
        }
        if( who.world() != nullptr ) {
            const vehicle *const veh = resolve_driven_vehicle(
                                           who, who.world()->current_map(), nullptr );
            if( veh != nullptr ) {
                return veh->pos_abs_omt();
            }
        }
    }
    return who.pos_abs_omt();
}

std::vector<tripoint_abs_omt> build_overmap_travel_path(
    const Character &who, const tripoint_abs_omt &dest, const bool driving,
    const bool direct_travel, const bool require_seen_dest,
    const vehicle *const explicit_veh )
{
    if( who.world() == nullptr || who.world()->overmaps() == nullptr || dest.is_invalid() ) {
        return {};
    }
    overmapbuffer &omb = *who.world()->overmaps();
    if( require_seen_dest && omb.seen( dest ) == om_vision_level::unseen ) {
        return {};
    }
    map &here = who.world()->current_map();
    const tripoint_abs_omt player_omt_pos = who.pos_abs_omt();
    overmap_path_params params;
    const vehicle *driven_veh = nullptr;
    if( driving ) {
        driven_veh = resolve_driven_vehicle( who, here, explicit_veh );
        if( driven_veh == nullptr ) {
            debugmsg( "Failed to find driven vehicle" );
            return {};
        }
        const bool can_fly = ccb::domains::vehicles::kinematics::is_aircraft( *driven_veh, here ) &&
                             driven_veh->is_flying_in_air();
        const bool can_float = driven_veh->can_float( here );
        const bool can_drive = ccb::domains::vehicles::kinematics::valid_wheel_config(
                                   *driven_veh, here );
        if( can_fly ) {
            params = overmap_path_params::for_aircraft();
        } else if( can_float && !can_drive ) {
            params = overmap_path_params::for_watercraft();
        } else if( can_drive ) {
            const float offroad_coeff = ccb::domains::vehicles::kinematics::k_traction(
                                            *driven_veh, here,
                                            ccb::domains::vehicles::kinematics::wheel_area( *driven_veh ) *
                                            ccb::domains::vehicles::kinematics::average_offroad_rating( *driven_veh ) );
            params = overmap_path_params::for_land_vehicle(
                         offroad_coeff, driven_veh->get_points().size() <= 3, can_float );
        } else {
            return {};
        }
    } else {
        params = overmap_path_params::for_player();
        const oter_id dest_ter = omb.ter_existing( dest );
        if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, who.pos_bub() ) ||
            is_water_body( dest_ter ) ) {
            params.set_cost( oter_travel_cost_type::water, 100 );
        }
        if( who.has_flag( json_flag_LEVITATION ) ) {
            params.set_cost( oter_travel_cost_type::air, 8 );
        }
    }

    if( direct_travel ) {
        params = overmap_path_params::flatten_pathfinding_costs( params );
    }
    params.avoid_cities = is_overmap_travel_avoid_cities( who );
    const tripoint_abs_omt start_omt_pos = driving ? driven_veh->pos_abs_omt() : player_omt_pos;
    if( dest == start_omt_pos || ( !driving && dest == player_omt_pos ) ) {
        return {};
    }
    return omb.get_travel_path( start_omt_pos, dest, params ).points;
}

overmap_path_sync_result sync_or_replan_overmap_travel_path(
    Character &who, const bool driving, const bool pop_current_origin,
    const bool require_seen_dest, const vehicle *const explicit_veh )
{
    std::vector<tripoint_abs_omt> &omt_path = who.mind().omt_path;
    if( omt_path.empty() ) {
        return overmap_path_sync_result::no_path;
    }

    const tripoint_abs_omt dest = omt_path.front();
    const tripoint_abs_omt origin = current_overmap_travel_origin( who, driving, explicit_veh );
    const bool direct = is_overmap_travel_direct( who );

    if( driving ) {
        const auto veh_on_path = std::find_if(
                                     omt_path.rbegin(), omt_path.rend(),
        [xy = origin.xy()]( const tripoint_abs_omt & step ) {
            return step.xy() == xy;
        } );
        if( veh_on_path != omt_path.rend() ) {
            omt_path.erase( ( veh_on_path + 1 ).base(), omt_path.end() );
            if( pop_current_origin ) {
                while( !omt_path.empty() && omt_path.back().xy() == origin.xy() ) {
                    omt_path.pop_back();
                }
            }
            if( omt_path.empty() ) {
                set_overmap_travel_metadata( who, false, false );
                return overmap_path_sync_result::already_at_destination;
            }
            return overmap_path_sync_result::ready;
        }
        if( pop_current_origin && manhattan_dist( origin.xy(), omt_path.back().xy() ) == 1 ) {
            return overmap_path_sync_result::ready;
        }
        // Handle roads straddling an OMT seam where the vehicle drives in the parallel lane
        // and advances diagonally past omt_path.back() into the neighbor of omt_path[size - 2].
        if( pop_current_origin && omt_path.size() >= 2 &&
            manhattan_dist( origin.xy(), omt_path.back().xy() ) == 2 &&
            std::abs( origin.x() - omt_path.back().x() ) == 1 &&
            std::abs( origin.y() - omt_path.back().y() ) == 1 &&
            manhattan_dist( origin.xy(), omt_path[omt_path.size() - 2].xy() ) == 1 ) {
            omt_path.pop_back();
            return overmap_path_sync_result::ready;
        }
        if( origin.xy() == dest.xy() && origin.z() == dest.z() ) {
            omt_path.clear();
            set_overmap_travel_metadata( who, false, false );
            return overmap_path_sync_result::already_at_destination;
        }
        std::vector<tripoint_abs_omt> replanned = build_overmap_travel_path(
                    who, dest, true, direct, require_seen_dest, explicit_veh );
        if( replanned.empty() ) {
            return overmap_path_sync_result::unreachable;
        }
        omt_path = std::move( replanned );
        set_overmap_travel_metadata( who, direct, true );
        if( pop_current_origin ) {
            while( !omt_path.empty() && omt_path.back().xy() == origin.xy() ) {
                omt_path.pop_back();
            }
        }
        if( omt_path.empty() ) {
            set_overmap_travel_metadata( who, false, false );
            return overmap_path_sync_result::already_at_destination;
        }
        return overmap_path_sync_result::ready;
    }

    if( origin == dest ) {
        omt_path.clear();
        set_overmap_travel_metadata( who, false, false );
        return overmap_path_sync_result::already_at_destination;
    }
    const auto found = std::find( omt_path.rbegin(), omt_path.rend(), origin );
    if( found != omt_path.rend() ) {
        omt_path.erase( ( found + 1 ).base(), omt_path.end() );
        if( pop_current_origin ) {
            while( !omt_path.empty() && omt_path.back() == origin ) {
                omt_path.pop_back();
            }
        }
        if( omt_path.empty() ) {
            set_overmap_travel_metadata( who, false, false );
            return overmap_path_sync_result::already_at_destination;
        }
        return overmap_path_sync_result::ready;
    }

    std::vector<tripoint_abs_omt> replanned = build_overmap_travel_path(
                who, dest, false, direct, require_seen_dest );
    if( replanned.empty() ) {
        return overmap_path_sync_result::unreachable;
    }
    omt_path = std::move( replanned );
    set_overmap_travel_metadata( who, direct, false );
    if( pop_current_origin ) {
        while( !omt_path.empty() && omt_path.back() == origin ) {
            omt_path.pop_back();
        }
    }
    if( omt_path.empty() ) {
        set_overmap_travel_metadata( who, false, false );
        return overmap_path_sync_result::already_at_destination;
    }
    return overmap_path_sync_result::ready;
}

void refresh_overmap_travel_preview_path( Character &who, const bool driving )
{
    std::vector<tripoint_abs_omt> &omt_path = who.mind().omt_path;
    if( omt_path.empty() ) {
        return;
    }
    const tripoint_abs_omt origin = current_overmap_travel_origin( who, driving );
    const tripoint_abs_omt dest = omt_path.front();
    if( origin == dest ) {
        omt_path.clear();
        set_overmap_travel_metadata( who, false, false );
        return;
    }
    const bool direct = is_overmap_travel_direct( who );
    if( omt_path.back() == origin && is_overmap_travel_driving( who ) == driving ) {
        return;
    }
    std::vector<tripoint_abs_omt> replanned = build_overmap_travel_path(
                who, dest, driving, direct, /*require_seen_dest=*/true );
    if( !replanned.empty() ) {
        omt_path = std::move( replanned );
        set_overmap_travel_metadata( who, direct, driving );
    }
}

} // namespace ccb::domains::worldgen
