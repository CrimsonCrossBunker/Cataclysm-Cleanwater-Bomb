#include "domains/creatures/monster_uid.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <array>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/creatures/horde_entity.h"
#include "item.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "options_helpers.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/pet_inventory_ui.h"
#include "domains/creatures/pet_slot.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "test_statistics.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "monster_helpers.h"
#include "domains/systems/game_constants.h"
#include "domains/character/bodypart.h"
#include "domains/combat/damage.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster_local_cache.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/map/level_cache.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/vehicles/vehicle.h"

using move_statistics = statistics<int>;

static const efftype_id effect_has_bag( "has_bag" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_monster_saddled( "monster_saddled" );
static const efftype_id effect_tied( "tied" );

static const furn_str_id furn_f_null( "f_null" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_fitted_horseshoes( "fitted_horseshoes" );
static const itype_id itype_horse_bridle( "horse_bridle" );
static const itype_id itype_horse_stirrups( "horse_stirrups" );
static const itype_id itype_horse_tack( "horse_tack" );
static const itype_id itype_horseshoe( "horseshoe" );
static const itype_id itype_nail_puller( "nail_puller" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_rope_30( "rope_30" );
static const itype_id itype_saddlebag( "saddlebag" );

static const move_mode_id move_mode_run( "run" );
static const move_mode_id move_mode_walk( "walk" );

static const mtype_id mon_dog_zombie_brute( "mon_dog_zombie_brute" );
static const mtype_id mon_horse( "mon_horse" );
static const mtype_id mon_mech_recon( "mon_mech_recon" );
static const mtype_id mon_test_zombie( "mon_test_zombie" );
static const mtype_id pseudo_dormant_mon_zombie_fat( "pseudo_dormant_mon_zombie_fat" );

static const oter_str_id oter_field( "field" );

static const pet_slot_id pet_slot_bridle( "bridle" );
static const pet_slot_id pet_slot_horseshoes( "horseshoes" );
static const pet_slot_id pet_slot_removed_pet_slot( "removed_pet_slot" );
static const pet_slot_id pet_slot_saddle( "saddle" );
static const pet_slot_id pet_slot_saddlebag( "saddlebag" );
static const pet_slot_id pet_slot_stirrup( "stirrup" );
static const pet_slot_id pet_slot_storage( "storage" );

static const quality_id qual_HAMMER( "HAMMER" );
static const quality_id qual_PRYING_NAIL( "PRYING_NAIL" );

static const recipe_id recipe_fitted_horseshoes( "fitted_horseshoes" );

static const skill_id skill_swimming( "swimming" );

static const ter_str_id ter_t_fence( "t_fence" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_palisade( "t_palisade" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );

TEST_CASE( "monster_uid_copy_and_move", "[monster]" )
{
    monster original( mon_test_zombie );
    original.bind_world( &g->runtime() );
    original.ensure_uid();
    REQUIRE( original.uid().is_valid() );
    const int64_t original_uid = original.uid().get_value();

    monster copy( original );
    REQUIRE( copy.uid().is_valid() );
    CHECK( copy.uid().get_value() != original_uid );

    const int64_t copy_uid = copy.uid().get_value();
    monster moved( std::move( copy ) );
    CHECK( moved.uid().is_valid() );
    CHECK( moved.uid().get_value() == copy_uid );
    // The move contract explicitly invalidates the source UID.
    CHECK( !copy.uid().is_valid() ); // NOLINT(bugprone-use-after-move)
}

TEST_CASE( "creature_tracker_find_monster_by_uid", "[monster][creature_tracker]" )
{
    creature_tracker tracker;
    tracker.bind_world( &g->runtime() );
    const auto live_monster = make_shared_fast<monster>( get_map(), mon_test_zombie,
                              tripoint_bub_ms( 0, 0, 0 ) );
    REQUIRE( tracker.add( live_monster ) );
    REQUIRE( live_monster->uid().is_valid() );
    const int64_t live_uid = live_monster->uid().get_value();

    CHECK( tracker.find_by_uid( live_uid ) == live_monster );
    CHECK( tracker.find_by_uid( 0 ) == nullptr );
    CHECK( tracker.find_by_uid( -1 ) == nullptr );

    tracker.remove( *live_monster );
    CHECK( tracker.find_by_uid( live_uid ) == nullptr );

    const auto dead_monster = make_shared_fast<monster>( get_map(), mon_test_zombie,
                              tripoint_bub_ms( 1, 0, 0 ) );
    REQUIRE( tracker.add( dead_monster ) );
    REQUIRE( dead_monster->uid().is_valid() );
    const int64_t dead_uid = dead_monster->uid().get_value();
    dead_monster->set_hp( 0 );
    REQUIRE( dead_monster->is_dead() );
    CHECK( tracker.find_by_uid( dead_uid ) == nullptr );
}


static int moves_to_destination( const std::string &monster_type,
                                 const tripoint_bub_ms &start, const tripoint_bub_ms &end )
{
    clear_creatures();
    REQUIRE( g->num_creatures() == 1 ); // the player
    monster &test_monster = spawn_test_monster( monster_type, start );
    // Get it riled up and give it a goal.
    test_monster.anger = 100;
    test_monster.set_dest( get_map().get_abs( end ) );
    test_monster.set_moves( 0 );
    const int monster_speed = test_monster.get_speed();
    int moves_spent = 0;
    for( int turn = 0; turn < 1000; ++turn ) {
        test_monster.mod_moves( monster_speed );

        while( test_monster.get_moves() >= 0 ) {
            test_monster.anger = 100;
            const int moves_before = test_monster.get_moves();
            test_monster.move();
            moves_spent += moves_before - test_monster.get_moves();
            if( test_monster.pos_bub() == end ) {
                g->remove_zombie( test_monster );
                return moves_spent;

                // return early if it doesn't move at all
            } else if( test_monster.pos_bub() == start ) {
                return 100000;
            }
        }
    }
    g->remove_zombie( test_monster );
    // Return an unreasonably high number.
    return 100000;
}

namespace
{

struct track {
    char participant;
    int moves;
    int distance;
    tripoint location;
};

std::ostream &operator<<( std::ostream &os, track const &value )
{
    os << value.participant <<
       " l:" << value.location <<
       " d:" << value.distance <<
       " m:" << value.moves;
    return os;
}

std::ostream &operator<<( std::ostream &os, const std::vector<track> &vec )
{
    for( const track &track_instance : vec ) {
        os << track_instance << " ";
    }
    return os;
}

} // namespace

/**
 * Simulate a player running from the monster, checking if it can catch up.
 **/
static int can_catch_player( const std::string &monster_type, const tripoint &direction_of_flight )
{
    map &here = get_map();
    clear_map_without_vision();
    REQUIRE( g->num_creatures() == 1 ); // the player
    Character &test_player = get_player_character();
    // Strip off any potentially encumbering clothing.
    ccb::domains::character::remove_worn_items_with( test_player,  []( item & ) {
        return true;
    } );

    const tripoint_bub_ms center{ 65, 65, 0 };
    test_player.setpos( here, center );
    test_player.set_moves( 0 );
    // Give the player a head start.
    const tripoint_bub_ms monster_start = { -10 * direction_of_flight + test_player.pos_bub()
                                          };
    monster &test_monster = spawn_test_monster( monster_type, monster_start );
    // Get it riled up and give it a goal.
    test_monster.anger = 100;
    test_monster.set_dest( test_player.pos_abs() );
    test_monster.set_moves( 0 );
    const int monster_speed = test_monster.get_speed();
    const int target_speed = 100;

    std::vector<track> tracker;
    for( int turn = 0; turn < 1000; ++turn ) {
        test_player.mod_moves( target_speed );
        while( test_player.get_moves() >= 0 ) {
            test_player.setpos( test_player.pos_abs() + direction_of_flight );
            const tripoint_bub_ms pos = test_player.pos_bub( here );

            if( pos.x() < SEEX * static_cast<int>( MAPSIZE / 2 ) ||
                pos.y() < SEEY * static_cast<int>( MAPSIZE / 2 ) ||
                pos.x() >= SEEX * ( 1 + static_cast<int>( MAPSIZE / 2 ) ) ||
                pos.y() >= SEEY * ( 1 + static_cast<int>( MAPSIZE / 2 ) ) ) {
                tripoint_rel_ms offset = center - test_player.pos_bub();
                test_player.setpos( here, center );
                test_monster.setpos( test_monster.pos_abs() + offset );
                // Verify that only the player and one monster are present.
                REQUIRE( g->num_creatures() == 2 );
            }
            const int move_cost = ccb::domains::maps::combined_movecost( here,
                                  test_player.pos_bub(), test_player.pos_bub() + direction_of_flight, nullptr, 0 );
            tracker.push_back( {'p', move_cost, rl_dist( test_monster.pos_bub(), test_player.pos_bub() ),
                                test_player.pos_bub().raw()
                               } );
            test_player.mod_moves( -move_cost );
        }
        ccb::domains::maps::clear_traps( here );
        test_monster.set_dest( test_player.pos_abs() );
        test_monster.mod_moves( monster_speed );
        while( test_monster.get_moves() >= 0 ) {
            const int moves_before = test_monster.get_moves();
            test_monster.move();
            tracker.push_back( {'m', moves_before - test_monster.get_moves(),
                                rl_dist( test_monster.pos_bub(), test_player.pos_bub() ),
                                test_monster.pos_bub().raw()
                               } );
            if( rl_dist( test_monster.pos_bub(), test_player.pos_bub() ) == 1 ) {
                INFO( tracker );
                clear_map_without_vision();
                return turn;
            } else if( rl_dist( test_monster.pos_bub(), test_player.pos_bub() ) > 20 ) {
                INFO( tracker );
                clear_map_without_vision();
                return -turn;
            }
        }
    }
    WARN( tracker );
    return -1000;
}

// Verify that the named monster has the expected effective speed, not reduced
// due to wasted motion from shambling.
static void check_shamble_speed( const std::string &monster_type,
                                 const tripoint_bub_ms &destination )
{
    // Scale the scaling factor based on the ratio of diagonal to cardinal steps.
    const float slope = get_normalized_angle( point::zero, destination.xy().raw() );
    const float diagonal_multiplier = 1.0 + ( get_option<bool>( "CIRCLEDIST" ) ?
                                      ( slope * 0.41 ) : 0.0 );
    INFO( monster_type << " " << destination );
    // Wandering makes things nondeterministic, so look at the distribution rather than a target number.
    move_statistics move_stats;
    for( int i = 0; i < 10; ++i ) {
        move_stats.add( moves_to_destination( monster_type, tripoint_bub_ms::zero, destination ) );
        if( ( move_stats.avg() / ( 10000.0 * diagonal_multiplier ) ) ==
            Approx( 1.0 ).epsilon( 0.02 ) ) {
            break;
        }
    }
    CAPTURE( slope );
    CAPTURE( move_stats.avg() );
    INFO( diagonal_multiplier );
    CHECK( ( move_stats.avg() / ( 10000.0 * diagonal_multiplier ) ) ==
           Approx( 1.0 ).epsilon( 0.02 ) );
}

static void test_moves_to_squares( const std::string &monster_type, const bool write_data = false )
{
    std::map<int, move_statistics> turns_at_distance;
    std::map<int, move_statistics> turns_at_slope;
    std::map<int, move_statistics> turns_at_angle;
    // For the regression test we want just enough samples, for data we want a lot more.
    const int required_samples = write_data ? 100 : 20;
    const int sampling_resolution = write_data ? 1 : 20;
    bool not_enough_samples = true;
    while( not_enough_samples ) {
        not_enough_samples = false;
        for( int x = 0; x <= 100; x += sampling_resolution ) {
            for( int y = 0; y <= 100; y += sampling_resolution ) {
                const int distance = square_dist( {50, 50, 0}, {x, y, 0} );
                if( distance <= 5 ) {
                    // Very short ranged tests are squirrely.
                    continue;
                }
                const int rise = 50 - y;
                const int run = 50 - x;
                const float angle = atan2( run, rise );
                // Bail out if we already have enough samples for this angle.
                if( turns_at_angle[angle * 100].n() >= required_samples ) {
                    continue;
                }
                // Scale the scaling factor based on the ratio of diagonal to cardinal steps.
                const float slope = get_normalized_angle( {50, 50}, {x, y} );
                const float diagonal_multiplier = 1.0 + ( get_option<bool>( "CIRCLEDIST" ) ?
                                                  ( slope * 0.41 ) : 0.0 );
                turns_at_angle[angle * 100].new_type();
                turns_at_slope[slope].new_type();
                for( int i = 0; i < 5; ++i ) {
                    const int moves = moves_to_destination( monster_type, {50, 50, 0}, {x, y, 0} );
                    const int adjusted_moves = moves / ( diagonal_multiplier * distance );
                    turns_at_distance[distance].add( adjusted_moves );
                    turns_at_angle[angle * 100].add( adjusted_moves );
                    turns_at_slope[slope].add( adjusted_moves );
                }
                if( turns_at_angle[angle * 100].n() < required_samples ) {
                    not_enough_samples = true;
                }
            }
        }
    }
    for( const auto &stat_pair : turns_at_distance ) {
        INFO( "Monster:" << monster_type << " Dist: " << stat_pair.first << " moves: " <<
              stat_pair.second.avg() );
        CHECK( stat_pair.second.avg() == Approx( 100.0 ).epsilon( 0.1 ) );
    }
    for( const auto &stat_pair : turns_at_slope ) {
        INFO( "Monster:" << monster_type << " Slope: " << stat_pair.first <<
              " moves: " << stat_pair.second.avg() << " types: " << stat_pair.second.types() );
        CHECK( stat_pair.second.avg() == Approx( 100.0 ).epsilon( 0.1 ) );
    }
    for( auto &stat_pair : turns_at_angle ) {
        std::stringstream sample_string;
        for( int sample : stat_pair.second.get_samples() ) {
            sample_string << sample << ", ";
        }
        INFO( "Monster:" << monster_type << " Angle: " << stat_pair.first <<
              " moves: " << stat_pair.second.avg() << " types: " << stat_pair.second.types() <<
              " samples: " << sample_string.str() );
        CHECK( stat_pair.second.avg() == Approx( 100.0 ).epsilon( 0.1 ) );
    }

    if( write_data ) {
        std::ofstream data;
        data.open( std::filesystem::u8path( "slope_test_data_" + std::string( (
                                                trigdist ? "trig_" : "square_" ) ) +
                                            monster_type ) );
        for( const auto &stat_pair : turns_at_angle ) {
            data << stat_pair.first << " " << stat_pair.second.avg() << "\n";
        }
        data.close();
    }
}

static void monster_check()
{
    const float diagonal_multiplier = ( get_option<bool>( "CIRCLEDIST" ) ? 1.41 : 1.0 );
    // Have a monster walk some distance in a direction and measure how long it takes.
    float vert_move = moves_to_destination( "mon_pig", tripoint_bub_ms::zero, {100, 0, 0} );
    CHECK( ( vert_move / 10000.0 ) == Approx( 1.0 ) );
    int horiz_move = moves_to_destination( "mon_pig", tripoint_bub_ms::zero, {0, 100, 0} );
    CHECK( ( horiz_move / 10000.0 ) == Approx( 1.0 ) );
    int diag_move = moves_to_destination( "mon_pig", tripoint_bub_ms::zero, {100, 100, 0} );
    CHECK( ( diag_move / ( 10000.0 * diagonal_multiplier ) ) == Approx( 1.0 ).epsilon( 0.05 ) );

    check_shamble_speed( "mon_pig", {100, 0, 0} );
    check_shamble_speed( "mon_pig", {0, 100, 0} );
    check_shamble_speed( "mon_pig", {100, 100, 0} );
    check_shamble_speed( "mon_zombie", {100, 0, 0} );
    check_shamble_speed( "mon_zombie", {0, 100, 0} );
    check_shamble_speed( "mon_zombie", {100, 100, 0} );
    check_shamble_speed( "mon_zombie_dog", {100, 0, 0} );
    check_shamble_speed( "mon_zombie_dog", {0, 100, 0} );
    check_shamble_speed( "mon_zombie_dog", {100, 100, 0} );
    check_shamble_speed( "mon_zombear", {100, 0, 0} );
    check_shamble_speed( "mon_zombear", {0, 100, 0} );
    check_shamble_speed( "mon_zombear", {100, 100, 0} );
    check_shamble_speed( "mon_jabberwock", {100, 0, 0} );
    check_shamble_speed( "mon_jabberwock", {0, 100, 0} );
    check_shamble_speed( "mon_jabberwock", {100, 100, 0} );

    // Check moves to all squares relative to monster start within 50 squares.
    test_moves_to_squares( "mon_zombie_dog" );
    test_moves_to_squares( "mon_pig" );

    // Verify that a walking player can escape from a zombie, but is caught by a zombie dog.
    INFO( "Trigdist is " << ( get_option<bool>( "CIRCLEDIST" ) ? "on" : "off" ) );
    CHECK( can_catch_player( "mon_zombie", tripoint::east ) < 0 );
    CHECK( can_catch_player( "mon_zombie", tripoint::south_east ) < 0 );
    CHECK( can_catch_player( "mon_zombie_dog", tripoint::east ) > 0 );
    CHECK( can_catch_player( "mon_zombie_dog", tripoint::south_east ) > 0 );
}

TEST_CASE( "check_mon_id" )
{
    for( const mtype &mon : MonsterGenerator::generator().get_all_mtypes() ) {
        if( !mon.src.empty() && mon.src.back().second.str() != "ccb" ) {
            continue;
        }
        std::string mon_id = mon.id.str();
        std::string suffix_id = mon_id.substr( 0, mon_id.find( '_' ) );
        INFO( "Now checking the id of " << mon.id.str() );
        CHECK( ( suffix_id == "mon"  || suffix_id == "pseudo" ) );
    }
}

// Write out a map of slope at which monster is moving to time required to reach their destination.
TEST_CASE( "write_slope_to_speed_map_trig", "[.]" )
{
    clear_map_and_put_player_underground();
    restore_on_out_of_scope restore_trigdist( trigdist );
    override_option opt( "CIRCLEDIST", "true" );
    trigdist = true;
    test_moves_to_squares( "mon_zombie_dog", true );
    test_moves_to_squares( "mon_pig", true );
}

TEST_CASE( "write_slope_to_speed_map_square", "[.]" )
{
    clear_map_and_put_player_underground();
    restore_on_out_of_scope restore_trigdist( trigdist );
    override_option opt( "CIRCLEDIST", "false" );
    trigdist = false;
    test_moves_to_squares( "mon_zombie_dog", true );
    test_moves_to_squares( "mon_pig", true );
}

// Characterization test for monster movement speed.
// It's not necessarally the one true speed for monsters, we just want notice if it changes.
TEST_CASE( "monster_speed_square", "[speed]" )
{
    clear_map_and_put_player_underground();
    restore_on_out_of_scope restore_trigdist( trigdist );
    override_option opt( "CIRCLEDIST", "false" );
    trigdist = false;
    monster_check();
}

TEST_CASE( "monster_speed_trig", "[speed]" )
{
    clear_map_and_put_player_underground();
    restore_on_out_of_scope restore_trigdist( trigdist );
    override_option opt( "CIRCLEDIST", "true" );
    trigdist = true;
    monster_check();
}

TEST_CASE( "monster_special_move", "[speed]" )
{
    clear_map_and_put_player_underground();

    map &here = get_map();
    const tripoint_bub_ms from = tripoint_bub_ms::zero;
    const tripoint_bub_ms to = {1, 0, 0};


    GIVEN( "CLIMBABLE terrain" ) {
        const int ter_mod = 3;
        REQUIRE( here.ter_set( to, ter_t_fence ) );
        ter_id ter = here.ter( to );
        ter_id ter_from = here.ter( from );
        REQUIRE( ter->id == ter_t_fence );

        REQUIRE( here.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, to ) );

        ;

        AND_GIVEN( "Non-climbing monster" ) {
            const std::string &non_climber = "mon_pig";
            const mtype_id nclimber_id( non_climber );
            REQUIRE( !nclimber_id->move_skills.climb.has_value() );
            REQUIRE( !nclimber_id->has_flag( mon_flag_CLIMBS ) );

            WHEN( "Moving to climbable tile" ) {
                const int moves = moves_to_destination( non_climber, from, to );

                THEN( "The monster cannot go there" ) {
                    CHECK( moves == 100000 );
                }
            }
        }
        ;
        AND_GIVEN( "Climbing monster" ) {
            const std::string &climber = "mon_test_climb_nobash";
            const mtype_id climber_id( climber );
            const int mon_skill = 8;
            REQUIRE( climber_id->move_skills.climb.has_value() );

            AND_GIVEN( "the monster has the known climbskill" ) {
                REQUIRE( climber_id->move_skills.climb.value() == mon_skill );
            }
            AND_GIVEN( "the terrain has a known movemod" ) {
                REQUIRE( ter->movecost == ter_mod );
            }

            AND_WHEN( "Moving to climbable tile" ) {
                const int moves = moves_to_destination( climber, from, to );

                THEN( "It took the correct amount of moves" ) {
                    const int expected_mod = ter_mod * ( 10 - mon_skill );
                    INFO( "if the expected formula changes, change here too expected_mod = ter_mod * ( 10 - mon_skill )" );
                    INFO( "expected_movecost = ( ( expected_mod * 50 ) + 100 ) / 2" );
                    INFO( "from: " << ter_from->name() << " to " << ter->name() );
                    const int expected_movecost = ( expected_mod + 2 ) * 25;
                    INFO( "expected: " << expected_movecost ) ;
                    INFO( "actual: " << moves );
                    CHECK( moves == expected_movecost );
                }
            }
        }
    }

    GIVEN( "SWIMMABLE terrain" ) {
        const int ter_mod = 8;

        REQUIRE( here.ter_set( to, ter_t_water_dp ) );
        ter_id ter = here.ter( to );
        ter_id ter_from = here.ter( from );
        REQUIRE( ter->id == ter_t_water_dp );

        REQUIRE( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, to ) );

        ;

        AND_GIVEN( "Non-swimming breathing monster" ) {
            const std::string &non_swimmer = "mon_pig";
            const mtype_id non_swimmer_id( non_swimmer );
            REQUIRE( !non_swimmer_id->move_skills.swim.has_value() );
            REQUIRE( !non_swimmer_id->has_flag( mon_flag_SWIMS ) );
            REQUIRE( !non_swimmer_id->has_flag( mon_flag_AQUATIC ) );

            WHEN( "Moving to swimable tile" ) {
                const int moves = moves_to_destination( non_swimmer, from, to );

                THEN( "The monster cannot go there" ) {
                    CHECK( moves == 100000 );
                }
            }
        }
        AND_GIVEN( "NOBREATH monster" ) {
            const std::string &zed = "mon_zombie";
            const mtype_id zed_id( zed );
            REQUIRE_FALSE( zed_id->move_skills.swim.has_value() );
            REQUIRE_FALSE( zed_id->has_flag( mon_flag_SWIMS ) );
            REQUIRE( zed_id->has_flag( mon_flag_NO_BREATHE ) );

            WHEN( "Moving to swimable tile" ) {
                const int moves = moves_to_destination( zed, from, to );

                THEN( "The monster is impacted by terrain-cost" ) {
                    INFO( "from: " << ter_from->name() << " to " << ter->name() );
                    const int expected_movecost = ( ter->movecost + ter_from->movecost ) * 25 ;
                    INFO( "expected: " << expected_movecost ) ;
                    INFO( "actual: " << moves );
                    CHECK( moves == expected_movecost );
                }
            }
        }

        AND_GIVEN( "AQUATIC monster and from ter is swimmable" ) {
            ;
            REQUIRE( here.ter_set( from, ter_t_water_dp ) );
            const std::string &swimmer = "mon_fish_brook_trout";
            const mtype_id swimmer_id( swimmer );
            const int mon_skill = 10;
            REQUIRE( swimmer_id->move_skills.swim.has_value() );
            REQUIRE( swimmer_id->has_flag( mon_flag_AQUATIC ) );
            AND_GIVEN( "the monster has the known swimskill" ) {
                REQUIRE( swimmer_id->move_skills.swim.value() == mon_skill );
            }
            AND_GIVEN( "the terrain has a known movemod" ) {
                REQUIRE( ter->movecost == ter_mod );
            }

            AND_WHEN( "Moving to swimable tile" ) {
                const int moves = moves_to_destination( swimmer, from, to );

                THEN( "It took the correct amount of moves" ) {
                    INFO( "SWIMMERS ignore terraincost, resulting in the formular std::max( ( 10 - mon_skill ) * 50, 25 )" );
                    INFO( "from: " << ter_from->name() << " to " << ter->name() );
                    const int expected_movecost =  std::max( ( 10 - mon_skill ) * 50, 25 ) ;
                    INFO( "expected: " << expected_movecost ) ;
                    INFO( "actual: " << moves );
                    CHECK( moves == expected_movecost );
                }
            }

            AND_WHEN( "trying to move onto land" ) {
                ;
                REQUIRE( here.ter_set( to,  ter_t_grass ) );
                ter = here.ter( to );
                ter_from = here.ter( from );
                REQUIRE_FALSE( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, to ) );
                const int moves = moves_to_destination( swimmer, from, to );

                THEN( "It cannot move" ) {
                    INFO( "from: " << ter_from->name() << " to " << ter->name() );
                    CHECK( moves == 100000 );
                }
            }
        }
    }

    GIVEN( "DIGGABLE terrain" ) {
        ter_id ter = here.ter( to );
        ter_id ter_from = here.ter( from );

        REQUIRE( here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, to ) );

        ;
        AND_GIVEN( "DIGGING monster and from ter is digmable" ) {
            const std::string &digger = "mon_yugg";
            const mtype_id digger_id( digger );
            const int mon_skill = 9;
            REQUIRE( digger_id->move_skills.dig.has_value() );
            AND_GIVEN( "the monster has the known digskill" ) {
                REQUIRE( digger_id->move_skills.dig.value() == mon_skill );
            }
            AND_WHEN( "Moving to digable tile" ) {
                const int moves = moves_to_destination( digger, from, to );

                THEN( "It took the correct amount of moves" ) {
                    INFO( "Diggers, just like swimmers ignore terraincost.  movecost = std::max( ( 10 - mon_skill ) * 50, 25 )" );
                    INFO( "from: " << ter_from->name() << " to " << ter->name() );
                    const int expected_movecost =  std::max( ( 10 - mon_skill ) * 50, 25 ) ;
                    INFO( "expected: " << expected_movecost ) ;
                    INFO( "actual: " << moves );
                    CHECK( moves == expected_movecost );
                }
            }
            AND_WHEN( "trying to move into non-diggable terrain" ) {
                ;
                REQUIRE( here.ter_set( to,  ter_t_water_dp ) );
                ter = here.ter( to );
                ter_from = here.ter( from );
                REQUIRE_FALSE( here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, to ) );
                const int moves = moves_to_destination( digger, from, to );

                THEN( "It cannot move" ) {
                    INFO( "from: " << ter_from->name() << " to " << ter->name() );
                    CHECK( moves == 100000 );
                }
            }
        }
    }
}

