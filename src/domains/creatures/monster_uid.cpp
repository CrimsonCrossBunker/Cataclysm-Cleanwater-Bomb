#include "domains/creatures/monster_uid.h"

#include <ostream>

#include "domains/systems/json.h"
#include "sim/world/world_runtime.h"

int64_t generate_next_monster_uid( const ccb::sim::WorldRuntime *world )
{
    return world != nullptr ? world->assign_monster_uid() : 0;
}

void monster_uid::serialize( JsonOut &jsout ) const
{
    jsout.write( value );
}

void monster_uid::deserialize( int64_t i )
{
    value = i;
}

std::ostream &operator<<( std::ostream &o, const monster_uid &id )
{
    return o << id.get_value();
}
