#if defined(TILES)
#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "cata_catch.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/tile_lookup.h"
#include "legacy_frontends/tileset_bridge.h"
#include "session/sim_thread_runner.h"
#include "sim/session/sim_ui_marshal_port.h"

static_assert( std::is_same_v<decltype( std::declval<const tile_lookup_res &>().tile() ),
               const tile_type &>, "Resolved metadata must remain read-only" );

static void add_tile( tileset &bundle, const std::string &id, int height )
{
    tile_type tile;
    tile.height_3d = height;
    bundle.create_tile_type( id, std::move( tile ) );
}

TEST_CASE( "tile_lookup_frame_keeps_results_and_misses_with_the_frame", "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    add_tile( *bundle, "test_tile", 7 );
    {
        tile_lookup_frame frame( bundle, SPRING );
        const auto first = frame.find( "test_tile", TILE_CATEGORY::NONE, "" );
        REQUIRE( first );
        CHECK( first->tile().height_3d == 7 );
        CHECK( frame.find( "test_tile", TILE_CATEGORY::NONE, "" )->id() == first->id() );
        CHECK_FALSE( frame.find( "missing_tile", TILE_CATEGORY::NONE, "" ) );
        CHECK_FALSE( frame.find( "missing_tile", TILE_CATEGORY::NONE, "" ) );
        CHECK( frame.cache_hits() == 2 );
        CHECK( frame.cached_ids() == 2 );
    }
    // Publication between frames must not inherit a cached missing sprite.
    add_tile( *bundle, "missing_tile", 11 );
    tile_lookup_frame next( bundle, SPRING );
    REQUIRE( next.find( "missing_tile", TILE_CATEGORY::NONE, "" ) );
    CHECK( next.find( "missing_tile", TILE_CATEGORY::NONE, "" )->tile().height_3d == 11 );
}

TEST_CASE( "tile_lookup_frame_pins_borrowed_metadata_lifetime", "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    add_tile( *bundle, "long_lived_tile", 19 );
    std::weak_ptr<const tileset> weak = bundle;
    {
        tile_lookup_frame frame( bundle, SPRING );
        const auto result = frame.find( "long_lived_tile", TILE_CATEGORY::NONE, "" );
        REQUIRE( result );
        bundle.reset();
        CHECK_FALSE( weak.expired() );
        CHECK( result->id() == "long_lived_tile" );
        CHECK( result->tile().height_3d == 19 );
        CHECK( frame.find( "long_lived_tile", TILE_CATEGORY::NONE, "" )->tile().height_3d == 19 );
    }
    CHECK( weak.expired() );
}

TEST_CASE( "tile_lookup_frame_preserves_season_and_variant_precedence", "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    add_tile( *bundle, "seasonal", 1 );
    add_tile( *bundle, "seasonal_season_winter", 2 );
    add_tile( *bundle, "seasonal_var_red", 3 );
    add_tile( *bundle, "seasonal_var_red_season_winter", 4 );
    add_tile( *bundle, "seasonal_blue", 5 );
    add_tile( *bundle, "vp_test", 8 );
    add_tile( *bundle, "vp_test_front_wheel", 9 );
    tile_lookup_frame spring( bundle, SPRING );
    tile_lookup_frame winter( bundle, WINTER );
    CHECK( spring.find( "seasonal", TILE_CATEGORY::NONE, "" )->tile().height_3d == 1 );
    CHECK( winter.find( "seasonal", TILE_CATEGORY::NONE, "" )->tile().height_3d == 2 );
    CHECK( spring.find( "seasonal", TILE_CATEGORY::NONE, "red" )->tile().height_3d == 3 );
    CHECK( winter.find( "seasonal", TILE_CATEGORY::NONE, "red" )->tile().height_3d == 4 );
    CHECK( spring.find( "seasonal", TILE_CATEGORY::NONE, "_blue" )->tile().height_3d == 5 );
    CHECK( spring.find( "seasonal", TILE_CATEGORY::NONE, "absent" )->tile().height_3d == 1 );
    CHECK_FALSE( spring.find( "seasonal", TILE_CATEGORY::NONE, "", 0 ) );

    tile_lookup_frame vehicle( bundle, SPRING );
    CHECK( vehicle.find( "vp_test", TILE_CATEGORY::VEHICLE_PART,
                         "front_wheel_blue" )->tile().height_3d == 9 );
    CHECK( vehicle.find( "vp_test", TILE_CATEGORY::NONE,
                         "front_wheel_blue" )->tile().height_3d == 8 );
}

