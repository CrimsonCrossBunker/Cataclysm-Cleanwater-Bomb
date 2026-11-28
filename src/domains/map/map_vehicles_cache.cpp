#include "map_internal.h"

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

static void erase_cached_vehicle_ladders( std::map<tripoint_bub_ms, std::pair<vehicle *, int> >
        &cache,
        const vehicle *veh )
{
    erase_if( cache, [veh]( const std::pair<const tripoint_bub_ms, std::pair<vehicle *, int>> &entry ) {
        return entry.second.first == veh;
    } );
}


// Vehicle functions

VehicleList map::get_vehicles()
{
    if( !zlevels ) {
        return get_vehicles( tripoint_bub_ms( 0, 0, abs_sub.z() ),
                             tripoint_bub_ms( SEEX * my_MAPSIZE, SEEY * my_MAPSIZE, abs_sub.z() ) );
    }

    return get_vehicles( tripoint_bub_ms( 0, 0, -OVERMAP_DEPTH ),
                         tripoint_bub_ms( SEEX * my_MAPSIZE, SEEY * my_MAPSIZE, OVERMAP_HEIGHT ) );
}


bool map::place_vehicle( std::unique_ptr<vehicle> &&new_vehicle )
{
    bool collision = false;
    // This works in the dimension shift case specifically because
    // the old map origin and the new map origin are the same,
    // if that is no longer the case something else will need to happen here.
    tripoint_bub_ms vehicle_origin = new_vehicle->pos_bub( *this );
    for( std::pair<const point_rel_ms, std::vector<int>> &mount_point : new_vehicle->relative_parts ) {
        if( impassable( vehicle_origin + mount_point.first ) ) {
            collision = true;
            break;
        }
    }
    submap *place_on_submap = get_submap_at_grid( new_vehicle->sm_pos - get_abs_sub().xy() );
    if( place_on_submap == nullptr ) {
        debugmsg( "Tried to add vehicle at %s but the submap is not loaded",
                  new_vehicle->sm_pos.to_string() );
    } else {
        place_on_submap->ensure_nonuniform();
        place_on_submap->vehicles.push_back( std::move( new_vehicle ) );
    }
    return collision;
}


vehicle *map::restore_vehicle_snapshot( std::unique_ptr<vehicle> replica,
                                        const tripoint_abs_ms &position, vehicle *previous )
{
    if( !replica || !inbounds( position ) ) {
        return nullptr;
    }
    const tripoint_bub_ms pos = get_bub( position );
    point_sm_ms offset;
    submap *const destination = unsafe_get_submap_at( pos, offset );
    if( !destination ) {
        return nullptr;
    }
    replica->sm_pos = project_to<coords::sm>( position );
    replica->pos = offset;
    replica->precalc_mounts( 0, replica->pivot_rotation[0], replica->pivot_anchor[0] );
    if( previous ) {
        destroy_vehicle( previous );
    }
    vehicle *const restored = replica.get();
    restored->refresh_active_item_cache();
    destination->ensure_nonuniform();
    destination->vehicles.push_back( std::move( replica ) );
    invalidate_max_populated_zlev( pos.z() );
    get_cache( pos.z() ).vehicle_list.insert( restored );
    add_vehicle_to_cache( restored );
    on_vehicle_moved( pos.z() );
    return restored;
}


void map::rebuild_vehicle_level_caches()
{
    clear_vehicle_level_caches();

    for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
        // Cache all vehicles
        level_cache *ch = get_cache_lazy( gridz );

        if( ch ) {
            for( vehicle * const &elem : ch->vehicle_list ) {
                cache_vehicle_parts( *elem );
            }
        }
    }
}


void map::add_vehicle_to_cache( vehicle *veh )
{
    if( veh == nullptr ) {
        debugmsg( "Tried to add null vehicle to cache" );
        return;
    }
    cache_vehicle_parts( *veh );
    refresh_vehicle_in_shared_views( *veh, veh->sm_pos, nullptr );
}


