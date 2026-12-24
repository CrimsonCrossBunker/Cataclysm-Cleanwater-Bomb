#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <array>
#include <cmath>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/explosion.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

using namespace ccb::internal::vehicle_split;

static const std::string flag_FLAT_TIRE( "FLAT_TIRE" );

point_rel_ms ccb::domains::vehicles::topology::coord_translate( const vehicle &veh_self,
        const point_rel_ms &p )
{
    tripoint_rel_ms q;
    ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.pivot_rotation[0],
            point_rel_ms( veh_self.pivot_anchor[0] ), p, q );
    return q.xy();
}

void ccb::domains::vehicles::topology::coord_translate( const vehicle &veh_self,
        const units::angle &dir, const point_rel_ms &pivot,
        const point_rel_ms &p,
        tripoint_rel_ms &q )
{
    if( !veh_self.is_subtile() ) {
        ccb::domains::vehicles::topology::coord_translate( veh_self, tileray( dir ), pivot, p, q );
        return;
    }
    const point_rel_ms rotated = ccb::domains::vehicles::subtile::rotate_mount_to_tile(
                                     veh_self.grid_scale, dir, pivot, p );
    q.x() = rotated.x();
    q.y() = rotated.y();
}

void ccb::domains::vehicles::topology::coord_translate( const vehicle &veh_self,  tileray tdir,
        const point_rel_ms &pivot, const point_rel_ms &p,
        tripoint_rel_ms &q )
{
    if( !veh_self.is_subtile() ) {
        tdir.clear_advance();
        tdir.advance( p.x() - pivot.x() );
        q.x() = tdir.dx() + tdir.ortho_dx( p.y() - pivot.y() );
        q.y() = tdir.dy() + tdir.ortho_dy( p.y() - pivot.y() );
        return;
    }
    ccb::domains::vehicles::topology::coord_translate( veh_self, tdir.dir(), pivot, p, q );
}

tripoint_bub_ms ccb::domains::vehicles::topology::mount_to_tripoint( const vehicle &veh_self,
        map *here, const point_rel_ms &mount )
{
    return ccb::domains::vehicles::topology::mount_to_tripoint( veh_self,  here, mount,
            point_rel_ms::zero );
}

tripoint_abs_ms ccb::domains::vehicles::topology::mount_to_tripoint_abs( const vehicle &veh_self,
        const point_rel_ms &mount )
{
    return ccb::domains::vehicles::topology::mount_to_tripoint_abs( veh_self,  mount,
            point_rel_ms::zero );
}

tripoint_bub_ms ccb::domains::vehicles::topology::mount_to_tripoint( const vehicle &veh_self,
        map *here, const point_rel_ms &mount,
        const point_rel_ms &offset )
{
    tripoint_rel_ms mnt_translated;
    ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.pivot_rotation[0],
            veh_self.pivot_anchor[0], mount + offset, mnt_translated );
    return veh_self.pos_bub( *here ) + mnt_translated;
}

tripoint_abs_ms ccb::domains::vehicles::topology::mount_to_tripoint_abs( const vehicle &veh_self,
        const point_rel_ms &mount,
        const point_rel_ms &offset )
{
    tripoint_rel_ms mnt_translated;
    ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.pivot_rotation[0],
            veh_self.pivot_anchor[0], mount + offset, mnt_translated );
    return veh_self.pos_abs() + mnt_translated;
}

