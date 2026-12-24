#include "domains/savegame/savegame.h"
#include "domains/savegame/savegame_overmap_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/creatures/mongroup.h"
#include "domains/npc/npc.h"
#include "domains/savegame/savegame_stream_internal.h"
#include "domains/systems/calendar.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_out_tuples.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/opaque_sync.h"

namespace
{

constexpr std::size_t kOvermapBaseReserveBytes = 512U * 1024U;
constexpr std::size_t kBytesPerCityTile = 10U;
constexpr std::size_t kBytesPerMapgenArgIndex = 20U;
constexpr std::size_t kBytesPerPpDecisionIndex = 20U;
constexpr std::size_t kBytesPerSpecialPlacement = 20U;
constexpr std::size_t kBytesPerPredecessor = 28U;
constexpr std::size_t kBytesPerJoinUsed = 40U;
constexpr std::size_t kBytesPerPpDecisionEntry = 80U;

void build_single_layer_cache( const map_layer &layer_z, std::string &z_out, bool &dirty )
{
    if( !dirty && !z_out.empty() ) {
        return;
    }
    z_out.clear();
    JsonOut sub( z_out, false );
    const auto &layer_terrain = layer_z.terrain;
    int count = 0;
    oter_id last_tertype( -1 );
    sub.start_array();
    for( int j = 0; j < OMAPY; j++ ) {
        // NOLINTNEXTLINE(modernize-loop-convert)
        for( int i = 0; i < OMAPX; i++ ) {
            const oter_id t = layer_terrain[i][j];
            if( t != last_tertype ) {
                if( count > 0 ) {
                    sub.write_string_int_pair( last_tertype.id().str(), count );
                }
                last_tertype = t;
                count = 1;
            } else {
                count++;
            }
        }
    }
    if( count > 0 ) {
        sub.write_string_int_pair( last_tertype.id().str(), count );
    }
    sub.end_array();
    dirty = false;
}

void build_map_data_cache( const std::array<map_layer, OVERMAP_LAYERS> &layer,
                           overmap_save_cache &cache )
{
    if( !cache.map_data_dirty && !cache.cached_map_data_json.empty() ) {
        return;
    }
    cache.cached_map_data_json.clear();
    JsonOut sub( cache.cached_map_data_json, false );
    sub.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        if( !layer[z].has_custom_map_data ) {
            continue;
        }
        const auto &map_cache = layer[z].map_cache;
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const std::shared_ptr<map_data_summary> &summary = map_cache[x][y];
                if( summary->placeholder ) {
                    continue;
                }
                const tripoint_om_omt entry_location( x, y, z - OVERMAP_HEIGHT );
                sub.write_tripoint_array( entry_location.x(), entry_location.y(),
                                          entry_location.z() );
                sub.write( base64_encode_bitset( summary->passable ) );
            }
        }
    }
    sub.end_array();
    cache.map_data_dirty = false;
}

void serialize_overmap_layers_and_map_data(
    JsonOut &json, const std::array<map_layer, OVERMAP_LAYERS> &layer,
    overmap_save_cache &cache )
{
    if( cache.layers_dirty || cache.cached_layers_json.empty() ) {
        std::size_t total_layers_bytes = 32U;
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            build_single_layer_cache( layer[z], cache.cached_layer_json[z],
                                      cache.layer_terrain_dirty[z] );
            total_layers_bytes += cache.cached_layer_json[z].size() + 2U;
        }

        cache.cached_layers_json.clear();
        cache.cached_layers_json.reserve( total_layers_bytes );
        cache.cached_layers_json.push_back( '[' );
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            if( z > 0 ) {
                cache.cached_layers_json.push_back( ',' );
            }
            cache.cached_layers_json.append( cache.cached_layer_json[z] );
            cache.cached_layers_json.push_back( '\n' );
        }
        cache.cached_layers_json.push_back( ']' );
        cache.layers_dirty = false;
    }

    build_map_data_cache( layer, cache );

    json.member( "layers" );
    json.write_raw_value( cache.cached_layers_json );

    json.member( "map_data" );
    json.write_raw_value( cache.cached_map_data_json );
}

template<typename Fn>
void write_tracked_dynamic_member(
    std::string &out,
    JsonOut &json,
    ccb::internal::overmap_save_split::dynamic_digest_accumulator &dyn_acc,
    const char *const name,
    Fn &&write_fn )
{
    json.member( name );
    const std::size_t val_start = out.size();
    write_fn();
    dyn_acc.feed_slice( out, val_start );
    json.write_raw_newline();
}

