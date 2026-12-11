#include "domains/vehicles/vehicle_uid.h"

#include <ostream>

#include "domains/systems/json.h"
#include "sim/world/world_runtime.h"

int64_t generate_next_vehicle_uid( const ccb::sim::WorldRuntime *world )
{
    return world != nullptr ? world->assign_vehicle_uid() : 0;
}

void vehicle_uid::serialize( JsonOut &jsout ) const
{
    jsout.write( value );
}

void vehicle_uid::deserialize( int64_t i )
{
    value = i;
}

std::ostream &operator<<( std::ostream &o, const vehicle_uid &id )
{
    return o << id.get_value();
}
