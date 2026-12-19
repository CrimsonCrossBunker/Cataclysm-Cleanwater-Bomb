#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/get_version.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/magic.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/overmapbuffer_types_state.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "sim/world/world_runtime.h"

class scenario;
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_runtime.h"
#endif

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
    ccb::domains::game::place_player_overmap( wr, tripoint_abs_omt( island_omt.xy() + point( 100, 100 ),
            0 ),
            true, true );
    restore_alive_avatar( u );

    spell warp_home( spell_id( "warp_home_real" ) );
    warp_home.cast_all_effects( u, u.pos_bub() );
    CHECK( g->get_dimension_prefix() == dimension_id( "default" ) );
    CHECK( u.pos_abs() == origin );
    CHECK( get_map().ter( u.pos_bub() ) != ter_id( "t_open_air" ) );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
// Run with --mods=skyisland,test_data to guard against NPC spawns resetting Sky Island globals.
TEST_CASE( "npc_randomize_skips_scenario_start_handler", "[.][dimension][skyisland][npc]" )
{
    if( !sky_island_mod_active() ) {
        return;
    }
    auto &wr = g->runtime();
    global_variables *const gvars = wr.global_vars();
    REQUIRE( gvars != nullptr );
    const restore_on_out_of_scope restore_time( calendar::turn );
    const scenario *const orig_scen = get_scenario();
    const global_variables::impl_t orig_globals = gvars->get_global_values();
    const on_out_of_scope cleanup( [&]() {
        gvars->set_global_values( orig_globals );
        set_scenario( orig_scen );
        clear_npcs();
        clear_avatar();
    } );

    clear_map_without_vision();
    clear_npcs();
    clear_avatar();
    avatar &u = get_avatar();
    restore_alive_avatar( u );
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ), false );

    const string_id<scenario> warper( "scenario_warper" );
    REQUIRE( warper.is_valid() );
    set_scenario( &warper.obj() );
    cata::lua_platform::runtime_world_ready( true );

    const tripoint_abs_ms origin = u.pos_abs();
    gvars->set_global_value( "OM_HQ_origin", origin );
    gvars->set_global_value( "raidstotal", 7.0 );
    gvars->set_global_value( "missionswon", 4.0 );

    npc &bandit = spawn_npc( point_bub_ms( 50, 50 ), "bandit" );
    REQUIRE( bandit.pos_abs() != origin );
    bandit.randomize( npc_class_id( "NC_SCAVENGER" ) );

    calendar::turn += 2_turns;
    cata::lua_platform::runtime_process_tasks();
    CHECK( gvars->get_global_value( "OM_HQ_origin" ).tripoint() == origin );
    CHECK( gvars->get_global_value( "raidstotal" ).dbl() == 7.0 );
    CHECK( gvars->get_global_value( "missionswon" ).dbl() == 4.0 );

    // Also verify Lua-side defense-in-depth if an older save invokes or runs a queued task on an NPC.
    cata::lua_platform::invoke_character_start_handler(
        "scenario", "scenario_warper", "skyisland", "sky_island_start", bandit );
    cata::lua_platform::invoke_character_start_handler(
        "scenario", "scenario_warper", "skyisland", "sky_island_start_due", bandit );
    calendar::turn += 2_turns;
    cata::lua_platform::runtime_process_tasks();
    CHECK( gvars->get_global_value( "OM_HQ_origin" ).tripoint() == origin );
    CHECK( gvars->get_global_value( "raidstotal" ).dbl() == 7.0 );
    CHECK( gvars->get_global_value( "missionswon" ).dbl() == 4.0 );

    // Avatar scenario start must still initialize Sky Island globals.
    const tripoint_bub_ms moved_bub( 62, 62, 0 );
    u.setpos( get_map(), moved_bub, false );
    ccb::domains::character::init_new_character( u );
    calendar::turn += 2_turns;
    cata::lua_platform::runtime_process_tasks();
    CHECK( gvars->get_global_value( "OM_HQ_origin" ).tripoint() == u.pos_abs() );
    CHECK( gvars->get_global_value( "raidstotal" ).dbl() == 0.0 );
}
#endif
