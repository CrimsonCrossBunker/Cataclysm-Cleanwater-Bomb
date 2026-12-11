#include <cstdint>
#include <string>

#include "cata_catch.h"
#include "item.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/item_firearm_ops.h"

static const itype_id itype_battery( "battery" );
static const itype_id itype_gasoline( "gasoline" );

TEST_CASE( "Fuel_energy", "[energy]" )
{
    item battery( itype_battery );
    item gasoline( itype_gasoline );

    const int64_t gasoline_per_charge = units::to_millijoule( 34200_J );
    const int64_t battery_per_charge = units::to_millijoule( 1_kJ );

    SECTION( "Energy of 1 unit" ) {
        battery.charges = 1;
        gasoline.charges = 1;

        CHECK( units::to_millijoule( ccb::domains::items::fuel_energy( gasoline ) ) == gasoline_per_charge );
        CHECK( units::to_millijoule( ccb::domains::items::fuel_energy( battery ) ) == battery_per_charge );
    }

    SECTION( "Energy of 200 units" ) {
        battery.charges = 200;
        gasoline.charges = 200;

        CHECK( units::to_millijoule( ccb::domains::items::fuel_energy( gasoline ) ) == gasoline_per_charge );
        CHECK( units::to_millijoule( ccb::domains::items::fuel_energy( battery ) ) == battery_per_charge );
    }
}
