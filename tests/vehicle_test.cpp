#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>
#include <sstream>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "item.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "map_helpers_tests.h"
#include "domains/map/map_scale_constants.h"
#include "legacy_frontends/output.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_turning.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/character/skill.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/character/character_id.h"
#include "domains/npc/npc.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

class activity_actor;

static const damage_type_id damage_pure( "pure" );

static const efftype_id effect_grabbed( "grabbed" );

static const flag_id json_flag_GIBBED( "GIBBED" );
static const flag_id json_flag_PUNCTURE_VEHICLE_WHEELS( "PUNCTURE_VEHICLE_WHEELS" );

static const itype_id itype_corpse_fake_TEST( "corpse_fake_TEST" );
static const itype_id itype_corpse_fake_TEST_NODMG( "corpse_fake_TEST_NODMG" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_folded_bicycle( "folded_bicycle" );
static const itype_id itype_folded_inflatable_boat( "folded_inflatable_boat" );
static const itype_id itype_folded_wheelchair_generic( "folded_wheelchair_generic" );
static const itype_id itype_hand_pump( "hand_pump" );
static const itype_id itype_jeans( "jeans" );
static const itype_id itype_qt_steel_chunk( "qt_steel_chunk" );
static const itype_id itype_test_bodypillow_cloth_item( "test_bodypillow_cloth_item" );
static const itype_id itype_test_extension_cable( "test_extension_cable" );
static const itype_id itype_test_guarantee_wheel_dmg( "test_guarantee_wheel_dmg" );
static const itype_id itype_test_power_cord( "test_power_cord" );
static const itype_id itype_test_squishy_fruit( "test_squishy_fruit" );
static const itype_id itype_test_standing_lamp( "test_standing_lamp" );

static const mtype_id mon_zombie( "mon_zombie" );
static const mtype_id mon_zombie_soldier( "mon_zombie_soldier" );

static const vpart_id vpart_ap_test_standing_lamp( "ap_test_standing_lamp" );
static const vpart_id vpart_bike_rack( "bike_rack" );
static const vpart_id vpart_programmable_autopilot( "programmable_autopilot" );
static const vpart_id vpart_test_enchant( "test_enchant" );

static const vproto_id vehicle_prototype_bicycle( "bicycle" );
static const vproto_id vehicle_prototype_car( "car" );
static const vproto_id vehicle_prototype_scooter_test( "scooter_test" );
static const vproto_id vehicle_prototype_test_beetle( "test_beetle" );
static const vproto_id vehicle_prototype_unicycle_armored_wheel( "unicycle_armored_wheel" );
static const vproto_id vehicle_prototype_unicycle_bike_wheel( "unicycle_bike_wheel" );
static const vproto_id vehicle_prototype_unicycle_normal_wheel( "unicycle_normal_wheel" );
static const vproto_id vehicle_prototype_wheelchair( "wheelchair" );

TEST_CASE( "turning_control_point_defines_a_tangent_arc", "[vehicle][turning_assist]" )
{
    const std::optional<vehicle_turning_arc> right = vehicle_turning_arc::through( 20.0, 5.0 );
    const std::optional<vehicle_turning_arc> left = vehicle_turning_arc::through( 20.0, -5.0 );
    REQUIRE( right );
    REQUIRE( left );
    CHECK( right->remaining == Approx( -left->remaining ) );
    CHECK( right->curvature == Approx( -left->curvature ) );
    // The circle starts tangent to +x and intersects the selected control point.
    CHECK( std::sin( right->remaining ) / right->curvature == Approx( 20.0 ) );
    CHECK( ( 1.0 - std::cos( right->remaining ) ) / right->curvature == Approx( 5.0 ) );
    CHECK_FALSE( vehicle_turning_arc::through( -20.0, 5.0 ) );
    CHECK_FALSE( vehicle_turning_arc::through( 0.0, 0.0 ) );
    CHECK_FALSE( vehicle_turning_arc::through( 20.0, 0.0 ) );
    CHECK_FALSE( vehicle_turning_arc::through( 5.0, 20.0 ) );
    CHECK_FALSE( vehicle_turning_arc::through( 2.0, 2.0 ) );
}

TEST_CASE( "assisted_turn_preserves_subtile_progress", "[vehicle][turning_assist]" )
{
    for( const int side : {
             -1, 1
             } ) {
        std::optional<vehicle_turning_arc> arc = vehicle_turning_arc::through( 40.0, side * 10.0 );
        REQUIRE( arc );
        tileray ray( 0_degrees );
        point travelled;
        for( int step = 0; !arc->finished() && step < 100; ++step ) {
            const double change = arc->advance( to_radians( ray.dir() ) );
            CHECK( std::abs( change ) <= to_radians( 15_degrees ) );
            ray.redirect( ray.dir() + units::from_radians( change ) );
            ray.advance();
            travelled += point( ray.dx(), ray.dy() );
        }
        CHECK( arc->finished() );
        CHECK( std::abs( travelled.x - 40 ) <= 2 );
        CHECK( std::abs( travelled.y - side * 10 ) <= 2 );
    }
}

TEST_CASE( "manual_turn_and_stop_cancel_assisted_steering", "[vehicle][turning_assist]" )
{
    vehicle veh( vehicle_prototype_bicycle );
    veh.turning_arc = vehicle_turning_arc::through( 20.0, 5.0 );
    REQUIRE( veh.turning_arc );
    ccb::domains::vehicles::kinematics::turn( veh,  15_degrees );
    CHECK_FALSE( veh.turning_arc );
    CHECK( veh.turn_dir == 15_degrees );
    veh.turning_arc = vehicle_turning_arc::through( 20.0, 5.0 );
    veh.stop( get_map() );
    CHECK_FALSE( veh.turning_arc );
}

TEST_CASE( "vehicle_uid_construction_and_move_assignment", "[vehicle]" )
{
    vehicle source( vehicle_prototype_bicycle, &g->runtime() );
    vehicle target( vehicle_prototype_bicycle, &g->runtime() );
    REQUIRE( source.uid().is_valid() );
    const vehicle_uid &moved_from_uid = source.uid();
    const int64_t source_uid = moved_from_uid.get_value();

    target = std::move( source );

    CHECK( target.uid().get_value() == source_uid );
    CHECK( moved_from_uid.get_value() == 0 );
}

TEST_CASE( "vehicle_uid_lookup_lifecycle", "[vehicle]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms first_origin( 60, 60, 0 );
    const tripoint_bub_ms second_origin( 70, 70, 0 );
    vehicle *first = here.add_vehicle( vehicle_prototype_bicycle, first_origin, 0_degrees, 0,
                                       veh_spawn_status::UNDAMAGED );
    vehicle *second = here.add_vehicle( vehicle_prototype_bicycle, second_origin, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( first != nullptr );
    REQUIRE( second != nullptr );
    REQUIRE( first->uid().is_valid() );
    REQUIRE( second->uid().is_valid() );

    const int64_t first_uid = first->uid().get_value();
    const int64_t second_uid = second->uid().get_value();
    CHECK( first_uid != second_uid );
    CHECK( vehicle::find_vehicle_by_uid( here, first_uid ) == first );
    CHECK( vehicle::find_vehicle_by_uid( here, 0 ) == nullptr );
    CHECK( vehicle::find_vehicle_by_uid( here, -1 ) == nullptr );

    const std::unique_ptr<vehicle> detached = ccb::domains::maps::detach_vehicle( here,  first );
    REQUIRE( detached != nullptr );
    CHECK( vehicle::find_vehicle_by_uid( here, first_uid ) == nullptr );

    here.destroy_vehicle( second );
    CHECK( vehicle::find_vehicle_by_uid( here, second_uid ) == nullptr );
}

TEST_CASE( "detaching_vehicle_unboards_passengers", "[vehicle]" )
{
    clear_map_without_vision();
    const tripoint_bub_ms test_origin( 60, 60, 0 );
    const tripoint_bub_ms vehicle_origin = test_origin;
    map &here = get_map();
    Character &player_character = get_player_character();
    vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_bicycle, vehicle_origin, -90_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
    ccb::domains::maps::board_vehicle( here,  test_origin, &player_character );
    REQUIRE( player_character.body_state().in_vehicle );
    ccb::domains::maps::detach_vehicle( here,  veh_ptr );
    REQUIRE( !player_character.body_state().in_vehicle );
}

TEST_CASE( "destroy_grabbed_vehicle_section", "[vehicle]" )
{
    GIVEN( "A vehicle grabbed by the player" ) {
        map &here = get_map();
        const tripoint_bub_ms test_origin( 60, 60, 0 );
        avatar &player_character = get_avatar();
        player_character.setpos( here, test_origin );
        const tripoint_bub_ms vehicle_origin = test_origin + tripoint::south_east;
        vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_bicycle, vehicle_origin, -90_degrees,
                                             0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh_ptr != nullptr );
        tripoint_bub_ms grab_point = test_origin + tripoint::east;
        player_character.grab( object_type::VEHICLE, tripoint_rel_ms::east );
        REQUIRE( player_character.get_grab_type() == object_type::VEHICLE );
        REQUIRE( player_character.body_state().grab_point == tripoint_rel_ms::east );
        WHEN( "The vehicle section grabbed by the player is destroyed" ) {
            ccb::domains::maps::destroy( here,  grab_point );
            REQUIRE( veh_ptr->get_parts_at( &here, grab_point, "", part_status_flag::available ).empty() );
            THEN( "The player's grab is released" ) {
                CHECK( player_character.get_grab_type() == object_type::NONE );
                CHECK( player_character.body_state().grab_point == tripoint_rel_ms::zero );
            }
        }
    }
}

TEST_CASE( "add_item_to_broken_vehicle_part", "[vehicle]" )
{
    map &here = get_map();
    clear_map_without_vision();
    const tripoint_bub_ms test_origin( 60, 60, 0 );
    const tripoint_bub_ms vehicle_origin = test_origin;
    vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_bicycle, vehicle_origin, 0_degrees,
                                         0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh_ptr != nullptr );

    const tripoint_bub_ms pos = vehicle_origin + tripoint::west;
    const std::optional<vpart_reference> ovp_cargo = here.veh_at( pos ).cargo();
    REQUIRE( ovp_cargo );
    //Must not be broken yet
    REQUIRE( !ovp_cargo->part().is_broken() );
    //For some reason (0 - cargo_part->hp()) is just not enough to destroy a part
    REQUIRE( veh_ptr->mod_hp( ovp_cargo->part(), -( 1 + ovp_cargo->part().hp() ) ) );
    //Now it must be broken
    REQUIRE( ovp_cargo->part().is_broken() );
    //Now part is really broken, adding an item should fail
    const item itm2 = item( itype_jeans );
    REQUIRE( !veh_ptr->add_item( here, ovp_cargo->part(), itm2 ) );
}

