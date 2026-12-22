#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_lazy_z.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/mapgen_atlas_sites.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/systems/mapgendata.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"

static const pp_generator_id pp_generator_aftershock_ruin( "aftershock_ruin" );
static const pp_generator_id pp_generator_riot_damage( "riot_damage" );
static const pp_generator_id pp_generator_riot_damage_road( "riot_damage_road" );
static const ter_str_id ter_t_pseudo_phase( "t_pseudo_phase" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock( "t_rock" );

#define dbg(x) DebugLog((x),D_MAP_GEN) << __FILE__ << ":" << __LINE__ << ": "

static constexpr int MON_RADIUS = 3;

// Post-process generators (riot damage, aftershock ruin) moved to mapgen_post_process.cpp

namespace
{

void prepare_mapgen_canvas( map &m, const tripoint_abs_omt &p, const tripoint_abs_sm &p_sm_base,
                            const int mapsize, const bool save_results,
                            const std::optional<int> lazy_focus_z,
                            const bool replace_deferred,
                            std::vector<bool> &generated )
{
    ccb::domains::maps::prepare_mapgen_canvas_submaps(
        m, p, p_sm_base, mapsize, save_results, lazy_focus_z, replace_deferred,
        ter_t_rock.id(), ter_t_open_air.id(), generated );
}

double mapgen_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

struct MapgenDetailProbe {
    bool enabled = mapgen_slow_threshold_ms() > 0.0;
    std::chrono::steady_clock::time_point started =
        enabled ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    double prep_ms = 0.0;
    double z0_draw_ms = 0.0;
    double z0_pp_ms = 0.0;
    double other_z_ms = 0.0;
    double save_ms = 0.0;

    static std::chrono::steady_clock::time_point now_if( bool on ) {
        return on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    }

    static double ms_since( std::chrono::steady_clock::time_point t0 ) {
        return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t0 ).count();
    }

    void report( const ccb::sim::WorldRuntime *wr, const tripoint_abs_omt &p ) const {
        if( !enabled ) {
            return;
        }
        const double total_ms = ms_since( started );
        if( total_ms < 5.0 ) {
            return;
        }
        std::string ter_name = "unknown";
        if( wr != nullptr && wr->overmaps() != nullptr ) {
            ter_name = wr->overmaps()->ter_existing( { p.xy(), 0 } ).id().str();
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow mapgen_detail: omt=" << p.to_string()
                << " ter=" << ter_name
                << " total_ms=" << total_ms
                << " prep_ms=" << prep_ms
                << " z0_draw_ms=" << z0_draw_ms
                << " z0_pp_ms=" << z0_pp_ms
                << " other_z_ms=" << other_z_ms
                << " save_ms=" << save_ms;
    }
};

float compute_level_monster_density( overmapbuffer &omb, const tripoint_abs_omt &p,
                                     const int gridz, const oter_id &terrain_type )
{
    if( gridz != 0 && terrain_type->has_uniform_terrain() &&
        terrain_type->get_static_spawns().chance <= 0 &&
        ( terrain_type->get_extras().empty() || terrain_type->get_extras() == "none" ) ) {
        return 0.0f;
    }
    float density = 0.0f;
    for( int i = -MON_RADIUS; i <= MON_RADIUS; i++ ) {
        for( int j = -MON_RADIUS; j <= MON_RADIUS; j++ ) {
            density += omb.ter( { p.x() + i, p.y() + j, gridz } )->get_mondensity();
        }
    }
    return density / 100.0f;
}

void save_mapgen_overlays( map &m, const int gridz, const bool save_results,
                           const oter_id &terrain_type, const std::vector<bool> &generated,
                           std::vector<submap *> &saved_overlay )
{
    if( terrain_type->has_uniform_terrain() ) {
        return;
    }
    for( int gridx = 0; gridx <= 1; gridx++ ) {
        for( int gridy = 0; gridy <= 1; gridy++ ) {
            const size_t grid_pos = m.get_nonant( tripoint_rel_sm( gridx, gridy, gridz ) );
            if( ( !generated.at( grid_pos ) || !save_results ) &&
                !m.getsubmap( grid_pos )->is_uniform() ) {
                saved_overlay[gridx + gridy * 2] = m.getsubmap( grid_pos );
                m.setsubmap( grid_pos, new submap() );
            }
        }
    }
}

void merge_mapgen_overlays( map &m, const int gridz, std::vector<submap *> &saved_overlay )
{
    for( int gridx = 0; gridx <= 1; gridx++ ) {
        for( int gridy = 0; gridy <= 1; gridy++ ) {
            const size_t index = gridx + gridy * 2;
            if( saved_overlay.at( index ) != nullptr ) {
                const size_t grid_pos = m.get_nonant( tripoint_rel_sm( gridx, gridy, gridz ) );
                m.getsubmap( grid_pos )->merge_submaps( saved_overlay.at( index ), true );
                delete saved_overlay.at( index );
                saved_overlay[index] = nullptr;
            }
        }
    }
}

void finalize_generated_submaps(
    map &m, const tripoint_abs_omt &omt_p, const int mapsize,
    const std::vector<bool> &generated, const time_point &when,
    std::vector<std::unique_ptr<submap>> *const replaced_deferred_out )
{
    ccb::domains::maps::finalize_mapgen_generated_submaps(
        m, omt_p, mapsize, generated, when, replaced_deferred_out );
}

void apply_mapgen_extras_and_spawns( map &m, const tripoint_abs_omt &p, const int gridz,
                                     const oter_id &terrain_type, mapgendata &dat )
{
    ccb::sim::WorldRuntime *const wr = m.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const region_settings_map_extras &settings_mx =
        omb.get_settings( p ).get_settings_map_extras();
    const bool highway = north_america::active( wr ) && gridz == 0 &&
                         !omb.overmap_special_at( dat.pos() ) &&
                         north_america::wide_highway_at( wr, dat.pos().xy(),
                             dat.region.place_roads || dat.region.overmap_highway.has_value(),
                             dat.region.city_spec && dat.region.get_settings_city().city_size > 0 );
    const map_extra_collection_id extras( highway ? "road" : terrain_type->get_extras() );
    auto mx_iter = settings_mx.extras.find( extras );
    if( mx_iter != settings_mx.extras.end() ) {
        const map_extra_collection &this_ex = **mx_iter;
        map_extra_collection ex = this_ex.filtered_by( dat );
        if( this_ex.chance > 0 && ex.values.empty() && !this_ex.values.empty() ) {
            DebugLog( D_WARNING, D_MAP_GEN ) << "Overmap terrain " << terrain_type->get_type_id().str() <<
                                             " (extra type \"" << terrain_type->get_extras() <<
                                             "\") zlevel = " << p.z() <<
                                             " is out of range of all assigned map extras.  Skipping map extra generation.";
        } else if( ex.chance > 0 && ccb::sim::random::chance( m.world(),  ex.chance ) ) {
            map_extra_id *extra = ex.values.pick( ccb::sim::random::bits( m.world() ) );
            if( extra == nullptr ) {
                debugmsg( "failed to pick extra for type %s (ter = %s)", terrain_type->get_extras(),
                          terrain_type->get_type_id().str() );
            } else {
                MapExtras::apply_function( *extra, m, tripoint_abs_sm( m.abs_sub ) );
                north_america::shape_shoreline( dat );
            }
        }
    }

    const overmap_static_spawns &spawns = terrain_type->get_static_spawns();

    float spawn_density = 1.0f;
    if( MonsterGroupManager::is_animal( spawns.group ) ) {
        spawn_density = options_manager::get_option<float>(
                            wr != nullptr ? wr->options() : nullptr, "SPAWN_ANIMAL_DENSITY" );
    } else {
        spawn_density = options_manager::get_option<float>(
                            wr != nullptr ? wr->options() : nullptr, "SPAWN_DENSITY" );
    }

    float odds_after_density = spawns.chance * spawn_density;
    const float max_odds = 100 - ( 100 - spawns.chance ) / 2.0f;
    float density_multiplier = 1.0f;
    if( odds_after_density > max_odds ) {
        density_multiplier = 1.0f * odds_after_density / max_odds;
        odds_after_density = max_odds;
    }
    const int spawn_count = roll_remainder( m.world(),  density_multiplier );

    if( spawns.group && ccb::sim::random::ratio( m.world(),  odds_after_density, 100 ) ) {
        int pop = spawn_count * ccb::sim::random::range( m.world(),  spawns.population.min,
            spawns.population.max );
        for( ; pop > 0; pop-- ) {
            std::vector<MonsterGroupResult> spawn_details =
                MonsterGroupManager::GetResultFromGroup( spawns.group, &pop, nullptr, false, nullptr, false,
                    m.world() );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                if( !mgr.id ) {
                    continue;
                }
                if( const std::optional<tripoint_bub_ms> pt =
                        random_point_on_level( m, gridz, [&m]( const tripoint_bub_ms & n ) {
                    return m.passable_through( n );
                } ) ) {
                    const tripoint_bub_ms pnt = pt.value();
                    m.add_spawn( mgr, pnt );
                }
            }
        }
    }
}

std::vector<pp_sub_decision> *find_pp_gen_decisions(
    std::vector<pp_resolved_generator> *stored_decisions, const pp_generator_id &gen_id )
{
    if( !stored_decisions ) {
        return nullptr;
    }
    for( pp_resolved_generator &rg : *stored_decisions ) {
        if( rg.generator == gen_id ) {
            return &rg.sub_decisions;
        }
    }
    return nullptr;
}

void apply_mapgen_post_process( map &m, const tripoint_abs_omt &p, const int gridz,
                                mapgendata &dat, const bool save_results )
{
    const tripoint_abs_omt omt_point = { p.x(), p.y(), gridz };
    ccb::sim::WorldRuntime *const wr = m.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    oter_id omt = omb.ter( omt_point );
    std::vector<pp_resolved_generator> *stored_decisions =
        omb.pp_decisions( omt_point );
    bool riot_damaged = false;
    if( omt->has_flag( oter_flags::road ) && omb.is_in_city( omt_point ) ) {
        riot_damaged = pp_generator_riot_damage_road.obj().execute( m, omt_point, nullptr );
    } else if( !omt->get_post_process_generators().empty() ) {
        for( const pp_generator_id &gen_id : omt->get_post_process_generators() ) {
            std::vector<pp_sub_decision> *gen_decisions = find_pp_gen_decisions(
                    stored_decisions, gen_id );
            const bool affected = gen_id.obj().execute( m, omt_point, gen_decisions );
            if( gen_id == pp_generator_riot_damage || gen_id == pp_generator_riot_damage_road ) {
                riot_damaged |= affected;
            }
        }
    } else {
        if( omt->has_flag( oter_flags::pp_generate_riot_damage ) ) {
            riot_damaged = pp_generator_riot_damage.obj().execute( m, omt_point, nullptr );
        }
        if( omt->has_flag( oter_flags::pp_generate_ruined ) ) {
            pp_generator_aftershock_ruin.obj().execute( m, omt_point, nullptr );
        }
    }
    if( save_results && riot_damaged ) {
        omb.set_riot_damage( omt_point );
    }
    ccb::sim::scripting::domain_script_port( wr ).dispatch_mapgen_postprocess( dat );
    set_queued_points( *wr );
    north_america::shape_shoreline( dat );
}

bool is_water_column_type( const oter_type_str_id &type )
{
    static const oter_type_str_id oter_type_lake_water_cube( "lake_water_cube" );
    static const oter_type_str_id oter_type_ocean_water_cube( "ocean_water_cube" );
    static const oter_type_str_id oter_type_lake_bed( "lake_bed" );
    static const oter_type_str_id oter_type_ocean_bed( "ocean_bed" );
    static const oter_type_str_id oter_type_deep_rock( "deep_rock" );
    static const oter_type_str_id oter_type_rock( "rock" );
    return type == oter_type_lake_water_cube || type == oter_type_ocean_water_cube ||
           type == oter_type_lake_bed || type == oter_type_ocean_bed ||
           type == oter_type_deep_rock || type == oter_type_rock;
}

bool can_fast_skip_featureless_level( const ccb::sim::WorldRuntime *const wr,
                                      overmapbuffer &omb, const tripoint_abs_omt &p,
                                      const int gridz, const oter_id &terrain_type )
{
    if( gridz == 0 || !terrain_type->has_uniform_terrain() ) {
        return false;
    }
    const oter_type_str_id &type = terrain_type->get_type_id();
    static const oter_type_str_id oter_type_bridge( "bridge" );
    static const oter_type_str_id oter_type_atlas_raised_bridge_deck(
        "atlas_raised_bridge_deck" );
    if( gridz == 1 ) {
        if( type == oter_type_atlas_raised_bridge_deck ) {
            return false;
        }
        if( north_america::active( wr ) &&
            north_america::wide_highway_at( wr, p.xy(), true, true ) ) {
            return false;
        }
    } else if( gridz < 0 && ( type == oter_type_bridge || is_water_column_type( type ) ) ) {
        return false;
    }
    if( !terrain_type->get_post_process_generators().empty() ||
        terrain_type->has_flag( oter_flags::pp_generate_riot_damage ) ||
        terrain_type->has_flag( oter_flags::pp_generate_ruined ) ||
        ( terrain_type->has_flag( oter_flags::road ) &&
          omb.is_in_city( { p.xy(), gridz } ) ) ) {
        return false;
    }
    if( terrain_type->get_static_spawns().group ) {
        return false;
    }
    const region_settings_map_extras &settings_mx =
        omb.get_settings( p ).get_settings_map_extras();
    if( settings_mx.extras.find(
            map_extra_collection_id( terrain_type->get_extras() ) ) !=
        settings_mx.extras.end() ) {
        return false;
    }
    return !ccb::sim::scripting::domain_script_port( wr ).has_mapgen_postprocess_for(
               terrain_type.id().str(), gridz );
}

void generate_omt_level(
    map &m, ccb::sim::WorldRuntime *const wr, const tripoint_abs_omt &p,
    const tripoint_abs_sm &p_sm_base, const time_point &when, const bool save_results,
    const bool run_post_process, const std::optional<int> lazy_focus_z,
    const bool allow_defer, const std::vector<bool> &generated,
    std::vector<submap *> &saved_overlay, std::vector<int> &deferred_z_levels,
    MapgenDetailProbe &probe )
{
    const int gridz = p_sm_base.z();
    m.set_abs_sub( p_sm_base );

    const bool any_missing = !generated.at( m.get_nonant( tripoint_rel_sm{ point_rel_sm::zero, gridz } ) ) ||
                             !generated.at( m.get_nonant( tripoint_rel_sm{ point_rel_sm::east, gridz } ) ) ||
                             !generated.at( m.get_nonant( tripoint_rel_sm{ point_rel_sm::south_east, gridz } ) ) ||
                             !generated.at( m.get_nonant( tripoint_rel_sm{ point_rel_sm::south, gridz } ) );

    if( save_results && !any_missing ) {
        return;
    }

    const auto z_t0 = probe.now_if( probe.enabled );
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const oter_id &terrain_type = omb.ter( tripoint_abs_omt( p.xy(), gridz ) );

    save_mapgen_overlays( m, gridz, save_results, terrain_type, generated, saved_overlay );

    if( ( any_missing || !save_results ) &&
        can_fast_skip_featureless_level( wr, omb, p, gridz, terrain_type ) ) {
        if( gridz < 0 && north_america::active( wr ) ) {
            north_america::place_native_underground_soil_uniform( m, p.xy(), gridz );
        }
        if( probe.enabled ) {
            probe.other_z_ms += probe.ms_since( z_t0 );
        }
        return;
    }
    if( allow_defer && save_results && lazy_focus_z.has_value() &&
        ccb::domains::maps::can_defer_omt_z_level( gridz, *lazy_focus_z, terrain_type ) &&
        ( gridz > *lazy_focus_z || ccb::domains::maps::all_omt_submaps_uniform( m, gridz ) ) ) {
        ccb::domains::maps::mark_omt_level_deferred_proxy(
            m, gridz, when, ( gridz < 0 ? ter_t_rock : ter_t_open_air ).id() );
        deferred_z_levels.push_back( gridz );
        if( probe.enabled ) {
            probe.other_z_ms += probe.ms_since( z_t0 );
        }
        return;
    }

    const float density = compute_level_monster_density( omb, p, gridz, terrain_type );
    mapgendata dat( { p.xy(), gridz }, m, density, when, nullptr );
    if( any_missing || !save_results ) {
        if( !terrain_type->has_uniform_terrain() ) {
            ccb::domains::maps::draw_map( m, dat );
        } else if( !north_america::draw_mapped_road( dat ) ) {
            north_america::shape_shoreline( dat );
            north_america::place_native_soil( dat );
            north_america::grade_water_column( dat );
        }
    }
    if( probe.enabled && gridz == 0 ) {
        probe.z0_draw_ms = probe.ms_since( z_t0 );
    }

    merge_mapgen_overlays( m, gridz, saved_overlay );

    const auto pp_t0 = probe.now_if( probe.enabled && gridz == 0 );
    if( any_missing || !save_results ) {
        apply_mapgen_extras_and_spawns( m, p, gridz, terrain_type, dat );
        if( run_post_process ) {
            apply_mapgen_post_process( m, p, gridz, dat, save_results );
        }
    }
    if( probe.enabled ) {
        if( gridz == 0 ) {
            probe.z0_pp_ms = probe.ms_since( pp_t0 );
        } else {
            probe.other_z_ms += probe.ms_since( z_t0 );
        }
    }
}

} // namespace

