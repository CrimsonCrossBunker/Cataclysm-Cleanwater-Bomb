#include "map_internal.h"
#include "domains/character/player_session_state.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/map/clzones.h"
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
    if( !grid_view_.zlevels() ) {
        return get_vehicles( tripoint_bub_ms( 0, 0, abs_sub.z() ),
                             tripoint_bub_ms( SEEX * grid_view_.mapsize(), SEEY * grid_view_.mapsize(), abs_sub.z() ) );
    }

    return get_vehicles( tripoint_bub_ms( 0, 0, min_z() ),
                         tripoint_bub_ms( SEEX * grid_view_.mapsize(), SEEY * grid_view_.mapsize(), max_z() ) );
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


vehicle *ccb::domains::maps::restore_vehicle_snapshot( map &map_self,
        std::unique_ptr<vehicle> replica,
        const tripoint_abs_ms &position, vehicle *previous )
{
    if( !replica || !map_self.inbounds( position ) ) {
        return nullptr;
    }
    const tripoint_bub_ms pos = map_self.get_bub( position );
    point_sm_ms offset;
    submap *const destination = map_self.unsafe_get_submap_at( pos, offset );
    if( !destination ) {
        return nullptr;
    }
    replica->sm_pos = project_to<coords::sm>( position );
    replica->pos = offset;
    ccb::domains::vehicles::topology::precalc_mounts( *( replica ),  0, replica->pivot_rotation[0],
            replica->pivot_anchor[0] );
    if( previous ) {
        map_self.destroy_vehicle( previous );
    }
    vehicle *const restored = replica.get();
    restored->refresh_active_item_cache();
    destination->ensure_nonuniform();
    destination->vehicles.push_back( std::move( replica ) );
    ccb::domains::maps::invalidate_max_populated_zlev( map_self,  pos.z() );
    ccb::internal::map_split::add_vehicle_to_list( map_self.get_cache( pos.z() ), restored );
    ccb::domains::maps::add_vehicle_to_cache( map_self,  restored );
    ccb::domains::maps::on_vehicle_moved( map_self,  pos.z() );
    ccb::domains::vehicles::sleep::wake_world_appliances_and_power( map_self.world() );
    return restored;
}


static void cache_vehicle_parts_impl( map &map_self, vehicle &veh,
                                      std::set<int> *occupied_levels_out )
{
    erase_cached_vehicle_ladders( map_self.cached_veh_ladders, &veh );
    veh.rebuild_world_tile_parts();
    const bool has_any_core_cell = veh.is_subtile() && std::any_of(
    veh.world_tile_cells.begin(), veh.world_tile_cells.end(), []( const auto & kv ) {
        return kv.second.tier == ccb::domains::vehicles::subtile::tile_occupancy_tier::core &&
               !kv.second.part_indices.empty();
    } );

    std::set<tripoint_bub_ms> cached_tiles;
    // Get parts
    for( const vpart_reference &vpr : veh.get_all_parts_with_fakes() ) {
        if( vpr.part().removed ) {
            continue;
        }
        const tripoint_bub_ms p = veh.bub_part_pos( map_self, vpr.part() );
        if( !map_self.inbounds_z( p.z() ) ) {
            continue;
        }
        if( occupied_levels_out != nullptr ) {
            occupied_levels_out->insert( p.z() );
        }
        if( has_any_core_cell ) {
            const auto *cell = veh.find_world_tile_cell( vpr.part().precalc[0] );
            if( cell != nullptr &&
                cell->tier != ccb::domains::vehicles::subtile::tile_occupancy_tier::core ) {
                if( map_self.inbounds( p ) ) {
                    map_self.set_transparency_cache_dirty( p );
                }
                continue;
            }
        }
        if( cached_tiles.insert( p ).second ) {
            level_cache &ch = map_self.get_cache( p.z() );
            int rep_idx = static_cast<int>( vpr.part_index() );
            if( veh.is_subtile() ) {
                const int disp_idx = veh.part_displayed_at_world_tile( vpr.part().precalc[0], true );
                if( disp_idx >= 0 ) {
                    rep_idx = disp_idx;
                }
            }
            ch.set_veh_cached_parts( p, veh, rep_idx );
            if( map_self.inbounds( p ) ) {
                ch.set_veh_exists_at( p, true );
                map_self.set_transparency_cache_dirty( p );
            }
        }
        const int part = veh.avail_part_with_feature( static_cast<int>( vpr.part_index() ),
                         VPFLAG_LADDER );
        if( part != -1 ) {
            const vehicle_part &ladder_part = veh.part( part );
            const int length = ladder_part.info().ladder_length();
            const tripoint_bub_ms ladder_top = veh.bub_part_pos( map_self, ladder_part );
            for( int dz = 0; dz <= length; ++dz ) {
                tripoint_bub_ms ladder_pos = ladder_top;
                ladder_pos.z() -= dz;
                if( map_self.inbounds_z( ladder_pos.z() ) ) {
                    map_self.cached_veh_ladders[ladder_pos] = std::make_pair( &veh, part );
                }
            }
        }
    }
}

