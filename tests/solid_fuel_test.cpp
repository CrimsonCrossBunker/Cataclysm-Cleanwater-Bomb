#include <cstddef>
#include <sstream>
#include <string>

#include "legacy_frontends/imgui/cata_imgui.h" // Select TUI before the UI-test guards.

#if defined(TILES)
    #include "legacy_frontends/curses/cursesdef.h"
    #include "legacy_frontends/curses/cursesport.h"
    #include "legacy_frontends/menus/vehicle_ui.h"
#endif

#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const itype_id itype_battery( "battery" );
static const itype_id itype_charcoal( "charcoal" );
static const itype_id itype_coal_lump( "coal_lump" );
static const itype_id itype_fuel_bunker( "fuel_bunker" );

static const vpart_id vpart_engine_steam_makeshift( "engine_steam_makeshift" );
static const vpart_id vpart_engine_steam_medium( "engine_steam_medium" );
static const vpart_id vpart_engine_steam_small( "engine_steam_small" );
static const vpart_id vpart_frame( "frame" );
static const vpart_id vpart_fuel_bunker( "fuel_bunker" );
static const vpart_id vpart_small_storage_battery( "small_storage_battery" );

static const vproto_id vehicle_prototype_none( "none" );

TEST_CASE( "solid_fuel_bunker_uses_actual_fuel_volume", "[vehicle][fuel]" )
{
    const itype_id fuel = GENERATE( itype_charcoal, itype_coal_lump );
    CAPTURE( fuel );
    vehicle_part bunker( vpart_fuel_bunker, item( itype_fuel_bunker ) );
    const int charges = bunker.ammo_set( fuel );
    REQUIRE( charges > 0 );
    CHECK( ccb::domains::items::legacy_front( bunker.get_base() ).volume() == 50_liter );
    if( fuel == itype_charcoal ) {
        CHECK( charges == 10000 );
        CHECK( ccb::domains::items::legacy_front( bunker.get_base() ).weight() == 10400_gram );
    }
}

#if defined(TILES) && !defined(TUI)
TEST_CASE( "solid_fuel_bunker_part_details_show_actual_volume", "[vehicle][fuel][ui]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    map &here = get_map();
    const itype_id fuel = GENERATE( itype_charcoal, itype_coal_lump );
    const bool half_full = GENERATE( false, true );
    CAPTURE( fuel, half_full );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, tripoint_bub_ms( 60, 60, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 *veh, here, point_rel_ms::zero, vpart_frame ) >= 0 );
    const int bunker = ccb::domains::vehicles::topology::install_part(
                           *veh, here, point_rel_ms::zero, vpart_fuel_bunker );
    REQUIRE( bunker >= 0 );
    const int full = veh->part( bunker ).ammo_set( fuel );
    REQUIRE( full > 0 );
    if( half_full ) {
        REQUIRE( veh->part( bunker ).ammo_set( fuel, full / 2 ) == full / 2 );
    }

    const catacurses::window win = catacurses::newwin( 4, 80, point::zero );
    REQUIRE( static_cast<bool>( win ) );
    vehicle_ui::print_part_list( *veh, win, 0, 4, 80, bunker, -1, true );
    const cata_cursesport::WINDOW *buffer = win.get<cata_cursesport::WINDOW>();
    std::string rendered;
    for( const cata_cursesport::curseline &line : buffer->line ) {
        for( const cata_cursesport::cursecell &cell : line.chars ) {
            rendered += cell.ch;
        }
    }
    CHECK( rendered.find( half_full ? "25.0L" : "50.0L" ) != std::string::npos );
}
#endif

TEST_CASE( "steam_engines_do_not_collect_unserved_fuel_demand", "[vehicle][fuel]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    map &here = get_map();
    const vpart_id engine_type = GENERATE( vpart_engine_steam_makeshift,
                                           vpart_engine_steam_small,
                                           vpart_engine_steam_medium );
    CAPTURE( engine_type );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, tripoint_bub_ms( 60, 60, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) >= 0 );
    const int battery = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_small_storage_battery );
    REQUIRE( battery >= 0 );
    REQUIRE( veh->part( battery ).ammo_set( itype_battery, 1000 ) > 0 );
    int engine = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, engine_type );
    REQUIRE( engine >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms( 1, 0 ), vpart_frame ) >= 0 );
    int bunker = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms( 1, 0 ), vpart_fuel_bunker );
    REQUIRE( bunker >= 0 );
    veh->part( engine ).enabled = true;
    veh->part( engine ).fuel_set( itype_charcoal );
    veh->part( bunker ).ammo_set( itype_charcoal );
    const int full = veh->fuel_left( here, itype_charcoal );
    REQUIRE( veh->start_engine( here, veh->part( engine ) ) );
    CHECK( veh->fuel_left( here, itype_charcoal ) == full );

    SECTION( "unserved demand after an exhausted fuel store" ) {
        veh->part( bunker ).ammo_set( itype_charcoal, 1 );
        for( int turn = 0; turn < 100; ++turn ) {
            ccb::domains::vehicles::fuel::consume_fuel( *(veh),  here, 1000, false );
        }
        REQUIRE( veh->fuel_left( here, itype_charcoal ) == 0 );
    }
    SECTION( "an_old_save_with_a_large_fuel_debt" ) {
        std::ostringstream saved;
        JsonOut out( saved );
        veh->serialize( out );
        std::string text = saved.str();
        const std::size_t begin = text.find( "\"fuel_remainder\"" );
        REQUIRE( begin != std::string::npos );
        const std::size_t end = text.find( '}', begin );
        REQUIRE( end != std::string::npos );
        text.replace( begin, end - begin + 1,
                      R"("fuel_remainder":{"charcoal":"-780000000 J"})" );
        JsonValue parsed = json_loader::from_string( text );
        JsonObject obj = parsed;
        veh->deserialize( obj );
        veh->refresh();
        engine = veh->part_with_feature( point_rel_ms::zero, "ENGINE", true );
        bunker = -1;
        for( const int fuel_index : veh->fuel_containers ) {
            if( veh->part( fuel_index ).mount == point_rel_ms( 1, 0 ) ) {
                REQUIRE( bunker == -1 );
                bunker = fuel_index;
            }
        }
        REQUIRE( engine >= 0 );
        REQUIRE( bunker >= 0 );
    }

    veh->part( bunker ).ammo_set( itype_charcoal );
    CAPTURE( engine_type, engine, bunker, veh->part( engine ).enabled,
             veh->part( engine ).damage_percent(), veh->part( engine ).fuel_current(),
             veh->fuel_left( here, itype_charcoal ) );
    REQUIRE( veh->start_engine( here, veh->part( engine ) ) );
    ccb::domains::vehicles::fuel::consume_fuel( *(veh),  here, 1000, false );
    const int consumed = full - veh->fuel_left( here, itype_charcoal );
    CHECK( consumed > 0 );
    // A one-second full-load burn costs fewer than 11 charcoal charges for
    // every steam engine; no historical demand may empty the 10000-charge bin.
    CHECK( consumed <= 11 );
}
