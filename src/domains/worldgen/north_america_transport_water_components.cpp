#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"
#include "domains/worldgen/north_america_transport_water_internal.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <queue>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
namespace
{

std::vector<std::size_t> collect_water_comp_segments( const transport_atlas &atlas,
        std::size_t seed_seg, const wet_fn_t &global_wet,
        std::unordered_map<std::size_t, analyzed_segment> &analyzed )
{
    const road_segment &seed_raw = atlas.segments[seed_seg];
    const bool want_wide = seed_raw.lanes >= 4;
    const point seed_mid = ( seed_raw.begin + seed_raw.end ) / 2;
    std::vector<std::size_t> comp_segs;
    std::queue<std::size_t> pending;
    std::unordered_set<std::size_t> seen{ seed_seg };
    pending.push( seed_seg );
    while( !pending.empty() ) {
        const std::size_t cur_id = pending.front();
        pending.pop();
        comp_segs.push_back( cur_id );
        analyzed_segment a = analyze_water_segment( atlas, cur_id, global_wet );
        const bool lo_expand = a.wet_begin || a.shore_near_begin;
        const bool hi_expand = a.wet_end || a.shore_near_end;
        const point lo_v = a.os.omt_lo;
        const point hi_v = a.os.omt_hi;
        analyzed.emplace( cur_id, std::move( a ) );
        const auto enqueue_vertex = [&]( point vertex ) {
            const auto ep_it = atlas.endpoint_segments.find( vertex );
            if( ep_it == atlas.endpoint_segments.end() ) {
                return;
            }
            for( std::size_t other_id : ep_it->second ) {
                if( seen.size() >= 256 || seen.count( other_id ) ) {
                    continue;
                }
                const road_segment &other = atlas.segments[other_id];
                if( ( other.lanes >= 4 ) != want_wide ) {
                    continue;
                }
                const point mid = ( other.begin + other.end ) / 2;
                if( std::max( std::abs( mid.x - seed_mid.x ), std::abs( mid.y - seed_mid.y ) ) <= 1024 ) {
                    seen.insert( other_id );
                    pending.push( other_id );
                }
            }
        };
        if( lo_expand ) {
            enqueue_vertex( lo_v );
        }
        if( hi_expand ) {
            enqueue_vertex( hi_v );
        }
    }
    std::sort( comp_segs.begin(), comp_segs.end() );
    return comp_segs;
}

std::vector<bridge_cross_junction> compute_portal_cross_junctions(
    const ccb::sim::WorldRuntime *const world, const transport_atlas &atlas, bool arterials,
    const wide_bridge_span &span, const oriented_mapped_segment &os, double along )
{
    std::vector<bridge_cross_junction> result;
    const point center_ms = span.at( along );
    const point_abs_omt center_omt = project_to<coords::omt>( point_abs_ms( center_ms ) );
    const point box_from = center_omt.raw() - point( 28, 28 );
    const point box_to = center_omt.raw() + point( 28, 28 );
    std::vector<wide_route> j_roads;
    std::vector<bool> j_local;
    const auto is_highway_elbow = [&]( const road_segment & other, point vertex ) {
        if( ( other.begin != vertex && other.end != vertex ) ||
            ( ( other.lanes >= 4 ) != ( os.route.lanes >= 4 ) ) ) {
            return false;
        }
        const auto ep_it = atlas.endpoint_segments.find( vertex );
        if( ep_it == atlas.endpoint_segments.end() ) {
            return false;
        }
        int same_deg = 0;
        for( std::size_t adj_id : ep_it->second ) {
            if( ( atlas.segments[adj_id].lanes >= 4 ) == ( os.route.lanes >= 4 ) ) {
                ++same_deg;
            }
        }
        return same_deg == 2;
    };
    const auto lo_grid = divide_xy_round_to_minus_infinity( box_from, bucket_width );
    const auto hi_grid = divide_xy_round_to_minus_infinity( box_to, bucket_width );
    std::set<std::size_t> ids;
    for( int gy = lo_grid.y; gy <= hi_grid.y; ++gy ) {
        for( int gx = lo_grid.x; gx <= hi_grid.x; ++gx ) {
            if( const auto b = atlas.buckets.find( point( gx, gy ) ); b != atlas.buckets.end() ) {
                ids.insert( b->second.begin(), b->second.end() );
            }
        }
    }
    for( std::size_t j_id : ids ) {
        if( j_id == os.seg_id ) {
            continue;
        }
        const road_segment &road = atlas.segments[j_id];
        if( road.min().x > box_to.x || road.min().y > box_to.y ||
            road.max().x < box_from.x || road.max().y < box_from.y ||
            is_highway_elbow( road, os.omt_lo ) || is_highway_elbow( road, os.omt_hi ) ) {
            continue;
        }
        j_roads.push_back( mapped_route_from_segment( road ) );
        j_local.push_back( road.lanes < 4 );
    }
    if( arterials && in_urban_footprint( center_omt, 32 ) ) {
        const point_abs_omt local_origin( box_from );
        constexpr int jside = 57;
        const auto roads = road_network_impl( world, local_origin, jside, jside, true, 4 );
        append_procedural_junction_roads( world, local_origin, jside, jside, roads, j_roads, j_local );
    }
    const auto on_land = [world]( point p ) {
        return atlas_terrain_at( world, project_to<coords::omt>( point_abs_ms( p ) ) ) == terrain::land;
    };
    for( std::size_t idx = 0; idx < j_roads.size(); ++idx ) {
        append_cross_junction( result, span, j_roads[idx], make_highway_stroke( j_roads[idx] ),
                               j_local[idx], on_land );
    }
    return result;
}

std::vector<comp_candidate> build_component_candidates(
    const ccb::sim::WorldRuntime *const world, const transport_atlas &atlas, bool arterials,
    const std::vector<std::size_t> &comp_segs,
    const std::unordered_map<std::size_t, analyzed_segment> &analyzed,
    const std::unordered_map<point, int> &vertex_comp_deg, const wet_fn_t &global_wet )
{
    std::vector<comp_candidate> cands;
    for( std::size_t seg_id : comp_segs ) {
        const analyzed_segment &a = analyzed.at( seg_id );
        const oriented_mapped_segment &os = a.os;
        if( os.stroke.length < 1.0 ) {
            continue;
        }
        const bool lo_has_nbr = vertex_comp_deg.at( os.omt_lo ) > 1;
        const bool hi_has_nbr = vertex_comp_deg.at( os.omt_hi ) > 1;
        const bool collinear_lo = has_collinear_atlas_neighbor(
                                      atlas, seg_id, os.omt_lo, -os.dir_east, -os.dir_south, os.route.lanes );
        const bool collinear_hi = has_collinear_atlas_neighbor(
                                      atlas, seg_id, os.omt_hi, os.dir_east, os.dir_south, os.route.lanes );
        const double miter_pad = os.half_width;
        for( const auto &iv : a.wet_intervals ) {
            const bool has_low_ramp = iv.first > 0;
            const bool has_high_ramp = iv.second < a.samples.size();
            if( ( !has_low_ramp && !lo_has_nbr ) || ( !has_high_ramp && !hi_has_nbr ) ) {
                continue;
            }
            comp_candidate cand;
            cand.seg_id = seg_id;
            cand.omt_lo = os.omt_lo;
            cand.omt_hi = os.omt_hi;
            cand.st_lo = os.st_lo;
            cand.st_hi = os.st_hi;
            cand.collinear_lo = collinear_lo;
            cand.collinear_hi = collinear_hi;
            cand.span.east = os.dir_east;
            cand.span.south = os.dir_south;
            cand.span.has_low_ramp = has_low_ramp;
            cand.span.has_high_ramp = has_high_ramp;
            cand.span.low = has_low_ramp ? cand.span.station( a.samples[iv.first - 1] ) :
                            ( os.st_lo - miter_pad );
            cand.span.high = has_high_ramp ? cand.span.station( a.samples[iv.second] ) :
                             ( os.st_hi + miter_pad );
            if( !has_low_ramp ) {
                cand.span.low_approach = 0.0;
            }
            if( !has_high_ramp ) {
                cand.span.high_approach = 0.0;
            }
            const double center = cand.span.across( os.p_lo );
            cand.span.across_low = center - os.half_width;
            cand.span.across_high = center + os.half_width;
            if( has_low_ramp ) {
                auto lj = compute_portal_cross_junctions( world, atlas, arterials, cand.span, os,
                          cand.span.low );
                cand.cross_juncs.insert( cand.cross_juncs.end(), lj.begin(), lj.end() );
            }
            if( has_high_ramp ) {
                auto hj = compute_portal_cross_junctions( world, atlas, arterials, cand.span, os,
                          cand.span.high );
                cand.cross_juncs.insert( cand.cross_juncs.end(), hj.begin(), hj.end() );
            }
            const double low_floor = collinear_lo ? std::numeric_limits<double>::lowest() : os.st_lo;
            const double high_ceil = collinear_hi ? std::numeric_limits<double>::max() : os.st_hi;
            if( has_low_ramp &&
                !push_portal_onto_bank( cand.span, cand.cross_juncs, os.half_width, true,
                                        low_floor, cand.span.high, global_wet ) &&
                ( bridge_portal_junction_blocked( cand.cross_juncs, cand.span.low, true, false ) ||
                  global_wet( cand.span.at( os.st_lo ), cand.span.east, cand.span.south,
                              os.half_width, false ) ) ) {
                continue;
            }
            if( has_high_ramp &&
                !push_portal_onto_bank( cand.span, cand.cross_juncs, os.half_width, false,
                                        cand.span.low, high_ceil, global_wet ) &&
                ( bridge_portal_junction_blocked( cand.cross_juncs, cand.span.high, false, false ) ||
                  global_wet( cand.span.at( os.st_hi ), cand.span.east, cand.span.south,
                              os.half_width, false ) ) ) {
                continue;
            }
            cands.push_back( std::move( cand ) );
        }
    }
    return cands;
}

void prune_unramped_water_spans( std::vector<comp_candidate> &cands )
{
    bool pruned = false;
    do {
        pruned = false;
        const auto touches_vertex = [&]( std::size_t idx, point vertex ) {
            const comp_candidate &other = cands[idx];
            return ( !other.span.has_low_ramp && other.omt_lo == vertex ) ||
                   ( !other.span.has_high_ramp && other.omt_hi == vertex );
        };
        for( std::size_t i = 0; i < cands.size(); ++i ) {
            if( cands[i].drop ) {
                continue;
            }
            const auto has_partner = [&]( point vertex ) {
                for( std::size_t j = 0; j < cands.size(); ++j ) {
                    if( j != i && !cands[j].drop && touches_vertex( j, vertex ) ) {
                        return true;
                    }
                }
                return false;
            };
            if( ( !cands[i].span.has_low_ramp && !has_partner( cands[i].omt_lo ) ) ||
                ( !cands[i].span.has_high_ramp && !has_partner( cands[i].omt_hi ) ) ) {
                cands[i].drop = true;
                pruned = true;
            }
        }
    } while( pruned );
}

double compute_comp_group_deck_height( const ccb::sim::WorldRuntime *const world,
                                       const std::vector<comp_candidate> &cands,
                                       const std::vector<std::size_t> &group )
{
    double deck = std::numeric_limits<double>::lowest();
    for( std::size_t idx : group ) {
        const wide_bridge_span &sp = cands[idx].span;
        if( sp.has_low_ramp ) {
            deck = std::max( deck, surface_elevation( world, point_abs_ms( sp.at( sp.low ) ) ) );
        }
        if( sp.has_high_ramp ) {
            deck = std::max( deck, surface_elevation( world, point_abs_ms( sp.at( sp.high ) ) ) );
        }
        const double t_lo = std::max( sp.low, cands[idx].st_lo );
        const double t_hi = std::min( sp.high, cands[idx].st_hi );
        for( std::int64_t offset = 0; t_lo + static_cast<double>( offset ) <= t_hi; offset += 6 ) {
            if( const auto level = generated_water_surface(
                                       world, point_abs_ms( sp.at( t_lo + static_cast<double>( offset ) ) ) ) ) {
                deck = std::max( deck, level->metres + sp.clearance );
            }
        }
        if( const auto level = generated_water_surface( world, point_abs_ms( sp.at( t_hi ) ) ) ) {
            deck = std::max( deck, level->metres + sp.clearance );
        }
    }
    return deck;
}

void finalize_comp_span_group( const ccb::sim::WorldRuntime *const world,
                               std::vector<comp_candidate> &cands,
                               const std::unordered_map<std::size_t, analyzed_segment> &analyzed,
                               const std::vector<std::size_t> &group, const wet_fn_t &global_wet,
                               std::vector<wide_bridge_span> &out )
{
    double unified_deck = compute_comp_group_deck_height( world, cands, group );
    for( std::size_t idx : group ) {
        comp_candidate &c = cands[idx];
        c.span.deck_height = unified_deck;
        const analyzed_segment &a = analyzed.at( c.seg_id );
        const double low_floor = c.collinear_lo ? std::numeric_limits<double>::lowest() : c.st_lo;
        const double high_ceil = c.collinear_hi ? std::numeric_limits<double>::max() : c.st_hi;
        if( c.span.has_low_ramp ) {
            refine_bridge_portal( world, c.span, c.cross_juncs, a.os.half_width, true, true,
                                  low_floor, c.span.high, global_wet );
        }
        if( c.span.has_high_ramp ) {
            refine_bridge_portal( world, c.span, c.cross_juncs, a.os.half_width, false, true,
                                  c.span.low, high_ceil, global_wet );
        }
    }
    unified_deck = compute_comp_group_deck_height( world, cands, group );
    for( std::size_t idx : group ) {
        comp_candidate &c = cands[idx];
        wide_bridge_span &sp = c.span;
        sp.deck_height = unified_deck;
        if( sp.has_low_ramp ) {
            compute_bridge_approach( world, sp, c.cross_juncs, true );
            if( !c.collinear_lo ) {
                sp.low_approach = std::min( sp.low_approach, std::max( 1.0, sp.low - c.st_lo ) );
            }
            sp.low_height = surface_elevation( world, point_abs_ms( sp.at( sp.low - sp.low_approach ) ) );
        } else {
            sp.low_approach = 0.0;
            sp.low_height = unified_deck;
        }
        if( sp.has_high_ramp ) {
            compute_bridge_approach( world, sp, c.cross_juncs, false );
            if( !c.collinear_hi ) {
                sp.high_approach = std::min( sp.high_approach, std::max( 1.0, c.st_hi - sp.high ) );
            }
            sp.high_height = surface_elevation( world, point_abs_ms( sp.at( sp.high + sp.high_approach ) ) );
        } else {
            sp.high_approach = 0.0;
            sp.high_height = unified_deck;
        }
        const analyzed_segment &a = analyzed.at( c.seg_id );
        wide_route crossing = a.os.route;
        const double cross_lo = sp.has_low_ramp ?
                                ( c.collinear_lo ? ( sp.low - sp.low_approach ) :
                                  std::max( c.st_lo, sp.low - sp.low_approach ) ) : c.st_lo;
        const double cross_hi = sp.has_high_ramp ?
                                ( c.collinear_hi ? ( sp.high + sp.high_approach ) :
                                  std::min( c.st_hi, sp.high + sp.high_approach ) ) : c.st_hi;
        crossing.begin = sp.at( cross_lo );
        crossing.end = sp.at( cross_hi );
        sp.connections.push_back( crossing );
        add_unique_bridge_span( out, std::move( sp ) );
    }
}
} // namespace

