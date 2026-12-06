#include <array>
#include <memory>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/player_session_state.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_scale_constants.h"
#include "mapgen_helpers.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"

static const string_id<npc_template> npc_template_test_npc_trader( "test_npc_trader" );
static const string_id<npc_template> npc_template_thug( "thug" );
static const update_mapgen_id update_mapgen_test_update_place_npc( "test_update_place_npc" );
static const update_mapgen_id
update_mapgen_test_update_place_npc_thug( "test_update_place_npc_thug" );
static const update_mapgen_id update_mapgen_test_update_remove_npc( "test_update_remove_npc" );

namespace
{

void check_creature( tripoint_bub_ms const &loc, string_id<npc_template> const &id, bool state )
{
    Creature *critter = get_creature_tracker().creature_at( loc, true );
    if( state ) {
        REQUIRE( critter != nullptr );
        REQUIRE( critter->as_npc()->idz == id );
    } else {
        REQUIRE( critter == nullptr );
    }
}

void place_npc_and_check( map &m, tripoint_bub_ms const &loc, update_mapgen_id const &id,
                          string_id<npc_template> const &nid )
{
    check_creature( loc, nid, false );
    tripoint_abs_omt const omt = project_to<coords::omt>( m.get_abs( loc ) );
    manual_mapgen( omt, manual_update_mapgen, id );
    check_creature( loc, nid, true );
    g->mon_info_update();
}

void remove_npc_and_check( map &m, tripoint_bub_ms const &loc, update_mapgen_id const &id,
                           string_id<npc_template> const &nid )
{
    check_creature( loc, nid, true );
    tripoint_abs_omt const omt = project_to<coords::omt>( m.get_abs( loc ) );
    manual_mapgen( omt, manual_update_mapgen, id );
    check_creature( loc, nid, false );

    for( const auto &visible_npcs :
         ccb::domains::character::get_mon_visible( get_avatar() ).unique_types ) {
        for( const safe_reference<Creature> &entry : visible_npcs ) {
            REQUIRE( entry );
            const npc *visible = entry->as_npc();
            REQUIRE( visible );
            CHECK_FALSE( visible->is_dead() );
        }
    }
}

} // namespace

TEST_CASE( "mapgen_remove_npcs" )
{
    GIVEN( "in bounds of main map" ) {
        map &here = get_map();
        clear_map_without_vision();
        clear_avatar();
        tripoint_bub_ms const start_loc( HALF_MAPSIZE_X + SEEX - 2, HALF_MAPSIZE_Y + SEEY - 1, 0 );
        get_avatar().setpos( here, start_loc );
        clear_npcs();
        set_time( calendar::turn_zero + 12_hours );

        tripoint_abs_omt const omt = project_to<coords::omt>( get_avatar().pos_abs() );
        tripoint_abs_omt const omt2 = omt + tripoint::east;
        tripoint_bub_ms const loc = here.get_bub( project_to<coords::ms>( omt ) );
        tripoint_bub_ms const loc2 = here.get_bub( project_to<coords::ms>( omt2 ) );
        tripoint_bub_ms const loc3 = loc2 + tripoint::east;
        REQUIRE( get_map().inbounds( loc ) );
        place_npc_and_check( here, loc, update_mapgen_test_update_place_npc,
                             npc_template_test_npc_trader );
        REQUIRE( overmap_buffer.get_npcs_near_omt( omt, 0 ).size() == 1 );
        place_npc_and_check( here, loc2, update_mapgen_test_update_place_npc,
                             npc_template_test_npc_trader );
        REQUIRE( overmap_buffer.get_npcs_near_omt( omt2, 0 ).size() == 1 );
        REQUIRE( get_avatar().sees( here, loc, true ) );

        WHEN( "removing NPC" ) {
            remove_npc_and_check( here, loc, update_mapgen_test_update_remove_npc,
                                  npc_template_test_npc_trader );
            THEN( "NPC of same class on different submap not affected" ) {
                REQUIRE( overmap_buffer.get_npcs_near_omt( omt, 0 ).empty() );
                REQUIRE( overmap_buffer.get_npcs_near_omt( omt2, 0 ).size() == 1 );
            }

            THEN( "NPC of different class on same submap not affected" ) {
                place_npc_and_check( here, loc3, update_mapgen_test_update_place_npc_thug,
                                     npc_template_thug );
                REQUIRE( overmap_buffer.get_npcs_near_omt( omt2, 0 ).size() == 2 );
                remove_npc_and_check( here, loc2, update_mapgen_test_update_remove_npc,
                                      npc_template_test_npc_trader );
                REQUIRE( overmap_buffer.get_npcs_near_omt( omt2, 0 ).size() == 1 );
                check_creature( loc3, npc_template_thug, true );
            }
        }
    }
}
