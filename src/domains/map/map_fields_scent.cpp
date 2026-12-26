#include "map_internal.h"
#include "domains/items/item_crafting_ops.h"


#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"
bool ccb::domains::maps::is_water_shallow_current( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.has_flag( ter_furn_flag::TFLAG_CURRENT, p ) &&
           !map_self.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p );
}


bool map::is_divable( const tripoint_bub_ms &p ) const
{
    return has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
           has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p );
}


bool map::is_outside( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return true;
    }

    const auto &outside_cache = get_cache_ref( p.z() ).outside_cache;
    return outside_cache[p.x()][p.y()];
}


bool ccb::domains::maps::is_roofed( const map &map_self,  const tripoint_bub_ms &p,
                                    const bool include_vehicles )
{
    if( !map_self.inbounds( p ) ) {
        return false;
    }

    // Walk upward through z-levels looking for any surface that blocks
    // precipitation. The first blocking surface found means this tile is roofed.
    for( int z = p.z() + 1; z <= map_self.max_z(); ++z ) {
        const tripoint_bub_ms check_pos( p.x(), p.y(), z );
        const level_cache *cache = map_self.get_cache_lazy( z );

        // Legacy vehicle surfaces also set floor_cache, so inspect those cells
        // directly when excluding vehicles. Empty cache cells keep the fast path.
        if( cache && !cache->floor_cache_dirty &&
            ( include_vehicles || !cache->floor_cache[p.x()][p.y()] ) ) {
            if( include_vehicles && ( cache->floor_cache[p.x()][p.y()] ||
                                      cache->vehicle_roof_cache[p.x()][p.y()] ) ) {
                return true;
            }
            // Transparent floors (glass, ramps, grates) are marked as "no floor"
            // in floor_cache but are physical surfaces that block precipitation
            if( map_self.has_flag_ter( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR, check_pos ) ) {
                return true;
            }
            // Water surfaces absorb precipitation before it reaches tiles below
            if( map_self.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR_WATER, check_pos ) ) {
                return true;
            }
            continue;
        }

        // Fallback: direct checks when the cache is unavailable or cannot
        // distinguish stationary cover. Mirrors build_floor_cache semantics.

        // TRANSPARENT_FLOOR checked first: blocks precipitation even when
        // combined with vertical-transition flags like GOES_DOWN
        if( map_self.has_flag_ter( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR, check_pos ) ) {
            return true;
        }

        const bool no_floor = map_self.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, check_pos );
        const bool goes_down = map_self.has_flag_ter( ter_furn_flag::TFLAG_GOES_DOWN, check_pos );

        if( !no_floor && !goes_down ) {
            return true;
        }

        if( map_self.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR_WATER, check_pos ) ) {
            return true;
        }

        // SUN_ROOF_ABOVE on furniture at z-1 overrides no-floor at z
        // (matching build_floor_cache which checks below_submap furniture)
        const tripoint_bub_ms below_pos( p.x(), p.y(), z - 1 );
        if( map_self.inbounds( below_pos ) &&
            map_self.has_flag_furn( ter_furn_flag::TFLAG_SUN_ROOF_ABOVE, below_pos ) ) {
            return true;
        }

        // Check for vehicle roof/opaque parts at this level
        if( include_vehicles ) {
            const optional_vpart_position vp = map_self.veh_at( check_pos );
            if( vp && ( vp->part_with_feature( VPFLAG_ROOF, false ) ||
                        vp->part_with_feature( VPFLAG_OPAQUE, false ) ) ) {
                return true;
            }
        }
    }

    return false;
}


