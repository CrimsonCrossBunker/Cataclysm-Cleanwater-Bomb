#include "domains/game/game_internal.h"
#include "sim/prompts/session_prompt_port.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "domains/game/action.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/game/world_ops.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "domains/game/init.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/map/power_network.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_turning.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static int veh_lumi( vehicle &veh )
{
    float veh_luminance = 0.0f;
    float iteration = 1.0f;
    auto lights = ccb::domains::vehicles::power_grid::lights( veh );

    for( const vehicle_part *pt : lights ) {
        const vpart_info &vp = pt->info();
        if( vp.has_flag( VPFLAG_CONE_LIGHT ) ||
            vp.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
            veh_luminance += vp.bonus / iteration;
            iteration = iteration * 1.1f;
        }
    }
    // Calculation: see lightmap.cpp
    return LIGHT_RANGE( ( veh_luminance * 3 ) );
}

namespace ccb::domains::game
{

void calc_driving_offset( ccb::sim::WorldRuntime &wr, vehicle *veh )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( veh == nullptr ||
        !options_manager::get_option<bool>( wr.options(),  "DRIVING_VIEW_OFFSET" ) ) {
        set_driving_view_offset( wr, point_rel_ms::zero );
        return;
    }
    const int g_light_level = static_cast<int>( light_level( wr, sw.u.posz() ) );
    const int light_sight_range = sw.u.sight_range( g_light_level );
    int sight = std::max( veh_lumi( *veh ), light_sight_range );

    // The maximal offset will leave at least this many tiles
    // between the PC and the edge of the main window.
    static const int border_range = 2;
    const auto td = ccb::sim::prompts::gameplay_terrain_window_dims();
    const point terrain_dims( td.width, td.height );
    point_rel_ms max_offset( ( terrain_dims.x + 1 ) / 2 - border_range - 1,
                             ( terrain_dims.y + 1 ) / 2 - border_range - 1 );

    // velocity at or below this results in no offset at all
    static const float min_offset_vel = 1 * ::vehicles::vmiph_per_tile;
    // velocity at or above this results in maximal offset
    const float max_offset_vel = std::min( max_offset.y(), max_offset.x() ) *
                                 ::vehicles::vmiph_per_tile;
    float velocity = veh->velocity;
    rl_vec2d offset = ccb::domains::vehicles::kinematics::move_vec( *( veh ) );
    if( !veh->skidding && veh->player_in_control( here,  sw.u ) &&
        std::abs( veh->cruise_velocity - veh->velocity ) < 7 * ::vehicles::vmiph_per_tile ) {
        // Use cruise_velocity, but only if
        // it is not too different from the actual velocity.
        // The actual velocity changes too often (see above slowdown).
        // Using it makes would make the offset change far too often.
        offset = ccb::domains::vehicles::kinematics::face_vec( *( veh ) );
        velocity = veh->cruise_velocity;
    }
    const float rel_offset = inverse_lerp( min_offset_vel, max_offset_vel, velocity );
    // Squeeze into the corners, by making the offset vector longer,
    // the PC is still in view as long as both offset.x and
    // offset.y are <= 1
    if( std::fabs( offset.x ) > std::fabs( offset.y ) && std::fabs( offset.x ) > 0.2 ) {
        offset.y /= std::fabs( offset.x );
        offset.x = ( offset.x > 0 ) ? +1 : -1;
    } else if( std::fabs( offset.y ) > 0.2 ) {
        offset.x /= std::fabs( offset.y );
        offset.y = offset.y > 0 ? +1 : -1;
    }
    offset.x *= rel_offset;
    offset.y *= rel_offset;
    offset.x *= max_offset.x();
    offset.y *= max_offset.y();
    // [ ----@---- ] sight=6
    // [ --@------ ] offset=2
    // [ -@------# ] offset=3
    // can see sights square in every direction, total visible area is
    // (2*sight+1)x(2*sight+1), but the window is only
    // getmaxx(w_terrain) x getmaxy(w_terrain)
    // The area outside of the window is maxoff (sight-getmax/2).
    // If that value is <= 0, the whole visible area fits the window.
    // don't apply the view offset at all.
    // If the offset is > maxoff, only apply at most maxoff, everything
    // above leads to invisible area in front of the car.
    // It will display (getmax/2+offset) squares in one direction and
    // (getmax/2-offset) in the opposite direction (centered on the PC).
    const point_rel_ms maxoff( ( sight * 2 + 1 - terrain_dims.x ) / 2,
                               ( sight * 2 + 1 - terrain_dims.y ) / 2 );
    if( maxoff.x() <= 0 ) {
        offset.x = 0;
    } else if( offset.x > 0 && offset.x > maxoff.x() ) {
        offset.x = maxoff.x();
    } else if( offset.x < 0 && -offset.x > maxoff.x() ) {
        offset.x = -maxoff.x();
    }
    if( maxoff.y() <= 0 ) {
        offset.y = 0;
    } else if( offset.y > 0 && offset.y > maxoff.y() ) {
        offset.y = maxoff.y();
    } else if( offset.y < 0 && -offset.y > maxoff.y() ) {
        offset.y = -maxoff.y();
    }

