#include <cstddef>
#include <functional>
#include <list>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "activities/player_activity.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_diving_flashlight_small_hipower( "diving_flashlight_small_hipower" );
static const itype_id itype_light_battery_cell( "light_battery_cell" );
static const itype_id itype_magazine_battery_medium_mod( "magazine_battery_medium_mod" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );

static const vproto_id vehicle_prototype_test_shopping_cart( "test_shopping_cart" );

static void finish_toolmod_installation( avatar &you, const item_location &tool,
        const item_location &mod )
{
    toolmod_add_activity_actor actor( 1_minutes, tool, mod );
    player_activity activity;
    actor.finish( activity, you );
}

TEST_CASE( "activating_installed_toolmod_does_not_obtain_it", "[item][toolmod][regression]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    map &here = get_map();
    REQUIRE( you.wear_item( item( itype_backpack ) ).has_value() );
    const bool explicit_method = GENERATE( false, true );
    item_location tool;

    SECTION( "carried_tool" ) {
        tool = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    }
    SECTION( "ground_tool" ) {
        tool = item_location( map_cursor( here, you.pos_bub() ),
                              &here.add_item( you.pos_bub(), item( itype_diving_flashlight_small_hipower ) ) );
    }
    SECTION( "vehicle_cargo_tool" ) {
        const tripoint_bub_ms vehicle_pos = you.pos_bub() + tripoint::east;
        REQUIRE( here.add_vehicle( vehicle_prototype_test_shopping_cart, vehicle_pos, 0_degrees,
                                   0, veh_spawn_status::UNDAMAGED ) );
        const std::optional<vpart_reference> cargo = here.veh_at( here.get_abs( vehicle_pos ) ).cargo();
        REQUIRE( cargo );
        const std::optional<vehicle_stack::iterator> added = cargo->vehicle().add_item(
                    here, cargo->part(), item( itype_diving_flashlight_small_hipower ) );
        REQUIRE( added );
        tool = item_location( vehicle_cursor( cargo->vehicle(), cargo->part_index() ), & **added );
    }

    REQUIRE( tool );
    REQUIRE( tool->put_in( item( itype_magazine_battery_medium_mod ), pocket_type::MOD ).success() );
    REQUIRE( tool->put_in( item( itype_medium_battery_cell ), pocket_type::MAGAZINE_WELL ).success() );
    item *installed = ccb::domains::items::toolmods( *tool ).front();
    item *battery = ccb::domains::items::magazine_current( *tool );
    REQUIRE( battery );
    battery->ammo_set( battery->ammo_default(), 20 );
    const int charges = battery->ammo_remaining();
    REQUIRE( charges > 0 );
    const std::set<itype_id> batteries = ccb::domains::items::magazine_compatible( *tool );
    item_location mod( tool, installed );
    const std::string method = explicit_method ? "TOOLMOD_ATTACH" : "";
    const int moves = you.get_moves();

    avatar_action::use_item( you, mod, method );

    REQUIRE( mod );
    REQUIRE( mod.has_parent() );
    CHECK( mod.parent_item() == tool );
    CHECK( mod.get_item() == installed );
    REQUIRE( ccb::domains::items::toolmods( *tool ).size() == 1 );
    CHECK( ccb::domains::items::toolmods( *tool ).front() == installed );
    CHECK( ccb::domains::items::magazine_compatible( *tool ) == batteries );
    CHECK( ccb::domains::items::magazine_current( *tool ) == battery );
    CHECK( battery->ammo_remaining() == charges );
    CHECK( you.get_moves() == moves );
    CHECK_FALSE( you.mind().activity );
}

