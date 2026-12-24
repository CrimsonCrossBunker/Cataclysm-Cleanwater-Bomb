#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "options_helpers.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "test_statistics.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_took_flumed( "took_flumed" );

static const itype_id itype_rock( "rock" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const json_character_flag json_flag_TOUGH_FEET( "TOUGH_FEET" );
static const matype_id style_brawling( "style_brawling" );
static const skill_id skill_unarmed( "unarmed" );
static const trait_id trait_TOUGH_FEET( "TOUGH_FEET" );

static const vpart_id vpart_aisle( "aisle" );
static const vpart_id vpart_ladder_3( "ladder_3" );
static const vproto_id vehicle_prototype_test_turret_rig( "test_turret_rig" );

static constexpr tripoint_bub_ms attacker_location{ 65, 65, 0 };

static void reset_caches( int a_zlev, int t_zlev )
{
    Character &you = get_player_character();
    map &here = get_map();
    g->reset_light_level();
    // Why twice? See vision_test.cpp
    here.invalidate_visibility_cache();
    here.update_visibility_cache( a_zlev );
    here.invalidate_map_cache( a_zlev );
    ccb::domains::maps::build_map_cache( here,  a_zlev );
    here.invalidate_visibility_cache();
    here.update_visibility_cache( a_zlev );
    here.invalidate_map_cache( a_zlev );
    ccb::domains::maps::build_map_cache( here,  a_zlev );
    if( a_zlev != t_zlev ) {
        here.invalidate_visibility_cache();
        here.update_visibility_cache( t_zlev );
        here.invalidate_map_cache( t_zlev );
        ccb::domains::maps::build_map_cache( here,  t_zlev );
        here.invalidate_visibility_cache();
        here.update_visibility_cache( t_zlev );
        here.invalidate_map_cache( t_zlev );
        ccb::domains::maps::build_map_cache( here,  t_zlev );
    }
    ccb::domains::character::recalc_sight_limits( you );
}

static void test_monster_attack( const tripoint &target_offset, bool expect_attack,
                                 bool expect_vision, bool( *special_attack )( monster *x ) = nullptr )
{
    map &here = get_map();
    int day_hour = hour_of_day<int>( calendar::turn );
    CAPTURE( day_hour );
    REQUIRE( is_day( calendar::turn ) );
    clear_creatures();
    // Monster adjacent to target.
    const std::string monster_type = "mon_zombie";
    const tripoint_bub_ms target_location = attacker_location + target_offset;
    int distance = rl_dist( attacker_location, target_location );
    CAPTURE( distance );
    int a_zlev = attacker_location.z();
    int t_zlev = target_location.z();
    Character &you = get_player_character();
    clear_avatar();
    you.setpos( here, target_location );
    monster &test_monster = spawn_test_monster( monster_type, attacker_location );
    test_monster.set_dest( you.pos_abs() );
    reset_caches( a_zlev, t_zlev );
    // Trigger basic attack.
    CAPTURE( attacker_location );
    CAPTURE( target_location );
    CHECK( test_monster.sees( here, target_location ) == expect_vision );
    if( special_attack == nullptr ) {
        CHECK( test_monster.attack_at( target_location ) == expect_attack );
    } else {
        CHECK( special_attack( &test_monster ) == expect_attack );
    }
    // Then test the reverse.
    clear_creatures();
    clear_avatar();
    you.setpos( here, attacker_location );
    monster &target_monster = spawn_test_monster( monster_type, target_location );
    reset_caches( a_zlev, t_zlev );
    CHECK( you.sees( here, target_monster ) == expect_vision );
    if( special_attack == nullptr ) {
        // FIXME: This should be a reach attack!
        CHECK( you.melee_attack( target_monster, false ) == expect_attack );
    }
}

static void monster_attack_zlevel( const std::string &title, const tripoint &offset,
                                   const std::string &monster_ter, const std::string &target_ter,
                                   const bool ledge, const bool expected_vertical, const bool expected_adjacent,
                                   const bool on_stairs = false )
{
    clear_map_without_vision();
    map &here = get_map();

    SECTION( title ) {
        const ter_id attacker_ledge = offset.z > 0 ? ter_id( "t_floor" ) : ter_id( "t_open_air" );
        const ter_id target_ledge = offset.z > 0 ? ter_id( "t_open_air" ) : ter_id( "t_floor" );

        const tripoint_bub_ms target_location = attacker_location + offset;
        here.ter_set( attacker_location, ter_id( monster_ter ) );
        here.ter_set( target_location, ter_id( target_ter ) );
        if( ledge ) {
            for( const tripoint &more_offset : eight_horizontal_neighbors ) {
                here.ter_set( attacker_location + more_offset, attacker_ledge );
                here.ter_set( target_location + more_offset, target_ledge );
            }
        }
        if( on_stairs ) {
            test_monster_attack( offset, true, expected_adjacent );
        } else {
            test_monster_attack( offset, expected_vertical, expected_vertical );
        }
        if( ledge ) {
            here.ter_set( target_location, target_ledge );
        }

        for( const tripoint &more_offset : eight_horizontal_neighbors ) {
            here.ter_set( attacker_location + offset + more_offset, ter_id( "t_floor" ) );
            test_monster_attack( offset + more_offset, false, expected_adjacent );
        }
    }
}

TEST_CASE( "monster_attack", "[vision][reachability]" )
{
    clear_map_without_vision();
    restore_on_out_of_scope restore_calendar_turn( calendar::turn );
    calendar::turn = daylight_time( calendar::turn ) + 2_hours;
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    SECTION( "attacking on open ground" ) {
        // Adjacent can attack of course.
        for( const tripoint &offset : eight_horizontal_neighbors ) {
            test_monster_attack( offset, true, true );
        }
        clear_map_without_vision();
        // Too far away cannot.
        test_monster_attack( { 2, 2, 0 }, false, true );
        test_monster_attack( { 2, 1, 0 }, false, true );
        test_monster_attack( { 2, 0, 0 }, false, true );
        test_monster_attack( { 2, -1, 0 }, false, true );
        test_monster_attack( { 2, -2, 0 }, false, true );
        test_monster_attack( { 1, 2, 0 }, false, true );
        test_monster_attack( { 1, -2, 0 }, false, true );
        test_monster_attack( { 0, 2, 0 }, false, true );
        test_monster_attack( { 0, -2, 0 }, false, true );
        test_monster_attack( { -1, 2, 0 }, false, true );
        test_monster_attack( { -1, -2, 0 }, false, true );
        test_monster_attack( { -2, 2, 0 }, false, true );
        test_monster_attack( { -2, 1, 0 }, false, true );
        test_monster_attack( { -2, 0, 0 }, false, true );
        test_monster_attack( { -2, -1, 0 }, false, true );
        test_monster_attack( { -2, -2, 0 }, false, true );
    }

    monster_attack_zlevel( "attack_up_stairs", tripoint::above, "t_stairs_up", "t_stairs_down",
                           false, false, true, true );
    monster_attack_zlevel( "attack_down_stairs", tripoint::below, "t_stairs_down", "t_stairs_up",
                           false, false, true, true );
    monster_attack_zlevel( "attack through ceiling", tripoint::above, "t_floor", "t_floor",
                           false, false, false );
    monster_attack_zlevel( "attack through floor", tripoint::below, "t_floor", "t_floor",
                           false, false, false );

    monster_attack_zlevel( "attack up ledge", tripoint::above, "t_floor", "t_floor",
                           true, false, true );
    monster_attack_zlevel( "attack down ledge", tripoint::below, "t_floor", "t_floor",
                           true, false, true );
}

TEST_CASE( "monster_throwing_sanity_test", "[throwing] [balance]" )
{
    std::array<float, 6> expected_average_damage_at_range = { 0, 0, 8.5, 6.5, 5, 3.25 };
    clear_map_without_vision();
    map &here = get_map();
    restore_on_out_of_scope restore_calendar_turn( calendar::turn );
    calendar::turn = sunrise( calendar::turn );
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    const tripoint_bub_ms target_location = { 65, 65, 0 };
    // You got a player
    Character &you = get_player_character();
    clear_avatar();
    ccb::domains::character::set_dodges_left( you,  1 ) ;
    REQUIRE( Approx( you.get_dodge() ) == 4.0 );
    you.setpos( here, target_location );
    const tripoint_abs_ms abs_target_location = you.pos_abs();
    reset_caches( target_location.z(), target_location.z() );
    REQUIRE( g->natural_light_level( 0 ) > 50.0 );
    CHECK( here.ambient_light_at( target_location ) > 50.0 );
    const std::string monster_type = "mon_feral_human_pipe";
    for( int distance = 2; distance <= 5; ++distance ) {
        float expected_damage = expected_average_damage_at_range[ distance ];
        // and you got a monster
        const tripoint_bub_ms attacker_location = target_location + tripoint::east * distance;
        monster &test_monster = spawn_test_monster( monster_type, attacker_location );
        test_monster.set_dest( you.pos_abs() );
        const mtype_special_attack &attack = test_monster.type->special_attacks.at( "gun" );
        REQUIRE( test_monster.get_dest() == abs_target_location );
        REQUIRE( test_monster.sees( here, target_location ) );
        Creature *target = test_monster.attack_target();
        REQUIRE( target );
        REQUIRE( test_monster.sees( here, *target ) );
        REQUIRE( rl_dist( test_monster.pos_abs(), target->pos_abs() ) <= 5 );
        statistics<int> damage_dealt;
        statistics<bool> hits;
        epsilon_threshold threshold{ expected_damage, 2.5 };
        do {
            you.set_all_parts_hp_to_max();
            you.set_stamina( you.get_stamina_max() ); // Resets stamina so dummy can keep dodging
            // Remove stagger/winded effects
            you.clear_effects();
            ccb::domains::character::set_dodges_left( you,  1 );
            int prev_hp = you.get_hp();
            // monster shoots the player
            REQUIRE( attack->call( test_monster ) == true );
            // how much damage did it do?
            // Player-centric test in throwing_test.cpp ranges from 2 - 8 damage at point-blank range.
            int current_hp = you.get_hp();
            hits.add( current_hp < prev_hp );
            damage_dealt.add( prev_hp - current_hp );
            test_monster.ammo[ itype_rock ]++;
        } while( damage_dealt.n() < 100 || damage_dealt.uncertain_about( threshold ) );
        clear_creatures();
        CAPTURE( expected_damage );
        CAPTURE( distance );
        INFO( "Num hits: " << damage_dealt.n() );
        INFO( "Hit rate: " << hits.avg() );
        INFO( "Avg total damage: " << damage_dealt.avg() );
        INFO( "Dmg Lower: " << damage_dealt.lower() << " Dmg Upper: " << damage_dealt.upper() );
        CHECK( damage_dealt.test_threshold( threshold ) );
    }
}

TEST_CASE( "Mattack_dialog_condition_test", "[mattack]" )
{
    map &here = get_map();
    clear_map_without_vision();
    clear_creatures();
    const tripoint_bub_ms target_location = attacker_location + tripoint::east;
    Character &you = get_player_character();
    clear_avatar();
    you.setpos( here, target_location );
    const std::string monster_type = "mon_test_mattack_dialog";
    monster &test_monster = spawn_test_monster( monster_type, attacker_location );
    test_monster.set_dest( you.pos_abs() );
    const mtype_special_attack &attack = test_monster.type->special_attacks.at( "test_conditions_1" );

    // Fail at first
    CHECK( !attack->call( test_monster ) );
    // Check the easier arm of the OR
    test_monster.add_effect( effect_took_flumed, 1_days );
    REQUIRE( test_monster.has_effect( effect_took_flumed ) );
    CHECK( attack->call( test_monster ) );

    // Reset the test, attack fails again
    test_monster.remove_effect( effect_took_flumed );
    REQUIRE( !attack->call( test_monster ) );

    // Check the nested AND arm
    REQUIRE( is_creature_outside( test_monster ) );
    you.set_mutation( trait_TOUGH_FEET );
    REQUIRE( you.has_flag( json_flag_TOUGH_FEET ) );
    CHECK( !attack->call( test_monster ) );
    test_monster.add_effect( effect_bleed, 1_days );
    REQUIRE( test_monster.has_effect( effect_bleed ) );
    // We now have all conditions specified in the attack
    CHECK( attack->call( test_monster ) );

    // Add disqualifying condition to target
    you.add_effect( effect_took_flumed, 1_days );
    REQUIRE( you.has_effect( effect_took_flumed ) );
    // Attack fails
    CHECK( !attack->call( test_monster ) );
}

TEST_CASE( "Targeted_grab_removal_test", "[mattack][grab]" )
{
    map &here = get_map();

    const std::string grabber = "mon_debug_grabber_head";
    const tripoint_bub_ms target_location = attacker_location + tripoint::east;

    clear_map_without_vision();
    clear_creatures();
    Character &you = get_player_character();
    clear_avatar();
    you.setpos( here, attacker_location );

    monster &test_monster = spawn_test_monster( grabber, target_location );
    test_monster.set_dest( you.pos_abs() );
    const mattack_actor &attack = test_monster.type->special_attacks.at( "grab" ).operator
                                  * ();

    // Grabbed
    REQUIRE( attack.call( test_monster ) );

    //Grab, the monsters have the filter effects
    REQUIRE( you.has_effect( effect_grabbed, body_part_head ) );
    REQUIRE( test_monster.is_grabbing( body_part_head ) );

    // Kill the grabber
    test_monster.die( &here, nullptr );

    // Now we have none
    REQUIRE( !you.has_effect( effect_grabbed, body_part_head ) );
}

TEST_CASE( "Ranged_pull_tests", "[mattack][grab]" )
{
    map &here = get_map();

    // Set up further from the target
    const tripoint_bub_ms target_location = attacker_location + tripoint{ 4, 0, 0 };
    clear_map_without_vision();
    restore_on_out_of_scope restore_calendar_turn( calendar::turn );
    calendar::turn = daylight_time( calendar::turn ) + 2_hours;
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    clear_creatures();
    Character &you = get_player_character();
    clear_avatar();
    you.setpos( here, target_location );
    REQUIRE( units::to_gram<int>( you.get_weight() ) > 50000 );

    SECTION( "Weak puller" ) {
        const std::string monster_type = "mon_debug_puller_weak";
        monster &test_monster = spawn_test_monster( monster_type, attacker_location );
        test_monster.set_dest( you.pos_abs() );
        REQUIRE( test_monster.sees( here,  you ) );
        const mattack_actor &attack = test_monster.type->special_attacks.at( "ranged_pull" ).operator * ();
        REQUIRE( units::to_gram<int>( test_monster.get_weight() ) == 100000 );
        // Fail to pull our too-chonky survivor
        // Pull fails loudly so we can't count on it returning false
        REQUIRE( attack.call( test_monster ) );
        REQUIRE( you.pos_bub() == target_location );
        // Reduce weight
        you.set_stored_kcal( 5000 );
        REQUIRE( units::to_gram<int>( you.get_weight() ) < 50000 );
        test_monster.set_moves( 100 );
        // Attack succeeds
        REQUIRE( attack.call( test_monster ) );
        REQUIRE( you.pos_bub() == attacker_location + tripoint::east );
    }
    SECTION( "Strong puller" ) {
        const std::string monster_type = "mon_debug_puller_strong";
        monster &test_monster = spawn_test_monster( monster_type, attacker_location );
        test_monster.set_dest( you.pos_abs() );
        REQUIRE( test_monster.sees( here,  you ) );
        const mattack_actor &attack = test_monster.type->special_attacks.at( "ranged_pull" ).operator * ();
        REQUIRE( units::to_gram<int>( test_monster.get_weight() ) == 100000 );
        // Pull on the first try
        REQUIRE( attack.call( test_monster ) );
        REQUIRE( you.pos_bub() == attacker_location + tripoint::east );
    }
    SECTION( "Incompetent puller" ) {
        const std::string monster_type = "mon_debug_puller_incompetent";
        monster &test_monster = spawn_test_monster( monster_type, attacker_location );
        test_monster.set_dest( you.pos_abs() );
        REQUIRE( test_monster.sees( here, you ) );
        const mattack_actor &attack = test_monster.type->special_attacks.at( "ranged_pull" ).operator * ();
        // Can't pull, fail silently
        REQUIRE( !attack.call( test_monster ) );
        REQUIRE( you.pos_bub() == target_location );
    }
    SECTION( "Pulls vs existing grabs" ) {
        const std::string monster_type = "mon_debug_puller_strong";
        const std::string grabber_type = "mon_debug_grabber_strong";
        monster &test_monster = spawn_test_monster( monster_type, attacker_location );
        monster &test_grabber = spawn_test_monster( grabber_type, target_location + tripoint::south );
        const mattack_actor &pull = test_monster.type->special_attacks.at( "ranged_pull" ).operator * ();
        const mattack_actor &grab = test_grabber.type->special_attacks.at( "grab" ).operator * ();
        test_monster.set_dest( you.pos_abs() );
        test_grabber.set_dest( you.pos_abs() );
        REQUIRE( test_monster.sees( here, you ) );
        REQUIRE( grab.call( test_grabber ) );
        int counter = 0;
        // Pull until the grabber lets go, it should eventually do so
        while( you.pos_bub() == target_location && counter < 101 ) {
            test_monster.set_moves( 100 );
            REQUIRE( pull.call( test_monster ) );
            counter++;
        }
        REQUIRE( counter < 100 );
    }
}

TEST_CASE( "ranged_pull_cannot_drag_targets_from_airborne_vehicle_ladders",
           "[mattack][grab][vehicle][zlevel]" )
{
    clear_map_without_vision();
    clear_creatures();
    clear_avatar();
    map &here = get_map();
    build_test_map( ter_id( "t_pavement" ) );
    for( const tripoint_bub_ms &p : here.points_on_zlevel( 1 ) ) {
        here.ter_set( p, ter_id( "t_open_air" ) );
    }
    here.invalidate_map_cache( 1 );
    ccb::domains::maps::build_map_cache( here,  1, true );

    const tripoint_bub_ms vehicle_pos( 60, 60, 1 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, vehicle_pos,
                                     0_degrees, 0, veh_spawn_status::PRISTINE,
                                     false, true );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_aisle ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_ladder_3 ) >= 0 );
    veh->refresh();
    ccb::domains::vehicles::kinematics::set_flying( *(veh),  true );

    Character &you = get_player_character();
    // board_vehicle() keeps the avatar on the map's current z-level.  Make the
    // airborne level current so the fixture cannot silently move the target
    // back to ground level while boarding.
    ccb::domains::maps::vertical_shift( here,  vehicle_pos.z() );
    you.setpos( here, vehicle_pos );
    ccb::domains::maps::board_vehicle( here,  vehicle_pos, &you );
    REQUIRE( you.body_state().in_vehicle );
    REQUIRE( you.pos_bub() == vehicle_pos );

    const tripoint_bub_ms puller_pos = vehicle_pos + tripoint( -1, 0, -1 );
    monster &puller = spawn_test_monster( "mon_debug_puller_strong", puller_pos );
    puller.set_dest( you.pos_abs() );
    reset_caches( puller_pos.z(), vehicle_pos.z() );
    REQUIRE( you.pos_bub() == vehicle_pos );
    REQUIRE( here.veh_at( you.pos_bub() ) );
    REQUIRE( &here.veh_at( you.pos_bub() )->vehicle() == veh );
    REQUIRE( veh->is_flying_in_air() );
    REQUIRE( puller.sees( here, you ) );

    const mattack_actor &attack =
        *puller.type->special_attacks.at( "ranged_pull" );
    CHECK_FALSE( attack.call( puller ) );
    CHECK( you.pos_bub() == vehicle_pos );
    CHECK( you.body_state().in_vehicle );

    ccb::domains::maps::unboard_vehicle( here,  you.pos_bub() );
    here.destroy_vehicle( veh );
    ccb::domains::maps::vertical_shift( here,  0 );
    you.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
}

