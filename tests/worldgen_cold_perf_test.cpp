#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "cata_catch.h"
#include "domains/camp/basecamp.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/sim_world_bootstrap.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/map/tinymap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/worldgen/overmap_structures.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "sim/world/world_runtime.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "domains/systems/path_info.h"
    #include "lua_platform_test_support.h"
    #include "scripting/lua_platform/lua_platform_loader.h"
    #include "scripting/lua_platform/lua_platform_runtime.h"
#endif

namespace
{

struct isolated_na_world {
    std::unique_ptr<WORLD> world_meta;
    std::unique_ptr<worldfactory> factory;
    std::unique_ptr<ccb::sim::WorldRuntime> runtime;

    isolated_na_world( const std::string &name, std::uint64_t seed ) {
        world_meta = std::make_unique<WORLD>();
        world_meta->world_name = name;
        world_meta->WORLD_OPTIONS = get_options().get_world_defaults();
        std::error_code ec;
        std::filesystem::remove_all( world_meta->folder_path().get_unrelative_path(), ec );
        assure_dir_exist( world_meta->folder_path() );

        factory = std::make_unique<worldfactory>();
        factory->current_world = world_meta.get();

        ccb::domains::game::BootstrapWorldConfig cfg;
        cfg.worlds = factory.get();
        cfg.opts = &get_options();
        cfg.bind_global_singletons = false;
        cfg.seed = seed;
        runtime = ccb::domains::game::bootstrap_world_runtime( std::move( cfg ) );

        ccb::domains::game::set_seed( *runtime, static_cast<unsigned int>( seed ) );
        ccb::internal::game_split::sim_world_ref( *runtime ).north_america_world = true;
        runtime->seed_rng( static_cast<unsigned int>( seed ) );
        calendar::set_start_of_cataclysm( *runtime, calendar::turn_zero );
        calendar::set_start_of_game( *runtime, calendar::turn_zero );
    }

    ~isolated_na_world() {
        north_america::drain_overmap_prefetch( runtime.get() );
        const cata_path dir = world_meta->folder_path();
        runtime.reset();
        factory.reset();
        world_meta.reset();
        std::error_code ec;
        std::filesystem::remove_all( dir.get_unrelative_path(), ec );
    }
};

std::string strip_ephemeral_camp_ids( const std::string &text )
{
    std::string out = text;
    for( const char *key : {
             "\"platform_id\":", "\"camp_id\":", "\"expansion_id\":"
         } ) {
        const std::size_t klen = std::strlen( key );
        std::size_t pos = 0;
        while( ( pos = out.find( key, pos ) ) != std::string::npos ) {
            pos += klen;
            while( pos < out.size() && out[pos] == ' ' ) {
                ++pos;
            }
            std::size_t end = pos;
            while( end < out.size() && out[end] >= '0' && out[end] <= '9' ) {
                ++end;
            }
            if( end > pos ) {
                out.replace( pos, end - pos, "0" );
                pos += 1;
            }
        }
    }
    return out;
}

} // namespace

