#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "map_helpers_tests.h"
#include "domains/character/mutation.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"

static const efftype_id effect_winded( "winded" );

static const itype_id itype_flotation_vest( "flotation_vest" );
static const itype_id itype_swim_fins( "swim_fins" );

static const move_mode_id move_mode_crouch( "crouch" );
static const move_mode_id move_mode_prone( "prone" );
static const move_mode_id move_mode_run( "run" );
static const move_mode_id move_mode_walk( "walk" );

static const skill_id skill_swimming( "swimming" );

static const trait_id trait_DISIMMUNE( "DISIMMUNE" );

static void setup_test_lake()
{
    const ter_id t_water_dp( "t_water_dp" );
    const ter_id t_water_cube( "t_water_cube" );
    const ter_id t_lake_bed( "t_lake_bed" );

    build_water_test_map( t_water_dp, t_water_cube, t_lake_bed );
    const map &here = get_map();
    constexpr tripoint_bub_ms test_origin( 60, 60, 0 );

    REQUIRE( here.ter( test_origin ) == t_water_dp );
    REQUIRE( here.ter( test_origin + tripoint::below ) == t_water_cube );
    REQUIRE( here.ter( test_origin + tripoint( 0, 0, -2 ) ) == t_lake_bed );
}

TEST_CASE( "avatar_diving", "[diving]" )
{
    clear_avatar();
    setup_test_lake();

    Character &dummy = get_player_character();
    map &here = get_map();
    constexpr tripoint_bub_ms test_origin( 60, 60, 0 );

    GIVEN( "avatar is above water at z0" ) {
        ccb::domains::character::set_underwater( dummy,  false );
        dummy.setpos( here, test_origin );
        g->vertical_shift( 0 );

        WHEN( "avatar dives down" ) {
            g->vertical_move( -1, false );

            THEN( "avatar is underwater at z0" ) {
                REQUIRE( dummy.pos_bub() == test_origin );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_water_dp" ) );
                REQUIRE( dummy.is_underwater() );
            }
        }

        WHEN( "avatar swims up" ) {
            g->vertical_move( 1, false );

            THEN( "avatar is not underwater at z0" ) {
                REQUIRE( dummy.pos_bub() == test_origin );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_water_dp" ) );
                REQUIRE( !dummy.is_underwater() );
            }
        }
    }

    GIVEN( "avatar is underwater at z0" ) {
        ccb::domains::character::set_underwater( dummy,  true );
        dummy.setpos( here, test_origin );
        g->vertical_shift( 0 );

        WHEN( "avatar dives down" ) {
            g->vertical_move( -1, false );

            THEN( "avatar is underwater at z-1" ) {
                REQUIRE( dummy.pos_bub() == test_origin + tripoint::below );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_water_cube" ) );
                REQUIRE( dummy.is_underwater() );
            }
        }

        WHEN( "avatar swims up" ) {
            g->vertical_move( 1, false );

            THEN( "avatar is not underwater at z0" ) {
                REQUIRE( dummy.pos_bub() == test_origin );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_water_dp" ) );
                REQUIRE( !dummy.is_underwater() );
            }
        }
    }

    GIVEN( "avatar is underwater at z-1" ) {
        ccb::domains::character::set_underwater( dummy,  true );
        dummy.setpos( here, test_origin + tripoint::below );
        g->vertical_shift( -1 );

        WHEN( "avatar dives down" ) {
            g->vertical_move( -1, false );

            THEN( "avatar is underwater at z-2" ) {
                REQUIRE( dummy.pos_bub() == test_origin + tripoint( 0, 0, -2 ) );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_lake_bed" ) );
                REQUIRE( dummy.is_underwater() );
            }
        }

        WHEN( "avatar swims up" ) {
            g->vertical_move( 1, false );

            THEN( "avatar is underwater at z0" ) {
                REQUIRE( dummy.pos_bub() == test_origin );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_water_dp" ) );
                REQUIRE( dummy.is_underwater() );
            }
        }
    }

    GIVEN( "avatar is underwater at z-2" ) {
        ccb::domains::character::set_underwater( dummy,  true );
        dummy.setpos( here, test_origin + tripoint( 0, 0, -2 ) );
        g->vertical_shift( -2 );

        WHEN( "avatar dives down" ) {
            g->vertical_move( -1, false );

            THEN( "avatar is underwater at z-2" ) {
                REQUIRE( dummy.pos_bub() == test_origin + tripoint( 0, 0, -2 ) );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_lake_bed" ) );
                REQUIRE( dummy.is_underwater() );
            }
        }

        WHEN( "avatar swims up" ) {
            g->vertical_move( 1, false );

            THEN( "avatar is underwater at z-1" ) {
                REQUIRE( dummy.pos_bub() == test_origin + tripoint::below );
                REQUIRE( here.ter( dummy.pos_bub() ) == ter_id( "t_water_cube" ) );
                REQUIRE( dummy.is_underwater() );
            }
        }
    }

    // Put us back at 0. We shouldn't have to do this but other tests are
    // making assumptions about what z-level they're on.
    g->vertical_shift( 0 );
}