TEST_CASE( "Grab_drag_tests", "[mattack][grab][drag]" )
{
    map &here = get_map();
    const tripoint_bub_ms target_location = attacker_location + tripoint::east;
    clear_map_without_vision();
    clear_creatures();
    Character &you = get_player_character();
    clear_avatar();
    you.setpos( here, target_location );

    const std::string monster_type = "mon_debug_dragger";
    monster &test_monster = spawn_test_monster( monster_type, attacker_location );
    test_monster.set_dest( you.pos_abs() );
    const mattack_actor &attack_1 = test_monster.type->special_attacks.at( "grab_drag" ).operator * ();
    const mattack_actor &attack_2 = test_monster.type->special_attacks.at( "drag_followup" ).operator
                                    * ();
    REQUIRE( test_monster.sees( here, you ) );
    // We're not too chonk
    REQUIRE( test_monster.get_weight() * 1.5f > you.get_weight() );
    // We fail to get dragged by the followup
    REQUIRE( !attack_2.call( test_monster ) );
    //But we do get dragged by the normal drag
    REQUIRE( attack_1.call( test_monster ) );
    CHECK( you.pos_bub() == target_location - tripoint{ 3, 0, 0 } );
    test_monster.set_dest( you.pos_abs() );
    // And then we get followup-dragged (also testing movecost mod)
    test_monster.set_moves( 100 );
    REQUIRE( !attack_1.call( test_monster ) );
    REQUIRE( attack_2.call( test_monster ) );
    CHECK( you.pos_bub() == target_location - tripoint{ 6, 0, 0 } );
    // We're now out of moves, so we can't attack
    CHECK( test_monster.get_moves() < 0 );
}

