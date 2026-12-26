#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/scent_map.h"
#include "domains/game/do_turn_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_wakeup.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

namespace
{

constexpr int kCompoundNpcCount = 45;
constexpr int kOutsideMonsterCount = 16;

const efftype_id eff_npc_fire_bad( "npc_fire_bad" );
const efftype_id eff_npc_run_away( "npc_run_away" );
const efftype_id eff_sleep( "sleep" );
const faction_id fac_free_merchants( "free_merchants" );
const faction_id fac_old_guard( "old_guard" );
const furn_str_id furn_brazier( "f_brazier" );
const itype_id itype_molotov_lit( "molotov_lit" );
const ter_str_id ter_concrete_wall( "t_concrete_wall" );
const ter_str_id ter_door_closed( "t_door_c" );
const ter_str_id ter_door_open( "t_door_o" );
const ter_str_id ter_floor_tile( "t_floor" );

struct WaitStats {
    double avg_ms = 0.0;
    double p50_ms = 0.0;
    double p95_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
};

int configured_bench_turns()
{
    if( const char *raw = std::getenv( "CCB_NPC_BENCH_TURNS" ) ) {
        const int parsed = std::atoi( raw );
        if( parsed > 0 ) {
            return parsed;
        }
    }
    return 300;
}

double percentile_sorted( const std::vector<double> &sorted, const double p )
{
    if( sorted.empty() ) {
        return 0.0;
    }
    const double idx = p * static_cast<double>( sorted.size() - 1 );
    const std::size_t lo = static_cast<std::size_t>( std::floor( idx ) );
    const std::size_t hi = std::min( sorted.size() - 1, lo + 1 );
    const double frac = idx - static_cast<double>( lo );
    return sorted[lo] * ( 1.0 - frac ) + sorted[hi] * frac;
}

WaitStats summarize_samples( std::vector<double> samples )
{
    WaitStats out;
    if( samples.empty() ) {
        return out;
    }
    double sum = 0.0;
    for( const double v : samples ) {
        sum += v;
    }
    std::sort( samples.begin(), samples.end() );
    out.avg_ms = sum / static_cast<double>( samples.size() );
    out.p50_ms = percentile_sorted( samples, 0.50 );
    out.p95_ms = percentile_sorted( samples, 0.95 );
    out.p99_ms = percentile_sorted( samples, 0.99 );
    out.max_ms = samples.back();
    return out;
}

void hash_mix( std::uint64_t &h, const std::uint64_t v ) noexcept
{
    h ^= v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 );
}

std::uint64_t hash_float( const float v ) noexcept
{
    const std::int64_t scaled = static_cast<std::int64_t>( std::llround( static_cast<double>
                                ( v ) * 1000.0 ) );
    return static_cast<std::uint64_t>( scaled );
}

std::uint64_t compute_npc_world_digest( const bool include_target_id = false )
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    std::vector<const npc *> npcs;
    for( const npc &guy : g->runtime().creatures()->all_npcs() ) {
        npcs.push_back( &guy );
    }
    std::sort( npcs.begin(), npcs.end(), []( const npc * a, const npc * b ) {
        return a->getID().get_value() < b->getID().get_value();
    } );
    hash_mix( h, static_cast<std::uint64_t>( npcs.size() ) );
    for( std::size_t idx = 0; idx < npcs.size(); ++idx ) {
        const npc *guy = npcs[idx];
        hash_mix( h, idx );
        hash_mix( h, static_cast<std::uint64_t>( guy->pos_abs().x() ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->pos_abs().y() ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->pos_abs().z() ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->get_moves() ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->get_attitude() ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->mission ) );
        hash_mix( h, guy->in_sleep_state() ? 1ULL : 0ULL );
        hash_mix( h, guy->has_effect( eff_npc_fire_bad ) ? 1ULL : 0ULL );
        hash_mix( h, guy->has_effect( eff_npc_run_away ) ? 1ULL : 0ULL );
        hash_mix( h, hash_float( guy->get_ai_danger() ) );
        hash_mix( h, guy->is_safe() ? 1ULL : 0ULL );
        hash_mix( h, static_cast<std::uint64_t>( guy->get_cached_friends().size() ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->mem_combat.panic ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->mem_combat.swarm_count ) );
        hash_mix( h, static_cast<std::uint64_t>( guy->mem_combat.engagement_distance ) );
        hash_mix( h, hash_float( guy->mem_combat.assess_enemy ) );
        hash_mix( h, hash_float( guy->mem_combat.assess_ally ) );
        const Creature *tgt = guy->get_ai_target().lock().get();
        hash_mix( h, tgt != nullptr ? 1ULL : 0ULL );
        if( include_target_id && tgt != nullptr ) {
            hash_mix( h, static_cast<std::uint64_t>( tgt->pos_abs().x() ) );
            hash_mix( h, static_cast<std::uint64_t>( tgt->pos_abs().y() ) );
        }
    }
    hash_mix( h, static_cast<std::uint64_t>( rng( 0, 1000000 ) ) );
    return h;
}