TEST_CASE( "tile_lookup_frame_keys_native_fallbacks_by_category_and_depth", "[tiles][tile_lookup]" )
{
    const ter_str_id dock( "t_dock" );
    REQUIRE( dock.is_valid() );
    REQUIRE( dock.obj().looks_like == "t_floor" );
    auto bundle = std::make_shared<tileset>();
    add_tile( *bundle, "t_floor", 23 );
    add_tile( *bundle, "corpse", 31 );
    tile_lookup_frame frame( bundle, SPRING );
    CHECK_FALSE( frame.find( "t_dock", TILE_CATEGORY::TERRAIN, "", 1 ) );
    const auto floor = frame.find( "t_dock", TILE_CATEGORY::TERRAIN, "", 2 );
    REQUIRE( floor );
    CHECK( floor->id() == "t_floor" );
    CHECK( floor->tile().height_3d == 23 );
    CHECK_FALSE( frame.find( "t_dock", TILE_CATEGORY::NONE, "", 2 ) );
    CHECK_FALSE( frame.find( "corpse_missing_monster", TILE_CATEGORY::ITEM, "", 1 ) );
    const auto corpse = frame.find( "corpse_missing_monster", TILE_CATEGORY::ITEM, "", 2 );
    REQUIRE( corpse );
    CHECK( corpse->id() == "corpse" );
    CHECK_FALSE( frame.find( "corpse_missing_monster", TILE_CATEGORY::NONE, "", 2 ) );
    CHECK( frame.find( "t_dock", TILE_CATEGORY::TERRAIN, "", 2 )->id() == "t_floor" );
    CHECK_FALSE( frame.find( "t_dock", TILE_CATEGORY::TERRAIN, "", 1 ) );

    // Queries outside a terrain draw use the same rules without retained data.
    tile_lookup_frame direct( bundle, SPRING, false );
    for( int i = 0; i < 2; ++i ) {
        const auto result = direct.find( "t_dock", TILE_CATEGORY::TERRAIN, "", 2 );
        REQUIRE( result );
        CHECK( result->id() == "t_floor" );
        CHECK_FALSE( direct.find( "t_dock", TILE_CATEGORY::TERRAIN, "", 1 ) );
    }
    CHECK( direct.cache_hits() == 0 );
    CHECK( direct.cached_ids() == 0 );
}

TEST_CASE( "independent_tile_lookup_frames_can_resolve_pinned_metadata", "[tiles][tile_lookup]" )
{
    auto first = std::make_shared<tileset>();
    auto second = std::make_shared<tileset>();
    add_tile( *first, "shared_id", 37 );
    add_tile( *second, "shared_id", 41 );
    const auto run = []( std::shared_ptr<const tileset> bundle ) {
        tile_lookup_frame frame( std::move( bundle ), SPRING );
        int observed = 0;
        for( int i = 0; i < 1000; ++i ) {
            const auto result = frame.find( "shared_id", TILE_CATEGORY::NONE, "" );
            if( !result ) {
                return std::make_pair( -1, frame.cache_hits() );
            }
            observed = result->tile().height_3d;
        }
        return std::make_pair( observed, frame.cache_hits() );
    };
    auto a = std::async( std::launch::async, run, first );
    auto b = std::async( std::launch::async, run, second );
    const auto left = a.get();
    const auto right = b.get();
    CHECK( left.first == 37 );
    CHECK( right.first == 41 );
    CHECK( left.second == 999 );
    CHECK( right.second == 999 );
}

static tile_type connected_tile( int height )
{
    tile_type tile;
    tile.height_3d = height;
    tile.multitile = true;
    tile.available_subtiles.assign( tile_lookup_frame::subtile_keys.begin(),
                                    tile_lookup_frame::subtile_keys.end() );
    return tile;
}

// Canonical recursive selection, independent of the new cache and fast path.
static tile_lookup_frame::subtile_result legacy_subtile( tile_lookup_frame &frame,
        const tile_lookup_res &base, TILE_CATEGORY category, int subtile )
{
    tile_lookup_frame::subtile_result result;
    const auto &keys = tile_lookup_frame::subtile_keys;
    const auto &available = base.tile().available_subtiles;
    result.available = base.tile().multitile &&
                       std::find( available.begin(), available.end(), keys[subtile] ) != available.end();
    if( result.available ) {
        result.resolved = frame.find( base.id() + "_" + keys[subtile], category, "" );
    }
    return result;
}