TEST_CASE( "north_america_cached_queries_match_reference_paths",
           "[worldgen][north_america][perf]" )
{
    isolated_na_world env( "pkg2_cache_equiv_tmp", 1337ULL );
    const ccb::sim::WorldRuntime *const wr = env.runtime.get();

    SECTION( "grounded controlled highway rect matches per-tile queries" ) {
        const point_abs_omt origin( -28810, -6460 );
        constexpr int w = 24;
        constexpr int h = 24;
        std::vector<unsigned char> rect;
        north_america::transport_detail::fill_grounded_controlled_highway_rect(
            wr, origin, w, h, rect );
        REQUIRE( rect.size() == static_cast<std::size_t>( w ) * h );
        for( int y = 0; y < h; ++y ) {
            for( int x = 0; x < w; ++x ) {
                const bool per_tile =
                    north_america::transport_detail::grounded_controlled_highway_at(
                        wr, origin + point( x, y ) );
                CHECK( ( rect[y * w + x] != 0 ) == per_tile );
            }
        }
    }

    SECTION( "wide and controlled highway footprints match per-tile queries" ) {
        const point_abs_omt origin( -12, -12 );
        constexpr int w = 24;
        constexpr int h = 24;
        const std::vector<unsigned char> fp =
            north_america::wide_highway_footprint( wr, origin, w, h, true, true );
        const std::vector<unsigned char> ctrl =
            north_america::controlled_highway_footprint( wr, origin, w, h, true );
        REQUIRE( fp.size() == static_cast<std::size_t>( w ) * h );
        REQUIRE( ctrl.size() == static_cast<std::size_t>( w ) * h );
        for( int y = 0; y < h; ++y ) {
            for( int x = 0; x < w; ++x ) {
                const point_abs_omt tile = origin + point( x, y );
                const unsigned char tile_fp =
                    north_america::transport_detail::highway_footprint_at(
                        wr, tile, true, true, false );
                CHECK( fp[y * w + x] == tile_fp );
                CHECK( ( ctrl[y * w + x] != 0 ) ==
                       north_america::controlled_highway_at( wr, tile, true ) );
                CHECK( north_america::dry_road_site( wr, tile ) ==
                       north_america::dry_road_site( wr, tile ) );
            }
        }
    }

    SECTION( "cached terrain rect and batched corner grades match reference" ) {
        const point_abs_omt coast_origin( 1120, 50 );
        constexpr int cw = 32;
        constexpr int ch = 32;
        const auto cached = north_america::cached_terrain_rect( wr, coast_origin, cw, ch );
        const auto direct = north_america::raster( coast_origin, cw, ch );
        CHECK( cached == direct );

        std::array<north_america::terrain, 2 * SEEX * 2 * SEEY> kinds{};
        std::array<double, 2 * SEEX * 2 * SEEY> dists{};
        for( int y = 0; y < ch; ++y ) {
            for( int x = 0; x < cw; ++x ) {
                const point_abs_omt tile = coast_origin + point( x, y );
                const bool near_water = north_america::shoreline_water_tiles( wr, tile, kinds, &dists );
                const bool ref_road = !near_water || std::all_of( kinds.begin(), kinds.end(),
                []( north_america::terrain t ) {
                    return t == north_america::terrain::land;
                } );
                bool ref_building = !near_water;
                if( near_water ) {
                    ref_building = true;
                    for( std::size_t i = 0; i < kinds.size(); ++i ) {
                        if( kinds[i] != north_america::terrain::land || dists[i] < 4.0 ) {
                            ref_building = false;
                            break;
                        }
                    }
                }
                CHECK( north_america::dry_road_site( wr, tile ) == ref_road );
                CHECK( north_america::dry_building_site( wr, tile ) == ref_building );
            }
        }

        const point_abs_omt grade_origin( -8, -8 );
        constexpr int gw = 16;
        constexpr int gh = 16;
        const int stride = gw + 1;
        std::vector<double> corners;
        north_america::fill_surface_corners( wr, grade_origin, stride, gh + 1, corners );
        REQUIRE( corners.size() == static_cast<std::size_t>( stride ) * ( gh + 1 ) );

        std::vector<std::uint8_t> sparse_mask( static_cast<std::size_t>( stride ) * ( gh + 1 ), 0 );
        for( int y = 0; y <= gh; ++y ) {
            for( int x = 0; x <= gw; ++x ) {
                if( ( x + y ) % 2 == 0 ) {
                    sparse_mask[y * stride + x] = 1;
                }
            }
        }
        std::vector<double> sparse_corners;
        north_america::fill_surface_corners(
            wr, grade_origin, stride, gh + 1, sparse_corners, &sparse_mask );
        REQUIRE( sparse_corners.size() == corners.size() );
        for( std::size_t idx = 0; idx < sparse_mask.size(); ++idx ) {
            if( sparse_mask[idx] != 0 ) {
                CHECK( sparse_corners[idx] == Approx( corners[idx] ).margin( 1e-12 ) );
            }
        }

        for( int y = 1; y < gh - 1; ++y ) {
            for( int x = 1; x < gw - 1; ++x ) {
                const point p( x, y );
                for( const point &step : {
                         point::east, point::west, point::south, point::north
                     } ) {
                    const double batch = north_america::cardinal_edge_grade_from_corners(
                                             corners.data(), stride, p, p + step );
                    const double ref = north_america::road_edge_grade(
                                           wr, grade_origin + p, grade_origin + p + step );
                    CHECK( batch == Approx( ref ).margin( 1e-12 ) );
                }
            }
        }

        const om_noise::om_noise_layer_forest forest_noise( point_abs_omt( 0, 0 ), 1337U );
        constexpr float thresh = 0.25f;
        for( int y = 0; y < 16; ++y ) {
            for( int x = 0; x < 16; ++x ) {
                const point_om_omt p( x, y );
                for( const float adj : {
                         -0.1f, 0.0f, 0.1f
                         } ) {
                    const float ref_v = forest_noise.noise_at( p ) + adj;
                    const float fast_v = forest_noise.noise_at_with_floor( p, adj, thresh ) + adj;
                    CHECK( ( fast_v > thresh ) == ( ref_v > thresh ) );
                }
            }
        }
    }
}