TEST_CASE( "monster_extend_flags", "[monster]" )
{
    // mon_dog_zombie_brute is copy-from mon_dog_zombie_rot
    // mon_dog_zombie_rot contains
    // "flags": [ "SEES", "HEARS", "SMELLS", "STUMBLES", "WARM", "BASHES", "POISON", "NO_BREATHE", "REVIVES", "PUSH_MON", "FILTHY" ]
    // mon_dog_zombie_brute contains
    // "extend": { "flags": [ "GROUP_BASH", "PUSH_VEH" ] }

    // This test verifies that "extend" works on monster flags by checking both
    // those take effect
    const mtype &m = *mon_dog_zombie_brute;
    CHECK( m.has_flag( mon_flag_SEES ) );
    CHECK( m.has_flag( mon_flag_PUSH_VEH ) );
}

TEST_CASE( "mounting_a_tied_mount_clears_its_leash_state", "[monster][mount]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();

    avatar &player = get_avatar();
    const tripoint_bub_ms horse_pos = player.pos_bub() + tripoint::east;
    monster &horse = spawn_test_monster( "mon_horse_police", horse_pos );
    horse.friendly = -1;
    horse.add_effect( effect_tied, 1_turns, true );
    horse.add_effect( effect_led_by_leash, 1_turns, true );

    REQUIRE( horse.tied_item );
    REQUIRE( horse.has_effect( effect_leashed ) );
    REQUIRE( horse.has_effect( effect_monster_saddled ) );

    ccb::domains::character::mount_creature( player,  horse );
    ccb::domains::character::forced_dismount( player );

    CHECK( player.has_amount( itype_rope_30, 1 ) );
    CHECK_FALSE( horse.tied_item );
    CHECK_FALSE( horse.has_effect( effect_leashed ) );
    CHECK_FALSE( horse.has_effect( effect_led_by_leash ) );
    CHECK( horse.has_effect( effect_monster_saddled ) );
}