void ccb::domains::maps::rebuild_vehicle_level_caches( map &map_self, const bool notify_moved )
{
    ccb::domains::maps::clear_vehicle_level_caches( map_self );

    std::set<int> occupied_levels;
    std::set<int> *const levels_out = notify_moved ? &occupied_levels : nullptr;
    for( int gridz = map_self.min_z(); gridz <= map_self.max_z(); gridz++ ) {
        // Cache all vehicles
        level_cache *ch = map_self.get_cache_lazy( gridz );

        if( ch ) {
            for( vehicle * const &elem : ch->vehicle_list ) {
                cache_vehicle_parts_impl( map_self, *elem, levels_out );
            }
        }
    }
    for( const int level : occupied_levels ) {
        ccb::domains::maps::on_vehicle_moved( map_self, level );
    }
}


void ccb::domains::maps::add_vehicle_to_cache( map &map_self,  vehicle *veh )
{
    if( veh == nullptr ) {
        debugmsg( "Tried to add null vehicle to cache" );
        return;
    }
    ccb::domains::maps::cache_vehicle_parts( map_self,  *veh );
    ccb::domains::maps::refresh_vehicle_in_shared_views( map_self,  *veh, veh->sm_pos, nullptr );
    ccb::domains::vehicles::sleep::wake_vehicle( map_self, *veh );
    ccb::domains::vehicles::sleep::wake_world_appliances_and_power( map_self.world() );
}


void ccb::domains::maps::cache_vehicle_parts( map &map_self,  vehicle &veh )
{
    std::set<int> occupied_levels;
    cache_vehicle_parts_impl( map_self, veh, &occupied_levels );
    for( const int level : occupied_levels ) {
        ccb::domains::maps::on_vehicle_moved( map_self, level );
    }
}


void ccb::domains::maps::clear_vehicle_point_from_cache( map &map_self,  vehicle *veh,
        const tripoint_bub_ms &pt )
{
    if( veh == nullptr ) {
        debugmsg( "Tried to add null vehicle to cache" );
        return;
    }

    level_cache *ch = map_self.get_cache_lazy( pt.z() );
    if( ch ) {
        if( map_self.inbounds( pt ) ) {
            ch->set_veh_exists_at( pt, false );
        }
        ch->clear_veh_from_veh_cached_parts( pt, veh );
    }
    erase_cached_vehicle_ladders( map_self.cached_veh_ladders, veh );
}


void ccb::domains::maps::clear_vehicle_level_caches( map &map_self )
{
    for( int gridz = map_self.min_z(); gridz <= map_self.max_z(); gridz++ ) {
        level_cache *ch = map_self.get_cache_lazy( gridz );
        if( ch ) {
            ch->clear_vehicle_cache();
        }
    }
    map_self.cached_veh_ladders.clear();
}