TEST_CASE( "cold_and_prefetched_overmap_and_submap_generation_are_byte_identical",
           "[worldgen][north_america][perf]" )
{
    const point_abs_om seed_om( 0, 0 );
    const point_abs_om target_om( 0, 1 );
    isolated_na_world cold_world( "pkg2_cold_det_a_tmp", 1337ULL );
    isolated_na_world prefetch_world( "pkg2_prefetch_det_b_tmp", 1337ULL );

    ( void )cold_world.runtime->overmaps()->get( seed_om );
    ( void )prefetch_world.runtime->overmaps()->get( seed_om );

    prefetch_world.runtime->overmaps()->queue_speculative_overmap( target_om );
    prefetch_world.runtime->overmaps()->wait_for_speculative_overmap( target_om );
    CHECK( prefetch_world.runtime->overmaps()->has_ready_speculative_overmap( target_om ) );

    const auto t0 = std::chrono::steady_clock::now();
    overmap &om_cold = cold_world.runtime->overmaps()->get( target_om );
    const double cold_ms = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - t0 ).count();

    const auto t1 = std::chrono::steady_clock::now();
    overmap &om_prefetch = prefetch_world.runtime->overmaps()->get( target_om );
    const double prefetch_hit_ms = std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - t1 ).count();

    REQUIRE_FALSE( prefetch_world.runtime->overmaps()->has_ready_speculative_overmap( target_om ) );
    WARN( "worldgen_cold_perf: cold_overmap_get_ms=" << cold_ms
          << " prefetch_hit_overmap_get_ms=" << prefetch_hit_ms );
    CHECK( prefetch_hit_ms < 50.0 );

    std::ostringstream ss_cold;
    std::ostringstream ss_prefetch;
    om_cold.serialize( ss_cold );
    om_prefetch.serialize( ss_prefetch );
    REQUIRE( strip_ephemeral_camp_ids( ss_cold.str() ) ==
             strip_ephemeral_camp_ids( ss_prefetch.str() ) );
    REQUIRE( om_cold.get_camps().size() == om_prefetch.get_camps().size() );
    for( const auto &kv : om_cold.get_camps() ) {
        const std::optional<basecamp *> c1 = om_cold.find_camp( kv.first );
        const std::optional<basecamp *> c2 = om_prefetch.find_camp( kv.first );
        REQUIRE( c1.has_value() );
        REQUIRE( c2.has_value() );
        CHECK( ( *c1 )->camp_omt_pos() == ( *c2 )->camp_omt_pos() );
        CHECK( ( *c1 )->camp_name() == ( *c2 )->camp_name() );
        CHECK( ( *c1 )->get_owner() == ( *c2 )->get_owner() );
        CHECK( ( *c1 )->directions == ( *c2 )->directions );
        CHECK( ( *c1 )->platform_expansion_snapshot().size() ==
               ( *c2 )->platform_expansion_snapshot().size() );
    }
    CHECK( cold_world.runtime->overmaps()->global_state.placed_unique_specials ==
           prefetch_world.runtime->overmaps()->global_state.placed_unique_specials );
    CHECK( cold_world.runtime->overmaps()->global_state.unique_special_count ==
           prefetch_world.runtime->overmaps()->global_state.unique_special_count );
    CHECK( cold_world.runtime->overmaps()->global_state.overmap_count ==
           prefetch_world.runtime->overmaps()->global_state.overmap_count );

    // Also verify uniform/surface submap generation matches identically across all Z-levels.
    const tripoint_abs_omt sample_omt( project_to<coords::omt>( target_om ) + point( 12, 12 ), 0 );
    smallmap gen_cold( cold_world.runtime.get() );
    smallmap gen_prefetch( prefetch_world.runtime.get() );
    gen_cold.main_cleanup_override( false );
    gen_prefetch.main_cleanup_override( false );
    on_out_of_scope cleanup_maps( [&]() {
        gen_cold.delete_unmerged_submaps();
        gen_prefetch.delete_unmerged_submaps();
    } );
    {
        swap_map swap( *gen_cold.cast_to_map() );
        gen_cold.generate( sample_omt, calendar::turn_zero, false, false );
    }
    {
        swap_map swap( *gen_prefetch.cast_to_map() );
        gen_prefetch.generate( sample_omt, calendar::turn_zero, false, false );
    }
    const map &m_cold = *gen_cold.cast_to_map();
    const map &m_prefetch = *gen_prefetch.cast_to_map();
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int y = 0; y < SEEY * 2; ++y ) {
            for( int x = 0; x < SEEX * 2; ++x ) {
                const tripoint_bub_ms pt( x, y, z );
                REQUIRE( m_cold.ter( pt ) == m_prefetch.ter( pt ) );
                REQUIRE( m_cold.furn( pt ) == m_prefetch.furn( pt ) );
            }
        }
    }
}

