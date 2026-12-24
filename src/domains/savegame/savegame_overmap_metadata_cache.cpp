#include "domains/savegame/savegame_overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/creatures/horde_entity.h"
#include "domains/creatures/horde_map.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/hash_utils.h"
#include "domains/systems/json.h"
#include "domains/systems/json_out_tuples.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/worldgen/overmap_structures.h"
#include "sim/world/opaque_sync.h"

namespace ccb::internal::overmap_save_split
{

namespace
{

constexpr std::size_t kBytesPerMapgenArgIndex = 20U;
constexpr std::size_t kBytesPerPpDecisionIndex = 20U;
constexpr std::size_t kBytesPerSpecialPlacement = 20U;
constexpr std::size_t kBytesPerPredecessor = 28U;
constexpr std::size_t kBytesPerJoinUsed = 40U;
constexpr std::size_t kBytesPerPpDecisionEntry = 80U;
constexpr std::size_t kSpecialGroupReserveBuckets = 512U;
constexpr std::size_t kParallelHordeMinBuckets = 16U;
constexpr std::size_t kParallelMongroupMinBins = 32U;
constexpr std::size_t kMaxOvermapParallelChunks = 32U;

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
        std::size_t ret = std::hash<mongroup_id>()( mg->type );
        cata::hash_combine( ret, mg->population );
        cata::hash_combine( ret, mg->target );
        cata::hash_combine( ret, mg->interest );
        cata::hash_combine( ret, mg->dying );
        cata::hash_combine( ret, mg->horde );
        cata::hash_combine( ret, mg->behaviour );
        return ret;
    }
};

void join_serialized_array_chunks( const std::vector<std::string> &chunks, std::string &out )
{
    std::size_t total_inner = 0;
    std::size_t non_empty = 0;
    for( const std::string &chunk : chunks ) {
        if( chunk.size() > 2U ) {
            total_inner += chunk.size() - 2U;
            ++non_empty;
        }
    }
    out.clear();
    out.reserve( total_inner + non_empty + 4U );
    out.push_back( '[' );
    bool need_comma = false;
    for( const std::string &chunk : chunks ) {
        if( chunk.size() <= 2U ) {
            continue;
        }
        if( need_comma ) {
            out.push_back( ',' );
        }
        out.append( chunk.data() + 1U, chunk.size() - 2U );
        need_comma = true;
    }
    out.push_back( ']' );
}

void write_horde_bucket( JsonOut &sub, const horde_map::entity_map &bucket )
{
    for( const auto &monster_entry : bucket ) {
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
}

void write_mongroup_value_without_abs_pos( JsonOut &sub, const mongroup &src )
{
    if( src.abs_pos == tripoint_abs_sm::zero ) {
        sub.write( src );
        return;
    }
    if( src.monsters.empty() ) {
        mongroup saved_group( src.type, tripoint_abs_sm::zero, src.population );
        saved_group.dying = src.dying;
        saved_group.horde = src.horde;
        saved_group.target = src.target;
        saved_group.nemesis_target = src.nemesis_target;
        saved_group.nemesis_mission_id = src.nemesis_mission_id;
        saved_group.interest = src.interest;
        saved_group.behaviour = src.behaviour;
        sub.write( saved_group );
        return;
    }
    sub.start_object();
    sub.member( "type", src.type );
    if( src.population != 1U ) {
        sub.member( "population", src.population );
    }
    if( src.dying ) {
        sub.member( "dying", true );
    }
    if( src.horde ) {
        sub.member( "horde", true );
    }
    if( src.target != point_abs_sm::zero ) {
        sub.member( "target", src.target );
    }
    if( src.nemesis_target != point_abs_sm::zero ) {
        sub.member( "nemesis_target", src.nemesis_target );
    }
    if( src.nemesis_mission_id != -1 ) {
        sub.member( "nemesis_mission_id", src.nemesis_mission_id );
    }
    if( src.interest != 0 ) {
        sub.member( "interest", src.interest );
    }
    if( src.behaviour != mongroup::horde_behaviour::none ) {
        sub.member( "horde_behaviour", src.behaviour );
    }
    sub.member( "monsters", src.monsters );
    sub.end_object();
}

} // namespace

