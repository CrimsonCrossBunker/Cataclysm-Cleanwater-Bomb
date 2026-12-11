#include <array>
#include <functional>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_utility.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "item.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"

static const requirement_id requirement_smelting_standard( "smelting_standard" );

TEST_CASE( "smelting_requires_each_tool_group", "[requirements][smelting][upstream_ports]" )
{
    const bool alternatives = GENERATE( false, true );
    const int missing = GENERATE( -1, 0, 1, 2, 3 );
    const std::array<itype_id, 4> tools = alternatives ?
                                          std::array<itype_id, 4> { itype_id( "oxy_torch" ), itype_id( "crucible_clay" ),
                                              itype_id( "metalworking_tongs_bronze" ), itype_id( "casting_mold" )
                                                                  } :
                                          std::array<itype_id, 4> { itype_id( "oxy_torch" ), itype_id( "crucible" ),
                                                  itype_id( "metalworking_tongs" ), itype_id( "casting_mold" )
                                                                  };
    temp_crafting_inventory inv;
    for( int i = 0; i < 4; ++i ) {
        if( i != missing ) {
            item tool( tools[i], calendar::turn );
            if( i == 0 ) {
                item tank( itype_id( "tinyweldtank" ) );
                tank.ammo_set( itype_id( "oxyacetylene" ), 100 );
                REQUIRE( tool.put_in( tank, pocket_type::MAGAZINE_WELL ).success() );
                REQUIRE( tool.ammo_remaining() == 100 );
            }
            inv.add_item_copy( tool );
        }
    }
    CAPTURE( alternatives, missing );
    CHECK( requirement_smelting_standard->can_make_with_inventory(
               nullptr, inv, return_true<item> ) == ( missing == -1 ) );
}

TEST_CASE( "a_crucible_alone_is_not_a_smelting_toolset",
           "[requirements][smelting][upstream_ports]" )
{
    temp_crafting_inventory inv;
    inv.add_item_copy( item( itype_id( "crucible" ) ) );
    CHECK_FALSE( requirement_smelting_standard->can_make_with_inventory(
                     nullptr, inv, return_true<item> ) );
}