void map::cache_vehicle_parts( vehicle &veh )
{
    erase_cached_vehicle_ladders( cached_veh_ladders, &veh );

    std::set<int> occupied_levels;
    // Get parts
    for( const vpart_reference &vpr : veh.get_all_parts_with_fakes() ) {
        if( vpr.part().removed ) {
            continue;
        }
        const tripoint_bub_ms p = veh.bub_part_pos( *this, vpr.part() );
        if( !inbounds_z( p.z() ) ) {
            continue;
        }
        occupied_levels.insert( p.z() );
        level_cache &ch = get_cache( p.z() );
        ch.set_veh_cached_parts( p, veh, static_cast<int>( vpr.part_index() ) );
        if( inbounds( p ) ) {
            ch.set_veh_exists_at( p, true );
            set_transparency_cache_dirty( p );
        }
        const int part = veh.avail_part_with_feature( static_cast<int>( vpr.part_index() ),
            VPFLAG_LADDER );
        if( part != -1 ) {
            const vehicle_part &ladder_part = veh.part( part );
            const int length = ladder_part.info().ladder_length();
            const tripoint_bub_ms ladder_top = veh.bub_part_pos( *this, ladder_part );
            for( int dz = 0; dz <= length; ++dz ) {
                tripoint_bub_ms ladder_pos = ladder_top;
                ladder_pos.z() -= dz;
                if( inbounds_z( ladder_pos.z() ) ) {
                    cached_veh_ladders[ladder_pos] = std::make_pair( &veh, part );
                }
            }
        }
    }
    for( int level : occupied_levels ) {
        on_vehicle_moved( level );
    }
}


void map::clear_vehicle_point_from_cache( vehicle *veh, const tripoint_bub_ms &pt )
{
    if( veh == nullptr ) {
        debugmsg( "Tried to add null vehicle to cache" );
        return;
    }

    level_cache *ch = get_cache_lazy( pt.z() );
    if( ch ) {
        if( inbounds( pt ) ) {
            ch->set_veh_exists_at( pt, false );
        }
        ch->clear_veh_from_veh_cached_parts( pt, veh );
    }
    erase_cached_vehicle_ladders( cached_veh_ladders, veh );
}


void map::clear_vehicle_level_caches( )
{
    for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
        level_cache *ch = get_cache_lazy( gridz );
        if( ch ) {
            ch->clear_vehicle_cache();
        }
    }
    cached_veh_ladders.clear();
}


void map::remove_vehicle_from_cache( vehicle *veh, int zmin, int zmax )
{
    erase_cached_vehicle_ladders( cached_veh_ladders, veh );
    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        level_cache *const ch = get_cache_lazy( gridz );
        if( ch != nullptr ) {
            ch->vehicle_list.erase( veh );
            ch->zone_vehicles.erase( veh );
        }
        dirty_vehicle_list.erase( veh );
    }
}


void map::reset_vehicles_sm_pos()
{
    int const zmin = zlevels ? -OVERMAP_DEPTH : abs_sub.z();
    int const zmax = zlevels ? OVERMAP_HEIGHT : abs_sub.z();
    for( int z = zmin; z <= zmax; z++ ) {
        level_cache &ch = get_cache( z );
        for( int x = 0; x < getmapsize(); x++ ) {
            for( int y = 0; y < getmapsize(); y++ ) {
                tripoint_rel_sm const grid( x, y, z );
                submap *const sm = get_submap_at_grid( grid );
                if( sm != nullptr ) {
                    for( auto const &elem : sm->vehicles ) {
                        // This should be redundant.
                        elem->sm_pos = abs_sub.xy() + grid;
                        cache_vehicle_parts( *elem );
                        ccb::internal::map_split::add_vehicle_to_list( ch, &*elem );
                    }
                }
            }
        }
    }
}


void map::clear_vehicle_list( const int zlev )
{
    auto *ch = get_cache_lazy( zlev );
    if( ch ) {
        ch->vehicle_list.clear();
        ch->zone_vehicles.clear();
    }
}


void map::update_vehicle_list( const submap *const to, const int zlev )
{
    // Update vehicle data
    level_cache &ch = get_cache( zlev );
    for( const auto &elem : to->vehicles ) {
        ccb::internal::map_split::add_vehicle_to_list( ch, elem.get() );
    }
}


void map::forget_vehicle_projection( vehicle &veh )
{
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        if( level_cache *cache = get_cache_lazy( z ); cache && cache->forget_vehicle( veh ) ) {
            on_vehicle_moved( z );
        }
    }
    erase_cached_vehicle_ladders( cached_veh_ladders, &veh );
    dirty_vehicle_list.erase( &veh );
}


