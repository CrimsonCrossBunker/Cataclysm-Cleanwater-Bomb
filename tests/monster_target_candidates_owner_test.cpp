#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "legacy_frontends/avatar.h"
#include "cata_catch.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/line.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monfaction.h"
#include "domains/creatures/mtype.h"
#include "player_helpers.h"
#include "domains/creatures/monster_ops.h"

TEST_CASE( "monster_candidate_owner_tracks_move_swap_remove_and_add",
           "[monster][target_candidates_owner]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    creature_tracker &tracker = get_creature_tracker();
    for( int i = 0; i < 258; ++i ) {
        spawn_test_monster( "mon_zombie", tripoint_bub_ms( 80 + i % 16, 80 + i / 16, 0 ) );
    }
    std::vector<shared_ptr_fast<monster>> result;
    const tripoint_abs_ms origin = here.get_abs( tripoint_bub_ms( 1, 1, 0 ) );
    REQUIRE( tracker.nearby_monster_targets( origin, result ) );
    // Absolute grid alignment can include an extra band; no actually nearby
    // target may be omitted. Move one across several cells and then swap it.
    auto first = tracker.get_monsters_list().front();
    auto last = tracker.get_monsters_list().back();
    last->setpos( here, tripoint_bub_ms( 2, 1, 0 ) );
    REQUIRE( tracker.nearby_monster_targets( origin, result ) );
    CHECK( std::find( result.begin(), result.end(), last ) != result.end() );
    tracker.swap_positions( *first, *last );
    REQUIRE( tracker.nearby_monster_targets( origin, result ) );
    CHECK( std::find( result.begin(), result.end(), first ) != result.end() );
    tracker.remove( *first );
    REQUIRE( tracker.nearby_monster_targets( origin, result ) );
    CHECK( std::find( result.begin(), result.end(), first ) == result.end() );
    monster &replacement = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 2, 1, 0 ) );
    REQUIRE( tracker.nearby_monster_targets( origin, result ) );
    CHECK( std::any_of( result.begin(), result.end(), [&]( const auto & ptr ) {
        return ptr.get() == &replacement;
    } ) );
    const auto &ordered = tracker.get_monsters_list();
    std::size_t previous = 0;
    for( const auto &candidate : result ) {
        const auto found = std::find( ordered.begin() + previous, ordered.end(), candidate );
        REQUIRE( found != ordered.end() );
        previous = std::distance( ordered.begin(), found ) + 1;
    }
    tracker.clear();
    CHECK_FALSE( tracker.nearby_monster_targets( origin, result ) );
    CHECK( result.empty() );
}

TEST_CASE( "monster_group_bash_matches_uncached_rays", "[monster][group_bash]" )
{
    clear_avatar();
    clear_map_without_vision();
    get_avatar().setpos( get_map(), tripoint_bub_ms( 40, 40, 0 ) );
    creature_tracker &tracker = get_creature_tracker();
    for( int x = 50; x <= 62; ++x ) {
        for( int y = 50; y <= 62; ++y ) {
            spawn_test_monster( "mon_zombie", tripoint_bub_ms( x, y, 0 ) );
        }
    }
    const tripoint_bub_ms origin( 56, 56, 0 );
    monster &basher = *tracker.creature_at<monster>( origin );
    REQUIRE( basher.has_flag( mon_flag_GROUP_BASH ) );
    for( int pass = 0; pass < 2; ++pass ) {
        if( pass == 1 ) {
            tracker.remove( *tracker.creature_at<monster>( tripoint_bub_ms( 57, 56, 0 ) ) );
            tracker.remove( *tracker.creature_at<monster>( tripoint_bub_ms( 55, 55, 0 ) ) );
        }
        for( int dx = -1; dx <= 1; ++dx ) {
            for( int dy = -1; dy <= 1; ++dy ) {
                if( dx == 0 && dy == 0 ) {
                    continue;
                }
                const tripoint_bub_ms target = origin + tripoint_rel_ms( dx, dy, 0 );
                std::vector<tripoint_bub_ms> path = continue_line(
                                                        std::vector<tripoint_bub_ms> {target, origin}, 5 );
                path.insert( path.begin(), origin );
                tripoint_bub_ms previous = target;
                std::map<damage_type_id, int> expected;
                for( const tripoint_bub_ms &p : path ) {
                    for( const point_bub_ms &q : squares_in_direction( previous.xy(), p.xy() ) ) {
                        const tripoint_bub_ms candidate( q, target.z() );
                        monster *helper = nullptr;
                        for( const tripoint_bub_ms &step : line_to( target, candidate, 0, 0 ) ) {
                            helper = tracker.creature_at<monster>( step );
                            if( !helper || !helper->has_flag( mon_flag_GROUP_BASH ) ||
                                helper->is_hallucination() ) {
                                helper = nullptr;
                                break;
                            }
                        }
                        if( helper ) {
                            const double distance = rl_dist( candidate, target );
                            for( const auto &damage : ccb::domains::creatures::bash_skill( *helper ) ) {
                                expected[damage.first] += damage.second / distance;
                            }
                        }
                    }
                    previous = p;
                }
                CHECK( ccb::domains::creatures::group_bash_skill( basher,  target ) == expected );
            }
        }
    }
    tracker.clear();
}