namespace
{
struct swimmer_stats {
    int strength = 0;
    int dexterity = 0;
};

struct swimmer_skills {
    int athletics = 0;
};

struct swimmer_gear {
    std::vector<itype_id> worn;
};

struct swimmer_traits {
    std::vector<std::string> traits;
};

struct swimmer_config {
    std::string stats_name;
    std::string skills_name;
    std::string gear_name;
    std::string traits_name;
    swimmer_stats stats{};
    swimmer_skills skills{};
    swimmer_gear gear;
    swimmer_traits traits;
    const profession *prof = nullptr;

    swimmer_config() = default;

    swimmer_config( std::string stats_name,
                    std::string skills_name,
                    std::string gear_name,
                    std::string traits_name,
                    swimmer_stats stats,
                    swimmer_skills skills,
                    swimmer_gear gear,
                    swimmer_traits traits ) :
        stats_name( std::move( stats_name ) ), skills_name( std::move( skills_name ) ),
        gear_name( std::move( gear_name ) ),
        traits_name( std::move( traits_name ) ), stats( stats ), skills( skills ),
        gear( std::move( gear ) ),
        traits( std::move( traits ) ) {
    }

    swimmer_config( swimmer_stats stats,
                    swimmer_skills skills,
                    swimmer_gear gear,
                    swimmer_traits traits ): stats( stats ), skills( skills ), gear( std::move( gear ) ),
        traits( std::move( traits ) )
    {}
};

struct swim_result {
    int move_cost = 0;
    int steps = 0;
};
} // namespace

static const std::unordered_map<std::string, swimmer_stats> stats_map = {
    {"minimum", { 4, 4 }},
    {"average", {8, 8 }},
    {"maximum", {20, 20 }},
};

static const std::unordered_map<std::string, swimmer_skills> skills_map = {
    {"none", { 0 }},
    {"professional", {5 }},
    {"maximum", {10 }},
};

static const std::unordered_map<std::string, swimmer_gear> gear_map = {
    {"none", {}},
    {"fins", {{itype_swim_fins}}},
    {"flotation vest", {{itype_flotation_vest}}},
};

static const std::unordered_map<std::string, swimmer_traits> traits_map = {
    {"none", {}},
    {"paws", {{"PAWS"}}},
    {"large paws", {{"PAWS_LARGE"}}},
    {"webbed hands", {{"WEBBED"}}},
    {"webbed hands and feet", {{"WEBBED", "WEBBED_FEET"}}},
};

namespace
{
struct swim_scenario {
    move_mode_id move_mode;
    swimmer_config config;

    swim_scenario( const move_mode_id move_mode,
                   const std::string &stats_key, const std::string &skills_key, const std::string &gear_key,
                   const std::string
                   & traits_key ) :
        move_mode( move_mode ) {
        config = swimmer_config( stats_key, skills_key, gear_key, traits_key, stats_map.at( stats_key ),
                                 skills_map.at( skills_key ), gear_map.at( gear_key ), traits_map.at( traits_key ) );
    }

    std::string name() const {
        return string_format( "move: %s, stats: %s, skills: %s, gear: %s, traits: %s", move_mode.str(),
                              config.stats_name, config.skills_name, config.gear_name, config.traits_name );
    }
};
} // namespace