bool ccb::domains::maps::is_last_ter_wall( const map &map_self,  const bool no_furn,
        const point_bub_ms &p,
        const point_bub_ms &max, const direction dir )
{
    point mov;
    switch( dir ) {
        case direction::NORTH:
            mov.y = -1;
            break;
        case direction::SOUTH:
            mov.y = 1;
            break;
        case direction::WEST:
            mov.x = -1;
            break;
        case direction::EAST:
            mov.x = 1;
            break;
        default:
            break;
    }
    point_bub_ms p2( p );
    bool result = true;
    bool loop = true;
    while( loop && ( ( dir == direction::NORTH && p2.y() >= 0 ) ||
                     ( dir == direction::SOUTH && p2.y() < max.y() ) ||
                     ( dir == direction::WEST  && p2.x() >= 0 ) ||
                     ( dir == direction::EAST  && p2.x() < max.x() ) ) ) {
        if( no_furn && map_self.has_furn( p2 ) ) {
            loop = false;
            result = false;
        } else if( !map_self.has_flag_ter( ter_furn_flag::TFLAG_FLAT, p2 ) ) {
            loop = false;
            if( !map_self.has_flag_ter( ter_furn_flag::TFLAG_WALL, p2 ) ) {
                result = false;
            }
        }
        p2.x() += mov.x;
        p2.y() += mov.y;
    }
    return result;
}


bool ccb::domains::maps::tinder_at( map &map_self,  const tripoint_bub_ms &p )
{
    for( const item &i : map_self.i_at( p ) ) {
        if( i.has_flag( flag_TINDER ) ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::flammable_items_at( map &map_self,  const tripoint_bub_ms &p,
        int threshold )
{
    if( !map_self.has_items( p ) ||
        ( map_self.has_flag( ter_furn_flag::TFLAG_SEALED, p ) &&
          !map_self.has_flag( ter_furn_flag::TFLAG_ALLOW_FIELD_EFFECT, p ) ) ) {
        // Sealed containers don't allow fire, so shouldn't allow setting the fire either
        return false;
    }

    for( const item &i : map_self.i_at( p ) ) {
        if( ccb::domains::items::flammable( i,  threshold ) ) {
            return true;
        }
    }

    return false;
}


bool ccb::domains::maps::is_flammable( map &map_self,  const tripoint_bub_ms &p )
{
    // No fires on water tiles regardless of other factors
    if( map_self.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p ) ||
        map_self.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ) {
        return false;
    }

    if( map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ) {
        return true;
    }

    if( map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ) {
        return true;
    }

    if( map_self.get_field_intensity( p, fd_web ) > 0 ) {
        return true;
    }

    if( ccb::domains::maps::flammable_items_at( map_self,  p ) ) {
        return true;
    }

    return false;
}


void ccb::domains::maps::decay_fields_and_scent( map &map_self,  const time_duration &amount,
        const map_simulation_regions *regions )
{
    // TODO: Make this happen on all z-levels

    // Decay scent separately, so that later we can use field count to skip empty submaps
    if( map_self.world() != nullptr && map_self.world()->scent() != nullptr ) {
        map_self.world()->scent()->decay();
    }

    // Coordinate code copied from lightmap calculations
    // TODO: Z
    const int smz = map_self.abs_sub.z();
    const auto &outside_cache = map_self.get_cache_ref( smz ).outside_cache;
    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            if( regions &&
                !regions->owns( map_self, map_self.abs_sub.xy() + tripoint_rel_sm( smx, smy, smz ) ) ) {
                continue;
            }
            submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{ smx, smy, smz } );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to process field at (%d,%d,%d) but the submap is not loaded", smx, smy, smz );
                continue;
            }
            int to_proc = cur_submap->field_count;
            if( to_proc < 1 ) {
                if( to_proc < 0 ) {
                    cur_submap->field_count = 0;
                    dbg( D_ERROR ) << "map::decay_fields_and_scent: submap at "
                                   << ( map_self.abs_sub + point( smx, smy ) ).to_string()
                                   << "has " << to_proc << " field_count";
                }
                // This submap has no fields
                continue;
            }

            for( int sx = 0; sx < SEEX; ++sx ) {
                if( to_proc < 1 ) {
                    // This submap had some fields, but all got proc'd already
                    break;
                }

                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point p( sx + smx * SEEX, sy + smy * SEEY );

                    const field &fields = std::as_const( *cur_submap ).get_field( { sx, sy} );
                    if( !outside_cache[p.x][p.y] ) {
                        to_proc -= fields.field_count();
                        continue;
                    }

                    for( const auto &fp : fields ) {
                        to_proc--;
                        field_entry cur = fp.second;
                        const field_type_id type = cur.get_field_type();
                        const int decay_amount_factor =  type.obj().decay_amount_factor;
                        if( decay_amount_factor != 0 ) {
                            const time_duration decay_amount = amount / decay_amount_factor;
                            cur.set_field_age( cur.get_field_age() + decay_amount );
                        }
                    }
                }
            }

            if( to_proc > 0 ) {
                cur_submap->field_count = cur_submap->field_count - to_proc;
                dbg( D_ERROR ) << "map::decay_fields_and_scent: submap at "
                               << map_self.abs_sub.to_string()
                               << "has " << cur_submap->field_count - to_proc << "fields, but "
                               << cur_submap->field_count << " field_count";
            }
        }
    }
}


