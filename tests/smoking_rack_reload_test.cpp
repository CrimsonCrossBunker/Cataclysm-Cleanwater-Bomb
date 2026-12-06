#include <sstream>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/crafting/smoking_rack.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapdata.h"
#include "domains/systems/type_id.h"
#include "domains/map/map_items_ops.h"

TEST_CASE( "smoking_rack_finishes_after_absence_and_item_reload", "[item][smoking][save]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    const bool metal = GENERATE( false, true );
    here.furn_set( pos, furn_str_id( metal ? "f_metal_smoking_rack_active" :
                                     "f_smoking_rack_active" ) );
    calendar::turn = calendar::turn_zero + 12_hours;
    item meat( itype_id( "meat" ), calendar::turn );
    meat.set_flag( flag_PROCESSING );
    const itype_id result = meat.get_comestible()->smoking_result;
    REQUIRE_FALSE( result.is_null() );
    here.add_item( pos, meat );
    item embers( itype_id( "fake_smoke_plume" ), calendar::turn );
    embers.item_counter = to_turns<int>( 6_hours );
    embers.activate();
    std::ostringstream saved;
    JsonOut out( saved );
    embers.serialize( out );
    item loaded;
    loaded.deserialize( json_loader::from_string( saved.str() ).get_object() );
    here.add_item( pos, loaded );
    calendar::turn += 3_days;
    ccb::domains::maps::process_items( here );
    CHECK( here.furn( pos ) == furn_str_id( metal ? "f_metal_smoking_rack" : "f_smoking_rack" ) );
    REQUIRE( here.i_at( pos ).size() == 1 );
    CHECK( here.i_at( pos ).only_item().typeId() == result );
}

TEST_CASE( "smoking_rack_without_embers_can_be_relit", "[item][smoking][save]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    const bool metal = GENERATE( false, true );
    const furn_str_id active( metal ? "f_metal_smoking_rack_active" : "f_smoking_rack_active" );
    here.furn_set( pos, active );
    item meat( itype_id( "meat" ), calendar::turn );
    meat.set_flag( flag_PROCESSING );
    here.add_item( pos, meat );
    // Missing, inactive and live embers are distinct saved states.
    const int timer_state = GENERATE( -1, 0, 1 );
    const bool has_timer = timer_state == 1;
    if( timer_state >= 0 ) {
        item embers( itype_id( "fake_smoke_plume" ), calendar::turn );
        if( has_timer ) {
            embers.activate();
        }
        embers.item_counter = to_turns<int>( 6_hours );
        here.add_item( pos, embers );
    }
    smoking_rack::reconcile( here, pos );
    CHECK( ( here.furn( pos ) == active ) == has_timer );
    CHECK( here.i_at( pos ).begin()->typeId() == itype_id( "meat" ) );
    CHECK( here.i_at( pos ).begin()->has_flag( flag_PROCESSING ) == has_timer );
    CHECK( here.i_at( pos ).size() == ( has_timer ? 2 : 1 ) );
}