TEST_CASE( "pet_equipment_slots_bridge_legacy_and_nested_equipment",
           "[monster][pet_equipment]" )
{
    monster horse( mon_horse );
    const pet_slot_id saddle_slot( pet_slot_saddle );
    const pet_slot_id saddlebag_slot( pet_slot_saddlebag );
    const pet_slot_id stirrup_slot( pet_slot_stirrup );

    const item tack( itype_horse_tack );
    const item stirrups( itype_horse_stirrups );
    const item saddlebags( itype_saddlebag );
    REQUIRE( tack.type->pet_equipment );
    REQUIRE( stirrups.type->pet_equipment );
    REQUIRE( saddlebags.type->pet_equipment );
    CHECK( tack.type->pet_equipment->slots == std::vector<std::string> { "saddle" } );
    CHECK( stirrups.type->pet_equipment->slots == std::vector<std::string> { "stirrup" } );
    CHECK( saddlebags.type->pet_equipment->slots == std::vector<std::string> { "saddlebag" } );
    CHECK( stirrup_slot.obj().mount_threshold_delta == 0 );
    CHECK( stirrup_slot.obj().melee_hit_multiplier == Approx( 1.0 ) );
    CHECK( tack.type->pet_equipment->mount_threshold_delta == -1 );
    CHECK( stirrups.type->pet_equipment->mount_threshold_delta == 0 );
    CHECK( stirrups.type->pet_equipment->melee_hit_multiplier == Approx( 1.1 ) );
    CHECK( stirrups.type->pet_equipment->fear_multiplier == Approx( 1.0 ) );

    REQUIRE_FALSE( ccb::domains::creatures::pet_slot_available( horse,  stirrup_slot ) );
    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  saddle_slot,
             item( itype_horse_tack ) ) );
    CHECK( horse.tack_item );
    CHECK( horse.has_effect( effect_monster_saddled ) );
    CHECK( ccb::domains::creatures::pet_equipment_mount_threshold_delta( horse ) == -1 );
    CHECK( ccb::domains::creatures::pet_slot_available( horse,  stirrup_slot ) );

    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  stirrup_slot,
             item( itype_horse_stirrups ) ) );
    CHECK( ccb::domains::creatures::pet_equipment_melee_hit_multiplier( horse ) == Approx( 1.1 ) );
    CHECK_FALSE( ccb::domains::creatures::remove_pet_equipment( horse,  saddle_slot ) );

    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  saddlebag_slot,
             item( itype_saddlebag ) ) );
    CHECK( ccb::domains::creatures::get_pet_storage( horse ) != nullptr );
    CHECK( horse.has_effect( effect_has_bag ) );

    REQUIRE( ccb::domains::creatures::remove_pet_equipment( horse,  stirrup_slot ) );
    REQUIRE( ccb::domains::creatures::remove_pet_equipment( horse,  saddlebag_slot ) );
    REQUIRE( ccb::domains::creatures::remove_pet_equipment( horse,  saddle_slot ) );
    CHECK_FALSE( horse.tack_item );
    CHECK_FALSE( horse.has_effect( effect_monster_saddled ) );
}

TEST_CASE( "horse_bridle_and_horseshoes_use_independent_equipment_slots",
           "[monster][pet_equipment]" )
{
    monster horse( mon_horse );
    const pet_slot_id bridle_slot( pet_slot_bridle );
    const pet_slot_id horseshoes_slot( pet_slot_horseshoes );
    const item bridle( itype_horse_bridle );
    const item horseshoes( itype_fitted_horseshoes );
    const item single_horseshoe( itype_horseshoe );

    REQUIRE( bridle.type->pet_equipment );
    REQUIRE( horseshoes.type->pet_equipment );
    CHECK_FALSE( single_horseshoe.type->pet_equipment );
    CHECK( bridle_slot.obj().accepts( bridle, horse ) );
    CHECK( horseshoes_slot.obj().accepts( horseshoes, horse ) );
    CHECK_FALSE( horseshoes_slot.obj().accepts( single_horseshoe, horse ) );
    CHECK( bridle.type->pet_equipment->fear_multiplier == Approx( 0.75 ) );
    CHECK( bridle.type->pet_equipment->spook_multiplier == Approx( 1.0 ) );
    CHECK( horseshoes.type->pet_equipment->mounted_move_cost_multiplier == Approx( 0.9 ) );
    const std::vector<std::pair<quality_id, int>> expected_qualities = {
        { qual_HAMMER, 1 }, { qual_PRYING_NAIL, 1 }
    };
    CHECK( horseshoes.type->pet_equipment->install_qualities == expected_qualities );
    CHECK( ccb::domains::creatures::pet_equipment_mount_threshold_delta( horse ) == 0 );
    CHECK( ccb::domains::creatures::pet_equipment_spook_multiplier( horse ) == Approx( 1.0 ) );
    CHECK( ccb::domains::creatures::pet_equipment_mounted_move_cost_multiplier( horse ) == Approx(
               1.0 ) );
    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  bridle_slot, bridle ) );
    CHECK( ccb::domains::creatures::pet_equipment_mount_threshold_delta( horse ) == 0 );
    CHECK( ccb::domains::creatures::pet_equipment_spook_multiplier( horse ) == Approx( 0.75 ) );
    CHECK( ccb::domains::creatures::pet_equipment_fear_multiplier( horse ) == Approx( 0.75 ) );
    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  horseshoes_slot, horseshoes ) );
    CHECK( ccb::domains::creatures::pet_equipment_mounted_move_cost_multiplier( horse ) == Approx(
               0.9 ) );
    CHECK( ccb::domains::creatures::get_pet_equipment( horse,  bridle_slot ) != nullptr );
    CHECK( ccb::domains::creatures::get_pet_equipment( horse,  horseshoes_slot ) != nullptr );

    monster loaded;
    deserialize_wrapper( [&loaded]( const JsonValue & value ) {
        loaded.deserialize( value.get_object() );
    }, serialize( horse ) );
    REQUIRE( ccb::domains::creatures::get_pet_equipment( loaded,  bridle_slot ) != nullptr );
    REQUIRE( ccb::domains::creatures::get_pet_equipment( loaded,  horseshoes_slot ) != nullptr );
    CHECK( ccb::domains::creatures::pet_equipment_fear_multiplier( loaded ) == Approx( 0.75 ) );
    CHECK( ccb::domains::creatures::pet_equipment_spook_multiplier( loaded ) == Approx( 0.75 ) );
    CHECK( ccb::domains::creatures::pet_equipment_mounted_move_cost_multiplier( loaded ) == Approx(
               0.9 ) );

    REQUIRE( ccb::domains::creatures::remove_pet_equipment( horse,  bridle_slot ) );
    CHECK( ccb::domains::creatures::pet_equipment_mount_threshold_delta( horse ) == 0 );
    CHECK( ccb::domains::creatures::pet_equipment_fear_multiplier( horse ) == Approx( 1.0 ) );
    CHECK( ccb::domains::creatures::pet_equipment_spook_multiplier( horse ) == Approx( 1.0 ) );
    REQUIRE( ccb::domains::creatures::remove_pet_equipment( horse,  horseshoes_slot ) );
    CHECK( ccb::domains::creatures::pet_equipment_mounted_move_cost_multiplier( horse ) == Approx(
               1.0 ) );
}

TEST_CASE( "mounted_equipment_slots_only_accept_declared_equipment",
           "[monster][pet_equipment]" )
{
    monster horse( mon_horse );
    const std::vector<std::pair<pet_slot_id, itype_id>> equipment = {
        { pet_slot_saddle, itype_horse_tack },
        { pet_slot_saddlebag, itype_saddlebag },
        { pet_slot_stirrup, itype_horse_stirrups },
        { pet_slot_bridle, itype_horse_bridle },
        { pet_slot_horseshoes, itype_fitted_horseshoes }
    };
    const item unrelated( itype_rock );

    for( const pet_slot &slot : get_all_pet_slots() ) {
        INFO( "slot: " << slot.id.str() );
        CHECK_FALSE( slot.accepts( unrelated, horse ) );
    }

    for( const auto &[slot, item_type] : equipment ) {
        INFO( "slot: " << slot.str() );
        CHECK_FALSE( ccb::domains::creatures::equip_pet_equipment( horse,  slot, unrelated ) );

        const item matching( item_type );
        REQUIRE( matching.type->pet_equipment );
        for( const auto &other : equipment ) {
            const pet_slot_id &other_slot = other.first;
            INFO( "item: " << item_type.str() << ", slot: " << other_slot.str() );
            CHECK( other_slot->accepts( matching, horse ) == ( other_slot == slot ) );
        }
    }
}

TEST_CASE( "horseshoe_installation_requires_farrier_tools", "[monster][pet_equipment]" )
{
    clear_avatar();
    avatar &player = get_avatar();
    const item horseshoes( itype_fitted_horseshoes );
    const auto missing_hammer = pet_inventory_ui::missing_install_quality( player, horseshoes );
    REQUIRE( missing_hammer );
    CHECK( missing_hammer->first == qual_HAMMER );

    player.i_add( item( itype_rock ) );
    const auto missing_puller = pet_inventory_ui::missing_install_quality( player, horseshoes );
    REQUIRE( missing_puller );
    CHECK( missing_puller->first == qual_PRYING_NAIL );

    player.set_wielded_item( item( itype_nail_puller ) );
    CHECK_FALSE( pet_inventory_ui::missing_install_quality( player, horseshoes ) );
}

TEST_CASE( "fitted_horseshoe_set_requires_four_horseshoes", "[monster][pet_equipment][recipe]" )
{
    const recipe_id horseshoe_set_recipe( recipe_fitted_horseshoes );
    REQUIRE( horseshoe_set_recipe.is_valid() );
    const requirement_data::alter_item_comp_vector &component_groups =
        horseshoe_set_recipe->simple_requirements().get_components();
    const bool requires_four_horseshoes = std::any_of(
    component_groups.begin(), component_groups.end(), []( const std::vector<item_comp> &group ) {
        return std::any_of( group.begin(), group.end(), []( const item_comp & component ) {
            return component.type == itype_horseshoe && component.count == 4;
        } );
    } );
    CHECK( requires_four_horseshoes );
}