void ccb::domains::vehicles::topology::precalc_mounts( vehicle &veh_self,  int idir,
        const units::angle &dir,
        const point_rel_ms &pivot )
{
    if( idir < 0 || idir > 1 ) {
        idir = 0;
    }
    struct cached_precalc_entry {
        tripoint_rel_ms precalc;
        rl_vec2d world_offset;
    };
    std::unordered_map<tripoint_rel_ms, cached_precalc_entry> mount_to_precalc;
    const bool is_subtile = veh_self.is_subtile();
    tileray tdir( dir );
    for( vehicle_part &p : veh_self.parts ) {
        if( p.removed ) {
            continue;
        }
        const auto q = mount_to_precalc.find( p.mount_pos3() );
        if( q == mount_to_precalc.end() ) {
            if( !is_subtile ) {
                tdir.clear_advance();
                tdir.advance( p.mount.x() - pivot.x() );
                const int precalc_x = tdir.dx() + tdir.ortho_dx( p.mount.y() - pivot.y() );
                const int precalc_y = tdir.dy() + tdir.ortho_dy( p.mount.y() - pivot.y() );
                p.precalc[idir].x() = precalc_x;
                p.precalc[idir].y() = precalc_y;
                p.world_offset[idir] = rl_vec2d( static_cast<float>( precalc_x ),
                                                 static_cast<float>( precalc_y ) );
            } else {
                const point_rel_ms rotated = ccb::domains::vehicles::subtile::rotate_mount_to_tile(
                                                 veh_self.grid_scale, dir, pivot, p.mount );
                p.precalc[idir].x() = rotated.x();
                p.precalc[idir].y() = rotated.y();
                p.world_offset[idir] = ccb::domains::vehicles::subtile::coord_translate_exact(
                                           veh_self, dir, pivot, p.mount );
            }
            mount_to_precalc.emplace( p.mount_pos3(),
                                      cached_precalc_entry{ p.precalc[idir], p.world_offset[idir] } );
        } else {
            p.precalc[idir] = q->second.precalc;
            p.world_offset[idir] = q->second.world_offset;
        }
    }
    veh_self.pivot_anchor[idir] = pivot;
    veh_self.pivot_rotation[idir] = dir;
    if( idir == 0 ) {
        veh_self.rebuild_world_tile_parts();
    }
}

tripoint_abs_ms vehicle::pos_abs() const
{
    return coords::project_to<coords::ms>( sm_pos ) + rebase_rel( pos );
}

tripoint_abs_omt vehicle::pos_abs_omt() const
{
    return project_to<coords::omt>( pos_abs() );
}

tripoint_bub_ms vehicle::pos_bub( const map &here ) const
{
    return here.get_bub( pos_abs() );
}

tripoint_bub_ms vehicle::bub_part_pos( const map &here, const int index ) const
{
    return bub_part_pos( here, parts[index] );
}

tripoint_bub_ms vehicle::bub_part_pos( const map &here, const vehicle_part &pt ) const
{
    return pos_bub( here ) + pt.precalc[0];
}

tripoint_abs_ms vehicle::abs_part_pos( const int index ) const
{
    return abs_part_pos( parts[index] );
}

tripoint_abs_ms vehicle::abs_part_pos( const vehicle_part &pt ) const
{
    return pos_abs() + pt.precalc[0];
}

void vehicle::set_submap_moved( map *here, const tripoint_bub_sm &p )
{
    const point_abs_ms old_msp = pos_abs().xy();
    sm_pos = here->get_abs_sub().xy() + rebase_rel( p );
    if( !tracking_on ) {
        return;
    }
    overmapbuffer *const omb = ( world() != nullptr && world()->overmaps() != nullptr ) ?
                               world()->overmaps() :
                               ( here != nullptr && here->world() != nullptr ? here->world()->overmaps() : nullptr );
    if( omb != nullptr ) {
        omb->move_vehicle( this, old_msp );
    }
}

point_rel_ms ccb::domains::vehicles::kinematics::pivot_displacement( const vehicle &veh_self )
{
    // precalc_mounts always produces a result that puts the pivot point at (0,0).
    // If the pivot point changes, this artificially moves the vehicle, as the position
    // of the old pivot point will appear to move from (posx+0, posy+0) to some other point
    // (posx+dx,posy+dy) even if there is no change in vehicle position or rotation.
    // This method finds that movement so it can be canceled out when actually moving
    // the vehicle.

    // rotate the old pivot point around the new pivot point with the old rotation angle
    tripoint_rel_ms dp;
    ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.pivot_rotation[0],
            veh_self.pivot_anchor[1], veh_self.pivot_anchor[0], dp );
    return dp.xy();
}

vpart_edge_info ccb::domains::vehicles::topology::get_edge_info( const vehicle &veh_self,
        const tripoint_rel_ms &mount )
{
    const auto neighbor = [&]( const point & offset ) {
        const auto found = veh_self.parts_at_relative( mount + offset, true );
        return found.empty() ? -1 : found.front();
    };
    const int forward = neighbor( point::east );
    const int back = neighbor( point::west );
    const int left = neighbor( point::north );
    const int right = neighbor( point::south );
    return vpart_edge_info( forward, back, left, right,
                            left >= 0 && veh_self.parts[left].info().has_flag( "PROTRUSION" ),
                            right >= 0 && veh_self.parts[right].info().has_flag( "PROTRUSION" ) );
}