TEST_CASE( "starting_bicycle_damaged_pedal", "[vehicle]" )
{
    clear_map_without_vision();
    const tripoint_bub_ms test_origin( 60, 60, 0 );
    const tripoint_bub_ms vehicle_origin = test_origin;
    map &here = get_map();
    Character &player_character = get_player_character();
    vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_bicycle, vehicle_origin, -90_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
    ccb::domains::maps::board_vehicle( here,  test_origin, &player_character );
    REQUIRE( player_character.body_state().in_vehicle );
    REQUIRE( veh_ptr->engines.size() == 1 );

    vehicle_part &pedal = veh_ptr->part( veh_ptr->engines[ 0 ] );

    SECTION( "when the pedal has 1/4 hp" ) {
        veh_ptr->set_hp( pedal, pedal.hp() * 0.25, true );
        // Try starting the engine 100 time because it is random that a combustion engine does fails
        for( int i = 0; i < 100 ; i++ ) {
            CHECK( veh_ptr->start_engine( here, pedal ) );
        }
    }

    SECTION( "when the pedal has 0 hp" ) {
        veh_ptr->set_hp( pedal, 0, true );

        CHECK_FALSE( veh_ptr->start_engine( here, pedal ) );
    }

    ccb::domains::maps::detach_vehicle( here,  veh_ptr );
}

namespace
{
struct vehicle_preset {
    itype_id vehicle_itype_id; // folding vehicle to test
    std::vector<itype_id> tool_itype_ids; // tool to grant
};
} // namespace

namespace
{
struct damage_preset {
    int damage;
    int degradation;
    int expect_damage;
    int expect_degradation;
    int expect_hp;
};
} // namespace

static void complete_activity( Character &u, const activity_actor &act )
{
    u.assign_activity( act );
    while( !u.mind().activity.is_null() ) {
        u.set_moves( u.get_speed() );
        u.mind().activity.do_turn( u );
    }
}

static void spawn_tools_nearby( map &m, Character &u, const vehicle_preset &veh_preset )
{
    map_stack spot = m.i_at( u.pos_bub() + tripoint::north );
    for( const itype_id &tool_itype_id : veh_preset.tool_itype_ids ) {
        spot.insert( item( tool_itype_id ) );
    }
    u.invalidate_crafting_inventory();
}

static void clear_spawned_tools( map &m, Character &u )
{
    m.i_at( u.pos_bub() + tripoint::north ).clear();
    u.invalidate_crafting_inventory();
}

static void unfold_and_check( const vehicle_preset &veh_preset, const damage_preset &damage_preset )
{
    map &m = get_map();
    Character &u = get_player_character();

    clear_avatar();
    clear_map_without_vision();
    clear_vehicles( &m );

    u.inventory_state().worn.wear_item( u, item( itype_debug_backpack ), false, false );

    item veh_item( veh_preset.vehicle_itype_id );

    // save these to compare against player folded item later
    const units::volume factory_item_volume = veh_item.volume();
    const units::mass factory_item_weight = veh_item.weight();

    CAPTURE( veh_preset.vehicle_itype_id.str() );
    for( const itype_id &tool_itype_id : veh_preset.tool_itype_ids ) {
        CAPTURE( tool_itype_id.str() );
    }
    CAPTURE( damage_preset.damage, damage_preset.degradation, damage_preset.expect_damage,
             damage_preset.expect_degradation, damage_preset.expect_hp );

    if( !veh_preset.tool_itype_ids.empty() ) {
        INFO( "unfolding vehicle should fail without required tool" );
        {
            complete_activity( u, vehicle_unfolding_activity_actor( veh_item ) );

            // should have no value because avatar has no required tool to unfold
            REQUIRE( !m.veh_at( u.pos_abs() ).has_value() );

            // the folded item should drop and needs to be deleted from the map
            map_stack map_items = m.i_at( u.pos_bub() );
            REQUIRE( map_items.size() == 1 );
            map_items.clear();
        }
    }

    INFO( "unfolding vehicle item sourced from item factory" );

    spawn_tools_nearby( m, u, veh_preset );
    complete_activity( u, vehicle_unfolding_activity_actor( veh_item ) );
    clear_spawned_tools( m, u );

    // should succeed now avatar has hand_pump
    optional_vpart_position ovp = m.veh_at( u.pos_abs() );
    REQUIRE( ovp.has_value() );

    // set damage/degradation on every part
    vehicle &veh = ovp->vehicle();
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        item base = vp.get_base();
        base.set_degradation( damage_preset.degradation );
        base.set_damage( damage_preset.damage );
        vp.set_base( std::move( base ) );
    }

    // fold into an item
    spawn_tools_nearby( m, u, veh_preset );
    complete_activity( u, vehicle_folding_activity_actor( veh ) );
    clear_spawned_tools( m, u );

    // should have no value as vehicle is now folded into item
    REQUIRE( !m.veh_at( u.pos_abs() ).has_value() );

    // copy the player-folded vehicle item and delete it from the map
    map_stack map_items = m.i_at( u.pos_bub() );
    REQUIRE( map_items.size() == 1 );
    item player_folded_veh = map_items.only_item();
    map_items.clear();

    // check player-folded vehicle has same volume/weight as item factory one
    // may be have some kind of approximation here for packaging/wrappings?
    CHECK( factory_item_volume == player_folded_veh.volume() );
    CHECK( factory_item_weight == player_folded_veh.weight() );

    // unfold the player folded one
    spawn_tools_nearby( m, u, veh_preset );
    complete_activity( u, vehicle_unfolding_activity_actor( player_folded_veh ) );
    clear_spawned_tools( m, u );

    optional_vpart_position ovp_unfolded = m.veh_at( u.pos_abs() );
    REQUIRE( ovp_unfolded.has_value() );

    // verify the damage/degradation roundtripped via serialization on every part
    for( const vpart_reference &vpr : ovp_unfolded->vehicle().get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        CAPTURE( vp.name() );
        const item &base = vp.get_base();
        const bool expect_degradation = base.type->degrade_increments() > 0;
        if( expect_degradation ) {
            CHECK( base.damage() == damage_preset.expect_damage );
            CHECK( base.degradation() == damage_preset.expect_degradation );
        }
        CHECK( ( vp.max_damage() - vp.damage() ) == damage_preset.expect_hp );
    }

    m.destroy_vehicle( &ovp_unfolded->vehicle() );
}

