#include "domains/map/map_frontier_pregen.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_internal.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

double elapsed_ms_since( const std::chrono::steady_clock::time_point start )
{
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start ).count();
}

bool is_retained_by_trim( const tripoint_abs_sm &origin, const int width,
                          const tripoint_abs_sm &base )
{
    return base.x() + 1 >= origin.x() - 2 && base.x() < origin.x() + width + 2 &&
           base.y() + 1 >= origin.y() - 2 && base.y() < origin.y() + width + 2;
}

bool is_fully_inside_bubble( const tripoint_abs_sm &origin, const int width,
                             const tripoint_abs_sm &base )
{
    return base.x() >= origin.x() && base.x() + 1 < origin.x() + width &&
           base.y() >= origin.y() && base.y() + 1 < origin.y() + width;
}

bool matches_leading_edge( const point_abs_omt &omt, const point_abs_omt &min_halo,
                           const point_abs_omt &max_halo, const int hint_dx,
                           const int hint_dy )
{
    if( hint_dx > 0 && omt.x() == max_halo.x() ) {
        return true;
    }
    if( hint_dx < 0 && omt.x() == min_halo.x() ) {
        return true;
    }
    if( hint_dy > 0 && omt.y() == max_halo.y() ) {
        return true;
    }
    if( hint_dy < 0 && omt.y() == min_halo.y() ) {
        return true;
    }
    return false;
}

struct FrontierCandidate {
    tripoint_abs_omt omt;
    int forward_score = 0;
    int dist_sq = 0;
};

std::vector<FrontierCandidate> collect_candidates(
    const tripoint_abs_sm &origin, const int width, const int hint_dx, const int hint_dy,
    const bool leading_edge_only )
{
    std::vector<FrontierCandidate> candidates;
    if( leading_edge_only && hint_dx == 0 && hint_dy == 0 ) {
        return candidates;
    }

    const point_abs_omt min_halo = project_to<coords::omt>( origin.xy() - point( 2, 2 ) );
    const point_abs_omt max_halo = project_to<coords::omt>(
                                       origin.xy() + point( width + 1, width + 1 ) );
    const int cx2 = min_halo.x() + max_halo.x();
    const int cy2 = min_halo.y() + max_halo.y();
    const int gen_z = std::clamp( origin.z(), -OVERMAP_DEPTH, OVERMAP_HEIGHT );

    double ux = 0.0;
    double uy = 0.0;
    const double hint_len = std::hypot( static_cast<double>( hint_dx ),
                                        static_cast<double>( hint_dy ) );
    if( hint_len > 0.0 ) {
        ux = static_cast<double>( hint_dx ) / hint_len;
        uy = static_cast<double>( hint_dy ) / hint_len;
    }

    for( int y = min_halo.y(); y <= max_halo.y(); ++y ) {
        for( int x = min_halo.x(); x <= max_halo.x(); ++x ) {
            const point_abs_omt pt( x, y );
            const tripoint_abs_omt omt( pt, gen_z );
            const tripoint_abs_sm base = project_to<coords::sm>( omt );
            if( !is_retained_by_trim( origin, width, base ) ||
                is_fully_inside_bubble( origin, width, base ) ) {
                continue;
            }
            if( leading_edge_only && !matches_leading_edge( pt, min_halo, max_halo, hint_dx, hint_dy ) ) {
                continue;
            }
            const int rx = 2 * x - cx2;
            const int ry = 2 * y - cy2;
            const int fwd = static_cast<int>( std::lround( ( rx * ux + ry * uy ) * 100.0 ) );
            const int dist_sq = rx * rx + ry * ry;
            candidates.push_back( FrontierCandidate{ omt, fwd, dist_sq } );
        }
    }

    std::sort( candidates.begin(), candidates.end(),
               []( const FrontierCandidate & a, const FrontierCandidate & b ) {
        if( a.forward_score != b.forward_score ) {
            return a.forward_score > b.forward_score;
        }
        if( a.dist_sq != b.dist_sq ) {
            return a.dist_sq < b.dist_sq;
        }
        if( a.omt.y() != b.omt.y() ) {
            return a.omt.y() < b.omt.y();
        }
        return a.omt.x() < b.omt.x();
    } );
    return candidates;
}

} // namespace

namespace ccb::domains::maps
{

int pregenerate_frontier_omts( ccb::sim::WorldRuntime &wr, const int hint_dx, const int hint_dy,
                               const bool leading_edge_only, const int max_omts,
                               const double budget_ms )
{
    if( max_omts <= 0 ) {
        return 0;
    }
    map *const here = wr.primary_map();
    mapbuffer *const mb = wr.submaps();
    overmapbuffer *const omb = wr.overmaps();
    if( here == nullptr || mb == nullptr || omb == nullptr || !here->is_reality_bubble() ) {
        return 0;
    }
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks != nullptr && hooks->has_regions( wr ) ) {
        return 0;
    }

    const tripoint_abs_sm origin = here->get_abs_sub();
    const int width = here->getmapsize();
    const std::vector<FrontierCandidate> candidates =
        collect_candidates( origin, width, hint_dx, hint_dy, leading_edge_only );
    if( candidates.empty() ) {
        return 0;
    }

    const double slow_ms = slow_turn_threshold_ms();
    const auto total_t0 = std::chrono::steady_clock::now();
    int generated = 0;

    for( const FrontierCandidate &cand : candidates ) {
        if( !omb->has( project_to<coords::om>( cand.omt.xy() ) ) ) {
            continue;
        }
        const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( cand.omt );
        if( ccb::internal::map_split::omt_submaps_complete( *mb, grid_sm_base ) ) {
            continue;
        }
        const auto omt_t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                            : std::chrono::steady_clock::time_point{};
        bool dummy_cleanup = false;
        const std::optional<int> focus_z = here->supports_zlevels() ?
                                           std::optional<int>( here->get_abs_sub().z() ) : std::nullopt;
        ccb::internal::map_split::generate_incomplete_omt(
            *here, *mb, cand.omt, /*main_inbounds=*/false, dummy_cleanup, focus_z );
        if( slow_ms > 0.0 ) {
            const double omt_ms = elapsed_ms_since( omt_t0 );
            if( omt_ms >= 5.0 ) {
                DebugLog( D_WARNING, D_MAIN )
                        << "slow frontier_pregen: omt=" << cand.omt.to_string()
                        << " ter=" << omb->ter_existing( cand.omt ).id().str()
                        << " ms=" << omt_ms
                        << " leading=" << ( leading_edge_only ? 1 : 0 );
            }
        }
        ++generated;
        if( generated >= max_omts || elapsed_ms_since( total_t0 ) >= budget_ms ) {
            break;
        }
    }
    return generated;
}

} // namespace ccb::domains::maps