TEST_CASE( "Unified_grab_break_test", "[mattack][grab]" )
{
    map &here = get_map();
    const tripoint_bub_ms target_location = attacker_location + tripoint::east;
    const tripoint_bub_ms attacker_location_2 = target_location + tripoint::north;
    const tripoint_bub_ms attacker_location_3 = target_location + tripoint::east;
    std::string monster_type;
    std::string message = "You should not see this.";

    int expected_grab_strength;
    bool multigrab = false;
    bool lategame = false;
    int expected_success;

    clear_map_without_vision();
    clear_creatures();
    Character &you = get_player_character();
    clear_avatar();
    you.setpos( here, target_location );

    SECTION( "Fresh character against 1 weak grab" ) {
        monster_type = "mon_debug_grabber";
        expected_grab_strength = 20;
        expected_success = 3800;
        message = "38% chance to break a weak grab every turn as a starting character";
    }
    SECTION( "Fresh character against 3 weak grabs" ) {
        monster_type = "mon_debug_grabber";
        expected_grab_strength = 20;
        message = "3,5% chance to break three weak grabs on a single turn as a starting character";
        expected_success = 350;
        multigrab = true;
    }
    SECTION( "Fresh character against 1 mid grab" ) {
        monster_type = "mon_debug_grabber_mid";
        expected_grab_strength = 50;
        message = "14,5% chance to break a mid-range grab as a starting character";
        expected_success = 1450;
    }
    SECTION( "Fresh character against 3 mid grabs" ) {
        monster_type = "mon_debug_grabber_mid";
        expected_grab_strength = 50;
        message = "No chance to break three mid-range grabs on a single turn as a starting character" ;
        expected_success = 0;
        multigrab = true;
    }
    SECTION( "Fresh character against 1 strong grab" ) {
        monster_type = "mon_debug_grabber_strong";
        expected_grab_strength = 100;
        message = "7% chance to break a strong grab as a starting character" ;//628
        expected_success = 700;
    }
    SECTION( "Fresh character against 3 strong grabs" ) {
        monster_type = "mon_debug_grabber_strong";
        expected_grab_strength = 100;
        message = "No chance to break three max-strength grabs on a single turn as a starting character" ;
        expected_success = 0;
        multigrab = true;
    }
    SECTION( "Lategame character against 1 weak grab" ) {
        lategame = true;
        monster_type = "mon_debug_grabber";
        expected_grab_strength = 20;
        expected_success = 10000;
        message = "100% chance to break a weak grab as a lategame character with grab breaks";
    }
    SECTION( "Lategame character against 3 weak grabs" ) {
        lategame = true;
        multigrab = true;
        monster_type = "mon_debug_grabber";
        expected_grab_strength = 20;
        expected_success = 9600;
        message = "96% chance to break three weak grabs as a lategame character with grab breaks";
    }
    SECTION( "Lategame character against 1 mid-range grab" ) {
        lategame = true;
        monster_type = "mon_debug_grabber_mid";
        expected_grab_strength = 50;
        expected_success = 7400;
        message = "74% chance to break a midline grab as a lategame character with grab breaks";
    }
    SECTION( "Lategame character against 3 mid-range grabs" ) {
        lategame = true;
        multigrab = true;
        monster_type = "mon_debug_grabber_mid";
        expected_grab_strength = 50;
        expected_success = 2450;
        message = "24,5% chance to break three midline grabs as a lategame character with grab breaks";
    }
    SECTION( "Lategame character against 1 strong grab" ) {
        lategame = true;
        monster_type = "mon_debug_grabber_strong";
        expected_grab_strength = 100;
        expected_success = 4050;
        message = "40,5% chance to break a max-strength grab as a lategame character with grab breaks";
    }
    SECTION( "Lategame character against 3 strong grabs" ) {
        lategame = true;
        multigrab = true;
        monster_type = "mon_debug_grabber_strong";
        expected_grab_strength = 100;
        expected_success = 400;
        message = "4% chance to break three max-strength grabs as a lategame character with grab breaks";
    }

    // Common test
    int success = 0;

    REQUIRE( you.get_str() == 8 );
    if( lategame ) {
        you.set_skill_level( skill_unarmed, 8 );
        you.progression().martial_arts_data->set_style( style_brawling, true );
        REQUIRE( you.get_skill_level( skill_unarmed ) == 8 );
        REQUIRE( you.has_grab_break_tec() );
    } else {
        REQUIRE( you.get_skill_level( skill_unarmed ) == 0 );
        REQUIRE( !you.has_grab_break_tec() );
    }

    if( !multigrab ) {
        monster &test_monster_1 = spawn_test_monster( monster_type, attacker_location );
        test_monster_1.set_dest( you.pos_abs() );
        const mattack_actor &attack_1 = test_monster_1.type->special_attacks.at( "grab" ).operator * ();
        REQUIRE( attack_1.call( test_monster_1 ) );
        // Safety check to ensure grab strength is read and applied correctly
        for( const effect &grab : you.get_effects_with_flag( json_flag_GRAB ) ) {
            CHECK( grab.get_intensity() == expected_grab_strength );
        }
        for( int i = 0; i < 10000; i++ ) {
            if( ccb::domains::character::try_remove_grab( you ) ) {
                // Record success and reapply grab
                success++;
                you.clear_effects();
                you.set_stamina( you.get_stamina_max() );
                test_monster_1.clear_effects();
                test_monster_1.set_moves( 100 );
                REQUIRE( attack_1.call( test_monster_1 ) );
            }
        }
    } else {
        monster &test_monster_1 = spawn_test_monster( monster_type, attacker_location );
        monster &test_monster_2 = spawn_test_monster( monster_type, attacker_location_2 );
        monster &test_monster_3 = spawn_test_monster( monster_type, attacker_location_3 );
        test_monster_1.set_dest( you.pos_abs() );
        test_monster_2.set_dest( you.pos_abs() );
        test_monster_3.set_dest( you.pos_abs() );
        const mattack_actor &attack_1 = test_monster_1.type->special_attacks.at( "grab" ).operator * ();
        const mattack_actor &attack_2 = test_monster_2.type->special_attacks.at( "grab" ).operator * ();
        const mattack_actor &attack_3 = test_monster_3.type->special_attacks.at( "grab" ).operator * ();

        REQUIRE( attack_1.call( test_monster_1 ) );
        REQUIRE( attack_2.call( test_monster_2 ) );
        REQUIRE( attack_3.call( test_monster_3 ) );
        for( int i = 0; i < 10000; i++ ) {
            REQUIRE( you.get_effects_with_flag( json_flag_GRAB ).size() == 3 );
            if( ccb::domains::character::try_remove_grab( you ) ) {
                // Record success if all grabs are broken
                success++;
            }
            // Reapply grabs
            you.clear_effects();
            test_monster_1.clear_effects();
            test_monster_2.clear_effects();
            test_monster_3.clear_effects();
            you.set_stamina( you.get_stamina_max() );
            test_monster_1.set_moves( 100 );
            test_monster_2.set_moves( 100 );
            test_monster_3.set_moves( 100 );
            REQUIRE( attack_1.call( test_monster_1 ) );
            REQUIRE( attack_2.call( test_monster_2 ) );
            REQUIRE( attack_3.call( test_monster_3 ) );
        }
    }

    Messages::clear_messages();
    INFO( message );
    // 2,5% margin
    CHECK( success == Approx( expected_success ).margin( 250 ) );
}

