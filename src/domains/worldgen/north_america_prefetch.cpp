#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace transport_detail
{

struct PrefetchState {
    ccb::sim::OpaqueMutex mutex;
    std::atomic<bool> cancel{ false };
    std::atomic<int> in_flight{ 0 };
    std::unordered_set<point_abs_om> prefetched;
    std::unordered_set<point_abs_om> queued;
};

namespace
{

struct InFlightGuard {
    std::shared_ptr<PrefetchState> state;
    point_abs_om target_om;

    ~InFlightGuard() {
        if( state ) {
            {
                ccb::sim::OpaqueLock lock( state->mutex );
                state->queued.erase( target_om );
            }
            state->in_flight.fetch_sub( 1, std::memory_order_acq_rel );
        }
    }
};

void drain_prefetch_state( const std::shared_ptr<PrefetchState> &state )
{
    if( !state ) {
        return;
    }
    state->cancel.store( true, std::memory_order_release );
    while( state->in_flight.load( std::memory_order_acquire ) > 0 ) {
        ccb::sim::sleep_for_ms( 1 );
    }
    {
        ccb::sim::OpaqueLock lock( state->mutex );
        state->prefetched.clear();
        state->queued.clear();
    }
    state->cancel.store( false, std::memory_order_release );
}

std::shared_ptr<PrefetchState> get_or_create_prefetch_state(
    const ccb::sim::WorldRuntime *const world )
{
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    if( cache_owner == nullptr ) {
        return nullptr;
    }
    std::shared_ptr<PrefetchState> existing;
    std::shared_ptr<PrefetchState> newly_created;
    {
        ccb::sim::OpaqueLock lock( cache_owner->mutex );
        if( !cache_owner->prefetch_state ) {
            newly_created = std::make_shared<PrefetchState>();
            cache_owner->prefetch_state = newly_created;
        }
        existing = cache_owner->prefetch_state;
    }
    if( newly_created && world != nullptr ) {
        world->register_destroy_hook( [state = newly_created]( std::uint64_t ) {
            drain_prefetch_state( state );
        } );
    }
    return existing;
}

bool cancelled( const std::shared_ptr<PrefetchState> &state )
{
    return !state || state->cancel.load( std::memory_order_acquire );
}

void run_prefetch_for_overmap( const ccb::sim::WorldRuntime *const world,
                               const std::shared_ptr<PrefetchState> &state,
                               point_abs_om target_om, bool city_streets )
{
    if( cancelled( state ) || world == nullptr || !active( world ) ) {
        return;
    }
    const point_abs_omt origin = project_to<coords::omt>( target_om );
    prewarm_static_atlases();
    if( cancelled( state ) ) {
        return;
    }
    ( void )cached_terrain_rect( world, origin - point::south_east, OMAPX + 2, OMAPY + 2 );
    if( cancelled( state ) ) {
        return;
    }
    std::vector<unsigned char> tmp_grounded;
    fill_grounded_controlled_highway_rect( world, origin, OMAPX, OMAPY, tmp_grounded );
    if( cancelled( state ) ) {
        return;
    }
    ( void )road_network( world, origin, OMAPX, OMAPY, city_streets );
    if( cancelled( state ) ) {
        return;
    }
    const std::vector<unsigned char> roads =
        wide_highway_footprint( world, origin, OMAPX, OMAPY, true, city_streets );
    if( cancelled( state ) ) {
        return;
    }
    if( city_streets ) {
        ( void )wide_highway_footprint( world, origin, OMAPX, OMAPY, true, false );
        if( cancelled( state ) ) {
            return;
        }
    }
    ( void )wide_bridge_footprint( world, origin, OMAPX, OMAPY, true, city_streets, roads );
    if( cancelled( state ) ) {
        return;
    }
    ( void )building_blocked_road_footprint( world, origin, OMAPX, OMAPY, true, city_streets );
    if( cancelled( state ) ) {
        return;
    }
    ccb::sim::OpaqueLock lock( state->mutex );
    if( state->prefetched.size() > 64 ) {
        state->prefetched.clear();
    }
    state->prefetched.insert( target_om );
}

} // namespace
} // namespace transport_detail