TEST_CASE( "concurrent_overmap_prefetch_and_drain_is_race_free",
           "[worldgen][north_america][perf]" )
{
    isolated_na_world env( "pkg2_prefetch_tsan_tmp", 1337ULL );
    north_america::prewarm_static_atlases_async();

    env.runtime->overmaps()->queue_speculative_overmap( point_abs_om( 0, 1 ) );
    for( int dx = 1; dx <= 3; ++dx ) {
        north_america::prefetch_overmap_caches_async(
            env.runtime.get(), point_abs_om( dx, 0 ), true );
    }
    ( void )env.runtime->overmaps()->get( point_abs_om( 0, 0 ) );

    north_america::drain_overmap_prefetch( env.runtime.get() );
    CHECK_FALSE( north_america::is_overmap_cache_prefetched(
                     env.runtime.get(), point_abs_om( 1, 0 ) ) );
    CHECK_FALSE( env.runtime->overmaps()->has_ready_speculative_overmap( point_abs_om( 0, 1 ) ) );

    // Verify destroy hook cleanly drains un-waited in-flight speculative + cache prefetches on scope exit.
    env.runtime->overmaps()->queue_speculative_overmap( point_abs_om( 0, 1 ) );
    north_america::prefetch_overmap_caches_async(
        env.runtime.get(), point_abs_om( -1, 0 ), true );
}

