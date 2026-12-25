#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <optional>
#include <ostream>
#include <set>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_drivetrain.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_rails.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_types.h"
#include "sim/world/world_runtime.h"

#define dbg(x) DebugLog((x),D_MAP) << __FILE__ << ":" << __LINE__ << ": "

static const skill_id skill_driving( "driving" );

static const vpart_location_id vpart_location_structure( "structure" );

// tile height in meters
static const float tile_height = 4.0f;

namespace
{

bool resolve_act_on_map_step( vehicle &veh_self, map &here, Character *operator_character,
                              bool controlled, bool should_fall, bool falling_only,
                              tripoint_rel_ms &dp, tileray &mdir )
{
    const bool rail_capable = ccb::domains::vehicles::rails::can_use_rails( veh_self );
    const bool on_rails = ccb::domains::vehicles::rails::is_on_rails( here, veh_self );
    if( ccb::sim::random::chance( here.world(),  10 ) ) {
        if( operator_character ) {
            const character_action_guard driver_lifetime( *operator_character );
            const safe_reference<vehicle> lifetime = veh_self.get_safe_reference();
            operator_character->practice( skill_driving, 1 );
            if( !lifetime ) {
                return false;
            }
        }

        // Eventually send it skidding if no control
        // But not if it's remotely controlled, is in water or is on rails
        if( !controlled && !( veh_self.is_watercraft() && veh_self.can_float( here ) ) && !on_rails &&
            !veh_self.is_flying && veh_self.requested_z_change == 0 ) {
            veh_self.skidding = true;
        }
    }

    if( veh_self.skidding && ccb::sim::random::chance( here.world(),  4 ) ) {
        // Might turn uncontrollably while skidding
        ccb::domains::vehicles::kinematics::turn( veh_self,
                ::vehicles::steer_increment * ( ccb::sim::random::chance( here.world(),  2 ) ? -1 : 1 ) );
    }

    if( should_fall ) {
        // TODO: Insert a (hard) driving test to stop this from happening
        veh_self.skidding = true;
    }

    ccb::domains::vehicles::rails::rail_processing_result rpres;
    if( rail_capable && !falling_only ) {
        rpres = ccb::domains::vehicles::rails::process_movement_on_rails( here, veh_self );
    }
    if( rpres.do_turn ) {
        veh_self.turn_dir = rpres.turn_dir;
    }

    bool assisted_step = false;
    if( veh_self.turning_arc ) {
        if( !operator_character || veh_self.skidding || should_fall || falling_only ||
            veh_self.is_flying || veh_self.is_on_ramp || on_rails || veh_self.is_autodriving ||
            veh_self.autopilot_on ||
            veh_self.velocity <= 0 ||
            ccb::domains::vehicles::kinematics::steering_effectiveness( veh_self,  here ) <= 0.0f ) {
            veh_self.turning_arc.reset();
        } else {
            assisted_step = true;
            veh_self.last_turn = units::from_radians( veh_self.turning_arc->advance( to_radians(
                                     veh_self.turn_dir ) ) );
            veh_self.turn_dir = normalize( veh_self.turn_dir + veh_self.last_turn );
            if( veh_self.turning_arc->finished() ) {
                veh_self.turning_arc.reset();
            }
        }
    }

    // The direction we're moving
    if( veh_self.skidding || should_fall ) {
        // If skidding, it's the move vector
        // Same for falling - no air control
        mdir = veh_self.move;
    } else if( assisted_step ) {
        mdir = veh_self.face;
        mdir.redirect( veh_self.turn_dir );
    } else if( veh_self.turn_dir != veh_self.face.dir() && ( !on_rails || rpres.do_turn ) ) {
        // Driver turned vehicle, get turn_dir
        mdir.init( veh_self.turn_dir );
    } else {
        // Not turning, keep face.dir
        mdir = veh_self.face;
    }

    if( std::abs( veh_self.velocity ) >= 20 && !falling_only ) {
        mdir.advance( veh_self.velocity < 0 ? -1 : 1 );
        if( rpres.do_shift ) {
            dp.x() = rpres.shift_amount.x();
            dp.y() = rpres.shift_amount.y();
        } else {
            dp.x() = mdir.dx();
            dp.y() = mdir.dy();
        }
    }

    if( should_fall ) {
        dp.z() = -1;
        veh_self.is_flying = false;
        veh_self.flight_altitude_m.reset();
        veh_self.requested_z_change = 0;
    } else {
        dp.z() = veh_self.requested_z_change;
        veh_self.requested_z_change = 0;
        if( dp.z() > 0 ) {
            if( ccb::domains::vehicles::kinematics::is_aircraft( veh_self, here ) &&
                veh_self.can_climb_to( here, veh_self.pos_bub( here ) + dp,
                                       veh_self.operating_altitude( here ) +
                                       dp.z() * ccb::domains::vehicles::drivetrain::floor_height_m ) ) {
                veh_self.is_flying = true;
            } else {
                dp.z() = 0;
            }
        }
    }
    return true;
}

} // namespace