void map::refresh_vehicle_in_shared_views( vehicle &veh, const tripoint_abs_sm &old_pos,
        const submap *old_storage )
{
    if( !g || !g->multiplayer_session().has_regions() ) {
        return;
    }
    const auto submap_at = []( const map & view, const tripoint_abs_sm & pos ) -> const submap * {
        return view.has_loaded_submap( pos ) ?
                   view.get_submap_at_grid( pos - view.abs_sub.xy() ) : nullptr;
    };
    const submap *new_storage = submap_at( *this, veh.sm_pos );
    const auto stores_vehicle = [&veh]( const std::unique_ptr<vehicle> &entry ) {
        return entry.get() == &veh;
    };
    if( new_storage && std::none_of( new_storage->vehicles.begin(), new_storage->vehicles.end(),
                                     stores_vehicle ) ) {
        new_storage = nullptr;
    }
    if( !old_storage && !new_storage ) {
        return;
    }
    for( const auto &entry : g->multiplayer_session().active_maps( reality_bubble() ) ) {
        map &view = entry.get();
        if( &view == this ) {
            continue;
        }
        const bool shared_before = old_storage && submap_at( view, old_pos ) == old_storage;
        const bool shared_after = new_storage && submap_at( view, veh.sm_pos ) == new_storage;
        if( shared_before || shared_after ) {
            const bool needs_cleanup = dirty_vehicle_list.count( &veh ) ||
                                       view.dirty_vehicle_list.count( &veh );
            view.forget_vehicle_projection( veh );
            if( shared_after ) {
                ccb::internal::map_split::add_vehicle_to_list( view.get_cache( veh.sm_pos.z() ), &veh );
                view.cache_vehicle_parts( veh );
                view.on_vehicle_moved( veh.sm_pos.z() );
                view.invalidate_max_populated_zlev( veh.sm_pos.z() );
                if( needs_cleanup ) {
                    view.dirty_vehicle_list.insert( &veh );
                }
            }
        }
    }
}


std::unique_ptr<vehicle> map::detach_vehicle( vehicle *veh )
{
    if( veh == nullptr ) {
        debugmsg( "map::detach_vehicle was passed nullptr" );
        return std::unique_ptr<vehicle>();
    }

    int z = veh->sm_pos.z();
    if( z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT ) {
        debugmsg( "detach_vehicle got a vehicle outside allowed z-level range!  name=%s, submap:%s",
                  veh->name, veh->sm_pos.to_string() );
        // Try to fix by moving the vehicle here
        z = veh->sm_pos.z() = abs_sub.z();
    }

    // Unboard all passengers before detaching
    for( const vpart_reference &part : veh->get_avail_parts( VPFLAG_BOARDABLE ) ) {
        Character *passenger = part.get_passenger();
        if( passenger ) {
            unboard_vehicle( part, passenger );
        }
    }
    veh->invalidate_towing( *this, true );
    submap *const current_submap = get_submap_at_grid( veh->sm_pos - abs_sub.xy() );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to detach vehicle at %s but the submap is not loaded",
                  veh->sm_pos.to_string() );
        return std::unique_ptr<vehicle>();
    }

    level_cache &ch = get_cache( z );
    for( size_t i = 0; i < current_submap->vehicles.size(); i++ ) {
        if( current_submap->vehicles[i].get() == veh ) {
            for( const tripoint_abs_ms &pt : veh->get_points() ) {
                if( inbounds( pt ) ) {
                    memory_cache_dec_set_dirty( get_bub( pt ), true );
                }
                get_avatar().memorize_clear_decoration( pt, "vp_" );
            }
            ch.vehicle_list.erase( veh );
            ch.zone_vehicles.erase( veh );
            std::unique_ptr<vehicle> result = std::move( current_submap->vehicles[i] );
            current_submap->vehicles.erase( current_submap->vehicles.begin() + i );
            refresh_vehicle_in_shared_views( *veh, veh->sm_pos, current_submap );
            if( veh->tracking_on ) {
                overmap_buffer.remove_vehicle( veh );
            }
            dirty_vehicle_list.erase( veh );
            rebuild_vehicle_level_caches();
            set_pathfinding_cache_dirty( z );
            return result;
        }
    }
    debugmsg( "detach_vehicle can't find it!  name=%s, submap:%s", veh->name,
              veh->sm_pos.to_string() );
    return std::unique_ptr<vehicle>();
}