void prefetch_overmap_caches_async( const ccb::sim::WorldRuntime *const world,
                                    point_abs_om target_om, bool city_streets )
{
    if( world == nullptr || !active( world ) ) {
        return;
    }
    const std::shared_ptr<transport_detail::PrefetchState> state =
        transport_detail::get_or_create_prefetch_state( world );
    if( !state || state->cancel.load( std::memory_order_acquire ) ) {
        return;
    }
    {
        ccb::sim::OpaqueLock lock( state->mutex );
        if( state->in_flight.load( std::memory_order_acquire ) >= 1 ||
            state->prefetched.count( target_om ) != 0 ||
            state->queued.count( target_om ) != 0 ) {
            return;
        }
        state->queued.insert( target_om );
        state->in_flight.fetch_add( 1, std::memory_order_acq_rel );
    }
    const bool submitted = ccb::sim::submit_background_compute_task(
    [world, state, target_om, city_streets]() {
        transport_detail::InFlightGuard guard{ state, target_om };
        transport_detail::run_prefetch_for_overmap( world, state, target_om, city_streets );
    } );
    if( !submitted ) {
        {
            ccb::sim::OpaqueLock lock( state->mutex );
            state->queued.erase( target_om );
        }
        state->in_flight.fetch_sub( 1, std::memory_order_acq_rel );
    }
}

void prefetch_overmap_caches_sync( const ccb::sim::WorldRuntime *const world,
                                   point_abs_om target_om, bool city_streets )
{
    if( world == nullptr || !active( world ) ) {
        return;
    }
    const std::shared_ptr<transport_detail::PrefetchState> state =
        transport_detail::get_or_create_prefetch_state( world );
    if( !state ) {
        return;
    }
    transport_detail::run_prefetch_for_overmap( world, state, target_om, city_streets );
}

void drain_overmap_prefetch( const ccb::sim::WorldRuntime *const world )
{
    if( world != nullptr && world->overmaps() != nullptr ) {
        world->overmaps()->drain_speculative_overmaps();
    }
    transport_detail::TransportWorldCache *const cache_owner =
        transport_detail::get_transport_cache( world );
    if( cache_owner == nullptr ) {
        return;
    }
    std::shared_ptr<transport_detail::PrefetchState> state;
    {
        ccb::sim::OpaqueLock lock( cache_owner->mutex );
        state = cache_owner->prefetch_state;
    }
    transport_detail::drain_prefetch_state( state );
}

bool is_overmap_cache_prefetched( const ccb::sim::WorldRuntime *const world,
                                  point_abs_om target_om )
{
    transport_detail::TransportWorldCache *const cache_owner =
        transport_detail::get_transport_cache( world );
    if( cache_owner == nullptr ) {
        return false;
    }
    std::shared_ptr<transport_detail::PrefetchState> state;
    {
        ccb::sim::OpaqueLock lock( cache_owner->mutex );
        state = cache_owner->prefetch_state;
    }
    if( !state ) {
        return false;
    }
    ccb::sim::OpaqueLock lock( state->mutex );
    return state->prefetched.count( target_om ) != 0;
}

void maybe_prefetch_adjacent_overmap( ccb::sim::WorldRuntime &wr, point_abs_omt player_ompos )
{
    if( !active( &wr ) || wr.overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *wr.overmaps();
    point_abs_om current_om;
    point_om_omt local;
    std::tie( current_om, local ) = coords::project_remain<coords::om>( player_ompos );
    constexpr int prefetch_margin = 60;
    const int dx = local.x() < prefetch_margin ? -1 :
                   ( local.x() >= OMAPX - prefetch_margin ? 1 : 0 );
    const int dy = local.y() < prefetch_margin ? -1 :
                   ( local.y() >= OMAPY - prefetch_margin ? 1 : 0 );
    if( dx == 0 && dy == 0 ) {
        return;
    }
    const overmap *const cur_om = omb.get_existing( current_om );
    const bool city_streets = cur_om != nullptr && cur_om->get_settings().city_spec &&
                              cur_om->get_settings().get_settings_city().city_size > 0;
    std::vector<point_abs_om> candidates;
    candidates.reserve( 3 );
    if( dx != 0 && dy != 0 ) {
        const int dist_x = dx < 0 ? local.x() : ( OMAPX - 1 - local.x() );
        const int dist_y = dy < 0 ? local.y() : ( OMAPY - 1 - local.y() );
        if( dist_x <= dist_y ) {
            candidates.push_back( current_om + point( dx, 0 ) );
            candidates.push_back( current_om + point( 0, dy ) );
        } else {
            candidates.push_back( current_om + point( 0, dy ) );
            candidates.push_back( current_om + point( dx, 0 ) );
        }
        candidates.push_back( current_om + point( dx, dy ) );
    } else {
        candidates.push_back( current_om + point( dx, dy ) );
    }
    for( const point_abs_om &adj_om : candidates ) {
        if( omb.get_existing( adj_om ) == nullptr &&
            !omb.has_ready_speculative_overmap( adj_om ) ) {
            omb.queue_speculative_overmap( adj_om );
            break;
        }
    }
    if( !is_overmap_cache_prefetched( &wr, current_om ) ) {
        prefetch_overmap_caches_async( &wr, current_om, city_streets );
    }
}

} // namespace north_america