vehicle *ccb::domains::vehicles::kinematics::act_on_map( vehicle &veh_self,  map &here )
{
    const tripoint_bub_ms pt = veh_self.pos_bub( here );
    if( !here.inbounds( pt ) ) {
        dbg( D_INFO ) << "stopping out-of-map vehicle.  (x,y,z)=(" << pt.x() << "," << pt.y() << "," <<
                      pt.z() <<
                      ")";
        veh_self.stop( here );
        veh_self.of_turn = 0;
        veh_self.is_falling = false;
        return ( &veh_self );
    }
    if( veh_self.decrement_summon_timer( here ) ) {
        return nullptr;
    }
    Character *operator_character = vehicle_operator( veh_self, here );
    const bool controlled = operator_character || veh_self.tags.count( "IN_CONTROL_OVERRIDE" );
    // TODO: Remove this hack, have vehicle sink a z-level
    if( veh_self.in_deep_water && !veh_self.can_float( here ) ) {
        if( operator_character ) {
            operator_character->add_msg_if_player( m_bad, _( "Your %s sank." ), veh_self.name );
            if( resolve_remote_vehicle( *operator_character, here ) == ( &veh_self ) ) {
                set_remote_vehicle( *operator_character, here, nullptr );
            }
        }
        veh_self.unboard_all( here );

        ccb::domains::maps::on_vehicle_moved( here,  veh_self.sm_pos.z() );
        // Destroy vehicle (sank to nowhere)
        here.destroy_vehicle( ( &veh_self ) );
        return nullptr;
    }

    // It needs to fall when it has no support OR was falling before
    //  so that vertical collisions happen.
    const bool should_fall = veh_self.is_falling || veh_self.vertical_velocity != 0;

    // TODO: Saner diagonal movement, so that you can jump off cliffs properly
    // The ratio of vertical to horizontal movement should be vertical_velocity/velocity
    //  for as long as of_turn doesn't run out.
    if( should_fall ) {
        // 9.8 m/s^2
        const float g = 9.8f;
        // Convert from 100*mph to m/s
        const float old_vel = vmiph_to_mps( veh_self.vertical_velocity );
        // Formula is v_2 = sqrt( 2*d*g + v_1^2 )
        // Note: That drops the sign
        const float new_vel = -std::sqrt( 2 * tile_height * g + old_vel * old_vel );
        veh_self.vertical_velocity = mps_to_vmiph( new_vel );
        veh_self.is_falling = true;
    } else {
        // Not actually falling, was just marked for fall test
        veh_self.is_falling = false;
    }

    // Low enough for bicycles to go in reverse.
    // If the movement is due to a change in z-level, i.e a helicopter then the lateral movement will often be zero.
    if( !should_fall && std::abs( veh_self.velocity ) < 20 && veh_self.requested_z_change == 0 ) {
        veh_self.stop( here );
        veh_self.of_turn -= .321f;
        return ( &veh_self );
    }

    const float wheel_traction_area = ccb::domains::maps::vehicle_wheel_traction( here,  veh_self );
    const float traction = ccb::domains::vehicles::kinematics::k_traction( veh_self,  here,
                           wheel_traction_area );
    if( traction < 0.001f ) {
        veh_self.of_turn = 0;
        if( !should_fall ) {
            veh_self.stop( here );
            if( veh_self.floating.empty() ) {
                ccb::sim::messages::push( here.world(),  m_info, _( "Your %s can't move on this terrain." ),
                                          veh_self.name );
            } else {
                ccb::sim::messages::push( here.world(),  m_info, _( "Your %s is beached." ), veh_self.name );
            }
            return ( &veh_self );
        }
    }
    const float turn_cost = ::vehicles::vmiph_per_tile / std::max<float>( 0.0001f,
                            std::abs( veh_self.velocity ) );

    // Can't afford it this turn?
    // Low speed shouldn't prevent vehicle from falling, though
    bool falling_only = false;
    if( turn_cost >= veh_self.of_turn && ( ( !veh_self.is_flying &&
                                           veh_self.requested_z_change == 0 ) ||
                                           !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) ) {
        if( !should_fall ) {
            veh_self.of_turn_carry = veh_self.of_turn;
            veh_self.of_turn = 0;
            return ( &veh_self );
        }
        falling_only = true;
    }

    // Decrease of_turn if falling+moving, but not when it's lower than move cost
    if( !falling_only ) {
        veh_self.of_turn -= turn_cost;
    }

    tileray mdir;
    tripoint_rel_ms dp;
    if( !resolve_act_on_map_step( veh_self, here, operator_character, controlled,
                                  should_fall, falling_only, dp, mdir ) ) {
        return nullptr;
    }

    return ccb::domains::maps::move_vehicle( here,  veh_self, dp, mdir );
}