point_bub_ms ccb::domains::maps::random_outdoor_tile( const map &map_self )
{
    std::vector<point_bub_ms> options;
    for( const tripoint_bub_ms &p : map_self.points_on_zlevel() ) {
        if( map_self.is_outside( { p.xy(), map_self.abs_sub.z() } ) ) {
            const point_bub_ms temp{ p.xy() };
            options.emplace_back( temp );
        }
    }
    return random_entry( map_self.world(),  options, point_bub_ms::zero );
}


bool ccb::domains::maps::has_adjacent_furniture_with( const map &map_self,
        const tripoint_bub_ms &p,
        const std::function<bool( const furn_t & )> &filter )
{
    for( const tripoint_bub_ms &adj : map_self.points_in_radius( p, 1 ) ) {
        if( map_self.has_furn( adj ) && filter( map_self.furn( adj ).obj() ) ) {
            return true;
        }
    }

    return false;
}


bool ccb::domains::maps::has_nearby_fire( const map &map_self,  const tripoint_bub_ms &p,
        int radius )
{
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, radius ) ) {
        if( ccb::domains::maps::has_field_at( map_self,  pt, fd_fire ) ) {
            return true;
        }
        if( map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_USABLE_FIRE, pt ) ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::has_nearby_table( const map &map_self,  const tripoint_bub_ms &p,
        int radius )
{
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, radius ) ) {
        if( map_self.has_flag( ter_furn_flag::TFLAG_FLAT_SURF, pt ) ) {
            return true;
        }
        const optional_vpart_position vp = map_self.veh_at( pt );
        if( vp && vp->part_with_feature( "FLAT_SURF", true ) ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::has_nearby_chair( const map &map_self,  const tripoint_bub_ms &p,
        int radius )
{
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, radius ) ) {
        const optional_vpart_position vp = map_self.veh_at( pt );
        if( map_self.has_flag( ter_furn_flag::TFLAG_CAN_SIT, pt ) ) {
            return true;
        }
        if( vp && vp->vehicle().has_part( "SEAT" ) ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::has_nearby_ter( const map &map_self,  const tripoint_bub_ms &p,
        const ter_id &type, int radius )
{
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, radius ) ) {
        if( map_self.ter( pt ) == type ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::terrain_moppable( map &map_self,  const tripoint_bub_ms &p )
{
    // Moppable items ( spills )
    if( !map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        map_stack items = map_self.i_at( p );
        auto found = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.made_of( phase_id::LIQUID );
        } );

        if( found != items.end() ) {
            return true;
        }
    }

    // Moppable fields ( blood )
    for( const std::pair<const field_type_id, field_entry> &pr : map_self.field_at( p ) ) {
        if( pr.first->phase == phase_id::LIQUID || pr.first->moppable ) {
            return true;
        }
    }

    // Moppable vehicles ( blood splatter )
    if( const optional_vpart_position ovp = map_self.veh_at( p ) ) {
        vehicle *const veh = &ovp->vehicle();
        const std::vector<int> candidates = veh->is_subtile()
                                            ? veh->parts_at_world_tile( veh->part( ovp->part_index() ).precalc[0] )
                                            : veh->parts_at_relative( ovp->mount_pos3(), true );
        for( const int elem : candidates ) {
            const vehicle_part &vp = veh->part( elem );
            if( vp.blood > 0 ) {
                return true;
            }

            const vehicle_stack items = veh->get_items( vp );
            auto found = std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
            } );

            if( found != items.end() ) {
                return true;
            }
        }
    }

    return false;
}