void build_refugee_compound_map( map &here )
{
    for( int x = 34; x <= 76; ++x ) {
        for( int y = 36; y <= 70; ++y ) {
            const tripoint_bub_ms pt( x, y, 0 );
            const bool on_outer = x == 34 || x == 76 || y == 36 || y == 70;
            const bool on_west_div = x == 43 && y >= 37 && y <= 69;
            const bool on_east_div = y == 49 && x >= 57 && x <= 75;
            if( on_outer || on_west_div || on_east_div ) {
                here.ter_set( pt, ter_concrete_wall );
            } else {
                here.ter_set( pt, ter_floor_tile );
            }
        }
    }
    here.ter_set( tripoint_bub_ms( 43, 50, 0 ), ter_door_closed );
    here.ter_set( tripoint_bub_ms( 64, 49, 0 ), ter_door_closed );
}

std::vector<npc *> populate_refugee_compound( const bool spawn_monsters,
        const bool half_sleeping )
{
    static constexpr std::array<const char *, 28> templates = {{
            "guard", "night_guard", "evac_guard1", "evac_guard2",
            "evac_guard3", "old_guard_rep", "free_merchants_merchant", "evac_broker",
            "refugee_JennyForcette", "refugee_StanBorichenko",
            "refugee_BorisBorichenko", "refugee_DanaNunez",
            "refugee_PabloNunez", "refugee_AleeshaSeward",
            "refugee_GuneetSingh", "refugee_MandeepSingh",
            "refugee_MangalpreetSingh", "refugee_JohnClemens",
            "refugee_DracoDune", "refugee_VanessaToby",
            "refugee_AlonsoLautrec", "refugee_UyenTran",
            "refugee_FatimaalJadir", "refugee_RhyzaeaJohnny",
            "refugee_beggar1", "refugee_beggar2",
            "refugee_beggar3", "refugee_beggar4"
        }
    };
    static constexpr std::array<int, 7> xs = {{ 46, 50, 54, 59, 63, 67, 71 }};
    static constexpr std::array<int, 7> ys = {{ 38, 42, 46, 52, 57, 61, 66 }};

    std::vector<point_bub_ms> slots;
    slots.reserve( kCompoundNpcCount );
    for( const int y : ys ) {
        for( const int x : xs ) {
            if( static_cast<int>( slots.size() ) >= kCompoundNpcCount ) {
                break;
            }
            slots.emplace_back( x, y );
        }
    }

    std::vector<npc *> npcs;
    npcs.reserve( kCompoundNpcCount );
    for( int i = 0; i < kCompoundNpcCount; ++i ) {
        const std::string tpl_id = templates[static_cast<std::size_t>( i ) % templates.size()];
        npc &guy = spawn_npc( slots[static_cast<std::size_t>( i )], tpl_id );
        guy.clear_effects();
        guy.set_hunger( 0 );
        guy.set_thirst( 0 );
        guy.set_sleepiness( 0 );
        guy.set_pain( 0 );
        guy.set_stored_kcal( guy.get_healthy_kcal() );
        guy.set_all_parts_temp_conv( BODYTEMP_NORM );
        guy.set_all_parts_temp_cur( BODYTEMP_NORM );
        guy.set_attitude( NPCATT_NULL );
        if( tpl_id == "free_merchants_merchant" || tpl_id == "evac_broker" ) {
            guy.set_mission( NPC_MISSION_SHOPKEEP );
        } else if( tpl_id == "guard" || tpl_id == "night_guard" ||
                   tpl_id == "evac_guard1" || tpl_id == "evac_guard2" ||
                   tpl_id == "evac_guard3" || tpl_id == "old_guard_rep" ) {
            guy.set_mission( NPC_MISSION_GUARD );
        } else {
            guy.set_mission( NPC_MISSION_SHELTER );
        }
        guy.guard_pos = guy.pos_abs();
        guy.set_ai_guard_pos( guy.pos_abs() );
        guy.set_moves( 0 );
        if( i % 5 == 1 ) {
            guy.set_fac( fac_old_guard );
        } else {
            guy.set_fac( fac_free_merchants );
        }
        if( half_sleeping && ( i % 2 == 1 ) ) {
            guy.set_sleepiness( 400 );
            guy.fall_asleep( 4_hours );
        }
        npcs.push_back( &guy );
    }

    if( spawn_monsters ) {
        for( int m = 0; m < kOutsideMonsterCount; ++m ) {
            const int x = ( m % 2 == 0 ) ? 24 : 86;
            const int y = 38 + ( m / 2 ) * 4;
            monster &z = spawn_test_monster( "mon_zombie", tripoint_bub_ms( x, y, 0 ) );
            z.set_moves( 0 );
        }
    }
    return npcs;
}