TEST_CASE( "mech_mounting_does_not_require_animal_riding", "[monster][mount][riding]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();
    avatar &player = get_avatar();
    monster &mech = spawn_test_monster( mon_mech_recon.str(),
                                        player.pos_bub() + tripoint::east );
    mech.friendly = -1;
    REQUIRE_FALSE( mech.has_flag( mon_flag_PET_MOUNTABLE ) );
    player.set_skill_level( skill_swimming, 0 );

    REQUIRE( ccb::domains::character::try_mount_creature( player,  mech ) );
    CHECK( player.is_mounted() );
    CHECK( player.body_state().mounted_creature.get() == &mech );
    CHECK( player.get_skill_level( skill_swimming ) == 0 );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "unrestorable_pet_equipment_survives_loading", "[monster][pet_equipment][save]" )
{
    monster original( mon_horse );
    item bag( itype_saddlebag );
    REQUIRE( bag.put_in( item( itype_rock ), pocket_type::CONTAINER ).success() );
    original.inv.emplace_back( itype_rope_30 );
    pet_slot_id slot( "saddlebag" );
    SECTION( "removed_slot" ) {
        slot = pet_slot_removed_pet_slot;
    }
    SECTION( "missing_parent_equipment" ) {
        REQUIRE_FALSE( ccb::domains::creatures::pet_slot_available( original,  slot ) );
    }
    original.custom_pet_equipment[slot] = cata::make_value<item>( bag );

    monster loaded;
    deserialize_wrapper( [&loaded]( const JsonValue & value ) {
        loaded.deserialize( value.get_object() );
    }, serialize( original ) );

    REQUIRE( loaded.inv.size() == 2 );
    CHECK( loaded.custom_pet_equipment.empty() );
    bool found_rope = false;
    bool found_bag = false;
    for( const item &cargo : loaded.inv ) {
        if( cargo.typeId() == itype_rope_30 ) {
            found_rope = true;
        } else if( cargo.typeId() == itype_saddlebag ) {
            found_bag = true;
            REQUIRE( cargo.all_items_top( pocket_type::CONTAINER ).size() == 1 );
            CHECK( cargo.all_items_top( pocket_type::CONTAINER ).front()->typeId() == itype_rock );
        }
    }
    CHECK( found_rope );
    CHECK( found_bag );
}

TEST_CASE( "pet_cargo_uses_all_equipped_storage", "[monster][pet_equipment]" )
{
    monster horse( mon_horse );
    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  pet_slot_saddle,
             item( itype_horse_tack ) ) );
    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  pet_slot_saddlebag,
             item( itype_saddlebag ) ) );
    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  pet_slot_storage,
             item( itype_backpack ) ) );
    REQUIRE( ccb::domains::creatures::get_pet_storages( horse ).size() == 2 );

    item *backpack = ccb::domains::creatures::get_pet_equipment( horse,  pet_slot_storage );
    item *saddlebags = ccb::domains::creatures::get_pet_equipment( horse,  pet_slot_saddlebag );
    const item cargo( itype_rock );
    REQUIRE( ccb::domains::creatures::find_pet_storage( horse,  cargo ) == backpack );
    int stored = 0;
    while( ccb::domains::items::can_contain_directly( *( backpack ),  cargo ).success() ) {
        REQUIRE( ++stored < 200 );
        REQUIRE( backpack->put_in( cargo, pocket_type::CONTAINER ).success() );
    }
    REQUIRE( stored > 0 );
    REQUIRE( ccb::domains::creatures::find_pet_storage( horse,  cargo ) == saddlebags );
    REQUIRE( saddlebags->put_in( cargo, pocket_type::CONTAINER ).success() );

    monster loaded;
    deserialize_wrapper( [&loaded]( const JsonValue & value ) {
        loaded.deserialize( value.get_object() );
    }, serialize( horse ) );
    REQUIRE( ccb::domains::creatures::get_pet_storages( loaded ).size() == 2 );
    int loaded_items = 0;
    for( const item *storage : ccb::domains::creatures::get_pet_storages( loaded ) ) {
        for( const item *stored_item : storage->all_items_top( pocket_type::CONTAINER ) ) {
            loaded_items += stored_item->count();
        }
    }
    CHECK( loaded_items == stored + 1 );
    CHECK( ccb::domains::creatures::find_pet_storage( loaded,
            cargo ) == ccb::domains::creatures::get_pet_equipment( loaded,  pet_slot_saddlebag ) );
}

TEST_CASE( "athletics_reduces_mounted_movement_cost", "[monster][mount][riding]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();

    avatar &player = get_avatar();
    monster &horse = spawn_test_monster( "mon_horse", player.pos_bub() + tripoint::east );
    horse.friendly = -1;
    ccb::domains::character::mount_creature( player,  horse );

    player.set_skill_level( skill_swimming, 0 );
    player.set_movement_mode( move_mode_walk );
    CHECK( ccb::domains::character::mount_speed( player ) == Approx( 200.0 ).epsilon( 0.01 ) );
    const double walk_kmh = 3.6 * ccb::domains::character::mount_speed( player ) /
                            ccb::domains::character::run_cost( player,  100, false );
    CHECK( walk_kmh > 6.0 );
    CHECK( walk_kmh < 9.0 );
    player.set_movement_mode( move_mode_run );
    CHECK( ccb::domains::character::mount_speed( player ) == Approx( 250.0 ).epsilon( 0.01 ) );
    const double trot_kmh = 3.6 * ccb::domains::character::mount_speed( player ) /
                            ccb::domains::character::run_cost( player,  100, false );
    CHECK( trot_kmh > 15.0 );
    CHECK( trot_kmh < 23.0 );
    const int untrained_cost = ccb::domains::character::run_cost( player,  100, false );
    player.set_skill_level( skill_swimming, 10 );
    const int expert_cost = ccb::domains::character::run_cost( player,  100, false );

    CHECK( expert_cost < untrained_cost );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "athletics_and_bridle_reduce_mount_spook_chance",
           "[monster][mount][riding][pet_equipment]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();

    avatar &player = get_avatar();
    monster &horse = spawn_test_monster( "mon_horse", player.pos_bub() + tripoint::east );
    horse.friendly = -1;
    ccb::domains::character::mount_creature( player,  horse );
    monster &threat = spawn_test_monster( "mon_zombie_hulk",
                                          player.pos_bub() + tripoint::east );

    player.set_skill_level( skill_swimming, 0 );
    const double untrained_chance = ccb::domains::character::mount_spook_chance( player,  threat );
    const double tamed_refusal_chance = ccb::domains::character::mount_move_refusal_chance( player,
                                        threat );
    REQUIRE( untrained_chance > 1.0 );
    CHECK( tamed_refusal_chance > 0.0 );
    CHECK( tamed_refusal_chance < 100.0 );

    horse.friendly = 0;
    const double untamed_spook_chance = ccb::domains::character::mount_spook_chance( player,  threat );
    const double untamed_refusal_chance = ccb::domains::character::mount_move_refusal_chance( player,
                                          threat );
    CHECK( untrained_chance ==
           Approx( untamed_spook_chance * get_riding_config().tamed_mount_fear_multiplier ) );
    CHECK( tamed_refusal_chance ==
           Approx( untamed_refusal_chance * get_riding_config().tamed_mount_fear_multiplier ) );
    horse.friendly = -1;

    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  pet_slot_bridle,
             item( itype_horse_bridle ) ) );
    const double bridled_chance = ccb::domains::character::mount_spook_chance( player,  threat );
    const double bridled_refusal_chance = ccb::domains::character::mount_move_refusal_chance( player,
                                          threat );
    CHECK( bridled_chance < untrained_chance );
    CHECK( bridled_refusal_chance < tamed_refusal_chance );

    player.set_skill_level( skill_swimming, 10 );
    const double skilled_bridled_chance = ccb::domains::character::mount_spook_chance( player,
                                          threat );
    const double skilled_refusal_chance = ccb::domains::character::mount_move_refusal_chance( player,
                                          threat );
    CHECK( skilled_bridled_chance < bridled_chance );
    CHECK( skilled_bridled_chance == Approx( 0.1 ) );
    CHECK( skilled_refusal_chance == Approx( 0.1 ) );

    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "horseshoes_reduce_mounted_movement_cost", "[monster][mount][pet_equipment]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_creatures();

    avatar &player = get_avatar();
    monster &horse = spawn_test_monster( "mon_horse", player.pos_bub() + tripoint::east );
    horse.friendly = -1;
    player.set_skill_level( skill_swimming, 0 );
    ccb::domains::character::mount_creature( player,  horse );
    const int bare_cost = ccb::domains::character::run_cost( player,  100, false );

    REQUIRE( ccb::domains::creatures::equip_pet_equipment( horse,  pet_slot_horseshoes,
             item( itype_fitted_horseshoes ) ) );
    const int shod_cost = ccb::domains::character::run_cost( player,  100, false );
    CHECK( shod_cost < bare_cost );

    REQUIRE( ccb::domains::creatures::remove_pet_equipment( horse,  pet_slot_horseshoes ) );
    CHECK( ccb::domains::character::run_cost( player,  100, false ) == bare_cost );
    ccb::domains::character::forced_dismount( player );
}

TEST_CASE( "monster_broken_verify", "[monster]" )
{
    // verify monsters with death_function = BROKEN
    // actually have appropriate broken_name items
    const MonsterGenerator &generator = MonsterGenerator::generator();
    for( const mtype &montype : generator.get_all_mtypes() ) {
        if( montype.mdeath_effect.corpse_type != mdeath_type::BROKEN ) {
            continue;
        }
        if( !montype.broken_itype.is_empty() ) {
            CAPTURE( montype.id.c_str() );
            CHECK( montype.broken_itype.is_valid() );
            continue;
        }
        // this contraption should match mdeath::broken in mondeath.cpp
        // FIXME: Rewrite test so it doesn't use string manipulation or require broken_itype and delete it
        std::string broken_id_str = montype.id.str();
        if( broken_id_str.compare( 0, 4, "mon_" ) == 0 ) {
            broken_id_str.erase( 0, 4 );
        }
        broken_id_str.insert( 0, "broken_" ); // "broken_manhack", or "broken_eyebot", ...
        const itype_id targetitemid( broken_id_str );

        CAPTURE( montype.id.c_str() );
        CHECK( targetitemid.is_valid() );
    }
}

TEST_CASE( "limit_mod_size_bonus", "[monster]" )
{
    clear_creatures();
    g->place_player( { 66, 66, 0 } );
    const std::string monster_type = "mon_zombie";
    monster &test_monster = spawn_test_monster( monster_type, tripoint_bub_ms::zero );

    REQUIRE( test_monster.get_size() == creature_size::medium );

    test_monster.mod_size_bonus( -3 );
    CHECK( test_monster.get_size() == creature_size::tiny );

    clear_creatures();

    const std::string monster_type2 = "mon_feral_human_pipe";
    monster &test_monster2 = spawn_test_monster( monster_type2, tripoint_bub_ms::zero );

    REQUIRE( test_monster2.get_size() == creature_size::medium );

    test_monster2.mod_size_bonus( 3 );
    CHECK( test_monster2.get_size() == creature_size::huge );
}

TEST_CASE( "monsters_spawn_eggs", "[monster][reproduction]" )
{
    clear_map_without_vision();
    map &here = get_map();
    g->place_player( { 66, 66, 0 } );
    tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    monster &test_monster = spawn_test_monster( "mon_dummy_reproducer_eggs", loc );
    bool test_monster_spawns_eggs = false;
    int amount_of_iteration = 0;
    while( amount_of_iteration < 100 ) {
        test_monster.set_baby_timer( calendar::turn - 2_days );
        test_monster.try_reproduce();
        if( here.has_items( loc ) ) {
            test_monster_spawns_eggs = true;
            break;
        } else {
            amount_of_iteration++;
        }
    }
    CAPTURE( amount_of_iteration );
    CHECK( test_monster_spawns_eggs );
}

TEST_CASE( "egg_laying_speed_scales_reproduction_timers", "[monster][reproduction]" )
{
    clear_map_without_vision();
    g->place_player( { 66, 66, 0 } );
    const tripoint_bub_ms egg_loc = get_avatar().pos_bub() + tripoint::east;
    const tripoint_bub_ms live_birth_loc = egg_loc + tripoint::east;
    override_option egg_laying_speed( "EGG_LAYING_SPEED", "2.0" );
    override_option live_birth_speed( "LIVE_BIRTH_SPEED", "4.0" );

    monster &egg_layer = spawn_test_monster( "mon_dummy_reproducer_eggs", egg_loc );
    monster &live_birth = spawn_test_monster( "mon_dummy_reproducer_mon", live_birth_loc );

    REQUIRE( egg_layer.get_baby_timer().has_value() );
    REQUIRE( live_birth.get_baby_timer().has_value() );
    CHECK( *egg_layer.get_baby_timer() == calendar::turn + 12_hours );
    CHECK( *live_birth.get_baby_timer() == calendar::turn + 6_hours );
}