bool ccb::domains::maps::mop_spills( map &map_self,  const tripoint_bub_ms &p )
{
    bool retval = false;

    if( !map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        map_stack items = map_self.i_at( p );
        auto new_end = std::remove_if( items.begin(), items.end(), []( const item & it ) {
            return it.made_of( phase_id::LIQUID );
        } );
        retval = new_end != items.end();
        while( new_end != items.end() ) {
            new_end = items.erase( new_end );
        }
    }

    field &fld = map_self.field_at( p );
    for( const auto &it : fld ) {
        if( it.first->phase == phase_id::LIQUID || it.first->moppable ) {
            map_self.remove_field( p, it.first );
            retval = true;
        }
    }

    if( const optional_vpart_position ovp = map_self.veh_at( p ) ) {
        vehicle *const veh = &ovp->vehicle();
        const std::vector<int> candidates = veh->is_subtile()
                                            ? veh->parts_at_world_tile( veh->part( ovp->part_index() ).precalc[0] )
                                            : veh->parts_at_relative( ovp->mount_pos3(), true );
        for( const int elem : candidates ) {
            vehicle_part &vp = veh->part( elem );
            if( vp.blood > 0 ) {
                vp.blood = 0;
                retval = true;
            }
            //remove any liquids that somehow didn't fall through to the ground
            vehicle_stack here = veh->get_items( vp );
            auto new_end = std::remove_if( here.begin(), here.end(), []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
            } );
            retval |= ( new_end != here.end() );
            while( new_end != here.end() ) {
                new_end = here.erase( new_end );
            }
        }
    } // if veh != 0
    return retval;
}


const std::vector<tripoint_bub_ms> &ccb::domains::maps::get_furn_field_locations(
    const map &map_self )
{
    return map_self.indices().field_furn_locs;
}


const std::vector<tripoint_bub_ms> &ccb::domains::maps::get_ter_field_locations(
    const map &map_self )
{
    return map_self.indices().field_ter_locs;
}


enum iteration_state {
    ITER_CONTINUE = 0,
    ITER_SKIP_SUBMAP,
    ITER_SKIP_ZLEVEL
};

template<typename Functor>
static void function_over( const map &here, const tripoint_bub_ms &start,
                           const tripoint_bub_ms &end, Functor fun )
{
    // start and end are just two points, end can be "before" start
    // Also clip the area to map area
    const tripoint_bub_ms min( std::max( std::min( start.x(), end.x() ), 0 ),
                               std::max( std::min( start.y(), end.y() ),
                                         0 ), std::max( std::min( start.z(), end.z() ), here.min_z() ) );
    const tripoint_bub_ms max( std::min( std::max( start.x(), end.x() ), SEEX * here.getmapsize() - 1 ),
                               std::min( std::max( start.y(), end.y() ), SEEY * here.getmapsize() - 1 ),
                               std::min( std::max( start.z(),
                                         end.z() ),
                                         here.max_z() ) );

    // Submaps that contain the bounding points
    const point_bub_sm min_sm( min.x() / SEEX, min.y() / SEEY );
    const point_bub_sm max_sm( max.x() / SEEX, max.y() / SEEY );
    // Z outermost, because submaps are flat
    tripoint_rel_sm gp;
    int &z = gp.z();
    int &smx = gp.x();
    int &smy = gp.y();
    for( z = min.z(); z <= max.z(); z++ ) {
        for( smx = min_sm.x(); smx <= max_sm.x(); smx++ ) {
            for( smy = min_sm.y(); smy <= max_sm.y(); smy++ ) {
                submap const *cur_submap = here.get_submap_at_grid( { smx, smy, z } );
                if( cur_submap == nullptr ) {
                    debugmsg( "Tried to function over (%d,%d,%d) but the submap is not loaded", smx, smy, z );
                    continue;
                }
                // Bounds on the submap coordinates
                const point_bub_sm sm_min( smx > min_sm.x() ? 0 : min.x() % SEEX,
                                           smy > min_sm.y() ? 0 : min.y() % SEEY );
                const point_bub_sm sm_max( smx < max_sm.x() ? SEEX - 1 : max.x() % SEEX,
                                           smy < max_sm.y() ? SEEY - 1 : max.y() % SEEY );

                point_sm_ms lp;
                int &sx = lp.x();
                int &sy = lp.y();
                for( sx = sm_min.x(); sx <= sm_max.x(); ++sx ) {
                    for( sy = sm_min.y(); sy <= sm_max.y(); ++sy ) {
                        const iteration_state rval = fun( gp, cur_submap, lp );
                        if( rval != ITER_CONTINUE ) {
                            switch( rval ) {
                                case ITER_SKIP_ZLEVEL:
                                    smx = here.getmapsize() + 1;
                                    smy = here.getmapsize() + 1;
                                    [[fallthrough]];
                                case ITER_SKIP_SUBMAP:
                                    sx = SEEX;
                                    sy = SEEY;
                                    break;
                                default:
                                    return;
                            }
                        }
                    }
                }
            }
        }
    }
}