mapped_water_component_owner resolve_mapped_water_component(
    const ccb::sim::WorldRuntime *const world, std::size_t seed_seg, bool arterials )
{
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    const std::uint64_t elev_bit = elevation_active( world ) ? 2ULL : 0ULL;
    const auto make_key = [arterials, elev_bit]( std::size_t seg_id ) {
        return ( static_cast<std::uint64_t>( seg_id ) << 2 ) |
               ( arterials ? 1ULL : 0ULL ) | elev_bit;
    };
    if( cache_owner != nullptr ) {
        if( const mapped_water_component_owner found =
                cache_owner->get_locked( cache_owner->water_components, make_key( seed_seg ),
                                         mapped_water_component_owner{} ) ) {
            return found;
        }
    }
    const transport_atlas &atlas = get_transport_atlas();
    const auto global_wet_tile = [world]( point sample, bool check_shore ) {
        if( check_shore ) {
            return atlas_shore_wet_at( world, sample );
        }
        return atlas_terrain_at( world, project_to<coords::omt>( point_abs_ms( sample ) ) ) !=
               terrain::land;
    };
    const wet_fn_t global_wet = [&global_wet_tile]( point p, double east, double south,
    double half_width, bool check_shore ) {
        return span_cross_section_wet( p, east, south, half_width, check_shore, global_wet_tile );
    };
    std::unordered_map<std::size_t, analyzed_segment> analyzed;
    std::vector<std::size_t> comp_segs =
        collect_water_comp_segments( atlas, seed_seg, global_wet, analyzed );
    std::unordered_map<point, int> vertex_comp_deg;
    for( std::size_t id : comp_segs ) {
        const analyzed_segment &a = analyzed.at( id );
        ++vertex_comp_deg[a.os.omt_lo];
        if( a.os.omt_hi != a.os.omt_lo ) {
            ++vertex_comp_deg[a.os.omt_hi];
        }
    }
    std::vector<comp_candidate> cands = build_component_candidates(
                                            world, atlas, arterials, comp_segs, analyzed, vertex_comp_deg, global_wet );
    prune_unramped_water_spans( cands );
    auto result = std::make_shared<mapped_water_component>();
    result->segment_ids = std::move( comp_segs );
    std::vector<bool> grouped( cands.size(), false );
    for( std::size_t i = 0; i < cands.size(); ++i ) {
        if( cands[i].drop || grouped[i] ) {
            continue;
        }
        std::vector<std::size_t> group;
        std::queue<std::size_t> q;
        q.push( i );
        grouped[i] = true;
        int ramp_count = 0;
        while( !q.empty() ) {
            const std::size_t cur = q.front();
            q.pop();
            group.push_back( cur );
            ramp_count += ( cands[cur].span.has_low_ramp ? 1 : 0 ) +
                          ( cands[cur].span.has_high_ramp ? 1 : 0 );
            const auto link_at = [&]( point vertex ) {
                for( std::size_t j = 0; j < cands.size(); ++j ) {
                    if( !cands[j].drop && !grouped[j] &&
                        ( ( !cands[j].span.has_low_ramp && cands[j].omt_lo == vertex ) ||
                          ( !cands[j].span.has_high_ramp && cands[j].omt_hi == vertex ) ) ) {
                        grouped[j] = true;
                        q.push( j );
                    }
                }
            };
            if( !cands[cur].span.has_low_ramp ) {
                link_at( cands[cur].omt_lo );
            }
            if( !cands[cur].span.has_high_ramp ) {
                link_at( cands[cur].omt_hi );
            }
        }
        if( ramp_count >= 2 ) {
            finalize_comp_span_group( world, cands, analyzed, group, global_wet, result->spans );
        }
    }
    if( cache_owner != nullptr ) {
        ccb::sim::OpaqueLock lock( cache_owner->mutex );
        for( std::size_t id : result->segment_ids ) {
            cache_owner->water_components.insert( 1024, make_key( id ), result );
        }
    }
    return result;
}
} // namespace north_america::transport_detail
