#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"

#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

using namespace ccb::internal::vehicle_split;

namespace
{

void clear_vehicle_refresh_caches( vehicle &veh )
{
    veh.alternators.clear();
    veh.engines.clear();
    veh.reactors.clear();
    veh.solar_panels.clear();
    veh.wind_turbines.clear();
    veh.sails.clear();
    veh.water_wheels.clear();
    veh.funnels.clear();
    veh.emitters.clear();
    veh.relative_parts.clear();
    veh.loose_parts.clear();
    veh.wheelcache.clear();
    veh.rail_wheelcache.clear();
    veh.rotors.clear();
    veh.balloons.clear();
    veh.propellers.clear();
    veh.steering.clear();

    veh.speciality.clear();
    veh.floating.clear();
    veh.batteries.clear();
    veh.fuel_containers.clear();
    veh.turret_locations.clear();
    veh.mufflers.clear();
    veh.planters.clear();
    veh.accessories.clear();
    veh.cable_ports.clear();
    veh.control_req_parts.clear();
    veh.shells.clear();
    veh.light_parts.clear();
    veh.uncovered_cargo_parts.clear();
    veh.item_processor_parts.clear();
    veh.misc_active_parts.clear();
    veh.world_tile_parts.clear();
    veh.has_fluid_tanks = false;
    veh.has_multi_z_parts = false;

    veh.alternator_load = 0;
    veh.extra_drag = 0_W;
    veh.all_wheels_on_one_axis = true;

    veh.mount_min.x() = 123;
    veh.mount_min.y() = 123;
    veh.mount_max.x() = -123;
    veh.mount_max.y() = -123;

    veh.has_enabled_smart_controller = false;
    veh.smart_controller_state = std::nullopt;
}

void index_vehicle_aux_part( vehicle &veh, const vpart_reference &vp, size_t p,
                             const vpart_info &vpi )
{
    if( vpi.has_flag( "MUFFLER" ) ) {
        veh.mufflers.push_back( p );
    }
    if( vpi.has_flag( "PLANTER" ) ) {
        veh.planters.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
        veh.accessories.push_back( p );
    }
    if( ( vpi.has_flag( VPFLAG_CABLE_PORTS ) || vpi.has_flag( VPFLAG_APPLIANCE ) ) &&
        !vpi.has_flag( "NO_POWER_CONNECTION" ) ) {
        veh.cable_ports.push_back( p );
    }
    if( vpi.has_control_req() ) {
        veh.control_req_parts.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) {
        veh.shells.push_back( p );
    }
    if( vp.part().is_light() ) {
        veh.light_parts.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_CARGO ) && !vpi.has_flag( "COVERED" ) ) {
        veh.uncovered_cargo_parts.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_AUTO_COOKER ) || vpi.has_flag( VPFLAG_WASHING_MACHINE ) ||
        vpi.has_flag( VPFLAG_DISHWASHER ) || vpi.has_flag( VPFLAG_AUTOCLAVE ) ||
        vpi.has_flag( VPFLAG_MWS ) || vpi.has_flag( VPFLAG_RECHARGE ) ) {
        veh.item_processor_parts.push_back( p );
    }
    if( !vp.part().is_fake &&
        ( vpi.has_flag( VPFLAG_AUTO_COOKER ) || vpi.has_flag( "STEREO" ) ||
          vpi.has_flag( "CHIMES" ) || vpi.has_flag( "CRASH_TERRAIN_AROUND" ) ) ) {
        veh.misc_active_parts.push_back( p );
    }
}

