#include <string>
#include <unordered_set>

#include "cata_catch.h"
#include "avatar.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"

static const itype_id itype_bag_plastic( "bag_plastic" );
static const itype_id itype_bow_saw( "bow_saw" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_test_battery_disposable( "test_battery_disposable" );
static const itype_id itype_test_glaive( "test_glaive" );
static const itype_id itype_test_pants_fur( "test_pants_fur" );

static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_ITEM_GROUP( "LOOT_ITEM_GROUP" );

using pset = std::unordered_set<tripoint_abs_ms>;

TEST_CASE( "zones_custom", "[zones]" )
{
    WHEN( "overlapping custom zones" ) {
        clear_map_without_vision();
        map &m = get_map();
        tripoint_abs_ms const zone_loc = m.get_abs( tripoint_bub_ms{ 5, 5, 0 } );
        tripoint_abs_ms const zone_hammer_end = zone_loc + tripoint::north;
        tripoint_abs_ms const zone_bowsaw_end = zone_loc + tripoint::south;
        tripoint_abs_ms const zone_testgroup_end = zone_loc + tripoint::east;
        tripoint_abs_ms const zone_groupbatt_end = zone_loc + tripoint::west;
        tripoint_abs_ms const where = m.get_abs( tripoint_bub_ms::zero );
        item hammer( itype_hammer );
        item bow_saw( itype_bow_saw );
        item pants_fur( itype_test_pants_fur );
        item batt( itype_test_battery_disposable );
        item bag_plastic( itype_bag_plastic );
        item nested_batt( itype_test_battery_disposable );
        int const num = GENERATE( 1, 2 );
        for( int i = 0; i < num; i++ ) {
            bag_plastic.put_in( nested_batt, pocket_type::CONTAINER );
        }
        CAPTURE( num, bag_plastic.display_name() );

        mapgen_place_zone( zone_loc + tripoint::north_west, zone_loc + tripoint::south_east,
                           zone_type_LOOT_CUSTOM, your_fac, {}, "completely unrelated overlap" );
        mapgen_place_zone( zone_loc, zone_hammer_end, zone_type_LOOT_CUSTOM, your_fac, {},
                           "hammer" );
        mapgen_place_zone( zone_loc, zone_bowsaw_end, zone_type_LOOT_CUSTOM, your_fac, {},
                           "c:tools,-hammer" );
        mapgen_place_zone( zone_loc, zone_testgroup_end, zone_type_LOOT_ITEM_GROUP, your_fac, {},
                           "test_event_item_spawn" );
        mapgen_place_zone( zone_loc, zone_groupbatt_end, zone_type_LOOT_ITEM_GROUP, your_fac, {},
                           "test_group_disp" );
        tripoint_abs_ms const m_zone_loc = m.get_abs( tripoint_bub_ms{-5, -5, 0 } );
        mapgen_place_zone( m_zone_loc, m_zone_loc, zone_type_LOOT_CUSTOM, your_fac, {},
                           "plastic bag" );

        zone_manager &zmgr = get_zone_manager();
        REQUIRE( zmgr.get_near_zone_type_for_item( hammer, where ) == zone_type_LOOT_CUSTOM );
        REQUIRE( zmgr.get_near_zone_type_for_item( bow_saw, where ) == zone_type_LOOT_CUSTOM );
        REQUIRE( !zmgr.get_near_zone_type_for_item( item( itype_test_glaive ), where ).is_valid() );
        REQUIRE( zmgr.get_near_zone_type_for_item( pants_fur, where ) ==
                 zone_type_LOOT_ITEM_GROUP );
        REQUIRE( zmgr.get_near_zone_type_for_item( batt, where ) == zone_type_LOOT_ITEM_GROUP );
        // this should match both types but custom zone comes first
        REQUIRE( zmgr.get_near_zone_type_for_item( bag_plastic, where ) == zone_type_LOOT_CUSTOM );

        pset const hammerpoints =
            zmgr.get_near( zone_type_LOOT_CUSTOM, where, MAX_VIEW_DISTANCE, &hammer );
        REQUIRE( hammerpoints.count( tripoint_abs_ms( zone_loc ) ) == 1 );
        REQUIRE( hammerpoints.count( tripoint_abs_ms( zone_hammer_end ) ) == 1 );
        REQUIRE( hammerpoints.count( tripoint_abs_ms( zone_bowsaw_end ) ) == 0 );
        REQUIRE( hammerpoints.count( tripoint_abs_ms( zone_testgroup_end ) ) == 0 );
        REQUIRE( hammerpoints.count( tripoint_abs_ms( zone_groupbatt_end ) ) == 0 );
        pset const bowsawpoints =
            zmgr.get_near( zone_type_LOOT_CUSTOM, where, MAX_VIEW_DISTANCE, &bow_saw );
        REQUIRE( bowsawpoints.count( tripoint_abs_ms( zone_loc ) ) == 1 );
        REQUIRE( bowsawpoints.count( tripoint_abs_ms( zone_hammer_end ) ) == 0 );
        REQUIRE( bowsawpoints.count( tripoint_abs_ms( zone_bowsaw_end ) ) == 1 );
        REQUIRE( bowsawpoints.count( tripoint_abs_ms( zone_testgroup_end ) ) == 0 );
        REQUIRE( bowsawpoints.count( tripoint_abs_ms( zone_groupbatt_end ) ) == 0 );
        pset const testgrouppoints =
            zmgr.get_near( zone_type_LOOT_ITEM_GROUP, where, MAX_VIEW_DISTANCE, &pants_fur );
        REQUIRE( testgrouppoints.count( tripoint_abs_ms( zone_loc ) ) == 1 );
        REQUIRE( testgrouppoints.count( tripoint_abs_ms( zone_hammer_end ) ) == 0 );
        REQUIRE( testgrouppoints.count( tripoint_abs_ms( zone_bowsaw_end ) ) == 0 );
        REQUIRE( testgrouppoints.count( tripoint_abs_ms( zone_testgroup_end ) ) == 1 );
        REQUIRE( testgrouppoints.count( tripoint_abs_ms( zone_groupbatt_end ) ) == 0 );
        pset const groupbattpoints =
            zmgr.get_near( zone_type_LOOT_ITEM_GROUP, where, MAX_VIEW_DISTANCE, &batt );
        REQUIRE( groupbattpoints.count( tripoint_abs_ms( zone_loc ) ) == 1 );
        REQUIRE( groupbattpoints.count( tripoint_abs_ms( zone_hammer_end ) ) == 0 );
        REQUIRE( groupbattpoints.count( tripoint_abs_ms( zone_bowsaw_end ) ) == 0 );
        REQUIRE( groupbattpoints.count( tripoint_abs_ms( zone_testgroup_end ) ) == 0 );
        REQUIRE( groupbattpoints.count( tripoint_abs_ms( zone_groupbatt_end ) ) == 1 );
        pset const nestedbattpoints =
            zmgr.get_near( zone_type_LOOT_ITEM_GROUP, where, MAX_VIEW_DISTANCE, &bag_plastic );
        REQUIRE( nestedbattpoints.count( tripoint_abs_ms( zone_loc ) ) == 1 );
        REQUIRE( nestedbattpoints.count( tripoint_abs_ms( zone_hammer_end ) ) == 0 );
        REQUIRE( nestedbattpoints.count( tripoint_abs_ms( zone_bowsaw_end ) ) == 0 );
        REQUIRE( nestedbattpoints.count( tripoint_abs_ms( zone_testgroup_end ) ) == 0 );
        REQUIRE( nestedbattpoints.count( tripoint_abs_ms( zone_groupbatt_end ) ) == 1 );
        pset const nbp2 =
            zmgr.get_near( zone_type_LOOT_CUSTOM, where, MAX_VIEW_DISTANCE, &bag_plastic );
        REQUIRE( nbp2.count( tripoint_abs_ms( zone_loc ) ) == 0 );
        REQUIRE( nbp2.count( tripoint_abs_ms( zone_hammer_end ) ) == 0 );
        REQUIRE( nbp2.count( tripoint_abs_ms( zone_bowsaw_end ) ) == 0 );
        REQUIRE( nbp2.count( tripoint_abs_ms( zone_testgroup_end ) ) == 0 );
        REQUIRE( nbp2.count( tripoint_abs_ms( zone_groupbatt_end ) ) == 0 );
        REQUIRE( nbp2.count( tripoint_abs_ms( m_zone_loc ) ) == 1 ); // container matches this zone
    }
}

TEST_CASE( "crafting_storage_zone_supplies_tools_and_materials_across_walls",
           "[zones][crafting][construction]" )
{
    clear_avatar();
    clear_map_without_vision();
    set_time( calendar::turn_zero + 12_hours );
    zone_manager &zmgr = get_zone_manager();
    zmgr.clear();

    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms player_pos( 20, 20, 0 );
    const tripoint_bub_ms storage_pos( 38, 20, 0 ); // 18 tiles away, inside enclosed walls
    you.setpos( here, player_pos );

    // Enclose storage_pos completely with solid walls so clear_path / 6-tile flood cannot reach it.
    for( int dx = -1; dx <= 1; ++dx ) {
        for( int dy = -1; dy <= 1; ++dy ) {
            const tripoint_bub_ms p = storage_pos + tripoint( dx, dy, 0 );
            here.ter_set( p, p == storage_pos ? ter_id( "t_floor" ) : ter_id( "t_wall" ) );
            here.furn_set( p, furn_str_id::NULL_ID() );
            here.i_clear( p );
        }
    }

    here.add_item( storage_pos, item( itype_hammer ) );
    for( int i = 0; i < 12; ++i ) {
        here.add_item_or_charges( storage_pos, item( itype_id( "2x4" ) ) );
    }
    here.add_item_or_charges( storage_pos, item( itype_id( "nail" ), calendar::turn, 40 ) );

    const recipe_id rec_nailboard( "nailboard" );
    REQUIRE( rec_nailboard.is_valid() );
    you.learn_recipe( &*rec_nailboard );

    const tripoint_bub_ms build_target = player_pos + tripoint::east;
    here.ter_set( build_target, ter_str_id( "t_dirt" ) );
    here.furn_set( build_target, furn_str_id::NULL_ID() );
    const construction_str_id constr_wall( "constr_wall_half" );
    for( const auto &[skill, level] : constr_wall->required_skills ) {
        you.set_skill_level( skill, level );
        you.set_knowledge_level( skill, level );
    }

    // Without CRAFTING_STORAGE zone, walled-off supplies 18 tiles away are unreachable.
    CHECK( you.max_quality( quality_id( "HAMMER" ), pickup_range ) <= 0 );
    CHECK_FALSE( you.can_make( &*rec_nailboard, 1 ) );
    CHECK_FALSE( construction_selection::prepare(
                     you, constr_wall.obj(), here.get_abs( build_target ), true ).has_value() );

    // Designate CRAFTING_STORAGE on storage_pos -> cache invalidates immediately via zone_revision.
    const zone_type_id zone_type_CRAFTING_STORAGE( "CRAFTING_STORAGE" );
    REQUIRE( zmgr.has_type( zone_type_CRAFTING_STORAGE ) );
    const tripoint_abs_ms abs_storage = here.get_abs( storage_pos );
    zmgr.add( "Warehouse", zone_type_CRAFTING_STORAGE, your_fac, false, true,
              abs_storage, abs_storage );

    CHECK( you.max_quality( quality_id( "HAMMER" ), pickup_range ) >= 2 );
    CHECK( you.can_make( &*rec_nailboard, 1 ) );
    CHECK( ccb::domains::character::can_start_craft(
               you, &*rec_nailboard, recipe_filter_flags::none, 1 ) );

    // Outdoor construction directly prepares and consumes materials from the indoor supply zone.
    std::optional<construction_selection> selected =
        construction_selection::prepare( you, constr_wall.obj(), here.get_abs( build_target ),
                                         true );
    REQUIRE( selected.has_value() );
    REQUIRE( selected->start( you ) );
    CHECK( ccb::domains::maps::partial_con_at( here, build_target ) != nullptr );
    you.cancel_activity();

    // Out of 30-tile range (> 30 tiles away), the supply zone is no longer reachable.
    you.setpos( here, tripoint_bub_ms( 2, 20, 0 ) ); // 36 tiles away
    CHECK( you.max_quality( quality_id( "HAMMER" ), pickup_range ) <= 0 );
    CHECK_FALSE( you.can_make( &*rec_nailboard, 1 ) );

    zmgr.clear();
}
