#include "map_internal.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/vehicles/vehicle.h"

static const furn_str_id furn_f_rope_up( "f_rope_up" );


int ccb::domains::maps::move_cost_internal( const map &/*map_self*/, const furn_t &furniture,
        const ter_t &terrain, const field &field,
        const vehicle *veh,
        const int vpart )
{
    if( terrain.movecost == 0 || ( furniture.id && furniture.movecost < 0 ) ||
        field.total_move_cost() < 0 ) {
        return 0;
    }

    if( veh != nullptr ) {
        const vpart_position vp( const_cast<vehicle &>( *veh ), vpart );
        return vp.get_movecost();
    }
    int movecost = std::max( terrain.movecost + field.total_move_cost(), 0 );

    if( furniture.id ) {
        if( furniture.has_flag( "BRIDGE" ) ) {
            movecost = 2 + std::max( furniture.movecost, 0 );
        } else {
            movecost += std::max( furniture.movecost, 0 );
        }
    }

    return movecost;
}


bool ccb::domains::maps::is_wall_adjacent( const map &map_self,  const tripoint_bub_ms &center )
{
    for( const tripoint_bub_ms &p : map_self.points_in_radius( center, 1 ) ) {
        if( p != center && map_self.impassable( p ) ) {
            return true;
        }
    }
    return false;
}


bool ccb::domains::maps::is_open_air( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        return false;
    }
    return current_submap->is_open_air( l );
}


// Move cost: 3D

int map::move_cost( const tripoint_bub_ms &p, const vehicle *ignored_vehicle,
                    const bool ignore_fields ) const
{
    // To save all of the bound checks and submaps fetching, we extract it
    // here instead of using furn(), field_at() and ter().
    if( !inbounds( p ) ) {
        return 0;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        return 0;
    }

    static const field nofield;

    const furn_t &furniture = current_submap->get_furn( l ).obj();
    const ter_t &terrain = current_submap->get_ter( l ).obj();
    const field &field = current_submap->get_field( l );
    const optional_vpart_position vp = veh_at( p );
    vehicle *const veh = ( !vp || &vp->vehicle() == ignored_vehicle ) ? nullptr : &vp->vehicle();
    const int part = veh ? vp->part_index() : -1;

    return ccb::domains::maps::move_cost_internal( *this,  furniture, terrain,
            ( !ignore_fields ? field : nofield ), veh, part );
}


bool map::impassable( const tripoint_bub_ms &p ) const
{
    return !passable( p );
}


bool map::passable( const tripoint_bub_ms &p ) const
{
    return move_cost( p ) != 0;
}


bool map::passable_through( const tripoint_bub_ms &p ) const
{
    return passable( p ) && ( ccb::domains::maps::has_floor( *this,  p ) ||
                              ccb::domains::maps::has_floor_or_support( *this,  p ) );
}


bool ccb::domains::maps::passable_skip_fields( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.move_cost( p, static_cast<const vehicle *>( nullptr ), true ) != 0;
}


int ccb::domains::maps::move_cost_ter_furn( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried process terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return 0;
    }

    const int tercost = current_submap->get_ter( l ).obj().movecost;
    if( tercost == 0 ) {
        return 0;
    }

    const int furncost = current_submap->get_furn( l ).obj().movecost;
    if( furncost < 0 ) {
        return 0;
    }

    const int cost = tercost + furncost;
    return cost > 0 ? cost : 0;
}


bool ccb::domains::maps::impassable_ter_furn( const map &map_self,  const tripoint_bub_ms &p )
{
    return !map_self.passable_ter_furn( p );
}


bool map::passable_ter_furn( const tripoint_bub_ms &p ) const
{
    return ccb::domains::maps::move_cost_ter_furn( *this,  p ) != 0;
}