// Testing iuse::unfold_generic and vehicle part degradation
TEST_CASE( "Unfolding_vehicle_parts_and_testing_degradation", "[item][degradation][vehicle]" )
{
    std::vector<vehicle_preset> vehicle_presets {
        { itype_folded_inflatable_boat,    { itype_hand_pump } },
        { itype_folded_wheelchair_generic, { } },
        { itype_folded_bicycle,            { } },
    };

    const std::vector<damage_preset> presets {
        {    0,    0,    0,    0, 4000 },
        { 1000, 1000, 1000, 1000, 3000 },
        { 2000, 2000, 2000, 2000, 2000 },
        { 2500, 1500, 2500, 1660, 1500 },
        { 3999, 3999, 3999, 3999,    1 },
    };

    for( const vehicle_preset &veh_preset : vehicle_presets ) {
        for( const damage_preset &damage_preset : presets ) {
            unfold_and_check( veh_preset, damage_preset );
        }
    }

    clear_vehicles( &get_map() );
}

namespace
{
struct folded_item_damage_preset {
    itype_id folded_vehicle_item;
    int item_damage_first_fold;
    int item_damage_second_fold;
    int part_damage_second_unfold; // sum of damage over all parts
    int part_damage_third_unfold;  // sum of damage over all parts
};
} // namespace

static void check_folded_item_to_parts_damage_transfer( const folded_item_damage_preset &preset )
{
    CAPTURE( preset.folded_vehicle_item.str(),
             preset.item_damage_first_fold, preset.item_damage_second_fold,
             preset.part_damage_second_unfold, preset.part_damage_third_unfold );

    // exact damage numbers are checked against, there should be almost no rng,
    // only the part damage is pseudo-random spread, while total damage should
    // round trip well in integers
    clear_avatar();
    clear_map_without_vision();

    map &m = get_map();
    Character &u = get_player_character();

    u.inventory_state().worn.wear_item( u, item( itype_debug_backpack ), false, false );

    item veh_item( preset.folded_vehicle_item );

    // unfold fresh item factory item
    complete_activity( u, vehicle_unfolding_activity_actor( veh_item ) );

    optional_vpart_position ovp = m.veh_at( u.pos_abs() );
    REQUIRE( ovp.has_value() );

    // don't actually need point_rel_ms::north but damage_all filters out direct damage
    // do some damage so it is transferred when folding
    ccb::domains::vehicles::collision::damage_all( ovp->vehicle(),  m, 100, 100, damage_pure,
            ovp->mount_pos() + point_rel_ms::north );

    // fold vehicle into an item
    complete_activity( u, vehicle_folding_activity_actor( ovp->vehicle() ) );

    ovp = m.veh_at( u.pos_abs() );
    REQUIRE( !ovp.has_value() );

    // copy the player-folded vehicle item and delete it from the map
    map_stack map_items = m.i_at( u.pos_bub() );
    REQUIRE( map_items.size() == 1 );
    item player_folded_veh = map_items.only_item();
    map_items.clear();

    // check the damage was transferred from parts to folded item
    CHECK( player_folded_veh.damage() == preset.item_damage_first_fold );
    CHECK( player_folded_veh.get_var( "avg_part_damage", 0.0 ) == preset.item_damage_first_fold );

    complete_activity( u, vehicle_unfolding_activity_actor( player_folded_veh ) );

    ovp = m.veh_at( u.pos_abs() );
    REQUIRE( ovp.has_value() );

    int part_damage_before = 0;
    for( const vpart_reference &vpr : ovp->vehicle().get_all_parts() ) {
        part_damage_before += vpr.part().damage();
    }

    // check damage correctly transferred from item to vehicle parts
    CHECK( part_damage_before == preset.part_damage_second_unfold );

    complete_activity( u, vehicle_folding_activity_actor( ovp->vehicle() ) );

    ovp = m.veh_at( u.pos_abs() );
    REQUIRE( !ovp.has_value() );
    map_items = m.i_at( u.pos_bub() );
    REQUIRE( map_items.size() == 1 );
    player_folded_veh = map_items.only_item();
    map_items.clear();

    // check that we don't add extra item damage after folding
    CHECK( player_folded_veh.damage() == preset.item_damage_first_fold );
    CHECK( player_folded_veh.get_var( "avg_part_damage", 0.0 ) == preset.item_damage_first_fold );

    // add some more damage to the item
    ccb::domains::items::mod_damage( player_folded_veh,  300 );

    // unfold and check extra damage gets distributed into vehicleparts
    complete_activity( u, vehicle_unfolding_activity_actor( player_folded_veh ) );
    ovp = m.veh_at( u.pos_abs() );
    REQUIRE( ovp.has_value() );

    // add up damage on all parts
    int part_damage_after = 0;
    for( const vpart_reference &vpr : ovp->vehicle().get_all_parts() ) {
        part_damage_after += vpr.part().damage();
    }

    {
        INFO( "Checking extra item damage gets distributed to vehicle parts." );
        CHECK( part_damage_after > part_damage_before );
        CHECK( part_damage_after == preset.part_damage_third_unfold );
    }

    complete_activity( u, vehicle_folding_activity_actor( ovp->vehicle() ) );

    REQUIRE( !m.veh_at( u.pos_abs() ) );
    map_items = m.i_at( u.pos_bub() );
    REQUIRE( map_items.size() == 1 );
    player_folded_veh = map_items.only_item();
    map_items.clear();

    CHECK( player_folded_veh.damage() == preset.item_damage_second_fold );
    CHECK( player_folded_veh.get_var( "avg_part_damage", 0.0 ) == preset.item_damage_second_fold );
}

TEST_CASE( "Check_folded_item_damage_transfers_to_parts_and_vice_versa", "[item][vehicle]" )
{
    std::vector<folded_item_damage_preset> presets {
        { itype_folded_wheelchair_generic, 2111, 2411, 12666, 14466 },
        { itype_folded_bicycle,            1689, 1989, 18582, 21882 },
    };

    for( const folded_item_damage_preset &preset : presets ) {
        check_folded_item_to_parts_damage_transfer( preset );
    }
}

// Basically a copy of vehicle::connect() that uses an arbitrary cord type
static void connect_power_line( const tripoint_bub_ms &src_pos, const tripoint_bub_ms &dst_pos,
                                const itype_id &itm )
{
    map &here = get_map();

    const optional_vpart_position target_vp = here.veh_at( dst_pos );
    const optional_vpart_position source_vp = here.veh_at( src_pos );
    if( !target_vp || !source_vp || &target_vp->vehicle() == &source_vp->vehicle() ) {
        return;
    }

    item cord( itm );
    ccb::domains::items::link_to( cord,  target_vp, source_vp, link_state::vehicle_port );
}

