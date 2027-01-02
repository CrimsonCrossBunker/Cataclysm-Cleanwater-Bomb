#include "domains/map/map_selector.h"

#include <functional>
#include <optional>
#include <vector>

#include "domains/items/item_pockets_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/submap.h"
#include "domains/systems/debug.h"
#include "domains/systems/rng.h"
#include "item.h"
#include "sim/world/world_runtime.h"

map_selector::map_selector( map &here, const tripoint_bub_ms &pos, int radius, bool accessible )
{
    for( const tripoint_bub_ms &e : closest_points_first( pos, radius ) ) {
        if( !accessible || here.clear_path( pos, e, radius, 1, 100 ) ) {
            data.emplace_back( &here, e );
        }
    }
}

tripoint_range<tripoint_bub_ms> points_in_range_bub( const map &m )
{
    return tripoint_range<tripoint_bub_ms>(
               tripoint_bub_ms( 0, 0, m.min_z() ),
               tripoint_bub_ms( SEEX * m.getmapsize() - 1, SEEY * m.getmapsize() - 1, m.max_z() ) );
}

tripoint_range<tripoint_bub_ms> points_in_level_range( const map &m, const int z )
{
    return tripoint_range<tripoint_bub_ms>(
               tripoint_bub_ms( 0, 0, z ),
               tripoint_bub_ms( SEEX * m.getmapsize() - 1, SEEY * m.getmapsize() - 1, z ) );
}

std::optional<tripoint_bub_ms> random_point( const map &m,
        const std::function<bool( const tripoint_bub_ms & )> &predicate )
{
    return random_point( m.world(), points_in_range_bub( m ), predicate );
}

std::optional<tripoint_bub_ms> random_point_on_level( const map &m, const int z,
        const std::function<bool( const tripoint_bub_ms & )> &predicate )
{
    return random_point( m.world(), points_in_level_range( m, z ), predicate );
}

std::optional<tripoint_bub_ms> random_point( const ccb::sim::WorldRuntime *const world,
        const tripoint_range<tripoint_bub_ms> &range,
        const std::function<bool( const tripoint_bub_ms & )> &predicate )
{
    // Optimist approach: just assume there are plenty of suitable places and a randomly
    // chosen point will have a good chance to hit one of them.
    // If there are only few suitable places, we have to find them all, otherwise this loop may never finish.
    for( int tries = 0; tries < 10; ++tries ) {
        const tripoint_bub_ms p( ccb::sim::random::range( world, range.min().x(), range.max().x() ),
                                 ccb::sim::random::range( world, range.min().y(), range.max().y() ),
                                 ccb::sim::random::range( world, range.min().z(), range.max().z() ) );
        if( predicate( p ) ) {
            return p;
        }
    }
    std::vector<tripoint_bub_ms> suitable;
    for( const tripoint_bub_ms &p : range ) {
        if( predicate( p ) ) {
            suitable.push_back( p );
        }
    }
    if( suitable.empty() ) {
        return {};
    }
    return random_entry( world, suitable );
}

int rng_map_coord( const ccb::sim::WorldRuntime *const world, const int border )
{
    // this assumes SEEY==SEEX
    return ccb::sim::random::range( world, border, SEEX * 2 - 1 - border );
}

map_cursor::map_cursor( map *here, const tripoint_bub_ms &pos ) :
    pos_abs_( here != nullptr ? here->get_abs( pos ) : tripoint_abs_ms::invalid ),
    pos_bub_( here != nullptr ? tripoint_bub_ms::zero : pos ),
    world_( here != nullptr ? here->world() : nullptr )
{
}

map_cursor::map_cursor( map &here, const tripoint_bub_ms &pos ) :
    pos_abs_( here.get_abs( pos ) ),
    pos_bub_( tripoint_bub_ms::zero ),
    world_( here.world() )
{
}

map_cursor::map_cursor( const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &pos ) :
    pos_abs_( pos ),
    pos_bub_( tripoint_bub_ms::zero ),
    world_( const_cast<ccb::sim::WorldRuntime *>( world ) ) { }

map_cursor::map_cursor( const map &here, const tripoint_abs_ms &pos ) :
    pos_abs_( pos ),
    pos_bub_( tripoint_bub_ms::zero ),
    world_( const_cast<ccb::sim::WorldRuntime *>( here.world() ) ) { }

tripoint_bub_ms map_cursor::pos_bub() const
{
    if( world_.get() != nullptr && world_->active_map_context() != nullptr ) {
        return world_->current_map().get_bub( pos_abs_ );
    }
    return pos_bub_;
}

tripoint_bub_ms map_cursor::pos_bub( const map &here ) const
{
    return pos_abs_ != tripoint_abs_ms::invalid ? here.get_bub( pos_abs_ ) : pos_bub_;
}

tripoint_abs_ms map_cursor::pos_abs() const
{
    return pos_abs_;
}

void map_cursor::mark_items_dirty() const
{
    if( world_.get() == nullptr || world_->active_map_context() == nullptr ) {
        return;
    }
    map &here = world_->current_map();
    const tripoint_bub_ms bub = pos_bub( here );
    if( here.inbounds( bub ) ) {
        ccb::domains::maps::memory_cache_itm_set_dirty( here, bub, true );
    }
}

std::list<item> map_cursor::remove_items_with(
    const std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;
    if( count <= 0 ) {
        return res;
    }

    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return res;
    }
    map &here = wr->current_map();
    const tripoint_bub_ms bub = pos_bub( here );
    if( !here.inbounds( bub ) ) {
        debugmsg( "cannot remove items from map: cursor out-of-bounds" );
        return res;
    }

    point_sm_ms offset;
    submap *const sub = here.get_submap_at( bub, offset );
    if( sub == nullptr ) {
        return res;
    }
    cata::colony<item> &stack = sub->get_items( offset );

    for( auto iter = stack.begin(); iter != stack.end(); ) {
        if( filter( *iter ) ) {
            sub->update_lum_rem( offset, *iter );
            if( iter->is_emissive() ) {
                ccb::domains::maps::set_lightmap_cache_dirty( here, bub.z() );
            }
            res.push_back( *iter );
            iter = stack.erase( iter );
            if( --count == 0 ) {
                break;
            }
        } else {
            ccb::domains::items::remove_internal( *iter, filter, count, res );
            if( count == 0 ) {
                break;
            }
            ++iter;
        }
    }
    if( !res.empty() ) {
        ccb::domains::maps::memory_cache_itm_set_dirty( here, bub, true );
    }
    return res;
}

std::list<item> map_selector::remove_items_with(
    const std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;
    for( map_cursor &cursor : *this ) {
        std::list<item> out = cursor.remove_items_with( filter, count );
        count -= static_cast<int>( out.size() );
        res.splice( res.end(), out );
    }
    return res;
}