void build_specials_and_joins_cache(
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    const std::unordered_map<om_pos_dir, std::string> &joins_used,
    overmap_save_cache &cache )
{
    if( !cache.specials_dirty && !cache.cached_specials_json.empty() &&
        !cache.cached_joins_used_json.empty() ) {
        return;
    }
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

void build_mapgen_args_cache(
    const cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    const std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    const std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    overmap_save_cache &cache )
{
    if( !cache.mapgen_args_dirty && !cache.cached_mapgen_arg_storage_json.empty() &&
        !cache.cached_mapgen_arg_index_json.empty() && !cache.cached_omt_stack_args_json.empty() ) {
        return;
    }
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

void build_pp_decisions_cache(
    const cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    const std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index,
    overmap_save_cache &cache )
{
    if( !cache.pp_decisions_dirty && !cache.cached_pp_decision_storage_json.empty() &&
        !cache.cached_pp_decisions_index_json.empty() ) {
        return;
    }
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

void build_predecessors_cache(
    const std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    overmap_save_cache &cache )
{
    if( !cache.predecessors_dirty && !cache.cached_predecessors_json.empty() ) {
        return;
    }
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

void build_horde_map_cache( const horde_map &hordes, overmap_save_cache &cache )
{
    const std::uint64_t horde_ver = hordes.mutation_version();
    if( !cache.cached_horde_map_json.empty() && cache.cached_horde_version == horde_ver ) {
        return;
    }
    std::vector<const horde_map::entity_map *> buckets;
    hordes.collect_nonempty_buckets( buckets );
    if( buckets.size() >= kParallelHordeMinBuckets && !ccb::sim::is_worker_thread() ) {
        const std::size_t n = buckets.size();
        const std::size_t num_chunks = std::min( n, kMaxOvermapParallelChunks );
        std::vector<std::string> chunks( num_chunks );
        std::vector<std::string> errors( num_chunks );
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( num_chunks ),
        [&]( const int c ) {
            try {
                const std::size_t begin = ( n * static_cast<std::size_t>( c ) ) / num_chunks;
                const std::size_t end = ( n * static_cast<std::size_t>( c + 1 ) ) / num_chunks;
                chunks[c].reserve( ( end - begin ) * 96U + 16U );
                JsonOut sub( chunks[c], false );
                sub.start_array();
                for( std::size_t idx = begin; idx < end; ++idx ) {
                    write_horde_bucket( sub, *buckets[idx] );
                }
                sub.end_array();
            } catch( const std::exception &err ) {
                errors[c] = err.what();
            } catch( ... ) {
                errors[c] = "unknown horde serialization error";
            }
        } );
        for( const std::string &err : errors ) {
            if( !err.empty() ) {
                throw std::runtime_error( err );
            }
        }
        join_serialized_array_chunks( chunks, cache.cached_horde_map_json );
    } else {
        cache.cached_horde_map_json.clear();
        cache.cached_horde_map_json.reserve( buckets.size() * 96U + 64U );
        JsonOut sub( cache.cached_horde_map_json, false );
        sub.start_array();
        for( const horde_map::entity_map *const bucket : buckets ) {
            write_horde_bucket( sub, *bucket );
        }
        sub.end_array();
    }
    cache.cached_horde_version = horde_ver;
}

void build_mongroups_cache(
    const std::multimap<tripoint_om_sm, mongroup> &zg,
    overmap_save_cache &cache )
{
    if( !cache.mongroups_dirty && !cache.cached_mongroups_json.empty() ) {
        return;
    }
    using binned_map = std::unordered_map < const mongroup *, std::vector<tripoint_om_sm>,
          mongroup_ptr_hash, mongroup_ptr_eq >;
    binned_map binned_groups;
    binned_groups.reserve( zg.size() );
    for( const auto &pos_group : zg ) {
        binned_groups[&pos_group.second].emplace_back( pos_group.first );
    }
    std::vector<const binned_map::value_type *> ordered_bins;
    ordered_bins.reserve( binned_groups.size() );
    for( const auto &entry : binned_groups ) {
        ordered_bins.push_back( &entry );
    }

    auto write_bin = []( JsonOut & sub, const binned_map::value_type & group_bin ) {
        sub.start_array();
        write_mongroup_value_without_abs_pos( sub, *group_bin.first );
        sub.start_array();
        for( const tripoint_om_sm &pt : group_bin.second ) {
            sub.write_tripoint_array( pt.x(), pt.y(), pt.z() );
        }
        sub.end_array();
        sub.end_array();
    };

    if( ordered_bins.size() >= kParallelMongroupMinBins && !ccb::sim::is_worker_thread() ) {
        const std::size_t n = ordered_bins.size();
        const std::size_t num_chunks = std::min( n, kMaxOvermapParallelChunks );
        std::vector<std::string> chunks( num_chunks );
        std::vector<std::string> errors( num_chunks );
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( num_chunks ),
        [&]( const int c ) {
            try {
                const std::size_t begin = ( n * static_cast<std::size_t>( c ) ) / num_chunks;
                const std::size_t end = ( n * static_cast<std::size_t>( c + 1 ) ) / num_chunks;
                chunks[c].reserve( ( end - begin ) * 96U + 16U );
                JsonOut sub( chunks[c], false );
                sub.start_array();
                for( std::size_t idx = begin; idx < end; ++idx ) {
                    write_bin( sub, *ordered_bins[idx] );
                }
                sub.end_array();
            } catch( const std::exception &err ) {
                errors[c] = err.what();
            } catch( ... ) {
                errors[c] = "unknown mongroup serialization error";
            }
        } );
        for( const std::string &err : errors ) {
            if( !err.empty() ) {
                throw std::runtime_error( err );
            }
        }
        join_serialized_array_chunks( chunks, cache.cached_mongroups_json );
    } else {
        cache.cached_mongroups_json.clear();
        cache.cached_mongroups_json.reserve( ordered_bins.size() * 96U + 64U );
        JsonOut sub( cache.cached_mongroups_json, false );
        sub.start_array();
        for( const binned_map::value_type *const group_bin : ordered_bins ) {
            write_bin( sub, *group_bin );
        }
        sub.end_array();
    }
    cache.mongroups_dirty = false;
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
    build_mapgen_args_cache( mapgen_arg_storage, mapgen_args_index, omt_stack_arguments_map, cache );

    json.member( "mapgen_arg_storage" );
    json.write_raw_value( cache.cached_mapgen_arg_storage_json );
    json.write_raw_newline();

    json.member( "mapgen_arg_index" );
    json.write_raw_value( cache.cached_mapgen_arg_index_json );
    json.write_raw_newline();

    json.member( "omt_stack_arguments_map" );
    json.write_raw_value( cache.cached_omt_stack_args_json );
    json.write_raw_newline();

    build_pp_decisions_cache( pp_decision_storage, pp_decisions_index, cache );

    json.member( "pp_decision_storage" );
    json.write_raw_value( cache.cached_pp_decision_storage_json );
    json.write_raw_newline();

    json.member( "pp_decisions_index" );
    json.write_raw_value( cache.cached_pp_decisions_index_json );
    json.write_raw_newline();

    json.member( "joins_used" );
    json.write_raw_value( cache.cached_joins_used_json );
    json.write_raw_newline();

    build_predecessors_cache( predecessors_, cache );

    json.member( "predecessors" );
    json.write_raw_value( cache.cached_predecessors_json );
    json.write_raw_newline();
}

void unserialize_overmap_arg_tables(
    const JsonObject &jsobj,
    cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index )
{
    if( jsobj.has_member( "mapgen_arg_storage" ) ) {
        jsobj.read( "mapgen_arg_storage", mapgen_arg_storage, true );
    }
    if( jsobj.has_member( "mapgen_arg_index" ) ) {
        std::vector<std::pair<tripoint_om_omt, int>> flat_index;
        jsobj.read( "mapgen_arg_index", flat_index, true );
        for( const std::pair<tripoint_om_omt, int> &p : flat_index ) {
            auto it = cata::get_iterator_from_index( mapgen_arg_storage, p.second );
            mapgen_args_index.emplace( p.first, &*it );
        }
    }
    if( jsobj.has_member( "omt_stack_arguments_map" ) ) {
        std::vector<std::pair<point_abs_omt, mapgen_arguments>> flat_omt_stack_arguments_map;
        jsobj.read( "omt_stack_arguments_map", flat_omt_stack_arguments_map, true );
        for( const std::pair<point_abs_omt, mapgen_arguments> &p : flat_omt_stack_arguments_map ) {
            omt_stack_arguments_map.emplace( p );
        }
    }
    if( jsobj.has_member( "pp_decision_storage" ) ) {
        jsobj.read( "pp_decision_storage", pp_decision_storage, true );
    }
    if( jsobj.has_member( "pp_decisions_index" ) ) {
        std::vector<std::pair<tripoint_om_omt, int>> flat_index;
        jsobj.read( "pp_decisions_index", flat_index, true );
        for( const std::pair<tripoint_om_omt, int> &p : flat_index ) {
            auto it = cata::get_iterator_from_index( pp_decision_storage, p.second );
            pp_decisions_index.emplace( p.first, &*it );
        }
    }
}

} // namespace ccb::internal::overmap_save_split
