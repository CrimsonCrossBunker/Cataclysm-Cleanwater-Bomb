#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
namespace
{
using wet_fn_t = std::function<bool( point, double, double, double, bool )>;

struct crossing_path {
    std::optional<std::size_t> seg_id;
    wide_route route;
    std::vector<point> points;
    bool mapped = false;
};

struct span_junction_state {
    double lo = 0.0;
    double hi = 0.0;
    bool local = false;
};

wide_route mapped_route_from_segment( const road_segment &road )
{
    const point offset = point( SEEX, SEEY ) +
                         ( road.lanes >= 4 ? highway_alignment( road ) : point::zero );
    return wide_route{ road.begin *road_span + offset, road.end *road_span + offset,
                       road.lanes, road.lanes >= 4, road.lanes < 4 ? 8 : 0 };
}

void append_local_cross_junction( std::vector<span_junction_state> &out,
                                  const wide_bridge_span &span, const wide_route &jr,
                                  const highway_stroke &other, bool is_local,
                                  const std::function<bool( point )> &on_land )
{
    if( std::abs( other.east * span.east + other.south * span.south ) >= 0.7 ) {
        return;
    }
    const double j_ac_lo = std::min( span.across( jr.begin ), span.across( jr.end ) ) -
                           other.half_width - highway_shoulder;
    const double j_ac_hi = std::max( span.across( jr.begin ), span.across( jr.end ) ) +
                           other.half_width + highway_shoulder;
    if( j_ac_hi < span.across_low || j_ac_lo > span.across_high ||
        ( !on_land( jr.begin ) && !on_land( jr.end ) ) ) {
        return;
    }
    const double s0 = span.station( jr.begin );
    const double s1 = span.station( jr.end );
    const double pad = other.half_width + highway_shoulder + 2.0;
    out.push_back( { std::min( s0, s1 ) - pad, std::max( s0, s1 ) + pad, is_local } );
}

bool local_portal_clear( const wide_bridge_span &span,
                         const std::vector<span_junction_state> &cross_juncs,
                         double half_width, double along, bool low_end, bool include_local,
                         const wet_fn_t &wet )
{
    const double portal_dir = low_end ? 1.0 : -1.0;
    for( const double probe_s : {
             along, along + portal_dir * 4.0
         } ) {
        if( wet( span.at( probe_s ), span.east, span.south, half_width, true ) ) {
            return false;
        }
    }
    for( const double probe_s : {
             along, along + portal_dir * 4.0, along + portal_dir * 12.0
         } ) {
        for( const span_junction_state &cj : cross_juncs ) {
            if( ( include_local || !cj.local ) && probe_s >= cj.lo - 6.0 && probe_s <= cj.hi + 6.0 ) {
                return false;
            }
        }
    }
    return true;
}

double local_min_safe_run( const ccb::sim::WorldRuntime *const world,
                           const wide_bridge_span &span, double portal )
{
    const double g = surface_elevation( world, point_abs_ms( span.at( portal ) ) );
    const double rise = std::max( 0.0, span.deck_height - g );
    return std::max<double>( road_span, 1.5 * rise / 0.25 );
}

bool local_crowds_major( const ccb::sim::WorldRuntime *const world, const wide_bridge_span &span,
                         const std::vector<span_junction_state> &cross_juncs, double portal,
                         bool low_end )
{
    const double mr = local_min_safe_run( world, span, portal );
    return std::any_of( cross_juncs.begin(), cross_juncs.end(),
    [&]( const span_junction_state & cj ) {
        if( cj.local ) {
            return false;
        }
        return low_end ? ( cj.hi <= portal && portal - cj.hi < mr ) :
               ( cj.lo >= portal && cj.lo - portal < mr );
    } );
}

bool push_local_portal( wide_bridge_span &span, const std::vector<span_junction_state> &cross_juncs,
                        double half_width, bool low_end, const wet_fn_t &wet )
{
    double &portal = low_end ? span.low : span.high;
    const double step_delta = low_end ? -6.0 : 6.0;
    for( int step = 0; step < 64 && !local_portal_clear( span, cross_juncs, half_width,
            portal, low_end, false, wet ); ++step ) {
        const double next = portal + step_delta;
        if( low_end ? ( next >= span.high ) : ( next <= span.low ) ) {
            break;
        }
        portal = next;
    }
    return local_portal_clear( span, cross_juncs, half_width, portal, low_end, false, wet );
}

void refine_local_portal( const ccb::sim::WorldRuntime *const world, wide_bridge_span &span,
                          const std::vector<span_junction_state> &cross_juncs, double half_width,
                          bool low_end, bool mapped, const wet_fn_t &wet )
{
    double &portal = low_end ? span.low : span.high;
    const double step_delta = low_end ? -6.0 : 6.0;
    if( local_crowds_major( world, span, cross_juncs, portal, low_end ) ) {
        double cand = portal;
        for( int step = 0; step < 16; ++step ) {
            cand += step_delta;
            const double span_len = low_end ? ( span.high - cand ) : ( cand - span.low );
            if( span_len <= 0.0 ) {
                break;
            }
            if( !wet( span.at( cand ), span.east, span.south, half_width, true ) &&
                local_portal_clear( span, cross_juncs, half_width, cand, low_end, false, wet ) &&
                !local_crowds_major( world, span, cross_juncs, cand, low_end ) &&
                ( mapped || span_len <= 40 * road_span ) ) {
                portal = cand;
                break;
            }
        }
    }
    const double setback_cand = portal + ( low_end ? -12.0 : 12.0 );
    if( local_portal_clear( span, cross_juncs, half_width, setback_cand, low_end, true, wet ) &&
        !wet( span.at( setback_cand ), span.east, span.south, half_width, true ) ) {
        const double mr = local_min_safe_run( world, span, setback_cand );
        const bool ok = std::none_of( cross_juncs.begin(), cross_juncs.end(),
        [&]( const span_junction_state & cj ) {
            const double cur_gap = low_end ? ( portal - cj.hi ) : ( cj.lo - portal );
            const double next_gap = low_end ? ( setback_cand - cj.hi ) : ( cj.lo - setback_cand );
            return cur_gap >= mr && next_gap < mr;
        } );
        if( ok ) {
            portal = setback_cand;
        }
    }
}

void compute_local_approach( const ccb::sim::WorldRuntime *const world, wide_bridge_span &span,
                             const std::vector<span_junction_state> &cross_juncs, bool low_end )
{
    double &approach = low_end ? span.low_approach : span.high_approach;
    double &end_height = low_end ? span.low_height : span.high_height;
    const double portal = low_end ? span.low : span.high;
    const double sign = low_end ? -1.0 : 1.0;
    for( int pass = 0; pass < 3; ++pass ) {
        end_height = surface_elevation( world, point_abs_ms( span.at( portal + sign * approach ) ) );
        approach = std::max( approach, 1.5 * std::abs( span.deck_height - end_height ) / 0.08 );
    }
    const double mr = local_min_safe_run( world, span, portal );
    for( const span_junction_state &cj : cross_juncs ) {
        if( low_end ? ( cj.hi <= portal ) : ( cj.lo >= portal ) ) {
            const double gap = low_end ? ( portal - cj.hi ) : ( cj.lo - portal );
            if( ( !cj.local && gap >= 8.0 ) || ( cj.local && gap >= mr ) ) {
                approach = std::min( approach, gap );
            }
        }
    }
}

void collect_arterial_axis_paths( const place &city, const street_layout &/*layout*/,
                                  const street_axis &axis, bool vertical, point_abs_omt origin,
                                  int side, const std::vector<road_cell> &roads,
                                  std::vector<crossing_path> &paths )
{
    const point first = origin.raw() - city.position.raw();
    const int begin = vertical ? first.y : first.x;
    const int end = begin + side;
    const int across = vertical ? first.x : first.y;
    const int k_lo = axis.sector_at( across );
    const int k_hi = axis.sector_at( across + side );
    const int bridge_stride = std::max( 2, ( 65 + axis.superblock_span() - 1 ) /
                                        axis.superblock_span() );
    for( int k = k_lo; k <= k_hi + 1; ++k ) {
        if( std::abs( k ) % bridge_stride != 0 ) {
            continue;
        }
        const int line = axis.arterial_coord( k );
        if( line < across || line >= across + side ) {
            continue;
        }
        std::vector<point> path;
        const auto flush = [&]() {
            if( path.size() > 1 ) {
                paths.push_back( { std::nullopt, { path.front(), path.back(), 4, false }, path, false } );
            }
            path.clear();
        };
        for( int t = begin; t < end; ++t ) {
            const point relative = vertical ? point( line, t ) : point( t, line );
            const point cell = relative - first;
            if( cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side ||
                !om_lines::has_segment( roads[cell.y * side + cell.x].arterial_connections,
                                        vertical ? om_direction::type::south : om_direction::type::east ) ) {
                flush();
                continue;
            }
            path.push_back( ( city.position.raw() + relative ) * road_span +
                            point( 2 * SEEX, 2 * SEEY ) );
        }
        flush();
    }
}

void collect_crossing_paths( const ccb::sim::WorldRuntime *const world, point_abs_omt origin,
                             int side, bool mapped, bool arterials,
                             std::vector<crossing_path> &paths,
                             std::vector<wide_route> &junction_roads,
                             std::vector<bool> &junction_is_local )
{
    const point box_from = origin.raw();
    const point box_to = origin.raw() + point( side - 1, side - 1 );
    const point clip_min = origin.raw() * road_span;
    const point clip_max = ( origin.raw() + point( side, side ) ) * road_span - point::south_east;
    if( mapped ) {
        const transport_atlas &atlas = get_transport_atlas();
        const point lo_grid = divide_xy_round_to_minus_infinity( box_from, bucket_width );
        const point hi_grid = divide_xy_round_to_minus_infinity( box_to, bucket_width );
        std::set<std::size_t> ids;
        for( int gy = lo_grid.y; gy <= hi_grid.y; ++gy ) {
            for( int gx = lo_grid.x; gx <= hi_grid.x; ++gx ) {
                if( const auto b = atlas.buckets.find( point( gx, gy ) ); b != atlas.buckets.end() ) {
                    ids.insert( b->second.begin(), b->second.end() );
                }
            }
        }
        for( std::size_t id : ids ) {
            const road_segment &road = atlas.segments[id];
            if( road.min().x > box_to.x || road.min().y > box_to.y ||
                road.max().x < box_from.x || road.max().y < box_from.y ) {
                continue;
            }
            const wide_route route = mapped_route_from_segment( road );
            junction_roads.push_back( route );
            junction_is_local.push_back( false );
            const auto clipped = clip_highway_stroke( route, make_highway_stroke( route ),
                                 clip_min, clip_max );
            if( clipped && clipped->first != clipped->second ) {
                paths.push_back( { id, route, { clipped->first, clipped->second }, true } );
            }
        }
    }
    if( !arterials ) {
        return;
    }
    const auto roads = road_network_impl( world, origin, side, side, true, 4 );
    append_procedural_junction_roads( world, origin, side, side, roads, junction_roads, junction_is_local );
    std::set<std::size_t> owners;
    const point_abs_om lo = project_to<coords::om>( origin );
    const point_abs_om hi = project_to<coords::om>( origin + point( side - 1, side - 1 ) );
    for( int y = lo.y(); y <= hi.y(); ++y ) {
        for( int x = lo.x(); x <= hi.x(); ++x ) {
            for( const urban_district &district : urban_districts_in( point_abs_om( x, y ) ) ) {
                owners.insert( district.city_index );
            }
        }
    }
    for( const std::size_t id : owners ) {
        const place &city = cities()[id];
        street_layout layout = layout_for( city );
        layout.rows.seed = street_hash( city.position.x() );
        layout.columns.seed = street_hash( city.position.y() );
        collect_arterial_axis_paths( city, layout, layout.rows, false, origin, side, roads, paths );
        collect_arterial_axis_paths( city, layout, layout.columns, true, origin, side, roads, paths );
    }
}

std::vector<point> build_path_samples( const crossing_path &path, const highway_stroke &stroke )
{
    std::vector<point> samples;
    samples.push_back( path.points.front() );
    if( path.mapped ) {
        const point start = path.points.front() - path.route.begin;
        const point end = path.points.back() - path.route.begin;
        const double first = start.x * stroke.east + start.y * stroke.south;
        const double last = end.x * stroke.east + end.y * stroke.south;
        for( std::int64_t offset = static_cast<std::int64_t>( std::ceil( first / 6.0 ) ) * 6;
             static_cast<double>( offset ) < last; offset += 6 ) {
            const double t = static_cast<double>( offset );
            samples.push_back( path.route.begin + point( std::lround( t * stroke.east ),
                               std::lround( t * stroke.south ) ) );
        }
        samples.push_back( path.points.back() );
        return samples;
    }
    for( std::size_t i = 1; i < path.points.size(); ++i ) {
        const point delta = path.points[i] - path.points[i - 1];
        const int steps = std::max( 1, static_cast<int>( std::ceil( std::hypot( delta.x, delta.y ) / 6.0 ) ) );
        for( int step = 1; step <= steps; ++step ) {
            samples.push_back( path.points[i - 1] + point(
                                   std::lround( delta.x * step / static_cast<double>( steps ) ),
                                   std::lround( delta.y * step / static_cast<double>( steps ) ) ) );
        }
    }
    return samples;
}

void build_span_for_wet_interval( const ccb::sim::WorldRuntime *const world,
                                  const crossing_path &path, const highway_stroke &/*stroke*/,
                                  double half_width, double dir_east, double dir_south,
                                  point a, point b, const std::set<std::size_t> &path_junctions,
                                  const highway_route_index &junctions,
                                  const std::vector<wide_route> &junction_roads,
                                  const std::vector<bool> &junction_is_local,
                                  const std::function<bool( point )> &on_land,
                                  const wet_fn_t &wet,
                                  const std::function<void( std::size_t )> &emit_component,
                                  std::vector<wide_bridge_span> &result )
{
    wide_bridge_span span;
    span.east = dir_east;
    span.south = dir_south;
    const double st_a = span.station( a );
    const double st_b = span.station( b );
    span.low = std::min( st_a, st_b );
    span.high = std::max( st_a, st_b );
    if( !path.mapped && ( span.high - span.low ) > 36 * road_span ) {
        return;
    }
    const double center = span.across( path.route.begin );
    span.across_low = center - half_width;
    span.across_high = center + half_width;
    std::vector<span_junction_state> cross_juncs;
    for( const std::size_t index : path_junctions ) {
        append_local_cross_junction( cross_juncs, span, junction_roads[index],
                                     junctions.strokes[index], junction_is_local[index], on_land );
    }
    if( !push_local_portal( span, cross_juncs, half_width, true, wet ) ||
        !push_local_portal( span, cross_juncs, half_width, false, wet ) ) {
        if( path.mapped && path.seg_id ) {
            emit_component( *path.seg_id );
        }
        return;
    }
    const auto compute_deck_height = [&]() {
        double h = std::max( surface_elevation( world, point_abs_ms( span.at( span.low ) ) ),
                             surface_elevation( world, point_abs_ms( span.at( span.high ) ) ) );
        for( std::int64_t offset = 0; span.low + static_cast<double>( offset ) <= span.high; offset += 6 ) {
            const point_abs_ms p( span.at( span.low + static_cast<double>( offset ) ) );
            if( const auto level = generated_water_surface( world, p ) ) {
                h = std::max( h, level->metres + span.clearance );
            }
        }
        return h;
    };
    span.deck_height = compute_deck_height();
    refine_local_portal( world, span, cross_juncs, half_width, true, path.mapped, wet );
    refine_local_portal( world, span, cross_juncs, half_width, false, path.mapped, wet );
    span.deck_height = compute_deck_height();
    compute_local_approach( world, span, cross_juncs, true );
    compute_local_approach( world, span, cross_juncs, false );
    span.low_height = surface_elevation( world, point_abs_ms( span.at( span.low - span.low_approach ) ) );
    span.high_height = surface_elevation( world, point_abs_ms( span.at( span.high + span.high_approach ) ) );
    wide_route crossing = path.route;
    crossing.begin = span.at( span.low - span.low_approach );
    crossing.end = span.at( span.high + span.high_approach );
    span.connections.push_back( crossing );
    if( std::none_of( result.begin(), result.end(), [&]( const wide_bridge_span & other ) {
    return std::abs( other.low - span.low ) < 1.0 &&
               std::abs( other.high - span.high ) < 1.0 &&
               std::abs( other.across_low - span.across_low ) < 1.0 &&
               std::abs( other.east - span.east ) < 0.001 &&
               std::abs( other.south - span.south ) < 0.001;
    } ) ) {
        result.push_back( std::move( span ) );
    }
}
void emit_component_spans_in_window( const ccb::sim::WorldRuntime *const world, std::size_t seg_id,
                                     bool arterials, point clip_min, point clip_max,
                                     std::unordered_set<std::size_t> &handled_component_segs,
                                     std::vector<wide_bridge_span> &result )
{
    const mapped_water_component_owner comp =
        resolve_mapped_water_component( world, seg_id, arterials );
    handled_component_segs.insert( comp->segment_ids.begin(), comp->segment_ids.end() );
    for( const wide_bridge_span &sp : comp->spans ) {
        const double ext_lo = sp.low - ( sp.has_low_ramp ? sp.low_approach : 0.0 );
        const double ext_hi = sp.high + ( sp.has_high_ramp ? sp.high_approach : 0.0 );
        const point mid = sp.at( ( ext_lo + ext_hi ) * 0.5 );
        if( mid.x >= clip_min.x - road_span * 64 && mid.x <= clip_max.x + road_span * 64 &&
            mid.y >= clip_min.y - road_span * 64 && mid.y <= clip_max.y + road_span * 64 ) {
            wide_bridge_span copy = sp;
            result.push_back( std::move( copy ) );
        }
    }
}

void process_crossing_path_spans( const ccb::sim::WorldRuntime *const world,
                                  const crossing_path &path,
                                  const highway_route_index &junctions,
                                  const std::vector<wide_route> &junction_roads,
                                  const std::vector<bool> &junction_is_local,
                                  const std::function<bool( point )> &on_land,
                                  const wet_fn_t &wet,
                                  const std::function<void( std::size_t )> &emit_component,
                                  std::unordered_set<std::size_t> &handled_component_segs,
                                  std::vector<wide_bridge_span> &result )
{
    if( path.seg_id && handled_component_segs.count( *path.seg_id ) ) {
        return;
    }
    const highway_stroke stroke = make_highway_stroke( path.route );
    if( stroke.length < 1.0 ) {
        return;
    }
    const std::set<std::size_t> path_junctions = junctions.crossing_candidates( path.route, stroke );
    const double half_width = stroke.half_width + highway_shoulder;
    const std::vector<point> samples = build_path_samples( path, stroke );
    double dir_east = stroke.east;
    double dir_south = stroke.south;
    if( std::abs( dir_east ) >= std::abs( dir_south ) ? dir_east < 0.0 : dir_south < 0.0 ) {
        dir_east = -dir_east;
        dir_south = -dir_south;
    }
    if( path.mapped && path.seg_id &&
        ( wet( samples.front(), dir_east, dir_south, half_width, false ) ||
          wet( samples.back(), dir_east, dir_south, half_width, false ) ) ) {
        emit_component( *path.seg_id );
        return;
    }
    for( std::size_t i = 0; i < samples.size(); ) {
        if( !wet( samples[i], dir_east, dir_south, half_width, false ) ) {
            ++i;
            continue;
        }
        const std::size_t first = i;
        while( i < samples.size() && wet( samples[i], dir_east, dir_south, half_width, false ) ) {
            ++i;
        }
        if( first == 0 || i == samples.size() ) {
            continue;
        }
        const std::size_t prev_count = result.size();
        build_span_for_wet_interval( world, path, stroke, half_width, dir_east, dir_south,
                                     samples[first - 1], samples[i], path_junctions, junctions,
                                     junction_roads, junction_is_local, on_land, wet, emit_component,
                                     result );
        if( result.size() == prev_count && path.mapped && path.seg_id &&
            handled_component_segs.count( *path.seg_id ) ) {
            break;
        }
    }
}
} // namespace