// Assumptions:
// - The map supplied is empty, i.e. no grid entries are in use
// - The map supports Z levels.
void map::generate( const tripoint_abs_omt &p, const time_point &when, bool save_results,
                    bool run_post_process, std::optional<int> lazy_focus_z,
                    std::vector<std::unique_ptr<submap>> *replaced_deferred_out )
{
    MapgenDetailProbe probe;
    ccb::sim::WorldRuntime *const wr = world();
    const north_america::scoped_regional_loot loot( wr, project_to<coords::ms>( p.xy() ) +
            point( SEEX, SEEY ) );
    dbg( D_INFO ) << "map::generate( world[" << wr << "], p[" << p << "], "
                     "when[" << to_string( wr, when ) << "] )";
    restore_on_out_of_scope generation_mode( cache_state_.mapgen_in_progress );
    cache_state_.mapgen_in_progress = true;

    const tripoint_abs_sm p_sm_base = project_to<coords::sm>( p );
    std::vector<bool> generated;
    generated.resize( grid_view_.mapsize() * grid_view_.mapsize() * OVERMAP_LAYERS );

    const auto prep_t0 = probe.now_if( probe.enabled );
    prepare_mapgen_canvas( *this, p, p_sm_base, grid_view_.mapsize(), save_results,
                           lazy_focus_z, replaced_deferred_out != nullptr, generated );
    if( probe.enabled ) {
        probe.prep_ms = probe.ms_since( prep_t0 );
    }

    std::vector<submap *> saved_overlay( 4, nullptr );
    std::vector<int> deferred_z_levels;
    const bool allow_defer = replaced_deferred_out == nullptr;

    for( int gridz = OVERMAP_HEIGHT; gridz >= -OVERMAP_DEPTH; gridz-- ) {
        generate_omt_level( *this, wr, p, { p_sm_base.xy(), gridz }, when, save_results,
                            run_post_process, lazy_focus_z, allow_defer, generated,
                            saved_overlay, deferred_z_levels, probe );
    }
    if( save_results && lazy_focus_z.has_value() && allow_defer && !deferred_z_levels.empty() ) {
        for( const int upper_z : { *lazy_focus_z, *lazy_focus_z + 1 } ) {
            const int below_z = upper_z - 1;
            if( std::find( deferred_z_levels.begin(), deferred_z_levels.end(), below_z ) !=
                deferred_z_levels.end() &&
                ccb::domains::maps::omt_level_has_open_floor( *this, upper_z ) ) {
                for( int gx = 0; gx <= 1; ++gx ) {
                    for( int gy = 0; gy <= 1; ++gy ) {
                        getsubmap( get_nonant( tripoint_rel_sm{ gx, gy, below_z } ) )->clear_deferred_mapgen();
                    }
                }
                generate_omt_level( *this, wr, p, { p_sm_base.xy(), below_z }, when, save_results,
                                    run_post_process, lazy_focus_z, false, generated,
                                    saved_overlay, deferred_z_levels, probe );
            }
        }
    }

    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const weather_generator &wgen = wr->weather()->get_cur_weather_gen();
    if( abs_sub.z() >= 0 ) {
        for( int i = 0; i < grid_view_.mapsize(); i++ ) {
            for( int j = 0; j < grid_view_.mapsize(); j++ ) {
                const tripoint_bub_ms pt( i, j, abs_sub.z() );
                ccb::domains::maps::temp_based_phase_change_at( *this, pt, wgen );
            }
        }
    }

    if( save_results ) {
        const auto save_t0 = probe.now_if( probe.enabled );
        finalize_generated_submaps( *this, p, grid_view_.mapsize(), generated, when,
                                    replaced_deferred_out );
        if( probe.enabled ) {
            probe.save_ms = probe.ms_since( save_t0 );
        }
    }

    set_abs_sub( p_sm_base );
    probe.report( wr, p );
}

