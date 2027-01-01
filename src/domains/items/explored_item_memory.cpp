#include "domains/items/explored_item_memory.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/game/init.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_search.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/options.h"
#include "item.h"
#include "sim/world/world_runtime.h"

namespace
{
using ccb::domains::items::ExploredItemMemory;
using ccb::domains::items::remembered_item_count;

bool split_omt_tile_index( const tripoint_abs_ms &abs_pos,
                           tripoint_abs_omt &out_omt, std::uint16_t &out_idx )
{
    point_omt_ms local_pt;
    std::tie( out_omt, local_pt ) = project_remain<coords::omt>( abs_pos );
    if( local_pt.x() < 0 || local_pt.x() >= ExploredItemMemory::kOmtSide ||
        local_pt.y() < 0 || local_pt.y() >= ExploredItemMemory::kOmtSide ) {
        return false;
    }
    out_idx = static_cast<std::uint16_t>(
                  local_pt.y() * ExploredItemMemory::kOmtSide + local_pt.x() );
    return true;
}

tripoint_abs_ms combine_omt_tile_index( const tripoint_abs_omt &omt, const std::uint16_t idx )
{
    const int lx = idx % ExploredItemMemory::kOmtSide;
    const int ly = idx / ExploredItemMemory::kOmtSide;
    return project_combine( omt, point_omt_ms( lx, ly ) );
}

void accumulate_item_recursive( const item &it,
                                std::map<itype_id, int> &counts_by_type )
{
    const itype_id &tid = it.typeId();
    if( !tid.is_empty() && !tid.is_null() ) {
        counts_by_type[tid] += std::max( 1, it.count() );
    }
    for( const item *child : ccb::domains::items::all_known_contents( it ) ) {
        if( child != nullptr ) {
            accumulate_item_recursive( *child, counts_by_type );
        }
    }
}

const ExploredItemMemory *get_memory_const( const Character &who ) noexcept
{
    const ccb::domains::character::PlayerSessionState *const ps =
        ccb::domains::character::player_session_ptr( who );
    return ps != nullptr ? ps->explored_items.get() : nullptr;
}

ExploredItemMemory &ensure_memory_mut( Character &who )
{
    ccb::domains::character::PlayerSessionState &ps =
        ccb::domains::character::player_session( who );
    if( !ps.explored_items ) {
        ps.explored_items = std::make_unique<ExploredItemMemory>();
    }
    return *ps.explored_items;
}

std::unordered_set<itype_id> collect_matching_types_in_memory(
    const ExploredItemMemory &mem, const std::string &term,
    const ccb::sim::WorldRuntime *world )
{
    std::unordered_set<itype_id> seen_types;
    for( const auto &[omt, bucket] : mem.buckets() ) {
        ( void )omt;
        for( const auto &[idx, items] : bucket.tiles ) {
            ( void )idx;
            for( const remembered_item_count &entry : items ) {
                seen_types.insert( entry.type );
            }
        }
    }
    std::unordered_set<itype_id> matched;
    if( seen_types.empty() ) {
        return matched;
    }
    const std::function<bool( const item & )> filter_fn =
        item_filter_from_string( term, world );
    for( const itype_id &tid : seen_types ) {
        if( !item::type_is_defined( tid ) ) {
            continue;
        }
        const item proto( tid, calendar::turn_zero );
        if( filter_fn( proto ) ) {
            matched.insert( tid );
        }
    }
    return matched;
}
} // namespace