TEST_CASE( "world_runtime_destroy_hook_drains_inflight_prefetch_without_manual_drain",
           "[worldgen][north_america][perf]" )
{
    std::unique_ptr<WORLD> world_meta = std::make_unique<WORLD>();
    world_meta->world_name = "pkg2_destroy_hook_tmp";
    world_meta->WORLD_OPTIONS = get_options().get_world_defaults();
    const cata_path dir = world_meta->folder_path();
    std::error_code ec;
    std::filesystem::remove_all( dir.get_unrelative_path(), ec );
    assure_dir_exist( dir );

    std::unique_ptr<worldfactory> factory = std::make_unique<worldfactory>();
    factory->current_world = world_meta.get();

    ccb::domains::game::BootstrapWorldConfig cfg;
    cfg.worlds = factory.get();
    cfg.opts = &get_options();
    cfg.bind_global_singletons = false;
    cfg.seed = 2027ULL;
    std::unique_ptr<ccb::sim::WorldRuntime> runtime =
        ccb::domains::game::bootstrap_world_runtime( std::move( cfg ) );
    ccb::domains::game::set_seed( *runtime, 2027U );
    ccb::internal::game_split::sim_world_ref( *runtime ).north_america_world = true;
    runtime->seed_rng( 2027U );

    // Intentionally destroy runtime with prefetches actively in flight and NO manual drain call.
    runtime->overmaps()->queue_speculative_overmap( point_abs_om( 0, 1 ) );
    north_america::prefetch_overmap_caches_async(
        runtime.get(), point_abs_om( 1, 0 ), true );
    north_america::prefetch_overmap_caches_async(
        runtime.get(), point_abs_om( -1, 0 ), true );
    runtime.reset();
    factory.reset();
    world_meta.reset();
    std::filesystem::remove_all( dir.get_unrelative_path(), ec );
    SUCCEED();
}

TEST_CASE( "north_america_transport_cache_isolates_elevation_active_worlds",
           "[worldgen][north_america][perf]" )
{
    isolated_na_world na_env( "pkg2_elev_iso_na_tmp", 1337ULL );
    isolated_na_world plain_env( "pkg2_elev_iso_plain_tmp", 1337ULL );
    ccb::internal::game_split::sim_world_ref( *plain_env.runtime ).north_america_world = false;

    const point_abs_omt origin( -12, -12 );
    const std::vector<unsigned char> na_fp =
        north_america::wide_highway_footprint( na_env.runtime.get(), origin, 16, 16, true, true );
    const std::vector<north_america::road_cell> na_roads =
        north_america::road_network( na_env.runtime.get(), origin, 16, 16, true );
    const std::vector<unsigned char> plain_fp =
        north_america::wide_highway_footprint( plain_env.runtime.get(), origin, 16, 16, true, true );
    const std::vector<north_america::road_cell> plain_roads =
        north_america::road_network( plain_env.runtime.get(), origin, 16, 16, true );
    REQUIRE( na_fp.size() == 256 );
    REQUIRE( plain_fp.size() == 256 );
    REQUIRE( na_roads.size() == 256 );
    REQUIRE( plain_roads.size() == 256 );
    CHECK( na_env.runtime->domain_slot( ccb::sim::WorldDomainSlot::na_transport ) != nullptr );

    // Toggling north_america_world off on the SAME runtime must hit isolated cache keys
    // and match a fresh elevation_active=false runtime byte-for-byte.
    ccb::internal::game_split::sim_world_ref( *na_env.runtime ).north_america_world = false;
    const std::vector<unsigned char> toggled_fp =
        north_america::wide_highway_footprint( na_env.runtime.get(), origin, 16, 16, true, true );
    const std::vector<north_america::road_cell> toggled_roads =
        north_america::road_network( na_env.runtime.get(), origin, 16, 16, true );
    CHECK( toggled_fp == plain_fp );
    REQUIRE( toggled_roads.size() == plain_roads.size() );
    for( std::size_t i = 0; i < plain_roads.size(); ++i ) {
        CHECK( toggled_roads[i].lanes == plain_roads[i].lanes );
        CHECK( toggled_roads[i].connections == plain_roads[i].connections );
        CHECK( toggled_roads[i].mapped_connections == plain_roads[i].mapped_connections );
        CHECK( toggled_roads[i].street_connections == plain_roads[i].street_connections );
        CHECK( toggled_roads[i].arterial_connections == plain_roads[i].arterial_connections );
        CHECK( toggled_roads[i].street == plain_roads[i].street );
    }
    ccb::internal::game_split::sim_world_ref( *na_env.runtime ).north_america_world = true;

    // reset_game_state() must drain prefetches and clear all 5 NA cache slots.
    na_env.runtime->overmaps()->queue_speculative_overmap( point_abs_om( 0, 2 ) );
    north_america::prefetch_overmap_caches_async(
        na_env.runtime.get(), point_abs_om( 2, 0 ), true );
    ccb::domains::game::reset_game_state( *na_env.runtime );
    CHECK( na_env.runtime->domain_slot( ccb::sim::WorldDomainSlot::na_elevation_dem ) == nullptr );
    CHECK( na_env.runtime->domain_slot( ccb::sim::WorldDomainSlot::na_elevation_surface ) == nullptr );
    CHECK( na_env.runtime->domain_slot( ccb::sim::WorldDomainSlot::na_elevation_hydrology ) ==
           nullptr );
    CHECK( na_env.runtime->domain_slot( ccb::sim::WorldDomainSlot::na_shore_hydrology ) == nullptr );
    CHECK( na_env.runtime->domain_slot( ccb::sim::WorldDomainSlot::na_transport ) == nullptr );
    CHECK_FALSE( na_env.runtime->overmaps()->has_ready_speculative_overmap( point_abs_om( 0, 2 ) ) );
}

