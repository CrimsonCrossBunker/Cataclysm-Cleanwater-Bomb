#include "domains/items/item_uid.h"

#include <ostream>

#include "domains/systems/json.h"
#include "sim/world/world_runtime.h"

int64_t generate_next_item_uid( const ccb::sim::WorldRuntime *world )
{
    return world != nullptr ? world->assign_item_uid() : 0;
}

void item_uid::serialize( JsonOut &jsout ) const
{
    jsout.write( value );
}

void item_uid::deserialize( int64_t i )
{
    value = i;
}

std::ostream &operator<<( std::ostream &o, const item_uid &id )
{
    return o << id.get_value();
}
