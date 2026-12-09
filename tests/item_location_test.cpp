#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_jeans( "jeans" );
static const itype_id itype_tshirt( "tshirt" );
static const vproto_id vehicle_prototype_bicycle( "bicycle" );
static const vproto_id vehicle_prototype_car( "car" );

TEST_CASE( "item_location_can_maintain_reference_despite_item_removal", "[item][item_location]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );
    m.add_item( pos, item( itype_jeans ) );
    m.add_item( pos, item( itype_jeans ) );
    m.add_item( pos, item( itype_tshirt ) );
    m.add_item( pos, item( itype_jeans ) );
    m.add_item( pos, item( itype_jeans ) );
    map_cursor cursor( m, pos );
    item *tshirt = nullptr;
    cursor.visit_items( [&tshirt]( item * i, item * ) {
        if( i->typeId() == itype_tshirt ) {
            tshirt = i;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    REQUIRE( tshirt != nullptr );
    item_location item_loc( cursor, tshirt );
    REQUIRE( item_loc->typeId() == itype_tshirt );
    for( int j = 0; j < 4; ++j ) {
        // Delete up to 4 random jeans
        map_stack stack = m.i_at( pos );
        REQUIRE( !stack.empty() );
        item *i = &random_entry_opt( stack )->get();
        if( i->typeId() == itype_jeans ) {
            m.i_rem( pos, i );
        }
    }
    CAPTURE( m.i_at( pos ) );
    REQUIRE( item_loc );
    CHECK( item_loc->typeId() == itype_tshirt );
}

TEST_CASE( "item_location_doesnt_return_stale_map_item", "[item][item_location]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );
    m.add_item( pos, item( itype_tshirt ) );
    item_location item_loc( map_cursor( m, pos ), &m.i_at( pos ).only_item() );
    REQUIRE( item_loc->typeId() == itype_tshirt );
    m.i_rem( pos, &*item_loc );
    m.add_item( pos, item( itype_jeans ) );
    CHECK( !item_loc );
}

TEST_CASE( "item_in_container", "[item][item_location]" )
{
    Character &dummy = get_player_character();
    clear_avatar();
    item_location backpack = dummy.i_add( item( itype_backpack ) );
    item jeans( itype_jeans );

    REQUIRE( dummy.has_item( *backpack ) );

    backpack->put_in( jeans, pocket_type::CONTAINER );

    item_location backpack_loc( dummy, & **dummy.wear_item( *backpack ) );

    REQUIRE( dummy.has_item( *backpack_loc ) );

    item_location jeans_loc( backpack_loc, &backpack_loc->only_item() );

    REQUIRE( backpack_loc.where() == item_location::type::character );
    REQUIRE( jeans_loc.where() == item_location::type::container );
    const int obtain_cost_calculation = ccb::domains::character::item_handling_cost( dummy,  *jeans_loc, true,
                                        ccb::domains::items::obtain_cost( *(backpack_loc),  *jeans_loc ) );
    CHECK( obtain_cost_calculation == jeans_loc.obtain_cost( dummy ) );

    CHECK( jeans_loc.parent_item() == backpack_loc );
}

// Helper: serialize an item_location to a JSON string
static std::string serialize_item_location( const item_location &loc )
{
    std::ostringstream os;
    JsonOut jsout( os );
    loc.serialize( jsout );
    return os.str();
}

// Helper: deserialize an item_location from a JSON string
static item_location deserialize_item_location( const std::string &json_str )
{
    item_location loc;
    JsonValue jv = json_loader::from_string( json_str );
    JsonObject jo = jv;
    loc.deserialize( jo, &g->runtime() );
    return loc;
}

TEST_CASE( "items_get_unique_uids", "[item][item_uid]" )
{
    item a( itype_jeans, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    item b( itype_jeans, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    item c( itype_tshirt, calendar::turn, item::default_charges_tag{}, &g->runtime() );

    CHECK( a.uid().is_valid() );
    CHECK( b.uid().is_valid() );
    CHECK( c.uid().is_valid() );

    CHECK( a.uid().get_value() != b.uid().get_value() );
    CHECK( a.uid().get_value() != c.uid().get_value() );
    CHECK( b.uid().get_value() != c.uid().get_value() );

    // Default-constructed item has invalid UID
    item null_item;
    CHECK_FALSE( null_item.uid().is_valid() );
}

TEST_CASE( "item_copies_get_new_uids", "[item][item_uid]" )
{
    item a( itype_jeans, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    int64_t a_uid = a.uid().get_value();
    REQUIRE( a.uid().is_valid() );

    // Copy construction - NOLINT: b is intentionally a copy, not const, to test uid semantics
    item b( a ); // NOLINT(performance-unnecessary-copy-initialization)
    CHECK( b.uid().is_valid() );
    CHECK( b.uid().get_value() != a_uid );
    // Original unchanged
    CHECK( a.uid().get_value() == a_uid );

    // Copy assignment
    item c( itype_tshirt, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    int64_t c_old_uid = c.uid().get_value();
    c = a;
    CHECK( c.uid().is_valid() );
    CHECK( c.uid().get_value() != a_uid );
    CHECK( c.uid().get_value() != c_old_uid );
}

TEST_CASE( "item_uid_survives_serialization", "[item][item_uid]" )
{
    item original( itype_jeans, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    REQUIRE( original.uid().is_valid() );
    int64_t original_uid = original.uid().get_value();

    // Serialize
    std::ostringstream os;
    JsonOut jsout( os );
    original.serialize( jsout );
    std::string json_str = os.str();

    // Deserialize
    item loaded;
    JsonValue jv = json_loader::from_string( json_str );
    JsonObject jo = jv;
    loaded.deserialize( jo );

    CHECK( loaded.uid().is_valid() );
    CHECK( loaded.uid().get_value() == original_uid );
}

TEST_CASE( "nested_item_uid_survives_parent_serialization", "[item][item_uid][save]" )
{
    item original( itype_backpack, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    original.put_in( item( itype_tshirt, calendar::turn, item::default_charges_tag{}, &g->runtime() ),
                     pocket_type::CONTAINER );
    const item *original_child = ccb::domains::items::all_items_container_top( original ).front();
    REQUIRE( original_child != nullptr );
    const int64_t original_child_uid = original_child->uid().get_value();

    std::ostringstream os;
    JsonOut jsout( os );
    original.serialize( jsout );

    item loaded;
    JsonValue jv = json_loader::from_string( os.str() );
    JsonObject jo = jv;
    loaded.deserialize( jo );

    const std::list<item *> loaded_children = ccb::domains::items::all_items_container_top( loaded );
    REQUIRE( loaded_children.size() == 1 );
    CHECK( loaded_children.front()->uid().get_value() == original_child_uid );
}

TEST_CASE( "item_location_in_container_waits_for_parent_to_load",
           "[item][item_location][item_uid][save]" )
{
    clear_map_without_vision();
    map &m = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Hand-craft an old-format location so the test is independent of map::add_item making
    // game-world copies with fresh UIDs.  Both parent and child are deliberately absent here.
    std::ostringstream os;
    JsonOut jsout( os );
    jsout.start_object();
    jsout.member( "idx", 0 );
    jsout.member( "type", "in_container" );
    jsout.member( "parent" );
    jsout.start_object();
    jsout.member( "type", "map" );
    jsout.member( "position", m.get_abs( pos ) );
    jsout.member( "idx", 0 );
    jsout.end_object();
    jsout.end_object();
    item_location loaded_location = deserialize_item_location( os.str() );

    // Activities can be read before their owning NPC or map item is installed in the game.
    item backpack( itype_backpack );
    backpack.put_in( item( itype_tshirt ), pocket_type::CONTAINER );
    m.add_item( pos, std::move( backpack ) );

    REQUIRE( loaded_location );
    CHECK( loaded_location->typeId() == itype_tshirt );
}

TEST_CASE( "item_location_in_container_survives_restack", "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Place a backpack on the ground with items inside
    item backpack_item( itype_backpack );
    item jeans1( itype_jeans );
    item tshirt( itype_tshirt );
    item jeans2( itype_jeans );
    backpack_item.put_in( jeans1, pocket_type::CONTAINER );
    backpack_item.put_in( tshirt, pocket_type::CONTAINER );
    backpack_item.put_in( jeans2, pocket_type::CONTAINER );

    m.add_item( pos, backpack_item );
    item &placed_backpack = m.i_at( pos ).only_item();

    // Find the tshirt inside the backpack
    item *tshirt_ptr = nullptr;
    for( item *it : ccb::domains::items::all_items_container_top( placed_backpack ) ) {
        if( it->typeId() == itype_tshirt ) {
            tshirt_ptr = it;
            break;
        }
    }
    REQUIRE( tshirt_ptr != nullptr );

    // Create item_location pointing to tshirt inside backpack
    item_location backpack_loc( map_cursor( m, pos ), &placed_backpack );
    item_location tshirt_loc( backpack_loc, tshirt_ptr );
    REQUIRE( tshirt_loc->typeId() == itype_tshirt );

    // Serialize
    std::string json_str = serialize_item_location( tshirt_loc );

    // Trigger restack (merges the two jeans, changing indices)
    for( item_pocket *pkt : ccb::domains::items::get_standard_pockets( placed_backpack ) ) {
        pkt->restack();
    }

    // Deserialize - should find tshirt by UID despite index shift
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}

TEST_CASE( "item_location_in_container_survives_removal", "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Place a backpack on the ground with items inside
    item backpack_item( itype_backpack );
    item jeans_a( itype_jeans );
    item tshirt( itype_tshirt );
    backpack_item.put_in( jeans_a, pocket_type::CONTAINER );
    backpack_item.put_in( tshirt, pocket_type::CONTAINER );

    m.add_item( pos, backpack_item );
    item &placed_backpack = m.i_at( pos ).only_item();

    // Find items
    item *tshirt_ptr = nullptr;
    item *jeans_ptr = nullptr;
    for( item *it : ccb::domains::items::all_items_container_top( placed_backpack ) ) {
        if( it->typeId() == itype_tshirt ) {
            tshirt_ptr = it;
        } else if( it->typeId() == itype_jeans ) {
            jeans_ptr = it;
        }
    }
    REQUIRE( tshirt_ptr != nullptr );
    REQUIRE( jeans_ptr != nullptr );

    // Create item_location pointing to tshirt
    item_location backpack_loc( map_cursor( m, pos ), &placed_backpack );
    item_location tshirt_loc( backpack_loc, tshirt_ptr );

    // Serialize
    std::string json_str = serialize_item_location( tshirt_loc );

    // Remove jeans (shifts indices)
    placed_backpack.remove_item( *jeans_ptr );

    // Deserialize - should find tshirt by UID despite index shift
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}

TEST_CASE( "item_location_in_container_uid_miss_becomes_nowhere",
           "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Place a backpack with a tshirt inside
    item backpack_item( itype_backpack );
    item tshirt( itype_tshirt );
    backpack_item.put_in( tshirt, pocket_type::CONTAINER );

    m.add_item( pos, backpack_item );
    item &placed_backpack = m.i_at( pos ).only_item();

    item *tshirt_ptr = nullptr;
    for( item *it : ccb::domains::items::all_items_container_top( placed_backpack ) ) {
        if( it->typeId() == itype_tshirt ) {
            tshirt_ptr = it;
            break;
        }
    }
    REQUIRE( tshirt_ptr != nullptr );

    item_location backpack_loc( map_cursor( m, pos ), &placed_backpack );
    item_location tshirt_loc( backpack_loc, tshirt_ptr );

    // Serialize
    std::string json_str = serialize_item_location( tshirt_loc );

    // Remove the target item entirely
    placed_backpack.remove_item( *tshirt_ptr );

    // Put a different item so index 0 exists but is wrong
    item jeans_replacement( itype_jeans );
    placed_backpack.put_in( jeans_replacement, pocket_type::CONTAINER );

    // Deserialize - UID present but item gone, should become nowhere
    // (NOT fall back to index and bind to the jeans)
    item_location loaded;
    std::string dmsg = capture_debugmsg_during( [&]() {
        loaded = deserialize_item_location( json_str );
        // Resolution is lazy, so force it while the debug capture is active.
        static_cast<void>( loaded.get_item() );
    } );
    CHECK_FALSE( loaded );
    CHECK_FALSE( dmsg.empty() );
}

TEST_CASE( "item_location_on_map_survives_removal", "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Place multiple items on the map
    m.add_item( pos, item( itype_jeans ) );
    m.add_item( pos, item( itype_tshirt ) );
    m.add_item( pos, item( itype_jeans ) );

    // Find the tshirt
    item *tshirt_ptr = nullptr;
    item *first_jeans = nullptr;
    for( item &it : m.i_at( pos ) ) {
        if( it.typeId() == itype_tshirt ) {
            tshirt_ptr = &it;
        } else if( it.typeId() == itype_jeans && !first_jeans ) {
            first_jeans = &it;
        }
    }
    REQUIRE( tshirt_ptr != nullptr );
    REQUIRE( first_jeans != nullptr );

    item_location tshirt_loc( map_cursor( m, pos ), tshirt_ptr );
    REQUIRE( tshirt_loc->typeId() == itype_tshirt );

    // Serialize
    std::string json_str = serialize_item_location( tshirt_loc );

    // Remove the first jeans (shifts indices)
    m.i_rem( pos, first_jeans );

    // Deserialize and access (triggers ensure_unpacked for map locations)
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}

TEST_CASE( "item_location_deserialize_without_uid_falls_back_to_index",
           "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Place items on map
    m.add_item( pos, item( itype_jeans ) );
    m.add_item( pos, item( itype_tshirt ) );

    // Hand-craft old-format JSON (no "uid" field) pointing to index 1
    tripoint_abs_ms abs_pos = m.get_abs( pos );
    std::ostringstream os;
    JsonOut jsout( os );
    jsout.start_object();
    jsout.member( "type", "map" );
    jsout.member( "position", abs_pos );
    jsout.member( "idx", 1 );
    jsout.end_object();
    std::string json_str = os.str();

    // Deserialize - should use index fallback since no UID
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}

TEST_CASE( "unresolved_map_item_location_survives_resaving_before_item_load",
           "[item][item_location][item_uid][save]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms position( 60, 60, 0 );
    here.i_clear( position );
    item &target = here.add_item( position, item( itype_tshirt ) );
    const int64_t target_uid = target.uid().get_value();
    std::ostringstream saved_item;
    JsonOut item_out( saved_item );
    target.serialize( item_out );
    std::string saved_location = serialize_item_location( item_location( map_cursor( here, position ),
                                 &target ) );
    const bool legacy = GENERATE( false, true );
    CAPTURE( legacy );
    if( legacy ) {
        std::ostringstream legacy_location;
        JsonOut location_out( legacy_location );
        location_out.start_object();
        location_out.member( "type", "map" );
        location_out.member( "position", here.get_abs( position ) );
        location_out.member( "idx", 0 );
        location_out.end_object();
        saved_location = legacy_location.str();
    }

    here.i_clear( position );
    item_location pending = deserialize_item_location( saved_location );
    std::string resaved_location;
    const std::string errors = capture_debugmsg_during( [&]() {
        resaved_location = serialize_item_location( pending );
    } );
    INFO( errors );
    CHECK( errors.empty() );
    JsonObject resaved = json_loader::from_string( resaved_location ).get_object();
    resaved.allow_omitted_members();
    CHECK( resaved.get_string( "type" ) == "map" );

    item restored;
    restored.deserialize( json_loader::from_string( saved_item.str() ).get_object() );
    here.add_item( position, std::move( restored ) );
    item_location round_trip = deserialize_item_location( resaved_location );
    REQUIRE( pending );
    REQUIRE( round_trip );
    CHECK( pending->uid().get_value() == target_uid );
    CHECK( round_trip->uid().get_value() == target_uid );
}

TEST_CASE( "resaved_unresolved_map_item_location_does_not_bind_to_replacement",
           "[item][item_location][item_uid][save]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms position( 60, 60, 0 );
    here.i_clear( position );
    item &target = here.add_item( position, item( itype_tshirt ) );
    const std::string saved_location = serialize_item_location(
                                           item_location( map_cursor( here, position ), &target ) );
    here.i_clear( position );
    here.add_item( position, item( itype_jeans ) );
    const bool invalid_uid = GENERATE( false, true );
    CAPTURE( invalid_uid );
    std::string input_location = saved_location;
    if( invalid_uid ) {
        std::ostringstream invalid_location;
        JsonOut location_out( invalid_location );
        location_out.start_object();
        location_out.member( "type", "map" );
        location_out.member( "position", here.get_abs( position ) );
        location_out.member( "idx", 0 );
        location_out.member( "uid", -1 );
        location_out.end_object();
        input_location = invalid_location.str();
    }
    item_location pending = deserialize_item_location( input_location );
    std::string resaved_location;
    const std::string save_errors = capture_debugmsg_during( [&]() {
        resaved_location = serialize_item_location( pending );
    } );
    INFO( save_errors );
    CHECK( save_errors.empty() );
    JsonObject resaved = json_loader::from_string( resaved_location ).get_object();
    resaved.allow_omitted_members();
    CHECK( resaved.get_string( "type" ) == "map" );

    item_location round_trip = deserialize_item_location( resaved_location );
    const std::string resolution_errors = capture_debugmsg_during( [&]() {
        CHECK_FALSE( round_trip );
    } );
    CHECK( resolution_errors.find( "item_location lost its target item" ) != std::string::npos );
    const std::string expired_location = serialize_item_location( round_trip );
    CHECK( json_loader::from_string( expired_location ).get_object().get_string( "type" ) == "null" );
}

TEST_CASE( "item_location_on_person_survives_restack", "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    Character &dummy = get_player_character();
    clear_avatar();

    // Add items directly to inventory
    item_location jeans1_loc = dummy.i_add( item( itype_jeans ) );
    item_location tshirt_loc = dummy.i_add( item( itype_tshirt ) );
    item_location jeans2_loc = dummy.i_add( item( itype_jeans ) );

    REQUIRE( tshirt_loc );
    REQUIRE( tshirt_loc->typeId() == itype_tshirt );

    // Serialize the tshirt location
    std::string json_str = serialize_item_location( tshirt_loc );

    // Restack inventory (may merge the two jeans, shifting indices)
    dummy.inventory_state().inv->restack( dummy );

    // Deserialize - should find tshirt by UID
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}

TEST_CASE( "item_location_on_vehicle_base_item", "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    clear_vehicles();

    // Place a simple vehicle
    tripoint_bub_ms veh_pos( 60, 60, 0 );
    vehicle *veh = m.add_vehicle( vehicle_prototype_bicycle, veh_pos, 0_degrees, -1,
                                  veh_spawn_status::PRISTINE );
    REQUIRE( veh != nullptr );

    // Get a vehicle part and create item_location for its base item
    int part_idx = 0;
    const item &base = veh->part( part_idx ).get_base();

    vehicle_cursor cur( *veh, part_idx );
    item_location base_loc( cur, const_cast<item *>( &base ) );
    REQUIRE( base_loc );

    // Serialize - base items omit idx and uid
    std::string json_str = serialize_item_location( base_loc );

    // Verify the serialized JSON omits idx and uid (the base item invariant)
    JsonValue jv_check = json_loader::from_string( json_str );
    JsonObject jo_check = jv_check;
    jo_check.allow_omitted_members();
    CHECK( jo_check.get_string( "type" ) == "vehicle" );
    CHECK_FALSE( jo_check.has_member( "idx" ) );
    CHECK_FALSE( jo_check.has_member( "uid" ) );

    // Deserialize - should resolve via idx < 0 path (no uid needed)
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == base.typeId() );
}

TEST_CASE( "item_location_on_vehicle_cargo_survives_removal",
           "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    clear_vehicles();

    // Place a vehicle with cargo -- use a car which has trunk/cargo
    // Status 0 = fully intact (no random damage that could break the cargo part)
    tripoint_bub_ms veh_pos( 60, 60, 0 );
    vehicle *veh = m.add_vehicle( vehicle_prototype_car, veh_pos, 0_degrees, 0,
                                  veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );

    // Find the largest cargo part (trunk)
    int cargo_part_idx = -1;
    units::volume best_vol = 0_ml;
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.has_feature( "CARGO" ) ) {
            units::volume vol = vpr.info().size;
            if( vol > best_vol ) {
                best_vol = vol;
                cargo_part_idx = vpr.part_index();
            }
        }
    }
    REQUIRE( cargo_part_idx >= 0 );

    // Clear any randomly-spawned items so the cargo has room for test items
    vehicle_stack cargo = veh->get_items( veh->part( cargo_part_idx ) );
    while( !cargo.empty() ) {
        cargo.erase( cargo.begin() );
    }

    // Add items to cargo
    std::optional<vehicle_stack::iterator> added_jeans =
        veh->add_item( m, veh->part( cargo_part_idx ), item( itype_jeans ) );
    REQUIRE( added_jeans.has_value() );
    std::optional<vehicle_stack::iterator> added_tshirt =
        veh->add_item( m, veh->part( cargo_part_idx ), item( itype_tshirt ) );
    REQUIRE( added_tshirt.has_value() );

    vehicle_cursor cur( *veh, cargo_part_idx );
    item_location tshirt_loc( cur, & **added_tshirt );
    REQUIRE( tshirt_loc->typeId() == itype_tshirt );

    // Serialize
    std::string json_str = serialize_item_location( tshirt_loc );

    // Remove jeans (shifts indices)
    veh->remove_item( veh->part( cargo_part_idx ), *added_jeans );

    // Deserialize - should find tshirt by UID
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}

TEST_CASE( "expired_item_location_serializes_as_nowhere", "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    m.add_item( pos, item( itype_tshirt ) );
    item_location loc( map_cursor( m, pos ), &m.i_at( pos ).only_item() );
    REQUIRE( loc );
    REQUIRE( loc->typeId() == itype_tshirt );

    // Remove the target item, invalidating the safe_reference
    m.i_rem( pos, &*loc );

    // The item_location's safe_reference is now expired.
    // Serializing should produce "type": "null" (nowhere), not a bogus map+idx.
    std::string json_str = serialize_item_location( loc );

    // Check that the serialized JSON is a nowhere location
    JsonValue jv = json_loader::from_string( json_str );
    JsonObject jo = jv;
    std::string type = jo.get_string( "type" );
    CHECK( type == "null" );
}

TEST_CASE( "expired_vehicle_cargo_item_location_serializes_as_nowhere",
           "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    clear_vehicles();

    tripoint_bub_ms veh_pos( 60, 60, 0 );
    vehicle *veh = m.add_vehicle( vehicle_prototype_car, veh_pos, 0_degrees, 0,
                                  veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );

    // Find the largest cargo part
    int cargo_part_idx = -1;
    units::volume best_vol = 0_ml;
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.has_feature( "CARGO" ) ) {
            units::volume vol = vpr.info().size;
            if( vol > best_vol ) {
                best_vol = vol;
                cargo_part_idx = vpr.part_index();
            }
        }
    }
    REQUIRE( cargo_part_idx >= 0 );

    // Clear any randomly-spawned items so the cargo has room for test items
    vehicle_stack cargo2 = veh->get_items( veh->part( cargo_part_idx ) );
    while( !cargo2.empty() ) {
        cargo2.erase( cargo2.begin() );
    }

    // Add an item to cargo
    std::optional<vehicle_stack::iterator> added =
        veh->add_item( m, veh->part( cargo_part_idx ), item( itype_tshirt ) );
    REQUIRE( added.has_value() );

    vehicle_cursor cur( *veh, cargo_part_idx );
    item_location loc( cur, & **added );
    REQUIRE( loc );

    // Remove the item, invalidating the safe_reference
    veh->remove_item( veh->part( cargo_part_idx ), *added );

    // Serializing should produce "type": "null", not a partial vehicle object
    // that would be misread as a base item (idx defaults to -1 on load)
    std::string json_str = serialize_item_location( loc );

    JsonValue jv = json_loader::from_string( json_str );
    JsonObject jo = jv;
    std::string type = jo.get_string( "type" );
    CHECK( type == "null" );
}

TEST_CASE( "item_location_in_container_deserialize_without_uid_falls_back_to_index",
           "[item][item_location][item_uid]" )
{
    clear_map_without_vision();
    map &m = get_map();
    tripoint_bub_ms pos( 60, 60, 0 );
    m.i_clear( pos );

    // Place a backpack with items inside
    item backpack_item( itype_backpack );
    backpack_item.put_in( item( itype_jeans ), pocket_type::CONTAINER );
    backpack_item.put_in( item( itype_tshirt ), pocket_type::CONTAINER );

    m.add_item( pos, backpack_item );
    item &placed_backpack = m.i_at( pos ).only_item();

    // First, serialize the parent (backpack on map) normally -- it has a UID
    item_location backpack_loc( map_cursor( m, pos ), &placed_backpack );

    // Find the actual index of the tshirt in the container
    int tshirt_idx = -1;
    int idx = 0;
    for( const item *it : ccb::domains::items::all_items_container_top( placed_backpack ) ) {
        if( it->typeId() == itype_tshirt ) {
            tshirt_idx = idx;
            break;
        }
        idx++;
    }
    REQUIRE( tshirt_idx >= 0 );

    // Hand-craft old-format in_container JSON: has idx but no uid
    std::ostringstream os;
    JsonOut jsout( os );
    jsout.start_object();
    jsout.member( "idx", tshirt_idx );
    jsout.member( "type", "in_container" );
    jsout.member( "parent", backpack_loc );
    jsout.end_object();
    std::string json_str = os.str();

    // Deserialize - should use index fallback since no UID
    item_location loaded = deserialize_item_location( json_str );
    REQUIRE( loaded );
    CHECK( loaded->typeId() == itype_tshirt );
}