void build_city_tiles_cache(
    const std::unordered_set<point_om_omt> &city_tiles,
    overmap_save_cache &cache )
{
    if( !cache.city_tiles_dirty && !cache.cached_city_tiles_json.empty() ) {
        return;
    }
    cache.cached_city_tiles_json.clear();
    cache.cached_city_tiles_json.reserve( city_tiles.size() * kBytesPerCityTile + 16U );
    JsonOut sub( cache.cached_city_tiles_json, false );
    sub.start_array();
    for( const point_om_omt &pt : city_tiles ) {
        sub.write_point_array( pt.x(), pt.y() );
    }
    sub.end_array();
    cache.city_tiles_dirty = false;
}

void serialize_overmap_geography_and_radios(
    std::string &out,
    JsonOut &json,
    ccb::internal::overmap_save_split::dynamic_digest_accumulator &dyn_acc,
    const std::vector<city> &cities,
    const std::unordered_set<point_om_omt> &city_tiles,
    const std::vector<overmap_river_node> &rivers,
    const std::array<tripoint_om_omt, 4> &highway_connections,
    const std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt>> &connections_out,
    const std::vector<radio_tower> &radios,
    overmap_save_cache &cache )
{
    namespace omsg = ccb::internal::overmap_save_split;
    write_tracked_dynamic_member( out, json, dyn_acc, "cities", [&]() {
        omsg::write_overmap_cities_value( json, cities );
    } );

    build_city_tiles_cache( city_tiles, cache );
    json.member( "city_tiles" );
    json.write_raw_value( cache.cached_city_tiles_json );

    write_tracked_dynamic_member( out, json, dyn_acc, "rivers", [&]() {
        omsg::write_overmap_rivers_value( json, rivers );
    } );
    write_tracked_dynamic_member( out, json, dyn_acc, "highway_connections", [&]() {
        json.write( highway_connections );
    } );
    write_tracked_dynamic_member( out, json, dyn_acc, "connections_out", [&]() {
        json.write( connections_out );
    } );
    write_tracked_dynamic_member( out, json, dyn_acc, "radios", [&]() {
        omsg::write_overmap_radios_value( json, radios );
    } );
}

void serialize_overmap_entities_and_specials(
    std::string &out,
    JsonOut &json,
    ccb::internal::overmap_save_split::dynamic_digest_accumulator &dyn_acc,
    const horde_map &hordes,
    const std::map<int, om_vehicle> &vehicles,
    const std::unordered_map<tripoint_abs_omt, scent_trace> &scents,
    const std::vector<shared_ptr_fast<npc>> &npcs,
    const std::map<point_abs_omt, basecamp> &camps,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    const std::unordered_map<om_pos_dir, std::string> &joins_used,
    overmap_save_cache &cache )
{
    namespace omsg = ccb::internal::overmap_save_split;
    omsg::build_horde_map_cache( hordes, cache );
    json.member( "horde_map" );
    json.write_raw_value( cache.cached_horde_map_json );
    json.write_raw_newline();

    write_tracked_dynamic_member( out, json, dyn_acc, "tracked_vehicles", [&]() {
        omsg::write_overmap_tracked_vehicles_value( json, vehicles );
    } );
    write_tracked_dynamic_member( out, json, dyn_acc, "scent_traces", [&]() {
        omsg::write_overmap_scent_traces_value( json, scents );
    } );
    write_tracked_dynamic_member( out, json, dyn_acc, "npcs", [&]() {
        omsg::write_overmap_npcs_value( json, npcs );
    } );
    write_tracked_dynamic_member( out, json, dyn_acc, "camps", [&]() {
        omsg::write_overmap_camps_value( json, camps );
    } );

    omsg::build_specials_and_joins_cache( overmap_special_placements, joins_used, cache );

    json.member( "overmap_special_placements" );
    json.write_raw_value( cache.cached_specials_json );
    json.write_raw_newline();
}

