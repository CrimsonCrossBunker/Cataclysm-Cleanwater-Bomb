#include "map_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"

static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );


void ccb::domains::maps::shift_traps( map &map_self,  const point_rel_sm &shift )
{
    // Offset needs to have sign opposite to shift direction
    const tripoint_rel_ms offset( -shift.x() * SEEX, -shift.y() * SEEY, 0 );
    for( auto iter = map_self.indices().field_furn_locs.begin(); iter != map_self.indices().field_furn_locs.end(); ) {
        tripoint_bub_ms &pos = *iter;
        pos += offset;
        if( map_self.inbounds( pos ) ) {
            ++iter;
        } else {
            iter = map_self.indices().field_furn_locs.erase( iter );
        }
    }
    for( auto iter = map_self.indices().field_ter_locs.begin(); iter != map_self.indices().field_ter_locs.end(); ) {
        tripoint_bub_ms &pos = *iter;
        pos += offset;
        if( map_self.inbounds( pos ) ) {
            ++iter;
        } else {
            iter = map_self.indices().field_ter_locs.erase( iter );
        }
    }
    for( auto &traps : map_self.indices().traplocs ) {
        for( auto iter = traps.begin(); iter != traps.end(); ) {
            tripoint_bub_ms &pos = *iter;
            pos += offset;
            if( map_self.inbounds( pos ) ) {
                ++iter;
            } else {
                // Theoretical enhancement: if this is not the last entry of the vector,
                // move the last entry into pos and remove the last entry instead of iter.
                // This would avoid moving all the remaining entries.
                iter = traps.erase( iter );
            }
        }
    }
}


template<int SIZE, int MULTIPLIER>
void shift_bitset_cache( std::bitset<SIZE *SIZE> &cache, const point_rel_sm &s )
{
    // sx shifts by MULTIPLIER rows, sy shifts by MULTIPLIER columns.
    int shift_amount = s.x() * MULTIPLIER + s.y() * SIZE * MULTIPLIER;
    if( shift_amount > 0 ) {
        cache >>= static_cast<size_t>( shift_amount );
    } else if( shift_amount < 0 ) {
        cache <<= static_cast<size_t>( -shift_amount );
    }
    // Shifting in the y direction shifted in 0 values, no no additional clearing is necessary, but
    // a shift in the x direction makes values "wrap" to the next row, and they need to be zeroed.
    if( s.x() == 0 ) {
        return;
    }
    const size_t x_offset = s.x() > 0 ? SIZE - MULTIPLIER : 0;
    for( size_t y = 0; y < SIZE; ++y ) {
        size_t y_offset = y * SIZE;
        for( size_t x = 0; x < MULTIPLIER; ++x ) {
            cache.reset( y_offset + x_offset + x );
        }
    }
}


template void
shift_bitset_cache<MAPSIZE_X, SEEX>( std::bitset<MAPSIZE_X *MAPSIZE_X> &cache,
                                     const point_rel_sm &s );