TEST_CASE( "subtile_resolution_matches_recursive_season_and_variant_selection",
           "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    const std::vector<std::string> ids{ "connected", "connected_season_winter",
                                        "connected_var_red", "connected_var_red_season_winter" };
    int height = 0;
    for( const std::string &id : ids ) {
        bundle->create_tile_type( id, connected_tile( ++height ) );
        for( size_t i = 0; i < tile_lookup_frame::subtile_keys.size(); ++i ) {
            // Include declared children with missing sprites and unsupported keys.
            if( i % 3 != 0 ) {
                add_tile( *bundle, id + "_" + tile_lookup_frame::subtile_keys[i], ++height );
            }
        }
    }
    for( season_type season : {
             SPRING, SUMMER, AUTUMN, WINTER
         } ) {
        tile_lookup_frame cached( bundle, season );
        tile_lookup_frame reference( bundle, season, false );
        for( const std::string &variant : {
                 std::string(), std::string( "red" )
             } ) {
            const auto base = cached.find( "connected", TILE_CATEGORY::NONE, variant );
            const auto original = reference.find( "connected", TILE_CATEGORY::NONE, variant );
            REQUIRE( base );
            REQUIRE( original );
            for( int subtile = 0; subtile < 8; ++subtile ) {
                const auto expected = legacy_subtile( reference, *original, TILE_CATEGORY::NONE, subtile );
                for( int repeat = 0; repeat < 3; ++repeat ) {
                    const auto actual = cached.find_subtile( *base, TILE_CATEGORY::NONE, subtile );
                    CHECK( actual.available == expected.available );
                    REQUIRE( actual.resolved.has_value() == expected.resolved.has_value() );
                    if( expected.resolved ) {
                        CHECK( actual.resolved->id() == expected.resolved->id() );
                        CHECK( &actual.resolved->tile() == &expected.resolved->tile() );
                    }
                }
            }
        }
        CHECK( cached.subtile_requests() == 48 );
        CHECK( cached.subtile_cache_hits() == 32 );
    }
}

TEST_CASE( "subtile_fallback_keeps_category_and_frame_identity", "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    bundle->create_tile_type( "corpse_missing_monster", connected_tile( 3 ) );
    add_tile( *bundle, "corpse", 11 );
    {
        tile_lookup_frame frame( bundle, SPRING );
        const auto base = frame.find( "corpse_missing_monster", TILE_CATEGORY::NONE, "" );
        REQUIRE( base );
        const auto none = frame.find_subtile( *base, TILE_CATEGORY::NONE, 0 );
        REQUIRE( none.available );
        CHECK_FALSE( none.resolved );
        const auto item = frame.find_subtile( *base, TILE_CATEGORY::ITEM, 0 );
        REQUIRE( item.resolved );
        CHECK( item.resolved->id() == "corpse" );
        CHECK_FALSE( frame.find_subtile( *base, TILE_CATEGORY::NONE, 0 ).resolved );
    }
    add_tile( *bundle, "corpse_missing_monster_center", 29 );
    tile_lookup_frame next( bundle, SPRING );
    const auto base = next.find( "corpse_missing_monster", TILE_CATEGORY::NONE, "" );
    REQUIRE( base );
    const auto result = next.find_subtile( *base, TILE_CATEGORY::NONE, 0 );
    REQUIRE( result.resolved );
    CHECK( result.resolved->tile().height_3d == 29 );
}

