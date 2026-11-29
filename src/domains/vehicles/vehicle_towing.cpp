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

#include "activities/activity_helpers.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_utility.h"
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
#include "game_constants.h"
#include "hsv_color.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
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
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"

using namespace ccb::internal::vehicle_split;

void vehicle::do_towing_move( map &here )
{
    if( !no_towing_slack() || velocity <= 0 ) {
        return;
    }
    bool invalidate = false;
    const int tow_index = get_tow_part();
    if( tow_index == -1 ) {
        debugmsg( "tried to do towing move, but no tow part" );
        invalidate = true;
    }
    vehicle *towed_veh = tow_data.get_towed();
    if( !towed_veh ) {
        debugmsg( "tried to do towing move, but towed vehicle doesn't exist." );
        invalidate_towing( here );
        return;
    }
    const int other_tow_index = towed_veh->get_tow_part();
    if( other_tow_index == -1 ) {
        debugmsg( "tried to do towing move but towed vehicle has no towing part" );
        invalidate = true;
    }
    if( invalidate ) {
        invalidate_towing( here,  true );
        return;
    }
    const tripoint_abs_ms tower_tow_point = abs_part_pos( tow_index );
    const tripoint_abs_ms towed_tow_point = towed_veh->abs_part_pos(
            other_tow_index );
    // same as above, but where the pulling vehicle is pulling from
    units::angle towing_veh_angle = towed_veh->get_angle_from_targ( tower_tow_point );
    const bool reverse = towed_veh->tow_data.tow_direction == TOW_BACK;
    int accel_y = 0;
    tripoint_abs_ms vehpos = pos_abs();
    int turn_x = get_turn_from_angle( towing_veh_angle, vehpos, tower_tow_point, reverse );
    if( rl_dist( towed_tow_point, tower_tow_point ) < 6 ) {
        accel_y = reverse ? -1 : 1;
    }
    if( towed_veh->velocity <= velocity && rl_dist( towed_tow_point, tower_tow_point ) >= 7 ) {
        accel_y = reverse ? 1 : -1;
    }
    if( rl_dist( towed_tow_point, tower_tow_point ) >= 12 ) {
        towed_veh->velocity = velocity * 1.8;
        if( reverse ) {
            towed_veh->velocity = -towed_veh->velocity;
        }
    } else {
        towed_veh->velocity = reverse ? -velocity : velocity;
    }

    switch( towed_veh->tow_data.tow_direction ) {
        case TOW_FRONT:
        case TOW_BACK:
            towed_veh->selfdrive( here, turn_x, accel_y );
            break;

        default:
            towed_veh->skidding = true;
            std::vector < tripoint_bub_ms > lineto = line_to( here.get_bub( towed_tow_point ),
                here.get_bub( tower_tow_point ) );
            tripoint_bub_ms nearby_destination;
            if( lineto.size() >= 2 ) {
                nearby_destination = lineto[1];
            } else {
                nearby_destination = here.get_bub( tower_tow_point );
            }
            const tripoint_rel_ms destination_delta( here.get_bub( tower_tow_point ).xy() -
                    nearby_destination.xy() +
                    tripoint_rel_ms( 0, 0, towed_veh->pos_abs().z() ) );
            const tripoint_rel_ms move_destination( clamp( destination_delta.x(), -1, 1 ),
                                                    clamp( destination_delta.y(), -1, 1 ),
                                                    clamp( destination_delta.z(), -1, 1 ) );
            ccb::domains::maps::move_vehicle( here,  *towed_veh, move_destination, towed_veh->face );
            towed_veh->move = tileray( destination_delta.xy() );
    }
}

bool vehicle::is_towing() const
{
    bool ret = false;
    if( !tow_data.get_towed() ) {
        return ret;
    } else {
        if( !tow_data.get_towed()->tow_data.get_towed_by() ) {
            debugmsg( "vehicle %s is towing, but the towed vehicle has no tower defined", name );
            return ret;
        }
        ret = true;
    }
    return ret;
}