namespace ccb::domains::items
{

bool ExploredItemMemory::has_tile( const tripoint_abs_ms &abs_pos ) const
{
    tripoint_abs_omt omt;
    std::uint16_t idx = 0;
    if( !split_omt_tile_index( abs_pos, omt, idx ) ) {
        return false;
    }
    const auto it = buckets_.find( omt );
    return it != buckets_.end() && it->second.has_tile_bit( idx );
}

void ExploredItemMemory::erase_tile( const tripoint_abs_ms &abs_pos )
{
    tripoint_abs_omt omt;
    std::uint16_t idx = 0;
    if( !split_omt_tile_index( abs_pos, omt, idx ) ) {
        return;
    }
    const auto it = buckets_.find( omt );
    if( it == buckets_.end() || !it->second.has_tile_bit( idx ) ) {
        return;
    }
    it->second.clear_tile_bit( idx );
    it->second.tiles.erase( idx );
    if( it->second.tiles.empty() ) {
        buckets_.erase( it );
    }
}

void ExploredItemMemory::set_tile_items( const tripoint_abs_ms &abs_pos,
        std::vector<remembered_item_count> items )
{
    if( items.empty() ) {
        erase_tile( abs_pos );
        return;
    }
    tripoint_abs_omt omt;
    std::uint16_t idx = 0;
    if( !split_omt_tile_index( abs_pos, omt, idx ) ) {
        return;
    }
    omt_bucket &bucket = buckets_[omt];
    bucket.set_tile_bit( idx );
    bucket.tiles[idx] = std::move( items );
}

void ExploredItemMemory::serialize( JsonOut &json ) const
{
    if( buckets_.empty() ) {
        return;
    }
    std::vector<itype_id> dict;
    std::unordered_map<itype_id, int> type_to_idx;
    std::vector<tripoint_abs_omt> sorted_omts;
    sorted_omts.reserve( buckets_.size() );
    for( const auto &[omt, bucket] : buckets_ ) {
        if( !bucket.tiles.empty() ) {
            sorted_omts.push_back( omt );
        }
    }
    if( sorted_omts.empty() ) {
        return;
    }
    std::sort( sorted_omts.begin(), sorted_omts.end(),
    []( const tripoint_abs_omt & lhs, const tripoint_abs_omt & rhs ) {
        return std::make_tuple( lhs.z(), lhs.y(), lhs.x() ) <
               std::make_tuple( rhs.z(), rhs.y(), rhs.x() );
    } );

    for( const tripoint_abs_omt &omt : sorted_omts ) {
        const omt_bucket &bucket = buckets_.at( omt );
        for( const auto &[tile_idx, items] : bucket.tiles ) {
            ( void )tile_idx;
            for( const remembered_item_count &entry : items ) {
                if( type_to_idx.emplace( entry.type, static_cast<int>( dict.size() ) ).second ) {
                    dict.push_back( entry.type );
                }
            }
        }
    }
    if( dict.empty() ) {
        return;
    }

    json.member( "explored_item_types", dict );
    json.member( "explored_item_omts" );
    json.start_array();
    for( const tripoint_abs_omt &omt : sorted_omts ) {
        const omt_bucket &bucket = buckets_.at( omt );
        json.start_array();
        json.write( omt.x() );
        json.write( omt.y() );
        json.write( omt.z() );
        json.start_array();
        for( const auto &[tile_idx, items] : bucket.tiles ) {
            if( items.empty() ) {
                continue;
            }
            json.write( static_cast<int>( tile_idx ) );
            json.write( static_cast<int>( items.size() ) );
            for( const remembered_item_count &entry : items ) {
                json.write( type_to_idx.at( entry.type ) );
                json.write( entry.count );
            }
        }
        json.end_array();
        json.end_array();
    }
    json.end_array();
}

void ExploredItemMemory::deserialize( const JsonObject &data )
{
    buckets_.clear();
    if( !data.has_member( "explored_item_types" ) || !data.has_member( "explored_item_omts" ) ) {
        return;
    }
    std::vector<itype_id> dict;
    data.read( "explored_item_types", dict );
    if( dict.empty() ) {
        return;
    }
    for( JsonArray omt_arr : data.get_array( "explored_item_omts" ) ) {
        if( omt_arr.size() < 4 ) {
            continue;
        }
        const tripoint_abs_omt omt( omt_arr.get_int( 0 ), omt_arr.get_int( 1 ),
                                    omt_arr.get_int( 2 ) );
        JsonArray flat = omt_arr.get_array( 3 );
        std::size_t pos = 0;
        const std::size_t n = flat.size();
        omt_bucket bucket;
        while( pos + 2 <= n ) {
            const int raw_tile_idx = flat.get_int( pos++ );
            const int num_items = flat.get_int( pos++ );
            if( num_items < 0 || pos + static_cast<std::size_t>( num_items ) * 2 > n ) {
                break;
            }
            std::vector<remembered_item_count> tile_items;
            tile_items.reserve( static_cast<std::size_t>( num_items ) );
            for( int k = 0; k < num_items; ++k ) {
                const int type_idx = flat.get_int( pos++ );
                const int count = flat.get_int( pos++ );
                if( type_idx >= 0 && static_cast<std::size_t>( type_idx ) < dict.size() &&
                    count > 0 && item::type_is_defined( dict[type_idx] ) ) {
                    tile_items.push_back( { dict[type_idx], count } );
                }
            }
            if( raw_tile_idx >= 0 && raw_tile_idx < kTilesPerOmt && !tile_items.empty() ) {
                const auto tile_idx = static_cast<std::uint16_t>( raw_tile_idx );
                bucket.set_tile_bit( tile_idx );
                bucket.tiles[tile_idx] = std::move( tile_items );
            }
        }
        if( !bucket.tiles.empty() ) {
            buckets_.emplace( omt, std::move( bucket ) );
        }
    }
}

bool is_explored_item_search_enabled( const Character &who )
{
    const options_manager *const opts =
        who.world() != nullptr
        ? who.world()->options()
        : DynamicDataLoader::get_instance().options();
    return options_manager::get_option<bool>( opts, "EXPLORED_ITEM_SEARCH", false, true );
}

void observe_explored_items_at( Character &who, map &here, const tripoint_bub_ms &p )
{
    if( who.is_npc() || who.is_blind() || !is_explored_item_search_enabled( who ) ) {
        return;
    }
    const bool has_items = here.has_items( p );
    const tripoint_abs_ms abs_pos = here.get_abs( p );
    if( !has_items ) {
        const ExploredItemMemory *const existing = get_memory_const( who );
        if( existing == nullptr || !existing->has_tile( abs_pos ) ) {
            return;
        }
        if( ccb::domains::maps::could_see_items( here, p, who ) ) {
            ensure_memory_mut( who ).erase_tile( abs_pos );
        }
        return;
    }

    if( !ccb::domains::maps::could_see_items( here, p, who ) ) {
        return;
    }

    std::map<itype_id, int> counts_by_type;
    for( const item &it : here.i_at( p ) ) {
        accumulate_item_recursive( it, counts_by_type );
    }
    if( counts_by_type.empty() ) {
        const ExploredItemMemory *const existing = get_memory_const( who );
        if( existing != nullptr && existing->has_tile( abs_pos ) ) {
            ensure_memory_mut( who ).erase_tile( abs_pos );
        }
        return;
    }

    std::vector<remembered_item_count> tile_items;
    tile_items.reserve( counts_by_type.size() );
    for( const auto &[tid, cnt] : counts_by_type ) {
        tile_items.push_back( { tid, cnt } );
    }
    ensure_memory_mut( who ).set_tile_items( abs_pos, std::move( tile_items ) );
}

void refresh_visible_explored_items( Character &who, map &here )
{
    if( who.is_npc() || who.is_blind() || !is_explored_item_search_enabled( who ) ) {
        return;
    }
    const int z = who.posz();
    ccb::domains::maps::build_map_cache( here, z );
    here.update_visibility_cache( z );
    const visibility_variables &cache = here.get_visibility_variables_cache();
    const level_cache &ch = here.access_cache( z );
    for( int y = 0; y < MAPSIZE_Y; ++y ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            const tripoint_bub_ms p( x, y, z );
            if( ccb::domains::maps::get_visibility(
                    here, ch.visibility_cache[x][y], cache ) == visibility_type::CLEAR ) {
                observe_explored_items_at( who, here, p );
            }
        }
    }
}

