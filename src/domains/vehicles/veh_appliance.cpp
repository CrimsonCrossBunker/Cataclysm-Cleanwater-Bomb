#include "domains/vehicles/veh_appliance.h"

#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const itype_id itype_wall_wiring( "wall_wiring" );

static const vpart_id vpart_ap_standing_lamp( "ap_standing_lamp" );

static const vproto_id vehicle_prototype_none( "none" );

static const std::string flag_APPLIANCE( "APPLIANCE" );
static const std::string flag_WIRING( "WIRING" );
static const std::string flag_HALF_CIRCLE_LIGHT( "HALF_CIRCLE_LIGHT" );

vpart_id vpart_appliance_from_item( const itype_id &item_id )
{
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( vpi.base_item == item_id && vpi.has_flag( flag_APPLIANCE ) ) {
            return vpi.id;
        }
    }
    debugmsg( "item %s is not base item of any appliance!", item_id.c_str() );
    return vpart_ap_standing_lamp;
}

bool place_appliance( map &here, const tripoint_bub_ms &p, const vpart_id &vpart,
                      const Character &owner, const std::optional<item> &base,
                      std::optional<units::angle> direction )
{

    const vpart_info &vpinfo = vpart.obj();
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, p, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );

    if( !veh ) {
        debugmsg( "error constructing appliance" );
        return false;
    }

    veh->add_tag( flag_APPLIANCE );

    int partnum = -1;
    if( base ) {
        item copied = *base;
        if( vpinfo.base_item != copied.typeId() ) {
            // transform the deploying item into what it *should* be before storing it
            copied.convert( vpinfo.base_item );
        }
        partnum = ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                  vpart, std::move( copied ) );
    } else {
        partnum = ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                  vpart );
    }
    if( partnum == -1 ) {
        // unrecoverable, failed to be installed somehow
        here.destroy_vehicle( veh );
        return false;
    }
    veh->name = vpart->name();

    veh->last_update = calendar::now( here.world() );

    if( vpinfo.base_item == itype_wall_wiring ) {
        veh->add_tag( flag_WIRING );
    }

    // Update the vehicle cache immediately,
    // or the appliance will be invisible for the first couple of turns.
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );

    // Connect to any neighbouring appliances or wires once
    std::unordered_set<const vehicle *> connected_vehicles;
    for( const tripoint_bub_ms &trip : here.points_in_radius( p, 1 ) ) {
        const optional_vpart_position vp = here.veh_at( trip );
        if( !vp ) {
            continue;
        }
        vehicle &veh_target = vp->vehicle();
        if( veh_target.has_tag( flag_APPLIANCE ) ) {
            if( veh->is_powergrid() && veh_target.is_powergrid() &&
                ccb::domains::vehicles::topology::merge_appliance_into_grid( *( veh ),  &here, veh_target ) ) {
                ccb::sim::messages::push( here.world(),  _( "You merge it into the adjacent power grid." ) );
                continue;
            }
            if( connected_vehicles.find( &veh_target ) == connected_vehicles.end() ) {
                ccb::domains::vehicles::topology::connect( *( veh ),  &here, p, trip );
                connected_vehicles.insert( &veh_target );
            }
        }
    }
    ccb::domains::vehicles::topology::part_removal_cleanup( *( veh ),  here );

    // Make some lighting appliances directed
    if( vpinfo.has_flag( flag_HALF_CIRCLE_LIGHT ) && partnum != -1 ) {
        if( direction ) {
            veh->part( partnum ).direction = *direction;
        } else {
            ccb::sim::prompts::orient_vehicle_part( here, veh, vpinfo, partnum );
        }
    }
    veh->set_owner( owner );
    here.cache_state().appliance_power_dirty = true;
    ccb::domains::vehicles::sleep::wake_vehicle_grid( here, *veh, true );
    return true;
}