static int swimming_steps( avatar &swimmer )
{
    map &here = get_map();
    const tripoint_bub_ms left = swimmer.pos_bub();
    const tripoint_bub_ms right = left + tripoint::east;
    int steps = 0;
    constexpr int STOP_STEPS = 9000;
    int last_moves = swimmer.get_speed();
    int last_stamina = swimmer.get_stamina_max();
    swimmer.set_moves( last_moves );
    swimmer.set_stamina( last_stamina );
    while( swimmer.get_stamina() > 0 && !swimmer.has_effect( effect_winded ) && steps < STOP_STEPS ) {
        if( steps % 2 == 0 ) {
            REQUIRE( swimmer.pos_bub() == left );
            REQUIRE( avatar_action::move( swimmer, here, tripoint_rel_ms::east ) );
        } else {
            REQUIRE( swimmer.pos_bub() == right );
            REQUIRE( avatar_action::move( swimmer, here, tripoint_rel_ms::west ) );
        }
        ++steps;
        REQUIRE( swimmer.get_moves() < last_moves );
        if( swimmer.get_moves() <= 0 ) {
            calendar::turn += 1_turns;
            const int stamina_cost = last_stamina - swimmer.get_stamina();
            REQUIRE( stamina_cost > 0 );
            swimmer.update_body();
            swimmer.process_turn();
            last_stamina = swimmer.get_stamina();
        }
        last_moves = swimmer.get_moves();
    }
    swimmer.setpos( here, left );
    return steps;
}

static void configure_swimmer( avatar &swimmer, const move_mode_id move_mode,
                               const swimmer_config &config )
{
    swimmer.set_str_base( config.stats.strength );
    swimmer.set_dex_base( config.stats.dexterity );
    swimmer.set_str_bonus( 0 );
    swimmer.set_dex_bonus( 0 );

    swimmer.set_skill_level( skill_swimming, config.skills.athletics );
    SkillLevel &level = swimmer.get_skill_level_object( skill_swimming );
    if( level.isTraining() ) {
        level.toggleTraining();
    }

    for( const std::string &trait : config.traits.traits ) {
        swimmer.toggle_trait( trait_id( trait ) );
    }

    for( const itype_id &worn : config.gear.worn ) {
        swimmer.wear_item( item( worn ), false );
    }

    if( config.prof != nullptr ) {
        swimmer.identity().prof = config.prof;
        ccb::domains::character::add_profession_items( swimmer );
    }

    swimmer.toggle_trait( trait_DISIMMUNE ); // random diseases can flake the test
    swimmer.set_movement_mode( move_mode );
}

static swim_result swim( avatar &swimmer, const move_mode_id move_mode,
                         const swimmer_config &config )
{
    clear_avatar();
    configure_swimmer( swimmer, move_mode, config );

    const swim_result result{ ccb::domains::character::swim_speed( swimmer ), swimming_steps( swimmer ) };
    return result;
}

// Combinatorial explosion! Generate all possible combinations of stats, skills, gear, and
// traits based our our predefined entries (which represent the things that influence swimming
// in the current logic), and then combine them with each possible move mode.
static std::vector<swim_scenario> generate_scenarios()
{
    std::vector<swim_scenario> scenarios;

    const std::vector<move_mode_id> move_modes = { move_mode_walk, move_mode_crouch, move_mode_run, move_mode_prone };

    for( const move_mode_id &move_mode : move_modes ) {
        for( const std::pair<const std::string, swimmer_stats> &stats : stats_map ) {
            for( const std::pair<const std::string, swimmer_skills> &skills : skills_map ) {
                for( const std::pair<const std::string, swimmer_gear> &gear : gear_map ) {
                    for( const std::pair<const std::string, swimmer_traits> &traits : traits_map ) {
                        scenarios.emplace_back( move_mode, stats.first, skills.first, gear.first,
                                                traits.first );
                    }
                }
            }
        }
    }

    return scenarios;
}

TEST_CASE( "generate_swim_move_cost_and_distance_values", "[.]" )
{
    setup_test_lake();

    avatar &dummy = get_avatar();

    std::map<std::string, swim_result> results;

    for( const swim_scenario &scenario : generate_scenarios() ) {
        const swim_result result = swim( dummy, scenario.move_mode, scenario.config );
        results[scenario.name()] = result;
    }

    for( std::pair<const std::string, swim_result> &x : results ) {
        printf( "{\"%s\", swim_result{%i, %i}},\n", x.first.c_str(), x.second.move_cost, x.second.steps );
    }
}