TEST_CASE( "power_cable_stretch_disconnect" )
{
    clear_map_without_vision();
    clear_avatar();
    map &m = get_map();
    Character &player_character = get_player_character();
    const int max_displacement = 50;
    const std::optional<item> stand_lamp1( itype_test_standing_lamp );
    const std::optional<item> stand_lamp2( itype_test_standing_lamp );

    const tripoint_bub_ms app1_pos( HALF_MAPSIZE_X + 2, HALF_MAPSIZE_Y + 2, 0 );
    const tripoint_bub_ms app2_pos( app1_pos + tripoint( 2, 2, 0 ) );

    place_appliance( m, app1_pos, vpart_ap_test_standing_lamp, player_character, stand_lamp1 );
    place_appliance( m, app2_pos, vpart_ap_test_standing_lamp, player_character, stand_lamp2 );

    optional_vpart_position app1_part = m.veh_at( app1_pos );
    optional_vpart_position app2_part = m.veh_at( app2_pos );
    REQUIRE( app1_part.has_value() );
    REQUIRE( app2_part.has_value() );
    vehicle &app1 = app1_part.part_displayed()->vehicle();
    vehicle &app2 = app2_part.part_displayed()->vehicle();
    REQUIRE( app1.part_count() == 1 );
    REQUIRE( app2.part_count() == 1 );

    GIVEN( "connected via regular power cord" ) {
        connect_power_line( app1_pos, app2_pos, itype_test_power_cord );
        REQUIRE( app1.part_count() == 2 );
        REQUIRE( app2.part_count() == 2 );

        REQUIRE( app1.part( 1 ).get_base().type->maximum_charges() == 3 );
        REQUIRE( ccb::domains::items::max_link_length( app1.part( 1 ).get_base() ) == 3 );

        const int max_dist = app1.part( 1 ).get_base().type->maximum_charges();

        WHEN( "displacing first appliance to the left" ) {
            for( int i = 0;
                 rl_dist( app1.pos_abs(), app2.pos_abs() ) <= max_dist &&
                 i < max_displacement; i++ ) {
                CHECK( app1.part_count() == 2 );
                CHECK( app2.part_count() == 2 );
                ccb::domains::maps::displace_vehicle( m,  app1, tripoint_rel_ms::west );
                ccb::domains::vehicles::topology::part_removal_cleanup( app1,  m );
                ccb::domains::vehicles::topology::part_removal_cleanup( app2,  m );
            }
            CAPTURE( app1.pos_abs() );
            CAPTURE( app2.pos_abs() );
            CHECK( app1.part_count() == 1 );
            CHECK( app2.part_count() == 1 );
        }

        WHEN( "displacing second appliance to the right" ) {
            for( int i = 0;
                 rl_dist( app1.pos_abs(), app2.pos_abs() ) <= max_dist &&
                 i < max_displacement; i++ ) {
                CHECK( app1.part_count() == 2 );
                CHECK( app2.part_count() == 2 );
                ccb::domains::maps::displace_vehicle( m,  app2, tripoint_rel_ms::east );
                ccb::domains::vehicles::topology::part_removal_cleanup( app1,  m );
                ccb::domains::vehicles::topology::part_removal_cleanup( app2,  m );
            }
            CAPTURE( app1.pos_abs() );
            CAPTURE( app2.pos_abs() );
            CHECK( app1.part_count() == 1 );
            CHECK( app2.part_count() == 1 );
        }
    }

    GIVEN( "connected via extension cable" ) {
        connect_power_line( app1_pos, app2_pos, itype_test_extension_cable );
        REQUIRE( app1.part_count() == 2 );
        REQUIRE( app2.part_count() == 2 );

        REQUIRE( app1.part( 1 ).get_base().type->maximum_charges() == 10 );
        REQUIRE( ccb::domains::items::max_link_length( app1.part( 1 ).get_base() ) == 10 );

        const int max_dist = app1.part( 1 ).get_base().type->maximum_charges();

        WHEN( "displacing first appliance to the left" ) {
            for( int i = 0;
                 rl_dist( app1.pos_abs(), app2.pos_abs() ) <= max_dist &&
                 i < max_displacement; i++ ) {
                CHECK( app1.part_count() == 2 );
                CHECK( app2.part_count() == 2 );
                ccb::domains::maps::displace_vehicle( m,  app1, tripoint_rel_ms::west );
                ccb::domains::vehicles::topology::part_removal_cleanup( app1,  m );
                ccb::domains::vehicles::topology::part_removal_cleanup( app2,  m );
            }
            CAPTURE( app1.pos_abs() );
            CAPTURE( app2.pos_abs() );
            CHECK( app1.part_count() == 1 );
            CHECK( app2.part_count() == 1 );
        }

        WHEN( "displacing second appliance to the right" ) {
            for( int i = 0;
                 rl_dist( app1.pos_abs(), app2.pos_abs() ) <= max_dist &&
                 i < max_displacement; i++ ) {
                CHECK( app1.part_count() == 2 );
                CHECK( app2.part_count() == 2 );
                ccb::domains::maps::displace_vehicle( m,  app2, tripoint_rel_ms::east );
                ccb::domains::vehicles::topology::part_removal_cleanup( app1,  m );
                ccb::domains::vehicles::topology::part_removal_cleanup( app2,  m );
            }
            CAPTURE( app1.pos_abs() );
            CAPTURE( app2.pos_abs() );
            CHECK( app1.part_count() == 1 );
            CHECK( app2.part_count() == 1 );
        }
    }
}

namespace
{
struct rack_activation {
    int racking_vehicle_index; // vehicle with the rack
    tripoint_bub_ms rack_pos;  // rack to activate
    int racked_vehicle_index;  // vehicle to rack on it
    bool expect_failure;       // whether this activation is expected to fail
};

// for each preset all vehicles are spawned at specified positions/facings
// then racking activities in rack_orders are executed
// then unracking activities in unrack_orders are executed
struct rack_preset {
    std::vector<vproto_id> vehicles;            // vehicles to spawn, index matching positions/facings
    std::vector<tripoint_bub_ms> positions;     // spawned vehicle position
    std::vector<point_rel_ms> install_racks;    // install racks on first vehicle at these mounts
    std::vector<units::angle> facings;          // spawned vehicle facing
    std::vector<rack_activation> rack_orders;   // racking orders
    std::vector<rack_activation> unrack_orders; // unracking orders
};
} // namespace

static void rack_check( const rack_preset &preset )
{
    REQUIRE( preset.vehicles.size() == preset.positions.size() );
    REQUIRE( preset.vehicles.size() == preset.facings.size() );

    map &m = get_map();
    Character &u = get_player_character();

    clear_avatar();
    clear_map_without_vision();
    clear_vehicles( &m );

    std::vector<vehicle *> vehs;
    std::vector<std::string> veh_names;

    for( size_t i = 0; i < preset.vehicles.size(); i++ ) {
        CAPTURE( preset.vehicles[i], preset.positions[i], preset.facings[i] );
        vehicle *veh_ptr = m.add_vehicle( preset.vehicles[i], preset.positions[i],
                                          preset.facings[i], 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh_ptr != nullptr );
        veh_ptr->refresh( );
        vehs.push_back( veh_ptr );
        veh_names.push_back( veh_ptr->name );
    }

    for( const point_rel_ms &rack_pos : preset.install_racks ) {
        ccb::domains::vehicles::topology::install_part( *( vehs[0] ),  m, rack_pos, vpart_bike_rack );
    }

    for( const rack_activation &rack_act : preset.rack_orders ) {
        CAPTURE( rack_act.racked_vehicle_index, rack_act.racking_vehicle_index, rack_act.rack_pos );

        vehicle &racking_veh = *vehs[rack_act.racking_vehicle_index];
        vehicle &racked_veh = *vehs[rack_act.racked_vehicle_index];

        const std::vector<vehicle_part *> rack_parts = racking_veh.get_parts_at( &m, rack_act.rack_pos,
                "BIKE_RACK_VEH",
                part_status_flag::available );
        REQUIRE( rack_parts.size() == 1 );
        const int rack_idx = racking_veh.index_of_part( rack_parts[0] );
        REQUIRE( rack_idx >= 0 );
        CAPTURE( rack_idx );

        const auto rackables = ccb::domains::vehicles::topology::find_vehicles_to_rack( racking_veh,  &m,
                               rack_idx );
        REQUIRE( !rackables.empty() );

        const auto this_rackable = std::find_if( rackables.begin(), rackables.end(),
        [&racked_veh]( const vehicle::rackable_vehicle & rackable ) {
            return rackable.veh == &racked_veh;
        } );
        REQUIRE( this_rackable != rackables.end() );

        const std::string expected_error = string_format(
                                               "vehicle named %s is already racked on this vehicle"
                                               "racking actor failed: failed racking %s on %s, racks: [%s].",
                                               racked_veh.name, racked_veh.name, racking_veh.name,
        enumerate_as_string( this_rackable->racks, []( const int &rack ) {
            return std::to_string( rack );
        } ) );
        std::string error = capture_debugmsg_during( [&u, &racking_veh, &this_rackable]() {
            bikerack_racking_activity_actor racking_actor( racking_veh,
                    *this_rackable->veh, this_rackable->racks );
            // racked_veh, this_rackable->veh and vehs[] element are invalid past this point
            complete_activity( u, racking_actor );
        } );

        if( !rack_act.expect_failure ) {
            CAPTURE( error );
            REQUIRE( error.empty() );
        } else {
            REQUIRE( error == expected_error );
        }

        const optional_vpart_position ovp_racked = m.veh_at(
                    preset.positions[rack_act.racked_vehicle_index] );
        REQUIRE( ovp_racked.has_value() );
        if( !rack_act.expect_failure ) {
            REQUIRE( &ovp_racked->vehicle() == &racking_veh );
        } else {
            REQUIRE( &ovp_racked->vehicle() != &racking_veh );
        }
    }

    for( const rack_activation &rack_act : preset.unrack_orders ) {
        const optional_vpart_position ovp_racked = m.veh_at( rack_act.rack_pos );
        REQUIRE( ovp_racked.has_value() );

        const auto rack_parts = ovp_racked->vehicle().get_parts_at( &m, rack_act.rack_pos,
                                "BIKE_RACK_VEH", part_status_flag::available );
        REQUIRE( rack_parts.size() == 1 );
        const int rack_idx = ovp_racked->vehicle().index_of_part( rack_parts[0] );
        REQUIRE( rack_idx >= 0 );
        CAPTURE( rack_idx );

        const auto unrackables = ccb::domains::vehicles::topology::find_vehicles_to_unrack(
                                     ovp_racked->vehicle(),  rack_idx );
        if( rack_act.expect_failure ) {
            REQUIRE( unrackables.empty() );
        } else {
            REQUIRE( !unrackables.empty() );

            const auto this_unrackable = std::find_if( unrackables.begin(), unrackables.end(),
            [&]( const vehicle::unrackable_vehicle & unrackable ) {
                return unrackable.name == veh_names[rack_act.racked_vehicle_index];
            } );
            REQUIRE( this_unrackable != unrackables.end() );

            bikerack_unracking_activity_actor unracking_actor( ovp_racked->vehicle(),
                    this_unrackable->parts, this_unrackable->racks );
            complete_activity( u, unracking_actor );
        }
    }

    for( size_t i = 0; i < preset.vehicles.size(); i++ ) {
        INFO( "despawning vehicle" );
        CAPTURE( preset.vehicles[i], preset.positions[i] );
        const optional_vpart_position ovp = m.veh_at( preset.positions[i] );
        REQUIRE( ovp.has_value() );
        m.destroy_vehicle( &ovp->vehicle() );
    }
}