const point_rel_ms &ccb::domains::vehicles::kinematics::pivot_point( const vehicle &veh_self,
        map &here )
{
    if( veh_self.pivot_dirty ) {
        ccb::domains::vehicles::kinematics::refresh_pivot( veh_self,  here );
    }

    return veh_self.pivot_cache;
}

void ccb::domains::vehicles::kinematics::refresh_pivot( const vehicle &veh_self,  map &here )
{
    // Const method, but messes with mutable fields
    veh_self.pivot_dirty = false;

    if( veh_self.wheelcache.empty() ||
        !ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) ) {
        // No usable wheels, use CoM (dragging)
        veh_self.pivot_cache = ccb::domains::vehicles::kinematics::local_center_of_mass( veh_self,  here );
        return;
    }

    // The model here is:
    //
    //  We are trying to rotate around some point (xc,yc)
    //  This produces a friction force / moment from each wheel resisting the
    //  rotation. We want to find the point that minimizes that resistance.
    //
    //  For a given wheel w at (xw,yw), find:
    //   weight(w): a scaling factor for the friction force based on wheel
    //              size, brokenness, steerability/orientation
    //   center_dist: the distance from (xw,yw) to (xc,yc)
    //   centerline_angle: the angle between the X axis and a line through
    //                     (xw,yw) and (xc,yc)
    //
    //  Decompose the force into two components, assuming that the wheel is
    //  aligned along the X axis and we want to apply different weightings to
    //  the in-line vs perpendicular parts of the force:
    //
    //   Resistance force in line with the wheel (X axis)
    //    Fi = weightI(w) * center_dist * sin(centerline_angle)
    //   Resistance force perpendicular to the wheel (Y axis):
    //    Fp = weightP(w) * center_dist * cos(centerline_angle);
    //
    //  Then find the moment that these two forces would apply around (xc,yc)
    //    moment(w) = center_dist * cos(centerline_angle) * Fi +
    //                center_dist * sin(centerline_angle) * Fp
    //
    //  Note that:
    //    cos(centerline_angle) = (xw-xc) / center_dist
    //    sin(centerline_angle) = (yw-yc) / center_dist
    // -> moment(w) = weightP(w)*(xw-xc)^2 + weightI(w)*(yw-yc)^2
    //              = weightP(w)*xc^2 - 2*weightP(w)*xc*xw + weightP(w)*xw^2 +
    //                weightI(w)*yc^2 - 2*weightI(w)*yc*yw + weightI(w)*yw^2
    //
    //  which happily means that the X and Y axes can be handled independently.
    //  We want to minimize sum(moment(w)) due to wheels w=0,1,..., which
    //  occurs when:
    //
    //    sum( 2*xc*weightP(w) - 2*weightP(w)*xw ) = 0
    //     -> xc = (weightP(0)*x0 + weightP(1)*x1 + ...) /
    //             (weightP(0) + weightP(1) + ...)
    //    sum( 2*yc*weightI(w) - 2*weightI(w)*yw ) = 0
    //     -> yc = (weightI(0)*y0 + weightI(1)*y1 + ...) /
    //             (weightI(0) + weightI(1) + ...)
    //
    // so it turns into a fairly simple weighted average of the wheel positions.

    float xc_numerator = 0.0f;
    float xc_denominator = 0.0f;
    float yc_numerator = 0.0f;
    float yc_denominator = 0.0f;

    for( int p : veh_self.wheelcache ) {
        const vehicle_part &wheel = veh_self.parts[p];

        // TODO: load on tire?
        const int contact_area = wheel.contact_area();
        float weight_i;  // weighting for the in-line part
        float weight_p;  // weighting for the perpendicular part
        if( wheel.is_broken() || wheel.has_fault_flag( flag_FLAT_TIRE ) ) {
            // broken wheels don't roll on either axis
            weight_i = contact_area * 2.0;
            weight_p = contact_area * 2.0;
        } else if( veh_self.part_with_feature( wheel.mount_pos3(), "STEERABLE", true ) != -1 ) {
            // Unbroken steerable wheels can handle motion on both axes
            // (but roll a little more easily inline)
            weight_i = contact_area * 0.1;
            weight_p = contact_area * 0.2;
        } else {
            // Regular wheels resist perpendicular motion
            weight_i = contact_area * 0.1;
            weight_p = contact_area;
        }

        xc_numerator += weight_p * wheel.mount.x();
        yc_numerator += weight_i * wheel.mount.y();
        xc_denominator += weight_p;
        yc_denominator += weight_i;
    }

    if( xc_denominator < 0.1 || yc_denominator < 0.1 ) {
        debugmsg( "vehicle::refresh_pivot had a bad weight: xc=%.3f/%.3f yc=%.3f/%.3f",
                  xc_numerator, xc_denominator, yc_numerator, yc_denominator );
        veh_self.pivot_cache = ccb::domains::vehicles::kinematics::local_center_of_mass( veh_self,  here );
    } else {
        veh_self.pivot_cache.x() = std::round( xc_numerator / xc_denominator );
        veh_self.pivot_cache.y() = std::round( yc_numerator / yc_denominator );
    }
}

