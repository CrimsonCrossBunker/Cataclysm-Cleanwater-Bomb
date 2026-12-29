#include "domains/vehicles/vehicle_control.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "protocol/handles.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::vehicle_split;

static const itype_id itype_wall_wiring( "wall_wiring" );

bool ccb::domains::vehicles::topology::find_and_split_vehicles( vehicle &veh_self, map &here,
        std::set<int> exclude )
{
    const std::vector<std::vector<int>> all_vehicles = veh_self.is_subtile()
                                     ? ccb::domains::vehicles::subtile::find_subtile_split_components( veh_self, exclude )
                                     : build_vehicle_topology_graph( veh_self ).find_split_components( exclude );

    if( !all_vehicles.empty() ) {
        const std::vector<vehicle *> null_vehicles( all_vehicles.size(), nullptr );
        const std::vector<std::vector<point_rel_ms>> null_mounts( all_vehicles.size(),
                std::vector<point_rel_ms>() );
        std::vector<vehicle *> mark_wreckage { ( &veh_self ) };
        if( split_vehicles( veh_self, here, all_vehicles, null_vehicles, null_mounts, &mark_wreckage ) ) {
            for( vehicle *veh : mark_wreckage ) {
                if( !veh->has_tag( flag_APPLIANCE ) ) { // Appliances don't turn into wrecks when split
                    veh->add_tag( "wreckage" ); // wreckages don't get fake parts added
                }
            }
            shift_parts( veh_self, here, point_rel_ms::zero ); // update the active cache
            return true;
        }
    }
    return false;
}

void ccb::domains::vehicles::topology::relocate_passengers( const vehicle &veh_self,
        const std::vector<Character *> &passengers )
{
    const auto boardables = veh_self.get_avail_parts( "BOARDABLE" );
    for( Character *passenger : passengers ) {
        for( const vpart_reference &vp : boardables ) {
            if( vp.part().passenger_id != passenger->getID() ) {
                continue;
            }
            const tripoint_abs_ms old_abs = passenger->pos_abs();
            passenger->setpos( vp.pos_abs() );
            npc *const rider_npc = passenger->as_npc();
            if( rider_npc == nullptr ) {
                continue;
            }
            const tripoint_abs_ms new_abs = rider_npc->pos_abs();
            if( rider_npc->is_guarding() ||
                ( rider_npc->guard_pos && *rider_npc->guard_pos == old_abs ) ) {
                rider_npc->set_guard_pos( new_abs );
                rider_npc->goal = rider_npc->pos_abs_omt();
            } else if( const std::optional<tripoint_abs_ms> ai_gp = rider_npc->get_ai_guard_pos();
                       ai_gp && *ai_gp == old_abs ) {
                rider_npc->set_ai_guard_pos( new_abs );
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
        const vpart_info &vpi_sp = veh_self.parts[sp].info();
        if( veh_self.parts[sp].mount_level < veh_self.parts[split_part0].mount_level &&
            vpi_sp.location == vpart_location_structure && !vpi_sp.has_flag( "PROTRUSION" ) ) {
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
    // An empty vehicle starts on the tile grid, but transferred mounts keep their source units.
    new_vehicle->grid_scale = veh_self.grid_scale;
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
        if( !split_mounts.empty() && new_part < split_mounts.size() ) {
            new_mount = split_mounts[ new_part ];
        } else {
            new_mount -= mnt_offset;
        }

        Character *passenger = nullptr;
        // Unboard any entities standing on any transferred part
        if( vpi_mov.has_flag( VPFLAG_BOARDABLE ) || vp_mov.has_flag( vp_flag::passenger_flag ) ) {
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
        transferred.has_fake = false;
        transferred.fake_part_at = -1;
        transferred.is_fake = false;
        transferred.is_active_fake = false;
        transferred.fake_part_to = -1;
        transferred.fake_protrusion_on = -1;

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

} // namespace

bool ccb::domains::vehicles::topology::split_vehicles( vehicle &veh_self, map &here,
        const std::vector<std::vector<int>> &new_vehs, const std::vector<vehicle *> &new_vehicles,
        const std::vector<std::vector<point_rel_ms>> &new_mounts, std::vector<vehicle *> *added_vehicles )
{
    bool did_split = false;
    bool from_powergrid = veh_self.is_powergrid();
    std::vector<vehicle *> split_targets;
    for( size_t i = 0; i < new_vehs.size(); i++ ) {
        const std::vector<int> &split_parts = new_vehs[ i ];
        if( split_parts.empty() ) {
            continue;
        }
        const std::vector<point_rel_ms> empty_mounts;
        const std::vector<point_rel_ms> &split_mounts =
            i < new_mounts.size() ? new_mounts[ i ] : empty_mounts;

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
        did_split = true;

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
        const auto to_wc = []( const tripoint_abs_ms & p ) {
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