TEST_CASE( "zero_egg_laying_speed_disables_egg_production", "[monster][reproduction]" )
{
    clear_map_without_vision();
    map &here = get_map();
    g->place_player( { 66, 66, 0 } );
    const tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    override_option egg_laying_speed( "EGG_LAYING_SPEED", "0.0" );
    monster &egg_layer = spawn_test_monster( "mon_dummy_reproducer_eggs", loc );

    egg_layer.set_baby_timer( calendar::turn - 2_days );
    for( int i = 0; i < 100; ++i ) {
        egg_layer.try_reproduce();
    }

    CHECK_FALSE( here.has_items( loc ) );
    REQUIRE( egg_layer.get_baby_timer().has_value() );
    CHECK( *egg_layer.get_baby_timer() == calendar::turn + 1_days );
}

TEST_CASE( "zero_live_birth_speed_disables_live_births", "[monster][reproduction]" )
{
    clear_map_without_vision();
    creature_tracker &creatures = get_creature_tracker();
    g->place_player( { 66, 66, 0 } );
    const tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    override_option live_birth_speed( "LIVE_BIRTH_SPEED", "0.0" );
    monster &parent = spawn_test_monster( "mon_dummy_reproducer_mon", loc );

    get_map().spawn_monsters( true );
    const std::size_t creature_count_before_birth = creatures.get_monsters_list().size();

    parent.set_baby_timer( calendar::turn - 2_days );
    for( int i = 0; i < 100; ++i ) {
        parent.try_reproduce();
    }
    get_map().spawn_monsters( true );

    CHECK( creatures.get_monsters_list().size() == creature_count_before_birth );
    REQUIRE( parent.get_baby_timer().has_value() );
    CHECK( *parent.get_baby_timer() == calendar::turn + 1_days );
}

TEST_CASE( "monsters_spawn_egg_itemgroups", "[monster][reproduction]" )
{
    clear_map_without_vision();
    map &here = get_map();
    g->place_player( { 66, 66, 0 } );
    tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    monster &test_monster = spawn_test_monster( "mon_dummy_reproducer_egg_group", loc );
    bool test_monster_spawns_egg_group = false;
    int amount_of_iteration = 0;
    while( amount_of_iteration < 100 ) {
        test_monster.set_baby_timer( calendar::turn - 2_days );
        test_monster.try_reproduce();
        if( here.has_items( loc ) ) {
            test_monster_spawns_egg_group = true;
            break;
        } else {
            amount_of_iteration++;
        }
    }
    CAPTURE( amount_of_iteration );
    CHECK( test_monster_spawns_egg_group );
}

TEST_CASE( "monsters_spawn_babies", "[monster][reproduction]" )
{
    clear_map_without_vision();
    creature_tracker &creatures = get_creature_tracker();
    g->place_player( { 66, 66, 0 } );
    tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    monster &test_monster = spawn_test_monster( "mon_dummy_reproducer_mon", loc );
    bool test_monster_spawns_babies = false;
    int amount_of_iteration = 0;
    while( amount_of_iteration < 100 ) {
        test_monster.set_baby_timer( calendar::turn - 2_days );
        test_monster.try_reproduce();
        get_map().spawn_monsters( true );
        if( creatures.get_monsters_list().size() > 1 ) {
            test_monster_spawns_babies = true;
            break;
        } else {
            amount_of_iteration++;
        }
    }
    CAPTURE( amount_of_iteration );
    CHECK( test_monster_spawns_babies );
}

TEST_CASE( "monsters_spawn_baby_groups", "[monster][reproduction]" )
{
    clear_map_without_vision();
    creature_tracker &creatures = get_creature_tracker();
    g->place_player( { 66, 66, 0 } );
    tripoint_bub_ms loc = get_avatar().pos_bub() + tripoint::east;
    monster &test_monster = spawn_test_monster( "mon_dummy_reproducer_mon_group", loc );
    bool test_monster_spawns_baby_mongroup = false;
    int amount_of_iteration = 0;
    while( amount_of_iteration < 100 ) {
        test_monster.set_baby_timer( calendar::turn - 2_days );
        test_monster.try_reproduce();
        get_map().spawn_monsters( true );
        if( creatures.get_monsters_list().size() > 1 ) {
            test_monster_spawns_baby_mongroup = true;
            break;
        } else {
            amount_of_iteration++;
        }
    }
    CAPTURE( amount_of_iteration );
    CHECK( test_monster_spawns_baby_mongroup );
}

static void test_move_to_location( monster &test_monster, const tripoint_bub_ms &destination )
{
    tripoint_bub_ms old_location = test_monster.pos_bub();
    CAPTURE( old_location );
    CAPTURE( test_monster.wander_pos );
    int steps = 0;
    while( test_monster.pos_bub() != destination ) {
        test_monster.set_moves( 100 );
        test_monster.anger = 100;
        test_monster.wandf = 100;
        // Monsters can do silly things like trigger a no-op special attack instead of moving.
        // So keep trying until the monster does something meaningful.
        while( test_monster.get_moves() >= 0 && test_monster.pos_bub() == old_location && steps < 1000 ) {
            test_monster.move();
            steps++;
        }
        tripoint_bub_ms new_location = test_monster.pos_bub();
        if( new_location == destination ) {
            SUCCEED();
            return;
        }
        if( new_location == old_location || steps > 1000 ) {
            CAPTURE( steps );
            CAPTURE( destination );
            CAPTURE( old_location );
            CAPTURE( new_location );
            CAPTURE( get_player_character().pos_bub() );
            FAIL();
        }
        old_location = new_location;
    }
}


static void monster_can_move_to_map_center( const tripoint_bub_ms &origin )
{
    // Head for map center?
    const tripoint_bub_ms destination{ 11 * 6, 11 * 6, 0 };
    clear_creatures();
    REQUIRE( g->num_creatures() == 1 ); // the player
    monster &test_monster = spawn_test_monster( "mon_zombie", origin );
    map &m = get_map();
    test_monster.anger = 100;
    // TODO: check wander too
    test_monster.set_dest( m.get_abs( destination ) );
    test_move_to_location( test_monster, destination );
}

// This is a pathological test for an optimization added to mattack::parrot_at_danger because the monster
// does a flood-fill every time it tries to move instead of reusing an existing flood fill.
// Possibly this is because there's context that we normally set up first that this test is missing.
TEST_CASE( "monster_can_navigate_from_anywhere_in_reality_bubble", "[monster]" )
{
    // Remove interacting with the player as a complication.
    clear_map_and_put_player_underground();
    map &m = get_map();
    for( tripoint_bub_ms start_loc : m.points_on_zlevel( 0 ) ) {
        if( start_loc.x() == 0 || start_loc.y() == 0 ||
            start_loc.x() == 131 || start_loc.y() == 131 ) {
            monster_can_move_to_map_center( start_loc );
        }
    }
}

TEST_CASE( "monster_can_navigate_from_overmap_to_reality_bubble", "[monster][hordes]" )
{
    map &m = get_map();
    // Remove interacting with the player as a complication.
    clear_map_and_put_player_underground();
    const tripoint_bub_ms destination{ 11 * 6, 11 * 6, 0 };
    const tripoint_abs_ms spawn_location = m.get_abs( { -12, 66, 0 } );
    // Place monster on the local overmap.monster_map just outside the reality bubble.
    overmap_buffer.spawn_monster( spawn_location, mon_test_zombie );
    // Give the monster a goal location inside the bubble.
    overmap_buffer.alert_entity( spawn_location, m.get_abs( destination ), 100 );
    // This reference will be invalidated once the monster spawns in the reality bubble,
    // don't access it again after calling move_hordes().
    horde_entity *test_entity = overmap_buffer.entity_at( spawn_location );
    REQUIRE( test_entity != nullptr );
    REQUIRE( test_entity->is_active() );
    REQUIRE( test_entity->destination == m.get_abs( destination ) );
    REQUIRE( test_entity->tracking_intensity > 0 );
    // Process hordes and verify the monster appears on the reality bubble.
    int num_steps = 0;
    do {
        num_steps++;
        overmap_buffer.move_hordes();
        calendar::turn += 1_turns;
    } while( g->num_creatures() == 1 && num_steps < 100 );
    REQUIRE( g->num_creatures() > 1 );
    monster &local_test_monster = *g->all_monsters().items.front().lock();
    test_move_to_location( local_test_monster, destination );
}

TEST_CASE( "monster_can_navigate_from_overmap_to_reality_bubble_following_sound",
           "[monster][hordes][sound]" )
{
    // Remove interacting with the player as a complication.
    clear_map_and_put_player_underground();
    // Clear lingering sounds from queue.
    sounds::process_sounds();
    const tripoint_bub_ms destination{ 11 * 6, 11 * 6, 0 };
    // Place monster on the local overmap.monster_map just outside the reality bubble.
    map &m = get_map();
    tripoint_abs_ms entity_spawn_location( m.get_abs( { -12, 66, 0 } ) );
    horde_entity *test_mon_initial = nullptr;
    capture_debugmsg_during( [&]() {
        test_mon_initial = &overmap_buffer.spawn_monster( entity_spawn_location,
                           mon_test_zombie );
    } );
    // Assert monster is not wandering
    REQUIRE( test_mon_initial->tracking_intensity == 0 );
    // Give the monster a goal location inside the bubble by making a loud noise.
    std::string test_sound( "test sound" );
    sound( destination, 200, sounds::sound_t::combat, test_sound );
    sounds::process_sounds();
    // Assert monster is wandering
    horde_entity *test_mon = overmap_buffer.entity_at( entity_spawn_location );
    REQUIRE( test_mon != nullptr );
    REQUIRE( test_mon->tracking_intensity > 0 );
    CAPTURE( test_mon->tracking_intensity );
    CAPTURE( test_mon->destination );
    tripoint_bub_ms actual_destination = m.get_bub( test_mon->destination );
    REQUIRE( rl_dist( actual_destination, destination ) <= 12 );
    // This reference will be invalidated once the monster spawns in the reality bubble,
    // don't access it again after calling move_hordes().
    // Process hordes and verify the monster appears on the reality bubble.
    int num_steps = 0;
    do {
        num_steps++;
        overmap_buffer.move_hordes();
        calendar::turn += 1_turns;
    } while( g->num_creatures() == 1 && num_steps < 100 );
    REQUIRE( g->num_creatures() > 1 );
    monster &local_test_monster = *g->all_monsters().items.front().lock();
    test_move_to_location( local_test_monster, actual_destination );
}

TEST_CASE( "monster_moved_to_overmap_after_map_shift", "[monster][hordes]" )
{
    clear_map_without_vision();
    map &here = get_map();
    // Place character in the central submap of map.
    tripoint_bub_ms player_start_pos{ 11 * 6, 11 * 6, 0 };
    get_player_character().setpos( here, player_start_pos );

    const tripoint_bub_ms destination{ 11 * 6, 11 * 6, 0 };
    const tripoint_abs_ms abs_destination = here.get_abs( destination );
    // Place monster on the left edge of the reality bubble.
    monster &test_monster = spawn_test_monster( "mon_test_zombie", { 0, 11 * 6, 0 } );
    // Give the monster a goal location targting the player.
    test_monster.set_dest( abs_destination );
    // Move player to right, shifting the map so the monster is no longer present.
    int num_steps = 0;
    while( g->num_creatures() != 1 && num_steps < 36 ) {
        ++num_steps;
        g->place_player( get_player_character().pos_bub() + point::east );
        for( monster &critter : g->all_monsters() ) {
            if( critter.type->id != mon_test_zombie ) {
                g->remove_zombie( critter );
            }
        }
    }
    // In case something goes wrong, just how far did we move?
    CAPTURE( num_steps );
    // Verify that we shifted the monster off the map.
    REQUIRE( g->num_creatures() == 1 );

    num_steps = 0;
    do {
        num_steps++;
        overmap_buffer.move_hordes();
        calendar::turn += 1_turns;
    } while( g->num_creatures() == 1 && num_steps < 100 );
    REQUIRE( g->num_creatures() > 1 );
    monster &local_test_monster = *g->all_monsters().items.front().lock();
    test_move_to_location( local_test_monster, here.get_bub( abs_destination ) );
}


TEST_CASE( "monster_cant_enter_reality_bubble_because_wall", "[monster][hordes]" )
{
    // Remove interacting with the player as a complication.
    clear_map_and_put_player_underground();
    sounds::process_sounds();
    const tripoint_bub_ms destination{ 11 * 6, 11 * 6, 0 };
    // Place monster on the local overmap.monster_map just outside the reality bubble.
    map &m = get_map();
    overmap_buffer.spawn_monster( m.get_abs( { -24, 66, 0 } ), mon_test_zombie );
    // Give the monster a goal location inside the bubble by making a loud noise.
    std::string test_sound( "test sound" );
    sound( destination, 200, sounds::sound_t::combat, test_sound );
    sounds::process_sounds();
    // Put a wall between the monster and the overmap so they can't enter.
    for( int i = -12; i < 12; ++i ) {
        overmap_buffer.set_passable( m.get_abs( { -12, 66 + i, 0 } ), false );
    }
    // This reference will be invalidated once the monster spawns in the reality bubble,
    // don't access it again after calling move_hordes().
    // Process hordes and verify the monster doesn't make it onto the bubble.
    int step_attempts = 0;
    do {
        step_attempts++;
        overmap_buffer.move_hordes();
        calendar::turn += 1_turns;
    } while( g->num_creatures() == 1 && step_attempts < 100 );
    CAPTURE( step_attempts );
    REQUIRE( g->num_creatures() == 1 );
}

