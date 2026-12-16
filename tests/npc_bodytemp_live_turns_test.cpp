#include <sstream>
#include <string>

#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/pimpl.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_location.h"
#include "domains/items/item_transformation.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"

static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_cold( "cold" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_hot_speed( "hot_speed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_wet( "wet" );
static const itype_id itype_apron_leather( "apron_leather" );
static const itype_id itype_sweater( "sweater" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const trait_id trait_DEBUG_NODMG( "DEBUG_NODMG" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );

static void on_load_test( npc &who, const time_duration &from, const time_duration &to )
{
    calendar::turn = calendar::turn_zero + from;
    who.on_unload();
    calendar::turn = calendar::turn_zero + to;
    who.on_load( &get_map() );
}

TEST_CASE( "npc_bodytemp_updates_during_turn", "[npc][needs]" )
{
    clear_map_without_vision();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero;
    weather_manager &weather = get_weather();
    const restore_on_out_of_scope restore_temperature( weather.forced_temperature );
    weather.forced_temperature = 0_C;

    npc &guy = spawn_npc( { 50, 50 }, "test_talker" );
    clear_character( guy, true );
    guy.set_all_parts_temp_conv( BODYTEMP_NORM );
    guy.set_all_parts_temp_cur( BODYTEMP_NORM );

    SECTION( "cools on consecutive turns including the body update boundary" ) {
        for( calendar::turn += 8_seconds; calendar::turn <= calendar::turn_zero + 11_seconds;
             calendar::turn += 1_turns ) {
            const units::temperature before = guy.get_part_temp_cur( body_part_torso );
            guy.npc_update_body();
            CAPTURE( to_turn<int>( calendar::turn ) );
            CHECK( guy.get_part_temp_conv( body_part_torso ) < BODYTEMP_NORM );
            CHECK( guy.get_part_temp_cur( body_part_torso ) < before );
        }
    }

    SECTION( "cached convergence updates and clears cold penalties" ) {
        const restore_on_out_of_scope restore_wind( weather.windspeed );
        weather.windspeed = 0;
        weather.forced_temperature = 19_C;
        guy.npc_update_body();
        REQUIRE( guy.get_part_temp_conv( body_part_torso ) > BODYTEMP_COLD + 1_C_delta );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_VERY_COLD - 0.5_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_effect_int( effect_cold, body_part_torso ) == 2 );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_VERY_COLD - 0.001_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_torso ) > BODYTEMP_VERY_COLD );
        CHECK( guy.get_effect_int( effect_cold, body_part_torso ) == 1 );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_COLD - 0.001_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_torso ) > BODYTEMP_COLD );
        CHECK_FALSE( guy.has_effect( effect_cold, body_part_torso ) );
    }

    SECTION( "cached cooling updates hot and hot speed tiers separately" ) {
        const restore_on_out_of_scope restore_wind( weather.windspeed );
        weather.windspeed = 0;
        guy.npc_update_body();
        REQUIRE( guy.get_part_temp_conv( body_part_torso ) < BODYTEMP_NORM );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_VERY_HOT + 1.5_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_effect_int( effect_hot, body_part_torso ) == 2 );
        CHECK( guy.get_effect_int( effect_hot_speed, body_part_torso ) == 2 );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_VERY_HOT + 0.001_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_torso ) < BODYTEMP_VERY_HOT );
        CHECK( guy.get_effect_int( effect_hot, body_part_torso ) == 1 );
        CHECK( guy.get_effect_int( effect_hot_speed, body_part_torso ) == 1 );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_HOT + BODYTEMP_THRESHOLD + 0.001_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_effect_int( effect_hot, body_part_torso ) == 1 );
        CHECK_FALSE( guy.has_effect( effect_hot_speed, body_part_torso ) );

        guy.set_part_temp_cur( body_part_torso, BODYTEMP_HOT + 0.001_C_delta );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_torso ) < BODYTEMP_HOT );
        CHECK_FALSE( guy.has_effect( effect_hot, body_part_torso ) );
    }

    SECTION( "a scorching hand does not speed up frostbite updates on a cold foot" ) {
        const restore_on_out_of_scope restore_wind( weather.windspeed );
        weather.windspeed = 0;
        weather.forced_temperature = units::from_celsius( -25 );
        guy.set_part_temp_cur( body_part_foot_l, BODYTEMP_VERY_COLD );

        calendar::turn += 10_seconds;
        guy.npc_update_body();
        const int timer = guy.get_part_frostbite_timer( body_part_foot_l );
        REQUIRE( timer > 0 );

        calendar::turn += 1_turns;
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 2_C_delta );
        guy.npc_update_body();
        REQUIRE( guy.get_part( body_part_hand_l )->has_heat_exposure() );
        CHECK( guy.get_part_frostbite_timer( body_part_foot_l ) == timer );
    }

    SECTION( "activation refreshes thermal targets without advancing temperature or drying" ) {
        const override_option npc_food( "NO_NPC_FOOD", "false" );
        ccb::domains::character::drench( guy, 100, { body_part_torso }, false );
        const int wetness = guy.get_part_wetness( body_part_torso );
        REQUIRE( wetness > 0 );
        // A temperature difference also reveals unintended heat equalization.
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_VERY_HOT );
        guy.set_part_frostbite_timer( body_part_hand_l, 100 );

        on_load_test( guy, 0_seconds, 30_minutes );

        CHECK( guy.get_part_temp_conv( body_part_torso ) < BODYTEMP_NORM );
        CHECK( guy.get_part_temp_cur( body_part_torso ) == BODYTEMP_NORM );
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_VERY_HOT );
        CHECK( guy.get_part_frostbite_timer( body_part_hand_l ) == 100 );
        CHECK( guy.get_part_wetness( body_part_torso ) == wetness );

        guy.npc_update_body();
        const units::temperature after = guy.get_part_temp_cur( body_part_hand_l );
        CHECK( after < BODYTEMP_VERY_HOT );
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) == after );
    }
}

