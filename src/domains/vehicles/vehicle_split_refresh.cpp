#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_mutation_log.h"
#include "domains/vehicles/vehicle_internal.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::vehicle_split;

static const itype_id itype_wall_wiring( "wall_wiring" );

bool ccb::domains::vehicles::topology::find_and_split_vehicles( vehicle &veh_self,  map &here, std::set<int> exclude )
{
    const std::vector<std::vector<int>> all_vehicles =
        build_vehicle_topology_graph( veh_self ).find_split_components( exclude );

    if( !all_vehicles.empty() ) {
        const std::vector<vehicle *> null_vehicles( all_vehicles.size(), nullptr );
        const std::vector<std::vector<point_rel_ms>> null_mounts( all_vehicles.size(),
                std::vector<point_rel_ms>() );
        std::vector<vehicle *> mark_wreckage { (&veh_self) };
        if( ccb::domains::vehicles::topology::split_vehicles( veh_self,  here, all_vehicles, null_vehicles, null_mounts, &mark_wreckage ) ) {
            for( vehicle *veh : mark_wreckage ) {
                if( !veh->has_tag( flag_APPLIANCE ) ) { // Appliances don't turn into wrecks when split
                    veh->add_tag( "wreckage" ); // wreckages don't get fake parts added
                }
            }
            ccb::domains::vehicles::topology::shift_parts( veh_self,  here, point_rel_ms::zero ); // update the active cache
            return true;
        }
    }
    return false;
}

void ccb::domains::vehicles::topology::relocate_passengers( const vehicle &veh_self,  const std::vector<Character *> &passengers )
{
    const auto boardables = veh_self.get_avail_parts( "BOARDABLE" );
    for( Character *passenger : passengers ) {
        for( const vpart_reference &vp : boardables ) {
            if( vp.part().passenger_id == passenger->getID() ) {
                passenger->setpos( vp.pos_abs() );
            }
        }
    }
}

