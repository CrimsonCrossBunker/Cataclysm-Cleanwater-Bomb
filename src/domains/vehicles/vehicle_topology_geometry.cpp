#include "vehicle.h"
#include "vehicle_control.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "mp_client_conn.h"
#include "vpart_position.h"
#include "vpart_range.h"

#include <active_item_cache.h>
#include <calendar.h>
#include <character_id.h>
#include <effect.h>
#include <global_vars.h>
#include <item_location.h>
#include <item_stack.h>
#include <line.h>
#include <magic_enchantment.h>
#include <point.h>
#include <safe_reference.h>
#include <talker.h>
#include <tileray.h>
#include <type_id.h>
#include <units.h>
#include <vehicle_uid.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "activity_handlers.h"
#include "avatar.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_utility.h"
#include "character.h"
#include "clzones.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "item.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "move_mode.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "talker_vehicle.h"
#include "translation.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vehicle_selector.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"


#include "domains/vehicles/vehicle_internal.h"

using namespace ccb::internal::vehicle_split;

static const std::string flag_FLAT_TIRE( "FLAT_TIRE" );

point_rel_ms vehicle::coord_translate( const point_rel_ms &p ) const
{
    tripoint_rel_ms q;
    coord_translate( pivot_rotation[0], point_rel_ms( pivot_anchor[0] ), p, q );
    return q.xy();
}

void vehicle::coord_translate( const units::angle &dir, const point_rel_ms &pivot,
                               const point_rel_ms &p,
                               tripoint_rel_ms &q ) const
{
    tileray tdir( dir );
    tdir.advance( p.x() - pivot.x() );
    q.x() = tdir.dx() + tdir.ortho_dx( p.y() - pivot.y() );
    q.y() = tdir.dy() + tdir.ortho_dy( p.y() - pivot.y() );
}

void vehicle::coord_translate( tileray tdir, const point_rel_ms &pivot, const point_rel_ms &p,
                               tripoint_rel_ms &q ) const
{
    tdir.clear_advance();
    tdir.advance( p.x() - pivot.x() );
    q.x() = tdir.dx() + tdir.ortho_dx( p.y() - pivot.y() );
    q.y() = tdir.dy() + tdir.ortho_dy( p.y() - pivot.y() );
}

tripoint_bub_ms vehicle::mount_to_tripoint( map *here, const point_rel_ms &mount ) const
{
    return mount_to_tripoint( here, mount, point_rel_ms::zero );
}

tripoint_abs_ms vehicle::mount_to_tripoint_abs( const point_rel_ms &mount ) const
{
    return mount_to_tripoint_abs( mount, point_rel_ms::zero );
}

tripoint_bub_ms vehicle::mount_to_tripoint( map *here, const point_rel_ms &mount,
        const point_rel_ms &offset ) const
{
    tripoint_rel_ms mnt_translated;
    coord_translate( pivot_rotation[0], pivot_anchor[0], mount + offset, mnt_translated );
    return pos_bub( *here ) + mnt_translated;
}

tripoint_abs_ms vehicle::mount_to_tripoint_abs( const point_rel_ms &mount,
        const point_rel_ms &offset ) const
{
    tripoint_rel_ms mnt_translated;
    coord_translate( pivot_rotation[0], pivot_anchor[0], mount + offset, mnt_translated );
    return pos_abs() + mnt_translated;
}

void vehicle::precalc_mounts( int idir, const units::angle &dir,
                              const point_rel_ms &pivot )
{
    if( idir < 0 || idir > 1 ) {
        idir = 0;
    }
    tileray tdir( dir );
    std::unordered_map<tripoint_rel_ms, tripoint_rel_ms> mount_to_precalc;
    for( vehicle_part &p : parts ) {
        if( p.removed ) {
            continue;
        }
        auto q = mount_to_precalc.find( p.mount_pos3() );
        if( q == mount_to_precalc.end() ) {
            coord_translate( tdir, pivot, p.mount, p.precalc[idir] );
            mount_to_precalc.insert( { p.mount_pos3(), p.precalc[idir]} );
        } else {
            p.precalc[idir] = q->second;
        }
    }
    pivot_anchor[idir] = pivot;
    pivot_rotation[idir] = dir;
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
    overmap_buffer.move_vehicle( this, old_msp );
}

point_rel_ms vehicle::pivot_displacement() const
{
    // precalc_mounts always produces a result that puts the pivot point at (0,0).
    // If the pivot point changes, this artificially moves the vehicle, as the position
    // of the old pivot point will appear to move from (posx+0, posy+0) to some other point
    // (posx+dx,posy+dy) even if there is no change in vehicle position or rotation.
    // This method finds that movement so it can be canceled out when actually moving
    // the vehicle.

    // rotate the old pivot point around the new pivot point with the old rotation angle
    tripoint_rel_ms dp;
    coord_translate( pivot_rotation[0], pivot_anchor[1], pivot_anchor[0], dp );
    return dp.xy();
}