// Testing vehicle racking and unracking
TEST_CASE( "Racking_and_unracking_tests", "[vehicle][bikerack]" )
{
    // Very weird logic used. The data is set up using relative data and then setup code moves the whole lot into their proper locations.
    std::vector<rack_preset> racking_presets {
        // basic test; rack 3-tile scooter on 1m test_beetle, unrack it, everything should succeed
        {
            { vehicle_prototype_test_beetle, vehicle_prototype_scooter_test },
            { tripoint_bub_ms::zero,         tripoint_bub_ms( -2, 0, 0 ) },
            { { -1, -1 }, { -1, 0 }, { -1, 1 }, { -1, 2 } },
            { 0_degrees,             90_degrees },

            { { 0, tripoint_bub_ms( -1, -1, 0 ), 1, false } }, // rack scooter to test_beetle
            { { 0, tripoint_bub_ms( -1, -1, 0 ), 1, false } }, // unrack scooter from test_beetle
        },
        // rack test probing for #60453 and #52079
        // racking vehicles with same name on ( potentially ) same rack should expect failures
        {
            { vehicle_prototype_test_beetle, vehicle_prototype_unicycle_normal_wheel, vehicle_prototype_unicycle_normal_wheel },
            { tripoint_bub_ms::zero,         tripoint_bub_ms( -2, 0, 0 ),             tripoint_bub_ms( -2, 1, 0 )             },
            { { -1, -1 }, { -1, 0 }, { -1, 1 }, { -1, 2 } },
            { 0_degrees,                     0_degrees,                               0_degrees                               },

            // rack both unicycles to test_beetle, second rack activation should fail with debugmsg
            { { 0, tripoint_bub_ms( -1, 0, 0 ), 1, false }, { 0, tripoint_bub_ms( -1, -1, 0 ), 2, true } },
            // unrack both unicycles from test_beetle, second rack activation should fail
            { { 0, tripoint_bub_ms( -1, 0, 0 ), 1, false }, { 0, tripoint_bub_ms( -1, -1, 0 ), 2, true } },
        },
    };

    // shift positions to fit map
    for( rack_preset &preset : racking_presets ) {
        const tripoint_rel_ms offset = { 10, 10, 0 };
        for( tripoint_bub_ms &pos : preset.positions ) {
            pos += offset;
        }
        for( rack_activation &rack_act : preset.rack_orders ) {
            rack_act.rack_pos += offset;
        }
        for( rack_activation &rack_act : preset.unrack_orders ) {
            rack_act.rack_pos += offset;
        }
    }

    for( const rack_preset &preset : racking_presets ) {
        rack_check( preset );
    }

    clear_vehicles( &get_map() );
}

static int test_autopilot_moving( const vproto_id &veh_id, const vpart_id &extra_part )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    Character &player_character = get_player_character();
    // Move player somewhere safe
    REQUIRE_FALSE( player_character.body_state().in_vehicle );
    player_character.setpos( here, tripoint_bub_ms::zero );

    const tripoint_bub_ms map_starting_point( 60, 60, 0 );
    vehicle *veh_ptr = here.add_vehicle( veh_id, map_starting_point, -90_degrees, 100,
                                         veh_spawn_status::UNDAMAGED, false );

    REQUIRE( veh_ptr != nullptr );

    vehicle &veh = *veh_ptr;
    if( !extra_part.is_null() ) {
        vehicle_part vp( extra_part, item( extra_part->base_item ) );
        const int part_index = ccb::domains::vehicles::topology::install_part( veh,  here,
                               point_rel_ms::zero, std::move( vp ) );
        REQUIRE( part_index >= 0 );
    }

    veh.autopilot_on = true;
    veh.is_following = true;
    veh.is_patrolling = false;
    veh.engine_on = true;
    veh.refresh( );

    int turns_left = 10;
    int tiles_travelled = 0;
    const tripoint_bub_ms starting_point = veh.pos_bub( here );
    while( veh.engine_on && turns_left > 0 ) {
        turns_left--;
        ccb::domains::maps::vehmove( here );
        ccb::domains::vehicles::kinematics::idle( veh,  here, true );
        // How much it moved
        tiles_travelled += square_dist( starting_point, veh.pos_bub( here ) );
        // Bring it back to starting point to prevent it from leaving the map
        const tripoint_rel_ms displacement = starting_point - veh.pos_bub( here );
        ccb::domains::maps::displace_vehicle( here,  veh, displacement );
    }
    return tiles_travelled;
}

TEST_CASE( "autopilot_tests", "[vehicle][autopilot]" )
{
    // spawns vehicle, installs the extra part if it's not null, activates follow and
    // checks if it moves, most of the test is a cutout from vehicle_efficiency_test.cpp
    CHECK( test_autopilot_moving( vehicle_prototype_car, vpart_id::NULL_ID() ) == 0 );
    CHECK( test_autopilot_moving( vehicle_prototype_car, vpart_programmable_autopilot ) == 9 );
}

TEST_CASE( "vehicle_damage_cancels_autodrive_without_braking", "[vehicle][autodrive][damage]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms vehicle_origin( 60, 60, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_car, vehicle_origin, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( veh->part_count() > 0 );

    constexpr int cruising_speed = 7000;
    veh->cruise_velocity = cruising_speed;
    veh->is_autodriving = true;

    ccb::domains::vehicles::collision::damage_direct( *( veh ),  here, veh->part( 0 ), 1, damage_pure );

    CHECK_FALSE( veh->is_autodriving );
    CHECK( veh->cruise_velocity == cruising_speed );
}

TEST_CASE( "vehicle_collision_brakes_only_during_autodrive",
           "[vehicle][autodrive][collision]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms vehicle_origin( 60, 60, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_car, vehicle_origin, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( veh->part_count() > 0 );

    const tripoint_bub_ms target_pos = vehicle_origin + tripoint::east * 10;
    spawn_test_monster( "mon_zombie", target_pos, false );
    constexpr int cruising_speed = 7000;
    veh->velocity = cruising_speed;
    veh->cruise_velocity = cruising_speed;

    SECTION( "manual driving keeps the requested speed" ) {
        const veh_collision collision = veh->part_collision(
                                            here, 0, here.get_abs( target_pos ), false, false );

        REQUIRE( collision.type == veh_coll_body );
        CHECK( veh->cruise_velocity == cruising_speed );
    }

    SECTION( "autodrive cancels and requests braking" ) {
        veh->is_autodriving = true;

        const veh_collision collision = veh->part_collision(
                                            here, 0, here.get_abs( target_pos ), false, false );

        REQUIRE( collision.type == veh_coll_body );
        CHECK_FALSE( veh->is_autodriving );
        CHECK( veh->cruise_velocity == 0 );
    }
}