namespace
{

vehicle *create_split_target_vehicle( vehicle &veh_self, map &here,
                                      const std::vector<int> &split_parts, bool from_powergrid,
                                      std::vector<vehicle *> *added_vehicles, int &deck_origin,
                                      point_rel_ms &mnt_offset )
{
    int split_part0 = split_parts.front();
    // if one part is an appliance it means we're dealing with a power grid
    const bool is_appliance = veh_self.parts[split_part0].info().has_flag( flag_APPLIANCE );
    const bool is_wiring = veh_self.parts[split_part0].info().base_item == itype_wall_wiring;

    // make sure the split_part0 is a legal 0,0 part
    if( split_parts.size() > 1 ) {
        for( int sp : split_parts ) {
            const vpart_info &vpi_split = veh_self.parts[sp].info();
            if( vpi_split.location == vpart_location_structure && !vpi_split.has_flag( "PROTRUSION" ) ) {
                split_part0 = sp;
                break;
            }
        }
    }
    for( int sp : split_parts ) {
        if( veh_self.parts[sp].mount_level < veh_self.parts[split_part0].mount_level &&
            veh_self.parts[sp].info().location == vpart_location_structure ) {
            split_part0 = sp;
        }
    }
    deck_origin = veh_self.parts[split_part0].mount_level;
    const tripoint_bub_ms new_v_pos3 = veh_self.bub_part_pos( here, veh_self.parts[ split_part0 ] );
    mnt_offset = veh_self.parts[ split_part0 ].mount;
    vehicle *new_vehicle = here.add_vehicle( vehicle_prototype_none, new_v_pos3, veh_self.face.dir() );
    if( new_vehicle == nullptr ) {
        // the split part was out of the map bounds.
        return nullptr;
    }
    if( added_vehicles != nullptr ) {
        added_vehicles->emplace_back( new_vehicle );
    }
    // If we've split a power grid down to one part, rename it from "power grid" to its part name.
    new_vehicle->name = from_powergrid && split_parts.size() == 1 ?
                        veh_self.parts[ split_part0 ].info().name() : veh_self.name;
    new_vehicle->owner = veh_self.owner;
    new_vehicle->old_owner = veh_self.old_owner;
    new_vehicle->move = veh_self.move;
    new_vehicle->turn_dir = veh_self.turn_dir;
    new_vehicle->velocity = veh_self.velocity;
    new_vehicle->vertical_velocity = veh_self.vertical_velocity;
    new_vehicle->cruise_velocity = veh_self.cruise_velocity;
    new_vehicle->engine_on = veh_self.engine_on;
    new_vehicle->tracking_on = veh_self.tracking_on;
    new_vehicle->camera_on = veh_self.camera_on;

    // If we were splitting appliances the resulting vehicles are still appliances
    if( is_appliance ) {
        new_vehicle->add_tag( flag_APPLIANCE );
    }
    if( is_wiring ) {
        new_vehicle->add_tag( flag_WIRING );
    }
    return new_vehicle;
}

void transfer_split_vehicle_parts( vehicle &veh_self, vehicle &new_vehicle,
                                   const std::vector<int> &split_parts,
                                   const std::vector<point_rel_ms> &split_mounts, int deck_origin,
                                   const point_rel_ms &mnt_offset,
                                   std::vector<Character *> &passengers,
                                   decltype( veh_self.labels ) &new_labels,
                                   decltype( veh_self.loot_zones ) &new_zones )
{
    for( size_t new_part = 0; new_part < split_parts.size(); new_part++ ) {
        const int mov_part = split_parts[ new_part ];
        vehicle_part &vp_mov = veh_self.part( mov_part );
        const vpart_info &vpi_mov = vp_mov.info();
        point_rel_ms new_mount = vp_mov.mount;
        if( !split_mounts.empty() ) {
            new_mount = split_mounts[ new_part ];
        } else {
            new_mount -= mnt_offset;
        }

        Character *passenger = nullptr;
        // Unboard any entities standing on any transferred part
        if( vpi_mov.has_flag( VPFLAG_BOARDABLE ) ) {
            passenger = veh_self.get_passenger( mov_part );
            if( passenger ) {
                passengers.push_back( passenger );
            }
        }
        // if this part is a towing part, transfer the tow_data to the new vehicle.
        if( vpi_mov.has_flag( "TOW_CABLE" ) ) {
            if( veh_self.is_towed() ) {
                veh_self.tow_data.get_towed_by()->tow_data.set_towing( veh_self.tow_data.get_towed_by(),
                        &new_vehicle );
                veh_self.tow_data.clear_towing();
            } else if( veh_self.is_towing() ) {
                veh_self.tow_data.get_towed()->tow_data.set_towing( &new_vehicle, veh_self.tow_data.get_towed() );
                veh_self.tow_data.clear_towing();
            }
        }
        // transfer the vehicle_part to the new vehicle
        new_vehicle.parts.emplace_back( vp_mov );
        vehicle_part &transferred = new_vehicle.parts.back();
        transferred.mount = new_mount;
        transferred.mount_level -= deck_origin;
        transferred.precalc[0].z() = veh_self.abs_part_pos( mov_part ).z() - new_vehicle.pos_abs().z();
        transferred.precalc[1].z() = transferred.precalc[0].z();

        // remove labels associated with the mov_part
        const auto iter = veh_self.labels.find( label( vp_mov.mount_pos3() ) );
        if( iter != veh_self.labels.end() ) {
            std::string label_str = iter->text;
            veh_self.labels.erase( iter );
            new_labels.insert( label( transferred.mount_pos3(), label_str ) );
        }
        // Prepare the zones to be moved to the new vehicle
        const auto zones_on_point = veh_self.loot_zones.equal_range( vp_mov.mount_pos3() );
        for( auto lz_iter = zones_on_point.first; lz_iter != zones_on_point.second; ++lz_iter ) {
            zone_data zone = lz_iter->second;
            zone.set_vehicle_owner( veh_self );
            new_zones.emplace( transferred.mount_pos3(), zone );
        }

        // Erasing on the key removes all the zones from the point at once
        veh_self.loot_zones.erase( vp_mov.mount_pos3() );

        // The zone manager will be updated when we next interact with it through get_vehicle_zones
        veh_self.zones_dirty = true;

        // remove the passenger from the old vehicle
        if( passenger ) {
            vp_mov.remove_flag( vp_flag::passenger_flag );
            vp_mov.passenger_id = character_id();
        }
        // indicate the part needs to be removed from the old vehicle
        vp_mov.removed = true;
    }
}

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
    if( vpi.has_flag( "TURRET" ) && !veh.has_part( veh.abs_part_pos( vp.part() ), "TURRET_CONTROLS" ) ) {
        vp.part().enabled = false;
    }
    if( vpi.has_flag( "MUFFLER" ) ) {
        veh.mufflers.push_back( p );
    }
    if( vpi.has_flag( "PLANTER" ) ) {
        veh.planters.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
        veh.accessories.push_back( p );
    }
    if( vpi.has_flag( VPFLAG_CABLE_PORTS ) || vpi.has_flag( VPFLAG_APPLIANCE ) ) {
        veh.cable_ports.push_back( p );
    }
    if( vpi.has_control_req() ) {
        veh.control_req_parts.push_back( p );
    }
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
            if( part_real.has_fake &&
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

bool ccb::domains::vehicles::topology::split_vehicles( vehicle &veh_self,  map &here,
                              const std::vector<std::vector <int>> &new_vehs,
                              const std::vector<vehicle *> &new_vehicles,
                              const std::vector<std::vector<point_rel_ms>> &new_mounts,
                              std::vector<vehicle *> *added_vehicles )
{
    bool did_split = false;
    bool from_powergrid = veh_self.is_powergrid();
    std::vector<vehicle *> split_targets;
    for( size_t i = 0; i < new_vehs.size(); i++ ) {
        const std::vector<int> &split_parts = new_vehs[ i ];
        if( split_parts.empty() ) {
            continue;
        }
        const std::vector<point_rel_ms> &split_mounts = new_mounts[ i ];
        did_split = true;

        vehicle *new_vehicle = i < new_vehicles.size() ? new_vehicles[ i ] : nullptr;
        int deck_origin = 0;
        point_rel_ms mnt_offset;
        if( new_vehicle == nullptr ) {
            new_vehicle = create_split_target_vehicle( veh_self, here, split_parts, from_powergrid,
                          added_vehicles, deck_origin, mnt_offset );
            if( new_vehicle == nullptr ) {
                continue;
            }
        }

        decltype( veh_self.labels ) new_labels;
        decltype( veh_self.loot_zones ) new_zones;
        std::vector<Character *> passengers;
        transfer_split_vehicle_parts( veh_self, *new_vehicle, split_parts, split_mounts, deck_origin,
                                      mnt_offset, passengers, new_labels, new_zones );

        // We want to create the vehicle zones after we've setup the parts
        // because we need only to move the zone once per mount, not per part. If we move per
        // part, we will end up with duplicates of the zone per part on the same mount
        for( auto &zone : new_zones ) {
            if( veh_self.world() != nullptr && veh_self.world()->zones() != nullptr ) {
                veh_self.world()->zones()->create_vehicle_loot_zone( *new_vehicle, zone.first, zone.second,
                        &here );
            }
        }

        // create_vehicle_loot_zone marks the vehicle as not dirty but since we got these zones
        // in an unknown state from the previous vehicle, we need to let the cache rebuild next
        // time we interact with them
        new_vehicle->zones_dirty = true;

        here.dirty_vehicle_list.insert( new_vehicle );
        here.set_transparency_cache_dirty( veh_self.sm_pos.z() );
        here.set_seen_cache_dirty( tripoint_bub_ms::zero );
        if( !new_labels.empty() ) {
            new_vehicle->labels = new_labels;
        }

        if( split_mounts.empty() ) {
            new_vehicle->refresh();
        } else {
            // include refresh
            ccb::domains::vehicles::topology::shift_parts( *( new_vehicle ), here, -mnt_offset );
        }

        // update the precalc points
        ccb::domains::vehicles::topology::precalc_mounts( *( new_vehicle ), 0, new_vehicle->turn_dir,
                point_rel_ms::zero );
        ccb::domains::vehicles::topology::precalc_mounts( *( new_vehicle ), 1, new_vehicle->skidding ?
                new_vehicle->turn_dir : new_vehicle->face.dir(),
                ccb::domains::vehicles::kinematics::pivot_point( *( new_vehicle ), here ) );
        if( !passengers.empty() ) {
            ccb::domains::vehicles::topology::relocate_passengers( *( new_vehicle ), passengers );
        }
        if( std::find( split_targets.begin(), split_targets.end(), new_vehicle ) == split_targets.end() ) {
            split_targets.push_back( new_vehicle );
        }
    }
    if( did_split ) {
        ccb::sim::WorldMutationLog split_log;
        const auto to_wc = []( const tripoint_abs_ms &p ) {
            return ccb::protocol::world_coord{ p.x(), p.y(), p.z() };
        };
        veh_self.ensure_uid();
        ccb::sim::vehicles::record_vehicle_changed(
            split_log, static_cast<std::uint64_t>( veh_self.uid().get_value() ),
            to_wc( veh_self.pos_abs() ), "vehicle_split" );
        for( vehicle *split_veh : split_targets ) {
            if( split_veh != nullptr && split_veh != &veh_self ) {
                split_veh->ensure_uid();
                ccb::sim::vehicles::record_vehicle_changed(
                    split_log, static_cast<std::uint64_t>( split_veh->uid().get_value() ),
                    to_wc( split_veh->pos_abs() ), "vehicle_split" );
            }
        }
        if( !split_log.empty() ) {
            if( veh_self.world() != nullptr && veh_self.world()->events() != nullptr ) {
                veh_self.world()->events()->publish_mutation_log( split_log );
            }
        }
    }
    return did_split;
}

/**
 * Refreshes all caches and refinds all parts. Used after the vehicle has had a part added or removed.
 * Makes indices of different part types so they're easy to find. Also calculates power drain.
 */
void vehicle::refresh( const bool remove_fakes )
{
    if( no_refresh ) {
        return;
    }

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
    check_environmental_effects = true;
    insides_dirty = true;
    zones_dirty = true;
    coeff_air_dirty = true;
    ccb::domains::vehicles::kinematics::invalidate_mass( *this );
    occupied_cache_pos = tripoint_abs_ms::invalid;
    refresh_active_item_cache();
}