int collect_dirty_static_tasks_impl(
    const overmap_save_cache &cache,
    std::array<int, 8> &dirty_tasks ) noexcept
{
    int dirty_count = 0;
    for( int band = 0; band < 3; ++band ) {
        const int z_begin = band * 7;
        const int z_end = std::min( band == 2 ? OVERMAP_LAYERS : z_begin + 7, OVERMAP_LAYERS );
        bool band_dirty = false;
        for( int z = z_begin; z < z_end; ++z ) {
            if( cache.layer_terrain_dirty[z] || cache.cached_layer_json[z].empty() ) {
                band_dirty = true;
                break;
            }
        }
        if( band_dirty ) {
            dirty_tasks[dirty_count++] = band;
        }
    }
    if( cache.map_data_dirty || cache.cached_map_data_json.empty() ) {
        dirty_tasks[dirty_count++] = 3;
    }
    if( cache.specials_dirty || cache.cached_specials_json.empty() ||
        cache.cached_joins_used_json.empty() ) {
        dirty_tasks[dirty_count++] = 4;
    }
    if( cache.mapgen_args_dirty || cache.cached_mapgen_arg_storage_json.empty() ||
        cache.cached_mapgen_arg_index_json.empty() ||
        cache.cached_omt_stack_args_json.empty() ) {
        dirty_tasks[dirty_count++] = 5;
    }
    if( cache.pp_decisions_dirty || cache.cached_pp_decision_storage_json.empty() ||
        cache.cached_pp_decisions_index_json.empty() ) {
        dirty_tasks[dirty_count++] = 6;
    }
    if( cache.predecessors_dirty || cache.cached_predecessors_json.empty() ) {
        dirty_tasks[dirty_count++] = 7;
    }
    return dirty_count;
}

void run_overmap_dirty_static_task_impl(
    const int task,
    const std::array<map_layer, OVERMAP_LAYERS> &layer,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    const std::unordered_map<om_pos_dir, std::string> &joins_used,
    const cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    const std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    const std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    const cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    const std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index,
    const std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    overmap_save_cache &cache )
{
    namespace omsg = ccb::internal::overmap_save_split;
    switch( task ) {
        case 0:
        case 1:
        case 2: {
            const int z_begin = task * 7;
            const int z_end = std::min( task == 2 ? OVERMAP_LAYERS : z_begin + 7, OVERMAP_LAYERS );
            for( int z = z_begin; z < z_end; ++z ) {
                build_single_layer_cache( layer[z], cache.cached_layer_json[z],
                                          cache.layer_terrain_dirty[z] );
            }
            break;
        }
        case 3:
            build_map_data_cache( layer, cache );
            break;
        case 4:
            omsg::build_specials_and_joins_cache( overmap_special_placements, joins_used, cache );
            break;
        case 5:
            omsg::build_mapgen_args_cache( mapgen_arg_storage, mapgen_args_index,
                                           omt_stack_arguments_map, cache );
            break;
        case 6:
            omsg::build_pp_decisions_cache( pp_decision_storage, pp_decisions_index, cache );
            break;
        case 7:
            omsg::build_predecessors_cache( predecessors_, cache );
            break;
        default:
            break;
    }
}

void build_riot_damage_cache(
    const std::unordered_set<tripoint_om_omt> &riot_damage,
    overmap_save_cache &cache )
{
    if( !cache.riot_damage_dirty && !cache.cached_riot_damage_json.empty() ) {
        return;
    }
    cache.cached_riot_damage_json.clear();
    JsonOut sub( cache.cached_riot_damage_json, false );
    sub.write( riot_damage );
    cache.riot_damage_dirty = false;
}

std::size_t sum_overmap_cached_section_bytes( const overmap_save_cache &cache ) noexcept
{
    return cache.cached_layers_json.size() +
           cache.cached_map_data_json.size() +
           cache.cached_mongroups_json.size() +
           cache.cached_horde_map_json.size() +
           cache.cached_city_tiles_json.size() +
           cache.cached_specials_json.size() +
           cache.cached_mapgen_arg_storage_json.size() +
           cache.cached_mapgen_arg_index_json.size() +
           cache.cached_omt_stack_args_json.size() +
           cache.cached_pp_decision_storage_json.size() +
           cache.cached_pp_decisions_index_json.size() +
           cache.cached_joins_used_json.size() +
           cache.cached_predecessors_json.size() +
           cache.cached_riot_damage_json.size();
}

} // namespace

void overmap::save_monster_groups( JsonOut &jout ) const
{
    ccb::internal::overmap_save_split::build_mongroups_cache( zg, save_cache_ );
    jout.member( "monster_groups" );
    jout.write_raw_value( save_cache_.cached_mongroups_json );
}

int overmap::collect_dirty_static_cache_tasks( std::array<int, 8> &out_tasks ) const noexcept
{
    return collect_dirty_static_tasks_impl( save_cache_, out_tasks );
}

void overmap::run_dirty_static_cache_task( const int task ) const
{
    run_overmap_dirty_static_task_impl(
        task, layer, overmap_special_placements, joins_used, mapgen_arg_storage,
        mapgen_args_index, omt_stack_arguments_map, pp_decision_storage,
        pp_decisions_index, predecessors_, save_cache_ );
}