TEST_CASE( "worn_item_transformation_only_refreshes_equilibrium", "[npc][needs][transform]" )
{
    clear_map_without_vision();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_turns;
    weather_manager &weather = get_weather();
    const restore_on_out_of_scope restore_temperature( weather.forced_temperature );
    weather.forced_temperature = 19_C;

    standard_npc guy( &g->runtime(), "Thermal test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( guy, true );
    guy.inventory_state().worn.wear_item( guy, item( itype_apron_leather ), false, false );
    REQUIRE( guy.inventory_state().worn.top_items_loc( guy ).size() == 1 );
    item_location garment = guy.inventory_state().worn.top_items_loc( guy ).front();
    ccb::domains::character::update_bodytemp( guy );
    const units::temperature target = guy.get_part_temp_conv( body_part_torso );

    guy.set_all_parts_temp_cur( BODYTEMP_NORM );
    const units::temperature hand_temperature = BODYTEMP_SCORCHING + 2_C_delta;
    guy.set_part_temp_cur( body_part_hand_l, hand_temperature );
    guy.set_part_frostbite_timer( body_part_hand_l, 100 );
    ccb::domains::character::drench( guy, 100, { body_part_foot_l }, false );
    const int wetness = guy.get_part_wetness( body_part_foot_l );
    REQUIRE( wetness > 0 );

    item_transformation transform;
    transform.target = itype_sweater;
    transform.transform( &guy, *garment );

    REQUIRE( guy.is_wearing( itype_sweater ) );
    CHECK( guy.get_part_temp_conv( body_part_torso ) > target );
    CHECK( guy.get_part_temp_cur( body_part_torso ) == BODYTEMP_NORM );
    CHECK( guy.get_part_temp_cur( body_part_arm_l ) == BODYTEMP_NORM );
    CHECK( guy.get_part_temp_cur( body_part_hand_l ) == hand_temperature );
    CHECK( guy.get_part_frostbite_timer( body_part_hand_l ) == 100 );
    CHECK( guy.get_part_wetness( body_part_foot_l ) == wetness );
    CHECK_FALSE( guy.has_effect( effect_hot, body_part_hand_l ) );
    REQUIRE_FALSE( guy.get_part( body_part_hand_l )->has_heat_exposure() );

    guy.npc_update_body();
    CHECK( guy.get_part( body_part_hand_l )->has_heat_exposure() );
}

TEST_CASE( "npc_dries_on_live_turns_regardless_of_food_needs", "[npc][needs]" )
{
    clear_map_without_vision();
    const bool no_food = GENERATE( false, true );
    CAPTURE( no_food );
    const override_option npc_food( "NO_NPC_FOOD", no_food ? "true" : "false" );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero;
    weather_manager &weather = get_weather();
    const restore_on_out_of_scope restore_temperature( weather.forced_temperature );
    const restore_on_out_of_scope restore_drying_temperature( weather.weather_precise->temperature );
    const restore_on_out_of_scope restore_humidity( weather.weather_precise->humidity );
    weather.forced_temperature = 19_C;
    weather.weather_precise->temperature = 19_C;
    weather.weather_precise->humidity = 40.0;

    standard_npc guy( &g->runtime(), "Wet NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( guy, true );
    ccb::domains::character::drench( guy, 100, { body_part_torso }, false );
    const int wetness = guy.get_part_wetness( body_part_torso );
    REQUIRE( wetness > 0 );

    calendar::turn += 1_turns;
    guy.npc_update_body();
    CHECK( guy.has_effect( effect_wet, body_part_torso ) );
    const int after_drying = guy.get_part_wetness( body_part_torso );
    CHECK( after_drying < wetness );
    const units::temperature after_cooling = guy.get_part_temp_cur( body_part_torso );
    guy.npc_update_body();
    CHECK( guy.get_part_wetness( body_part_torso ) == after_drying );
    CHECK( guy.get_part_temp_cur( body_part_torso ) == after_cooling );

    while( calendar::turn < calendar::turn_zero + 10_minutes &&
           guy.get_part_wetness( body_part_torso ) > 0 ) {
        calendar::turn += 1_turns;
        guy.npc_update_body();
    }
    CHECK( guy.get_part_wetness( body_part_torso ) == 0 );
    calendar::turn += 1_turns;
    guy.npc_update_body();
    CHECK_FALSE( guy.has_effect( effect_wet, body_part_torso ) );
}

TEST_CASE( "npc_heat_exposure_samples_live_turns", "[npc][needs][thermal_burn]" )
{
    clear_map_without_vision();
    const override_option npc_food( "NO_NPC_FOOD", "false" );
    const override_option no_contact_wounds( "WOUND_CHANCE", "0" );
    restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero;
    restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    get_weather().forced_temperature = 19_C;
    const restore_on_out_of_scope restore_wind( get_weather().windspeed );
    get_weather().windspeed = 0;

    standard_npc guy( &g->runtime(), "Thermal test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( guy, true );
    const bodypart &arm = *guy.get_part( body_part_arm_l );
    const auto heat_for = []( npc & actor, int turns ) {
        for( int i = 0; i < turns; ++i ) {
            calendar::turn += 1_turns;
            actor.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 2_C_delta );
            actor.npc_update_body();
        }
    };

    SECTION( "disabling NPC food does not freeze temperature or prevent heat wounds" ) {
        const override_option no_food( "NO_NPC_FOOD", "true" );
        calendar::turn += 1_turns;
        heat_for( guy, 29 );
        REQUIRE_FALSE( arm.has_wounds() );
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 2_C_delta );
        const auto before = guy.get_part_temp_cur( body_part_hand_l );
        calendar::turn += 1_turns;
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) < before );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "a contact hit contributes its post-convergence temperature" ) {
        calendar::turn += 1_turns;
        heat_for( guy, 29 );
        REQUIRE_FALSE( arm.has_wounds() );
        calendar::turn += 1_turns;
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING - 0.25_C_delta );
        guy.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 3 ) );
        const units::temperature heated = guy.get_part_temp_cur( body_part_hand_l );
        REQUIRE( heated > BODYTEMP_SCORCHING );
        REQUIRE_FALSE( arm.has_wounds() );
        guy.npc_update_body();
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) < heated );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "a briefly scorching hand cools before it can blister" ) {
        get_weather().forced_temperature = 0_C;
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 0.4_C_delta );
        for( int i = 0; i < 40; ++i ) {
            calendar::turn += 1_turns;
            guy.npc_update_body();
        }
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) < BODYTEMP_SCORCHING );
        CHECK_FALSE( arm.has_wounds() );
    }

    SECTION( "a stale hot target does not keep the hand scorching after leaving the heat" ) {
        get_weather().forced_temperature = 100_C;
        guy.npc_update_body();
        REQUIRE( guy.get_part_temp_conv( body_part_hand_l ) > BODYTEMP_SCORCHING );

        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 0.01_C_delta );
        get_weather().forced_temperature = 0_C;
        calendar::turn += 1_turns;
        guy.npc_update_body();

        CHECK( guy.get_part_temp_conv( body_part_hand_l ) < BODYTEMP_SCORCHING );
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) < BODYTEMP_SCORCHING );
    }

    SECTION( "stronger local heat can keep a borderline part scorching despite its cached target" ) {
        get_weather().forced_temperature = 0_C;
        guy.npc_update_body();
        REQUIRE( guy.get_part_temp_conv( body_part_hand_l ) < BODYTEMP_NORM );

        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 0.01_C_delta );
        get_weather().forced_temperature = 100_C;
        calendar::turn += 1_turns;
        guy.npc_update_body();

        CHECK( guy.get_part_temp_conv( body_part_hand_l ) > BODYTEMP_SCORCHING );
        CHECK( guy.get_part( body_part_hand_l )->has_heat_exposure() );
    }

    SECTION( "a stationary or moving NPC samples new local heat before crossing the threshold" ) {
        const bool move_to_heat = GENERATE( false, true );
        CAPTURE( move_to_heat );
        weather_manager &weather = get_weather();
        const restore_on_out_of_scope restore_ambient( weather.temperature );
        const restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
        g->sim_world().new_game = false;
        weather.temperature = 19_C;
        weather.forced_temperature.reset();
        weather.clear_temp_cache();

        map &here = get_map();
        const tripoint_bub_ms cool_at( 5 * SEEX - 1, 50, 0 );
        const tripoint_bub_ms hot_at = move_to_heat ? cool_at + point::east : cool_at;
        const units::temperature_delta original_mod =
            ccb::domains::maps::get_temperature_mod( here, hot_at );
        const on_out_of_scope restore_tile( [&]() {
            ccb::domains::maps::set_temperature_mod( here, hot_at, original_mod );
            weather.clear_temp_cache();
        } );
        guy.setpos( here, cool_at, false );
        guy.npc_update_body();
        REQUIRE( guy.get_part_temp_conv( body_part_hand_l ) < BODYTEMP_SCORCHING );

        const units::temperature before = move_to_heat ? BODYTEMP_NORM :
                                          BODYTEMP_SCORCHING - 1.25_C_delta;
        guy.set_part_temp_cur( body_part_hand_l, before );
        ccb::domains::maps::set_temperature_mod( here, hot_at,
                move_to_heat ? 150_C_delta : 4000_C_delta );
        if( move_to_heat ) {
            guy.setpos( here, hot_at, false );
        }
        calendar::turn += 1_turns;
        weather.clear_temp_cache();
        guy.npc_update_body();

        CHECK( guy.get_part_temp_conv( body_part_hand_l ) > BODYTEMP_SCORCHING );
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) > before );
        CHECK( ( guy.get_part_temp_cur( body_part_hand_l ) > BODYTEMP_SCORCHING ) == !move_to_heat );
        CHECK( guy.get_part( body_part_hand_l )->has_heat_exposure() == !move_to_heat );
    }

    SECTION( "immersion can cool a scorching part without a change in the air sample" ) {
        const bool move_to_water = GENERATE( false, true );
        CAPTURE( move_to_water );
        weather_manager &weather = get_weather();
        const restore_on_out_of_scope restore_humidity( weather.weather_precise->humidity );
        const restore_on_out_of_scope restore_weather( weather.weather_id );
        weather.weather_precise->humidity = 0;
        weather.weather_id = weather_type_id( "clear" );
        weather.forced_temperature = 60_C;
        calendar::turn += 1_turns;
        heat_for( guy, 29 );
        REQUIRE_FALSE( arm.has_wounds() );

        const units::temperature cached_target = guy.get_part_temp_conv( body_part_hand_l );
        REQUIRE( cached_target > BODYTEMP_VERY_HOT );
        REQUIRE( cached_target < BODYTEMP_SCORCHING );
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 0.01_C_delta );

        map &here = get_map();
        const tripoint_bub_ms water_at = move_to_water ? guy.pos_bub() + point::east : guy.pos_bub();
        here.ter_set( water_at, ter_t_water_dp );
        if( move_to_water ) {
            guy.setpos( here, water_at, false );
        }
        calendar::turn += 1_turns;
        guy.npc_update_body();

        CHECK( guy.get_part_temp_conv( body_part_hand_l ) < cached_target );
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) < BODYTEMP_SCORCHING );
        CHECK_FALSE( arm.has_wounds() );
    }

    SECTION( "a hot endpoint does not retroactively replace a cooling turn" ) {
        heat_for( guy, 28 );
        calendar::turn += 1_turns;
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_NORM );
        guy.npc_update_body();

        calendar::turn += 1_turns;
        guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 5_C_delta );
        guy.npc_update_body();
        REQUIRE_FALSE( arm.has_wounds() );
        heat_for( guy, 1 );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "a clock jump and repeated samples add only the current turn" ) {
        heat_for( guy, 28 );
        calendar::turn += 5_minutes + 2_turns;
        guy.npc_update_body();
        guy.npc_update_body();
        REQUIRE_FALSE( arm.has_wounds() );
        heat_for( guy, 1 );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "reload preserves the pending dose without processing the same turn again" ) {
        heat_for( guy, 29 );
        REQUIRE_FALSE( arm.has_wounds() );
        std::ostringstream saved;
        JsonOut out( saved );
        guy.serialize( out );

        npc restored;
        restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
        restored.on_load( &get_map() );
        const on_out_of_scope unload( [&restored]() {
            restored.on_unload();
        } );
        const bodypart &restored_arm = *restored.get_part( body_part_arm_l );
        const units::temperature before = restored.get_part_temp_cur( body_part_hand_l );
        restored.npc_update_body();
        CHECK( restored.get_part_temp_cur( body_part_hand_l ) == before );
        REQUIRE_FALSE( restored_arm.has_wounds() );
        calendar::turn += 1_turns;
        restored.npc_update_body();
        CHECK( restored_arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "activation does not sample time spent off the active map" ) {
        heat_for( guy, 29 );
        REQUIRE_FALSE( arm.has_wounds() );
        on_load_test( guy, 29_seconds, 5_minutes );
        REQUIRE_FALSE( arm.has_wounds() );
        guy.npc_update_body();
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "temporary invulnerability cannot consume a crossing" ) {
        const bool incorporeal = GENERATE( false, true );
        CAPTURE( incorporeal );
        heat_for( guy, 29 );
        if( incorporeal ) {
            guy.add_effect( effect_incorporeal, 5_minutes );
        } else {
            guy.set_mutation( trait_DEBUG_NODMG );
        }
        heat_for( guy, 125 );
        REQUIRE_FALSE( arm.has_wounds() );
        if( incorporeal ) {
            guy.remove_effect( effect_incorporeal );
        } else {
            guy.unset_mutation( trait_DEBUG_NODMG );
        }
        heat_for( guy, 29 );
        REQUIRE_FALSE( arm.has_wounds() );
        heat_for( guy, 1 );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }
}
