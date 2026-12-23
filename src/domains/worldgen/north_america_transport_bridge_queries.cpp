#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace transport_detail
{

wide_bridge_query::wide_bridge_query( const ccb::sim::WorldRuntime *const w, point_abs_omt tile,
                                      bool mapped, bool arterials ) :
    world( w ),
    owner( wide_bridge_spans_at( w, tile, mapped, arterials ) )
{
    const point center = project_to<coords::ms>( tile ).raw() + point( SEEX, SEEY );
    const double candidate_radius = std::hypot( SEEX, SEEY ) + 2.0;
    const double skirt_radius = candidate_radius + embankment_skirt_width;
    for( const wide_bridge_span &span : *owner ) {
        if( span.contains( center, candidate_radius ) ) {
            candidates.push_back( &span );
        }
        if( span.contains( center, skirt_radius ) ) {
            skirt_candidates.push_back( &span );
        }
    }
}

centerline_bridge_sample wide_bridge_query::centerline_sample( const wide_route &route, point p,
        double ground ) const
{
    centerline_bridge_sample result{ false, ground, std::numeric_limits<double>::max() };
    std::optional<double> elevation;
    for( const wide_bridge_span *span : skirt_candidates ) {
        if( !span->contains( p ) || !span->carries( route ) ) {
            continue;
        }
        const double h = span->height_at( world, p, ground );
        if( !elevation || h > *elevation ) {
            elevation = h;
        }
        const double band = std::abs( span->east ) + std::abs( span->south );
        const double along = span->station( p );
        double end_dist = std::numeric_limits<double>::max();
        if( span->has_low_ramp ) {
            end_dist = std::min( end_dist, ( along - span->low ) / band );
        }
        if( span->has_high_ramp ) {
            end_dist = std::min( end_dist, ( span->high - along ) / band );
        }
        result.ramp = std::min( result.ramp, end_dist );
    }
    if( elevation ) {
        result.covered = true;
        result.height = *elevation;
    }
    return result;
}

double wide_bridge_query::ramp_distance( const wide_route &route, point p ) const
{
    double result = std::numeric_limits<double>::lowest();
    for( const wide_bridge_span *span : candidates ) {
        if( span->contains( p ) && span->carries( route ) ) {
            const double band = std::abs( span->east ) + std::abs( span->south );
            result = std::max( result, span->ramp_distance( p ) / band );
        }
    }
    return result;
}

bool wide_bridge_query::replaces( const wide_route &route, const highway_stroke &stroke,
                                  point p ) const
{
    if( std::any_of( candidates.begin(), candidates.end(), [&]( const wide_bridge_span * span ) {
    return span->contains( p ) && span->carries( route );
    } ) ) {
        return false;
    }
    return std::any_of( candidates.begin(), candidates.end(), [&]( const wide_bridge_span * span ) {
        const double mid = ( span->across_low + span->across_high ) * 0.5;
        const double half = ( span->across_high - span->across_low ) * 0.5;
        return !span->overpass && span->contains( p ) && !span->carries( route ) &&
               std::abs( span->across( route.begin ) - mid ) < half &&
               std::abs( stroke.east * span->east + stroke.south * span->south ) > 0.7;
    } );
}

bool embankment_sample::accumulate( const ccb::sim::WorldRuntime *const world, point absolute,
                                    const wide_route &route, const highway_stroke &stroke,
                                    double distance, int corridor, const wide_bridge_query &query )
{
    const double along = std::clamp( ( absolute.x + 0.5 - route.begin.x ) * stroke.east +
                                     ( absolute.y + 0.5 - route.begin.y ) * stroke.south,
                                     0.0, stroke.length );
    const point projected = route.begin + point( std::lround( along * stroke.east ),
                            std::lround( along * stroke.south ) );
    const double proj_ground = surface_elevation( world, point_abs_ms( projected ) );
    const centerline_bridge_sample bridge = query.centerline_sample( route, projected, proj_ground );
    if( bridge.covered && bridge.ramp >= 2.0 + embankment_skirt_width / 1.35 ) {
        return false;
    }
    const double h = bridge.height;
    const double lift = h - proj_ground;
    const double lateral_excess = std::max( 0.0, distance - corridor );
    const double ramp_excess = bridge.covered ?
                               std::max( 0.0, ( bridge.ramp - 2.0 ) * 1.35 ) : 0.0;
    const double edge_dist = std::hypot( lateral_excess, ramp_excess );
    if( edge_dist >= embankment_skirt_width ) {
        return false;
    }
    const double t = 1.0 - edge_dist / embankment_skirt_width;
    const double inf = t * t * ( 3.0 - 2.0 * t );
    const double bw = inf / ( edge_dist + 0.25 );
    if( distance < corridor && ramp_excess <= 0.0 && std::abs( lift ) > 0.01 ) {
        max_lift_inf = std::max( max_lift_inf, 1.0 );
        lift_sum += bw * lift;
        lift_weight += bw;
        return false;
    }
    if( std::abs( lift ) > 0.01 ) {
        max_lift_inf = std::max( max_lift_inf, inf );
        lift_sum += bw * lift;
        lift_weight += bw;
    }
    max_inf = std::max( max_inf, inf );
    sum += bw * h;
    weight += bw;
    return true;
}

double embankment_sample::blended_elevation( const ccb::sim::WorldRuntime *const world,
        point absolute ) const
{
    const point_abs_ms position( absolute );
    const double ground_h = shore_bank_elevation( world, position, surface_elevation( world,
                            position ) );
    return ground_h + max_inf * ( sum / weight - ground_h );
}

double embankment_sample::lift_offset() const
{
    return lift_weight > 0.0 ? max_lift_inf * ( lift_sum / lift_weight ) : 0.0;
}

bridge_span_owner highway_plans_at( const ccb::sim::WorldRuntime *const world, point_abs_omt bucket,
                                    bool city_streets )
{
    if( !has_any_road( bucket.raw() - point( 24, 24 ), bucket.raw() + point( 87, 87 ), 4 ) ) {
        static const bridge_span_owner empty_plans = std::make_shared<bridge_spans>();
        return empty_plans;
    }
    if( city_streets ) {
        const point_abs_omt origin = bucket - point( 80, 80 );
        if( !urban_footprint_intersects_box( origin - point::south_east,
                                             origin + point( 224, 224 ), 28 ) ) {
            return highway_plans_at( world, bucket, false );
        }
    }
    const tripoint key( bucket.raw(), ( city_streets ? 1 : 0 ) |
                        ( elevation_active( world ) ? 2 : 0 ) );
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    if( cache_owner != nullptr ) {
        if( const auto found = cache_owner->get_locked( cache_owner->highway_plans, key,
                               bridge_span_owner{} ) ) {
            return found;
        }
    }
    std::vector<wide_bridge_span> plans;
    append_highway_overpasses( world, plans, bucket, city_streets );
    plans.erase( std::remove_if( plans.begin(), plans.end(), [bucket]( const wide_bridge_span & span ) {
        const point center = project_to<coords::omt>(
                                 point_abs_ms( span.at( ( span.low + span.high ) / 2 ) ) ).raw();
        return divide_xy_round_to_minus_infinity( center, 64 ) * 64 != bucket.raw();
    } ), plans.end() );
    const bridge_span_owner result = std::make_shared<bridge_spans>( std::move( plans ) );
    if( cache_owner != nullptr ) {
        cache_owner->insert_locked( cache_owner->highway_plans, 512, key, result );
    }
    return result;
}

bridge_span_owner wide_bridge_spans_at( const ccb::sim::WorldRuntime *const world,
                                        point_abs_omt tile, bool mapped, bool arterials )
{
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), 64 ) * 64;
    const tripoint key( bucket, ( mapped ? 1 : 0 ) | ( arterials ? 2 : 0 ) |
                        ( elevation_active( world ) ? 4 : 0 ) );
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    if( cache_owner != nullptr ) {
        if( const auto found = cache_owner->get_locked( cache_owner->wide_bridge_spans, key,
                               bridge_span_owner{} ) ) {
            return found;
        }
    }
    auto spans = collect_wide_bridge_spans( world, point_abs_omt( bucket ), mapped, arterials );
    if( mapped ) {
        for( int y = -64; y <= 64; y += 64 ) {
            for( int x = -64; x <= 64; x += 64 ) {
                const bridge_span_owner plans =
                    highway_plans_at( world, point_abs_omt( bucket + point( x, y ) ), arterials );
                spans.insert( spans.end(), plans->begin(), plans->end() );
            }
        }
    }
    const bridge_span_owner result = std::make_shared<bridge_spans>( std::move( spans ) );
    if( cache_owner != nullptr ) {
        cache_owner->insert_locked( cache_owner->wide_bridge_spans, 256, key, result );
    }
    return result;
}

double wide_road_height( const ccb::sim::WorldRuntime *const world, point_abs_ms center,
                         point_abs_ms position, bool mapped, bool arterials,
                         const wide_route *route, const wide_bridge_query *query )
{
    const double ground = surface_elevation( world, center );
    const auto height = [&]( const wide_bridge_span & span ) -> std::optional<double> {
        if( span.contains( position.raw() ) && ( route ? span.carries( *route ) : !span.overpass ) )
        {
            return span.height_at( world, position.raw(), ground );
        }
        return std::nullopt;
    };
    std::optional<double> elevation;
    if( query ) {
        for( const wide_bridge_span *span : query->candidates ) {
            if( const auto result = height( *span ) ) {
                elevation = elevation ? std::max( *elevation, *result ) : *result;
            }
        }
    } else {
        const bridge_span_owner spans =
            wide_bridge_spans_at( world, project_to<coords::omt>( position ), mapped, arterials );
        for( const wide_bridge_span &span : *spans ) {
            if( const auto result = height( span ) ) {
                elevation = elevation ? std::max( *elevation, *result ) : *result;
            }
        }
    }
    return elevation.value_or( ground );
}

} // namespace transport_detail
} // namespace north_america