void clear_explored_item_memory( Character &who )
{
    ccb::domains::character::PlayerSessionState *const ps =
        ccb::domains::character::player_session_ptr( who );
    if( ps != nullptr && ps->explored_items ) {
        ps->explored_items->clear();
    }
}

bool has_explored_items_at( const Character &who, const tripoint_abs_ms &abs_pos )
{
    if( !is_explored_item_search_enabled( who ) ) {
        return false;
    }
    const ExploredItemMemory *const mem = get_memory_const( who );
    return mem != nullptr && mem->has_tile( abs_pos );
}

std::vector<remembered_tile_entry> query_explored_items_in_radius(
    const Character &who, const tripoint_abs_ms &center_abs, const int radius )
{
    std::vector<remembered_tile_entry> out;
    if( radius < 0 || !is_explored_item_search_enabled( who ) ) {
        return out;
    }
    const ExploredItemMemory *const mem = get_memory_const( who );
    if( mem == nullptr || mem->empty() ) {
        return out;
    }

    const tripoint_abs_ms min_ms = center_abs - tripoint( radius, radius, 0 );
    const tripoint_abs_ms max_ms = center_abs + tripoint( radius, radius, 0 );
    const tripoint_abs_omt min_omt = project_to<coords::omt>( min_ms );
    const tripoint_abs_omt max_omt = project_to<coords::omt>( max_ms );

    for( int oy = min_omt.y(); oy <= max_omt.y(); ++oy ) {
        for( int ox = min_omt.x(); ox <= max_omt.x(); ++ox ) {
            const tripoint_abs_omt omt( ox, oy, center_abs.z() );
            const auto bit = mem->buckets().find( omt );
            if( bit == mem->buckets().end() ) {
                continue;
            }
            for( const auto &[tile_idx, items] : bit->second.tiles ) {
                const tripoint_abs_ms abs_pos = combine_omt_tile_index( omt, tile_idx );
                if( rl_dist( center_abs, abs_pos ) <= radius ) {
                    std::vector<remembered_item_count> valid;
                    valid.reserve( items.size() );
                    for( const remembered_item_count &entry : items ) {
                        if( item::type_is_defined( entry.type ) ) {
                            valid.push_back( entry );
                        }
                    }
                    if( !valid.empty() ) {
                        out.push_back( { abs_pos, std::move( valid ) } );
                    }
                }
            }
        }
    }
    std::sort( out.begin(), out.end(),
    [&center_abs]( const remembered_tile_entry & lhs, const remembered_tile_entry & rhs ) {
        const int dl = rl_dist( center_abs, lhs.pos );
        const int dr = rl_dist( center_abs, rhs.pos );
        if( dl != dr ) {
            return dl < dr;
        }
        return std::make_tuple( lhs.pos.y(), lhs.pos.x() ) <
               std::make_tuple( rhs.pos.y(), rhs.pos.x() );
    } );
    return out;
}

