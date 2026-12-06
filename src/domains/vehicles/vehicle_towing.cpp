#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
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
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"

using namespace ccb::internal::vehicle_split;

void ccb::domains::vehicles::kinematics::do_towing_move( vehicle &veh_self,  map &here )
{
    if( !ccb::domains::vehicles::kinematics::no_towing_slack( veh_self ) || veh_self.velocity <= 0 ) {
        return;
    }
    bool invalidate = false;
    const int tow_index = ccb::domains::vehicles::kinematics::get_tow_part( veh_self );
    if( tow_index == -1 ) {
        debugmsg( "tried to do towing move, but no tow part" );
        invalidate = true;
    }
    vehicle *towed_veh = veh_self.tow_data.get_towed();
    if( !towed_veh ) {
        debugmsg( "tried to do towing move, but towed vehicle doesn't exist." );
        ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here );
        return;
    }
    const int other_tow_index = ccb::domains::vehicles::kinematics::get_tow_part( *(towed_veh) );
    if( other_tow_index == -1 ) {
        debugmsg( "tried to do towing move but towed vehicle has no towing part" );
        invalidate = true;
    }
    if( invalidate ) {
        ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here,  true );
        return;
    }
    const tripoint_abs_ms tower_tow_point = veh_self.abs_part_pos( tow_index );
    const tripoint_abs_ms towed_tow_point = towed_veh->abs_part_pos(
            other_tow_index );
    // same as above, but where the pulling vehicle is pulling from
    units::angle towing_veh_angle = ccb::domains::vehicles::autopilot::get_angle_from_targ( *(towed_veh),  tower_tow_point );
    const bool reverse = towed_veh->tow_data.tow_direction == TOW_BACK;
    int accel_y = 0;
    tripoint_abs_ms vehpos = veh_self.pos_abs();
    int turn_x = get_turn_from_angle( towing_veh_angle, vehpos, tower_tow_point, reverse );
    if( rl_dist( towed_tow_point, tower_tow_point ) < 6 ) {
        accel_y = reverse ? -1 : 1;
    }
    if( towed_veh->velocity <= veh_self.velocity && rl_dist( towed_tow_point, tower_tow_point ) >= 7 ) {
        accel_y = reverse ? 1 : -1;
    }
    if( rl_dist( towed_tow_point, tower_tow_point ) >= 12 ) {
        towed_veh->velocity = veh_self.velocity * 1.8;
        if( reverse ) {
            towed_veh->velocity = -towed_veh->velocity;
        }
    } else {
        towed_veh->velocity = reverse ? -veh_self.velocity : veh_self.velocity;
    }

    switch( towed_veh->tow_data.tow_direction ) {
        case TOW_FRONT:
        case TOW_BACK:
            ccb::domains::vehicles::kinematics::selfdrive( *(towed_veh),  here, turn_x, accel_y );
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

int ccb::domains::vehicles::kinematics::get_tow_part( const vehicle &veh_self )
{
    for( const vpart_reference &vpr : veh_self.get_any_parts( "TOW_CABLE" ) ) {
        return vpr.part_index();
    }
    return -1;
}

bool vehicle::has_tow_attached() const
{
    return ccb::domains::vehicles::kinematics::get_tow_part( *this ) != -1;
}

void ccb::domains::vehicles::kinematics::set_tow_directions( vehicle &veh_self )
{
    const int length = veh_self.mount_max.x() - veh_self.mount_min.x() + 1;
    const point_rel_ms mount_of_tow = veh_self.parts[ccb::domains::vehicles::kinematics::get_tow_part( veh_self )].mount;
    const point_rel_ms normalized_tow_mount = point_rel_ms( std::abs( mount_of_tow.x() -
        veh_self.mount_min.x() ),
        std::abs( mount_of_tow.y() - veh_self.mount_min.y() ) );
    if( length >= 3 ) {
        const int trisect = length / 3;
        if( normalized_tow_mount.x() <= trisect ) {
            veh_self.tow_data.tow_direction = TOW_BACK;
        } else if( normalized_tow_mount.x() > trisect && normalized_tow_mount.x() <= trisect * 2 ) {
            veh_self.tow_data.tow_direction = TOW_SIDE;
        } else {
            veh_self.tow_data.tow_direction = TOW_FRONT;
        }
    } else {
        // its a small vehicle, no danger if it flips around.
        veh_self.tow_data.tow_direction = TOW_FRONT;
    }
}

bool towing_data::set_towing( vehicle *tower_veh, vehicle *towed_veh )
{
    if( !towed_veh || !tower_veh ) {
        return false;
    }
    towed_veh->tow_data.towed_by = tower_veh;
    tower_veh->tow_data.towing = towed_veh;
    ccb::domains::vehicles::kinematics::set_tow_directions( *(tower_veh) );
    ccb::domains::vehicles::kinematics::set_tow_directions( *(towed_veh) );
    return true;
}

void ccb::domains::vehicles::kinematics::invalidate_towing( vehicle &veh_self,  map &here, bool first_vehicle, Character *remover )
{
    if( !veh_self.is_towing() && !veh_self.is_towed() ) {
        return;
    }
    const int tow_cable_idx = ccb::domains::vehicles::kinematics::get_tow_part( veh_self );
    if( first_vehicle ) {
        const bool first_veh_is_towing = veh_self.is_towing();
        vehicle *other_veh = first_veh_is_towing ? veh_self.tow_data.get_towed() :
                             veh_self.is_towed() ? veh_self.tow_data.get_towed_by() : nullptr;
        const int other_tow_cable_idx = other_veh ? ccb::domains::vehicles::kinematics::get_tow_part( *(other_veh) ) : -1;
        const tripoint_rel_ms other_tow_cable_mount = other_veh && other_tow_cable_idx > -1 ?
            other_veh->part( other_tow_cable_idx ).mount_pos3() : tripoint_rel_ms::zero;
        if( other_veh ) {
            ccb::domains::vehicles::kinematics::invalidate_towing( *(other_veh),  here );
        }
        if( tow_cable_idx > -1 ) {
            vehicle_part &vp = veh_self.parts[tow_cable_idx];
            item drop = ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp );
            drop.set_damage( 0 );
            tripoint_bub_ms drop_pos = veh_self.bub_part_pos( here, vp );
            ccb::domains::vehicles::topology::remove_part( veh_self,  vp );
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
        veh_self.tow_data.clear_towing();
    } else {
        if( tow_cable_idx > -1 ) {
            vehicle_part &vp = veh_self.parts[tow_cable_idx];
            ccb::domains::vehicles::topology::remove_part( veh_self,  vp );
        }
        veh_self.tow_data.clear_towing();
    }
}

// to be called on the towed vehicle
bool ccb::domains::vehicles::kinematics::tow_cable_too_far( const vehicle &veh_self )
{
    if( !veh_self.tow_data.get_towed_by() ) {
        debugmsg( "checking tow cable length on a vehicle that has no towing vehicle" );
        return false;
    }
    int index = ccb::domains::vehicles::kinematics::get_tow_part( veh_self );
    if( index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towing_point = veh_self.abs_part_pos( index );
    if( !veh_self.tow_data.get_towed_by()->tow_data.get_towed() ) {
        debugmsg( "vehicle %s has data for a towing vehicle, but that towing vehicle does not have %s listed as towed",
                  veh_self.disp_name(), veh_self.disp_name() );
        return false;
    }
    int other_index = ccb::domains::vehicles::kinematics::get_tow_part( *(veh_self.tow_data.get_towed_by()) );
    if( other_index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towed_point = veh_self.tow_data.get_towed_by()->abs_part_pos(
                                      other_index );
    if( towing_point == tripoint_abs_ms::zero || towed_point == tripoint_abs_ms::zero ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    return rl_dist( towing_point, towed_point ) >= 25;
}

// the towing cable only starts pulling at a certain distance between the vehicles
// to be called on the towing vehicle
bool ccb::domains::vehicles::kinematics::no_towing_slack( const vehicle &veh_self )
{
    if( !veh_self.tow_data.get_towed() ) {
        return false;
    }
    int index = ccb::domains::vehicles::kinematics::get_tow_part( veh_self );
    if( index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towing_point = veh_self.abs_part_pos( index );
    if( !veh_self.tow_data.get_towed()->tow_data.get_towed_by() ) {
        debugmsg( "vehicle %s has data for a towed vehicle, but that towed vehicle does not have %s listed as tower",
                  veh_self.disp_name(), veh_self.disp_name() );
        return false;
    }
    int other_index = ccb::domains::vehicles::kinematics::get_tow_part( *(veh_self.tow_data.get_towed()) );
    if( other_index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towed_point = veh_self.tow_data.get_towed()->abs_part_pos( other_index );
    if( towing_point == tripoint_abs_ms::zero || towed_point == tripoint_abs_ms::zero ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    return rl_dist( towing_point, towed_point ) >= 8;

}

std::optional < vpart_reference > ccb::domains::vehicles::topology::get_remote_part( const vehicle &veh_self,  map &here,
        const vehicle_part &vp_local )
{
    vehicle *veh = vehicle::find_vehicle( here, vp_local.target.second );
    // If the target vehicle is still there, ask it to remove its part
    if( veh != nullptr ) {
        const tripoint_abs_ms local_abs = veh_self.abs_part_pos( vp_local );
        for( const int remote_partnum : veh->loose_parts ) {
            if( veh->parts[remote_partnum].target.first == local_abs &&
                veh->parts[remote_partnum].info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
                return vpart_reference( *veh, remote_partnum );
            }
        }
    }
    return std::nullopt;
}

void ccb::domains::vehicles::topology::remove_remote_part( const vehicle &veh_self,  map &here, const vehicle_part &vp_local )
{
    const auto part = ccb::domains::vehicles::topology::get_remote_part( veh_self,  here, vp_local );
    if( part ) {
        ccb::domains::vehicles::topology::remove_part( part->vehicle(),  part->part() );
        // Rebuild vehicle cache to avoid creating an illusion of the remote car.
        ccb::domains::maps::rebuild_vehicle_level_caches( here );
    }
}

void ccb::domains::vehicles::topology::shed_loose_parts( vehicle &veh_self,  const trinary shed_cables, map *here, const tripoint_bub_ms *dst )
{
    if( ( here == nullptr && dst != nullptr ) || ( here != nullptr && dst == nullptr ) ) {
        debugmsg( "map and dst have to both be nullptr or both refer to a value" );
        return;
    }

    // remove_part rebuilds the loose_parts vector, so iterate over a copy to preserve
    // power transfer lines that still have some slack to them
    std::vector < int > lp = veh_self.loose_parts;
    for( const int elem : lp ) {
        vehicle_part &vp_loose = veh_self.part( elem );
        const vpart_info &vpi_loose = vp_loose.info();
        bool remove_remote = false;
        if( std::find( veh_self.loose_parts.begin(), veh_self.loose_parts.end(), elem ) == veh_self.loose_parts.end() ) {
            // part was removed elsewhere
            continue;
        }
        if( vpi_loose.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            if( shed_cables == trinary::NONE ) {
                // Skip cables if we're only calling shed_loose_parts to remove parts with UNMOUNT_ON_MOVE.
                continue;
            }
            tripoint_abs_ms vp_loose_dst = dst ? here->get_abs( *dst + vp_loose.precalc[1] ) : veh_self.abs_part_pos(
                                               vp_loose );
            const int distance = rl_dist( vp_loose_dst, vp_loose.target.first );
            const int max_dist = ccb::domains::items::max_link_length( vp_loose.get_base() );

            if( distance > max_dist || shed_cables == trinary::ALL ) {
                add_msg_if_player_sees( here != nullptr && here->world() != nullptr ? here->world() : veh_self.world(),
                                        veh_self.bub_part_pos( *here, vp_loose ), m_warning,
                                        _( "The %1$s's %2$s was detached!" ), veh_self.name, vp_loose.name( false ) );
                remove_remote = true;
            } else {
                // cable still has some slack to it, so update the remote part's target and continue.
                const auto remote = ccb::domains::vehicles::topology::get_remote_part( veh_self,  *here, vp_loose );
                if( remote ) {
                    remote->part().target.first = vp_loose_dst;
                    remote->part().target.second =  dst ? here->get_abs( *dst ) : veh_self.pos_abs();
                }
                continue;
            }
        }
        const item drop = ccb::domains::vehicles::topology::part_to_item( veh_self,  *here, vp_loose );
        if( !veh_self.magic ) {
            here->add_item_or_charges( veh_self.bub_part_pos( *here, vp_loose ), drop );
        }

        if( remove_remote ) {
            ccb::domains::vehicles::topology::remove_remote_part( veh_self,  *here, vp_loose );
        }
        ccb::domains::vehicles::topology::remove_part( veh_self,  vp_loose );
    }
}

void ccb::domains::vehicles::topology::unlink_cables( vehicle &veh_self,  map &here, const tripoint_rel_ms &mount, Character &remover,
                             bool unlink_items, bool unlink_tow_cables, bool unlink_power_cords )
{
    if( !unlink_items && !unlink_tow_cables && !unlink_power_cords ) {
        return;
    }
    for( const int index : veh_self.parts_at_relative( mount, true, false ) ) {
        vehicle_part &part = veh_self.parts[ index ];

        if( unlink_items && part.has_flag( vp_flag::linked_flag ) ) {
            part.remove_flag( vp_flag::linked_flag );
            part.last_disconnected = calendar::now( veh_self.world() );
            veh_self.linked_item_epower_this_turn = 0_W;
            remover.add_msg_if_player( _( "You detach items connected to the %s." ), part.name( false ) );
        }
        if( unlink_tow_cables && part.info().has_flag( "TOW_CABLE" ) ) {
            bool u_can_stash_tow = ccb::domains::character::can_stash( remover,  part.get_base() );
            ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here, true, &remover );
            if( u_can_stash_tow ) {
                remover.add_msg_if_player( _( "You detach the %s and take it." ), part.name( false ) );
            } else {
                remover.add_msg_if_player( _( "You detach the %s and drop it." ), part.name( false ) );
            }
        }
        if( unlink_power_cords && part.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            item drop = ccb::domains::vehicles::topology::part_to_item( veh_self,  here, part );
            bool u_can_stash = ccb::domains::character::can_stash( remover,  drop );
            if( !veh_self.magic && !drop.has_flag( flag_NO_DROP ) && remover.i_add_or_drop( drop ) ) {
                if( u_can_stash ) {
                    remover.add_msg_if_player( _( "You detach the %s and take it." ), drop.type_name() );
                } else {
                    remover.add_msg_if_player( _( "You detach the %s and drop it." ), drop.type_name() );
                }
            } else {
                remover.add_msg_if_player( _( "You detached the %s." ), drop.type_name() );
            }
            ccb::domains::vehicles::topology::remove_remote_part( veh_self,  here, part );
            ccb::domains::vehicles::topology::remove_part( veh_self,  part );
        }
    }
}