namespace
{
class spawn_data_ammo_reader : public generic_typed_reader<spawn_data_ammo_reader>
{
    public:
        std::pair<itype_id, jmapgen_int> get_next( const JsonValue &jv ) const {
            if( !jv.test_object() ) {
                jv.throw_error( "Invalid format" );
            }
            JsonObject jo = jv.get_object();
            return std::pair<itype_id, jmapgen_int> { jo.get_string( "ammo_id" ), jmapgen_int( jo, "qty" ) };
        }
};

class spawn_data_patrol_reader : public generic_typed_reader<spawn_data_patrol_reader>
{
    public:
        point_rel_ms get_next( const JsonValue &jv ) const {
            if( !jv.test_object() ) {
                jv.throw_error( "Invalid format" );
            }
            JsonObject jo = jv.get_object();
            jmapgen_int ptx( jo, "x" );
            jmapgen_int pty( jo, "y" );
            return point_rel_ms( ptx.get(), pty.get() );
        }
};
} // namespace

void spawn_data::deserialize( const JsonObject &jo )
{
    optional( jo, false, "ammo", ammo, spawn_data_ammo_reader{} );
    optional( jo, false, "patrol", patrol_points_rel_ms, spawn_data_patrol_reader{} );
}

void map::delete_unmerged_submaps()
{
    tripoint_abs_sm sm_base = get_abs_sub();

    for( size_t index = 0; index < grid_view_.raw_grid().size(); index++ ) {
        tripoint offset;
        const int ix = static_cast<int>( index );

        if( grid_view_.zlevels() ) {
            offset = { ( ix / OVERMAP_LAYERS ) % grid_view_.mapsize(), ix / OVERMAP_LAYERS / grid_view_.mapsize(), ix % OVERMAP_LAYERS - OVERMAP_DEPTH };
        } else {
            offset = { ix % grid_view_.mapsize(), ix / grid_view_.mapsize(), sm_base.z()};
        }

        if( grid_view_.raw_grid()[index] != nullptr &&
            submaps().lookup_submap( sm_base.xy() + offset ) != grid_view_.raw_grid()[index] ) {
            delete grid_view_.raw_grid()[index];
            grid_view_.raw_grid()[index] = nullptr;
        }
    }
}