bool vehicle::is_towed() const
{
    bool ret = false;
    if( !tow_data.get_towed_by() ) {
        return ret;
    } else {
        if( !tow_data.get_towed_by()->tow_data.get_towed() ) {
            debugmsg( "vehicle %s is marked as towed, but the tower vehicle has no towed defined", name );
            return ret;
        }
        ret = true;
    }
    return ret;
}

int vehicle::get_tow_part() const
{
    for( const vpart_reference &vpr : this->get_any_parts( "TOW_CABLE" ) ) {
        return vpr.part_index();
    }
    return -1;
}

bool vehicle::has_tow_attached() const
{
    return get_tow_part() != -1;
}

void vehicle::set_tow_directions()
{
    const int length = mount_max.x() - mount_min.x() + 1;
    const point_rel_ms mount_of_tow = parts[get_tow_part()].mount;
    const point_rel_ms normalized_tow_mount = point_rel_ms( std::abs( mount_of_tow.x() -
        mount_min.x() ),
        std::abs( mount_of_tow.y() - mount_min.y() ) );
    if( length >= 3 ) {
        const int trisect = length / 3;
        if( normalized_tow_mount.x() <= trisect ) {
            tow_data.tow_direction = TOW_BACK;
        } else if( normalized_tow_mount.x() > trisect && normalized_tow_mount.x() <= trisect * 2 ) {
            tow_data.tow_direction = TOW_SIDE;
        } else {
            tow_data.tow_direction = TOW_FRONT;
        }
    } else {
        // its a small vehicle, no danger if it flips around.
        tow_data.tow_direction = TOW_FRONT;
    }
}

bool towing_data::set_towing( vehicle *tower_veh, vehicle *towed_veh )
{
    if( !towed_veh || !tower_veh ) {
        return false;
    }
    towed_veh->tow_data.towed_by = tower_veh;
    tower_veh->tow_data.towing = towed_veh;
    tower_veh->set_tow_directions();
    towed_veh->set_tow_directions();
    return true;
}

void vehicle::invalidate_towing( map &here, bool first_vehicle, Character *remover )
{
    if( !is_towing() && !is_towed() ) {
        return;
    }
    const int tow_cable_idx = get_tow_part();
    if( first_vehicle ) {
        const bool first_veh_is_towing = is_towing();
        vehicle *other_veh = first_veh_is_towing ? tow_data.get_towed() :
                             is_towed() ? tow_data.get_towed_by() : nullptr;
        const int other_tow_cable_idx = other_veh ? other_veh->get_tow_part() : -1;
        const tripoint_rel_ms other_tow_cable_mount = other_veh && other_tow_cable_idx > -1 ?
            other_veh->part( other_tow_cable_idx ).mount_pos3() : tripoint_rel_ms::zero;
        if( other_veh ) {
            other_veh->invalidate_towing( here );
        }
        if( tow_cable_idx > -1 ) {
            vehicle_part &vp = parts[tow_cable_idx];
            item drop = part_to_item( here, vp );
            drop.set_damage( 0 );
            tripoint_bub_ms drop_pos = bub_part_pos( here, vp );
            remove_part( vp );
            if( other_tow_cable_idx > -1 ) {
                ccb::domains::items::reset_link( drop,  false );
                ccb::domains::items::link_to( drop,  *other_veh, other_tow_cable_mount, link_state::vehicle_tow );
                if( first_veh_is_towing ) {
                    ccb::domains::items::link( drop ).source = link_state::no_link;
                    ccb::domains::items::link( drop ).target = link_state::vehicle_tow;
                } else {
                    ccb::domains::items::link( drop ).source = link_state::vehicle_tow;
                    ccb::domains::items::link( drop ).target = link_state::no_link;
                }
            } else {
                ccb::domains::items::reset_link( drop );
            }

            if( remover != nullptr ) {
                if( !drop.has_flag( flag_NO_DROP ) && ccb::domains::character::can_stash( *(remover),  drop ) ) {
                    remover->i_add_or_drop( drop );
                } else {
                    std::list < item > drops{ drop };
                    put_into_vehicle_or_drop( *remover, item_drop_reason::deliberate, drops );
                }
            } else {
                here.add_item_or_charges( drop_pos, drop );
            }
        }
        tow_data.clear_towing();
    } else {
        if( tow_cable_idx > -1 ) {
            vehicle_part &vp = parts[tow_cable_idx];
            remove_part( vp );
        }
        tow_data.clear_towing();
    }
}