void prepare_player_for_wait( const tripoint_bub_ms &pos, const bool sleeping )
{
    avatar &u = get_avatar();
    clear_avatar();
    u.setpos( get_map(), pos );
    u.set_hunger( 0 );
    u.set_thirst( 0 );
    u.set_sleepiness( sleeping ? 300 : 0 );
    u.set_pain( 0 );
    u.set_stored_kcal( u.get_healthy_kcal() );
    u.set_all_parts_temp_conv( BODYTEMP_NORM );
    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    if( sleeping ) {
        u.fall_asleep( 4_hours );
    }
    u.set_moves( 0 );
}

std::string format_quantiles( const WaitStats &st )
{
    std::ostringstream os;
    os << std::fixed << std::setprecision( 3 )
       << "avg=" << st.avg_ms << "ms p50=" << st.p50_ms
       << "ms p95=" << st.p95_ms << "ms p99=" << st.p99_ms
       << "ms max=" << st.max_ms << "ms";
    return os.str();
}

void clear_all_z_map()
{
    map &here = get_map();
    clear_map_without_vision( here.min_z(), here.max_z() );
    ccb::domains::maps::update_submaps_with_active_items( here );
}

std::pair<WaitStats, std::uint64_t> run_wait_scenario(
    const bool inside_los, const bool spawn_monsters, const bool half_sleeping, const int turns )
{
    clear_npcs();
    g->clear_zombies();
    clear_vehicles();
    clear_all_z_map();
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    set_time( calendar::turn_zero + 12_hours );
    rng_set_engine_seed( 1169u );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }

    map &here = get_map();
    build_refugee_compound_map( here );
    const tripoint_bub_ms player_pos = inside_los ? tripoint_bub_ms( 56, 52, 0 )
                                       : tripoint_bub_ms( 38, 50, 0 );
    prepare_player_for_wait( player_pos, half_sleeping );
    const std::vector<npc *> npcs = populate_refugee_compound( spawn_monsters, half_sleeping );
    REQUIRE( static_cast<int>( npcs.size() ) == kCompoundNpcCount );

    ccb::domains::maps::build_map_cache( here, 0, false );
    here.update_visibility_cache( 0 );
    rng_set_engine_seed( 1169u );

    // Warm one turn cleanly so first-turn lazy init doesn't skew steady-state wait metrics.
    get_avatar().set_moves( 0 );
    ccb::domains::game::step_headless_turn( g->runtime(), false );

    std::vector<double> turn_ms;
    turn_ms.reserve( static_cast<std::size_t>( turns ) );
    for( int t = 0; t < turns; ++t ) {
        avatar &u = get_avatar();
        u.set_moves( 0 );
        u.set_hunger( 0 );
        u.set_thirst( 0 );
        if( half_sleeping && !u.in_sleep_state() ) {
            u.set_sleepiness( 300 );
            u.fall_asleep( 4_hours );
        }
        const auto t0 = std::chrono::steady_clock::now();
        ccb::domains::game::step_headless_turn( g->runtime(), false );
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - t0 ).count();
        turn_ms.push_back( ms );
    }

    const WaitStats st = summarize_samples( std::move( turn_ms ) );
    const std::uint64_t digest = compute_npc_world_digest();
    return { st, digest };
}