void ccb::domains::maps::remove_vehicle_from_cache( map &map_self,  vehicle *veh, int zmin,
        int zmax )
{
    erase_cached_vehicle_ladders( map_self.cached_veh_ladders, veh );
    bool had_zone = veh != nullptr && !veh->loot_zones.empty();
    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        level_cache *const ch = map_self.get_cache_lazy( gridz );
        if( ch != nullptr ) {
            ch->vehicle_list.erase( veh );
            ch->active_vehicle_list.erase( veh );
            ch->weather_gen_vehicles.erase( veh );
            had_zone = had_zone || ch->zone_vehicles.erase( veh ) != 0;
        }
        map_self.dirty_vehicle_list.erase( veh );
    }
    ccb::domains::vehicles::sleep::wake_world_appliances_and_power( map_self.world() );
    if( had_zone && map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
        map_self.world()->zones()->mark_vzones_dirty();
    }
}


void ccb::domains::maps::reset_vehicles_sm_pos( map &map_self )
{
    int const zmin = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    int const zmax = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    for( int z = zmin; z <= zmax; z++ ) {
        level_cache &ch = map_self.get_cache( z );
        for( int x = 0; x < map_self.getmapsize(); x++ ) {
            for( int y = 0; y < map_self.getmapsize(); y++ ) {
                tripoint_rel_sm const grid( x, y, z );
                submap *const sm = map_self.get_submap_at_grid( grid );
                if( sm != nullptr ) {
                    for( auto const &elem : sm->vehicles ) {
                        // This should be redundant.
                        elem->sm_pos = map_self.abs_sub.xy() + grid;
                        ccb::domains::maps::cache_vehicle_parts( map_self,  *elem );
                        ccb::internal::map_split::add_vehicle_to_list( ch, &*elem );
                    }
                }
            }
        }
    }
}


void ccb::domains::maps::clear_vehicle_list( map &map_self,  const int zlev )
{
    auto *ch = map_self.get_cache_lazy( zlev );
    if( ch ) {
        const bool had_zone = !ch->zone_vehicles.empty();
        ch->vehicle_list.clear();
        ch->active_vehicle_list.clear();
        ch->weather_gen_vehicles.clear();
        ch->zone_vehicles.clear();
        if( had_zone && map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
            map_self.world()->zones()->mark_vzones_dirty();
        }
    }
    ccb::domains::vehicles::sleep::wake_world_appliances_and_power( map_self.world() );
}


void ccb::domains::maps::update_vehicle_list( map &map_self,  const submap *const to,
        const int zlev )
{
    // Update vehicle data
    level_cache &ch = map_self.get_cache( zlev );
    for( const auto &elem : to->vehicles ) {
        ccb::internal::map_split::add_vehicle_to_list( ch, elem.get() );
    }
    if( !to->vehicles.empty() ) {
        ccb::domains::vehicles::sleep::wake_world_appliances_and_power( map_self.world() );
    }
}


void ccb::domains::maps::forget_vehicle_projection( map &map_self,  vehicle &veh )
{
    for( int z = map_self.min_z(); z <= map_self.max_z(); ++z ) {
        if( level_cache *cache = map_self.get_cache_lazy( z ); cache && cache->forget_vehicle( veh ) ) {
            ccb::domains::maps::on_vehicle_moved( map_self,  z );
        }
    }
    erase_cached_vehicle_ladders( map_self.cached_veh_ladders, &veh );
    map_self.dirty_vehicle_list.erase( &veh );
}