    // Turn the offset into a vector that increments the offset toward the desired position
    // instead of setting it there instantly, should smooth out jerkiness.
    const point_rel_ms offset_difference( -sw.driving_view_offset + point( offset.x, offset.y ) );

    const point_rel_ms offset_sign( ( offset_difference.x() < 0 ) ? -1 : 1,
                                    ( offset_difference.y() < 0 ) ? -1 : 1 );
    // Shift the current offset in the direction of the calculated offset by one tile
    // per draw event, but snap to calculated offset if we're close enough to avoid jitter.
    offset.x = ( std::abs( offset_difference.x() ) > 1 ) ?
               ( sw.driving_view_offset.x() + offset_sign.x() ) : offset.x;
    offset.y = ( std::abs( offset_difference.y() ) > 1 ) ?
               ( sw.driving_view_offset.y() + offset_sign.y() ) : offset.y;

    set_driving_view_offset( wr, { offset.x, offset.y } );
}

void set_driving_view_offset( ccb::sim::WorldRuntime &wr, const point_rel_ms &p )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // remove the previous driving offset,
    // store the new offset and apply the new offset.
    sw.u.mind().view_offset.raw() -=
        sw.driving_view_offset.raw(); // TODO: Implement -= etc. for relative coordinates.
    sw.driving_view_offset = p;
    sw.u.mind().view_offset.raw() +=
        sw.driving_view_offset.raw(); // TODO: Implement -= etc. for relative coordinates.
}
void init_draw_async_anim_curses( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                                  const std::string &ncstr, const nc_color &nccol )
{
    std::pair <std::string, nc_color> anim( ncstr, nccol );
    ccb::internal::game_split::sim_world_ref( wr ).async_anim_layer_curses[p] = anim;
}

bool void_async_anim_curses( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( sw.async_anim_layer_curses.empty() ) {
        return false;
    }
    sw.async_anim_layer_curses.clear();
    return true;
}

void init_draw_blink_curses( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                             const std::string &ncstr, const nc_color &nccol )
{
    std::pair <std::string, nc_color> anim( ncstr, nccol );
    ccb::internal::game_split::sim_world_ref( wr ).blink_layer_curses[p] = anim;
}

void void_blink_curses( ccb::sim::WorldRuntime &wr )
{
    ccb::internal::game_split::sim_world_ref( wr ).blink_layer_curses.clear();
}

bool has_blink_curses( const ccb::sim::WorldRuntime &wr )
{
    return !ccb::internal::game_split::sim_world_ref( wr ).blink_layer_curses.empty();
}

void vehicle_turning_assist( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    vehicle *veh = controlled_vehicle( sw.u, here );
    if( !veh ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "You must be driving to choose a turning control point." ) );
        return;
    }
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "Turning control points are not yet supported on multiplayer clients." ) );
        return;
    }
    if( veh->turning_arc ) {
        veh->turning_arc.reset();
        ccb::sim::messages::push( here.world(),  m_info, _( "Turning assistance cancelled." ) );
        return;
    }
    if( veh->velocity <= 0 || veh->skidding || veh->is_flying_in_air() || veh->is_on_ramp ||
        veh->can_use_rails( here ) ||
        !ccb::domains::vehicles::kinematics::valid_wheel_config( *( veh ),  here ) ||
        ccb::domains::vehicles::kinematics::steering_effectiveness( *( veh ),  here ) <= 0.0f ||
        !ccb::domains::vehicles::kinematics::can_control_on_land( *( veh ),  sw.u ) ||
        veh->is_autodriving || veh->autopilot_on ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "Turning assistance requires a forward-moving land vehicle under your control." ) );
        return;
    }
    const safe_reference<vehicle> lifetime = veh->get_safe_reference();
    ccb::sim::messages::push( here.world(),  m_info,
                              _( "Select a visible point ahead and to one side to define the turning arc." ) );
    const std::optional<ccb::protocol::world_coord> target_wc =
        ccb::sim::prompts::look_around_simple();
    const std::optional<tripoint_bub_ms> target =
        target_wc ? std::make_optional( tripoint_bub_ms( target_wc->x, target_wc->y, target_wc->z ) )
        : std::nullopt;
    if( !target || !lifetime || controlled_vehicle( sw.u, here ) != veh ) {
        return;
    }
    const tripoint_bub_ms origin = veh->pos_bub( here );
    if( target->z() != origin.z() || !here.inbounds( *target ) ||
        !sw.u.sees( here, *target ) ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "Choose a visible point on the same level as your vehicle." ) );
        return;
    }
    const tripoint_rel_ms delta = *target - origin;
    const double heading = to_radians( veh->turn_dir );
    const double forward = delta.x() * std::cos( heading ) + delta.y() * std::sin( heading );
    const double lateral = -delta.x() * std::sin( heading ) + delta.y() * std::cos( heading );
    const std::optional<vehicle_turning_arc> arc = vehicle_turning_arc::through( forward, lateral );
    if( !arc ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "That point requires too sharp a turn.  Choose a point farther ahead and to one side." ) );
        return;
    }
    ccb::domains::vehicles::kinematics::pldrive( *( veh ),  here, sw.u, 0, 0, 0, arc );
    if( lifetime && veh->turning_arc ) {
        sw.vehicle_guidance = true;
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "Turning assistance engaged.  Steer manually, brake, or choose this action again to cancel." ) );
    }
}

