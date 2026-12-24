#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/game/do_turn_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/input/pending_teleport.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/sim_thread_runner.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/world/world_runtime.h"

namespace
{

struct Quantiles {
    double avg_ms = 0.0;
    double p50_ms = 0.0;
    double p95_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
    double total_ms = 0.0;
};

double pct_sorted( const std::vector<double> &sorted, const double p )
{
    if( sorted.empty() ) {
        return 0.0;
    }
    const double idx = p * static_cast<double>( sorted.size() - 1 );
    const std::size_t lo = static_cast<std::size_t>( std::floor( idx ) );
    const std::size_t hi = std::min( sorted.size() - 1, lo + 1 );
    const double f = idx - static_cast<double>( lo );
    return sorted[lo] * ( 1.0 - f ) + sorted[hi] * f;
}

Quantiles compute_quantiles( std::vector<double> samples )
{
    Quantiles q;
    if( samples.empty() ) {
        return q;
    }
    for( const double v : samples ) {
        q.total_ms += v;
    }
    std::sort( samples.begin(), samples.end() );
    q.avg_ms = q.total_ms / static_cast<double>( samples.size() );
    q.p50_ms = pct_sorted( samples, 0.50 );
    q.p95_ms = pct_sorted( samples, 0.95 );
    q.p99_ms = pct_sorted( samples, 0.99 );
    q.max_ms = samples.back();
    return q;
}

std::string fmt_q( const Quantiles &q )
{
    std::ostringstream os;
    os << std::fixed << std::setprecision( 3 )
       << "avg=" << q.avg_ms << " p50=" << q.p50_ms
       << " p95=" << q.p95_ms << " p99=" << q.p99_ms
       << " max=" << q.max_ms << "ms total=" << q.total_ms << "ms";
    return os.str();
}

double ms_between( const std::chrono::steady_clock::time_point a,
                   const std::chrono::steady_clock::time_point b )
{
    return std::chrono::duration<double, std::milli>( b - a ).count();
}

void setup_clean_test_world()
{
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    g->clear_zombies();
    clear_vehicles();
    clear_avatar();
    clear_map_without_vision();
    set_time( calendar::turn_zero + 12_hours );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
}

void build_walled_town_rooms( map &here )
{
    const ter_id t_pavement( "t_pavement" );
    const ter_id t_floor( "t_floor" );
    const ter_id t_wall( "t_wall" );
    const ter_id t_roof( "t_flat_roof" );

    for( const tripoint_bub_ms &p : here.points_in_rectangle(
             tripoint_bub_ms( 0, 0, 0 ), tripoint_bub_ms( MAPSIZE_X - 1, MAPSIZE_Y - 1, 0 ) ) ) {
        here.ter_set( p, t_pavement );
    }
    // Create sealed perimeter buildings along the outer ring (dist > 22 from center (66, 66))
    // so occluded horde monsters sit behind opaque walls across Z=0, Z=+1, Z=-1.
    for( int ring_y : {
             12, 100
         } ) {
        for( int bx = 12; bx < 120; bx += 18 ) {
            for( int x = bx; x <= bx + 14; ++x ) {
                for( int y = ring_y; y <= ring_y + 14; ++y ) {
                    const bool wall = ( x == bx || x == bx + 14 || y == ring_y || y == ring_y + 14 );
                    here.ter_set( tripoint_bub_ms( x, y, -1 ), t_floor );
                    here.ter_set( tripoint_bub_ms( x, y, 0 ), wall ? t_wall : t_floor );
                    here.ter_set( tripoint_bub_ms( x, y, 1 ), wall ? t_wall : t_floor );
                    here.ter_set( tripoint_bub_ms( x, y, 2 ), wall ? t_wall : t_roof );
                }
            }
        }
    }
    for( int ring_x : {
             12, 100
         } ) {
        for( int by = 32; by < 92; by += 18 ) {
            for( int x = ring_x; x <= ring_x + 14; ++x ) {
                for( int y = by; y <= by + 14; ++y ) {
                    const bool wall = ( x == ring_x || x == ring_x + 14 || y == by || y == by + 14 );
                    here.ter_set( tripoint_bub_ms( x, y, -1 ), t_floor );
                    here.ter_set( tripoint_bub_ms( x, y, 0 ), wall ? t_wall : t_floor );
                    here.ter_set( tripoint_bub_ms( x, y, 1 ), wall ? t_wall : t_floor );
                    here.ter_set( tripoint_bub_ms( x, y, 2 ), wall ? t_wall : t_roof );
                }
            }
        }
    }
    for( int z = -1; z <= 2; ++z ) {
        here.invalidate_map_cache( z );
        ccb::domains::maps::build_map_cache( here, z, true );
    }
}

void spawn_town_horde( map &/*here*/, const tripoint_bub_ms &center )
{
    // 20 near street zombies within <= 15 tiles
    for( int i = 0; i < 20; ++i ) {
        const int dx = ( i % 5 ) * 4 - 8;
        const int dy = ( i / 5 ) * 4 + 5;
        const tripoint_bub_ms pos( center.x() + dx, center.y() + dy, 0 );
        monster &zed = spawn_test_monster( "mon_zombie", pos );
        zed.unset_dest();
        zed.wandf = 0;
    }
    // 140 distant occluded zombies across Z=0, +1, -1
    int placed = 0;
    for( int ring_y : {
             15, 103
         } ) {
        for( int bx = 15; bx < 120 && placed < 96; bx += 18 ) {
            for( int z = -1; z <= 1 && placed < 96; ++z ) {
                for( int k = 0; k < 2 && placed < 96; ++k ) {
                    const tripoint_bub_ms pos( bx + 2 + k * 4, ring_y + 3 + ( k % 2 ) * 3, z );
                    if( get_creature_tracker().creature_at( pos ) == nullptr ) {
                        monster &zed = spawn_test_monster( "mon_zombie", pos );
                        zed.unset_dest();
                        zed.wandf = 0;
                        ++placed;
                    }
                }
            }
        }
    }
    for( int ring_x : {
             15, 103
         } ) {
        for( int by = 35; by < 92 && placed < 140; by += 18 ) {
            for( int z = -1; z <= 1 && placed < 140; ++z ) {
                for( int k = 0; k < 3 && placed < 140; ++k ) {
                    const tripoint_bub_ms pos( ring_x + 2 + k * 3, by + 3 + ( k % 2 ) * 4, z );
                    if( get_creature_tracker().creature_at( pos ) == nullptr ) {
                        monster &zed = spawn_test_monster( "mon_zombie", pos );
                        zed.unset_dest();
                        zed.wandf = 0;
                        ++placed;
                    }
                }
            }
        }
    }
    REQUIRE( placed == 140 );
}

void setup_multi_z_column( const tripoint_abs_omt &base, const bool tower )
{
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        overmap_buffer.ter_set( tripoint_abs_omt( base.xy(), z ),
                                oter_id( z < 0 ? "solid_earth" : "open_air" ) );
    }
    if( tower ) {
        overmap_buffer.ter_set( { base.xy(), 0 }, oter_id( "apartments_con_tower_110_south" ) );
        overmap_buffer.ter_set( { base.xy(), 1 }, oter_id( "apartments_con_tower_111_south" ) );
        overmap_buffer.ter_set( { base.xy(), 2 }, oter_id( "apartments_con_tower_113_south" ) );
        overmap_buffer.ter_set( { base.xy(), 3 }, oter_id( "apartments_con_tower_112_south" ) );
        overmap_buffer.ter_set( { base.xy(), 4 }, oter_id( "apartments_con_tower_113_south" ) );
        overmap_buffer.ter_set( { base.xy(), 5 }, oter_id( "apartments_con_tower_112_south" ) );
        overmap_buffer.ter_set( { base.xy(), 6 }, oter_id( "apartments_con_tower_114_south" ) );
        overmap_buffer.ter_set( { base.xy(), 7 }, oter_id( "apartments_con_tower_115_south" ) );
    } else {
        overmap_buffer.ter_set( { base.xy(), 0 }, oter_id( "police_1_north" ) );
        overmap_buffer.ter_set( { base.xy(), 1 }, oter_id( "police_2ndfloor_1_north" ) );
        overmap_buffer.ter_set( { base.xy(), 2 }, oter_id( "police_roof_1_north" ) );
    }
}

