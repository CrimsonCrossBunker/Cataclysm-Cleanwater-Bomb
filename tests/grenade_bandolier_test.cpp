#include <stddef.h>
#include <string>

#include "cata_catch.h"
#include "item.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_pockets_ops.h"

TEST_CASE( "large_grenade_bandoliers_hold_molotovs", "[item][pocket][bandolier][upstream_ports]" )
{
    const std::string bandolier_id = GENERATE( "bandolier_pipebomb", "bandolier_pipebomb_xs",
                                     "bandolier_pipebomb_xl" );
    const std::string grenade_id = GENERATE( "molotov", "gelled_molotov" );
    const int capacity = bandolier_id == "bandolier_pipebomb_xs" ? 3 :
                         bandolier_id == "bandolier_pipebomb_xl" ? 7 : 5;
    item bandolier{ itype_id( bandolier_id ) };
    const item grenade{ itype_id( grenade_id ) };
    CAPTURE( bandolier_id, grenade_id, capacity );
    for( int i = 0; i < capacity; ++i ) {
        REQUIRE( ccb::domains::items::can_contain( bandolier,  grenade ).success() );
        REQUIRE( bandolier.put_in( grenade, pocket_type::CONTAINER ).success() );
    }
    CHECK_FALSE( ccb::domains::items::can_contain( bandolier,  grenade ).success() );
    CHECK( ccb::domains::items::num_item_stacks( bandolier ) == static_cast<size_t>( capacity ) );
}