TEST_CASE( "autodrive_replanning_a_two_step_path_maintains_speed",
           "[vehicle][autodrive]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();

    constexpr int omt_size = coords::map_squares_per( coords::omt );
    const tripoint_bub_ms probe( 60, 60, 0 );
    const tripoint_abs_omt current_omt =
        project_to<coords::omt>( here.get_abs( probe ) );
    const tripoint_abs_ms omt_origin = project_to<coords::ms>( current_omt );
    // At the cautious road speed of three tiles per turn, starting twelve
    // tiles from the next OMT produces four straight cached steps.  Following
    // two of them leaves exactly the current and next nodes in the cache.
    const tripoint_abs_ms start_abs =
        omt_origin + tripoint( omt_size - 12, omt_size / 2, 0 );
    const tripoint_bub_ms start = here.get_bub( start_abs );
    REQUIRE( here.inbounds( start ) );

    avatar &driver = get_avatar();
    ccb::domains::character::clear_map_memory( driver );
    const tripoint_abs_ms omt_end =
        omt_origin + tripoint( omt_size - 1, omt_size - 1, 0 );
    ccb::domains::character::prepare_map_memory_region( driver, omt_origin, omt_end );
    for( int x = 0; x < omt_size; ++x ) {
        for( int y = 0; y < omt_size; ++y ) {
            ccb::domains::character::memorize_terrain( driver, omt_origin + tripoint( x, y, 0 ),
                    "t_pavement", 0, 0 );
        }
    }
    REQUIRE( driver.is_map_memory_valid() );

    vehicle *veh = here.add_vehicle( vehicle_prototype_car, start, 0_degrees, 100,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    veh->add_tag( "IN_CONTROL_OVERRIDE" );
    driver.setpos( here, start + tripoint::south * 8 );
    set_time_to_day();

    constexpr int cautious_speed =
        3 * static_cast<int>( vehicles::vmiph_per_tile );
    veh->engine_on = true;
    REQUIRE( veh->safe_velocity( here ) >= cautious_speed );
    veh->velocity = cautious_speed;
    veh->cruise_velocity = cautious_speed;
    veh->is_autodriving = true;
    driver.mind().omt_path = { current_omt + tripoint::east };
    driver.set_moves( 1000 );

    REQUIRE( ccb::domains::vehicles::autopilot::do_autodrive( *( veh ),  here,
             driver ) == autodrive_result::ok );
    const int planned_speed = veh->cruise_velocity;
    REQUIRE( planned_speed > static_cast<int>( vehicles::vmiph_per_tile ) );

    // Follow two complete cached steps, leaving exactly two nodes.
    for( int step = 0; step < 2; ++step ) {
        REQUIRE( ccb::domains::maps::displace_vehicle( here,  *veh, tripoint_rel_ms( 3, 0, 0 ) ) );
        veh->skidding = false;
        driver.set_moves( 1000 );
        REQUIRE( ccb::domains::vehicles::autopilot::do_autodrive( *( veh ),  here,
                 driver ) == autodrive_result::ok );
    }

    // Move less than the final cached step predicted.  This is normal while a
    // vehicle is accelerating and must trigger a same-speed replan even with
    // only the current and next cached nodes remaining.
    REQUIRE( ccb::domains::maps::displace_vehicle( here,  *veh, tripoint_rel_ms::east ) );
    veh->skidding = false;
    driver.set_moves( 1000 );
    REQUIRE( ccb::domains::vehicles::autopilot::do_autodrive( *( veh ),  here,
             driver ) == autodrive_result::ok );
    CHECK( veh->cruise_velocity == planned_speed );

    driver.mind().omt_path.clear();
    here.destroy_vehicle( veh );
}

TEST_CASE( "vehicle_enchantments", "[vehicle][enchantments]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    Character &player_character = get_player_character();
    // Move player somewhere safe
    REQUIRE_FALSE( player_character.body_state().in_vehicle );
    player_character.setpos( here, tripoint_bub_ms::zero );

    const tripoint_bub_ms map_starting_point( 60, 60, 0 );
    vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_car, map_starting_point, -90_degrees, 100,
                                         veh_spawn_status::UNDAMAGED,
                                         false );

    REQUIRE( veh_ptr != nullptr );
    int weight = veh_ptr->total_mass( here ).value();
    int fuel_usage = veh_ptr->fuel_usage().begin()->second.value();
    int turning_dif = ccb::domains::vehicles::kinematics::handling_difficulty( *( veh_ptr ),  here );

    vehicle &veh = *veh_ptr;
    vehicle_part vp( vpart_test_enchant, item( vpart_test_enchant->base_item ) );
    const int part_index = ccb::domains::vehicles::topology::install_part( veh,  here,
                           point_rel_ms::zero, std::move( vp ) );
    REQUIRE( part_index >= 0 );

    veh.refresh( );
    int ending_weight = veh_ptr->total_mass( here ).value();
    CHECK( int( weight * 0.9 ) == ending_weight );

    int ending_fuel_usage = veh_ptr->fuel_usage().begin()->second.value();
    CHECK( fuel_usage * 0.5 == ending_fuel_usage );

    int ending_turning_dif = ccb::domains::vehicles::kinematics::handling_difficulty( *( veh_ptr ),
                             here );
    CHECK( turning_dif + 1 == ending_turning_dif );
}


TEST_CASE( "vehicle_effects", "[vehicle][effects]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    Character &player_character = get_player_character();
    // Move player somewhere safe
    REQUIRE_FALSE( player_character.body_state().in_vehicle );
    player_character.setpos( here, tripoint_bub_ms::zero );

    const tripoint_bub_ms map_starting_point( 60, 60, 0 );
    vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_car, map_starting_point, -90_degrees, 100,
                                         veh_spawn_status::UNDAMAGED,
                                         false );

    REQUIRE( veh_ptr != nullptr );
    REQUIRE( !veh_ptr->has_effect( effect_grabbed ) );

    veh_ptr->add_effect( effect_source::empty(), effect_grabbed, time_duration::from_seconds( 2 ),
                         false,
                         0 );

    REQUIRE( veh_ptr->has_effect( effect_grabbed ) );

    calendar::turn += 1_turns;
    veh_ptr->process_effects();

    REQUIRE( veh_ptr->has_effect( effect_grabbed ) );

    calendar::turn += 2_turns;
    veh_ptr->process_effects();
    veh_ptr->process_effects();

    REQUIRE( !veh_ptr->has_effect( effect_grabbed ) );
}

static vehicle_part *setup_squish_test_return_wheel( map &here, const tripoint_bub_ms &test_point,
        vehicle *veh_ptr )
{
    REQUIRE( here.veh_at( test_point ).avail_part_with_feature( "WHEEL" ) );
    std::vector<vehicle_part *> wheels_vector = veh_ptr->get_parts_at( &here, test_point, "WHEEL",
            part_status_flag::available );
    REQUIRE( !wheels_vector.empty() );
    vehicle_part *vp_wheel = wheels_vector.front();
    REQUIRE( !here.has_items( test_point ) );
    return vp_wheel;
}

// wrapper around wheel_damage_chance_vs_item(), but also checks
// if item has flag needed to damage wheel (part of damage_wheel_on_item() now)
static double wheel_damage_chance_vs_item_test( const vehicle *veh_ptr, const item &test_item,
        const vehicle_part *vp_wheel )
{
    if( !test_item.has_flag( json_flag_PUNCTURE_VEHICLE_WHEELS ) ) {
        return 0.0;
    }

    return ccb::domains::vehicles::collision::wheel_damage_chance_vs_item( *( veh_ptr ),  test_item,
            *vp_wheel );
}

static void run_squish_test( const std::map<itype_id, double> &to_squish,
                             const tripoint_bub_ms &test_point, map &here,
                             vehicle *veh_ptr, vehicle_part *vp_wheel )
{
    // 0.2% difference from expectations allowed to account for loating point precision. Exceedingly generous.
    const double allowed_variance = 0.002;
    for( const auto &test_data : to_squish ) {
        const double expected_chance = test_data.second;
        here.i_clear( test_point );
        const item &test_item = here.add_item_or_charges( test_point, item( test_data.first ) );
        REQUIRE( here.i_at( test_point ).size() == 1 );
        const double damage_chance = wheel_damage_chance_vs_item_test( veh_ptr, test_item, vp_wheel );
        CAPTURE( test_item.typeId().c_str() );
        CAPTURE( expected_chance );
        CAPTURE( damage_chance );
        CHECK( damage_chance == Approx( expected_chance ).epsilon( allowed_variance ) );
    }
}

TEST_CASE( "vehicle_wheels_gib_the_crushed_corpse", "[vehicle][map][smash_items]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms test_point( 60, 60, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_unicycle_normal_wheel,
                                     test_point, 0_degrees, 100, veh_spawn_status::UNDAMAGED, false );
    REQUIRE( veh != nullptr );
    vehicle_part *wheel = setup_squish_test_return_wheel( here, test_point, veh );
    const item corpse = item::make_corpse( mon_zombie, calendar::turn );
    REQUIRE( ccb::domains::items::can_revive( corpse ) );
    REQUIRE( vehicle::hit_probability( corpse, wheel ) > 0.0 );
    here.add_item_or_charges( test_point, corpse );

    std::optional<item> following_item;
    SECTION( "corpse_is_the_last_item" ) {
    }
    SECTION( "corpse_is_followed_by_a_non_corpse" ) {
        following_item = item( itype_qt_steel_chunk );
    }
    SECTION( "corpse_is_followed_by_a_different_monster_corpse" ) {
        following_item = item::make_corpse( mon_zombie_soldier, calendar::turn );
    }
    if( following_item ) {
        here.add_item_or_charges( test_point, *following_item );
    }
    REQUIRE( ccb::domains::items::get_corpse_mon( *( here.i_at( test_point ).begin() ) ) ==
             ccb::domains::items::get_corpse_mon( corpse ) );

    const float material_factor = ccb::domains::items::chip_resistance( corpse,  true );
    REQUIRE( material_factor > 0 );
    const int power = static_cast<int>( std::ceil( material_factor ) );
    ccb::domains::maps::smash_items( here,  test_point, power, "test wheel", wheel, veh );

    int gibbed_corpses = 0;
    int following_items = 0;
    for( const item &ground_item : here.i_at( test_point ) ) {
        if( ground_item.is_corpse() &&
            ccb::domains::items::get_corpse_mon( ground_item ) == ccb::domains::items::get_corpse_mon(
                corpse ) ) {
            ++gibbed_corpses;
            CHECK( ground_item.has_flag( json_flag_GIBBED ) );
            CHECK_FALSE( ccb::domains::items::can_revive( ground_item ) );
        } else if( following_item && ground_item.typeId() == following_item->typeId() &&
                   ccb::domains::items::get_corpse_mon( ground_item ) == ccb::domains::items::get_corpse_mon( *
                           ( following_item ) ) ) {
            ++following_items;
            CHECK( ground_item.damage() == following_item->damage() );
        }
    }
    CHECK( gibbed_corpses == 1 );
    CHECK( following_items == ( following_item ? 1 : 0 ) );
}

