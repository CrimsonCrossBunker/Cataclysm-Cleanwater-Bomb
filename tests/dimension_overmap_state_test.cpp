#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/get_version.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/magic.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "sim/world/world_runtime.h"

namespace
{

bool sky_island_mod_active()
{
    if( world_generator == nullptr || world_generator->current_world == nullptr ) {
        return false;
    }
    const auto &mods = world_generator->current_world->active_mod_order;
    return std::any_of( mods.begin(), mods.end(), []( const mod_id & active ) {
        return active.str() == "skyisland";
    } );
}

void restore_alive_avatar( avatar &u )
{
    u.set_all_parts_hp_to_max();
    u.set_part_hp_cur( bodypart_id( "head" ), 0 );
    u.set_part_hp_cur( bodypart_id( "head" ), u.get_part_hp_max( bodypart_id( "head" ) ) );
}

} // namespace

// Hidden: exercises the real save/load path in the disposable test world.
TEST_CASE( "dimension_travel_keeps_loaded_unique_special_state", "[.][dimension][upstream_ports]" )
{
    clear_map_without_vision();
    clear_avatar();
    get_avatar().setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    const dimension_id destination = g->get_dimension_prefix();
    const overmap_special_id marker( "test_dimension_marker" );
    overmap_buffer.global_state.placed_unique_specials.insert( marker );
    overmap_buffer.global_state.unique_special_count[marker] = 13;
    // Re-enter the already generated dimension: this uses the same save/clear/load
    // path as A -> B without depending on random generation of another world.
    REQUIRE( g->travel_to_dimension( destination, {}, {}, std::nullopt ) );
    CHECK( overmap_buffer.contains_unique_special( marker ) );
    CHECK( overmap_buffer.get_unique_special_count( marker ) == 13 );
    // A second reload also checks that the restored state is saved again.
    REQUIRE( g->travel_to_dimension( destination, {}, {}, std::nullopt ) );
    CHECK( overmap_buffer.contains_unique_special( marker ) );
    CHECK( overmap_buffer.get_unique_special_count( marker ) == 13 );
    overmap_buffer.global_state.placed_unique_specials.erase( marker );
    overmap_buffer.global_state.unique_special_count.erase( marker );
}

// Run with --mods=skyisland,test_data to exercise Sky Island worldgen and return hooks.
TEST_CASE( "sky_island_load_memory_and_north_america_guard", "[.][dimension][skyisland]" )
{
    if( !sky_island_mod_active() ) {
        return;
    }
    auto &wr = g->runtime();
    const bool orig_na_world = g->sim_world().north_america_world;
    const std::string orig_world_gen = get_options().get_option( "WORLD_MAP_GENERATION" ).getValue();
    const std::string orig_default_region = get_options().get_option( "DEFAULT_REGION" ).getValue();
    const on_out_of_scope restore_opts( [&]() {
        g->sim_world().north_america_world = orig_na_world;
        get_options().get_option( "WORLD_MAP_GENERATION" ).setValue( orig_world_gen );
        get_options().get_option( "DEFAULT_REGION" ).setValue( orig_default_region );
    } );

    CHECK( orig_default_region == "default_skyisland" );
    get_options().get_option( "WORLD_MAP_GENERATION" ).setValue( "north_america" );
    CHECK_FALSE( north_america::available() );

    // Also cover older Sky Island saves where north_america_world was already enabled.
    g->sim_world().north_america_world = true;
    clear_avatar();
    avatar &u = get_avatar();
    restore_alive_avatar( u );
    const tripoint_abs_omt island_omt = overmap_buffer.find_closest(
        tripoint_abs_omt( 0, 0, 7 ), "sky_island_core", 200, false, ot_match_type::type );
    REQUIRE_FALSE( island_omt.is_invalid() );

    // Generating a distant overmap in default_skyisland must not request missing lake/ocean settings.
    const point_abs_om far_om = project_to<coords::om>( island_omt.xy() ) + point( 2, 2 );
    overmap_buffer.get( far_om );

    ccb::domains::game::place_player_overmap( wr, island_omt, true, true );
    const tripoint_abs_ms island_tile_abs = project_to<coords::ms>( island_omt ) + point( 12, 18 );
    map &here = get_map();
    u.setpos( here, here.get_bub( island_tile_abs ), false );
    here.shift( ( project_to<coords::sm>( island_tile_abs ) - point( HALF_MAPSIZE, HALF_MAPSIZE ) -
                  here.get_abs_sub() ).xy() );
    u.setpos( here, here.get_bub( island_tile_abs ), false );
    restore_alive_avatar( u );

    wr.global_vars()->set_global_value( "OM_HQ_origin", u.pos_abs() );
    wr.global_vars()->set_global_value( "OM_HQ_origin_npc", u.pos_abs() );
    wr.global_vars()->set_global_value( "sky_island_target_region_settings",
                                        std::string( "dimension_sky_island_region" ) );
    wr.global_vars()->set_global_value( "versionupdate", 1.0 );
    wr.global_vars()->remove_global_value( "OM_island_center" );

    REQUIRE( wr.events() != nullptr );
    wr.events()->send<event_type::game_load>( getVersionString() );
    CHECK( wr.global_vars()->maybe_get_global_value( "OM_island_center" ) != nullptr );

    const tripoint_abs_ms origin = u.pos_abs();
    REQUIRE( g->travel_to_dimension( dimension_id( "dimension_sky_island_region" ), {}, {},
                                     std::nullopt ) );
    ccb::domains::game::place_player_overmap( wr, tripoint_abs_omt( island_omt.xy() + point( 100, 100 ), 0 ),
            true, true );
    restore_alive_avatar( u );

    spell warp_home( spell_id( "warp_home_real" ) );
    warp_home.cast_all_effects( u, u.pos_bub() );
    CHECK( g->get_dimension_prefix() == dimension_id( "default" ) );
    CHECK( u.pos_abs() == origin );
    CHECK( get_map().ter( u.pos_bub() ) != ter_id( "t_open_air" ) );
}