void map::shift( const point_rel_sm &sp, const map_simulation_regions *regions )
{
    if( !grid_view_.zlevels() ) {
        debugmsg( "map::shift called from map that doesn't support Z levels" );
        return;
    }

    // Special case of 0-shift; refresh the map
    if( sp == point_rel_sm::zero ) {
        return; // Skip this?
    }

    if( std::abs( sp.x() ) > 1 || std::abs( sp.y() ) > 1 ) {
        debugmsg( "map::shift called with a shift of more than one submap" );
        return;
    }

    const tripoint_abs_sm abs = get_abs_sub();
    std::vector<tripoint_rel_sm> loaded_grids;

    const int zmin = -OVERMAP_DEPTH;
    const int zmax = OVERMAP_HEIGHT;

    const int x_start = sp.x() >= 0 ? 0 : grid_view_.mapsize() - 1;
    const int x_stop = sp.x() >= 0 ? grid_view_.mapsize() : -1;
    const int x_step = sp.x() >= 0 ? 1 : -1;
    const int y_start = sp.y() >= 0 ? 0 : grid_view_.mapsize() - 1;
    const int y_stop = sp.y() >= 0 ? grid_view_.mapsize() : -1;
    const int y_step = sp.y() >= 0 ? 1 : -1;

    // Have to run on_unload before changing the abs_sub for the map.
    // Replica scrolling only changes the visible window.
    const bool replica = ccb::internal::map_split::is_replica_window( *this );
    // TODO: can probably skip a bunch of iteration here.
    for( int gridx = x_start; gridx != x_stop; gridx += x_step ) {
        for( int gridy = y_start; gridy != y_stop; gridy += y_step ) {
            // The sp.x() and sp.y() check here establishes that we are moving
            // in the x or y direction respectively. If we are not moving in the x direction,
            // we don't want to call on_unload on grid points where gridx == x_start.
            if( !replica && ( ( sp.x() && gridx == x_start ) || ( sp.y() && gridy == y_start ) ) ) {
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    const tripoint_rel_sm grid( gridx, gridy, gridz );
                    if( !regions || !regions->loaded_elsewhere( *this, abs.xy() + grid ) ) {
                        if( regions && get_submap_at_grid( grid ) ) {
                            saven( rebase_bub( grid ) );
                        } else {
                            on_unload( grid );
                        }
                    }
                }
            }
        }
    }
    set_abs_sub( abs + sp );

    if( ( !regions || is_reality_bubble() ) && world() != nullptr ) {
        ccb::domains::game::shift_destination_preview( *world(), { -sp.x() * SEEX, -sp.y() * SEEY } );
    }

    ccb::domains::maps::shift_traps( *this,  sp );

    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        level_cache *cache = get_cache_lazy( gridz );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            veh->zones_dirty = true;
        }
    }

    // Shift the map sx submaps to the right and sy submaps down.
    // sx and sy should never be bigger than +/-1.
    // absx and absy are our position in the world, for saving/loading purposes.
    ccb::domains::maps::clear_vehicle_level_caches( *this );

    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        // Clear vehicle list and rebuild after shift
        // mlangsdorf 2020 - this is kind of insane, building the cache is not free, why are
        // we doing this?
        ccb::domains::maps::clear_vehicle_list( *this,  gridz );
        level_cache *cache = get_cache_lazy( gridz );
        if( cache ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_dec, sp );
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_ter, sp );
        }
    }

    for( int gridx = x_start; gridx != x_stop; gridx += x_step ) {
        for( int gridy = y_start; gridy != y_stop; gridy += y_step ) {
            if( gridx + sp.x() != x_stop && gridy + sp.y() != y_stop ) {
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    const tripoint_rel_sm grid( gridx, gridy, gridz );

                    copy_grid( grid, grid + sp );
                    submap *const cur_submap = get_submap_at_grid( grid );
                    if( cur_submap == nullptr ) {
                        debugmsg( "Tried to update vehicle list at %s but the submap is not loaded", grid.to_string() );
                        continue;
                    }
                    ccb::domains::maps::update_vehicle_list( *this,  cur_submap, gridz );
                }
            } else {
                loadn( { gridx, gridy }, true, regions );

                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    loaded_grids.emplace_back( gridx, gridy, gridz );
                }
            }
        }
    }

    ccb::domains::maps::rebuild_vehicle_level_caches( *this );

    if( !support_cache_dirty.empty() ) {
        std::set<tripoint_bub_ms> old_cache = std::move( support_cache_dirty );
        support_cache_dirty.clear();
        for( const tripoint_bub_ms &pt : old_cache ) {
            support_cache_dirty.insert( pt + point( -sp.x() * SEEX, -sp.y() * SEEY ) );
        }
    }
    // actualize after loading all submaps to prevent errors
    // with entities at the edges
    for( tripoint_rel_sm loaded_grid : loaded_grids ) {
        actualize( loaded_grid, regions );
    }
    if( !replica && !loaded_grids.empty() ) {
        // A shift walks the bubble it now has, so the crafts it scrolled away from are
        // not seen and must keep the claims their leases still cover.
        reconcile_loaded_items( reconcile_scope::additive );
    }
}


void ccb::domains::maps::vertical_shift( map &map_self,  const int newz )
{
    if( !map_self.supports_zlevels() ) {
        debugmsg( "Called map::vertical_shift in a non-z-level world" );
        return;
    }

    if( newz < -OVERMAP_DEPTH || newz > OVERMAP_HEIGHT ) {
        debugmsg( "Tried to get z-level %d outside allowed range of %d-%d",
                  newz, -OVERMAP_DEPTH, OVERMAP_HEIGHT );
        return;
    }

    tripoint_abs_sm trp = map_self.get_abs_sub();
    map_self.set_abs_sub( tripoint_abs_sm( trp.xy(), newz ) );

    // TODO: Remove the function when it's safe
}