void index_available_vehicle_part( vehicle &veh, const vpart_reference &vp, size_t p,
                                   const vpart_info &vpi, const point_rel_ms &pt,
                                   int &first_wheel_y_mount, int &railwheel_xmin,
                                   int &railwheel_ymin, int &railwheel_xmax, int &railwheel_ymax )
{
    if( vpi.has_flag( VPFLAG_ALTERNATOR ) ) {
        veh.alternators.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_ENGINE ) ) {
        veh.engines.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_REACTOR ) ) {
        veh.reactors.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_SOLAR_PANEL ) ) {
        veh.solar_panels.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_ROTOR ) ) {
        veh.rotors.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_BALLOON ) ) {
        veh.balloons.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_PROPELLER ) ) {
        veh.propellers.push_back( p );
    }

    if( vp.part().is_battery() && !vp.part().has_flag( vp_flag::carried_flag ) ) {
        veh.batteries.push_back( p );
    }
    if( vp.part().is_fuel_store( false ) ) {
        veh.fuel_containers.push_back( p );
    }
    if( vp.part().is_turret() ) {
        veh.turret_locations.push_back( p );
    }
    if( vpi.has_flag( "WIND_TURBINE" ) ) {
        veh.wind_turbines.push_back( p );
    }
    if( vpi.has_flag( "WIND_POWERED" ) ) {
        veh.sails.push_back( p );
    }
    if( vpi.has_flag( "WATER_WHEEL" ) ) {
        veh.water_wheels.push_back( p );
    }
    if( vpi.has_flag( "FUNNEL" ) ) {
        veh.funnels.push_back( p );
    }
    if( vpi.has_flag( "UNMOUNT_ON_MOVE" ) || vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
        veh.loose_parts.push_back( p );
    }
    if( !vpi.emissions.empty() || !vpi.exhaust.empty() ) {
        veh.emitters.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_WHEEL ) ) {
        veh.wheelcache.push_back( p );
    }
    if( vpi.has_flag( "SMART_ENGINE_CONTROLLER" ) && vp.part().enabled ) {
        veh.has_enabled_smart_controller = true;
    }
    if( vpi.has_flag( VPFLAG_WHEEL ) && vpi.has_flag( VPFLAG_RAIL ) ) {
        veh.rail_wheelcache.push_back( p );
        if( first_wheel_y_mount == INT_MAX ) {
            first_wheel_y_mount = vp.part().mount.y();
        }
        if( first_wheel_y_mount != vp.part().mount.y() ) {
            // vehicle have wheels on different axis
            veh.all_wheels_on_one_axis = false;
        }
        railwheel_xmin = std::min( railwheel_xmin, pt.x() );
        railwheel_ymin = std::min( railwheel_ymin, pt.y() );
        railwheel_xmax = std::max( railwheel_xmax, pt.x() );
        railwheel_ymax = std::max( railwheel_ymax, pt.y() );
    }
    if( ( vpi.has_flag( "STEERABLE" ) && veh.part_with_feature( pt, "STEERABLE", true ) != -1 ) ||
        vpi.has_flag( "TRACKED" ) ) {
        // TRACKED contributes to steering effectiveness but
        //  (a) doesn't count as a steering axle for install difficulty
        //  (b) still contributes to drag for the center of steering calculation
        veh.steering.push_back( p );
    }
    if( vpi.has_flag( "SECURITY" ) ) {
        veh.speciality.push_back( p );
    }
    if( vp.part().enabled && vpi.has_flag( "EXTRA_DRAG" ) ) {
        veh.extra_drag += vpi.power;
    }
    if( vpi.has_flag( "EXTRA_DRAG" ) && ( vpi.has_flag( "WIND_TURBINE" ) ||
                                          vpi.has_flag( "WATER_WHEEL" ) ) ) {
        veh.extra_drag += vpi.power;
    }
    if( veh.camera_on && vpi.has_flag( "CAMERA" ) ) {
        vp.part().enabled = true;
    } else if( !veh.camera_on && vpi.has_flag( "CAMERA" ) ) {
        vp.part().enabled = false;
    }
    if( vpi.has_flag( "TURRET" ) &&
        !veh.has_part( veh.abs_part_pos( vp.part() ), "TURRET_CONTROLS" ) ) {
        vp.part().enabled = false;
    }
    index_vehicle_aux_part( veh, vp, p, vpi );
}