std::optional<tripoint_rel_ms> get_veh_dir_indicator_location( const ccb::sim::WorldRuntime &wr,
        bool next )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( !options_manager::get_option<bool>( wr.options(),  "VEHICLE_DIR_INDICATOR" ) ) {
        return std::nullopt;
    }
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks != nullptr && hooks->is_client_mode( wr ) &&
        hooks->client_ctrl_veh( wr ) ) {
        vehicle *veh = nullptr;
        if( const optional_vpart_position vp = here.veh_at( sw.u.pos_bub() ) ) {
            veh = &vp->vehicle();
        } else {
            const ccb::protocol::world_coord vwc = hooks->client_ctrl_veh_abs( wr );
            const tripoint_abs_ms vabs( vwc.x, vwc.y, vwc.z );
            if( here.inbounds( vabs ) ) {
                if( const optional_vpart_position cvp = here.veh_at( here.get_bub( vabs ) ) ) {
                    veh = &cvp->vehicle();
                }
            }
        }
        if( !veh ) {
            return std::nullopt;
        }
        rl_vec2d face = next ? ccb::domains::vehicles::kinematics::dir_vec( *( veh ) ) :
                        ccb::domains::vehicles::kinematics::face_vec( *( veh ) );
        float r = 10.0f;
        return tripoint_rel_ms( static_cast<int>( r * face.x ), static_cast<int>( r * face.y ),
                                sw.u.posz() );
    }
    const optional_vpart_position vp = here.veh_at( sw.u.pos_bub() );
    if( !vp ) {
        return std::nullopt;
    }
    vehicle *const veh = &vp->vehicle();
    rl_vec2d face = next ? ccb::domains::vehicles::kinematics::dir_vec( *( veh ) ) :
                    ccb::domains::vehicles::kinematics::face_vec( *( veh ) );
    float r = 10.0f;
    return tripoint_rel_ms( static_cast<int>( r * face.x ), static_cast<int>( r * face.y ),
                            sw.u.posz() );
}

namespace
{

void append_vehicle_guidance_estimate_box( const tripoint_bub_ms &predicted, const double angle,
        const double rear, const double front, const double left, const double right,
        const int uncertainty, std::set<tripoint_bub_ms> &estimate )
{
    int min_x = INT_MAX;
    int max_x = INT_MIN;
    int min_y = INT_MAX;
    int max_y = INT_MIN;
    for( const double along : {
             rear, front
         } ) {
        for( const double side : {
                 left, right
             } ) {
            const point corner(
                std::lround( along * std::cos( angle ) - side * std::sin( angle ) ),
                std::lround( along * std::sin( angle ) + side * std::cos( angle ) ) );
            min_x = std::min( min_x, corner.x - uncertainty );
            max_x = std::max( max_x, corner.x + uncertainty );
            min_y = std::min( min_y, corner.y - uncertainty );
            max_y = std::max( max_y, corner.y + uncertainty );
        }
    }
    for( int x = min_x; x <= max_x; ++x ) {
        estimate.insert( predicted + point( x, min_y ) );
        estimate.insert( predicted + point( x, max_y ) );
    }
    for( int y = min_y; y <= max_y; ++y ) {
        estimate.insert( predicted + point( min_x, y ) );
        estimate.insert( predicted + point( max_x, y ) );
    }
}

} // namespace