TEST_CASE( "installed_toolmod_cannot_be_reused", "[item][toolmod][activity][regression]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    map &here = get_map();
    const bool on_map = GENERATE( false, true );
    item_location first = on_map ?
                          item_location( map_cursor( here, you.pos_bub() ),
                                         &here.add_item( you.pos_bub(), item( itype_diving_flashlight_small_hipower ) ) ) :
                          you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location second = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    REQUIRE( first->put_in( item( itype_magazine_battery_medium_mod ), pocket_type::MOD ).success() );
    item *installed = ccb::domains::items::toolmods( *first ).front();
    item_location mod( first, installed );
    if( GENERATE( false, true ) ) {
        mod = on_map ? item_location( map_cursor( here, you.pos_bub() ), installed ) :
              item_location( you, installed );
    }
    const std::set<itype_id> first_batteries = ccb::domains::items::magazine_compatible( *first );
    const std::set<itype_id> second_batteries = ccb::domains::items::magazine_compatible( *second );

    finish_toolmod_installation( you, second, mod );

    REQUIRE( ccb::domains::items::toolmods( *first ).size() == 1 );
    CHECK( ccb::domains::items::toolmods( *first ).front() == installed );
    CHECK( ccb::domains::items::magazine_compatible( *first ) == first_batteries );
    CHECK( ccb::domains::items::toolmods( *second ).empty() );
    CHECK( ccb::domains::items::magazine_compatible( *second ) == second_batteries );

    ccb::domains::character::toolmod_add( you, second, mod );
    CHECK_FALSE( you.mind().activity );
    if( !on_map ) {
        CHECK_FALSE( iuse::toolmod_attach( &you, installed, you.pos_bub() ).has_value() );
    }
}

TEST_CASE( "toolmod_installation_revalidates_target", "[item][toolmod][activity][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location tool = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location mod = you.i_add( item( itype_magazine_battery_medium_mod ) );
    mod->set_var( "toolmod_test", "original" );
    toolmod_add_activity_actor actor( 1_minutes, tool, mod );
    player_activity activity;

    SECTION( "battery_inserted_during_installation" ) {
        REQUIRE( tool->put_in( item( itype_light_battery_cell ), pocket_type::MAGAZINE_WELL ).success() );
    }
    SECTION( "another_mod_installed_during_installation" ) {
        REQUIRE( tool->put_in( item( itype_magazine_battery_medium_mod ), pocket_type::MOD ).success() );
    }
    SECTION( "target_no_longer_a_tool" ) {
        tool->convert( itype_light_battery_cell );
    }
    SECTION( "source_no_longer_a_toolmod" ) {
        mod->convert( itype_light_battery_cell );
    }
    const std::set<itype_id> batteries = ccb::domains::items::magazine_compatible( *tool );
    const std::size_t mod_count = ccb::domains::items::toolmods( *tool ).size();

    actor.finish( activity, you );

    REQUIRE( mod );
    CHECK( mod->get_var( "toolmod_test" ) == "original" );
    CHECK( ccb::domains::items::toolmods( *tool ).size() == mod_count );
    CHECK( ccb::domains::items::magazine_compatible( *tool ) == batteries );
}

TEST_CASE( "loose_toolmod_can_be_removed_and_reinstalled", "[item][toolmod][activity][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location first = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location second = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location backpack = you.i_add( item( itype_backpack ) );
    item loose_mod( itype_magazine_battery_medium_mod );
    loose_mod.set_var( "toolmod_test", "original" );
    REQUIRE( backpack->put_in( loose_mod, pocket_type::CONTAINER ).success() );
    item_location mod( backpack, ccb::domains::items::all_items_container_top( *backpack ).front() );
    const std::set<itype_id> base_batteries = ccb::domains::items::magazine_compatible( *first );

    ccb::domains::character::toolmod_add( you, first, mod );
    REQUIRE( you.mind().activity );
    you.mind().activity.actor->finish( you.mind().activity, you );

    REQUIRE( ccb::domains::items::toolmods( *first ).size() == 1 );
    CHECK( ccb::domains::items::all_items_container_top( *backpack ).empty() );
    CHECK( ccb::domains::items::can_reload_with( *first, item( itype_medium_battery_cell ), true ) );
    CHECK_FALSE( ccb::domains::items::can_reload_with( *first, item( itype_light_battery_cell ), true ) );
    item *installed = ccb::domains::items::toolmods( *first ).front();
    CHECK( installed->get_var( "toolmod_test" ) == "original" );
    item removed = first->remove_item( *installed );
    first->on_contents_changed();
    REQUIRE( ccb::domains::items::toolmods( *first ).empty() );
    CHECK( ccb::domains::items::magazine_compatible( *first ) == base_batteries );
    item_location detached = you.i_add( removed );

    finish_toolmod_installation( you, second, detached );

    REQUIRE( ccb::domains::items::toolmods( *second ).size() == 1 );
    CHECK( ccb::domains::items::toolmods( *second ).front()->get_var( "toolmod_test" ) == "original" );
    CHECK( ccb::domains::items::magazine_compatible( *first ) == base_batteries );
    CHECK( ccb::domains::items::can_reload_with( *second, item( itype_medium_battery_cell ), true ) );
}