void rebuild_vehicle_fake_parts( vehicle &veh, bool remove_fakes )
{
    const auto need_fake_part = [&]( const tripoint_rel_ms & real_mount, const std::string & flag ) {
        int real = veh.part_with_feature( real_mount, flag, false );
        if( real >= 0 && real < veh.part_count() ) {
            return real;
        }
        return -1;
    };
    const auto add_fake_part = [&]( const tripoint_rel_ms & real_mount, const std::string & flag ) {
        // to be eligible for a fake copy, you have to be an obstacle or protrusion
        const int real_index = need_fake_part( real_mount, flag );
        if( real_index < 0 ) {
            return;
        }
        // find neighbor info for current mount
        vpart_edge_info edge_info = ccb::domains::vehicles::topology::get_edge_info( veh, real_mount );
        // add fake mounts based on the edge info
        if( edge_info.is_edge_mount() ) {
            // get a copy of the real part and install it as an inactive fake part
            vehicle_part &part_real = veh.parts.at( real_index );
            if( part_real.has_fake && part_real.fake_part_at >= 0 &&
                static_cast<size_t>( part_real.fake_part_at ) < veh.parts.size() ) {
                veh.relative_parts[ veh.parts[ part_real.fake_part_at ].mount ].push_back(
                    part_real.fake_part_at );
                return;
            }
            vehicle_part part_fake( veh.parts.at( real_index ) );
            part_real.has_fake = true;
            part_fake.is_fake = true;
            part_fake.fake_part_to = real_index;
            part_fake.mount += edge_info.is_left_edge() ? point::north : point::south;
            if( part_real.info().has_flag( "PROTRUSION" ) ) {
                for( const int vp : veh.parts_at_relative( part_real.mount_pos3(), true, true ) ) {
                    if( veh.parts.at( vp ).is_fake ) {
                        part_fake.fake_protrusion_on = vp;
                        break;
                    }
                }
            }
            int fake_index = veh.parts.size();
            part_real.fake_part_at = fake_index;
            veh.fake_parts.push_back( fake_index );
            veh.relative_parts[ part_fake.mount ].push_back( fake_index );
            veh.edges.emplace( real_mount, edge_info );
            veh.parts.push_back( std::move( part_fake ) );
        }
    };
    // re-install fake parts - this could be done in a separate function, but we want to
    // guarantee that the fake parts were removed before being added
    if( remove_fakes && !veh.has_tag( "wreckage" ) && !veh.is_appliance() ) {
        // Calling add_fake_part can change that container, so iterate over a copy instead.
        std::map<tripoint_rel_ms, std::vector<int>> copy_of_relative_parts;
        for( const vpart_reference &vp : veh.get_all_parts() ) {
            copy_of_relative_parts[vp.part().mount_pos3()].push_back( vp.part_index() );
        }
        // add all the obstacles first
        for( const std::pair<const tripoint_rel_ms, std::vector<int>> &rp : copy_of_relative_parts ) {
            add_fake_part( rp.first, "OBSTACLE" );
        }
        // then add protrusions that hanging on top of fake obstacles.
        std::vector<int> current_fakes = veh.fake_parts; // copy, not a reference
        for( const int fake_index : current_fakes ) {
            add_fake_part( veh.parts.at( fake_index ).mount_pos3(), "PROTRUSION" );
        }
        // add fake camera parts so vision isn't blocked by fake parts
        for( const std::pair<const tripoint_rel_ms, std::vector<int>> &rp : copy_of_relative_parts ) {
            add_fake_part( rp.first, "CAMERA" );
        }
        // add fake curtains so vision is correctly blocked
        for( const std::pair<const tripoint_rel_ms, std::vector<int>> &rp : copy_of_relative_parts ) {
            add_fake_part( rp.first, "CURTAIN" );
        }
    } else {
        // Always repopulate fake parts in relative_parts cache since we cleared it.
        for( const int fake_index : veh.fake_parts ) {
            if( veh.parts[fake_index].removed ) {
                continue;
            }
            point_rel_ms pt = veh.parts[fake_index].mount;
            veh.relative_parts[pt].push_back( fake_index );
        }
    }
}

} // namespace

/**
 * Refreshes all caches and refinds all parts. Used after the vehicle has had a part added or removed.
 * Makes indices of different part types so they're easy to find. Also calculates power drain.
 */