// to be called on the towed vehicle
bool vehicle::tow_cable_too_far() const
{
    if( !tow_data.get_towed_by() ) {
        debugmsg( "checking tow cable length on a vehicle that has no towing vehicle" );
        return false;
    }
    int index = get_tow_part();
    if( index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towing_point = abs_part_pos( index );
    if( !tow_data.get_towed_by()->tow_data.get_towed() ) {
        debugmsg( "vehicle %s has data for a towing vehicle, but that towing vehicle does not have %s listed as towed",
                  disp_name(), disp_name() );
        return false;
    }
    int other_index = tow_data.get_towed_by()->get_tow_part();
    if( other_index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towed_point = tow_data.get_towed_by()->abs_part_pos(
                                      other_index );
    if( towing_point == tripoint_abs_ms::zero || towed_point == tripoint_abs_ms::zero ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    return rl_dist( towing_point, towed_point ) >= 25;
}

// the towing cable only starts pulling at a certain distance between the vehicles
// to be called on the towing vehicle
bool vehicle::no_towing_slack() const
{
    if( !tow_data.get_towed() ) {
        return false;
    }
    int index = get_tow_part();
    if( index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towing_point = abs_part_pos( index );
    if( !tow_data.get_towed()->tow_data.get_towed_by() ) {
        debugmsg( "vehicle %s has data for a towed vehicle, but that towed vehicle does not have %s listed as tower",
                  disp_name(), disp_name() );
        return false;
    }
    int other_index = tow_data.get_towed()->get_tow_part();
    if( other_index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towed_point = tow_data.get_towed()->abs_part_pos( other_index );
    if( towing_point == tripoint_abs_ms::zero || towed_point == tripoint_abs_ms::zero ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    return rl_dist( towing_point, towed_point ) >= 8;

}

std::optional < vpart_reference > vehicle::get_remote_part( map &here,
        const vehicle_part &vp_local ) const
{
    vehicle *veh = find_vehicle( here, vp_local.target.second );
    // If the target vehicle is still there, ask it to remove its part
    if( veh != nullptr ) {
        const tripoint_abs_ms local_abs = abs_part_pos( vp_local );
        for( const int remote_partnum : veh->loose_parts ) {
            if( veh->parts[remote_partnum].target.first == local_abs &&
                veh->parts[remote_partnum].info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
                return vpart_reference( *veh, remote_partnum );
            }
        }
    }
    return std::nullopt;
}

void vehicle::remove_remote_part( map &here, const vehicle_part &vp_local ) const
{
    const auto part = get_remote_part( here, vp_local );
    if( part ) {
        part->vehicle().remove_part( part->part() );
        // Rebuild vehicle cache to avoid creating an illusion of the remote car.
        ccb::domains::maps::rebuild_vehicle_level_caches( here );
    }
}

void vehicle::shed_loose_parts( const trinary shed_cables, map *here, const tripoint_bub_ms *dst )
{
    if( ( here == nullptr && dst != nullptr ) || ( here != nullptr && dst == nullptr ) ) {
        debugmsg( "map and dst have to both be nullptr or both refer to a value" );
        return;
    }

    // remove_part rebuilds the loose_parts vector, so iterate over a copy to preserve
    // power transfer lines that still have some slack to them
    std::vector < int > lp = loose_parts;
    for( const int elem : lp ) {
        vehicle_part &vp_loose = part( elem );
        const vpart_info &vpi_loose = vp_loose.info();
        bool remove_remote = false;
        if( std::find( loose_parts.begin(), loose_parts.end(), elem ) == loose_parts.end() ) {
            // part was removed elsewhere
            continue;
        }
        if( vpi_loose.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            if( shed_cables == trinary::NONE ) {
                // Skip cables if we're only calling shed_loose_parts to remove parts with UNMOUNT_ON_MOVE.
                continue;
            }
            tripoint_abs_ms vp_loose_dst = dst ? here->get_abs( *dst + vp_loose.precalc[1] ) : abs_part_pos(
                                               vp_loose );
            const int distance = rl_dist( vp_loose_dst, vp_loose.target.first );
            const int max_dist = ccb::domains::items::max_link_length( vp_loose.get_base() );

            if( distance > max_dist || shed_cables == trinary::ALL ) {
                add_msg_if_player_sees( bub_part_pos( *here, vp_loose ), m_warning,
                                        _( "The %1$s's %2$s was detached!" ), name, vp_loose.name( false ) );
                remove_remote = true;
            } else {
                // cable still has some slack to it, so update the remote part's target and continue.
                const auto remote = get_remote_part( *here, vp_loose );
                if( remote ) {
                    remote->part().target.first = vp_loose_dst;
                    remote->part().target.second =  dst ? here->get_abs( *dst ) : pos_abs();
                }
                continue;
            }
        }
        const item drop = part_to_item( *here, vp_loose );
        if( !magic ) {
            here->add_item_or_charges( bub_part_pos( *here, vp_loose ), drop );
        }

        if( remove_remote ) {
            remove_remote_part( *here, vp_loose );
        }
        remove_part( vp_loose );
    }
}

void vehicle::unlink_cables( map &here, const tripoint_rel_ms &mount, Character &remover,
                             bool unlink_items, bool unlink_tow_cables, bool unlink_power_cords )
{
    if( !unlink_items && !unlink_tow_cables && !unlink_power_cords ) {
        return;
    }
    for( const int index : parts_at_relative( mount, true, false ) ) {
        vehicle_part &part = parts[ index ];

        if( unlink_items && part.has_flag( vp_flag::linked_flag ) ) {
            part.remove_flag( vp_flag::linked_flag );
            part.last_disconnected = calendar::turn;
            linked_item_epower_this_turn = 0_W;
            remover.add_msg_if_player( _( "You detach items connected to the %s." ), part.name( false ) );
        }
        if( unlink_tow_cables && part.info().has_flag( "TOW_CABLE" ) ) {
            bool u_can_stash_tow = ccb::domains::character::can_stash( remover,  part.get_base() );
            invalidate_towing( here, true, &remover );
            if( u_can_stash_tow ) {
                remover.add_msg_if_player( _( "You detach the %s and take it." ), part.name( false ) );
            } else {
                remover.add_msg_if_player( _( "You detach the %s and drop it." ), part.name( false ) );
            }
        }
        if( unlink_power_cords && part.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            item drop = part_to_item( here, part );
            bool u_can_stash = ccb::domains::character::can_stash( remover,  drop );
            if( !magic && !drop.has_flag( flag_NO_DROP ) && remover.i_add_or_drop( drop ) ) {
                if( u_can_stash ) {
                    remover.add_msg_if_player( _( "You detach the %s and take it." ), drop.type_name() );
                } else {
                    remover.add_msg_if_player( _( "You detach the %s and drop it." ), drop.type_name() );
                }
            } else {
                remover.add_msg_if_player( _( "You detached the %s." ), drop.type_name() );
            }
            remove_remote_part( here, part );
            remove_part( part );
        }
    }
}