void map::destroy_vehicle( vehicle *veh )
{
    detach_vehicle( veh );
}


void map::on_vehicle_moved( const int smz )
{
    set_outside_cache_dirty( smz );
    set_transparency_cache_dirty( smz );
    set_floor_cache_dirty( smz );
    set_floor_cache_dirty( smz + 1 );
    set_pathfinding_cache_dirty( smz );
}


void map::on_vehicle_opening_changed( vehicle &veh, const tripoint_abs_ms &part )
{
    set_transparency_cache_dirty( veh.sm_pos.z() );
    set_seen_cache_dirty( get_bub( part ) );
    refresh_vehicle_in_shared_views( veh, veh.sm_pos, nullptr );
}


// 3D vehicle functions

VehicleList map::get_vehicles( const tripoint_bub_ms &start, const tripoint_bub_ms &end )
{
    const int chunk_sx = std::max( 0, ( start.x() / SEEX ) - 1 );
    const int chunk_ex = std::min( my_MAPSIZE - 1, ( end.x() / SEEX ) + 1 );
    const int chunk_sy = std::max( 0, ( start.y() / SEEY ) - 1 );
    const int chunk_ey = std::min( my_MAPSIZE - 1, ( end.y() / SEEY ) + 1 );
    const int chunk_sz = start.z();
    const int chunk_ez = end.z();
    VehicleList vehs;

    for( int cx = chunk_sx; cx <= chunk_ex; ++cx ) {
        for( int cy = chunk_sy; cy <= chunk_ey; ++cy ) {
            for( int cz = chunk_sz; cz <= chunk_ez; ++cz ) {
                submap *current_submap = get_submap_at_grid( tripoint_rel_sm{ cx, cy, cz } );
                if( current_submap == nullptr ) {
                    debugmsg( "Tried to process vehicle at (%d,%d,%d) but the submap is not loaded", cx, cy, cz );
                    continue;
                }
                for( const auto &elem : current_submap->vehicles ) {
                    // Ensure the vehicle z-position is correct
                    elem->sm_pos.z() = cz;
                    wrapped_vehicle w;
                    w.v = elem.get();
                    w.pos = w.v->pos_bub( *this );
                    vehs.push_back( w );
                }
            }
        }
    }

    return vehs;
}


optional_vpart_position map::veh_at( const tripoint_abs_ms &p ) const
{
    return veh_at( get_bub( p ) );
}


optional_vpart_position map::veh_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) || !const_cast<map *>( this )->get_cache( p.z() ).get_veh_in_active_range() ) {
        return optional_vpart_position( std::nullopt );
    }

    int part_num = 1;
    vehicle *const veh = const_cast<map *>( this )->veh_at_internal( p, part_num );
    if( !veh ) {
        return optional_vpart_position( std::nullopt );
    }
    return optional_vpart_position( vpart_position( *veh, part_num ) );
}


const vehicle *map::veh_at_internal( const tripoint_bub_ms &p, int &part_num ) const
{
    // This function is called A LOT. Move as much out of here as possible.
    const level_cache &ch = get_cache( p.z() );
    if( !ch.get_veh_in_active_range() || !ch.get_veh_exists_at( p ) ) {
        part_num = -1;
        return nullptr; // Clear cache indicates no vehicle. This should optimize a great deal.
    }

    std::pair<vehicle *, int> ret = ch.get_veh_cached_parts( p );
    if( ret.first ) {
        part_num = ret.second;
        return ret.first;
    }

    debugmsg( "vehicle part cache indicated vehicle not found: %d %d %d", p.x(), p.y(), p.z() );
    part_num = -1;
    return nullptr;
}



vehicle *map::veh_at_internal( const tripoint_bub_ms &p, int &part_num )
{
    return const_cast<vehicle *>( const_cast<const map *>( this )->veh_at_internal( p, part_num ) );
}