bool ccb::domains::vehicles::topology::level_vehicle( vehicle &veh_self,  map &here )
{
    if( veh_self.is_flying && ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        return true;
    }
    veh_self.is_on_ramp = false;
    // make sure that all parts are either supported across levels or on the same level
    std::map<int, bool> no_support;
    for( vehicle_part &prt : veh_self.parts ) {
        if( prt.mount_level != 0 || prt.info().location != vpart_location_structure ) {
            continue;
        }
        const tripoint_bub_ms part_pos = veh_self.bub_part_pos( here, prt );
        if( no_support.find( part_pos.z() ) == no_support.end() ) {
            no_support[part_pos.z()] = true;
        }
        if( no_support[part_pos.z()] ) {
            const tripoint_bub_ms below = part_pos + tripoint::below;
            no_support[part_pos.z()] = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, part_pos ) &&
                                       ( !here.inbounds( below ) || !ccb::domains::maps::supports_above( here, below ) );
        }
        if( !veh_self.is_on_ramp &&
            ( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, tripoint_bub_ms( part_pos.x(), part_pos.y(),
                             part_pos.z() - 1 ) ) ||
              here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, tripoint_bub_ms( part_pos.x(), part_pos.y(),
                             part_pos.z() + 1 ) ) ) ) {
            veh_self.is_on_ramp = true;
        }
    }
    std::set<int> dropped_parts;
    // if it's unsupported but on the same level, just let it fall
    bool center_drop = false;
    bool adjust_level = false;
    if( no_support.size() > 1 ) {
        for( int zlevel = here.min_z(); zlevel <= here.max_z(); zlevel++ ) {
            if( no_support.find( zlevel ) == no_support.end() || !no_support[zlevel] ) {
                continue;
            }
            center_drop |= veh_self.pos_abs().z() == zlevel;
            adjust_level = true;
            // drop unsupported parts 1 zlevel
            for( size_t prt = 0; prt < veh_self.parts.size(); prt++ ) {
                if( veh_self.abs_part_pos( prt ).z() - veh_self.parts[prt].mount_level == zlevel ) {
                    dropped_parts.insert( static_cast<int>( prt ) );
                }
            }
        }
    }
    if( adjust_level ) {
        ccb::domains::maps::displace_vehicle( here,  veh_self, tripoint_rel_ms::below, center_drop,
                                              dropped_parts );
        return false;
    } else {
        return true;
    }
}

