// Legacy global-world (`::g`) adapter shims for LF-ONLY and TEST-ONLY free
// functions split out of world/map/env/sounds/turn modules (WP6.3c Stage 2B Shard 2).

#include <array>
#include <bitset>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/display.h"
#include "domains/systems/safemode_ui.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/combat/explosion.h"
#include "domains/map/finite_water.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "item.h"
#include "domains/map/lightmap.h"
#include "domains/map/map_helpers.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_debug.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/ret_val.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/combat/vfx_emit.h"
#include "domains/worldgen/weather_type.h"

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<std::string, nc_color> display::safe_mode_text_color( const bool classic_mode )
{
    return display::safe_mode_text_color( g->runtime(), classic_mode );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string display::colorized_compass_text( const cardinal_direction dir, const int width )
{
    return display::colorized_compass_text( g->runtime(), dir, width );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string display::colorized_compass_legend_text( const int width, const int max_height,
        int &height )
{
    return display::colorized_compass_legend_text( g->runtime(), width, max_height, height );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string display::overmap_position_text( const tripoint_abs_omt &loc,
        std::optional<double> actual_altitude )
{
    return display::overmap_position_text( g != nullptr ? &g->runtime() : nullptr, loc,
                                           actual_altitude );
}

namespace turn_handler
{
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool cleanup_at_end()
{
    return g != nullptr ? cleanup_at_end_for_runtime( g->runtime() ) : true;
}
} // namespace turn_handler

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void ccb::domains::maps::get_connect_values( const tripoint_bub_ms &p, int &subtile, int &rotation,
        const std::bitset<NUM_TERCONN> &connect_group,
        const std::bitset<NUM_TERCONN> &rotate_to_group,
        const std::map<tripoint_bub_ms, ter_id> &ter_override )
{
    ccb::domains::maps::get_connect_values(
        g->runtime().current_map(), p, subtile, rotation, connect_group, rotate_to_group, ter_override );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void ccb::domains::maps::get_furn_connect_values( const tripoint_bub_ms &p, int &subtile,
        int &rotation,
        const std::bitset<NUM_TERCONN> &connect_group,
        const std::bitset<NUM_TERCONN> &rotate_to_group,
        const std::map<tripoint_bub_ms, furn_id> &furn_override )
{
    ccb::domains::maps::get_furn_connect_values(
        g->runtime().current_map(), p, subtile, rotation, connect_group, rotate_to_group, furn_override );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void ccb::domains::maps::get_terrain_orientation( const tripoint_bub_ms &p, int &rota,
        int &subtile,
        const std::map<tripoint_bub_ms, ter_id> &ter_override,
        const std::array<bool, 5> &invisible,
        const std::bitset<NUM_TERCONN> &rotate_group )
{
    ccb::domains::maps::get_terrain_orientation(
        g->runtime().current_map(), p, rota, subtile, ter_override, invisible, rotate_group );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void ccb::domains::maps::get_tile_values_with_ter(
    const tripoint_bub_ms &p, const int t, const std::array<int, 4> &tn, int &subtile,
    int &rotation,
    const std::bitset<NUM_TERCONN> &rotate_to_group )
{
    ccb::domains::maps::get_tile_values_with_ter(
        g->runtime().current_map(), p, t, tn, subtile, rotation, rotate_to_group );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
ccb::domains::maps::apparent_light_info ccb::domains::maps::apparent_light_helper(
    const level_cache &map_cache, const tripoint_bub_ms &p, const bool include_wall_surfaces )
{
    if( g == nullptr ) {
        return { true, true, 0.0f };
    }
    return ccb::domains::maps::apparent_light_helper(
               g->runtime().current_map(), map_cache, p, include_wall_surfaces );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/lua_platform_test_20_camp_upgrade.cpp
bool platform_transaction_safe(
    const update_mapgen_id &id, const tripoint_abs_omt &omt_pos,
    platform_mapgen_transaction_footprint &footprint, std::string &error )
{
    return platform_transaction_safe(
               g != nullptr ? &g->runtime() : nullptr, id, omt_pos, footprint, error );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/lua_platform_test_20_camp_upgrade.cpp
ret_val<void> run_mapgen_update_func_transactional(
    const update_mapgen_id &id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, mission *miss, const bool cancel_on_collision,
    const bool mirror_horizontal, const bool mirror_vertical, const int rotation,
    const std::optional<oter_id> &expected_terrain,
    const std::optional<oter_id> &terrain_publication,
    platform_mapgen_transaction_report *report )
{
    return run_mapgen_update_func_transactional(
               g != nullptr ? &g->runtime() : nullptr, id, omt_pos, args, miss,
               cancel_on_collision, mirror_horizontal, mirror_vertical, rotation, expected_terrain,
               terrain_publication, report );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/
ret_val<void> run_mapgen_update_func(
    const update_mapgen_id &id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, mission *miss, bool cancel_on_collision, bool mirror_horizontal,
    bool mirror_vertical, int rotation )
{
    return run_mapgen_update_func(
               g != nullptr ? &g->runtime() : nullptr, id, omt_pos, args, miss,
               cancel_on_collision, mirror_horizontal, mirror_vertical, rotation );
}

namespace explosion_handler
{

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/mp_inventory_activity_test.cpp
void shockwave( const tripoint_bub_ms &p, int radius, int force, int stun, int dam_mult,
                const Creature *immune )
{
    if( g != nullptr ) {
        shockwave( g->runtime(), p, radius, force, stun, dam_mult, immune );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/{vehicle_turrets,staff_sling,explosion_balance}_test.cpp
void process_explosions()
{
    if( g != nullptr ) {
        process_explosions( g->runtime() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): src/legacy_frontends/debug_menu.cpp:3356
void play_vfx( const vfx_emit &e )
{
    if( g != nullptr ) {
        play_vfx( e, g->runtime().current_map() );
    }
}

} // namespace explosion_handler

namespace finite_water
{

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/
water_source_kind check_connection( const tripoint_abs_ms &p, bool connect_target )
{
    return check_connection( g->runtime().current_map(), p, connect_target );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/
item finite_liquid_from( const tripoint_abs_ms &p,
                         std::vector<tripoint_abs_ms> *body_tiles )
{
    return finite_liquid_from( g->runtime().current_map(), p, body_tiles );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/
int withdraw_finite_liquid( const tripoint_abs_ms &p, int amount,
                            bool *source_has_liquid,
                            const std::vector<tripoint_abs_ms> *body_tiles )
{
    return withdraw_finite_liquid( g->runtime().current_map(), p, amount,
                                   source_has_liquid, body_tiles );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/
void fill_channel_at( const tripoint_abs_ms &p )
{
    fill_channel_at( g->runtime().current_map(), p );
}

} // namespace finite_water

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/ (+ safemode_data.cpp LF-ONLY fallback)
cata_path PATH_INFO::player_base_save_path()
{
    return PATH_INFO::player_base_save_path( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/ + legacy_frontends/menus/game_ui_tile_info.cpp
cata_path PATH_INFO::world_base_save_path()
{
    return PATH_INFO::world_base_save_path( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/map_memory_test.cpp
cata_path PATH_INFO::current_dimension_player_save_path()
{
    return PATH_INFO::current_dimension_player_save_path( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_vehicles()
{
    clear_vehicles( g != nullptr ? &g->runtime().current_map() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_radiation()
{
    if( g != nullptr ) {
        clear_radiation( g->runtime().current_map() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void wipe_map_terrain()
{
    wipe_map_terrain( g != nullptr ? &g->runtime().current_map() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_creatures()
{
    if( g != nullptr ) {
        clear_creatures( g->runtime() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_npcs()
{
    if( g != nullptr ) {
        clear_npcs( g->runtime() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_items( const int zlevel )
{
    if( g != nullptr ) {
        clear_items( g->runtime().current_map(), zlevel );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_zones()
{
    if( g != nullptr ) {
        clear_zones( g->runtime() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_map( int zmin, int zmax )
{
    clear_map_with_vision( zmin, zmax, true );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_map_without_vision( int zmin, int zmax )
{
    clear_map_with_vision( zmin, zmax, false );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_map_with_vision( int zmin, int zmax, bool with_vision )
{
    if( g != nullptr ) {
        clear_map_with_vision( g->runtime(), zmin, zmax, with_vision );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_map_and_put_player_underground()
{
    if( g != nullptr ) {
        clear_map_and_put_player_underground( g->runtime() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void clear_overmaps()
{
    if( g != nullptr ) {
        clear_overmaps( g->runtime() );
    }
}

namespace north_america
{

// STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/overmap_ui.cpp, tests/north_america_test.cpp
bool active()
{
    return active( g != nullptr ? &g->runtime() : nullptr );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
mtype_id regional_monster( const mtype_id &type, point_abs_ms position )
{
    return regional_monster( g != nullptr ? &g->runtime() : nullptr, type, position );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool offer_starting_city()
{
    return offer_starting_city( g != nullptr ? &g->runtime() : nullptr );
}

} // namespace north_america

namespace overmap_ui
{

// STEP3-LEGACY-WRAPPER (LF-ONLY)
weather_type_id get_weather_at_point( const tripoint_abs_omt &pos )
{
    // Weather calculation is a bit expensive, so it's cached here.
    static std::map<tripoint_abs_omt, weather_type_id> weather_cache;
    static time_point last_weather_display = calendar::before_time_starts;
    ccb::sim::WorldRuntime *const rt = g != nullptr ? &g->runtime() : nullptr;
    const time_point now = calendar::now( rt );
    if( last_weather_display != now ) {
        last_weather_display = now;
        weather_cache.clear();
    }
    auto iter = weather_cache.find( pos );
    if( iter == weather_cache.end() ) {
        if( rt == nullptr || rt->overmaps() == nullptr ) {
            return WEATHER_NULL;
        }
        iter = weather_cache.insert( std::make_pair( pos,
                                     get_weather_at_point( rt, pos ) ) ).first;
    }
    return iter->second;
}

} // namespace overmap_ui

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<std::string, nc_color> oter_symbol_and_color( const tripoint_abs_omt &omp,
        oter_display_args &args, const oter_display_options &opts, oter_display_lru *lru )
{
    return oter_symbol_and_color( g->runtime(), omp, args, opts, lru );
}

namespace om_debug
{

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void print_noise_maps( const tripoint_abs_omt &curs )
{
    if( g == nullptr || g->runtime().overmaps() == nullptr ) {
        return;
    }
    constexpr int WIDTH = 900;
    point_rel_omt offset( WIDTH / 2, WIDTH / 2 );
    const region_settings &settings = g->runtime().overmaps()->get_settings( curs );
    const unsigned int seed = g->get_seed();
    om_noise::om_noise_layer_forest forest( curs.xy() - offset, seed );
    om_noise::om_noise_layer_floodplain floodplain( curs.xy() - offset, seed );
    om_noise::om_noise_layer_lake lake( curs.xy() - offset, seed );
    om_noise::om_noise_layer_ocean ocean( curs.xy() - offset, seed );
    std::vector<std::pair<om_noise::om_noise_layer *, std::string>> layers{
        {&forest, _( "Forest" ) },
        {&floodplain, _( "Floodplain" ) },
        {&lake, _( "Lake" ) },
        {&ocean, _( "Ocean" ) }
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Which noise map?  (Centered at the cursor)" );
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( layers.size() );
    for( size_t i = 0; i < layers.size(); ++i ) {
        menu_opts.push_back( { static_cast<int>( i ), std::to_string( i ), layers[i].second, true, -1 } );
    }
    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "overmap_debug::print_noise_maps", cfg, menu_opts );

    if( ret < 0 || ret >= static_cast<int>( layers.size() ) ) {
        return;
    }

    float threshold = 0.f;
    bool invert = false;
    if( ret == 0 && settings.overmap_forest ) {
        threshold = settings.overmap_forest->obj().noise_threshold_forest;
    } else if( ret == 1 && settings.place_swamps ) {
        threshold = settings.overmap_forest->obj().noise_threshold_swamp_isolated;
    } else if( ret == 2 && settings.overmap_lake ) {
        if( settings.overmap_lake->obj().invert_lakes ) {
            invert = true;
        }
        threshold = settings.overmap_lake->obj().noise_threshold_lake;
    } else if( ret == 3 && settings.overmap_ocean ) {
        threshold = settings.overmap_ocean->obj().noise_threshold_ocean;
    }

    std::string raw_name = layers[ret].second + "-noise.pgm";
    std::string interp_name = layers[ret].second + "-interp.pgm";

    export_raw_noise( raw_name, *layers[ret].first, 900, 900 );
    export_interpreted_noise( interp_name, *layers[ret].first, 900, 900, threshold, invert );
    ccb::sim::prompts::notify_gameplay_popup(
        "overmap_debug::print_noise_maps_done",
        string_format( _( "Exported noise to %s (raw) and %s." ), raw_name, interp_name ) );
}

} // namespace om_debug

// STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/debug_menu.cpp:3281, tests/map_storage_test.cpp:286
void sounds::sound( const tripoint_bub_ms &p, int vol, sound_t category,
                    const std::string &description,
                    bool ambient, const std::string &id, const std::string &variant )
{
    sounds::sound( g != nullptr ? &g->runtime() : nullptr, p, vol, category, description, ambient,
                   id, variant );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void sounds::process_sounds()
{
    if( g != nullptr ) {
        process_sounds( g->runtime() );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<std::vector<tripoint_bub_ms>, std::vector<tripoint_bub_ms>> sounds::get_monster_sounds()
{
    if( g == nullptr ) {
        return {};
    }
    return get_monster_sounds( g->runtime() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/melee_sound_queue_test.cpp
void sfx::generate_melee_sound( const item &weapon, const tripoint_bub_ms &source,
                                const tripoint_bub_ms &target, bool hit, bool targ_mon,
                                std::string_view material )
{
    generate_melee_sound( g != nullptr ? &g->runtime() : nullptr, weapon, source, target, hit,
                          targ_mon, material );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/, tests/
void sfx::play_variant_sound( std::string_view id, std::string_view variant, int volume )
{
    play_variant_sound( g != nullptr ? &g->runtime() : nullptr, id, variant, volume );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
int sfx::get_heard_volume( const tripoint_bub_ms &source )
{
    return get_heard_volume( g != nullptr ? &g->runtime() : nullptr, source );
}

namespace north_america
{
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::vector<road_cell> road_network( point_abs_omt origin, int width, int height,
                                     bool include_local_streets )
{
    return road_network( g != nullptr ? &g->runtime() : nullptr, origin, width, height,
                         include_local_streets );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::vector<unsigned> chart_roads( point_abs_omt origin, int width, int height, int stride )
{
    return chart_roads( g != nullptr ? &g->runtime() : nullptr, origin, width, height, stride );
}
} // namespace north_america

// STEP3-LEGACY-WRAPPER (LF-ONLY): main_menu, action_dispatch/toggles, surroundings_menu
safemode &get_safemode()
{
    if( g != nullptr ) {
        return get_safemode( g->runtime() );
    }
    static safemode menu_fallback;
    return menu_fallback;
}