void mapgen_function_builtin::generate( mapgendata &mgd )
{
    ( *fptr )( mgd );
}

void ccb::domains::maps::temp_based_phase_change_at( map &map_self,  const tripoint_bub_ms &p,
        const weather_generator &wgen )
{
    const bool has_original = ccb::domains::maps::has_original_terrain_at( map_self,  p );
    if( has_original ) {
        const ter_id orig_id = ccb::domains::maps::get_original_terrain_at( map_self,  p );
        map_self.ter_set( p, orig_id );
    }
    const ter_id current = map_self.ter( p );
    const ter_t &cur_ter = current.obj();
    if( cur_ter.phase_method.empty() && !has_original ) {
        return;
    }
    const ter_str_id cur_id = current.id();
    units::temperature standard = 0_K;
    if( cur_ter.phase_method == "water_freeze" ) {
        const tripoint_abs_ms abs_p = map_self.get_abs( p );
        const auto climate = wgen.climate_at( map_self.world(), abs_p );
        ccb::sim::WorldRuntime *const wr = map_self.world();
        cata_assert( wr != nullptr );
        unsigned seed = static_cast<unsigned>( ccb::domains::game::get_seed( *wr ) ) ^
                        static_cast<unsigned>( abs_p.x() * 1103515245u + abs_p.y() );
        units::temperature sum = 0_K;
        for( int d = 0; d < 10; d++ ) {
            time_point base_date = calendar::now( map_self.world() ) - ( d + 1 ) * 1_days;
            const time_duration time_of_day = ( base_date - calendar::turn_zero ) % 1_days;
            const time_point t = base_date - time_of_day + 8_hours;
            sum += wgen.get_weather_temperature( abs_p, t, seed, &climate, wr );
        }
        standard = sum / 10.0;
    } else {
        return;
    }

    auto apply_phase_thresholds = [&]( const ter_t & tt, const ter_str_id & base_id ) -> ter_str_id {
        if( tt.phase_targets.empty() )
        {
            return ter_t_pseudo_phase;
        }
        const size_t targ_n = tt.phase_targets.size();
        const size_t temp_n = tt.phase_temps.size();
        if( temp_n + 1 != targ_n )
        {
            debugmsg( "ter %s: phase_targets and phase_temps length mismatch (expected temps == targets-1)",
                      base_id.str() );
            return ter_t_pseudo_phase;
        }
        std::vector<ter_str_id> targets;
        targets.reserve( targ_n );
        for( size_t i = 0; i < targ_n; ++i )
        {
            ter_str_id target = tt.phase_targets[i];
            if( target == ter_t_pseudo_phase ) {
                target = base_id;
            }
            targets.push_back( target );
        }

        if( standard < tt.phase_temps[0] )
        {
            return targets[0];
        }

        for( size_t i = 0; i + 1 < temp_n; ++i )
        {
            if( standard >= tt.phase_temps[i] && standard <= tt.phase_temps[i + 1] ) {
                return targets[i + 1];
            }
        }

        if( standard > tt.phase_temps.back() )
        {
            return targets.back();
        }

        return ter_t_pseudo_phase;
    };

    const ter_str_id chosen = apply_phase_thresholds( cur_ter, cur_id );
    if( chosen != ter_t_pseudo_phase && chosen != cur_id ) {
        map_self.ter_set( p, chosen );
        ccb::domains::maps::set_original_terrain_at( map_self,  p, cur_id.id() );
    }
}

