#include "cata_catch.h"

#include <vector>

#include "activities/activity_actor.h"
#include "activities/p2_shatter_frozen.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/creatures/monster.h"
#include "domains/game/sim_world.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_transport.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "domains/creatures/monster_weather_dormancy.h"

static const activity_id ACT_HARVEST( "ACT_HARVEST" );

static const furn_str_id furn_f_cattails( "f_cattails" );

static const itype_id itype_cattail_stalk( "cattail_stalk" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_pickaxe( "pickaxe" );
static const itype_id itype_sheet_cotton( "sheet_cotton" );

static const mtype_id mon_zombie( "mon_zombie" );

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

TEST_CASE( "walking_queues_cattail_harvest_even_if_the_step_spends_the_last_move",
           "[plant][harvest][auto_forage]" )
{
    clear_avatar();
    clear_map_without_vision();
    const override_option auto_features( "AUTO_FEATURES", "true" );
    const override_option auto_foraging( "AUTO_FORAGING", "all" );
    const restore_on_out_of_scope restore_mostseen( g->sim_world().mostseen );
    const restore_on_out_of_scope restore_time( calendar::turn );
    g->sim_world().mostseen = 0;
    calendar::turn = calendar::turn_zero + calendar::season_length() / 2;
    REQUIRE( season_of_year( calendar::turn ) == SPRING );

    map &here = get_map();
    avatar &who = get_avatar();
    const tripoint_bub_ms start( 60, 60, 0 );
    const tripoint_bub_ms destination = start + tripoint::east;
    const tripoint_bub_ms water = destination + tripoint::east;
    who.setpos( here, start, false );
    here.ter_set( start, ter_t_dirt );
    here.ter_set( destination, ter_t_dirt );
    here.ter_set( water, ter_t_water_sh );
    here.furn_set( water, furn_f_cattails );
    const int moves = GENERATE( 1, 1000 );
    who.set_moves( moves );

    REQUIRE( g->walk_move( destination ) );
    CHECK( who.pos_bub() == destination );
    CHECK( ( who.get_moves() <= 0 ) == ( moves == 1 ) );
    REQUIRE( who.mind().activity.id() == ACT_HARVEST );
    CHECK( who.mind().activity.placement == here.get_abs( water ) );
    CHECK( who.mind().activity.moves_left > 0 );
    CHECK( here.furn( water ) == furn_f_cattails );

    REQUIRE( process_activity_bounded( who, 20, 40 ) );
    CHECK_FALSE( here.has_furn( water ) );
    bool found_stalk = who.has_amount( itype_cattail_stalk, 1 );
    for( const item &product : here.i_at( destination ) ) {
        found_stalk = found_stalk || product.typeId() == itype_cattail_stalk;
    }
    CHECK( found_stalk );
}

TEST_CASE( "shatter_frozen_tool_selection_and_estimated_moves",
           "[monster][weather][activity][shatter_frozen]" )
{
    clear_avatar();
    avatar &who = get_avatar();
    CHECK_FALSE( shatter_frozen_activity_actor::has_tool( who ) );

    item rag( itype_sheet_cotton );
    REQUIRE( who.wield( rag ) );
    CHECK_FALSE( shatter_frozen_activity_actor::has_tool( who ) );

    who.remove_weapon();
    item hammer( itype_hammer );
    REQUIRE( who.wield( hammer ) );
    REQUIRE( shatter_frozen_activity_actor::has_tool( who ) );

    monster z( mon_zombie );
    z.bind_world( &g->runtime() );
    ccb::domains::creatures::init_frozen_temperature( z,  -16.0 );
    const int deep_moves = shatter_frozen_activity_actor::estimated_moves( who, z );
    CHECK( deep_moves > 0 );

    monster shallow_z( mon_zombie );
    shallow_z.bind_world( &g->runtime() );
    ccb::domains::creatures::init_frozen_temperature( shallow_z,  -10.0 );
    const int shallow_moves = shatter_frozen_activity_actor::estimated_moves( who, shallow_z );
    CHECK( shallow_moves >= deep_moves );

    who.remove_weapon();
    item pickaxe( itype_pickaxe );
    REQUIRE( who.wield( pickaxe ) );
    CHECK( shatter_frozen_activity_actor::has_tool( who ) );
    CHECK( shatter_frozen_activity_actor::estimated_moves( who, z ) > 0 );
}

TEST_CASE( "wide_highway_at_matches_mapped_corridor_footprint", "[north_america][worldgen]" )
{
    const point_abs_omt crossing( -9361, 7361 );
    const std::vector<unsigned char> footprint =
        north_america::wide_highway_footprint( &g->runtime(), crossing, 1, 1, true, true );
    REQUIRE( footprint.size() == 1 );
    CHECK( footprint.front() != 0 );
    CHECK( north_america::wide_highway_at( &g->runtime(), crossing, true, true ) ==
           ( footprint.front() != 0 ) );

    const point_abs_omt nunavut( -25769, -154568 );
    const std::vector<unsigned char> remote =
        north_america::wide_highway_footprint( &g->runtime(), nunavut, 1, 1, true, true );
    REQUIRE( remote.size() == 1 );
    CHECK( remote.front() == 0 );
    CHECK_FALSE( north_america::wide_highway_at( &g->runtime(), nunavut, true, true ) );
}