TEST_CASE( "overmap_connection_copy_safety_and_special_flag_cache_refresh",
           "[worldgen][overmap]" )
{
    const overmap_connection_id local_road( "local_road" );
    REQUIRE( local_road.is_valid() );
    const overmap_connection &orig = *local_road;
    overmap_connection copied( orig );
    overmap_connection assigned;
    assigned = orig;

    for( const char *ter_name : {
             "road_ew", "field", "river_center"
         } ) {
        const oter_id tid( ter_name );
        const bool orig_has = orig.has( tid );
        CHECK( copied.has( tid ) == orig_has );
        CHECK( assigned.has( tid ) == orig_has );
        const auto *orig_sub = orig.pick_subtype_for( tid );
        const auto *copy_sub = copied.pick_subtype_for( tid );
        const auto *asgn_sub = assigned.pick_subtype_for( tid );
        CHECK( ( copy_sub != nullptr ) == ( orig_sub != nullptr ) );
        CHECK( ( asgn_sub != nullptr ) == ( orig_sub != nullptr ) );
        if( orig_sub != nullptr && copy_sub != nullptr && asgn_sub != nullptr ) {
            CHECK( copy_sub->terrain == orig_sub->terrain );
            CHECK( asgn_sub->terrain == orig_sub->terrain );
        }
    }

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    namespace platform = cata::lua_platform;
    const overmap_special_id cabin( "Cabin" );
    REQUIRE( cabin.is_valid() );
    const bool had_flag_before = cabin->placement_cache().safe_at_worldgen;
    if( !had_flag_before ) {
        const std::string old_savedir = PATH_INFO::savedir();
        WORLD *const old_world = world_generator != nullptr ? world_generator->current_world : nullptr;
        const std::shared_ptr<void> old_slot =
            g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry );
        platform_lua_test_directory mod_dir;
        mod_dir.write( std::filesystem::u8path( "mod.lua" ), R"lua(
local ccb = require("ccb")
return ccb.ModDefinition {
    id = "oms_flag_cache_test",
    name = "OMS Flag Cache Test",
    version = "0.1.0",
    dependencies = {},
}
)lua" );
        mod_dir.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
local content = ccb.content
content.extend_overmap_special_flags("Cabin", { "SAFE_AT_WORLDGEN" })
)lua" );
        on_out_of_scope restore( [&]() {
            platform::shutdown();
            g->runtime().set_domain_slot(
                ccb::sim::WorldDomainSlot::lua_hook_registry, old_slot );
            if( world_generator != nullptr ) {
                world_generator->current_world = old_world;
            }
            g->runtime().set_current_world( old_world );
            PATH_INFO::set_savedir( old_savedir );
        } );
        std::string error;
        platform::shutdown();
        REQUIRE( platform::prepare_mods( {
            {
                "oms_flag_cache_test", mod_dir.root, mod_dir.root / "main.lua",
                platform::mod_source_type::mod
            },
        }, error ) );
        INFO( error );
        REQUIRE( platform::apply_prepared_content( error ) );
        CHECK( cabin->has_flag( "SAFE_AT_WORLDGEN" ) );
        CHECK( cabin->placement_cache().safe_at_worldgen );
    }
#endif
}