void ccb::domains::vehicles::kinematics::check_falling_or_floating( vehicle &veh_self )
{
    if( veh_self.world() == nullptr || veh_self.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = veh_self.world()->current_map();

    // Buoyancy needs no engine, but rotor lift requires a running, fueled engine.
    const bool has_lift = veh_self.is_airship( here ) || ( veh_self.engine_on &&
                          veh_self.is_rotorcraft( here ) );
    if( veh_self.is_flying && has_lift ) {
        veh_self.is_falling = false;
        veh_self.in_deep_water = false;
        veh_self.in_water = false;
        return;
    }

    veh_self.is_falling = true;
    veh_self.is_flying = false;
    veh_self.flight_altitude_m.reset();

    auto has_support = [&here]( const tripoint_bub_ms & position, const bool water_supports ) {
        // water counts as support if we're swimming and checking to see if we're falling, but
        // not to see if the wheels are supported at all
        if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, position ) ) {
            return water_supports;
        }
        if( !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, position ) ) {
            return true;
        }
        const tripoint_bub_ms below = position + tripoint::below;
        return here.inbounds( below ) && ccb::domains::maps::supports_above( here, below );
    };
    // Check under the wheels, if they're supported nothing else matters.
    int supported_wheels = 0;
    for( int wheel_index : veh_self.wheelcache ) {
        const tripoint_bub_ms position = veh_self.bub_part_pos( here, wheel_index );
        if( has_support( position, false ) ) {
            ++supported_wheels;
        }
    }
    // If half of the wheels are supported, we're not falling and we're not in water.
    if( supported_wheels > 0 &&
        static_cast<size_t>( supported_wheels ) * 2 >= veh_self.wheelcache.size() ) {
        veh_self.is_falling = false;
        veh_self.in_water = false;
        veh_self.in_deep_water = false;
        return;
    }
    // TODO: Make the vehicle "slide" towards its center of weight
    //  when it's not properly supported
    std::set<tripoint_abs_ms> pts;
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        if( vp.part().mount_level == 0 ) {
            pts.insert( vp.pos_abs() );
        }
    }
    if( pts.empty() ) {
        // Dirty vehicle with no parts
        veh_self.is_falling = false;
        veh_self.in_deep_water = false;
        veh_self.in_water = false;
        veh_self.is_flying = false;
        return;
    }

    size_t deep_water_tiles = 0;
    size_t water_tiles = 0;
    for( const tripoint_abs_ms &position : pts ) {
        const tripoint_bub_ms pos = here.get_bub( position );
        deep_water_tiles += here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos ) ? 1 : 0;
        water_tiles += here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ? 1 : 0;
        if( !veh_self.is_falling ) {
            continue;
        }
        veh_self.is_falling = !has_support( pos, true );
    }
    // in_deep_water if 2/3 of the vehicle is in deep water
    veh_self.in_deep_water = 3 * deep_water_tiles >= 2 * pts.size();
    // in_water if 1/2 of the vehicle is in water at all
    veh_self.in_water =  2 * water_tiles >= pts.size();
    // Water counts as support above, but a buoyant airship still has lift
    // at the water surface, even when loaded without the flying flag.
    if( ( veh_self.is_falling && has_lift ) || ( veh_self.in_water && veh_self.is_airship( here ) ) ) {
        veh_self.is_falling = false;
        veh_self.is_flying = true;
        veh_self.in_water = false;
        veh_self.in_deep_water = false;
    }
}