TEST_CASE( "subtile_results_survive_cache_growth_and_pin_metadata", "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    for( int i = 0; i < 512; ++i ) {
        const std::string id = "connected_" + std::to_string( i );
        bundle->create_tile_type( id, connected_tile( i ) );
        add_tile( *bundle, id + "_center", 1000 + i );
    }
    std::weak_ptr<const tileset> weak = bundle;
    {
        tile_lookup_frame frame( bundle, SPRING );
        bundle.reset();
        const auto first = frame.find( "connected_0", TILE_CATEGORY::NONE, "" );
        REQUIRE( first );
        const auto child = frame.find_subtile( *first, TILE_CATEGORY::NONE, 0 );
        REQUIRE( child.resolved );
        for( int i = 1; i < 512; ++i ) {
            const auto base = frame.find( "connected_" + std::to_string( i ), TILE_CATEGORY::NONE, "" );
            REQUIRE( base );
            REQUIRE( frame.find_subtile( *base, TILE_CATEGORY::NONE, 0 ).resolved );
        }
        CHECK_FALSE( weak.expired() );
        CHECK( child.resolved->tile().height_3d == 1000 );
        CHECK( frame.find_subtile( *first, TILE_CATEGORY::NONE,
                                   0 ).resolved->id() == child.resolved->id() );
        CHECK_FALSE( frame.find_subtile( *first, TILE_CATEGORY::NONE, -1 ).available );
        CHECK_FALSE( frame.find_subtile( *first, TILE_CATEGORY::NONE, 8 ).available );
    }
    CHECK( weak.expired() );
}

TEST_CASE( "subtile_availability_and_independent_frames_preserve_owner_boundaries",
           "[tiles][tile_lookup]" )
{
    auto bundle = std::make_shared<tileset>();
    tile_type base = connected_tile( 1 );
    base.available_subtiles = { "center" };
    bundle->create_tile_type( "connected", std::move( base ) );
    add_tile( *bundle, "connected_center", 13 );
    add_tile( *bundle, "connected_edge", 19 );
    const auto run = []( std::shared_ptr<const tileset> values ) {
        tile_lookup_frame frame( std::move( values ), SPRING );
        const auto parent = frame.find( "connected", TILE_CATEGORY::NONE, "" );
        if( !parent ) {
            return false;
        }
        for( int i = 0; i < 1000; ++i ) {
            const auto center = frame.find_subtile( *parent, TILE_CATEGORY::NONE, 0 );
            const auto edge = frame.find_subtile( *parent, TILE_CATEGORY::NONE, 2 );
            if( !center.resolved || center.resolved->tile().height_3d != 13 || edge.available ) {
                return false;
            }
        }
        return frame.subtile_cache_hits() == 1998;
    };
    auto first = std::async( std::launch::async, run, bundle );
    auto second = std::async( std::launch::async, run, bundle );
    CHECK( first.get() );
    CHECK( second.get() );
}

namespace
{

class probe_cata_tiles : public cata_tiles
{
    public:
        using cata_tiles::cata_tiles;
        using cata_tiles::find_tile_looks_like;
        using cata_tiles::find_tile_with_season;
        using cata_tiles::load_tileset_ptr;
        using cata_tiles::store_tileset_ptr;

        void set_lookup_frame( tile_lookup_frame *frame ) {
            lookup_frame_ = frame;
        }
};

} // namespace