// The idea here is we wipe all the map data and place the player at world origin so that
// when we flatten the overmap area we will be using we don't have pre-existing mapgen outputs.
// EG the failure that led to this was the monster being placed in a lake,
// which prevented it from spawning since the target map space was "deep_water".
static void clear_area( const tripoint_abs_omt &start, const tripoint_abs_omt &end )
{
    // This has the side effect of placing the player at abs 0,0
    clear_overmaps();
    for( const tripoint_abs_omt &to_flatten : tripoint_range<tripoint_abs_omt>( start, end ) ) {
        overmap_buffer.ter_set( to_flatten, oter_field );
    }
}

static void walk_toward_monster_off_the_map( tripoint_abs_omt origin, point offset,
        point walk_direction, mtype_id id = mon_test_zombie )
{
    calendar::turn = calendar::start_of_game;
    tripoint_abs_ms monster_pos = project_to<coords::ms>( origin ) + walk_direction * 144 + offset;
    CAPTURE( monster_pos );

    map &here = get_map();
    Character &test_player = get_player_character();

    // Anywhere in the target omt is fine.
    g->place_player_overmap( origin );

    // Verify we don't try to spawn the monster on a "tainted" area of the map.
    REQUIRE( !here.inbounds( monster_pos ) );
    // Place monster in overmap::monster_map off the edge of the reality bubble.
    REQUIRE( nullptr == overmap_buffer.entity_at( monster_pos ) );
    REQUIRE( overmap_buffer.passable( monster_pos ) );
    overmap_buffer.spawn_monster( monster_pos, id );
    REQUIRE( nullptr != overmap_buffer.entity_at( monster_pos ) );

    // move player toward monster, triggering map shifts
    int num_steps = 0;
    while( !here.inbounds( monster_pos ) ) {
        ++num_steps;
        tripoint_bub_ms prev_loc = test_player.pos_bub();
        // Using game::place_player() instead of game::walk_move() to avoid
        // a bunch of things that can break the test.
        g->place_player( prev_loc + walk_direction );
        tripoint_bub_ms new_loc = test_player.pos_bub();
        CAPTURE( here.ter( prev_loc + walk_direction ) );
        CAPTURE( here.furn( prev_loc + walk_direction ) );
        REQUIRE( prev_loc != new_loc );
        CAPTURE( here.ter( here.get_bub( monster_pos ) ) );
        CAPTURE( here.furn( here.get_bub( monster_pos ) ) );
        if( num_steps % 24 == 0 ) {
            wipe_map_terrain();
        }
        for( monster &critter : g->all_monsters() ) {
            if( critter.type->id != id ) {
                critter.die( &here, nullptr );
            }
        }
        g->cleanup_dead();
    }

    // Retry materialization in case placement failed due to terrain.
    wipe_map_terrain();
    overmap_buffer.spawn_monster( project_to<coords::sm>( monster_pos ) );

    // place_critter_around() uses radius=1, so if the exact tile was blocked
    // during the map shift the monster may have materialized up to 1 tile away.
    // Search by type instead of exact position.
    tripoint_bub_ms expected_local = here.get_bub( monster_pos );
    CAPTURE( expected_local );
    CAPTURE( here.ter( expected_local ) );
    CAPTURE( here.furn( expected_local ) );
    CAPTURE( here.move_cost( expected_local ) );
    monster *tgt_monster = nullptr;
    for( monster &critter : g->all_monsters() ) {
        if( critter.type->id == id ) {
            tgt_monster = &critter;
            break;
        }
    }
    REQUIRE( tgt_monster != nullptr );
    tripoint_bub_ms actual_local = here.get_bub( tgt_monster->pos_abs() );
    CAPTURE( actual_local );
    CHECK( square_dist( actual_local, expected_local ) <= 1 );
    CHECK( nullptr == overmap_buffer.entity_at( monster_pos ) );
}

static void dormant_monsters_spawn_correctly( const tripoint_abs_omt &origin )
{
    walk_toward_monster_off_the_map( origin, point(), point::east, pseudo_dormant_mon_zombie_fat );

    uint64_t num_creatures_prev = g->num_creatures();
    // From here we know there is a monster at the expected location that has the right ID.
    // We also know it's the only monster on the map.

    map &here = get_map();
    // Verify it places the special dormant monster trap and corpse
    creature_tracker &creatures = get_creature_tracker();
    tripoint_bub_ms monster_location;
    bool found_target = false;
    for( const shared_ptr_fast<monster> &creature : creatures.get_monsters_list() ) {
        if( creature->type->id != pseudo_dormant_mon_zombie_fat ) {
            continue;
        }
        found_target = true;
        monster_location = here.get_bub( creature->pos_abs() );
        while( !creature->is_dead() ) {
            creature->set_moves( 1 );
            // Need process_turn to drop the special attack cooldown.
            creature->process_turn();
            creature->move();
        }
    }
    REQUIRE( found_target );
    g->cleanup_dead();

    CAPTURE( here.ter( monster_location ) );
    CAPTURE( here.furn( monster_location ) );
    CAPTURE( here.tr_at( monster_location ) );
    CAPTURE( here.move_cost( monster_location ) );

    CHECK( here.tr_at( monster_location ) == trap_id( "tr_dormant_corpse" ) );
    bool found_corpse = false;
    for( item &itm : here.i_at( monster_location ) ) {
        // Can be multiples, but just need one corpse.
        if( itm.is_corpse() ) {
            found_corpse = true;
            break;
        }
    }
    CHECK( found_corpse );
    // The monster count should have dropped by one since it destroyed itself.
    // This handles NPCs being present at random.
    CHECK( g->num_creatures() == num_creatures_prev - 1UL );
}

TEST_CASE( "monsters_appear_on_map_as_expected", "[monster][map][hordes]" )
{
    tripoint_abs_omt origin{ 90, 90, 0 };
    // This clear_area call is very expensive, so just do it once for all the related
    // tests and space them out far enough apart to avoid interfering with each other.
    clear_area( origin + point::north_west * 18, origin + point::south_east * 18 );
    // One horizontal + one vertical direction per quadrant to catch edge cases
    // concerning direction of movement or which quadrant of an OMT the monster is on.
    tripoint_abs_omt origin_nw = origin + point::north_west * 9;
    clear_creatures();
    walk_toward_monster_off_the_map( origin_nw, point( 6, 6 ), point::east );
    clear_creatures();
    walk_toward_monster_off_the_map( origin_nw, point( 6, 6 ), point::south );

    tripoint_abs_omt origin_ne = origin + point::north_east * 9;
    clear_creatures();
    walk_toward_monster_off_the_map( origin_ne, point( 18, 6 ), point::west );
    clear_creatures();
    walk_toward_monster_off_the_map( origin_ne, point( 18, 6 ), point::south );

    tripoint_abs_omt origin_sw = origin + point::south_west * 9;
    clear_creatures();
    walk_toward_monster_off_the_map( origin_sw, point( 6, 18 ), point::east );
    clear_creatures();
    walk_toward_monster_off_the_map( origin_sw, point( 6, 18 ), point::north );

    tripoint_abs_omt origin_se = origin + point::south_east * 9;
    clear_creatures();
    walk_toward_monster_off_the_map( origin_se, point( 18, 18 ), point::west );
    clear_creatures();
    walk_toward_monster_off_the_map( origin_se, point( 18, 18 ), point::north );
}

TEST_CASE( "dormant_monsters_materialize_correctly", "[monster][map][hordes]" )
{
    tripoint_abs_omt origin{ 90, 90, 0 };
    clear_area( origin + point::north_west * 18, origin + point::south_east * 18 );
    dormant_monsters_spawn_correctly( origin );
}

TEST_CASE( "failed_horde_placement_preserves_entity", "[monster][hordes]" )
{
    clear_map_and_put_player_underground();
    map &here = get_map();

    tripoint_bub_ms local_pos{ 60, 60, 0 };
    tripoint_abs_ms abs_pos = here.get_abs( local_pos );
    tripoint_abs_sm submap_pos = project_to<coords::sm>( abs_pos );

    SECTION( "lightweight entity preserved on placement failure" ) {
        // Block center + radius 1 so placement exhausts all candidates.
        for( const tripoint_bub_ms &p : here.points_in_radius( local_pos, 1 ) ) {
            here.ter_set( p, ter_t_palisade );
        }
        overmap_buffer.spawn_monster( abs_pos, mon_test_zombie );
        horde_entity *entity = overmap_buffer.entity_at( abs_pos );
        REQUIRE( entity != nullptr );
        REQUIRE( entity->monster_data == nullptr );

        overmap_buffer.spawn_monster( submap_pos );
        CHECK( overmap_buffer.entity_at( abs_pos ) != nullptr );

        // Unblock and retry.
        for( const tripoint_bub_ms &p : here.points_in_radius( local_pos, 1 ) ) {
            here.ter_set( p, ter_t_grass );
        }
        overmap_buffer.spawn_monster( submap_pos );
        CHECK( overmap_buffer.entity_at( abs_pos ) == nullptr );
        CHECK( get_creature_tracker().creature_at<monster>( abs_pos ) != nullptr );
    }

    SECTION( "heavyweight entity preserved on placement failure" ) {
        // Place and despawn to create a heavyweight horde entity.
        here.ter_set( local_pos, ter_t_grass );
        monster *live = g->place_critter_at( mon_test_zombie, local_pos );
        REQUIRE( live != nullptr );
        g->despawn_monster( *live );
        horde_entity *entity = overmap_buffer.entity_at( abs_pos );
        REQUIRE( entity != nullptr );
        REQUIRE( entity->monster_data != nullptr );

        for( const tripoint_bub_ms &position : here.points_in_radius( local_pos, 1 ) ) {
            if( position != local_pos ) {
                here.ter_set( position, ter_t_palisade );
            }
        }
        // Block center with another monster so critter_tracker::add fails.
        monster *blocker = g->place_critter_at( mon_test_zombie, local_pos );
        REQUIRE( blocker != nullptr );

        capture_debugmsg_during( [&submap_pos]() {
            overmap_buffer.spawn_monster( submap_pos );
        } );
        CHECK( overmap_buffer.entity_at( abs_pos ) != nullptr );

        // Remove blocker and retry.
        g->remove_zombie( *blocker );
        overmap_buffer.spawn_monster( submap_pos );
        CHECK( overmap_buffer.entity_at( abs_pos ) == nullptr );
        CHECK( get_creature_tracker().creature_at<monster>( abs_pos ) != nullptr );
    }
}

TEST_CASE( "obstacles_placed_on_map_are_present_in_overmap", "[map][hordes]" )
{
    clear_map_without_vision();
    map &here = get_map();
    tripoint_bub_ms player_start_pos{ 11 * 6, 11 * 6, 0 };
    Character &test_player = get_player_character();
    // Player spawned at known location.
    test_player.setpos( here, player_start_pos );

    // Place a series of obstacles on the map while recording their coordinates.
    tripoint_bub_ms obstacle_origin{ 30, 30, 0 };
    int obstacle_radius = 10;
    tripoint_abs_ms obstacle_eastern_border = here.get_abs( obstacle_origin + point::east *
            obstacle_radius );
    std::set<tripoint_abs_omt> edited_omts;
    std::set<tripoint_abs_ms> obstacle_locations;
    std::set<tripoint_abs_ms> passable_locations;
    for( const tripoint_bub_ms &candidate :
         here.points_in_radius( obstacle_origin, obstacle_radius ) ) {
        REQUIRE( here.passable( candidate ) );
        tripoint_abs_ms abs_candidate = here.get_abs( candidate );
        CHECK( overmap_buffer.passable( abs_candidate ) );
        if( one_in( 5 ) ) {
            here.ter_set( candidate, ter_t_palisade );
            REQUIRE( !here.passable( candidate ) );
            edited_omts.insert( project_to<coords::omt>( abs_candidate ) );
            obstacle_locations.insert( abs_candidate );
        } else {
            passable_locations.insert( abs_candidate );
        }
    }
    point_sm_ms l;
    submap *const current_submap = map_meddler::unsafe_get_submap_at( obstacle_origin, l );
    REQUIRE( current_submap->player_adjusted_map );
    REQUIRE( !obstacle_locations.empty() );
    // Navigate away from said obstacles.
    int steps = 0;
    while( here.inbounds( obstacle_eastern_border ) || steps < 100 ) {
        steps++;
        tripoint_bub_ms dest = get_player_character().pos_bub() + point::east;
        // Clear path ahead of player.
        here.set( dest, ter_t_grass, furn_f_null );
        REQUIRE( here.passable( dest ) );
        g->place_player( dest );
    }
    REQUIRE( !here.inbounds( obstacle_eastern_border ) );
    // Check that for each OMT we touched, it's marked as non-placeholder.
    for( const tripoint_abs_omt &expected_altered_omt : edited_omts ) {
        CHECK( !overmap_buffer.get_omt_summary( expected_altered_omt )->placeholder );
    }
    // Assert that obstacles are present and non-obstacles are not.
    for( const tripoint_abs_ms &expected_obstacle : obstacle_locations ) {
        CAPTURE( expected_obstacle );
        REQUIRE( !here.inbounds( expected_obstacle ) );
        CHECK( !overmap_buffer.passable( expected_obstacle ) );
    }
    for( const tripoint_abs_ms &expected_passable : passable_locations ) {
        CAPTURE( expected_passable );
        REQUIRE( !here.inbounds( expected_passable ) );
        CHECK( overmap_buffer.passable( expected_passable ) );
    }
}