void ccb::domains::maps::refresh_vehicle_in_shared_views( map &map_self,  vehicle &veh,
        const tripoint_abs_sm &old_pos,
        const submap *old_storage )
{
    ccb::sim::WorldRuntime *const rt = map_self.world();
    if( rt == nullptr || rt->mp_hooks() == nullptr ||
        !rt->mp_hooks()->has_regions( *rt ) ) {
        return;
    }
    const auto submap_at = []( const map & view, const tripoint_abs_sm & pos ) -> const submap * {
        return view.has_loaded_submap( pos ) ?
        view.get_submap_at_grid( pos - view.abs_sub.xy() ) : nullptr;
    };
    const submap *new_storage = submap_at( map_self, veh.sm_pos );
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
    map *const primary = rt->primary_map();
    if( primary == nullptr ) {
        return;
    }
    rt->mp_hooks()->for_each_active_map( *rt, *primary, [&]( map & view ) {
        if( &view == ( &map_self ) ) {
            return;
        }
        const bool shared_before = old_storage && submap_at( view, old_pos ) == old_storage;
        const bool shared_after = new_storage && submap_at( view, veh.sm_pos ) == new_storage;
        if( shared_before || shared_after ) {
            const bool needs_cleanup = map_self.dirty_vehicle_list.count( &veh ) ||
                                       view.dirty_vehicle_list.count( &veh );
            ccb::domains::maps::forget_vehicle_projection( view,  veh );
            if( shared_after ) {
                ccb::internal::map_split::add_vehicle_to_list( view.get_cache( veh.sm_pos.z() ), &veh );
                ccb::domains::maps::cache_vehicle_parts( view,  veh );
                ccb::domains::maps::on_vehicle_moved( view,  veh.sm_pos.z() );
                ccb::domains::maps::invalidate_max_populated_zlev( view,  veh.sm_pos.z() );
                if( needs_cleanup ) {
                    view.dirty_vehicle_list.insert( &veh );
                }
            }
        }
    } );
}


std::unique_ptr<vehicle> ccb::domains::maps::detach_vehicle( map &map_self,  vehicle *veh )
{
    if( veh == nullptr ) {
        debugmsg( "map::detach_vehicle was passed nullptr" );
        return std::unique_ptr<vehicle>();
    }

    int z = veh->sm_pos.z();
    if( !map_self.inbounds_z( z ) ) {
        debugmsg( "detach_vehicle got a vehicle outside allowed z-level range!  name=%s, submap:%s",
                  veh->name, veh->sm_pos.to_string() );
        // Try to fix by moving the vehicle here
        z = veh->sm_pos.z() = map_self.abs_sub.z();
    }

    // Unboard all passengers before detaching
    for( const int idx : veh->boarded_parts() ) {
        const vpart_reference part( *veh, idx );
        Character *passenger = part.get_passenger();
        if( passenger ) {
            ccb::domains::maps::unboard_vehicle( map_self,  part, passenger );
        }
    }
    ccb::domains::vehicles::kinematics::invalidate_towing( *( veh ),  map_self, true );
    submap *const current_submap = map_self.get_submap_at_grid( veh->sm_pos - map_self.abs_sub.xy() );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to detach vehicle at %s but the submap is not loaded",
                  veh->sm_pos.to_string() );
        return std::unique_ptr<vehicle>();
    }

    level_cache &ch = map_self.get_cache( z );
    for( size_t i = 0; i < current_submap->vehicles.size(); i++ ) {
        if( current_submap->vehicles[i].get() == veh ) {
            for( const tripoint_abs_ms &pt : veh->get_points() ) {
                if( map_self.inbounds( pt ) ) {
                    ccb::domains::maps::memory_cache_dec_set_dirty( map_self,  map_self.get_bub( pt ), true );
                }
                if( Character *const u = map_self.world() != nullptr ? map_self.world()->primary_avatar() :
                                         nullptr ) {
                    ccb::domains::character::memorize_clear_decoration( *u, pt, "vp_" );
                }
            }
            ch.vehicle_list.erase( veh );
            ch.active_vehicle_list.erase( veh );
            ch.weather_gen_vehicles.erase( veh );
            const bool had_zone = ch.zone_vehicles.erase( veh ) != 0 || !veh->loot_zones.empty();
            std::unique_ptr<vehicle> result = std::move( current_submap->vehicles[i] );
            current_submap->vehicles.erase( current_submap->vehicles.begin() + i );
            ccb::domains::maps::refresh_vehicle_in_shared_views( map_self,  *veh, veh->sm_pos, current_submap );
            ccb::domains::vehicles::sleep::wake_world_appliances_and_power( map_self.world() );
            if( had_zone && map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
                map_self.world()->zones()->mark_vzones_dirty();
            }
            if( veh->tracking_on ) {
                overmapbuffer *const omb = ( veh->world() != nullptr && veh->world()->overmaps() != nullptr ) ?
                                           veh->world()->overmaps() :
                                           ( map_self.world() != nullptr ? map_self.world()->overmaps() : nullptr );
                if( omb != nullptr ) {
                    omb->remove_vehicle( veh );
                }
            }
            map_self.dirty_vehicle_list.erase( veh );
            ccb::domains::maps::rebuild_vehicle_level_caches( map_self );
            map_self.set_pathfinding_cache_dirty( z );
            return result;
        }
    }
    debugmsg( "detach_vehicle can't find it!  name=%s, submap:%s", veh->name,
              veh->sm_pos.to_string() );
    return std::unique_ptr<vehicle>();
}