void prefill_uniform_field_neighbors( const tripoint_abs_omt &center_omt )
{
    const tripoint_abs_sm center_sm = project_to<coords::sm>( center_omt ) - point( HALF_MAPSIZE,
                                      HALF_MAPSIZE );
    for( int gx = 0; gx < MAPSIZE; ++gx ) {
        for( int gy = 0; gy < MAPSIZE; ++gy ) {
            const tripoint_abs_sm sm_xy = center_sm + point( gx, gy );
            const tripoint_abs_omt omt_xy = project_to<coords::omt>( sm_xy );
            if( omt_xy.xy() == center_omt.xy() ) {
                continue;
            }
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                const tripoint_abs_omt omt_z( omt_xy.xy(), z );
                overmap_buffer.ter_set( omt_z,
                                        oter_id( z == 0 ? "field" : ( z < 0 ? "solid_earth" : "open_air" ) ) );
                const tripoint_abs_sm sm_z( sm_xy.xy(), z );
                if( MAPBUFFER.get_submap_if_loaded( sm_z ) == nullptr ) {
                    MAPBUFFER.generate_uniform( sm_z,
                                                ter_str_id( z == 0 ? "t_grass" : ( z < 0 ? "t_rock" : "t_open_air" ) ) );
                }
            }
        }
    }
}

} // namespace