TEST_CASE( "dormant_zombie_places_corpse_and_trap", "[monster][map]" )
{
    clear_map_without_vision();
    map &here = get_map();
    tripoint_bub_ms player_start_pos{ 11 * 6, 11 * 6, 0 };
    Character &test_player = get_player_character();
    // Player spawned at known location.
    test_player.setpos( here, player_start_pos );

    // Arbitrary point away from the player.
    tripoint_bub_ms spawn_point{ 6, 6, 0 };
    monster dormant_monster( pseudo_dormant_mon_zombie_fat );
    dormant_monster.bind_world( here.world() );
    REQUIRE( dormant_monster.can_move_to( spawn_point ) );
    monster *const placed_monster = g->place_critter_at( make_shared_fast<monster>( dormant_monster ),
                                    spawn_point );
    REQUIRE( placed_monster != nullptr );
    REQUIRE( placed_monster->pos_bub() == spawn_point );
    REQUIRE( placed_monster->type->id == dormant_monster.type->id );
    placed_monster->on_load();
    while( !placed_monster->is_dead() ) {
        placed_monster->set_moves( 1 );
        // Need process_turn to drop the special attack cooldown.
        placed_monster->process_turn();
        placed_monster->move();
    }
    REQUIRE( placed_monster->is_dead() );
    REQUIRE( placed_monster->pos_bub() == spawn_point );
    g->cleanup_dead();

    CHECK( here.tr_at( spawn_point ) == trap_id( "tr_dormant_corpse" ) );
    bool found_corpse = false;
    for( item &itm : here.i_at( spawn_point ) ) {
        if( itm.is_corpse() ) {
            found_corpse = true;
            break;
        }
    }
    CHECK( found_corpse );
    // The monster count should have dropped by one since it destroyed itself.
    CHECK( g->num_creatures() == 1 );
}

namespace merged_monster_ai_determinism_test
{

// Determinism guard for the monster-AI turn loop.
//
// CCB inherits CDDA's hard constraint: a fixed RNG seed plus identical initial
// state must produce a bit-for-bit identical replay. The single-threaded turn
// loop satisfies this today, and it is the invariant any future multithreading
// work (parallel caches, background mapgen, AI LOD) is most likely to break by
// reordering monster processing or interleaving the global RNG differently.
//
// This test pins that invariant: spawn a fixed swarm, advance a fixed number of
// turns twice from the same seed, and require the per-monster state fingerprints
// to match exactly. It is intentionally lightweight (no world save/load) so it
// can run as a fast CI gate. It also retroactively guards the cub-anger early-out
// optimization (it must not change RNG consumption or processing order).

namespace
{

// A compact, order-stable fingerprint of one monster's post-turn state. Any
// divergence in AI decisions (movement, anger/morale accrual, damage) shows up
// here. Position is in absolute ms so it is independent of map shifts.
struct mon_fingerprint {
    tripoint_abs_ms pos;
    int anger = 0;
    int morale = 0;
    int hp = 0;
    int moves = 0;

    bool operator==( const mon_fingerprint &o ) const {
        return pos == o.pos && anger == o.anger && morale == o.morale &&
               hp == o.hp && moves == o.moves;
    }
};

// Run one identical scenario from a fixed seed and return the ordered list of
// monster fingerprints after advancing `turns` turns. Creature_tracker iterates
// in a stable order, so the returned vector is comparable across runs.
std::vector<mon_fingerprint> run_scenario( unsigned int seed, int turns )
{
    clear_map();
    rng_set_engine_seed( seed );

    // A small ring of zombies around a central point. Zombies have no baby_type,
    // so this also exercises the cub-anger early-out path.
    const tripoint_bub_ms center{ 65, 65, 0 };
    const std::vector<tripoint_bub_ms> spots = {
        center + tripoint::north, center + tripoint::south,
        center + tripoint::east, center + tripoint::west,
        center + tripoint::north_east, center + tripoint::south_west,
    };
    std::vector<monster *> mons;
    mons.reserve( spots.size() );
    for( const tripoint_bub_ms &p : spots ) {
        mons.push_back( &spawn_test_monster( "mon_zombie", p ) );
    }

    for( int t = 0; t < turns; ++t ) {
        for( monster *m : mons ) {
            if( !m->is_dead() ) {
                move_monster_turn( *m );
            }
        }
        calendar::turn += 1_turns;
    }

    std::vector<mon_fingerprint> out;
    out.reserve( mons.size() );
    for( monster *m : mons ) {
        out.push_back( { m->pos_abs(), m->anger, m->morale, m->get_hp(), m->get_moves() } );
    }
    return out;
}

} // namespace

TEST_CASE( "monster_ai_replay_is_deterministic", "[monster][determinism]" )
{
    constexpr unsigned int seed = 4242424242u;
    constexpr int turns = 20;

    const std::vector<mon_fingerprint> first = run_scenario( seed, turns );
    const std::vector<mon_fingerprint> second = run_scenario( seed, turns );

    REQUIRE( first.size() == second.size() );
    for( size_t i = 0; i < first.size(); ++i ) {
        CHECK( first[i] == second[i] );
    }
}

} // namespace merged_monster_ai_determinism_test

namespace merged_monster_all_seeing_test
{

static const ter_str_id ter_t_brick_wall( "t_brick_wall" );
static const ter_str_id ter_t_floor( "t_floor" );

TEST_CASE( "all_seeing_ignores_opaque_obstacles", "[vision][monster][all_seeing]" )
{
    const bool nighttime = GENERATE( false, true );
    const bool target_is_avatar = GENERATE( false, true );
    CAPTURE( nighttime, target_is_avatar );
    restore_on_out_of_scope restore_turn( calendar::turn );
    set_time( calendar::turn_zero + ( nighttime ? 0_hours : 12_hours ) );
    clear_avatar();
    clear_map( 0, 1 );
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms target_position( 62, 60, 0 );
    you.setpos( here, target_position );
    monster &observer = spawn_test_monster( "mon_debug_puller_weak", origin );
    REQUIRE( observer.has_flag( mon_flag_ALL_SEEING ) );
    Creature *target = &you;
    if( !target_is_avatar ) {
        you.setpos( here, tripoint_bub_ms( 62, 62, 0 ) );
        target = &spawn_test_monster( "mon_zombie", target_position );
    }
    ccb::domains::maps::build_map_cache( here,  0 );
    REQUIRE( observer.sees( here, *target ) );

    SECTION( "wall" ) {
        here.ter_set( tripoint_bub_ms( 61, 60, 0 ), ter_t_brick_wall );
    }
    SECTION( "floor" ) {
        const tripoint_bub_ms upstairs( 60, 60, 1 );
        here.ter_set( upstairs, ter_t_floor );
        target->setpos( here, upstairs );
        here.invalidate_map_cache( 1 );
        ccb::domains::maps::build_map_cache( here,  1 );
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0 );
    REQUIRE_FALSE( here.sees( origin, target->pos_bub( here ), MAX_VIEW_DISTANCE ) );
    CHECK( observer.sees( here, *target ) );
}

TEST_CASE( "all_seeing_preserves_vision_range_limits", "[vision][monster][all_seeing]" )
{
    restore_on_out_of_scope restore_turn( calendar::turn );
    set_time( calendar::turn_zero + 12_hours );
    clear_avatar();
    clear_map();
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    you.setpos( here, tripoint_bub_ms( 62, 60, 0 ) );
    monster &observer = spawn_test_monster( "mon_debug_puller_weak", origin );
    REQUIRE( observer.has_flag( mon_flag_ALL_SEEING ) );
    const int vision_range = std::max( observer.type->vision_day, observer.type->vision_night );
    REQUIRE( vision_range < MAX_VIEW_DISTANCE );

    SECTION( "horizontal_range" ) {
        you.setpos( here, tripoint_bub_ms( origin.x() + vision_range, origin.y(), origin.z() ) );
        ccb::domains::maps::build_map_cache( here,  0 );
        CHECK( observer.sees( here, you ) );
        you.setpos( here, tripoint_bub_ms( origin.x() + vision_range + 1, origin.y(), origin.z() ) );
        CHECK_FALSE( observer.sees( here, you ) );
        you.setpos( here, tripoint_bub_ms( origin.x() + MAX_VIEW_DISTANCE + 1, origin.y(),
                                           origin.z() ) );
        CHECK_FALSE( observer.sees( here, you ) );
    }
    SECTION( "vertical_range" ) {
        observer.setpos( here, tripoint_bub_ms( origin.x(), origin.y(), -1 ), false );
        you.setpos( here, tripoint_bub_ms( origin.x(), origin.y(), fov_3d_z_range ), false );
        CHECK_FALSE( observer.sees( here, you ) );
    }
}

} // namespace merged_monster_all_seeing_test

namespace merged_monster_block_message_test
{

static const damage_type_id damage_bash( "bash" );
static const mtype_id mon_test_zombie( "mon_test_zombie" );
static const ter_str_id ter_t_wall( "t_wall" );

TEST_CASE( "monster_block_messages_respect_player_visibility", "[monster][block][messages]" )
{
    const bool hidden = GENERATE( false, true );
    const bool successful = GENERATE( false, true );
    CAPTURE( hidden, successful );
    clear_avatar();
    clear_map();
    restore_on_out_of_scope<time_point> restore_time( calendar::turn );
    calendar::turn = calendar::turn_zero + 12_hours;
    map &here = get_map();
    avatar &you = get_avatar();
    you.setpos( here, { 60, 60, 0 } );

    mtype blocker_type = mon_test_zombie.obj();
    blocker_type.block.chance = 100;
    blocker_type.block.effectiveness = 5;
    monster &blocker = spawn_test_monster( mon_test_zombie.str(), { 62, 60, 0 } );
    restore_on_out_of_scope<const mtype *> restore_type( blocker.type );
    blocker.type = &blocker_type;
    blocker.blocks_left = successful ? 1 : 0;
    if( hidden ) {
        here.ter_set( tripoint_bub_ms( 61, 60, 0 ), ter_t_wall );
    }
    g->reset_light_level();
    ccb::domains::maps::build_map_cache( here,  0 );
    REQUIRE( you.sees( here, blocker ) == !hidden );

    damage_instance damage( damage_bash, 10 );
    bodypart_id hit = body_part_torso.id();
    Messages::clear_messages();
    CHECK( blocker.block_hit( &you, hit, damage ) == successful );
    CHECK( damage.total_damage() == Approx( successful ? 5 : 10 ) );
    CHECK( Messages::size() == ( successful && !hidden ? 1 : 0 ) );
}

} // namespace merged_monster_block_message_test

namespace merged_monster_local_cache_test
{

TEST_CASE( "monster_local_cache_preserves_scent_weights", "[monster][local_cache]" )
{
    monster_local_cache<bool, 2, 1> cache;
    std::vector<std::array<int, 3>> original;
    std::vector<std::array<int, 3>> cached;
    int queries = 0;
    int original_queries = 0;
    for( int z = -1; z <= 1; ++z ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            for( int dy = -1; dy <= 1; ++dy ) {
                for( int x = dx - 1; x <= dx + 1; ++x ) {
                    for( int y = dy - 1; y <= dy + 1; ++y ) {
                        const bool valid = ( x + y + z ) % 2 == 0;
                        ++original_queries;
                        if( valid ) {
                            original.push_back( {x, y, z} );
                        }
                        if( cache.get( { x, y, z }, [&]() {
                        ++queries;
                        return valid;
                    } ) ) {
                            cached.push_back( {x, y, z} );
                        }
                    }
                }
            }
        }
    }
    CHECK( original == cached );
    CHECK( queries == 75 );
    CHECK( original_queries == 243 );
    CHECK( cached.size() > 75 );
}

TEST_CASE( "monster_local_cache_caches_missing_helpers_and_has_local_lifetime",
           "[monster][local_cache]" )
{
    int helper = 1;
    int queries = 0;
    monster_local_cache<int *, 1, 0> cache;
    for( int i = 0; i < 3; ++i ) {
        CHECK( cache.get( tripoint::south_west, [&]() {
            ++queries;
            return static_cast<int *>( nullptr );
        } ) == nullptr );
    }
    CHECK( queries == 1 );
    // Out-of-window queries are never aliased into a valid entry.
    for( const auto &offset : std::vector<std::array<int, 3>> {
    {2, 0, 0}, {-2, 0, 0}, {0, 2, 0}, {0, -2, 0}, {0, 0, 1}, {0, 0, -1}
} ) {
        CHECK( cache.get( { offset[0], offset[1], offset[2] }, [&]() {
            ++queries;
            return &helper;
        } ) == &helper );
    }
    CHECK( queries == 7 );
    monster_local_cache<int *, 1, 0> next_action;
    CHECK( next_action.get( tripoint::south_west, [&]() {
        return &helper;
    } ) == &helper );
}

} // namespace merged_monster_local_cache_test