void map::index_submap_location( const submap &sm, const point_sm_ms &local,
                                 const tripoint_bub_ms &p )
{
    const ter_t &ter = sm.get_ter( local ).obj();
    if( !sm.get_furn( local )->emissions.empty() ) {
        indices_.field_furn_locs.push_back( p );
    }
    if( !ter.emissions.empty() ) {
        indices_.field_ter_locs.push_back( p );
    }
    const trap_id tr = ter.trap == tr_null ? sm.get_trap( local ) : ter.trap;
    if( tr != tr_null ) {
        indices_.traplocs[tr.to_i()].push_back( p );
    }
}


void map::actualize( const tripoint_rel_sm &grid, const map_simulation_regions *regions )
{
    submap *const tmpsub = get_submap_at_grid( grid );
    if( tmpsub == nullptr ) {
        debugmsg( "Actualize called on null submap (%d,%d,%d)", grid.x(), grid.y(), grid.z() );
        return;
    }
    const bool already_active = regions && regions->loaded_elsewhere( *this, abs_sub.xy() + grid );
    const tripoint_bub_ms origin = rebase_bub( project_to<coords::ms>( grid ) );
    if( already_active || ccb::internal::map_split::is_replica_window( *this ) ) {
        // Only the authoritative simulation owner catches up a submap.
        for( int x = 0; x < SEEX; ++x ) {
            for( int y = 0; y < SEEY; ++y ) {
                const point_sm_ms local( x, y );
                index_submap_location( *tmpsub, local, origin + local.raw() );
            }
        }
        return;
    }

    for( const std::unique_ptr<vehicle> &veh : tmpsub->vehicles ) {
        // spill out items too large, MIGRATION pockets etc from vehicle parts
        for( const vpart_reference &vp : veh->get_all_parts() ) {
            const item &base_const = vp.part().get_base();
            ccb::domains::items::overflow( const_cast<item &>( base_const ),  *this, vp.pos_bub( *this ) );
        }
        veh->refresh( );
    }

    const time_duration time_since_last_actualize = calendar::now( world() ) - tmpsub->last_touched;
    const bool do_funnels = grid.z() >= 0;

    // check spoiled stuff, and fill up funnels while we're at it
    ccb::domains::maps::process_items_in_vehicles( *this,  *tmpsub );
    ccb::domains::maps::process_items_in_submap( *this,  *tmpsub, grid );
    if( world() != nullptr ) {
        explosion_handler::process_explosions( *world() );
    }
    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            const point_sm_ms local( x, y );
            const tripoint_bub_ms pnt = origin + local.raw();
            smoking_rack::reconcile( *this, pnt );
            index_submap_location( *tmpsub, local, pnt );
            const furn_t &furn = *this->furn( pnt );

            if( do_funnels ) {
                ccb::domains::maps::fill_funnels( *this,  pnt, tmpsub->last_touched );
            }

            if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                ccb::domains::maps::grow_plant( *this,  pnt );
            }
            ccb::domains::maps::grow_terrain_plant( *this,  pnt );

            ccb::domains::maps::restock_fruits( *this,  pnt, time_since_last_actualize );

            ccb::domains::maps::produce_sap( *this,  pnt, time_since_last_actualize );

            ccb::domains::maps::rad_scorch( *this,  pnt, time_since_last_actualize );

            ccb::domains::maps::decay_cosmetic_fields( *this,  pnt, time_since_last_actualize );
        }
    }

    // the last time we touched the submap, is right now.
    tmpsub->last_touched = calendar::now( world() );
}


void ccb::domains::maps::add_tree_tops( map &map_self,  const tripoint_rel_sm &grid )
{
    if( !map_self.supports_zlevels() ) {
        // Can't add things on the level above when the map doesn't contain that level.
        return;
    }

    submap *const sub_here = map_self.get_submap_at_grid( grid );
    if( sub_here == nullptr ) {
        debugmsg( "Tried to add tree tops on null submap on %d,%d,%d",
                  grid.x(), grid.y(), grid.z() );
        return;
    }

    bool check_tree_tops = grid.z() > -OVERMAP_DEPTH;

    submap *const sub_below = check_tree_tops ? map_self.get_submap_at_grid( grid + tripoint_rel_sm::below ) :
                              nullptr;

    if( check_tree_tops && sub_below == nullptr ) {
        debugmsg( "Tried to add tree tops to sm at %d,%d,%d, but sm below doesn't exist",
                  grid.x(), grid.y(), grid.z() );
        return;
    }

    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            const ter_id &ter_here = sub_here->get_ter( { x, y } );

            if( !ter_here.id()->has_flag( "EMPTY_SPACE" ) ) {
                continue;
            }

            if( !check_tree_tops ) {
                // Make sure we don't have empty space at lowest z-level
                sub_here->set_ter( { x, y }, ter_t_rock_floor );
                continue;
            }

            const ter_t &ter_below = sub_below->get_ter( { x, y } ).obj();
            if( ter_below.has_flag( "TREE" ) && ter_below.roof ) {
                sub_here->set_ter( { x, y }, ter_below.roof.id() );
            } else
                // This code is needed to handle bashing during mapgen, because the Z level below
                // hasn't yet been generated when the bashing occurs.
                if( ter_here.id() == ter_t_open_air ) {
                    if( ter_below.has_flag( "NATURAL_UNDERGROUND" ) ) {
                        sub_here->set_ter( {x, y}, ter_below.roof );
                    }
                }
        }
    }
}