void map::destroy_vehicle( vehicle *veh )
{
    ccb::domains::maps::detach_vehicle( *this,  veh );
}


void ccb::domains::maps::on_vehicle_moved( map &map_self,  const int smz )
{
    map_self.set_outside_cache_dirty( smz );
    map_self.set_transparency_cache_dirty( smz );
    map_self.set_floor_cache_dirty( smz );
    map_self.set_floor_cache_dirty( smz + 1 );
    map_self.set_pathfinding_cache_dirty( smz );
}


void ccb::domains::maps::on_vehicle_opening_changed( map &map_self,  vehicle &veh,
        const tripoint_abs_ms &part )
{
    if( veh.is_subtile() ) {
        veh.refresh_subtile_tile_cells();
    }
    if( veh.map_cache_revision < UINT64_MAX ) {
        ++veh.map_cache_revision;
    }
    std::set<int> dirty_z { veh.sm_pos.z(), part.z() };
    for( const tripoint_abs_ms &position : veh.get_points() ) {
        dirty_z.insert( position.z() );
        if( map_self.inbounds( position ) ) {
            ccb::domains::maps::memory_cache_dec_set_dirty( map_self, map_self.get_bub( position ), true );
        }
    }
    for( const int zlev : dirty_z ) {
        if( map_self.inbounds_z( zlev ) ) {
            map_self.set_transparency_cache_dirty( zlev );
            map_self.set_outside_cache_dirty( zlev );
            map_self.set_pathfinding_cache_dirty( zlev );
        }
    }
    map_self.set_seen_cache_dirty( map_self.get_bub( part ) );
    ccb::domains::maps::refresh_vehicle_in_shared_views( map_self,  veh, veh.sm_pos, nullptr );
}


// 3D vehicle functions

VehicleList map::get_vehicles( const tripoint_bub_ms &start, const tripoint_bub_ms &end )
{
    const int chunk_sx = std::max( 0, ( start.x() / SEEX ) - 1 );
    const int chunk_ex = std::min( grid_view_.mapsize() - 1, ( end.x() / SEEX ) + 1 );
    const int chunk_sy = std::max( 0, ( start.y() / SEEY ) - 1 );
    const int chunk_ey = std::min( grid_view_.mapsize() - 1, ( end.y() / SEEY ) + 1 );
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
    vehicle *const veh = ccb::domains::maps::veh_at_internal( *( const_cast<map *>( this ) ),  p,
                         part_num );
    if( !veh ) {
        return optional_vpart_position( std::nullopt );
    }
    return optional_vpart_position( vpart_position( *veh, part_num ) );
}