void map::board_vehicle( const tripoint_bub_ms &pos, Character *p )
{
    if( p == nullptr ) {
        debugmsg( "map::board_vehicle: null player" );
        return;
    }

    const std::optional<vpart_reference> vp = veh_at( pos ).part_with_feature( VPFLAG_BOARDABLE,
        true );
    if( !vp ) {
        avatar *player_character = p->as_avatar();
        if( player_character != nullptr &&
            player_character->body_state().grab_point.x() == 0 && player_character->body_state().grab_point.y() == 0 ) {
            debugmsg( "map::board_vehicle: vehicle with unbroken and BOARDABLE part not found" );
        }
        return;
    }
    if( vp->part().has_flag( vp_flag::passenger_flag ) ) {
        Character *psg = vp->vehicle().get_passenger( vp->part_index() );
        if( psg == p && p->pos_abs() == get_abs( pos ) ) {
            p->body_state().in_vehicle = true;
            return;
        }
        debugmsg( "map::board_vehicle: %s failed to board passenger (%s) is already there",
                  p ? p->get_name() : "<null_boarder>",
                  psg ? psg->get_name() : "<null_passenger>" );
        unboard_vehicle( pos );
    }
    vp->part().set_flag( vp_flag::passenger_flag );
    vp->part().passenger_id = p->getID();
    vp->vehicle().invalidate_mass();

    p->body_state().in_vehicle = true;
    p->setpos( *this, pos );
    if( p->is_avatar() ) {
        g->update_map( *p->as_avatar() );
    }
}


void map::unboard_vehicle( const vpart_reference &vp, Character *passenger, bool dead_passenger )
{
    // Mark the part as un-occupied regardless of whether there's a live passenger here.
    vp.part().remove_flag( vp_flag::passenger_flag );
    vp.part().passenger_id = character_id();
    vp.vehicle().invalidate_mass();

    if( !passenger ) {
        if( !dead_passenger ) {
            debugmsg( "map::unboard_vehicle: passenger not found" );
        }
        return;
    }
    passenger->body_state().in_vehicle = false;
    if( passenger->body_state().controlling_vehicle ) {
        // If the driver left, stop autodriving.
        vp.vehicle().stop_autodriving( false );
        // Only make vehicle go out of control if the driver is the one unboarding.
        vp.vehicle().skidding = true;
    }
    passenger->body_state().controlling_vehicle = false;
}


void map::unboard_vehicle( const tripoint_bub_ms &p, bool dead_passenger )
{
    const std::optional<vpart_reference> vp = veh_at( p ).part_with_feature( VPFLAG_BOARDABLE, false );
    Character *occupant = get_creature_tracker().creature_at<Character>( p );
    if( !vp ) {
        if( occupant && occupant->body_state().in_vehicle ) {
            DebugLog( D_WARNING, D_MAP ) << "Clearing stale passenger state without a vehicle at " << p;
            occupant->body_state().in_vehicle = false;
            occupant->body_state().controlling_vehicle = false;
        } else {
            debugmsg( "map::unboard_vehicle: vehicle not found" );
        }
        return;
    }
    Character *passenger = vp->get_passenger();
    if( !passenger && occupant && occupant->body_state().in_vehicle ) {
        passenger = occupant;
    }
    unboard_vehicle( *vp, passenger, dead_passenger );
}


void map::level_vehicle( vehicle &veh )
{
    int cnt = 0;
    while( !veh.level_vehicle( *this ) && cnt < ( 2 * OVERMAP_DEPTH ) ) {
        cnt++;
    }
}


bool map::displace_water( const tripoint_bub_ms &p )
{
    // Check for shallow water
    if( has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ) {
        int dis_places = 0;
        int sel_place = 0;
        for( int pass = 0; pass < 2; pass++ ) {
            // we do 2 passes.
            // first, count how many non-water places around
            // then choose one within count and fill it with water on second pass
            if( pass != 0 ) {
                sel_place = rng( 0, dis_places - 1 );
                dis_places = 0;
            }
            for( const tripoint_bub_ms &temp : points_in_radius( p, 1 ) ) {
                if( temp != p
                    || impassable_ter_furn( temp )
                    || has_flag( ter_furn_flag::TFLAG_DEEP_WATER, temp ) ) {
                    continue;
                }
                if( has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ||
                    has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
                    continue;
                }
                if( pass != 0 && dis_places == sel_place ) {
                    ter_set( temp, ter_t_water_sh );
                    ter_set( temp, ter_t_dirt );
                    return true;
                }

                dis_places++;
            }
        }
    }
    return false;
}