vpart_edge_info vehicle::get_edge_info( const tripoint_rel_ms &mount ) const
{
    const auto neighbor = [&]( const point & offset ) {
        const auto found = parts_at_relative( mount + offset, true );
        return found.empty() ? -1 : found.front();
    };
    const int forward = neighbor( point::east );
    const int back = neighbor( point::west );
    const int left = neighbor( point::north );
    const int right = neighbor( point::south );
    return vpart_edge_info( forward, back, left, right,
                            left >= 0 && parts[left].info().has_flag( "PROTRUSION" ),
                            right >= 0 && parts[right].info().has_flag( "PROTRUSION" ) );
}

const point_rel_ms &vehicle::pivot_point( map &here ) const
{
    if( pivot_dirty ) {
        refresh_pivot( here );
    }

    return pivot_cache;
}

void vehicle::refresh_pivot( map &here ) const
{
    // Const method, but messes with mutable fields
    pivot_dirty = false;

    if( wheelcache.empty() || !valid_wheel_config( here ) ) {
        // No usable wheels, use CoM (dragging)
        pivot_cache = local_center_of_mass( here );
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

    for( int p : wheelcache ) {
        const vehicle_part &wheel = parts[p];

        // TODO: load on tire?
        const int contact_area = wheel.contact_area();
        float weight_i;  // weighting for the in-line part
        float weight_p;  // weighting for the perpendicular part
        if( wheel.is_broken() || wheel.has_fault_flag( flag_FLAT_TIRE ) ) {
            // broken wheels don't roll on either axis
            weight_i = contact_area * 2.0;
            weight_p = contact_area * 2.0;
        } else if( part_with_feature( wheel.mount_pos3(), "STEERABLE", true ) != -1 ) {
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
        pivot_cache = local_center_of_mass( here );
    } else {
        pivot_cache.x() = std::round( xc_numerator / xc_denominator );
        pivot_cache.y() = std::round( yc_numerator / yc_denominator );
    }
}

bool vehicle::is_external_part( map *here, const tripoint_bub_ms &part_pt ) const
{
    for( const tripoint_bub_ms &elem : here->points_in_radius( part_pt, 1 ) ) {
        const optional_vpart_position vp = here->veh_at( elem );
        if( !vp ) {
            return true;
        }
        if( &vp->vehicle() != this ) {
            return true;
        }
    }
    return false;
}

bool vehicle::is_external_part( const point_rel_ms &mount ) const
{
    for( int x = -1; x <= 1; x++ ) {
        for( int y = -1; y <= 1; y++ ) {
            if( part_at( mount + point_rel_ms( x, y ) ) ) {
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
    std::vector < vehicle_part * > parts_here = get_parts_at( pos, "BOARDABLE",
        part_status_flag::working );
    if( !parts_here.empty() ) {
        return parts_here.front()->inside;
    }
    return false;
}

void vehicle::refresh_insides()
{
    if( !insides_dirty ) {
        return;
    }
    insides_dirty = false;
    for( const vpart_reference &vpr : get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        if( vp.removed ) {
            continue;
        }
        /* If there's no roof, or there is a roof but it's broken, it's outside.
         * (Use short-circuiting || so broken frames don't screw this up) */
        if( ( part_with_feature( vp.mount_pos3(), "ROOF", true ) < 0 ) || !vp.is_available() ) {
            vp.inside = false;
            continue;
        }

        vp.inside = true; // inside if not otherwise
        for( const point &offset : four_adjacent_offsets ) { // let's check four neighbor parts
            bool cover = false; // if we aren't covered from sides, the roof at p won't save us
            for( const int near_idx : parts_at_relative( vp.mount_pos3() + offset, true ) ) {
                const vehicle_part &vp_near = part( near_idx );
                const vpart_info &vpi_near = vp_near.info();
                if( !vp_near.is_available() ) {
                    continue; // keep looking
                }
                if( vpi_near.has_flag( "ROOF" ) ) { // another roof -- cover
                    cover = true;
                    break;
                } else if( vpi_near.has_flag( "OBSTACLE" ) ) { // obstacle, like board or windshield or door
                    if( vp_near.inside || ( vpi_near.has_flag( "OPENABLE" ) && vp_near.open ) ) {
                        continue; // door and it's open -- can't cover
                    }
                    cover = true;
                    break;
                }
                // keep looking, there might be another part in that square
            }
            if( !cover ) {
                vp.inside = false;
                break;
            }
        }
    }
}

/**
 * Shifts all parts of the vehicle by the given amounts, and then shifts the
 * vehicle itself in the opposite direction. The end result is that the vehicle
 * appears to have not moved. Useful for re-zeroing a vehicle to ensure that a
 * (0, 0) part is always present.
 * @param delta How much to shift along each axis
 */
void vehicle::shift_parts( map &here, const point_rel_ms &delta )
{
    // Don't invalidate the active item cache's location!
    active_items.subtract_locations( delta );
    for( vehicle_part &elem : parts ) {
        elem.mount -= delta;
    }

    decltype( labels ) new_labels;
    for( const label &l : labels ) {
        new_labels.insert( label( tripoint_rel_ms( l - delta.raw(), l.mount_level ), l.text ) );
    }
    labels = new_labels;

    decltype( loot_zones ) new_zones;
    for( auto const &z : loot_zones ) {
        zone_data zone = z.second;
        zone.set_vehicle_owner( *this );
        new_zones.emplace( z.first - delta.raw(), zone );
    }
    loot_zones = new_zones;

    pivot_anchor[0] -= delta.raw();
    refresh( );
    //Need to also update the map after this
    here.rebuild_vehicle_level_caches();
}

/**
 * Detect if the vehicle is currently missing a 0,0 part, and
 * adjust if necessary.
 * @return bool true if the shift was needed.
 */
bool vehicle::shift_if_needed( map &here )
{
    std::vector < int > vehicle_origin = parts_at_relative( point_rel_ms::zero, true );
    if( !vehicle_origin.empty() && !parts[ vehicle_origin[ 0 ] ].removed ) {
        // Shifting is not needed.
        return false;
    }
    //Find a frame, any frame, to shift to
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.info().location == vpart_location_structure
            && !vp.has_feature( "PROTRUSION" )
            && !vp.part().removed ) {
            shift_parts( here, vp.mount_pos() );
            refresh( );
            return true;
        }
    }
    // There are only parts with PROTRUSION left, choose one of them.
    for( const vpart_reference &vp : get_all_parts() ) {
        if( !vp.part().removed ) {
            shift_parts( here, vp.mount_pos() );
            refresh( );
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

void vehicle::part_project_points( const tripoint_rel_ms &dp )
{
    for( int p = 0; p < part_count(); p++ ) {
        vehicle_part &vp = parts.at( p );
        if( vp.removed || !vp.is_real_or_active_fake() ) {
            continue;
        }

        const vpart_info &info = vp.info();
        if( !vp.is_fake && info.location != vpart_location_structure && !info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        // Coordinates of where part will go due to movement (dx/dy/dz)
        //  and turning (precalc[1])
        vp.next_pos = pos_abs() + dp + vp.precalc[1];
    }
}

std::set < tripoint_abs_ms > vehicle::get_projected_part_points() const
{
    std::set < tripoint_abs_ms > projected_points;

    for( int p = 0; p < part_count(); p++ ) {
        const vehicle_part &vp = parts.at( p );
        projected_points.insert( vp.next_pos );
    }
    return projected_points;
}

bounding_box vehicle::get_bounding_box( bool use_precalc, bool no_fake )
{
    int min_x = INT_MAX;
    int max_x = INT_MIN;
    int min_y = INT_MAX;
    int max_y = INT_MIN;

    face.init( turn_dir );

    precalc_mounts( 0, turn_dir, point_rel_ms::zero );

    for( const tripoint_abs_ms &p : get_points( true, no_fake ) ) {
        point_rel_ms pt;
        if( use_precalc ) {
            const int i_use = 0;
            int part_idx = part_at( ( p - pos_abs() ).xy() );
            if( part_idx < 0 ) {
                continue;
            }
            pt = parts[part_idx].precalc[i_use].xy();
        } else {
            pt = ( p - pos_abs() ).xy();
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

std::set < int > vehicle::advance_precalc_mounts( const point_sm_ms &new_pos,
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
    int index = -1;
    for( vehicle_part &prt : parts ) {
        index += 1;
        if( prt.is_real_or_active_fake() ) {
            here->clear_vehicle_point_from_cache( this, src + prt.precalc[0] );
        }
        // no parts means this is a normal horizontal or vertical move
        if( parts_to_move.empty() ) {
            prt.precalc[0] = prt.precalc[1];
            // partial part movement means we're zero-ing out after missing a ramp
        } else if( adjust_pos && parts_to_move.find( index ) == parts_to_move.end() ) {
            prt.precalc[0].z() -= dp.z();
        } else if( !adjust_pos &&  parts_to_move.find( index ) != parts_to_move.end() ) {
            prt.precalc[0].z() += dp.z();
        }
        const tripoint_bub_ms chassis_point = src + dp + prt.precalc[0] -
                                              tripoint( 0, 0, prt.mount_level );
        if( here->has_flag( ter_furn_flag::TFLAG_RAMP_UP, chassis_point ) ) {
            prt.precalc[0].z() += 1;
        } else if( here->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, chassis_point ) ) {
            prt.precalc[0].z() -= 1;
        }
        prt.precalc[0].z() -= ramp_offset;
        prt.precalc[1].z() = prt.precalc[0].z();
        smzs.insert( prt.precalc[0].z() );
    }
    if( adjust_pos ) {
        if( parts_to_move.empty() ) {
            pivot_anchor[0] = pivot_anchor[1];
            pivot_rotation[0] = pivot_rotation[1];
        }
        pos = new_pos;
    }
    occupied_cache_pos = tripoint_abs_ms::invalid;
    return smzs;
}