void ccb::domains::maps::draw_map( map &map_self,  mapgendata &dat )
{
    const oter_id &terrain_type = dat.terrain_type();
    const std::string function_key = terrain_type->get_mapgen_id();

    if( !north_america::draw_mapped_road( dat ) &&
        !north_america::draw_native_habitat( dat ) &&
        !north_america::draw_regional_farm_field( dat ) &&
        !run_mapgen_func( function_key, dat ) &&
        !ccb::sim::scripting::domain_script_port( map_self.world() ).dispatch_mapgen_generate( dat ) ) {
        debugmsg( "Error: tried to generate map for omtype %s, \"%s\" (id_mapgen %s)",
                  terrain_type.id().c_str(), terrain_type->get_name( om_vision_level::full ), function_key.c_str() );
        const oter_id &default_oter = dat.region.default_oter[OVERMAP_DEPTH +
            std::clamp( dat.zlevel(), -OVERMAP_DEPTH, OVERMAP_HEIGHT )].id();
        if( terrain_type == default_oter || !run_mapgen_func( default_oter->get_mapgen_id(), dat ) ) {
            fill_background( ( &map_self ), ccb::internal::mapgen_split::ter_t_grass );
        }
    }

    resolve_regional_terrain_and_furniture( dat );
    north_america::place_wide_highway_surface( dat );
    ccb::internal::mapgen_split::dress_atlas_site( dat, function_key );
    north_america::place_native_vegetation( dat );
    north_america::place_native_farm_cover( dat );
    north_america::shape_shoreline( dat );
    north_america::place_native_soil( dat );
    north_america::grade_generated_surface( dat );
    north_america::grade_water_column( dat );
    north_america::grade_water_crossing( dat );
    north_america::connect_wide_road_driveways( dat );
    ccb::internal::mapgen_split::place_atlas_hvac( dat, function_key );
    map_self.try_place_keys_for_house_area( dat.pos() );
}