struct DeterminismSnapshot {
    character_id next_npc_id;
    int next_mission_id = 1;
    std::int64_t next_item_uid = 1;
    std::int64_t next_monster_uid = 1;
    std::int64_t next_vehicle_uid = 1;
    std::int64_t next_construction_uid = 1;
    global_variables::impl_t global_values;
};

DeterminismSnapshot capture_determinism_snapshot()
{
    DeterminismSnapshot snap;
    snap.next_npc_id = g->sim_world().next_npc_id;
    snap.next_mission_id = g->sim_world().next_mission_id;
    snap.next_item_uid = g->runtime().next_item_uid();
    snap.next_monster_uid = g->runtime().next_monster_uid();
    snap.next_vehicle_uid = g->runtime().next_vehicle_uid();
    snap.next_construction_uid = g->runtime().next_construction_uid();
    snap.global_values = g->runtime().global_vars()->get_global_values();
    return snap;
}

void reset_determinism_state( const DeterminismSnapshot &snap )
{
    clear_npcs();
    g->sim_world().next_npc_id = snap.next_npc_id;
    g->sim_world().next_mission_id = snap.next_mission_id;
    g->runtime().set_next_item_uid( snap.next_item_uid );
    g->runtime().set_next_monster_uid( snap.next_monster_uid );
    g->runtime().set_next_vehicle_uid( snap.next_vehicle_uid );
    g->runtime().set_next_construction_uid( snap.next_construction_uid );
    g->runtime().global_vars()->get_global_values() = snap.global_values;
    g->sim_world().timed_events = timed_event_manager();
    g->sim_world().unique_npcs.clear();
    ccb::domains::character::clear_turn_tasks( get_avatar() );
    g->runtime().transient_state().mon_info_previous_turn = -1;
    g->runtime().transient_state().current_winddir = 1000;
    g->runtime().transient_state().chargen_outfit_gender = true;
    if( g->runtime().item_wakeups() != nullptr ) {
        g->runtime().item_wakeups()->clear();
    }
    g->sim_world().turnssincelastmon = 0_turns;
    g->sim_world().mostseen = 0;
    get_avatar().setpos( get_map(), tripoint_bub_ms( 56, 52, 0 ) );
    // Seed RNG before weather reset so weather_id / winddirection / sight_penalty start identically.
    rng_set_engine_seed( 1169u );
    weather_manager &wm = get_weather();
    wm.on_game_start();
    wm.weather_id = WEATHER_NULL;
    wm.weather_override = WEATHER_CLEAR;
    wm.climate_origin.reset();
    wm.climate_precipitation_mm_per_hour.reset();
    wm.clear_temp_cache();
    wm.snow_depth_map.clear();
    wm.ground_temperature_cache.clear();
    wm.forced_temperature = 20_C;
    wm.windspeed = 0;
    set_time( calendar::turn_zero + 12_hours );
    rng_set_engine_seed( 1169u );
    wm.set_nextweather( calendar::turn_zero + 12_hours );
    g->reset_light_level();
    get_scent().reset();
}