vehicle_guidance_points_result get_vehicle_guidance_points( const ccb::sim::WorldRuntime &wr )
{
    static const skill_id skill_driving_ui( "driving" );
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    const vehicle *veh = controlled_vehicle( sw.u, here );
    if( !sw.vehicle_guidance || !veh || sw.is_looking || sw.u.mind().view_offset.z() != 0 ||
        veh->skidding || veh->is_flying_in_air() || veh->is_on_ramp ) {
        return {};
    }
    const tripoint_bub_ms origin = veh->pos_bub( here );
    const double heading = to_radians( veh->face.dir() );
    double left = 0.0;
    double right = 0.0;
    double front = 0.0;
    double rear = 0.0;
    for( const tripoint_abs_ms &p : veh->get_points() ) {
        const tripoint_rel_ms d = here.get_bub( p ) - origin;
        const double longitudinal = d.x() * std::cos( heading ) + d.y() * std::sin( heading );
        const double lateral = -d.x() * std::sin( heading ) + d.y() * std::cos( heading );
        left = std::min( left, lateral );
        right = std::max( right, lateral );
        rear = std::min( rear, longitudinal );
        front = std::max( front, longitudinal );
    }
    const int steps = std::clamp( static_cast<int>( std::ceil( std::abs( veh->velocity ) /
                                  ::vehicles::vmiph_per_tile ) ), 0, 60 );
    const double skill = sw.u.get_skill_level( skill_driving_ui );
    const int uncertainty = std::clamp( static_cast<int>( std::ceil( steps /
                                        ( 2.0 * ( skill + 1.0 ) ) ) ), 0, 6 );
    std::set<tripoint_bub_ms> guides;
    std::set<tripoint_bub_ms> estimate;
    tripoint_bub_ms predicted = origin;
    tileray ray = veh->face;
    std::optional<vehicle_turning_arc> arc = veh->turning_arc;
    if( !arc && veh->turn_dir != ray.dir() ) {
        ray.init( veh->turn_dir );
    }
    for( int step = 0; step <= steps; ++step ) {
        const double angle = to_radians( ray.dir() );
        for( const double side : {
                 left - 1.0, right + 1.0
             } ) {
            const tripoint_bub_ms p = predicted + point(
                                          std::lround( front * std::cos( angle ) - side * std::sin( angle ) ),
                                          std::lround( front * std::sin( angle ) + side * std::cos( angle ) ) );
            guides.insert( p );
        }
        if( step == steps ) {
            append_vehicle_guidance_estimate_box(
                predicted, angle, rear, front, left, right, uncertainty, estimate );
            break;
        }
        if( arc ) {
            const units::angle next = ray.dir() + units::from_radians( arc->advance( angle ) );
            ray.redirect( next );
            if( arc->finished() ) {
                arc.reset();
            }
        }
        ray.advance( veh->velocity < 0 ? -1 : 1 );
        predicted += point( ray.dx(), ray.dy() );
    }
    guides.insert( estimate.begin(), estimate.end() );
    vehicle_guidance_points_result result;
    result.guides.reserve( guides.size() );
    result.estimate.reserve( estimate.size() );
    for( const tripoint_bub_ms &p : guides ) {
        if( !here.inbounds( p ) || !sw.u.sees( here, p ) ) {
            continue;
        }
        result.guides.push_back( p );
        if( estimate.count( p ) ) {
            result.estimate.push_back( p );
        }
    }
    return result;
}

void toggle_debug_hour_timer( ccb::sim::WorldRuntime &wr )
{
    ccb::internal::game_split::sim_world_ref( wr ).debug_hour_timer.toggle( &wr );
}

} // namespace ccb::domains::game

void game_debug_hour_timer::toggle( const ccb::sim::WorldRuntime *const rt )
{
    enabled = !enabled;
    start_time = std::nullopt;
    ccb::sim::messages::push( rt, string_format( "debug timer %s", enabled ? "enabled" : "disabled" ) );
}

void game_debug_hour_timer::print_time( const ccb::sim::WorldRuntime *const rt )
{
    if( enabled ) {
        if( calendar::once_every( rt, time_duration::from_hours( 1 ) ) ) {
            const IRLTimeMs now = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                      std::chrono::steady_clock::now() );
            if( start_time ) {
                ccb::sim::messages::push( rt,  "in-game hour took: %d ms", ( now - *start_time ).count() );
            } else {
                ccb::sim::messages::push( rt,  "starting debug timer" );
            }
            start_time = now;
        }
    }
}