void debug_palettes::debug_view_all_palettes()
{
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Viewing all palettes" );
    std::vector<palette_id> all_palettes = ccb::internal::mapgen_split::get_all_palette_ids();
    std::sort( all_palettes.begin(), all_palettes.end(), [](
                   const palette_id & lhs, const palette_id & rhs ) {
        return localized_compare( lhs.str(), rhs.str() );
    } );
    std::vector<ccb::sim::prompts::PromptMenuOption> palette_opts;
    palette_opts.reserve( all_palettes.size() );
    for( const palette_id &some_palette : all_palettes ) {
        palette_opts.push_back( {
            static_cast<int>( palette_opts.size() ), some_palette.str(), some_palette.str(), true, -1
        } );
    }
    const int index_num = ccb::sim::prompts::choose_gameplay_menu(
                              "mapgen::debug_view_all_palettes", cfg, palette_opts );
    if( index_num < 0 || static_cast<size_t>( index_num ) >= all_palettes.size() ) {
        return;
    }

    const mapgen_palette &actual_palette = mapgen_palette::get( all_palettes[index_num] );
    std::vector<map_key> symbols_list;
    for( const auto &placing : actual_palette.format_placings ) {
        symbols_list.push_back( placing.first );
    }

    std::sort( symbols_list.begin(), symbols_list.end(), [](
                   const map_key & lhs, const map_key & rhs ) {
        return localized_compare( lhs.str, rhs.str );
    } );

    ccb::sim::prompts::PromptMenuConfig sym_cfg;
    sym_cfg.title = string_format( "Viewing palette '%s'  ",
                                   all_palettes[index_num].c_str() );
    std::vector<ccb::sim::prompts::PromptMenuOption> sym_opts;
    sym_opts.reserve( symbols_list.size() );
    for( const map_key &something : symbols_list ) {
        ccb::sim::prompts::PromptMenuOption opt;
        opt.retval = 0;
        opt.id = something.str;
        opt.label = something.str;
        opt.use_empty_input_event = true;
        sym_opts.push_back( std::move( opt ) );
    }

    ccb::sim::prompts::choose_gameplay_menu(
        "mapgen::debug_view_palette_symbols", sym_cfg, sym_opts );

    debug_palettes::debug_view_all_palettes();
}