int ccb::domains::maps::combined_movecost( const map &map_self,  const tripoint_bub_ms &from,
        const tripoint_bub_ms &to,
        const vehicle *ignored_vehicle,
        const int modifier, const bool flying, const bool via_ramp, const bool ignore_fields )
{
    static constexpr std::array<int, 4> mults = { 0, 50, 71, 100 };
    const int cost1 = map_self.move_cost( from, ignored_vehicle, ignore_fields );
    const int cost2 = map_self.move_cost( to, ignored_vehicle, ignore_fields );
    // Multiply cost depending on the number of differing axes
    // 0 if all axes are equal, 100% if only 1 differs, 141% for 2, 200% for 3
    size_t match = trigdist ? ( from.x() != to.x() ) + ( from.y() != to.y() ) +
                   ( from.z() != to.z() ) : 1;
    if( flying || from.z() == to.z() ) {
        return ( cost1 + cost2 + modifier ) * mults[match] / 2;
    }

    // Inter-z-level movement by foot (not flying)
    if( !ccb::domains::maps::valid_move( map_self,  from, to, false, false, via_ramp ) ) {
        return 0;
    }

    // TODO: Penalize for using stairs
    return ( cost1 + cost2 + modifier ) * mults[match] / 2;
}


bool ccb::domains::maps::valid_move( const map &map_self,  const tripoint_bub_ms &from,
                                     const tripoint_bub_ms &to,
                                     const bool bash, const bool flying, const bool via_ramp )
{
    // Used to account for the fact that older versions of GCC can trip on the if statement here.
    cata_assert( to.z() > std::numeric_limits<int>::min() );
    // Note: no need to check inbounds here, because maptile_at will do that
    // If oob tile is supplied, the maptile_at will be an unpassable "null" tile
    if( std::abs( from.x() - to.x() ) > 1 || std::abs( from.y() - to.y() ) > 1 ||
        std::abs( from.z() - to.z() ) > 1 ) {
        return false;
    }

    if( north_america::elevation_active( map_self.world() ) && map_self.inbounds( to ) &&
        !north_america::within_altitude_limits( north_america::altitude_at( map_self, to ) ) ) {
        return false;
    }

    if( from.z() == to.z() ) {
        // But here we need to, to prevent bashing critters
        return map_self.passable( to ) || ( bash && map_self.inbounds( to ) );
    } else if( !map_self.supports_zlevels() ) {
        return false;
    }

    if( !bash && !flying && from.xy() == to.xy() ) {
        if( const optional_vpart_position source = map_self.veh_at( from ) ) {
            const auto dest = ccb::domains::vehicles::topology::deck_transition( source->vehicle(),  map_self,
                              from, to.z() - from.z() );
            if( dest && *dest == to ) {
                return true;
            }
        }
    }

    const bool going_up = from.z() < to.z();

    const tripoint_bub_ms &up_p = going_up ? to : from;
    const tripoint_bub_ms &down_p = going_up ? from : to;

    const const_maptile up = map_self.maptile_at( up_p );
    const ter_t &up_ter = up.get_ter_t();
    if( up_ter.id.is_null() ) {
        return false;
    }
    // Checking for ledge is a workaround for the case when mapgen doesn't
    // actually make a valid ledge drop location with zlevels on, this forces
    // at least one zlevel drop and if down_ter is impassable it's probably
    // inside a wall, we could workaround that further but it's unnecessary.
    const bool up_is_ledge = ccb::domains::maps::is_open_air( map_self,  up_p );

    if( up_ter.movecost == 0 ) {
        // Unpassable tile
        return false;
    }

    const const_maptile down = map_self.maptile_at( down_p );
    const ter_t &down_ter = down.get_ter_t();
    if( down_ter.id.is_null() ) {
        return false;
    }

    if( !up_is_ledge && down_ter.movecost == 0 ) {
        // Unpassable tile
        return false;
    }

    if( ccb::domains::maps::has_floor( map_self,  up_p ) &&
        !up_ter.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) &&
        !up_is_ledge && !via_ramp ) {
        // Can't move from up to down
        if( std::abs( from.x() - to.x() ) == 1 || std::abs( from.y() - to.y() ) == 1 ) {
            // Break the move into two - vertical then horizontal
            tripoint_bub_ms midpoint( down_p.xy(), up_p.z() );
            return ccb::domains::maps::valid_move( map_self,  down_p, midpoint, bash, flying, via_ramp ) &&
                   ccb::domains::maps::valid_move( map_self,  midpoint, up_p, bash, flying, via_ramp );
        }
        return false;
    }

    if( !flying && !down_ter.has_flag( ter_furn_flag::TFLAG_GOES_UP ) &&
        !down_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
        !down_ter.has_flag( ter_furn_flag::TFLAG_RAMP ) &&
        !up_is_ledge && !via_ramp ) {
        // Can't safely reach the lower tile
        return false;
    }

    if( bash ) {
        return true;
    }

    int part_up;
    const vehicle *veh_up = ccb::domains::maps::veh_at_internal( map_self,  up_p, part_up );
    if( veh_up != nullptr ) {
        // TODO: Hatches below the vehicle, passable frames
        return false;
    }

    int part_down;
    const vehicle *veh_down = ccb::domains::maps::veh_at_internal( map_self,  down_p, part_down );
    if( veh_down != nullptr && veh_down->roof_at_part( part_down ) >= 0 ) {
        // TODO: OPEN (and only open) hatches from above
        return false;
    }

    // Currently only furniture can block movement if everything else is OK
    // TODO: Vehicles with boards in the given spot
    return up.get_furn_t().movecost >= 0;
}