void ccb::domains::maps::scent_blockers( map &map_self,
        std::array<std::array<bool, MAPSIZE_X>, MAPSIZE_Y> &blocks_scent,
        std::array<std::array<bool, MAPSIZE_X>, MAPSIZE_Y> &reduces_scent,
        const point_bub_ms &min, const point_bub_ms &max )
{
    ter_furn_flag reduce = ter_furn_flag::TFLAG_REDUCE_SCENT;
    ter_furn_flag block = ter_furn_flag::TFLAG_NO_SCENT;
    auto fill_values = [&]( const tripoint_rel_sm & gp, const submap * sm, const point_sm_ms & lp ) {
        // We need to generate the x/y coordinates, because we can't get them "for free"
        const point_sm_ms p = lp + coords::project_to<coords::ms>( gp.xy() );
        if( sm->get_ter( lp ).obj().has_flag( block ) ) {
            blocks_scent[p.x()][p.y()] = true;
            reduces_scent[p.x()][p.y()] = false;
        } else if( sm->get_ter( lp ).obj().has_flag( reduce ) ||
                   sm->get_furn( lp ).obj().has_flag( reduce ) ) {
            blocks_scent[p.x()][p.y()] = false;
            reduces_scent[p.x()][p.y()] = true;
        } else {
            blocks_scent[p.x()][p.y()] = false;
            reduces_scent[p.x()][p.y()] = false;
        }

        return ITER_CONTINUE;
    };

    function_over( map_self, tripoint_bub_ms( min, map_self.abs_sub.z() ), tripoint_bub_ms( max,
                   map_self.abs_sub.z() ),
                   fill_values );

    const int min_x = std::max( 0, std::min( min.x(), max.x() ) );
    const int min_y = std::max( 0, std::min( min.y(), max.y() ) );
    const int max_x = std::min( MAPSIZE_X - 1, std::max( min.x(), max.x() ) );
    const int max_y = std::min( MAPSIZE_Y - 1, std::max( min.y(), max.y() ) );
    if( min_x > max_x || min_y > max_y ) {
        return;
    }
    const inclusive_rectangle<point_bub_ms> local_bounds(
        point_bub_ms( min_x, min_y ), point_bub_ms( max_x, max_y ) );

    // Now vehicles (scan only current Z level via level_cache without building VehicleList)
    if( const level_cache *const lc = map_self.get_cache_lazy( map_self.abs_sub.z() ) ) {
        for( vehicle *const veh_ptr : lc->vehicle_list ) {
            if( veh_ptr == nullptr ) {
                continue;
            }
            for( const vpart_reference &vp : veh_ptr->get_all_parts_with_fakes() ) {
                if( !vp.has_feature( VPFLAG_OBSTACLE ) &&
                    ( !vp.has_feature( VPFLAG_OPENABLE ) || !vp.part().open ) ) {
                    continue;
                }
                const tripoint_bub_ms part_pos = vp.pos_bub( map_self );
                if( local_bounds.contains( part_pos.xy() ) ) {
                    reduces_scent[part_pos.x()][part_pos.y()] = true;
                }
            }
        }
    }
}
