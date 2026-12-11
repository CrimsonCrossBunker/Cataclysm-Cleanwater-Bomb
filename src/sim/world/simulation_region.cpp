#include "sim/world/simulation_region.h"

#include <algorithm>
#include <utility>

namespace ccb::sim
{

ObserverId ObserverId::primary()
{
    return ObserverId{ "primary", true };
}

bool ObserverId::valid() const noexcept
{
    return is_primary || !id.empty();
}

bool ObserverId::operator==( const ObserverId &other ) const noexcept
{
    return is_primary == other.is_primary && id == other.id;
}

bool ObserverId::operator!=( const ObserverId &other ) const noexcept
{
    return !( *this == other );
}

bool ObserverId::operator<( const ObserverId &other ) const noexcept
{
    if( is_primary != other.is_primary ) {
        return is_primary;
    }
    return id < other.id;
}

SimulationRegion::SimulationRegion( ObserverId observer ) : observer_( std::move( observer ) )
{
}

void SimulationRegion::set_observer( ObserverId observer )
{
    observer_ = std::move( observer );
}

void SimulationRegion::bind( map *map_view, scent_map *scent_view,
                             const protocol::world_coord origin_sm, const int span_sm,
                             const bool zlevels, const loaded_submap_probe probe ) noexcept
{
    map_view_ = map_view;
    scent_ = scent_view;
    origin_sm_ = origin_sm;
    span_sm_ = span_sm;
    zlevels_ = zlevels;
    probe_ = probe;
    active_ = map_view != nullptr || span_sm > 0;
}

void SimulationRegion::set_origin( const protocol::world_coord origin_sm ) noexcept
{
    origin_sm_ = origin_sm;
}

void SimulationRegion::deactivate() noexcept
{
    active_ = false;
    map_view_ = nullptr;
    scent_ = nullptr;
    probe_ = nullptr;
}

bool SimulationRegion::covers_submap( const protocol::world_coord &sm ) const noexcept
{
    if( !active_ ) {
        return false;
    }
    if( probe_ != nullptr && map_view_ != nullptr ) {
        return probe_( map_view_, sm );
    }
    if( span_sm_ <= 0 ) {
        return false;
    }
    if( !zlevels_ && sm.z != origin_sm_.z ) {
        return false;
    }
    return sm.x >= origin_sm_.x && sm.x < origin_sm_.x + span_sm_ &&
           sm.y >= origin_sm_.y && sm.y < origin_sm_.y + span_sm_;
}

void SimulationRegionRegistry::sort_regions()
{
    std::stable_sort( regions_.begin(), regions_.end(),
    []( const SimulationRegion * lhs, const SimulationRegion * rhs ) {
        return lhs->observer() < rhs->observer();
    } );
}

void SimulationRegionRegistry::register_primary( SimulationRegion *region )
{
    if( region == nullptr ) {
        return;
    }
    if( !region->is_primary() ) {
        region->set_observer( ObserverId::primary() );
    }
    register_region( region );
}

void SimulationRegionRegistry::register_region( SimulationRegion *region )
{
    if( region == nullptr ) {
        return;
    }
    const auto existing = std::find( regions_.begin(), regions_.end(), region );
    if( existing == regions_.end() ) {
        regions_.push_back( region );
    }
    sort_regions();
}

void SimulationRegionRegistry::unregister_region( const SimulationRegion *region )
{
    if( region == nullptr ) {
        return;
    }
    regions_.erase( std::remove( regions_.begin(), regions_.end(), region ), regions_.end() );
}

void SimulationRegionRegistry::clear() noexcept
{
    regions_.clear();
}

SimulationRegion *SimulationRegionRegistry::primary() const noexcept
{
    for( SimulationRegion *region : regions_ ) {
        if( region != nullptr && region->is_primary() ) {
            return region;
        }
    }
    return nullptr;
}

SimulationRegion *SimulationRegionRegistry::find( const ObserverId &id ) const noexcept
{
    for( SimulationRegion *region : regions_ ) {
        if( region != nullptr && region->observer() == id ) {
            return region;
        }
    }
    return nullptr;
}

SimulationRegion *SimulationRegionRegistry::find( const map *map_view ) const noexcept
{
    if( map_view == nullptr ) {
        return nullptr;
    }
    for( SimulationRegion *region : regions_ ) {
        if( region != nullptr && region->raw_map() == map_view ) {
            return region;
        }
    }
    return nullptr;
}

SimulationRegion *SimulationRegionRegistry::owner_at( const protocol::world_coord &sm ) const noexcept
{
    for( SimulationRegion *region : regions_ ) {
        if( region != nullptr && region->covers_submap( sm ) ) {
            return region;
        }
    }
    return nullptr;
}

bool SimulationRegionRegistry::owns( const SimulationRegion &region,
                                     const protocol::world_coord &sm ) const noexcept
{
    return owner_at( sm ) == &region;
}

bool SimulationRegionRegistry::loaded_elsewhere( const SimulationRegion &region,
        const protocol::world_coord &sm ) const noexcept
{
    for( const SimulationRegion *other : regions_ ) {
        if( other != nullptr && other != &region && other->covers_submap( sm ) ) {
            return true;
        }
    }
    return false;
}

} // namespace ccb::sim