void overmap::prebuild_dynamic_section_caches() const
{
    namespace omsg = ccb::internal::overmap_save_split;
    const bool any_dirty =
        save_cache_.mongroups_dirty || save_cache_.cached_mongroups_json.empty() ||
        save_cache_.cached_horde_version != hordes.mutation_version() ||
        save_cache_.cached_horde_map_json.empty() ||
        save_cache_.city_tiles_dirty || save_cache_.cached_city_tiles_json.empty() ||
        save_cache_.riot_damage_dirty || save_cache_.cached_riot_damage_json.empty();
    if( any_dirty && !ccb::sim::is_worker_thread() ) {
        ++save_cache_.static_sections_version;
    }
    omsg::build_horde_map_cache( hordes, save_cache_ );
    omsg::build_mongroups_cache( zg, save_cache_ );
    build_city_tiles_cache( city_tiles, save_cache_ );
    build_riot_damage_cache( riot_damage, save_cache_ );
}

void overmap::serialize( std::ostream &fout ) const
{
    std::string out;
    serialize_to_string( out );
    fout.write( out.data(), static_cast<std::streamsize>( out.size() ) );
}

void overmap::serialize_to_string( std::string &out ) const
{
    namespace omsg = ccb::internal::overmap_save_split;
    out.clear();
    save_cache_.has_serialized_dynamic_hash = false;
    if( !save_cache_.all_cached_sections_clean( hordes.mutation_version() ) ) {
        std::array<int, 8> dirty_tasks{};
        const int dirty_count = collect_dirty_static_cache_tasks( dirty_tasks );
        if( dirty_count > 0 && !ccb::sim::is_worker_thread() ) {
            ++save_cache_.static_sections_version;
        }
        if( dirty_count == 1 ) {
            run_dirty_static_cache_task( dirty_tasks[0] );
        } else if( dirty_count > 1 ) {
            ccb::sim::parallel_for_compute_dynamic( dirty_count, [&]( const int idx ) {
                run_dirty_static_cache_task( dirty_tasks[idx] );
            } );
        }
        prebuild_dynamic_section_caches();
    }
    const std::size_t cached_bytes = sum_overmap_cached_section_bytes( save_cache_ );
    const std::size_t estimated_bytes =
        kOvermapBaseReserveBytes +
        mapgen_args_index.size() * kBytesPerMapgenArgIndex +
        pp_decisions_index.size() * kBytesPerPpDecisionIndex +
        overmap_special_placements.size() * kBytesPerSpecialPlacement +
        city_tiles.size() * kBytesPerCityTile +
        predecessors_.size() * kBytesPerPredecessor +
        joins_used.size() * kBytesPerJoinUsed +
        pp_decision_storage.size() * kBytesPerPpDecisionEntry;
    out.reserve( std::max( estimated_bytes, cached_bytes + 65536U ) );
    out.append( "# version " );
    out.append( std::to_string( savegame_version ) );
    out.push_back( '\n' );

    JsonOut json( out, false );
    json.start_object();
    serialize_overmap_layers_and_map_data( json, layer, save_cache_ );

    omsg::dynamic_digest_accumulator dyn_acc;
    write_tracked_dynamic_member( out, json, dyn_acc, "region_id", [&]() {
        json.write( settings->id );
    } );
    save_monster_groups( json );
    json.write_raw_newline();

    serialize_overmap_geography_and_radios( out, json, dyn_acc, cities, city_tiles, rivers,
                                            highway_connections, connections_out, radios,
                                            save_cache_ );
    serialize_overmap_entities_and_specials( out, json, dyn_acc, hordes, vehicles, scents, npcs,
            camps, overmap_special_placements, joins_used, save_cache_ );
    omsg::serialize_overmap_mapgen_metadata( json, mapgen_arg_storage, mapgen_args_index,
            omt_stack_arguments_map, pp_decision_storage,
            pp_decisions_index, predecessors_, save_cache_ );
    build_riot_damage_cache( riot_damage, save_cache_ );
    json.member( "riot_damage" );
    json.write_raw_value( save_cache_.cached_riot_damage_json );
    json.write_raw_newline();
    json.end_object();
    json.write_raw_newline();
    save_cache_.last_serialized_dynamic_hash = dyn_acc.digest();
    save_cache_.last_serialized_dynamic_size = dyn_acc.bytes();
    save_cache_.has_serialized_dynamic_hash = true;
    save_cache_.clean_loaded_ter_on_disk = false;
}