double measure_empty_turn_median_ms( const int turns )
{
    clear_npcs();
    g->clear_zombies();
    clear_vehicles();
    clear_all_z_map();
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    set_time( calendar::turn_zero + 12_hours );
    rng_set_engine_seed( 1169u );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
    map &here = get_map();
    build_refugee_compound_map( here );
    prepare_player_for_wait( tripoint_bub_ms( 38, 50, 0 ), false );
    ccb::domains::maps::build_map_cache( here, 0, false );
    here.update_visibility_cache( 0 );
    get_avatar().set_moves( 0 );
    ccb::domains::game::step_headless_turn( g->runtime(), false );

    std::vector<double> samples;
    samples.reserve( static_cast<std::size_t>( turns ) );
    for( int t = 0; t < turns; ++t ) {
        get_avatar().set_moves( 0 );
        const auto t0 = std::chrono::steady_clock::now();
        ccb::domains::game::step_headless_turn( g->runtime(), false );
        samples.push_back( std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - t0 ).count() );
    }
    return summarize_samples( std::move( samples ) ).p50_ms;
}

} // namespace

TEST_CASE( "dense_npc_refugee_wait_benchmark", "[.][npc][perf][bench]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
    const restore_on_out_of_scope restore_wind( get_weather().windspeed );
    const restore_on_out_of_scope restore_weather_override( get_weather().weather_override );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        sounds::reset_sounds( g->runtime() );
        sounds::reset_markers( g->runtime() );
        clear_npcs();
        g->clear_zombies();
        clear_vehicles();
        clear_avatar();
        clear_all_z_map();
    } );

    const int turns = configured_bench_turns();
    const double empty_p50_ms = measure_empty_turn_median_ms( std::min( turns, 150 ) );

    const auto [out_stats, out_digest] = run_wait_scenario( false, true, false, turns );
    const auto [in_stats, in_digest] = run_wait_scenario( true, true, false, turns );
    const auto [sleep_stats, sleep_digest] = run_wait_scenario( false, true, true, turns );
    const auto [npc_only_stats, npc_only_digest] = run_wait_scenario( false, false, false, turns );

    const double npc_only_net_p50 = std::max( 0.0, npc_only_stats.p50_ms - empty_p50_ms );
    const double us_per_npc = npc_only_net_p50 * 1000.0 / static_cast<double>( kCompoundNpcCount );

    std::ostringstream report;
    report << std::fixed << std::setprecision( 3 )
           << "\n[dense_npc_wait_bench turns=" << turns << " npcs=" << kCompoundNpcCount
           << " outside_monsters=" << kOutsideMonsterCount
           << " empty_p50=" << empty_p50_ms << "ms]\n"
           << "  outside_los_wait:    " << format_quantiles( out_stats )
           << " state_digest=0x" << std::hex << std::setw( 16 ) << std::setfill( '0' )
           << out_digest << std::dec << std::setfill( ' ' ) << "\n"
           << "  inside_los_wait:     " << format_quantiles( in_stats )
           << " state_digest=0x" << std::hex << std::setw( 16 ) << std::setfill( '0' )
           << in_digest << std::dec << std::setfill( ' ' ) << "\n"
           << "  mixed_sleeping_wait: " << format_quantiles( sleep_stats )
           << " state_digest=0x" << std::hex << std::setw( 16 ) << std::setfill( '0' )
           << sleep_digest << std::dec << std::setfill( ' ' ) << "\n"
           << "  npc_only_no_mon:     " << format_quantiles( npc_only_stats )
           << " net_p50=" << npc_only_net_p50 << "ms us_per_npc=" << us_per_npc
           << " state_digest=0x" << std::hex << std::setw( 16 ) << std::setfill( '0' )
           << npc_only_digest << std::dec << std::setfill( ' ' ) << "\n";
    WARN( report.str() );

    CHECK( out_stats.p50_ms >= 0.0 );
    CHECK( in_stats.p50_ms >= 0.0 );
    CHECK( sleep_stats.p50_ms >= 0.0 );
    CHECK( npc_only_stats.p50_ms >= 0.0 );
}