std::vector<wide_bridge_span> collect_wide_bridge_spans(
    const ccb::sim::WorldRuntime *const world, point_abs_omt bucket, bool mapped, bool arterials )
{
    constexpr int reach = 64;
    constexpr int side = 3 * reach;
    const point_abs_omt origin = bucket - point( reach, reach );
    const auto water = raster( origin, side, side );
    if( std::all_of( water.begin(), water.end(), []( terrain t ) {
    return t == terrain::land;
} ) ) {
        return {};
    }
    std::vector<crossing_path> paths;
    std::vector<wide_route> junction_roads;
    std::vector<bool> junction_is_local;
    collect_crossing_paths( world, origin, side, mapped, arterials, paths, junction_roads,
                            junction_is_local );
    const highway_route_index junctions( junction_roads, origin.raw() * road_span,
                                         ( origin.raw() + point( side, side ) ) * road_span, 6 );
    std::vector<wide_bridge_span> result;
    std::unordered_map<point_abs_omt, std::array<terrain, road_span *road_span>> shore_cache;
    std::unordered_map<point_abs_omt, bool> shore_near_cache;
    std::unordered_set<std::size_t> handled_component_segs;
    const auto local_wet_tile = [&]( point sample, bool check_shore ) {
        const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( sample ) );
        const point cell = tile.raw() - origin.raw();
        if( cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side ||
            water[cell.y * side + cell.x] != terrain::land ) {
            return true;
        }
        if( !check_shore ) {
            return false;
        }
        auto near_it = shore_near_cache.find( tile );
        if( near_it == shore_near_cache.end() ) {
            std::array<terrain, road_span *road_span> kinds{};
            const bool near_water = shoreline_water_tiles( world, tile, kinds );
            near_it = shore_near_cache.emplace( tile, near_water ).first;
            if( near_water ) {
                shore_cache.emplace( tile, kinds );
            }
        }
        if( !near_it->second ) {
            return false;
        }
        const point local = sample - project_to<coords::ms>( tile ).raw();
        return local.x >= 0 && local.y >= 0 && local.x < road_span && local.y < road_span &&
               shore_cache[tile][local.y * road_span + local.x] != terrain::land;
    };
    const point clip_min = origin.raw() * road_span;
    const point clip_max = ( origin.raw() + point( side, side ) ) * road_span - point::south_east;
    const auto emit_component = [&]( std::size_t seg_id ) {
        emit_component_spans_in_window( world, seg_id, arterials, clip_min, clip_max,
                                        handled_component_segs, result );
    };
    const auto on_land = [&]( point p ) {
        const point c = project_to<coords::omt>( point_abs_ms( p ) ).raw() - origin.raw();
        return c.x >= 0 && c.y >= 0 && c.x < side && c.y < side &&
               water[c.y * side + c.x] == terrain::land;
    };
    const wet_fn_t wet = [&]( point p, double east, double south, double hw, bool check_shore ) {
        return span_cross_section_wet( p, east, south, hw, check_shore, local_wet_tile );
    };
    for( const crossing_path &path : paths ) {
        process_crossing_path_spans( world, path, junctions, junction_roads, junction_is_local,
                                     on_land, wet, emit_component, handled_component_segs, result );
    }
    return result;
}
} // namespace north_america::transport_detail