TEST_CASE( "town_phase_t2_benchmarks", "[.][town][t2][perf][bench]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
    const restore_on_out_of_scope restore_wind( get_weather().windspeed );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        setup_clean_test_world();
        MAPBUFFER.clear();
        clear_overmaps();
    } );

    // --- Bench 1: Monmove Horde (160 zombies + 2 NPCs, periodic reachability invalidation) ---
    setup_clean_test_world();
    map &here = get_map();
    Character &you = get_player_character();
    const tripoint_bub_ms center( 66, 66, 0 );
    you.setpos( here, center );
    build_walled_town_rooms( here );
    spawn_town_horde( here, center );
    spawn_npc( point_bub_ms( 64, 66 ), "thug" );
    spawn_npc( point_bub_ms( 68, 66 ), "thug" );

    for( int i = 0; i < 2; ++i ) {
        you.set_moves( 0 );
        ccb::domains::maps::build_map_cache( here, 0, true );
        get_creature_tracker().precompute_all_zones();
        do_turn_detail::monmove( g->runtime(), you );
        set_time( calendar::now( g->runtime() ) + 1_turns );
    }

    constexpr int kHordeTurns = 80;
    std::vector<double> precompute_ms;
    std::vector<double> monmove_ms;
    std::vector<double> monmove_total_ms;
    for( int t = 0; t < kHordeTurns; ++t ) {
        set_time( calendar::now( g->runtime() ) + 1_turns );
        const tripoint_bub_ms p( center.x() + ( t % 4 ) - 1, center.y(), 0 );
        you.setpos( here, p );
        here.set_seen_cache_dirty( 0 );
        ccb::domains::maps::build_map_cache( here, 0, true );
        if( t % 6 == 0 ) {
            get_creature_tracker().invalidate_reachability_cache();
        }
        const auto t0 = std::chrono::steady_clock::now();
        get_creature_tracker().precompute_all_zones();
        const auto t1 = std::chrono::steady_clock::now();
        do_turn_detail::monmove( g->runtime(), you );
        const auto t2 = std::chrono::steady_clock::now();
        precompute_ms.push_back( ms_between( t0, t1 ) );
        monmove_ms.push_back( ms_between( t1, t2 ) );
        monmove_total_ms.push_back( ms_between( t0, t2 ) );
    }

    // --- Bench 2: Actualize Town Bench (22 vehicles across all 11 cols + 2-story town submaps, 33 sweeps) ---
    setup_clean_test_world();
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            const int sy = y / SEEY;
            const bool street_lane = ( sy == 2 || sy == 7 );
            here.ter_set( tripoint_bub_ms( x, y, 0 ),
                          street_lane ? ter_id( "t_pavement" ) :
                          ( ( x % 6 == 0 || y % 6 == 0 ) ? ter_id( "t_wall" ) : ter_id( "t_floor" ) ) );
            here.furn_set( tripoint_bub_ms( x, y, 0 ),
                           ( !street_lane && ( x + y ) % 9 == 0 ) ? furn_id( "f_chair" ) : furn_id( "f_null" ) );
            here.ter_set( tripoint_bub_ms( x, y, 1 ),
                          street_lane ? ter_id( "t_open_air" ) : ter_id( "t_flat_roof" ) );
        }
    }
    for( int col = 0; col < MAPSIZE; ++col ) {
        for( int sy : {
                 2, 7
             } ) {
            const tripoint_bub_ms vpos( col * SEEX + 5, sy * SEEY + 5, 0 );
            REQUIRE( here.add_vehicle( vproto_id( "car" ), vpos, 0_degrees, 0,
                                       veh_spawn_status::UNDAMAGED ) != nullptr );
        }
    }
    std::vector<double> actualize_col_ms;
    constexpr int kActualizePass = 33;
    for( int pass = 0; pass < kActualizePass; ++pass ) {
        const auto a0 = std::chrono::steady_clock::now();
        for( int gy = 0; gy < MAPSIZE; ++gy ) {
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                here.actualize( tripoint_rel_sm{ pass % MAPSIZE, gy, z } );
            }
        }
        actualize_col_ms.push_back( ms_between( a0, std::chrono::steady_clock::now() ) );
    }

    // --- Bench 3: Multi-Z Mapgen Bench (8 apartments_con_tower + 4 3-story police_1 columns on reality bubble) ---
    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();
    std::vector<double> multi_z_col_ms;
    for( int i = 0; i < 12; ++i ) {
        clear_vehicles();
        g->clear_zombies();
        const tripoint_abs_omt target_omt( 220 + i * 24, 220, 0 );
        prefill_uniform_field_neighbors( target_omt );
        setup_multi_z_column( target_omt, i < 8 );
        const tripoint_abs_sm load_origin =
            project_to<coords::sm>( target_omt ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
        const auto m0 = std::chrono::steady_clock::now();
        here.load( load_origin, true, false );
        multi_z_col_ms.push_back( ms_between( m0, std::chrono::steady_clock::now() ) );
    }

    // --- Bench 4: Teleport ui_sync Blocking Check ---
    setup_clean_test_world();
    MAPBUFFER.clear();
    clear_overmaps();
    const tripoint_abs_omt tp_dest( 320, 320, 0 );
    std::atomic<int> sim_loads_done{ 0 };
    const ccb::session::SimThreadStats tp_stats = ccb::session::run_with_sim_thread(
    [&]() {
        ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
            ccb::legacy_frontends::execute_or_queue_overmap_teleport( *g, tp_dest, true, true );
        } );
        if( const auto pending = ccb::legacy_frontends::consume_pending_overmap_teleport() ) {
            g->place_player_overmap( pending->dest, pending->force, pending->auto_safe );
        }
        sim_loads_done.store( 1, std::memory_order_release );
    },
    []( bool & rendered ) {
        std::this_thread::sleep_for( std::chrono::milliseconds( 4 ) );
        rendered = true;
    },
    std::chrono::microseconds( 16667 ) );
    REQUIRE( sim_loads_done.load( std::memory_order_acquire ) == 1 );

    std::ostringstream rep;
    rep << "\n[town_phase_t2_benchmarks]\n"
        << "  precompute:       " << fmt_q( compute_quantiles( precompute_ms ) ) << "\n"
        << "  monmove:          " << fmt_q( compute_quantiles( monmove_ms ) ) << "\n"
        << "  monmove_total:    " << fmt_q( compute_quantiles( monmove_total_ms ) ) << "\n"
        << "  actualize_col:    " << fmt_q( compute_quantiles( actualize_col_ms ) ) << "\n"
        << "  multi_z_mapgen:   " << fmt_q( compute_quantiles( multi_z_col_ms ) ) << "\n"
        << "  teleport_ui_sync: max_ms=" << std::fixed << std::setprecision( 3 )
        << ( static_cast<double>( tp_stats.ui_sync_call_max_us ) / 1000.0 )
        << " total_ms=" << ( static_cast<double>( tp_stats.ui_sync_call_total_us ) / 1000.0 )
        << " ui_frames_while_busy=" << tp_stats.ui_frames_while_sim_busy << "\n";
    WARN( rep.str() );
    CHECK( monmove_ms.size() == kHordeTurns );
    CHECK( actualize_col_ms.size() == kActualizePass );
    CHECK( multi_z_col_ms.size() == 12 );
}
