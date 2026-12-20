#include "domains/savegame/savegame.h"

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
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/savegame/savegame_stream_internal.h"
#include "domains/systems/calendar.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/hash_utils.h"
#include "domains/systems/json.h"
#include "domains/systems/json_out_tuples.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/regional_settings.h"

namespace
{

constexpr std::size_t kOvermapBaseReserveBytes = 512U * 1024U;
constexpr std::size_t kBytesPerMapgenArgIndex = 20U;
constexpr std::size_t kBytesPerPpDecisionIndex = 20U;
constexpr std::size_t kBytesPerSpecialPlacement = 20U;
constexpr std::size_t kBytesPerCityTile = 10U;
constexpr std::size_t kBytesPerPredecessor = 28U;
constexpr std::size_t kBytesPerJoinUsed = 40U;
constexpr std::size_t kBytesPerPpDecisionEntry = 80U;
constexpr std::size_t kSpecialGroupReserveBuckets = 512U;

// Compares all fields except position and monsters.
// If any distinct group has monsters, it is never equal to any group (because monsters are unique).
struct mongroup_ptr_eq {
    bool operator()( const mongroup *a, const mongroup *b ) const {
        if( a == b ) {
            return true;
        }
        return a->monsters.empty() &&
               b->monsters.empty() &&
               a->type == b->type &&
               a->population == b->population &&
               a->target == b->target &&
               a->interest == b->interest &&
               a->dying == b->dying &&
               a->horde == b->horde &&
               a->behaviour == b->behaviour;
    }
};

struct mongroup_ptr_hash {
    std::size_t operator()( const mongroup *mg ) const {
        // Note: not hashing monsters or position
        size_t ret = std::hash<mongroup_id>()( mg->type );
        cata::hash_combine( ret, mg->population );
        cata::hash_combine( ret, mg->target );
        cata::hash_combine( ret, mg->interest );
        cata::hash_combine( ret, mg->dying );
        cata::hash_combine( ret, mg->horde );
        cata::hash_combine( ret, mg->behaviour );
        return ret;
    }
};

void serialize_overmap_layers_and_map_data(
    JsonOut &json, const std::array<map_layer, OVERMAP_LAYERS> &layer,
    overmap_save_cache &cache )
{
    if( cache.layers_dirty || cache.cached_layers_json.empty() ) {
        std::size_t total_layers_bytes = 32U;
        for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
            if( cache.layer_terrain_dirty[z] || cache.cached_layer_json[z].empty() ) {
                std::string &z_out = cache.cached_layer_json[z];
                z_out.clear();
                JsonOut sub( z_out, false );
                const auto &layer_terrain = layer[z].terrain;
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
                cache.layer_terrain_dirty[z] = false;
            }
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

    if( cache.map_data_dirty || cache.cached_map_data_json.empty() ) {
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

    json.member( "layers" );
    json.write_raw_value( cache.cached_layers_json );

    json.member( "map_data" );
    json.write_raw_value( cache.cached_map_data_json );
}

void serialize_overmap_geography_and_radios(
    JsonOut &json,
    const std::vector<city> &cities,
    const std::unordered_set<point_om_omt> &city_tiles,
    const std::vector<overmap_river_node> &rivers,
    const std::array<tripoint_om_omt, 4> &highway_connections,
    const std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt>> &connections_out,
    const std::vector<radio_tower> &radios,
    overmap_save_cache &cache )
{
    json.member( "cities" );
    json.start_array();
    for( const city &i : cities ) {
        json.start_object();
        json.member( "name", i.name );
        json.member( "id", i.id );
        json.member( "database_id", i.database_id );
        json.member( "pos_om", i.pos_om );
        json.member( "pos", i.pos );
        json.member( "population", i.population );
        json.member( "size", i.size );
        json.end_object();
    }
    json.end_array();
    json.write_raw_newline();

    if( cache.city_tiles_dirty || cache.cached_city_tiles_json.empty() ) {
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
    json.member( "city_tiles" );
    json.write_raw_value( cache.cached_city_tiles_json );

    json.member( "rivers" );
    json.start_array();
    for( const overmap_river_node &i : rivers ) {
        json.start_object();
        json.member( "entry", i.river_start );
        json.member( "exit", i.river_end );
        json.member( "size", i.size );
        if( !i.control_p1.is_invalid() ) {
            json.member( "control1", i.control_p1 );
        }
        if( !i.control_p2.is_invalid() ) {
            json.member( "control2", i.control_p2 );
        }
        json.end_object();
    }
    json.end_array();
    json.write_raw_newline();

    json.member( "highway_connections", highway_connections );
    json.write_raw_newline();

    json.member( "connections_out", connections_out );
    json.write_raw_newline();

    json.member( "radios" );
    json.start_array();
    for( const radio_tower &i : radios ) {
        json.start_object();
        json.member( "x", i.pos.x() );
        json.member( "y", i.pos.y() );
        json.member( "strength", i.strength );
        json.member( "type", radio_type_names[i.type] );
        json.member( "message", i.message );
        json.member( "frequency", i.frequency );
        json.end_object();
    }
    json.end_array();
    json.write_raw_newline();
}

void serialize_overmap_entities_and_specials(
    JsonOut &json,
    const horde_map &hordes,
    const std::map<int, om_vehicle> &vehicles,
    const std::unordered_map<tripoint_abs_omt, scent_trace> &scents,
    const std::vector<shared_ptr_fast<npc>> &npcs,
    const std::map<point_abs_omt, basecamp> &camps,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    const std::unordered_map<om_pos_dir, std::string> &joins_used,
    overmap_save_cache &cache )
{
    const std::uint64_t horde_ver = hordes.mutation_version();
    if( cache.cached_horde_map_json.empty() || cache.cached_horde_version != horde_ver ) {
        cache.cached_horde_map_json.clear();
        JsonOut sub( cache.cached_horde_map_json, false );
        sub.start_array();
        for( const auto &monster_entry : hordes ) {
            const tripoint pos = monster_entry.first.raw();
            sub.write_tripoint_array( pos.x, pos.y, pos.z );
            if( monster_entry.second.monster_data ) {
                monster_entry.second.monster_data->serialize( sub );
            } else {
                sub.write( monster_entry.second.type_id->id.str() );
            }
            const tripoint dest = monster_entry.second.destination.raw();
            json_write_tripoint_and_three_ints( sub, dest.x, dest.y, dest.z,
                                                monster_entry.second.tracking_intensity,
                                                to_turn<int>( monster_entry.second.last_processed ),
                                                monster_entry.second.moves );
        }
        sub.end_array();
        cache.cached_horde_version = horde_ver;
    }
    json.member( "horde_map" );
    json.write_raw_value( cache.cached_horde_map_json );
    json.write_raw_newline();

    json.member( "tracked_vehicles" );
    json.start_array();
    for( const auto &i : vehicles ) {
        json.start_object();
        json.member( "id", i.first );
        json.member( "name", i.second.name );
        json.member( "x", i.second.p.x() );
        json.member( "y", i.second.p.y() );
        json.end_object();
    }
    json.end_array();
    json.write_raw_newline();

    json.member( "scent_traces" );
    json.start_array();
    for( const auto &scent : scents ) {
        json.start_object();
        json.member( "pos", scent.first );
        json.member( "time", scent.second.creation_time );
        json.member( "strength", scent.second.initial_strength );
        json.end_object();
    }
    json.end_array();
    json.write_raw_newline();

    json.member( "npcs" );
    json.start_array();
    for( const auto &i : npcs ) {
        // Authenticated guests persist through the world player store.
        if( !i->is_mp_player_proxy() ) {
            json.write( *i );
        }
    }
    json.end_array();
    json.write_raw_newline();

    json.member( "camps" );
    json.start_array();
    for( const auto &i : camps ) {
        json.write( i.second );
    }
    json.end_array();
    json.write_raw_newline();

    if( cache.specials_dirty || cache.cached_specials_json.empty() ||
        cache.cached_joins_used_json.empty() ) {
        using special_group_map = std::unordered_map<overmap_special_id, std::vector<tripoint_om_omt>>;
        special_group_map grouped_special_placements;
        grouped_special_placements.reserve( kSpecialGroupReserveBuckets );
        for( const auto &placement : overmap_special_placements ) {
            grouped_special_placements[placement.second].emplace_back( placement.first );
        }
        std::vector<const special_group_map::value_type *> sorted_placements;
        sorted_placements.reserve( grouped_special_placements.size() );
        for( const auto &entry : grouped_special_placements ) {
            sorted_placements.push_back( &entry );
        }
        std::sort( sorted_placements.begin(), sorted_placements.end(),
                   []( const special_group_map::value_type * const a,
                       const special_group_map::value_type * const b ) {
            return a->first < b->first;
        } );

        cache.cached_specials_json.clear();
        cache.cached_specials_json.reserve(
            overmap_special_placements.size() * kBytesPerSpecialPlacement + 16U );
        {
            JsonOut sub( cache.cached_specials_json, false );
            sub.start_array();
            for( const auto *placement : sorted_placements ) {
                sub.start_object();
                sub.member( "special", placement->first );
                sub.member( "placements" );
                sub.start_array();
                sub.start_object();
                sub.member( "points" );
                sub.start_array();
                for( const tripoint_om_omt &pos : placement->second ) {
                    json_write_tagged_tripoint_object( sub, "p", pos.x(), pos.y(), pos.z() );
                }
                sub.end_array();
                sub.end_object();
                sub.end_array();
                sub.end_object();
            }
            sub.end_array();
        }

        cache.cached_joins_used_json.clear();
        cache.cached_joins_used_json.reserve( joins_used.size() * kBytesPerJoinUsed + 16U );
        {
            JsonOut sub( cache.cached_joins_used_json, false );
            sub.start_array();
            for( const auto &p : joins_used ) {
                sub.write( p );
            }
            sub.end_array();
        }
        cache.specials_dirty = false;
    }

    json.member( "overmap_special_placements" );
    json.write_raw_value( cache.cached_specials_json );
    json.write_raw_newline();
}

void serialize_overmap_mapgen_metadata(
    JsonOut &json,
    const cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    const std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    const std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    const cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    const std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index,
    const std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    overmap_save_cache &cache )
{
    if( cache.mapgen_args_dirty || cache.cached_mapgen_arg_storage_json.empty() ||
        cache.cached_mapgen_arg_index_json.empty() || cache.cached_omt_stack_args_json.empty() ) {
        cache.cached_mapgen_arg_storage_json.clear();
        {
            JsonOut sub( cache.cached_mapgen_arg_storage_json, false );
            sub.write( mapgen_arg_storage );
        }

        std::unordered_map<const std::optional<mapgen_arguments> *, int> arg_indices;
        arg_indices.reserve( mapgen_arg_storage.size() );
        int next_arg_index = 0;
        for( const std::optional<mapgen_arguments> &entry : mapgen_arg_storage ) {
            arg_indices.emplace( &entry, next_arg_index++ );
        }
        cache.cached_mapgen_arg_index_json.clear();
        cache.cached_mapgen_arg_index_json.reserve(
            mapgen_args_index.size() * kBytesPerMapgenArgIndex + 16U );
        {
            JsonOut sub( cache.cached_mapgen_arg_index_json, false );
            sub.start_array();
            for( const std::pair<const tripoint_om_omt, std::optional<mapgen_arguments> *> &p :
                 mapgen_args_index ) {
                const auto it = arg_indices.find( p.second );
                const int index = it != arg_indices.end() ? it->second : static_cast<int>
                                  ( mapgen_arg_storage.size() );
                sub.write_tripoint_int_pair( p.first.x(), p.first.y(), p.first.z(), index );
            }
            sub.end_array();
        }

        cache.cached_omt_stack_args_json.clear();
        {
            JsonOut sub( cache.cached_omt_stack_args_json, false );
            sub.start_array();
            for( const std::pair<const point_abs_omt, mapgen_arguments> &p : omt_stack_arguments_map ) {
                sub.start_array();
                sub.write_point_array( p.first.x(), p.first.y() );
                p.second.serialize( sub );
                sub.end_array();
            }
            sub.end_array();
        }
        cache.mapgen_args_dirty = false;
    }

    json.member( "mapgen_arg_storage" );
    json.write_raw_value( cache.cached_mapgen_arg_storage_json );
    json.write_raw_newline();

    json.member( "mapgen_arg_index" );
    json.write_raw_value( cache.cached_mapgen_arg_index_json );
    json.write_raw_newline();

    json.member( "omt_stack_arguments_map" );
    json.write_raw_value( cache.cached_omt_stack_args_json );
    json.write_raw_newline();

    if( cache.pp_decisions_dirty || cache.cached_pp_decision_storage_json.empty() ||
        cache.cached_pp_decisions_index_json.empty() ) {
        cache.cached_pp_decision_storage_json.clear();
        cache.cached_pp_decision_storage_json.reserve(
            pp_decision_storage.size() * kBytesPerPpDecisionEntry + 16U );
        {
            JsonOut sub( cache.cached_pp_decision_storage_json, false );
            sub.write( pp_decision_storage );
        }

        std::unordered_map<const std::vector<pp_resolved_generator> *, int> pp_indices;
        pp_indices.reserve( pp_decision_storage.size() );
        int next_pp_index = 0;
        for( const std::vector<pp_resolved_generator> &entry : pp_decision_storage ) {
            pp_indices.emplace( &entry, next_pp_index++ );
        }
        cache.cached_pp_decisions_index_json.clear();
        cache.cached_pp_decisions_index_json.reserve(
            pp_decisions_index.size() * kBytesPerPpDecisionIndex + 16U );
        {
            JsonOut sub( cache.cached_pp_decisions_index_json, false );
            sub.start_array();
            for( const std::pair<const tripoint_om_omt, std::vector<pp_resolved_generator> *> &p :
                 pp_decisions_index ) {
                const auto it = pp_indices.find( p.second );
                const int index = it != pp_indices.end() ? it->second : static_cast<int>
                                  ( pp_decision_storage.size() );
                sub.write_tripoint_int_pair( p.first.x(), p.first.y(), p.first.z(), index );
            }
            sub.end_array();
        }
        cache.pp_decisions_dirty = false;
    }

    json.member( "pp_decision_storage" );
    json.write_raw_value( cache.cached_pp_decision_storage_json );
    json.write_raw_newline();

    json.member( "pp_decisions_index" );
    json.write_raw_value( cache.cached_pp_decisions_index_json );
    json.write_raw_newline();

    json.member( "joins_used" );
    json.write_raw_value( cache.cached_joins_used_json );
    json.write_raw_newline();

    if( cache.predecessors_dirty || cache.cached_predecessors_json.empty() ) {
        cache.cached_predecessors_json.clear();
        cache.cached_predecessors_json.reserve( predecessors_.size() * kBytesPerPredecessor + 16U );
        JsonOut sub( cache.cached_predecessors_json, false );
        sub.start_array();
        std::vector<std::string_view> pred_ids;
        for( const auto &p : predecessors_ ) {
            pred_ids.clear();
            pred_ids.reserve( p.second.size() );
            for( const oter_id &oid : p.second ) {
                pred_ids.emplace_back( oid.id().str() );
            }
            json_write_tripoint_string_list_pair( sub, p.first.x(), p.first.y(), p.first.z(), pred_ids );
        }
        sub.end_array();
        cache.predecessors_dirty = false;
    }

    json.member( "predecessors" );
    json.write_raw_value( cache.cached_predecessors_json );
    json.write_raw_newline();
}

} // namespace

void overmap::save_monster_groups( JsonOut &jout ) const
{
    if( save_cache_.mongroups_dirty || save_cache_.cached_mongroups_json.empty() ) {
        save_cache_.cached_mongroups_json.clear();
        JsonOut sub( save_cache_.cached_mongroups_json, false );
        sub.start_array();
        // Bin groups by their fields, except positions and monsters
        std::unordered_map < const mongroup *, std::vector<tripoint_om_sm>,
            mongroup_ptr_hash, mongroup_ptr_eq > binned_groups;
        binned_groups.reserve( zg.size() );
        for( const auto &pos_group : zg ) {
            // Each group in bin adds only position
            // so that 100 identical groups are 1 group data and 100 tripoints
            binned_groups[&pos_group.second].emplace_back( pos_group.first );
        }

        for( const auto &group_bin : binned_groups ) {
            sub.start_array();
            // Zero the bin position so that it isn't serialized
            // The position is stored separately, in the list
            mongroup saved_group = *group_bin.first;
            saved_group.abs_pos = tripoint_abs_sm::zero;
            sub.write( saved_group );
            sub.start_array();
            for( const tripoint_om_sm &pt : group_bin.second ) {
                sub.write_tripoint_array( pt.x(), pt.y(), pt.z() );
            }
            sub.end_array();
            sub.end_array();
        }
        sub.end_array();
        save_cache_.mongroups_dirty = false;
    }
    jout.member( "monster_groups" );
    jout.write_raw_value( save_cache_.cached_mongroups_json );
}

void overmap::serialize( std::ostream &fout ) const
{
    std::string out;
    serialize_to_string( out );
    fout.write( out.data(), static_cast<std::streamsize>( out.size() ) );
}

void overmap::serialize_dynamic_signature_to_string( std::string &out ) const
{
    out.clear();
    out.reserve( 4096U );
    JsonOut json( out, false );
    json.start_object();
    json.member( "region_id", settings->id );
    json.member( "cities" );
    json.start_array();
    for( const city &i : cities ) {
        json.start_object();
        json.member( "name", i.name );
        json.member( "id", i.id );
        json.member( "database_id", i.database_id );
        json.member( "pos_om", i.pos_om );
        json.member( "pos", i.pos );
        json.member( "population", i.population );
        json.member( "size", i.size );
        json.end_object();
    }
    json.end_array();
    json.member( "rivers" );
    json.start_array();
    for( const overmap_river_node &i : rivers ) {
        json.start_object();
        json.member( "entry", i.river_start );
        json.member( "exit", i.river_end );
        json.member( "size", i.size );
        if( !i.control_p1.is_invalid() ) {
            json.member( "control1", i.control_p1 );
        }
        if( !i.control_p2.is_invalid() ) {
            json.member( "control2", i.control_p2 );
        }
        json.end_object();
    }
    json.end_array();
    json.member( "highway_connections", highway_connections );
    json.member( "connections_out", connections_out );
    json.member( "radios" );
    json.start_array();
    for( const radio_tower &i : radios ) {
        json.start_object();
        json.member( "x", i.pos.x() );
        json.member( "y", i.pos.y() );
        json.member( "strength", i.strength );
        json.member( "type", radio_type_names[i.type] );
        json.member( "message", i.message );
        json.member( "frequency", i.frequency );
        json.end_object();
    }
    json.end_array();
    json.member( "tracked_vehicles" );
    json.start_array();
    for( const auto &i : vehicles ) {
        json.start_object();
        json.member( "id", i.first );
        json.member( "name", i.second.name );
        json.member( "x", i.second.p.x() );
        json.member( "y", i.second.p.y() );
        json.end_object();
    }
    json.end_array();
    json.member( "scent_traces" );
    json.start_array();
    for( const auto &scent : scents ) {
        json.start_object();
        json.member( "pos", scent.first );
        json.member( "time", scent.second.creation_time );
        json.member( "strength", scent.second.initial_strength );
        json.end_object();
    }
    json.end_array();
    json.member( "npcs" );
    json.start_array();
    for( const auto &i : npcs ) {
        if( !i->is_mp_player_proxy() ) {
            json.write( *i );
        }
    }
    json.end_array();
    json.member( "camps" );
    json.start_array();
    for( const auto &i : camps ) {
        json.write( i.second );
    }
    json.end_array();
    json.end_object();
}

void overmap::serialize_to_string( std::string &out ) const
{
    const bool any_cached_dirty = !save_cache_.all_cached_sections_clean( hordes.mutation_version() );
    const std::size_t cached_bytes =
        save_cache_.cached_layers_json.size() +
        save_cache_.cached_map_data_json.size() +
        save_cache_.cached_mongroups_json.size() +
        save_cache_.cached_horde_map_json.size() +
        save_cache_.cached_city_tiles_json.size() +
        save_cache_.cached_specials_json.size() +
        save_cache_.cached_mapgen_arg_storage_json.size() +
        save_cache_.cached_mapgen_arg_index_json.size() +
        save_cache_.cached_omt_stack_args_json.size() +
        save_cache_.cached_pp_decision_storage_json.size() +
        save_cache_.cached_pp_decisions_index_json.size() +
        save_cache_.cached_joins_used_json.size() +
        save_cache_.cached_predecessors_json.size() +
        save_cache_.cached_riot_damage_json.size();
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

    json.member( "region_id", settings->id );
    json.write_raw_newline();

    save_monster_groups( json );
    json.write_raw_newline();

    serialize_overmap_geography_and_radios( json, cities, city_tiles, rivers,
                                            highway_connections, connections_out, radios,
                                            save_cache_ );
    serialize_overmap_entities_and_specials( json, hordes, vehicles, scents, npcs, camps,
            overmap_special_placements, joins_used, save_cache_ );
    serialize_overmap_mapgen_metadata( json, mapgen_arg_storage, mapgen_args_index,
                                       omt_stack_arguments_map, pp_decision_storage,
                                       pp_decisions_index, predecessors_, save_cache_ );
    if( save_cache_.riot_damage_dirty || save_cache_.cached_riot_damage_json.empty() ) {
        save_cache_.cached_riot_damage_json.clear();
        JsonOut sub( save_cache_.cached_riot_damage_json, false );
        sub.write( riot_damage );
        save_cache_.riot_damage_dirty = false;
    }
    json.member( "riot_damage" );
    json.write_raw_value( save_cache_.cached_riot_damage_json );
    json.write_raw_newline();

    json.end_object();
    json.write_raw_newline();
    if( any_cached_dirty ) {
        ++save_cache_.static_sections_version;
    }
}