float ccb::domains::maps::vehicle_wheel_traction( map &map_self,  const vehicle &veh,
        bool ignore_movement_modifiers )
{
    if( veh.is_in_water( /* deep_water = */ true ) ) {
        return veh.can_float( map_self ) ? 1.0f : -1.0f;
    }
    if( veh.is_watercraft() && veh.can_float( map_self ) ) {
        return 1.0f;
    }

    if( veh.wheelcache.empty() ) {
        // TODO: Assume it is digging in dirt
        // TODO: Return something that could be reused for dragging
        return 0.0f;
    }

    if( ccb::domains::vehicles::rails::is_on_rails( map_self, veh ) ) {
        // Vehicles on rails are considered to have all of their rail wheels on rails
        float traction_wheel_area = 0.0f;
        for( const int p : veh.rail_wheelcache ) {
            traction_wheel_area += veh.part( p ).contact_area();
        }
        return traction_wheel_area;
    }

    float traction_wheel_area = 0.0f;
    for( const int wheel_idx : veh.wheelcache ) {
        const vehicle_part &vp = veh.part( wheel_idx );
        const vpart_info &vpi = vp.info();
        const tripoint_bub_ms pp = veh.bub_part_pos( map_self, vp );
        const ter_t &tr = map_self.ter( pp ).obj();
        if( tr.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
            tr.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            continue; // No traction from wheel in deep water or air
        }

        int move_mod = ccb::domains::maps::move_cost_ter_furn( map_self,  pp );
        if( move_mod == 0 ) {
            return 0.0f; // Vehicle locked in wall, shouldn't happen, but does
        }

        if( ignore_movement_modifiers ) {
            traction_wheel_area += vp.contact_area();
            continue; // Ignore the movement modifier if caller specifies a bool
        }

        for( const veh_ter_mod &mod : vpi.wheel_info->terrain_modifiers ) {
            const bool ter_has_flag = tr.has_flag( mod.terrain_flag );
            if( ter_has_flag && mod.move_override ) {
                move_mod = mod.move_override;
                break;
            } else if( !ter_has_flag && mod.move_penalty ) {
                move_mod += mod.move_penalty;
                break;
            }
        }

        move_mod = std::max( move_mod, move_mod + vp.move_penalty() );

        if( move_mod == 0 ) {
            debugmsg( "move_mod resulted in a 0, ignoring wheel" );
            continue;
        }

        // Reduce traction contribution on thick ice
        constexpr float THICK_ICE_TRACTION_FACTOR = 0.3f;
        if( tr.has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod * THICK_ICE_TRACTION_FACTOR;
        } else {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod;
        }
    }

    return traction_wheel_area;
}

float ccb::domains::maps::vehicle_wheel_traction( map &map_self,  const vehicle &veh,
        const tripoint_bub_ms &at_origin,
        bool ignore_movement_modifiers )
{
    if( veh.is_in_water( /* deep_water = */ true ) ) {
        return veh.can_float( map_self ) ? 1.0f : -1.0f;
    }
    if( veh.is_watercraft() && veh.can_float( map_self ) ) {
        return 1.0f;
    }

    if( veh.wheelcache.empty() ) {
        return 0.0f;
    }

    if( ccb::domains::vehicles::rails::is_on_rails( map_self, veh, at_origin ) ) {
        float traction_wheel_area = 0.0f;
        for( const int p : veh.rail_wheelcache ) {
            traction_wheel_area += veh.part( p ).contact_area();
        }
        return traction_wheel_area;
    }

    float traction_wheel_area = 0.0f;
    for( const int wheel_idx : veh.wheelcache ) {
        const vehicle_part &vp = veh.part( wheel_idx );
        const vpart_info &vpi = vp.info();
        const tripoint_bub_ms pp = at_origin + vp.precalc[0];
        const ter_t &tr = map_self.ter( pp ).obj();
        if( tr.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
            tr.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            continue;
        }

        int move_mod = ccb::domains::maps::move_cost_ter_furn( map_self,  pp );
        if( move_mod == 0 ) {
            return 0.0f;
        }

        if( ignore_movement_modifiers ) {
            traction_wheel_area += vp.contact_area();
            continue;
        }

        for( const veh_ter_mod &mod : vpi.wheel_info->terrain_modifiers ) {
            const bool ter_has_flag = tr.has_flag( mod.terrain_flag );
            if( ter_has_flag && mod.move_override ) {
                move_mod = mod.move_override;
                break;
            } else if( !ter_has_flag && mod.move_penalty ) {
                move_mod += mod.move_penalty;
                break;
            }
        }

        move_mod = std::max( move_mod, move_mod + vp.move_penalty() );

        if( move_mod == 0 ) {
            debugmsg( "move_mod resulted in a 0, ignoring wheel" );
            continue;
        }

        constexpr float THICK_ICE_TRACTION_FACTOR = 0.3f;
        if( tr.has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod * THICK_ICE_TRACTION_FACTOR;
        } else {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod;
        }
    }

    return traction_wheel_area;
}

