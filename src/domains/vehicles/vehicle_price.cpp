#include "domains/vehicles/vehicle_price.h"

#include <set>

#include "domains/systems/calendar.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/item_combat_ops.h"

int vehicle_part_base_price( const vehicle &veh, const bool post_cataclysm )
{
    int result = 0;
    for( const vpart_reference &reference : veh.get_all_parts() ) {
        const vehicle_part &part = reference.part();
        if( !part.removed ) {
            result += ccb::domains::items::price_no_contents( part.get_base(),  post_cataclysm );
        }
    }
    return result;
}

namespace
{

std::set<itype_id> liquid_engine_fuels()
{
    std::set<itype_id> result;
    for( const vpart_info &part : vehicles::parts::get_all() ) {
        if( !part.engine_info ) {
            continue;
        }
        for( const itype_id &fuel_id : part.engine_info->fuel_opts ) {
            if( fuel_id.is_null() || !fuel_id.is_valid() ) {
                continue;
            }
            const item fuel( fuel_id, calendar::turn_zero, 1 );
            if( fuel.made_of( phase_id::LIQUID ) ) {
                result.insert( fuel_id );
            }
        }
    }
    return result;
}

} // namespace

int vehicle_tank_fuel_price_postapoc( const vehicle &veh )
{
    const std::set<itype_id> engine_fuels = liquid_engine_fuels();
    int result = 0;
    for( const vpart_reference &reference :
         veh.get_any_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
        const vehicle_part &part = reference.part();
        if( part.has_flag( vp_flag::carried_flag ) || part.ammo_remaining() <= 0 ) {
            continue;
        }
        const itype_id fuel_id = part.ammo_current();
        if( engine_fuels.count( fuel_id ) == 0 ) {
            continue;
        }
        result += ccb::domains::items::price_no_contents( item( fuel_id, calendar::turn_zero,
                        part.ammo_remaining() ),  true );
    }
    return result;
}