void vehicle::refresh( const bool remove_fakes )
{
    if( no_refresh ) {
        return;
    }

    ccb::domains::vehicles::power_grid::invalidate_power_graphs( world() );
    clear_vehicle_refresh_caches( *this );

    int first_wheel_y_mount = INT_MAX;
    // Used to sort part list so it displays properly when examining
    struct sort_veh_part_vector {
        vehicle *veh;
        inline bool operator()( const int p1, const int p2 ) const {
            return veh->part( p1 ).info().location->list_order < veh->part( p2 ).info().location->list_order;
        }
    } svpv = { this };

    int railwheel_xmin = INT_MAX;
    int railwheel_ymin = INT_MAX;
    int railwheel_xmax = INT_MIN;
    int railwheel_ymax = INT_MIN;
    bool refresh_done = false;

    // Main loop over all vehicle parts.
    for( const vpart_reference &vp : get_all_parts() ) {
        const size_t p = vp.part_index();
        const vpart_info &vpi = vp.info();
        if( vp.part().removed ) {
            continue;
        }
        refresh_done = true;

        // Build map of point -> all parts in that point
        const point_rel_ms pt{vp.mount_pos()};
        mount_min.x() = std::min( mount_min.x(), pt.x() );
        mount_min.y() = std::min( mount_min.y(), pt.y() );
        mount_max.x() = std::max( mount_max.x(), pt.x() );
        mount_max.y() = std::max( mount_max.y(), pt.y() );

        // This will keep the parts at point pt sorted
        std::vector<int>::iterator vii = std::lower_bound( relative_parts[pt].begin(),
                                         relative_parts[pt].end(),
                                         static_cast<int>( p ), svpv );
        relative_parts[pt].insert( vii, p );

        //If it doesn't leak or it's health is less than 50% then The hull has been breached and the air is leaking out
        if( vpi.has_flag( VPFLAG_FLOATS ) && ( vpi.has_flag( VPFLAG_NO_LEAK ) ||
                                               !( vp.part().health_percent() < vp.part().floating_leak_threshold() ) ) ) {
            floating.push_back( p );
        }

        if( vpi.has_flag( VPFLAG_FLUIDTANK ) ) {
            has_fluid_tanks = true;
        }
        if( vp.part().mount_level != 0 ) {
            has_multi_z_parts = true;
        }
        if( vp.part().is_unavailable() ) {
            continue;
        }
        index_available_vehicle_part( *this, vp, p, vpi, pt, first_wheel_y_mount,
                                      railwheel_xmin, railwheel_ymin, railwheel_xmax,
                                      railwheel_ymax );
    }

    rail_wheel_bounding_box.p1 = point_rel_ms( railwheel_xmin, railwheel_ymin );
    rail_wheel_bounding_box.p2 = point_rel_ms( railwheel_xmax, railwheel_ymax );
    front_left.x() = mount_max.x();
    front_left.y() = mount_min.y();
    front_right = mount_max;

    if( !refresh_done ) {
        mount_min = mount_max = point_rel_ms::zero;
        rail_wheel_bounding_box.p1 = point_rel_ms::zero;
        rail_wheel_bounding_box.p2 = point_rel_ms::zero;
    }

    rebuild_vehicle_fake_parts( *this, remove_fakes );

    // NB: using the _old_ pivot point, don't recalc here, we only do that when moving!
    ccb::domains::vehicles::topology::precalc_mounts( *this, 0, pivot_rotation[0], pivot_anchor[0] );
    // update the fakes, and then repopulate the cache
    ccb::domains::vehicles::topology::update_active_fakes( *this );
    rebuild_world_tile_parts();
    check_environmental_effects = true;
    insides_dirty = true;
    zones_dirty = true;
    coeff_air_dirty = true;
    ccb::domains::vehicles::kinematics::invalidate_mass( *this );
    occupied_cache_pos = tripoint_abs_ms::invalid;
    cargo_light_cache_dirty = true;
    if( map_cache_revision < UINT64_MAX ) {
        ++map_cache_revision;
    }
    refresh_active_item_cache();
}