TEST_CASE( "vehicle_wheels_damaged_by_running_over_items", "[vehicle]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms test_point( 60, 60, 0 );
    REQUIRE( !here.veh_at( test_point ) );


    SECTION( "Bicycle wheel vs variety of test items" ) {
        vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_unicycle_bike_wheel,
                                             test_point, 0_degrees, 100, veh_spawn_status::UNDAMAGED, false );
        vehicle_part *vp_wheel = setup_squish_test_return_wheel( here, test_point, veh_ptr );

        // CCB: wheel damage uses min( pow(ratio, 6.0), 0.2 ) instead of
        // pow(ratio, 2.0); ratio = item_hardness / wheel_hardness.
        const std::map<itype_id, double> test_items = {
            // Dangerous scenario: A chunk of steel on the road. ratio 1.0 -> capped at 0.2
            {itype_qt_steel_chunk, 0.2},
            // Unlikely scenario: An abandoned body pillow. ratio 0.75 -> 0.75^6
            {itype_test_bodypillow_cloth_item, 0.177978515625},
            // Player scenario: Running over people in your car. ratio 0.25 -> 0.25^6
            {itype_corpse_fake_TEST, 0.000244140625},
            // Final Destination: guaranteed-damage item, ratio >= 1.0 -> capped at 0.2
            {itype_test_guarantee_wheel_dmg, 0.2},
            // Finally, something big and squishy. ratio 0.125 -> 0.125^6
            {itype_test_squishy_fruit, 0.000003814697265625},
            // And to be sure: An item without the flag allowing it to damage wheels.
            {itype_corpse_fake_TEST_NODMG, 0.0}
        };


        run_squish_test( test_items, test_point, here, veh_ptr, vp_wheel );
    }

    SECTION( "Normal wheel vs variety of test items" ) {
        vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_unicycle_normal_wheel,
                                             test_point, 0_degrees, 100, veh_spawn_status::UNDAMAGED, false );
        vehicle_part *vp_wheel = setup_squish_test_return_wheel( here, test_point, veh_ptr );

        const std::map<itype_id, double> test_items = {
            {itype_qt_steel_chunk, 0.2},
            {itype_test_bodypillow_cloth_item, 0.177978515625},
            {itype_corpse_fake_TEST, 0.000244140625},
            {itype_test_guarantee_wheel_dmg, 0.2},
            {itype_test_squishy_fruit, 0.000003814697265625},
            {itype_corpse_fake_TEST_NODMG, 0.0}
        };

        run_squish_test( test_items, test_point, here, veh_ptr, vp_wheel );
    }

    SECTION( "Armored wheel vs variety of test items" ) {
        vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_unicycle_armored_wheel,
                                             test_point, 0_degrees, 100, veh_spawn_status::UNDAMAGED, false );
        vehicle_part *vp_wheel = setup_squish_test_return_wheel( here, test_point, veh_ptr );

        const std::map<itype_id, double> test_items = {
            {itype_qt_steel_chunk, 0.015625},
            {itype_test_bodypillow_cloth_item, 0.000011390625},
            {itype_corpse_fake_TEST, 0.000000015625},
            {itype_test_guarantee_wheel_dmg, 0.2},
            {itype_test_squishy_fruit, 0.000000000244140625},
            {itype_corpse_fake_TEST_NODMG, 0.0}
        };


        run_squish_test( test_items, test_point, here, veh_ptr, vp_wheel );
    }
}

static bool operator==( const vehicle_item_spawn &l, const vehicle_item_spawn &r )
{
    return l.pos == r.pos && l.mount_level == r.mount_level && l.chance == r.chance &&
           l.with_ammo == r.with_ammo && l.with_magazine == r.with_magazine && l.item_ids == r.item_ids &&
           // NOLINTNEXTLINE(misc-redundant-expression)
           l.item_groups == r.item_groups;
}

namespace merged_vehicle_airship_water_test
{

TEST_CASE( "buoyant_airship_stays_above_water_without_a_saved_flight_flag",
           "[vehicle][airship][water]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_id( "frame" ) ) >= 0 );
    const bool balloon = GENERATE( false, true );
    if( balloon ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_id( "airship_balloon" ) ) >= 0 );
    }
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    REQUIRE( veh->is_airship( here ) == balloon );
    here.ter_set( pos, ter_id( "t_water_dp" ) );
    ccb::domains::vehicles::kinematics::set_flying( *( veh ),  false );

    ccb::domains::vehicles::kinematics::check_falling_or_floating( *( veh ) );

    CHECK( veh->is_flying_in_air() == balloon );
    CHECK( veh->is_in_water( true ) == !balloon );
    if( balloon ) {
        CHECK( ccb::domains::vehicles::kinematics::act_on_map( *( veh ),  here ) == veh );
    }
}

} // namespace merged_vehicle_airship_water_test

namespace merged_vehicle_cache_test
{

static const vpart_location_id vpart_location_structure( "structure" );
static const vproto_id vehicle_prototype_test_van( "test_van" );

TEST_CASE( "removing_vehicle_part_clears_its_fake_from_map_cache",
           "[vehicle][vehicle_fake][cache]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_van, tripoint_bub_ms( 60, 60, 0 ),
                                     45_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );

    int fake_index = -1;
    for( const vpart_reference &part : veh->get_all_parts_with_fakes() ) {
        if( part.part().is_fake &&
            veh->parts_at_relative( part.mount_pos(), true, true ).size() == 1 &&
            veh->part( part.part().fake_part_to ).info().location != vpart_location_structure ) {
            fake_index = part.part_index();
            break;
        }
    }
    REQUIRE( fake_index >= 0 );
    const int real_index = veh->part( fake_index ).fake_part_to;
    const tripoint_bub_ms fake_position = veh->bub_part_pos( here, fake_index );
    const point_rel_ms fake_mount = veh->part( fake_index ).mount;
    const std::string real_type = veh->part( real_index ).info().id.str();
    REQUIRE( here.veh_at( fake_position ) );
    REQUIRE( here.veh_at( fake_position )->part_index() == static_cast<size_t>( fake_index ) );

    ccb::domains::vehicles::topology::remove_part( *( veh ),  veh->part( real_index ) );
    REQUIRE( veh->part( fake_index ).removed );
    std::vector<std::string> remaining_parts;
    for( const int index : veh->parts_at_relative( fake_mount, false, true ) ) {
        const vehicle_part &part = veh->part( index );
        remaining_parts.push_back( part.info().id.str() + " at " +
                                   veh->bub_part_pos( here, part ).to_string() );
    }
    CAPTURE( real_type, fake_mount, fake_position, veh->part( fake_index ).mount, remaining_parts );
    REQUIRE( veh->parts_at_relative( fake_mount, false, true ).empty() );

    const std::string diagnostics = capture_debugmsg_during( [&]() {
        const optional_vpart_position cached = here.veh_at( fake_position );
        CHECK_FALSE( cached );
        if( cached ) {
            ccb::domains::vehicles::interaction::get_display_of_tile( cached->vehicle(),  cached->mount_pos() );
        }
    } );
    CHECK( diagnostics.empty() );

    ccb::domains::vehicles::topology::part_removal_cleanup( *( veh ),  here );
    CHECK_FALSE( here.veh_at( fake_position ) );
}