TEST_CASE( "recursive_toolmod_removal_restores_battery_well",
           "[item][toolmod][pocket][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location tool = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    const std::set<itype_id> base_batteries = ccb::domains::items::magazine_compatible( *tool );
    REQUIRE( tool->put_in( item( itype_magazine_battery_medium_mod ), pocket_type::MOD ).success() );
    item *mod = ccb::domains::items::toolmods( *tool ).front();
    const bool with_battery = GENERATE( false, true );
    int battery_charges = 0;
    if( with_battery ) {
        item battery( itype_medium_battery_cell );
        battery.ammo_set( battery.ammo_default(), 123 );
        battery_charges = battery.ammo_remaining();
        REQUIRE( battery_charges > 0 );
        battery.set_var( "toolmod_test", "preserved_battery" );
        REQUIRE( tool->put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    }

    item removed = you.remove_item( *mod );

    CHECK( removed.typeId() == itype_magazine_battery_medium_mod );
    CHECK( ccb::domains::items::toolmods( *tool ).empty() );
    CHECK( ccb::domains::items::magazine_compatible( *tool ) == base_batteries );
    CHECK( ccb::domains::items::can_reload_with( *tool, item( itype_light_battery_cell ), true ) );
    CHECK_FALSE( ccb::domains::items::can_reload_with( *tool, item( itype_medium_battery_cell ), true ) );
    if( with_battery ) {
        const auto migrated = tool->all_items_top( pocket_type::MIGRATION );
        REQUIRE( migrated.size() == 1 );
        CHECK( migrated.front()->typeId() == itype_medium_battery_cell );
        CHECK( migrated.front()->get_var( "toolmod_test" ) == "preserved_battery" );
        CHECK( migrated.front()->ammo_remaining() == battery_charges );
    }

    std::ostringstream stream;
    JsonOut json( stream );
    tool->serialize( json );
    item restored;
    restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
    CHECK( ccb::domains::items::toolmods( restored ).empty() );
    CHECK( ccb::domains::items::magazine_compatible( restored ) == base_batteries );
}

TEST_CASE( "toolmod_installation_rejects_missing_locations",
           "[item][toolmod][activity][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location tool = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location mod = you.i_add( item( itype_magazine_battery_medium_mod ) );
    const bool missing_tool = GENERATE( false, true );
    const std::string diagnostic = capture_debugmsg_during( [&]() {
        ccb::domains::character::toolmod_add( you, missing_tool ? item_location::nowhere : tool,
                                              missing_tool ? mod : item_location::nowhere );
    } );
    CHECK_THAT( diagnostic, Catch::Matchers::Contains( "mod/tool not available" ) );
    CHECK_FALSE( you.mind().activity );
    CHECK( ccb::domains::items::toolmods( *tool ).empty() );
    CHECK( mod );
}

TEST_CASE( "toolmod_activity_handles_disappearing_items", "[item][toolmod][activity][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location tool = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location mod = you.i_add( item( itype_magazine_battery_medium_mod ) );
    toolmod_add_activity_actor actor( 1_minutes, tool, mod );
    player_activity activity;
    const bool remove_tool = GENERATE( false, true );
    if( remove_tool ) {
        tool.remove_item();
    } else {
        mod.remove_item();
    }

    const std::string diagnostic = capture_debugmsg_during( [&]() {
        actor.finish( activity, you );
    } );

    CHECK_THAT( diagnostic, Catch::Matchers::Contains( "lost target tool or toolmod" ) );
    if( remove_tool ) {
        CHECK( mod );
    } else {
        CHECK( ccb::domains::items::toolmods( *tool ).empty() );
    }
}

TEST_CASE( "failed_toolmod_insertion_preserves_source", "[item][toolmod][activity][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location tool = you.i_add( item( itype_diving_flashlight_small_hipower ) );
    item_location mod = you.i_add( item( itype_magazine_battery_medium_mod ) );
    mod->set_var( "toolmod_test", "original" );
    tool->get_contents() = item_contents();

    const std::string diagnostic = capture_debugmsg_during( [&]() {
        finish_toolmod_installation( you, tool, mod );
    } );

    CHECK_THAT( diagnostic, Catch::Matchers::Contains( "pocket with type (MOD) not found" ) );
    REQUIRE( mod );
    CHECK( mod->get_var( "toolmod_test" ) == "original" );
    CHECK( ccb::domains::items::toolmods( *tool ).empty() );
}