void map::on_unload( const tripoint_rel_sm &loc )
{
    // Look up the existing map data summary entry, if it's already dynamic we don't
    // need to check all the submaps, just update it.
    tripoint_abs_sm submap_abs_origin = get_abs_sub().xy() + loc;
    tripoint_abs_omt omt_abs_origin;
    point_omt_sm offset_within_omt;
    std::tie( omt_abs_origin, offset_within_omt ) = project_remain<coords::omt>( submap_abs_origin );
    // uuuugh this should be const?
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *world()->overmaps();
    std::shared_ptr<map_data_summary> const_summary = omb.get_omt_summary( omt_abs_origin );
    if( !const_summary ) {
        return;
    }
    bool adjusted = !const_summary->placeholder;


    if( !adjusted ) {
        const tripoint_rel_sm sm_origin = project_to<coords::sm>( omt_abs_origin ) -
                                          get_abs_sub().xy();
        std::vector<point_rel_sm> offsets;
        offsets.reserve( 4 );
        offsets.push_back( point_rel_sm::zero );
        offsets.push_back( point_rel_sm::south );
        offsets.push_back( point_rel_sm::east );
        offsets.push_back( point_rel_sm::south_east );
        for( const point_rel_sm &offset : offsets ) {
            tripoint_rel_sm submap_offset = sm_origin + offset;
            // Is there a better option than this manual check?
            if( submap_offset.x() < 0 || submap_offset.x() >= grid_view_.mapsize() ||
                submap_offset.y() < 0 || submap_offset.y() >= grid_view_.mapsize() ||
                submap_offset.z() < -OVERMAP_DEPTH || submap_offset.z() > OVERMAP_HEIGHT ) {
                continue;
            }
            // Handle null submap ptr, it can definitely happen and we just ignore it.
            if( submap *sm = get_submap_at_grid( submap_offset ); sm && sm->player_adjusted_map ) {
                adjusted = true;
                break;
            }

        }
    }
    // Update just the quadrant of the map_data_summary matching the current submap.
    if( adjusted ) {
        // Just the passable data for now, in future might want to copy the whole thing.
        // TODO: The interface here should be "retrieve writable summary" that handles returning a
        // new summary if the existing one is a placeholder.
        std::shared_ptr<map_data_summary> new_summary = std::make_shared<map_data_summary>
            ( const_summary->passable );
        tripoint_bub_ms submap_origin = get_bub( project_to<coords::ms>( submap_abs_origin ) );
        point summary_origin = offset_within_omt.raw();
        for( point cursor; cursor.y < 12; cursor.y++ ) {
            int y_component = summary_origin.y * 12 + cursor.y;
            for( cursor.x = 0; cursor.x < 12; cursor.x++ ) {
                int x_component = summary_origin.x * 12 + cursor.x;
                bool passable_value = passable( submap_origin + cursor );
                new_summary->passable.set( ( y_component * 24 ) + x_component, passable_value );
            }
        }
        // TODO: minimize copying?
        omb.set_passable( omt_abs_origin, new_summary->passable );
    }
}


void map::copy_grid( const tripoint_rel_sm &to, const tripoint_rel_sm &from )
{
    submap *smap = get_submap_at_grid( from );
    if( smap == nullptr ) {
        debugmsg( "Tried to copy grid from (%d,%d,%d) but the submap is not loaded", from.x(), from.y(),
                  from.z() );
        return;
    }
    setsubmap( get_nonant( to ), smap );
    for( auto &it : smap->vehicles ) {
        it->sm_pos = abs_sub.xy() + to;
    }
}