TEST_CASE( "export_scenario_swim_move_cost_and_distance_values", "[.]" )
{
    setup_test_lake();

    avatar &dummy = get_avatar();

    std::ofstream testfile;
    testfile.open( std::filesystem::u8path( "swim-scenarios.csv" ), std::ofstream::trunc );
    testfile << "scenario, move cost, steps" << std::endl;

    for( const swim_scenario &scenario : generate_scenarios() ) {
        const swim_result result = swim( dummy, scenario.move_mode, scenario.config );
        testfile << "\"" << scenario.name() << "\"" << ", " << result.move_cost << ", " << result.steps <<
                 std::endl;
    }

    testfile.close();
}

// This "test" reports the swim cost and distance for all professions,
// assuming average stats, no traits, and whatever athletics skill and
// gear is provided by the profession itself. We don't really need to
// assert anything here (yet) but for informational purposes it is
// interesting to see the data as a slightly better "gut-check". Our
// "professional swimmer" doesn't swim very well.
TEST_CASE( "export_profession_swim_cost_and_distance", "[.]" )
{
    setup_test_lake();

    avatar &dummy = get_avatar();

    std::ofstream testfile;
    testfile.open( std::filesystem::u8path( "swim-profession.csv" ), std::ofstream::trunc );
    testfile << "profession, move cost, steps" << std::endl;

    const std::vector<profession> &all = profession::get_all();
    for( const profession &prof : all ) {
        std::vector<trait_id> traits;
        std::vector<std::string> trait_ids;
        for( const trait_and_var &trait : prof.get_locked_traits() ) {
            traits.push_back( trait.trait );
            trait_ids.push_back( trait.trait.str() );
        }
        int max_athletics = 0;
        for( const profession::StartingSkill &skill : prof.skills() ) {
            if( skill.first == skill_swimming && skill.second > max_athletics ) {
                max_athletics = skill.second;
            }
        }

        swimmer_config config( stats_map.at( "average" ), swimmer_skills{ max_athletics },
                               gear_map.at( "none" ), swimmer_traits{ trait_ids } );
        config.prof = &prof;
        const swim_result result = swim( dummy, move_mode_walk, config );
        testfile << prof.ident().str() << ", " << result.move_cost << ", " << result.steps << std::endl;
    }

    testfile.close();
}

// This "test" exports swim move cost and distance data to csv for analysis and review.
TEST_CASE( "export_swim_move_cost_and_distance_data", "[.]" )
{
    setup_test_lake();

    avatar &dummy = get_avatar();

    std::ofstream testfile;
    testfile.open( std::filesystem::u8path( "swim-skill.csv" ), std::ofstream::trunc );
    testfile << "athletics, move cost, steps" << std::endl;
    for( int i = 0; i <= 10; i++ ) {
        swimmer_config config( stats_map.at( "average" ), swimmer_skills{i}, gear_map.at( "none" ),
                               traits_map.at( "none" ) );
        const swim_result result = swim( dummy, move_mode_walk, config );
        testfile << i << ", " << result.move_cost << ", " << result.steps << std::endl;
    }
    testfile.close();

    testfile.open( std::filesystem::u8path( "swim-strength.csv" ), std::ofstream::trunc );
    testfile << "strength, move cost, steps" << std::endl;
    for( int i = 4; i <= 20; i++ ) {
        swimmer_config config( {i, 8}, skills_map.at( "none" ), gear_map.at( "none" ),
                               traits_map.at( "none" ) );
        const swim_result result = swim( dummy, move_mode_walk, config );
        testfile << i << ", " << result.move_cost << ", " << result.steps << std::endl;
    }
    testfile.close();

    testfile.open( std::filesystem::u8path( "swim-dexterity.csv" ), std::ofstream::trunc );
    testfile << "dexterity, move cost, steps" << std::endl;
    for( int i = 4; i <= 20; i++ ) {
        swimmer_config config( { 8, i }, skills_map.at( "none" ), gear_map.at( "none" ),
                               traits_map.at( "none" ) );
        const swim_result result = swim( dummy, move_mode_walk, config );
        testfile << i << ", " << result.move_cost << ", " << result.steps << std::endl;
    }
    testfile.close();
}
