#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/body_part_set.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_iterator.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/map/map_vision_ops.h"

static const damage_type_id damage_heat( "heat" );
static const itype_id itype_test_extra_bodypart_clothing( "test_extra_bodypart_clothing" );
static const itype_id itype_test_protective_clothing( "test_protective_clothing" );

TEST_CASE( "clothing_warmth_ignores_absent_body_parts", "[character][clothing][warmth]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    const bodypart_id tail_long( "tail_long" );
    REQUIRE_FALSE( dummy.has_part( tail_long ) );
    dummy.wear_item( item( itype_test_extra_bodypart_clothing ), false );

    std::map<bodypart_id, int> warmth;
    const std::string debug_message = capture_debugmsg_during( [&] {
        warmth = dummy.inventory_state().worn.warmth( dummy );
    } );

    CHECK( debug_message.empty() );
    CHECK( warmth.at( body_part_torso ) == 20 );
    CHECK( warmth.count( tail_long ) == 0 );
}

TEST_CASE( "worn_clothing_provides_wind_resistance", "[character][clothing][wind]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    const std::map<bodypart_id, int> unprotected = ccb::domains::character::get_wind_resistance( dummy );
    CHECK( unprotected.at( body_part_torso ) == 0 );

    dummy.wear_item( item( itype_test_protective_clothing ), false );

    const std::map<bodypart_id, int> protected_parts = ccb::domains::character::get_wind_resistance( dummy );
    CHECK( protected_parts.at( body_part_torso ) == 100 );
    CHECK( protected_parts.at( body_part_head ) == 0 );
}

TEST_CASE( "wind_resistance_is_applied_independently_per_body_part", "[character][clothing][wind]" )
{
    avatar &dummy = get_avatar();
    clear_map();

    map &here = get_map();
    for( const tripoint_bub_ms &p : here.points_in_radius( dummy.pos_bub(), 1 ) ) {
        here.ter_set( p, ter_id( "t_grass" ) );
    }
    here.ter_set( dummy.pos_bub() + tripoint::above, ter_id( "t_open_air" ) );
    ccb::domains::maps::build_map_cache( here,  dummy.posz() );
    ccb::domains::maps::build_map_cache( here,  dummy.posz() + 1 );

    scoped_weather_override weather_clear( WEATHER_CLEAR );
    weather_clear.with_windspeed( 30 );
    restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    get_weather().forced_temperature = units::from_fahrenheit( -10 );

    const auto hand_frostbite_timer = [&]( const bool wear_protective_clothing ) {
        clear_character( dummy );
        dummy.set_all_parts_temp_cur( BODYTEMP_VERY_COLD );
        dummy.set_all_parts_temp_conv( BODYTEMP_VERY_COLD );
        dummy.set_part_frostbite_timer( body_part_hand_l, 0 );
        if( wear_protective_clothing ) {
            dummy.wear_item( item( itype_test_protective_clothing ), false );
        }

        ccb::domains::character::update_bodytemp( dummy );
        return dummy.get_part_frostbite_timer( body_part_hand_l );
    };

    // The test clothing protects only the torso.  It must not reduce the wind experienced by
    // the bare hand, which is processed later by update_bodytemp().
    const int unprotected = hand_frostbite_timer( false );
    const int torso_protected = hand_frostbite_timer( true );

    REQUIRE( unprotected > 8 );
    CHECK( torso_protected == unprotected );
}

TEST_CASE( "worn_clothing_protects_from_wetting", "[character][clothing][wetting]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    dummy.wear_item( item( itype_test_protective_clothing ), false );
    dummy.set_part_wetness( body_part_torso, 0 );
    dummy.set_part_wetness( body_part_head, 0 );

    ccb::domains::character::drench( dummy,  100, { body_part_torso }, false );
    CHECK( dummy.get_part_wetness( body_part_torso ) == 0 );

    ccb::domains::character::drench( dummy,  100, { body_part_head }, false );
    CHECK( dummy.get_part_wetness( body_part_head ) > 0 );
}

TEST_CASE( "worn_clothing_protects_from_heat", "[character][clothing][heat]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    const std::map<bodypart_id, int> unprotected = ccb::domains::character::get_all_armor_type( dummy,  damage_heat );
    dummy.wear_item( item( itype_test_protective_clothing ), false );
    const std::map<bodypart_id, int> protected_parts = ccb::domains::character::get_all_armor_type( dummy,  damage_heat );

    CHECK( protected_parts.at( body_part_torso ) > unprotected.at( body_part_torso ) );
    CHECK( protected_parts.at( body_part_head ) == unprotected.at( body_part_head ) );
}

TEST_CASE( "burnt_out_smoking_items_do_not_provide_wind_resistance", "[character][clothing][wind]" )
{
    for( const auto &smoking_item : {
             std::make_pair( "cig_lit", "cig_butt" ),
             std::make_pair( "cigar_lit", "cigar_butt" ),
             std::make_pair( "joint_lit", "joint_roach" )
         } ) {
        CAPTURE( smoking_item.first );
        avatar &dummy = get_avatar();
        clear_character( dummy );
        dummy.wear_item( item( itype_test_protective_clothing ), false );
        const auto expected = dummy.inventory_state().worn.wind_resistance( dummy );
        const auto worn = dummy.wear_item( item( itype_id( smoking_item.first ) ), false );
        REQUIRE( worn.has_value() );
        // Smoking converts the worn item in place when it burns out.
        ( **worn ).convert( itype_id( smoking_item.second ) );
        REQUIRE( ccb::domains::items::get_covered_body_parts( ( **worn ) ).none() );
        std::map<bodypart_id, int> actual;
        const std::string debug_message = capture_debugmsg_during( [&] {
            actual = dummy.inventory_state().worn.wind_resistance( dummy );
        } );
        CHECK( debug_message.empty() );
        CHECK( actual == expected );
    }
}