namespace merged_monster_melee_visibility_test
{

static const efftype_id effect_invisibility( "invisibility" );

TEST_CASE( "rejected_monster_melee_is_not_a_debug_error", "[monster][regression]" )
{
    clear_map();
    const tripoint_bub_ms origin( 50, 50, 0 );
    monster &attacker = spawn_test_monster( "mon_zombie", origin );
    monster &target = spawn_test_monster( "mon_zombie", origin + tripoint::east );
    target.add_effect( effect_invisibility, 1_hours );
    REQUIRE( attacker.is_adjacent( &target, true ) );
    REQUIRE_FALSE( attacker.sees( get_map(), target ) );
    const int hp = target.get_hp();
    const int moves = attacker.get_moves();
    CHECK( capture_debugmsg_during( [&]() {
        CHECK_FALSE( attacker.melee_attack( target ) );
    } ).empty() );
    CHECK( target.get_hp() == hp );
    CHECK( attacker.get_moves() == moves - attacker.type->attack_cost );
}

} // namespace merged_monster_melee_visibility_test

namespace merged_monster_vision_test
{

static const ter_str_id ter_t_floor( "t_floor" );

static monster &spawn_and_clear( const tripoint_bub_ms &pos, bool set_floor )
{
    if( set_floor ) {
        get_map().set( pos, ter_t_floor, furn_str_id::NULL_ID() );
    }
    return spawn_test_monster( "mon_zombie", pos );
}

static const time_point midday = calendar::turn_zero + 12_hours;

TEST_CASE( "monsters_should_not_see_through_floors", "[vision]" )
{
    const map &here = get_map();

    calendar::turn = midday;
    clear_map( -2, 1 );
    monster &upper = spawn_and_clear( { 5, 5, 0 }, true );
    monster &adjacent = spawn_and_clear( { 5, 6, 0 }, true );
    monster &distant = spawn_and_clear( { 5, 3, 0 }, true );
    monster &lower = spawn_and_clear( { 5, 5, -1 }, true );
    monster &deep = spawn_and_clear( { 5, 5, -2 }, true );
    monster &sky = spawn_and_clear( { 5, 5, 1 }, false );

    // First check monsters whose vision should be blocked by floors.
    // One intervening floor between monsters.
    CHECK( !upper.sees( here, lower ) );
    CHECK( !lower.sees( here, upper ) );
    // Two intervening floors between monsters.
    CHECK( !upper.sees( here, deep ) );
    CHECK( !deep.sees( here,  upper ) );
    // One intervening floor and an open space between monsters.
    CHECK( !sky.sees( here, lower ) );
    CHECK( !lower.sees( here, sky ) );
    // One intervening floor between monsters, and offset one tile horizontally.
    CHECK( !adjacent.sees( here, lower ) );
    CHECK( !lower.sees( here,  adjacent ) );
    // One intervening floor between monsters, and offset two tiles horizontally.
    CHECK( !distant.sees( here, lower ) );
    CHECK( !lower.sees( here, distant ) );
    // Two intervening floors between monsters, and offset one tile horizontally.
    CHECK( !adjacent.sees( here,  deep ) );
    CHECK( !deep.sees( here, adjacent ) );
    // Two intervening floor between monsters, and offset two tiles horizontally.
    CHECK( !distant.sees( here, deep ) );
    CHECK( !deep.sees( here,  distant ) );

    // Then cases where they should be able to see each other.
    // No floor between monsters
    CHECK( upper.sees( here, sky ) );
    CHECK( sky.sees( here, upper ) );
    // Adjacent monsters.
    CHECK( upper.sees( here, adjacent ) );
    CHECK( adjacent.sees( here, upper ) );
    // distant monsters.
    CHECK( upper.sees( here, distant ) );
    CHECK( distant.sees( here, upper ) );
    // One intervening vertical tile and one intervening horizontal tile.
    CHECK( sky.sees( here, adjacent ) );
    CHECK( adjacent.sees( here, sky ) );
    // One intervening vertical tile and two intervening horizontal tiles.
    CHECK( sky.sees( here, distant ) );
    CHECK( distant.sees( here, sky ) );
}

TEST_CASE( "underground_monsters_cannot_see_or_cast_through_solid_floors",
           "[vision][monster][spell]" )
{
    restore_on_out_of_scope restore_turn( calendar::turn );
    set_time( calendar::turn_zero + 12_hours );
    const spell_id spell_fear_paralyze( "fear_paralyze" );
    const spell_id spell_stare( "stare" );
    const spell sp_fp( spell_fear_paralyze );
    const spell sp_st( spell_stare );

    clear_avatar();
    clear_map( -2, 1 );
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms player_pos( 60, 60, 0 );
    you.setpos( here, player_pos );
    for( int x = 40; x <= 80; ++x ) {
        for( int y = 40; y <= 80; ++y ) {
            here.ter_set( tripoint_bub_ms{ x, y, 0 }, ter_id( "t_atlas_soil_podzol_long_grass" ) );
            here.ter_set( tripoint_bub_ms{ x, y, -1 }, ter_id( "t_strconc_floor" ) );
            here.ter_set( tripoint_bub_ms{ x, y, -2 }, ter_id( "t_strconc_floor" ) );
        }
    }
    // Distant gap forces vertical downward shadowcasting across the bubble.
    here.ter_set( tripoint_bub_ms{ 20, 20, 0 }, ter_id( "t_open_air" ) );

    const tripoint_bub_ms direct_below( 60, 60, -1 );
    const tripoint_bub_ms angled_below( 60, 65, -1 );
    monster &gozu_direct = spawn_test_monster( "mon_gozu", direct_below );
    monster &gozu_angled = spawn_test_monster( "mon_gozu", angled_below );
    monster &eye_angled = spawn_test_monster( "mon_flaming_eye", { 61, 65, -1 } );
    here.invalidate_map_cache( 0 );
    here.invalidate_map_cache( -1 );
    here.invalidate_map_cache( -2 );
    ccb::domains::maps::build_map_cache( here, 0, false );

    CHECK( here.get_cache_ref( -1 ).seen_cache[angled_below.x()][angled_below.y()] == 0.0f );
    CHECK( here.get_cache_ref( -2 ).seen_cache[angled_below.x()][angled_below.y()] == 0.0f );
    CHECK_FALSE( gozu_direct.sees( here, you ) );
    CHECK_FALSE( gozu_angled.sees( here, you ) );
    CHECK_FALSE( eye_angled.sees( here, you ) );

    // Projectile spells (fear_paralyze, stare) must be stopped by solid floors.
    CHECK( calculate_spell_effect_area( sp_fp, player_pos, gozu_direct ).count( player_pos ) == 0 );
    CHECK( calculate_spell_effect_area( sp_st, player_pos, gozu_direct ).count( player_pos ) == 0 );
    CHECK( calculate_spell_effect_area( sp_fp, player_pos, gozu_angled ).count( player_pos ) == 0 );
    CHECK( calculate_spell_effect_area( sp_st, player_pos, eye_angled ).count( player_pos ) == 0 );

    // Spells still pass vertically through an actual open stairwell.
    here.ter_set( player_pos, ter_id( "t_stairs_down" ) );
    CHECK( calculate_spell_effect_area( sp_fp, player_pos, gozu_direct ).count( player_pos ) == 1 );
}

TEST_CASE( "seen_cache_rebuilds_after_build_floor_caches_consumes_floor_dirty",
           "[vision][monster]" )
{
    restore_on_out_of_scope restore_turn( calendar::turn );
    set_time( calendar::turn_zero + 12_hours );

    // Upward case: breaking a solid ceiling above the player where seen_cache is 0.0f.
    {
        clear_avatar();
        clear_map( -1, 1 );
        map &here = get_map();
        avatar &you = get_avatar();
        const tripoint_bub_ms player_pos( 60, 60, -1 );
        const tripoint_bub_ms target_pos( 60, 62, 0 );
        you.setpos( here, player_pos );
        for( int x = 50; x <= 70; ++x ) {
            for( int y = 50; y <= 70; ++y ) {
                here.ter_set( tripoint_bub_ms{ x, y, -1 }, ter_id( "t_strconc_floor" ) );
                here.ter_set( tripoint_bub_ms{ x, y, 0 }, ter_id( "t_strconc_floor" ) );
            }
        }
        monster &mon = spawn_test_monster( "mon_zombie", target_pos );
        here.invalidate_map_cache( -1 );
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here, -1, false );
        REQUIRE( here.get_cache_ref( 0 ).seen_cache[target_pos.x()][target_pos.y()] == 0.0f );
        REQUIRE_FALSE( mon.sees( here, you ) );

        here.ter_set( target_pos, ter_id( "t_open_air" ) );
        ccb::domains::maps::build_floor_caches( here );
        ccb::domains::maps::build_map_cache( here, -1, true );
        CHECK( here.get_cache_ref( 0 ).seen_cache[target_pos.x()][target_pos.y()] > 0.0f );
    }

    // Downward case: sealing an open hole below the player.
    {
        clear_avatar();
        clear_map( -1, 1 );
        map &here = get_map();
        avatar &you = get_avatar();
        const tripoint_bub_ms player_pos( 60, 60, 0 );
        const tripoint_bub_ms hole_mid( 60, 61, 0 );
        const tripoint_bub_ms hole_pos( 60, 62, 0 );
        const tripoint_bub_ms below_pos( 60, 62, -1 );
        you.setpos( here, player_pos );
        for( int x = 50; x <= 70; ++x ) {
            for( int y = 50; y <= 70; ++y ) {
                here.ter_set( tripoint_bub_ms{ x, y, -1 }, ter_id( "t_strconc_floor" ) );
                here.ter_set( tripoint_bub_ms{ x, y, 0 }, ter_id( "t_strconc_floor" ) );
            }
        }
        // Keep the adjacent tile open too so ledge_coverage does not obscure below_pos.
        here.ter_set( hole_mid, ter_id( "t_open_air" ) );
        here.ter_set( hole_pos, ter_id( "t_open_air" ) );
        monster &mon_below = spawn_test_monster( "mon_zombie", below_pos );
        here.invalidate_map_cache( -1 );
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here, 0, false );
        REQUIRE( here.get_cache_ref( -1 ).seen_cache[below_pos.x()][below_pos.y()] > 0.0f );
        REQUIRE( mon_below.sees( here, you ) );

        here.ter_set( hole_pos, ter_id( "t_strconc_floor" ) );
        ccb::domains::maps::build_floor_caches( here );
        ccb::domains::maps::build_map_cache( here, 0, true );
        CHECK( here.get_cache_ref( -1 ).seen_cache[below_pos.x()][below_pos.y()] == 0.0f );
        CHECK_FALSE( mon_below.sees( here, you ) );
    }
}

TEST_CASE( "cross_z_viewport_build_seen_cache_targets_origin_z_not_view_z",
           "[vision][monster]" )
{
    restore_on_out_of_scope restore_turn( calendar::turn );
    set_time( calendar::turn_zero + 12_hours );
    clear_avatar();
    clear_vehicles();
    clear_map( -1, 1 );
    on_out_of_scope cleanup( []() {
        clear_vehicles();
    } );

    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms player_pos( 60, 60, 0 );
    for( int x = 50; x <= 70; ++x ) {
        for( int y = 50; y <= 70; ++y ) {
            here.ter_set( tripoint_bub_ms{ x, y, -1 }, ter_id( "t_strconc_floor" ) );
            here.ter_set( tripoint_bub_ms{ x, y, 0 }, ter_id( "t_strconc_floor" ) );
        }
    }
    vehicle *const v = here.add_vehicle(
                           vproto_id( "vehicle_camera_test" ), player_pos, 0_degrees, 0,
                           veh_spawn_status::UNDAMAGED );
    REQUIRE( v != nullptr );
    v->camera_on = true;
    you.setpos( here, player_pos );

    here.invalidate_map_cache( 0 );
    here.invalidate_map_cache( -1 );
    ccb::domains::maps::build_map_cache( here, -1, false );

    CHECK( here.get_cache_ref( 0 ).seen_cache[player_pos.x()][player_pos.y()] ==
           VISIBILITY_FULL );
    CHECK( here.get_cache_ref( 0 ).camera_cache[player_pos.x()][player_pos.y()] > 0.0f );
    CHECK( here.get_cache_ref( -1 ).seen_cache[player_pos.x()][player_pos.y()] == 0.0f );
    CHECK( here.get_cache_ref( -1 ).camera_cache[player_pos.x()][player_pos.y()] == 0.0f );
    CHECK( here.get_cache_ref( -1 ).camera_cache_empty );
}

} // namespace merged_monster_vision_test