TEST_CASE( "dense_npc_perception_invalidation_and_determinism", "[npc][ai][regression]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
    const restore_on_out_of_scope restore_wind( get_weather().windspeed );
    const restore_on_out_of_scope restore_weather_override( get_weather().weather_override );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        sounds::reset_sounds( g->runtime() );
        sounds::reset_markers( g->runtime() );
        clear_npcs();
        g->clear_zombies();
        clear_vehicles();
        clear_avatar();
        clear_all_z_map();
    } );

    SECTION( "calm turn cache invalidates on LOS breach, hostile NPC, fire, explosive, light, friend loss" ) {
        clear_npcs();
        g->clear_zombies();
        clear_vehicles();
        clear_all_z_map();
        sounds::reset_sounds( g->runtime() );
        sounds::reset_markers( g->runtime() );
        set_time( calendar::turn_zero + 12_hours );
        rng_set_engine_seed( 1169u );
        get_weather().forced_temperature = 20_C;
        get_weather().windspeed = 0;
        g->sim_world().safe_mode = SAFE_MODE_OFF;
        g->sim_world().new_game = false;
        if( !g->sim_world().gamemode ) {
            g->sim_world().gamemode = std::make_unique<special_game>();
        }

        map &here = get_map();
        build_refugee_compound_map( here );
        prepare_player_for_wait( tripoint_bub_ms( 38, 50, 0 ), false );
        const std::vector<npc *> npcs = populate_refugee_compound( false, false );
        REQUIRE( static_cast<int>( npcs.size() ) == kCompoundNpcCount );
        npc &observer = *npcs[0]; // (46, 38)
        npc &buddy = *npcs[1];    // (50, 38)
        const tripoint_bub_ms buddy_pos = buddy.pos_bub();

        ccb::domains::maps::build_map_cache( here, 0, false );
        here.update_visibility_cache( 0 );
        for( int i = 0; i < 3; ++i ) {
            get_avatar().set_moves( 0 );
            ccb::domains::game::step_headless_turn( g->runtime(), false );
        }
        REQUIRE( observer.is_safe() );
        REQUIRE( observer.get_ai_danger() == 0.0f );
        REQUIRE( !observer.get_cached_friends().empty() );

        // 1. Place monster just north of perimeter wall, initially unseen, then breach wall.
        const tripoint_bub_ms wall_tile( 46, 36, 0 );
        const tripoint_bub_ms mon_tile( 46, 35, 0 );
        monster &zed = spawn_test_monster( "mon_zombie_hulk", mon_tile );
        zed.set_moves( 0 );
        observer.set_moves( 100 );
        ccb::domains::maps::build_map_cache( here, 0, false );
        observer.regen_ai_cache();
        REQUIRE( observer.get_ai_danger() == 0.0f );

        here.ter_set( wall_tile, ter_door_open );
        ccb::domains::maps::build_map_cache( here, 0, false );
        observer.regen_ai_cache();
        CHECK( observer.get_ai_danger() > 0.0f );
        CHECK( observer.get_ai_target().lock().get() == &zed );

        here.ter_set( wall_tile, ter_concrete_wall );
        zed.die( &here, nullptr );
        g->cleanup_dead();
        ccb::domains::maps::build_map_cache( here, 0, false );
        observer.regen_ai_cache();
        CHECK( observer.get_ai_danger() == 0.0f );

        // 2. Flip nearby visible NPC to hostile faction ("hells_raiders" is KOS for free_merchants).
        const std::size_t baseline_friends = observer.get_cached_friends().size();
        buddy.set_fac( faction_id( "hells_raiders" ) );
        observer.regen_ai_cache();
        CHECK( observer.get_cached_friends().size() < baseline_friends );
        CHECK( observer.get_ai_danger() > 0.0f );
        buddy.set_fac( fac_old_guard );
        observer.regen_ai_cache();
        CHECK( observer.get_ai_danger() == 0.0f );
        CHECK( observer.get_cached_friends().size() == baseline_friends );

        // 3. Fire inside brazier ignored; uncontained fire triggers npc_fire_bad.
        const tripoint_bub_ms fire_tile = observer.pos_bub() + point::east;
        here.furn_set( fire_tile, furn_brazier );
        here.add_field( fire_tile, fd_fire, 2 );
        observer.regen_ai_cache();
        CHECK_FALSE( observer.has_effect( eff_npc_fire_bad ) );

        here.furn_set( fire_tile, furn_str_id::NULL_ID() );
        observer.regen_ai_cache();
        CHECK( observer.has_effect( eff_npc_fire_bad ) );
        here.delete_field( fire_tile, fd_fire );
        observer.remove_effect( eff_npc_fire_bad );
        observer.regen_ai_cache();

        // 4. Active explosive in blast radius triggers immediate escape move.
        const tripoint_bub_ms observer_pos = observer.pos_bub();
        item molotov( itype_molotov_lit );
        molotov.active = true;
        molotov.charges = 0;
        here.add_item_or_charges( observer_pos, molotov );
        ccb::domains::maps::update_submaps_with_active_items( here );
        observer.set_moves( 100 );
        observer.move();
        CHECK( observer.pos_bub() != observer_pos );
        observer.setpos( here, observer_pos );
        observer.path.clear();
        here.i_clear( observer_pos );
        ccb::domains::maps::update_submaps_with_active_items( here );
        observer.regen_ai_cache();

        // 5. Darkness disables sighting distant hostile NPC -> ai_danger drops to 0 immediately.
        buddy.set_fac( faction_id( "hells_raiders" ) );
        buddy.setpos( here, observer_pos + point( 12, 0 ) );
        observer.regen_ai_cache();
        REQUIRE( observer.sees( here, buddy ) );
        REQUIRE( observer.get_ai_danger() > 0.0f );

        set_time( calendar::turn_zero ); // midnight
        get_weather().update_weather();
        observer.regen_ai_cache();
        CHECK_FALSE( observer.sees( here, buddy ) );
        CHECK( observer.get_ai_danger() == 0.0f );

        set_time( calendar::turn_zero + 12_hours );
        buddy.setpos( here, buddy_pos );
        buddy.set_fac( fac_old_guard );
        get_weather().update_weather();
        observer.regen_ai_cache();
        CHECK( observer.sees( here, buddy ) );
        CHECK( observer.get_cached_friends().size() == baseline_friends );
    }

    SECTION( "same-seed 30-turn 45-NPC run is strictly deterministic" ) {
        clear_npcs();
        g->clear_zombies();
        clear_vehicles();
        clear_all_z_map();
        set_time( calendar::turn_zero + 12_hours );
        ccb::sim::scripting::IDomainScriptPort &script_port =
            ccb::sim::scripting::active_domain_script_port( &g->runtime() );
        if( script_port.is_enabled() ) {
            script_port.on_turn();
        }
        const DeterminismSnapshot snap = capture_determinism_snapshot();
        const on_out_of_scope restore_snap( [&snap]() {
            reset_determinism_state( snap );
        } );
        reset_determinism_state( snap );
        const auto [stats_a, digest_a] = run_wait_scenario( true, true, false, 30 );
        reset_determinism_state( snap );
        const auto [stats_b, digest_b] = run_wait_scenario( true, true, false, 30 );
        ( void )stats_a;
        ( void )stats_b;
        CHECK( digest_a == digest_b );
    }
}