std::vector<overmap_item_search_hit> search_explored_items_overmap(
    const Character &who, const tripoint_abs_omt &origin,
    const std::string &term, const int radius )
{
    std::vector<overmap_item_search_hit> hits;
    if( term.empty() || radius < 0 || !is_explored_item_search_enabled( who ) ) {
        return hits;
    }
    const ExploredItemMemory *const mem = get_memory_const( who );
    if( mem == nullptr || mem->empty() ) {
        return hits;
    }

    const std::unordered_set<itype_id> matched_types =
        collect_matching_types_in_memory( *mem, term, who.world() );
    if( matched_types.empty() ) {
        return hits;
    }

    for( const auto &[omt, bucket] : mem->buckets() ) {
        if( rl_dist( origin.xy(), omt.xy() ) > radius ) {
            continue;
        }
        std::map<itype_id, int> omt_counts;
        for( const auto &[tile_idx, items] : bucket.tiles ) {
            ( void )tile_idx;
            for( const remembered_item_count &entry : items ) {
                if( matched_types.count( entry.type ) > 0 ) {
                    omt_counts[entry.type] += entry.count;
                }
            }
        }
        if( !omt_counts.empty() ) {
            std::vector<remembered_item_count> agg;
            agg.reserve( omt_counts.size() );
            for( const auto &[tid, cnt] : omt_counts ) {
                agg.push_back( { tid, cnt } );
            }
            hits.push_back( { omt, std::move( agg ) } );
        }
    }

    std::sort( hits.begin(), hits.end(),
    [&origin]( const overmap_item_search_hit & lhs, const overmap_item_search_hit & rhs ) {
        const float dl = trig_dist( origin, lhs.omt );
        const float dr = trig_dist( origin, rhs.omt );
        if( dl != dr ) {
            return dl < dr;
        }
        return std::make_tuple( lhs.omt.z(), lhs.omt.y(), lhs.omt.x() ) <
               std::make_tuple( rhs.omt.z(), rhs.omt.y(), rhs.omt.x() );
    } );
    return hits;
}

std::vector<remembered_item_count> matching_explored_items_at_omt(
    const Character &who, const tripoint_abs_omt &omt, const std::string &term )
{
    std::vector<remembered_item_count> agg;
    if( term.empty() || !is_explored_item_search_enabled( who ) ) {
        return agg;
    }
    const ExploredItemMemory *const mem = get_memory_const( who );
    if( mem == nullptr ) {
        return agg;
    }
    const auto bit = mem->buckets().find( omt );
    if( bit == mem->buckets().end() ) {
        return agg;
    }

    const std::function<bool( const item & )> filter_fn =
        item_filter_from_string( term, who.world() );
    std::map<itype_id, int> omt_counts;
    for( const auto &[tile_idx, items] : bit->second.tiles ) {
        ( void )tile_idx;
        for( const remembered_item_count &entry : items ) {
            if( !item::type_is_defined( entry.type ) ) {
                continue;
            }
            if( omt_counts.count( entry.type ) > 0 ) {
                omt_counts[entry.type] += entry.count;
                continue;
            }
            const item proto( entry.type, calendar::turn_zero );
            if( filter_fn( proto ) ) {
                omt_counts[entry.type] += entry.count;
            }
        }
    }
    agg.reserve( omt_counts.size() );
    for( const auto &[tid, cnt] : omt_counts ) {
        agg.push_back( { tid, cnt } );
    }
    return agg;
}

} // namespace ccb::domains::items
