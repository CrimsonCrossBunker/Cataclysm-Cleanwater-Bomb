#include "domains/systems/ordered_static_globals.h"

#include "domains/items/ammo_effect.h"
#include "domains/worldgen/city.h"
#include "domains/map/field_type.h"

void ordered_static_globals()
{
    get_city_factory();
    get_all_field_types();
    get_all_ammo_effects();
}