const vehicle *ccb::domains::maps::veh_at_internal( const map &map_self,  const tripoint_bub_ms &p,
        int &part_num )
{
    // This function is called A LOT. Move as much out of here as possible.
    const level_cache &ch = map_self.get_cache( p.z() );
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



vehicle *ccb::domains::maps::veh_at_internal( map &map_self,  const tripoint_bub_ms &p,
        int &part_num )
{
    return const_cast<vehicle *>( ccb::domains::maps::veh_at_internal( *( const_cast<const map *>( (
                                      &map_self ) ) ),  p, part_num ) );
}


void ccb::domains::maps::board_vehicle_part( map &map_self, vehicle &veh, const int part_idx,
        Character *p )
{
    if( p == nullptr ) {
        debugmsg( "map::board_vehicle_part: null player" );
        return;
    }
    if( part_idx < 0 || part_idx >= veh.part_count() ) {
        debugmsg( "map::board_vehicle_part: invalid part index %d", part_idx );
        return;
    }
    vehicle_part &part = veh.part( part_idx );
    if( !veh.can_stand_on_part( part_idx ) ) {
        debugmsg( "map::board_vehicle_part: part %d is not an available standing support", part_idx );
        return;
    }
    const tripoint_bub_ms part_pos = veh.bub_part_pos( map_self, part_idx );
    ccb::sim::WorldRuntime *const rt = ( p->world() != nullptr ) ? p->world() : map_self.world();
    if( part.has_flag( vp_flag::passenger_flag ) ) {
        Character *psg = veh.get_passenger( part_idx );
        if( psg == p && p->pos_abs() == veh.abs_part_pos( part_idx ) ) {
            p->body_state().in_vehicle = true;
            return;
        }
        if( psg != nullptr ) {
            debugmsg( "map::board_vehicle_part: %s failed to board passenger (%s) is already there",
                      p->get_name(), psg->get_name() );
            ccb::domains::maps::unboard_vehicle( map_self, vpart_reference( veh, part_idx ), psg );
        } else {
            part.remove_flag( vp_flag::passenger_flag );
            part.passenger_id = character_id();
        }
    }
    for( int idx = 0; idx < veh.part_count(); ++idx ) {
        if( idx == part_idx ) {
            continue;
        }
        vehicle_part &other = veh.part( idx );
        if( !other.removed && other.has_flag( vp_flag::passenger_flag ) &&
            other.passenger_id == p->getID() ) {
            other.remove_flag( vp_flag::passenger_flag );
            other.passenger_id = character_id();
        }
    }
    part.set_flag( vp_flag::passenger_flag );
    part.passenger_id = p->getID();
    ccb::domains::vehicles::kinematics::invalidate_mass( veh );

    p->body_state().in_vehicle = true;
    p->setpos( map_self, part_pos );
    if( rt != nullptr && rt->primary_avatar() == p ) {
        ccb::domains::game::update_map( *rt, *p );
    }
}

void map::board_vehicle_part( vehicle &veh, const int part_idx, Character *pl )
{
    ccb::domains::maps::board_vehicle_part( *this, veh, part_idx, pl );
}

void ccb::domains::maps::board_vehicle( map &map_self,  const tripoint_bub_ms &pos, Character *p )
{
    if( p == nullptr ) {
        debugmsg( "map::board_vehicle: null player" );
        return;
    }

    const optional_vpart_position ovp = map_self.veh_at( pos );
    if( ovp && ovp->vehicle().is_subtile() ) {
        vehicle &veh = ovp->vehicle();
        const int existing = veh.find_passenger_part( *p );
        if( existing >= 0 && veh.bub_part_pos( map_self, existing ) == pos ) {
            ccb::domains::maps::board_vehicle_part( map_self, veh, existing, p );
            return;
        }
        int best_idx = -1;
        int best_score = -1;
        for( const int idx : veh.parts_at_world_tile( veh.part( ovp->part_index() ).precalc[0] ) ) {
            const vehicle_part &cand = veh.part( idx );
            if( !veh.can_stand_on_part( idx ) ) {
                continue;
            }
            const int score = ( cand.info().has_flag( VPFLAG_BOARDABLE ) ? 1 : 0 ) +
                              ( cand.has_flag( vp_flag::passenger_flag ) ? 0 : 2 );
            if( score > best_score ) {
                best_idx = idx;
                best_score = score;
            }
        }
        if( best_idx >= 0 ) {
            ccb::domains::maps::board_vehicle_part( map_self, veh, best_idx, p );
            return;
        }
    }

    const std::optional<vpart_reference> vp = ovp.part_with_feature( VPFLAG_BOARDABLE, true );
    ccb::sim::WorldRuntime *const rt = ( p->world() != nullptr ) ? p->world() : map_self.world();
    if( !vp ) {
        if( rt != nullptr && rt->primary_avatar() == p &&
            p->body_state().grab_point.x() == 0 && p->body_state().grab_point.y() == 0 ) {
            debugmsg( "map::board_vehicle: vehicle with unbroken and BOARDABLE part not found" );
        }
        return;
    }
    ccb::domains::maps::board_vehicle_part( map_self, vp->vehicle(), vp->part_index(), p );
}


void ccb::domains::maps::unboard_vehicle( map &/*map_self*/, const vpart_reference &vp,
        Character *passenger, bool dead_passenger )
{
    // Mark the part as un-occupied regardless of whether there's a live passenger here.
    vp.part().remove_flag( vp_flag::passenger_flag );
    vp.part().passenger_id = character_id();
    ccb::domains::vehicles::kinematics::invalidate_mass( vp.vehicle() );

    if( !passenger ) {
        if( !dead_passenger ) {
            debugmsg( "map::unboard_vehicle: passenger not found" );
        }
        return;
    }
    passenger->body_state().in_vehicle = false;
    if( passenger->body_state().controlling_vehicle ) {
        // If the driver left, stop autodriving.
        ccb::domains::vehicles::autopilot::stop_autodriving( vp.vehicle(),  false );
        // Only make vehicle go out of control if the driver is the one unboarding.
        vp.vehicle().skidding = true;
    }
    passenger->body_state().controlling_vehicle = false;
}


void ccb::domains::maps::unboard_vehicle( map &map_self,  const tripoint_bub_ms &p,
        bool dead_passenger )
{
    const optional_vpart_position ovp = map_self.veh_at( p );
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    Character *occupant = creatures != nullptr ? creatures->creature_at<Character>( p ) : nullptr;
    if( ovp && occupant != nullptr ) {
        const int psg_part = ovp->vehicle().find_passenger_part( *occupant );
        if( psg_part >= 0 ) {
            ccb::domains::maps::unboard_vehicle( map_self, vpart_reference( ovp->vehicle(), psg_part ),
                                                 occupant, dead_passenger );
            return;
        }
    }
    const std::optional<vpart_reference> vp = ovp.part_with_feature( VPFLAG_BOARDABLE, false );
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
    ccb::domains::maps::unboard_vehicle( map_self,  *vp, passenger, dead_passenger );
}


void ccb::domains::maps::level_vehicle( map &map_self,  vehicle &veh )
{
    int cnt = 0;
    while( !ccb::domains::vehicles::topology::level_vehicle( veh,  map_self ) &&
           cnt < ( 2 * OVERMAP_DEPTH ) ) {
        cnt++;
    }
}


bool ccb::domains::maps::displace_water( map &map_self,  const tripoint_bub_ms &p )
{
    // Check for shallow water
    if( map_self.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ) {
        int dis_places = 0;
        int sel_place = 0;
        for( int pass = 0; pass < 2; pass++ ) {
            // we do 2 passes.
            // first, count how many non-water places around
            // then choose one within count and fill it with water on second pass
            if( pass != 0 ) {
                sel_place = ccb::sim::random::range( map_self.world(),  0, dis_places - 1 );
                dis_places = 0;
            }
            for( const tripoint_bub_ms &temp : map_self.points_in_radius( p, 1 ) ) {
                if( temp != p
                    || ccb::domains::maps::impassable_ter_furn( map_self,  temp )
                    || map_self.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, temp ) ) {
                    continue;
                }
                if( map_self.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ||
                    map_self.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
                    continue;
                }
                if( pass != 0 && dis_places == sel_place ) {
                    map_self.ter_set( temp, ter_t_water_sh );
                    map_self.ter_set( temp, ter_t_dirt );
                    return true;
                }

                dis_places++;
            }
        }
    }
    return false;
}