TEST_CASE( "vehicle_overlays_survive_independent_floor_rebuilds", "[vehicle][cache]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_van, tripoint_bub_ms( 60, 60, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    ccb::domains::maps::build_map_cache( here, 0, true );
    const auto check = [&]() {
        for( const vpart_reference &part : veh->get_all_parts() ) {
            if( part.has_feature( VPFLAG_BOARDABLE ) && !part.part().is_broken() ) {
                const tripoint_bub_ms p = part.pos_bub( here );
                CHECK( here.access_cache( p.z() ).floor_cache[p.x()][p.y()] );
            }
            if( part.has_feature( VPFLAG_ROOF ) || part.has_feature( VPFLAG_OPAQUE ) ) {
                const tripoint_bub_ms p = part.pos_bub( here );
                CHECK( here.access_cache( p.z() + 1 ).floor_cache[p.x()][p.y()] );
            }
        }
    };
    check();
    ccb::domains::maps::build_map_cache( here, 0, true );
    check();
    here.set_floor_cache_dirty( 0 );
    here.set_floor_cache_dirty( 1 );
    ccb::domains::maps::build_floor_caches( here );
    ccb::domains::maps::build_map_cache( here, 0, true );
    check();
    const auto revision = veh->map_cache_revision;
    veh->refresh();
    CHECK( veh->map_cache_revision > revision );
    ccb::domains::maps::build_map_cache( here, 0, true );
    check();
}

} // namespace merged_vehicle_cache_test

namespace merged_vehicle_export_test
{

static const vproto_id vehicle_prototype_veh_export_test( "veh_export_test" );



TEST_CASE( "export_vehicle_test" )
{
    clear_map_without_vision();
    map &here = get_map();
    // Spawn the vehicle with fuel.
    vehicle *veh_ptr = get_map().add_vehicle( vehicle_prototype_veh_export_test, tripoint_bub_ms::zero,
                       0_degrees, -1, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh_ptr != nullptr );

    // To ensure the zones get placed.
    veh_ptr->set_owner( get_player_character() );
    veh_ptr->place_zones( here );
    veh_ptr->refresh( );
    veh_ptr->refresh_zones();

    std::ostringstream os;
    JsonOut jsout( os );
    vehicle_prototype::save_vehicle_as_prototype( *veh_ptr, jsout );
    const static std::string expected_veh_prototype =
        R"({"//1":"Although this vehicle can be readily spawned in game without further tweaking,","//2":"this is auto-generated by program, so please check against it before proceeding.","//3":"Only simple top-level items can be exported by this function.  Do not rely on this for exporting comestibles, containers, etc.","id":"/TO_BE_REPLACED/","type":"vehicle","name":"/TO_BE_REPLACED/","blueprint":["t&"],"parts":[{"x":0,"y":0,"parts":["frame#vertical_T_left",{"part":"tank_medium","fuel":"diesel"},"diesel_engine_v6","alternator_car","turret_mount",{"part":"turret_m240","ammo":100,"ammo_types":"762_51","ammo_qty":[500,500]},"seat#swivel_chair_front"]},{"x":0,"y":1,"parts":["frame#vertical_T_right",{"part":"veh_tools_workshop","tools":["water_purifier","pot","pan"]}]}],"items":[{"x":0,"y":0,"chance":100,"items":["saw"]}],"zones":[{"x":0,"y":0,"type":"LOOT_GUNS"}]})";
    CHECK( os.str() == expected_veh_prototype );

    // To ensure the exported prototype can be readily loaded.
    JsonValue jv = json_loader::from_string( os.str() );
    JsonObject jo = jv.get_object();

    // To suppress flexbuffer [error_skipped_members] error.
    jo.get_string( "id" );
    jo.get_string( "type" );

    // To check the exported prototype has up-to-date format and is correct.
    vehicle_prototype vpr;
    vpr.load( jo, "" );
    CHECK( vpr.item_spawns == ( *vehicle_prototype_veh_export_test ).item_spawns );
    CHECK( vpr.zone_defs == ( *vehicle_prototype_veh_export_test ).zone_defs );
    CHECK( vpr.parts == ( *vehicle_prototype_veh_export_test ).parts );
}

} // namespace merged_vehicle_export_test

namespace merged_vehicle_repair_fault_test
{

static const fault_id fault_engine_immobiliser( "fault_engine_immobiliser" );
static const fault_id fault_steel_pipe_bent( "fault_steel_pipe_bent" );
static const fault_id fault_steel_pipe_bent_heavy( "fault_steel_pipe_bent_heavy" );
static const skill_id skill_mechanics( "mechanics" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const vpart_id vpart_frame_handle( "frame_handle" );
static const vproto_id vehicle_prototype_none( "none" );

TEST_CASE( "vehicle_handle_repair_removes_damage_faults_once", "[vehicle][repair][fault]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    you.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    // Exercise the real repair completion without interactive tool selection.
    you.set_mutation( trait_DEBUG_HS );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, you.pos_bub(),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    const int index = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                      point_rel_ms::zero, vpart_frame_handle );
    REQUIRE( index >= 0 );
    vehicle_part &part = veh->part( index );
    SECTION( "broken_parts_can_still_be_replaced" ) {
        veh->set_hp( part, 0, false );
        REQUIRE( part.is_broken() );
        REQUIRE( veh_utils::repair_part( here, *veh, part, you ) );
        REQUIRE( veh->part_count_real() == 1 );
        CHECK_FALSE( veh->part( 0 ).is_broken() );
        CHECK( veh->part( 0 ).get_base().damage() == 0 );
        return;
    }
    SECTION( "damage_faults_do_not_leave_a_repair_loop" ) {
        const int wear = GENERATE( 0, 100 );
        const fault_id damage_fault = GENERATE( fault_steel_pipe_bent, fault_steel_pipe_bent_heavy );
        item base = part.get_base();
        base.set_degradation( wear );
        ccb::domains::items::force_set_damage( base,  1000 );
        REQUIRE( ccb::domains::items::set_fault( base,  damage_fault, true, nullptr, true ) );
        // A dedicated fault must survive a structural repair, even on an unusual part.
        REQUIRE( ccb::domains::items::set_fault( base,  fault_engine_immobiliser, true, nullptr, true ) );
        part.set_base( std::move( base ) );
        REQUIRE( part.is_repairable() );

        REQUIRE( veh_utils::repair_part( here, *veh, part, you ) );

        CHECK_FALSE( ccb::domains::items::has_fault_of_type( part.get_base(),  "mechanical_damage" ) );
        CHECK( ccb::domains::items::has_fault( part.get_base(),  fault_engine_immobiliser ) );
        CHECK( part.get_base().degradation() == wear );
        CHECK( part.get_base().damage() == wear );
        CHECK_FALSE( part.is_repairable() );
        const int experience = you.get_skill_level_object( skill_mechanics ).exercise( true );
        CHECK_FALSE( veh_utils::repair_part( here, *veh, part, you ) );
        CHECK( you.get_skill_level_object( skill_mechanics ).exercise( true ) == experience );
    }
}

} // namespace merged_vehicle_repair_fault_test

namespace merged_vehicle_unboard_state_test
{

static const vpart_id vpart_frame( "frame" );
static const vpart_id vpart_seat( "seat" );

static const vproto_id vehicle_prototype_none( "none" );

TEST_CASE( "unboarding_repairs_stale_passenger_state", "[vehicle][character]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms location( 60, 60, 0 );
    const bool npc_movement = GENERATE( false, true );
    get_avatar().setpos( here, npc_movement ? location + tripoint::south : location );
    Character &you = npc_movement ? static_cast<Character &>( spawn_npc( location.xy(),
                     "test_talker" ) ) :
                     get_avatar();
    const std::string state = GENERATE( "normal", "missing_flag", "missing_id", "missing_vehicle" );
    std::optional<vpart_reference> seat;
    if( state != "missing_vehicle" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, location, 0_degrees, 0 );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_frame ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_seat ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        ccb::domains::maps::board_vehicle( here,  location, &you );
        REQUIRE( you.body_state().in_vehicle );
        seat = here.veh_at( location ).part_with_feature( "BOARDABLE", true );
        REQUIRE( seat );
        if( state == "missing_flag" ) {
            seat->part().remove_flag( vp_flag::passenger_flag );
        } else if( state == "missing_id" ) {
            seat->part().passenger_id = character_id( 999999 );
        }
    } else {
        you.body_state().in_vehicle = true;
    }
    you.body_state().controlling_vehicle = true;
    const std::string diagnostics = capture_debugmsg_during( [&here, &location, &you, npc_movement]() {
        if( npc_movement ) {
            you.as_npc()->move_to( location + tripoint::east );
        } else {
            ccb::domains::maps::unboard_vehicle( here,  location );
        }
    } );
    CHECK( diagnostics.empty() );
    CHECK( you.pos_bub() == ( npc_movement ? location + tripoint::east : location ) );
    CHECK_FALSE( you.body_state().in_vehicle );
    CHECK_FALSE( you.body_state().controlling_vehicle );
    if( seat ) {
        CHECK_FALSE( seat->part().has_flag( vp_flag::passenger_flag ) );
    }
}

} // namespace merged_vehicle_unboard_state_test