TEST_CASE( "monster_lua_grab_predicates_check_monster_flags", "[monster][attack][lua]" )
{
    clear_avatar();
    clear_map();
    clear_creatures();
    map &here = get_map();
    Character &you = get_player_character();
    you.setpos( here, attacker_location + tripoint::east );

    SECTION( "dish_head_blood_drinking_requires_grabbing_and_grabbed" ) {
        monster &dish = spawn_test_monster( "mon_dish_head", attacker_location );
        REQUIRE( dish.type->special_attacks.count( "star_vampire_blood_drinking" ) == 1 );
        const mattack_actor &drink =
            *dish.type->special_attacks.at( "star_vampire_blood_drinking" );
        dish.set_dest( you.pos_abs() );
        dish.set_moves( 100 );
        CHECK_FALSE( drink.call( dish ) );

        dish.add_effect( effect_grabbing, 1_days );
        you.add_effect( effect_grabbed, 1_days );
        REQUIRE( dish.has_flag( flag_id( "GRAB_FILTER" ) ) );
        REQUIRE( you.has_flag( json_flag_GRAB ) );
        dish.set_moves( 100 );
        CHECK( drink.call( dish ) );
    }

    SECTION( "zombie_brute_smash_requires_grabbing_and_grabbed" ) {
        monster &brute = spawn_test_monster( "mon_zombie_brute", attacker_location );
        REQUIRE( brute.type->special_attacks.count( "smash" ) == 1 );
        const mattack_actor &smash = *brute.type->special_attacks.at( "smash" );
        brute.set_dest( you.pos_abs() );
        brute.set_moves( 100 );
        CHECK_FALSE( smash.call( brute ) );

        brute.add_effect( effect_grabbing, 1_days );
        you.add_effect( effect_grabbed, 1_days );
        REQUIRE( brute.has_flag( flag_id( "GRAB_FILTER" ) ) );
        REQUIRE( you.has_flag( json_flag_GRAB ) );
        brute.set_moves( 100 );
        CHECK( smash.call( brute ) );
    }
}