// End of move cost

double map::ranged_target_size( const tripoint_bub_ms &p ) const
{
    if( impassable( p ) ) {
        return 1.0;
    }

    if( !ccb::domains::maps::has_floor( *this,  p ) ) {
        return 0.0;
    }

    // 0.1 strikes the floor. All other cases are handled by cover.
    return 0.1;
}


int ccb::domains::maps::climb_difficulty( const map &map_self,  const tripoint_bub_ms &p )
{
    if( p.z() > map_self.max_z() || p.z() < map_self.min_z() ) {
        debugmsg( "climb_difficulty on out of bounds point: %d, %d, %d", p.x(), p.y(), p.z() );
        return INT_MAX;
    }

    int best_difficulty = INT_MAX;
    int blocks_movement = 0;
    if( map_self.has_flag( ter_furn_flag::TFLAG_LADDER, p ) ) {
        // Really easy, but you have to stand on the tile
        return 1;
    } else if( map_self.has_flag( ter_furn_flag::TFLAG_RAMP, p ) ||
               map_self.has_flag( ter_furn_flag::TFLAG_RAMP_UP, p ) ||
               map_self.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, p ) ) {
        // We're on something stair-like, so halfway there already
        best_difficulty = 7;
    }

    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, 1 ) ) {
        if( ccb::domains::maps::impassable_ter_furn( map_self,  pt ) ) {
            // TODO: Non-hardcoded climbability
            best_difficulty = std::min( best_difficulty, 10 );
            blocks_movement++;
        } else if( map_self.veh_at( pt ) ) {
            // Vehicle tiles are quite good for climbing
            // TODO: Penalize spiked parts?
            best_difficulty = std::min( best_difficulty, 7 );
        }

        if( best_difficulty > 5 && map_self.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, pt ) ) {
            best_difficulty = 5;
        }
    }

    // TODO: Make this more sensible - check opposite sides, not just movement blocker count
    return std::max( 0, best_difficulty - blocks_movement );
}


std::optional<vpart_reference> map::vehicle_ladder_at( const tripoint_bub_ms &pt ) const
{
    if( const std::optional<vpart_reference> ladder =
            veh_at( pt ).avail_part_with_feature( VPFLAG_LADDER ) ) {
        return ladder;
    }

    const auto cached = cached_veh_ladders.find( pt );
    if( cached == cached_veh_ladders.end() ) {
        return std::nullopt;
    }

    vehicle *veh = cached->second.first;
    const int veh_part = cached->second.second;
    if( veh == nullptr || veh_part < 0 || veh_part >= veh->part_count() ) {
        return std::nullopt;
    }

    const int available_ladder_part = veh->avail_part_with_feature( veh_part, VPFLAG_LADDER );
    if( available_ladder_part < 0 ) {
        return std::nullopt;
    }

    vehicle_part &part = veh->part( available_ladder_part );
    const tripoint_bub_ms ladder_top = veh->bub_part_pos( *this, part );
    const int z_delta = ladder_top.z() - pt.z();
    if( ladder_top.xy() != pt.xy() || z_delta < 0 || z_delta > part.info().ladder_length() ) {
        return std::nullopt;
    }

    for( int z = ladder_top.z() - 1; z > pt.z(); --z ) {
        const tripoint_bub_ms midpoint( pt.xy(), z );
        if( !ccb::domains::maps::is_open_air( *this,  midpoint ) || veh_at( midpoint ) ) {
            return std::nullopt;
        }
    }

    return vpart_reference( *veh, available_ladder_part );
}