bool ccb::domains::vehicles::topology::is_external_part( const vehicle &veh_self,  map *here,
        const tripoint_bub_ms &part_pt )
{
    for( const tripoint_bub_ms &elem : here->points_in_radius( part_pt, 1 ) ) {
        const optional_vpart_position vp = here->veh_at( elem );
        if( !vp ) {
            return true;
        }
        if( &vp->vehicle() != ( &veh_self ) ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::vehicles::topology::is_external_part( const vehicle &veh_self,
        const point_rel_ms &mount )
{
    for( int x = -1; x <= 1; x++ ) {
        for( int y = -1; y <= 1; y++ ) {
            if( veh_self.part_at( mount + point_rel_ms( x, y ) ) ) {
                return true;
            }
        }
    }

    return false;
}

bool vehicle::enclosed_at( map *here, const tripoint_bub_ms &pos )
{
    return vehicle::enclosed_at( here->get_abs( pos ) );
}

bool vehicle::enclosed_at( const tripoint_abs_ms &pos )
{
    refresh_insides();
    for( const vehicle_part *vp : get_parts_at( pos, "", part_status_flag::working ) ) {
        if( vp->inside && can_stand_on_part( index_of_part( vp ) ) ) {
            return true;
        }
    }
    return false;
}

namespace
{
bool has_legacy_tile_side_cover( const vehicle &veh_self, const tripoint_rel_ms &mount_pos3 )
{
    for( const point &offset : four_adjacent_offsets ) {
        bool cover = false;
        for( const int near_idx : veh_self.parts_at_relative( mount_pos3 + offset, true ) ) {
            const vehicle_part &vp_near = veh_self.part( near_idx );
            const vpart_info &vpi_near = vp_near.info();
            if( !vp_near.is_available() ) {
                continue;
            }
            if( vpi_near.has_flag( "ROOF" ) ) {
                cover = true;
                break;
            }
            if( vpi_near.has_flag( "OBSTACLE" ) ) {
                if( vp_near.inside || ( vpi_near.has_flag( "OPENABLE" ) &&
                                        !vpi_near.has_flag( "ENGINE_HOOD" ) && vp_near.open ) ) {
                    continue;
                }
                cover = true;
                break;
            }
        }
        if( !cover ) {
            return false;
        }
    }
    return true;
}
} // namespace

void vehicle::refresh_insides()
{
    if( !insides_dirty ) {
        return;
    }
    insides_dirty = false;
    const bool subtile = is_subtile();
    for( const vpart_reference &vpr : get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        if( vp.removed ) {
            continue;
        }
        int roof_idx = part_with_feature( vp.mount_pos3(), "ROOF", true );
        if( subtile && roof_idx < 0 && vp.is_available() ) {
            roof_idx = ccb::domains::vehicles::subtile::find_subtile_roof_index( *this, vp );
        }
        if( roof_idx < 0 || !vp.is_available() ) {
            vp.inside = false;
            continue;
        }
        vp.inside = subtile ?
                    ccb::domains::vehicles::subtile::has_subtile_side_cover( *this, vp, part( roof_idx ) ) :
                    has_legacy_tile_side_cover( *this, vp.mount_pos3() );
    }
}

/**
 * Shifts all parts of the vehicle by the given amounts, and then shifts the
 * vehicle itself in the opposite direction. The end result is that the vehicle
 * appears to have not moved. Useful for re-zeroing a vehicle to ensure that a
 * (0, 0) part is always present.
 * @param delta How much to shift along each axis
 */
void ccb::domains::vehicles::topology::shift_parts( vehicle &veh_self,  map &here,
        const point_rel_ms &delta )
{
    // Don't invalidate the active item cache's location!
    veh_self.active_items.subtract_locations( delta );
    for( vehicle_part &elem : veh_self.parts ) {
        elem.mount -= delta;
    }

    decltype( veh_self.labels ) new_labels;
    for( const label &l : veh_self.labels ) {
        new_labels.insert( label( tripoint_rel_ms( l - delta.raw(), l.mount_level ), l.text ) );
    }
    veh_self.labels = new_labels;

    decltype( veh_self.loot_zones ) new_zones;
    for( auto const &z : veh_self.loot_zones ) {
        zone_data zone = z.second;
        zone.set_vehicle_owner( veh_self );
        new_zones.emplace( z.first - delta.raw(), zone );
    }
    veh_self.loot_zones = new_zones;

    veh_self.pivot_anchor[0] -= delta.raw();
    veh_self.refresh( );
    //Need to also update the map after this
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
}

/**
 * Detect if the vehicle is currently missing a 0,0 part, and
 * adjust if necessary.
 * @return bool true if the shift was needed.
 */
bool ccb::domains::vehicles::topology::shift_if_needed( vehicle &veh_self,  map &here )
{
    std::vector < int > vehicle_origin = veh_self.parts_at_relative( point_rel_ms::zero, true );
    if( !vehicle_origin.empty() && !veh_self.parts[ vehicle_origin[ 0 ] ].removed ) {
        // Shifting is not needed.
        return false;
    }
    //Find a frame, any frame, to shift to
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        if( vp.info().location == vpart_location_structure
            && !vp.has_feature( "PROTRUSION" )
            && !vp.part().removed ) {
            ccb::domains::vehicles::topology::shift_parts( veh_self,  here, vp.mount_pos() );
            veh_self.refresh( );
            return true;
        }
    }
    // There are only parts with PROTRUSION left, choose one of them.
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        if( !vp.part().removed ) {
            ccb::domains::vehicles::topology::shift_parts( veh_self,  here, vp.mount_pos() );
            veh_self.refresh( );
            return true;
        }
    }
    return false;
}

const std::set < tripoint_abs_ms > &vehicle::get_points( const bool force_refresh,
        const bool no_fake ) const
{
    if( force_refresh || occupied_cache_pos != pos_abs() ||
        occupied_cache_direction != face.dir() || occupied_cache_no_fake != no_fake ) {
        occupied_cache_pos = pos_abs();
        occupied_cache_direction = face.dir();
        occupied_cache_no_fake = no_fake;
        occupied_points.clear();
        for( const vehicle_part &vp : parts ) {
            if( !vp.removed && ( !vp.is_fake || ( !no_fake && vp.is_active_fake ) ) ) {
                occupied_points.insert( abs_part_pos( vp ) );
            }
        }
    }

    return occupied_points;
}

void ccb::domains::vehicles::topology::part_project_points( vehicle &veh_self,
        const tripoint_rel_ms &dp )
{
    for( int p = 0; p < veh_self.part_count(); p++ ) {
        vehicle_part &vp = veh_self.parts.at( p );
        if( vp.removed || !vp.is_real_or_active_fake() ) {
            continue;
        }

        const vpart_info &info = vp.info();
        if( !vp.is_fake && info.location != vpart_location_structure && !info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        // Coordinates of where part will go due to movement (dx/dy/dz)
        //  and turning (precalc[1])
        vp.next_pos = veh_self.pos_abs() + dp + vp.precalc[1];
    }
}

std::set < tripoint_abs_ms > ccb::domains::vehicles::topology::get_projected_part_points(
    const vehicle &veh_self )
{
    std::set < tripoint_abs_ms > projected_points;

    for( int p = 0; p < veh_self.part_count(); p++ ) {
        const vehicle_part &vp = veh_self.parts.at( p );
        projected_points.insert( vp.next_pos );
    }
    return projected_points;
}

bounding_box ccb::domains::vehicles::topology::get_bounding_box( vehicle &veh_self,
        bool use_precalc, bool no_fake )
{
    int min_x = INT_MAX;
    int max_x = INT_MIN;
    int min_y = INT_MAX;
    int max_y = INT_MIN;

    veh_self.face.init( veh_self.turn_dir );

    ccb::domains::vehicles::topology::precalc_mounts( veh_self,  0, veh_self.turn_dir,
            point_rel_ms::zero );

    for( const tripoint_abs_ms &p : veh_self.get_points( true, no_fake ) ) {
        point_rel_ms pt;
        if( use_precalc ) {
            const int i_use = 0;
            int part_idx = veh_self.part_at( ( p - veh_self.pos_abs() ).xy() );
            if( part_idx < 0 ) {
                continue;
            }
            pt = veh_self.parts[part_idx].precalc[i_use].xy();
        } else {
            pt = ( p - veh_self.pos_abs() ).xy();
        }
        if( pt.x() < min_x ) {
            min_x = pt.x();
        }
        if( pt.x() > max_x ) {
            max_x = pt.x();
        }
        if( pt.y() < min_y ) {
            min_y = pt.y();
        }
        if( pt.y() > max_y ) {
            max_y = pt.y();
        }
    }
    bounding_box b;
    b.p1 = point_rel_ms( min_x, min_y );
    b.p2 = point_rel_ms( max_x, max_y );
    return b;
}

std::set < int > ccb::domains::vehicles::topology::advance_precalc_mounts( vehicle &veh_self,
        const point_sm_ms &new_pos,
        map *here, const tripoint_bub_ms &src,
        const tripoint_rel_ms &dp, int ramp_offset, const bool adjust_pos,
        std::set < int > parts_to_move )
{
    std::set < int > smzs;
    // when a vehicle part enters the low end of a down ramp, or the high end of an up ramp,
    // it immediately translates down or up a z-level, respectively, ending up on the low
    // end of an up ramp or high end of a down ramp, respectively.  The two ends are set
    // past each other, like so:
    // (side view)  z+1   Rdh RDl
    //              z+0   RUh Rul
    // A vehicle moving left to right on z+1 drives down to z+0 by entering the ramp down low end.
    // A vehicle moving right to left on z+0 drives up to z+1 by entering the ramp up high end.
    // A vehicle moving left to right on z+0 should ideally collide into a wall before entering
    //   the ramp up high end, but even if it does, it briefly transitions to z+1 before returning
    //   to z0 by entering the ramp down low end.
    // A vehicle moving right to left on z+1 drives down to z+0 by entering the ramp down low end,
    //   then immediately returns to z+1 by entering the ramp up high end.
    // When a vehicle's pivot point transitions a z-level via a ramp, all other pre-calc points
    // make the opposite transition, so that points that were above an ascending pivot point are
    // now level with it, and parts that were level with an ascending pivot point are now below
    // it.
    // parts that enter the translation portion of a ramp on the same displacement as the
    // pivot point stay at the same relative z to the pivot point, as the ramp_offset adjustments
    // cancel out.
    // if a vehicle manages move partially up or down a ramp and then veers off course, it
    // can get split across the z-levels and continue moving, enough though large parts of the
    // vehicle are unsupported.  In that case, move the unsupported parts down until they are
    // supported.
    const bool in_flight = veh_self.flight_altitude().has_value();
    int index = -1;
    for( vehicle_part &prt : veh_self.parts ) {
        index += 1;
        if( prt.is_real_or_active_fake() ) {
            ccb::domains::maps::clear_vehicle_point_from_cache( *( here ), ( &veh_self ),
                    src + prt.precalc[0] );
        }
        // no parts means this is a normal horizontal or vertical move
        if( parts_to_move.empty() ) {
            prt.precalc[0] = prt.precalc[1];
            prt.world_offset[0] = prt.world_offset[1];
            // partial part movement means we're zero-ing out after missing a ramp
        } else if( adjust_pos && parts_to_move.find( index ) == parts_to_move.end() ) {
            prt.precalc[0].z() -= dp.z();
        } else if( !adjust_pos &&  parts_to_move.find( index ) != parts_to_move.end() ) {
            prt.precalc[0].z() += dp.z();
        }
        const tripoint_bub_ms chassis_point = src + dp + prt.precalc[0] -
                                              tripoint( 0, 0, prt.mount_level );
        if( !in_flight && here->has_flag( ter_furn_flag::TFLAG_RAMP_UP, chassis_point ) ) {
            prt.precalc[0].z() += 1;
        } else if( !in_flight && here->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, chassis_point ) ) {
            prt.precalc[0].z() -= 1;
        }
        prt.precalc[0].z() -= ramp_offset;
        prt.precalc[1].z() = prt.precalc[0].z();
        smzs.insert( prt.precalc[0].z() );
    }
    if( adjust_pos ) {
        if( parts_to_move.empty() ) {
            veh_self.pivot_anchor[0] = veh_self.pivot_anchor[1];
            veh_self.pivot_rotation[0] = veh_self.pivot_rotation[1];
        }
        veh_self.pos = new_pos;
    }
    veh_self.occupied_cache_pos = tripoint_abs_ms::invalid;
    veh_self.rebuild_world_tile_parts();
    return smzs;
}