bool ccb::domains::vehicles::topology::should_enable_fake( const vehicle &/*veh_self*/,
        const tripoint_rel_ms &fake_precalc,
        const tripoint_rel_ms &parent_precalc,
        const tripoint_rel_ms &neighbor_precalc )
{
    // if parent's pos is diagonal to neighbor, but fake isn't, fake can fill a gap opened
    tripoint abs_parent_neighbor_diff = ( parent_precalc - neighbor_precalc ).raw().abs();
    tripoint abs_fake_neighbor_diff = ( fake_precalc - neighbor_precalc ).raw().abs();
    return ( abs_parent_neighbor_diff.x == 1 && abs_parent_neighbor_diff.y == 1 ) &&
           ( ( abs_fake_neighbor_diff.x == 1 && abs_fake_neighbor_diff.y == 0 ) ||
             ( abs_fake_neighbor_diff.x == 0 && abs_fake_neighbor_diff.y == 1 ) );
}

void ccb::domains::vehicles::topology::update_active_fakes( vehicle &veh_self )
{
    if( veh_self.is_subtile() ) {
        for( const int fake_index : veh_self.fake_parts ) {
            veh_self.parts.at( fake_index ).is_active_fake = false;
        }
        return;
    }
    for( const int fake_index : veh_self.fake_parts ) {
        vehicle_part &part_fake = veh_self.parts.at( fake_index );
        if( part_fake.removed ) {
            continue;
        }
        const vehicle_part &part_real = veh_self.parts.at( part_fake.fake_part_to );
        const tripoint_rel_ms &fake_precalc = part_fake.precalc[0];
        const tripoint_rel_ms &real_precalc = part_real.precalc[0];
        const vpart_edge_info &real_edge = veh_self.edges[part_real.mount_pos3()];
        const bool is_protrusion = part_real.info().has_flag( "PROTRUSION" );

        if( real_edge.forward != -1 ) {
            const tripoint_rel_ms &forward = veh_self.parts.at( real_edge.forward ).precalc[0];
            part_fake.is_active_fake = ccb::domains::vehicles::topology::should_enable_fake( veh_self,
                                       fake_precalc, real_precalc, forward );
        }
        if( real_edge.back != -1 && ( !part_fake.is_active_fake || real_edge.forward == -1 ) ) {
            const tripoint_rel_ms &back = veh_self.parts.at( real_edge.back ).precalc[0];
            part_fake.is_active_fake = ccb::domains::vehicles::topology::should_enable_fake( veh_self,
                                       fake_precalc, real_precalc, back );
        }
        if( is_protrusion && part_fake.fake_protrusion_on >= 0 ) {
            part_fake.is_active_fake = veh_self.parts.at( part_fake.fake_protrusion_on ).is_active_fake;
        }
    }
}