std::optional<tripoint_bub_ms> ccb::domains::maps::vehicle_ladder_destination( const map &map_self,
        const tripoint_bub_ms &from,
        const int movez )
{
    const std::optional<vpart_reference> ladder = map_self.vehicle_ladder_at( from );
    if( !ladder || movez == 0 ) {
        return std::nullopt;
    }

    const tripoint_bub_ms ladder_top = ladder->pos_bub( map_self );
    const int length = ladder->info().ladder_length();
    const int current_offset = ladder_top.z() - from.z();
    if( current_offset < 0 || current_offset > length ) {
        return std::nullopt;
    }

    if( movez > 0 ) {
        if( current_offset == 0 ) {
            return std::nullopt;
        }
        for( int z = from.z() + 1; z < ladder_top.z(); ++z ) {
            const tripoint_bub_ms midpoint( from.xy(), z );
            if( !ccb::domains::maps::is_open_air( map_self,  midpoint ) && !map_self.veh_at( midpoint ) ) {
                return std::nullopt;
            }
        }
        return ladder_top;
    }

    const int max_descent = length - current_offset;
    if( max_descent <= 0 ) {
        return std::nullopt;
    }
    if( current_offset > 0 &&
        ( !ccb::domains::maps::is_open_air( map_self,  from ) || map_self.veh_at( from ) ) ) {
        return std::nullopt;
    }

    tripoint_bub_ms dest = from;
    for( int dist = 1; dist <= max_descent; ++dist ) {
        const tripoint_bub_ms candidate( from.xy(), from.z() - dist );
        if( ccb::domains::maps::is_open_air( map_self,  candidate ) && !map_self.veh_at( candidate ) ) {
            dest = candidate;
            continue;
        }
        if( map_self.passable( candidate ) ) {
            return candidate;
        }
        return std::nullopt;
    }

    return dest;
}


std::optional<furn_id> ccb::domains::maps::vehicle_ladder_furniture_at( const map &map_self,
        const tripoint_bub_ms &pt )
{
    // The same occupancy bits used by veh_at are authoritative negatives.
    // With no projected ladders anywhere, an empty in-bounds vehicle square
    // cannot produce ladder furniture. Avoid the submap/furniture lookup here;
    // occupied squares, projected ladders and unknown bounds keep the full path.
    if( map_self.cached_veh_ladders.empty() && map_self.inbounds( pt ) ) {
        const level_cache &cache = map_self.get_cache( pt.z() );
        if( !cache.get_veh_in_active_range() || !cache.get_veh_exists_at( pt ) ) {
            return std::nullopt;
        }
    }

    if( map_self.has_furn( pt ) ) {
        return std::nullopt;
    }

    const std::optional<vpart_reference> ladder = map_self.vehicle_ladder_at( pt );
    if( !ladder || ladder->pos_bub( map_self ) == pt ) {
        return std::nullopt;
    }

    const furn_str_id visual_furn( ladder->info().looks_like );
    if( visual_furn.is_valid() && !visual_furn.is_null() ) {
        return visual_furn.id();
    }

    return furn_f_rope_up.id();
}


bool ccb::domains::maps::has_vehicle_ladder_at( const map &map_self,  const tripoint_bub_ms &pt )
{
    return map_self.vehicle_ladder_at( pt ).has_value();
}