TEST_CASE( "sim_thread_tile_lookup_bypasses_ui_frame_and_survives_concurrent_swaps",
           "[tiles][tile_lookup]" )
{
    software_render_fixture fx;
    if( !fx.available() ) {
        WARN( "dummy SDL video backend unavailable; skipping" );
        return;
    }

    auto bundle_a = std::make_shared<tileset>();
    add_tile( *bundle_a, "animation_bullet_9mm", 5 );
    add_tile( *bundle_a, "animation_bullet_normal_0deg", 6 );
    add_tile( *bundle_a, "seasonal_probe", 10 );
    add_tile( *bundle_a, "seasonal_probe_season_winter", 20 );
    for( int i = 0; i < 64; ++i ) {
        add_tile( *bundle_a, "ui_tile_" + std::to_string( i ), 100 + i );
    }

    auto bundle_b = std::make_shared<tileset>();
    add_tile( *bundle_b, "animation_bullet_9mm", 7 );
    add_tile( *bundle_b, "seasonal_probe", 12 );

    tileset_cache cache;
    const std::shared_ptr<cata_tiles> prev_ctx = load_tilecontext_safe();
    const on_out_of_scope restore_ctx( [&prev_ctx]() {
        store_tilecontext_safe( prev_ctx );
    } );

    GeometryRenderer_Ptr geom = std::make_unique<DefaultGeometryRenderer>();
    auto tiles = std::make_shared<probe_cata_tiles>( get_sdl_renderer(), geom, cache );
    tiles->store_tileset_ptr( bundle_a );
    store_tilecontext_safe( tiles );

    SECTION( "sim thread does not touch ui lookup_frame" ) {
        tile_lookup_frame ui_frame( bundle_a, WINTER );
        tiles->set_lookup_frame( &ui_frame );
        const on_out_of_scope clear_frame( [&tiles]() {
            tiles->set_lookup_frame( nullptr );
        } );

        bool sim_ok = true;
        std::atomic<int> ui_ticks{ 0 };
        ccb::session::run_with_sim_thread(
        [&]() {
            if( !ccb::sim::session::on_sim_thread() ) {
                sim_ok = false;
                return;
            }
            for( int i = 0; i < 200; ++i ) {
                const std::string direct =
                    tiles->find_bullet_sprite_id( "animation_bullet_9mm", TILE_CATEGORY::BULLET );
                if( direct != "animation_bullet_9mm" ) {
                    sim_ok = false;
                }
                const std::string missing_id = "animation_bullet_missing_" + std::to_string( i );
                if( !tiles->find_bullet_sprite_id( missing_id, TILE_CATEGORY::BULLET ).empty() ) {
                    sim_ok = false;
                }
                if( !tiles->find_tile_with_season( "seasonal_probe" ) ) {
                    sim_ok = false;
                }
                if( ccb::legacy_frontends::find_bullet_sprite_id_bridge(
                        "9mm", false, "" ) != "animation_bullet_9mm" ) {
                    sim_ok = false;
                }
            }
        },
        [&]( bool & rendered ) {
            ui_ticks.fetch_add( 1, std::memory_order_relaxed );
            rendered = true;
        },
        std::chrono::microseconds( 1000 ) );

        CHECK( sim_ok );
        REQUIRE( ui_frame.requests() == 0 );
        REQUIRE( ui_frame.cached_ids() == 0 );
    }

    SECTION( "concurrent ui frame churn and bundle/context swaps are safe" ) {
        std::atomic<bool> sim_ok{ true };
        std::atomic<int> ui_ticks{ 0 };
        ccb::session::run_with_sim_thread(
        [&]() {
            for( int i = 0; i < 1500; ++i ) {
                const std::string direct =
                    tiles->find_bullet_sprite_id( "animation_bullet_9mm", TILE_CATEGORY::BULLET );
                if( !direct.empty() && direct != "animation_bullet_9mm" ) {
                    sim_ok.store( false, std::memory_order_relaxed );
                }
                const std::string bridged =
                    ccb::legacy_frontends::find_bullet_sprite_id_bridge( "9mm", false, "" );
                if( !bridged.empty() && bridged != "animation_bullet_9mm" ) {
                    sim_ok.store( false, std::memory_order_relaxed );
                }
                const std::optional<tile_lookup_res> seasonal =
                    tiles->find_tile_with_season( "seasonal_probe" );
                if( seasonal && seasonal->id() != "seasonal_probe" &&
                    seasonal->id() != "seasonal_probe_season_winter" ) {
                    sim_ok.store( false, std::memory_order_relaxed );
                }
            }
        },
        [&]( bool & rendered ) {
            const int tick = ui_ticks.fetch_add( 1, std::memory_order_relaxed );
            const int phase = tick % 3;
            const std::shared_ptr<const tileset> next_ts =
                phase == 0 ? std::static_pointer_cast<const tileset>( bundle_a )
                : phase == 1 ? std::static_pointer_cast<const tileset>( bundle_b )
                : std::shared_ptr<const tileset>();
            tiles->store_tileset_ptr( next_ts );
            if( phase == 2 ) {
                store_tilecontext_safe( nullptr );
            } else {
                store_tilecontext_safe( tiles );
            }
            if( next_ts ) {
                tile_lookup_frame frame( next_ts, phase == 0 ? WINTER : SPRING );
                tiles->set_lookup_frame( &frame );
                for( int j = 0; j < 64; ++j ) {
                    ( void )frame.find( "ui_tile_" + std::to_string( j ), TILE_CATEGORY::NONE, "" );
                }
                tiles->set_lookup_frame( nullptr );
            }
            rendered = true;
        },
        std::chrono::microseconds( 200 ) );

        CHECK( sim_ok.load() );
        tiles->store_tileset_ptr( nullptr );
        const std::string cleared =
            tiles->find_bullet_sprite_id( "animation_bullet_9mm", TILE_CATEGORY::BULLET );
        CHECK( cleared.empty() );
        CHECK_FALSE( tiles->find_tile_with_season( "seasonal_probe" ).has_value() );
    }

    store_tilecontext_safe( prev_ctx );
    tiles.reset();
}
#endif // TILES