TEST_CASE( "monster_candidate_owner_stays_enabled_for_large_populations",
           "[monster][target_candidates_owner]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    creature_tracker &tracker = get_creature_tracker();
    std::vector<shared_ptr_fast<monster>> result;
    const tripoint_abs_ms origin = here.get_abs( tripoint_bub_ms( 2, 2, 0 ) );
    for( int population : {
             255, 256, 4096, 4097, 15903
         } ) {
        while( static_cast<int>( tracker.size() ) < population ) {
            const int i = tracker.size();
            spawn_test_monster( "mon_zombie", tripoint_bub_ms( 2 + i % 128, 2 + i / 128, 0 ) );
        }
        CAPTURE( population );
        REQUIRE( tracker.nearby_monster_targets( origin, result ) == ( population >= 256 ) );
        if( population >= 256 ) {
            REQUIRE_FALSE( result.empty() );
            CHECK( result.front() == tracker.get_monsters_list().front() );
        } else {
            CHECK( result.empty() );
        }
    }
    tracker.clear();
}

TEST_CASE( "friendly_candidate_membership_changes_immediately",
           "[monster][target_candidates_owner]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    creature_tracker &tracker = get_creature_tracker();
    for( int i = 0; i < 258; ++i ) {
        monster &mon = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 2 + i % 16, 2 + i / 16, 0 ) );
        mon.friendly = -1;
    }
    const auto subject = tracker.get_monsters_list().front();
    std::vector<shared_ptr_fast<monster>> result;
    REQUIRE( tracker.nearby_monster_targets( subject->pos_abs(), result ) );
    CHECK( result.empty() );
    subject->friendly = 1;
    --subject->friendly;
    REQUIRE( tracker.nearby_monster_targets( subject->pos_abs(), result ) );
    REQUIRE( result.size() == 1 );
    CHECK( result.front() == subject );
    subject->setpos( here, tripoint_bub_ms( 1, 1, 0 ) );
    REQUIRE( tracker.nearby_monster_targets( subject->pos_abs(), result ) );
    REQUIRE( result.size() == 1 );
    CHECK( result.front() == subject );
    subject->friendly = -1;
    REQUIRE( tracker.nearby_monster_targets( subject->pos_abs(), result ) );
    CHECK( result.empty() );
    tracker.clear();
}

TEST_CASE( "danger_candidates_use_actual_factions_and_live_membership",
           "[monster][target_candidates_owner]" )
{
    clear_avatar();
    clear_map_without_vision();
    creature_tracker &tracker = get_creature_tracker();
    monster &observer = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 60, 60, 0 ) );
    monster &ally = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 61, 60, 0 ) );
    monster &other = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 62, 60, 0 ) );
    observer.friendly = ally.friendly = other.friendly = -1;
    const auto compare = [&]() {
        std::vector<Creature *> expected;
        tracker.for_each_reachable( observer, [&]( Creature * creature ) {
            const monster *mon = creature->as_monster();
            if( !mon || mon->faction->attitude( observer.faction ) == MFA_HATE ||
                mon->faction->attitude( observer.faction ) == MFA_BY_MOOD ) {
                expected.push_back( creature );
            }
        } );
        std::vector<Creature *> actual;
        tracker.find_reachable( observer, [&]( const mfaction_id & faction ) {
            const mf_attitude attitude = faction->attitude( observer.faction );
            return attitude == MFA_HATE || attitude == MFA_BY_MOOD ||
                   tracker.faction_has_reachable_characters( faction );
        }, [&]( Creature * creature ) {
            actual.push_back( creature );
            return false;
        } );
        REQUIRE( actual.size() == expected.size() );
        for( std::size_t i = 0; i < actual.size(); ++i ) {
            CHECK( actual[i] == expected[i] );
        }
    };
    compare();
    other.faction = mfaction_str_id( "human" );
    compare();
    tracker.remove( other );
    compare();
    tracker.invalidate_reachability_cache();
    compare();
    tracker.clear();
}
