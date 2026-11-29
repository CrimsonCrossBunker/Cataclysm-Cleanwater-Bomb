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

#include "avatar.h"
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
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"

using namespace ccb::internal::vehicle_split;

static const vpart_id vpart_power_cord( "power_cord" );
static const int MAX_WIRE_VEHICLE_SIZE = 24;

bool vehicle::is_appliance() const
{
    return has_tag( flag_APPLIANCE );
}

std::vector<vehicle::rackable_vehicle> vehicle::find_vehicles_to_rack( map *here, int rack ) const
{
    std::vector<rackable_vehicle> rackables;
    for( const std::vector<int> &maybe_rack : find_lines_of_parts( rack, "BIKE_RACK_VEH" ) ) {
        std::vector<int> filtered_rack; // only empty racks
        std::copy_if( maybe_rack.begin(), maybe_rack.end(), std::back_inserter( filtered_rack ),
        [&]( const int &p ) {
            return !parts[p].has_flag( vp_flag::carrying_flag );
        } );

        for( const point &offset : four_cardinal_directions ) {
            vehicle *veh_matched = nullptr;
            std::set<tripoint_bub_ms> parts_matched;
            for( const int &rack_part : filtered_rack ) {
                const tripoint_bub_ms search_pos = bub_part_pos( *here, rack_part ) + offset;
                const optional_vpart_position ovp = here->veh_at( search_pos );
                if( !ovp || &ovp->vehicle() == this || ovp->vehicle().is_appliance() ) {
                    continue;
                }
                vehicle *const test_veh = &ovp->vehicle();
                if( test_veh != veh_matched ) { // previous vehicle ended, start gathering parts of new one
                    veh_matched = test_veh;
                    parts_matched.clear();
                }
                parts_matched.insert( search_pos );

                std::set<tripoint_bub_ms> test_veh_points;
                for( const vpart_reference &vpr : test_veh->get_all_parts() ) {
                    if( !vpr.part().removed && !vpr.part().is_fake ) {
                        test_veh_points.insert( vpr.pos_bub( *here ) );
                    }
                }

                // racking is valid when all vehicle parts are exactly 1 tile offset from each free rack part
                // not handled: could be multiple racks that can accept same vehicle,
                // ( for example U shaped where the prongs each have rack )
                if( parts_matched == test_veh_points ) {
                    const bool already_inserted = std::any_of( rackables.begin(), rackables.end(),
                    [test_veh]( const rackable_vehicle & r ) {
                        return r.veh == test_veh;
                    } );
                    if( !already_inserted ) {
                        rackables.push_back( { test_veh->name, test_veh, filtered_rack } );
                    }
                }
            }
        }
    }
    return rackables;
}

std::vector<vehicle::unrackable_vehicle> vehicle::find_vehicles_to_unrack( int rack,
        bool only_healthy ) const
{
    std::vector<unrackable_vehicle> unrackables;
    for( const std::vector<int> &rack_parts : find_lines_of_parts( rack, "BIKE_RACK_VEH",
            only_healthy ) ) {
        unrackable_vehicle unrackable;

        // a racked vehicle is "finished" by collecting all of its carried parts and carrying racks
        // involved, if any parts have been collected add them to the lists and clear the temporary
        // variables for the next carried vehicle
        const auto commit_vehicle = [&]() {
            if( unrackable.racks.empty() ) {
                return; // not valid unrackable
            }

            // 2 results with the same name either indicate a bug or this rack is a "corner" that scanned
            // the vehicle twice: once on the correct axis and once on the wrong axis resulting in a 1 tile
            // slice see #47374 for more details. Keep the longest of the two "slices".
            const auto same_name = std::find_if( unrackables.begin(), unrackables.end(),
            [name = unrackable.name]( const unrackable_vehicle & v ) {
                return v.name == name;
            } );
            if( same_name != unrackables.end() ) {
                if( same_name->racks.size() < unrackable.racks.size() ) {
                    *same_name = unrackable;
                }
            } else {
                unrackables.push_back( unrackable );
            }

            unrackable.racks.clear();
            unrackable.parts.clear();
            unrackable.name.clear();
        };

        for( const int &rack_part : rack_parts ) {
            const vehicle_part &vp_rack = this->part( rack_part );
            if( !vp_rack.has_flag( vp_flag::carrying_flag ) ) {
                commit_vehicle();
                continue;
            }
            for( const point &offset : four_cardinal_directions ) {
                const std::vector<int> near_parts = parts_at_relative( vp_rack.mount_pos3() + offset, false );
                if( near_parts.empty() ) {
                    continue;
                }
                const vehicle_part &vp_near = parts[ near_parts[ 0 ] ];
                if( !vp_near.has_flag( vp_flag::carried_flag ) ) {
                    continue;
                }
                // if carried_name is different we have 2 separate vehicles racked on same
                // rack, commit what we have and reset variables to start collecting parts
                // and racks for next carried vehicle.
                if( vp_near.carried_name() != unrackable.name ) {
                    commit_vehicle();
                    unrackable.name = vp_near.carried_name();
                }
                for( const int &carried_part : near_parts ) {
                    unrackable.parts.push_back( carried_part );
                }
                unrackable.racks.push_back( rack_part );
                break; // found parts carried by this rack, bail out from search early
            }
        }

        commit_vehicle();
    }

    // collect total number of parts for each racked vehicle
    std::map<std::string, size_t> racked_parts_per_veh;
    for( const vehicle_part &vp : real_parts() ) {
        racked_parts_per_veh[vp.carried_name()]++;
    }
    // filter out not vehicles not fully "located" on the given rack (corner-scanned)
    unrackables.erase( std::remove_if( unrackables.begin(), unrackables.end(),
    [&racked_parts_per_veh]( const unrackable_vehicle & unrackable ) {
        return unrackable.parts.size() != racked_parts_per_veh[unrackable.name];
    } ), unrackables.end() );

    return unrackables;
}

bool vehicle::merge_rackable_vehicle( map *here, vehicle *carry_veh,
                                      const std::vector<int> &rack_parts )
{
    for( const vpart_reference &vpr : this->get_any_parts( "BIKE_RACK_VEH" ) ) {
        const auto unrackables = find_vehicles_to_unrack( vpr.part_index() );
        for( const unrackable_vehicle &unrackable : unrackables ) {
            if( unrackable.name == carry_veh->name ) {
                debugmsg( "vehicle named %s is already racked on this vehicle", unrackable.name );
                return false;
            }
        }
    }

    // Mapping between the old vehicle and new vehicle mounting points
    struct mapping {
        // All the parts attached to this mounting point
        std::vector<int> carry_parts_here;

        // the index where the racking part is on the vehicle with the rack
        int rack_part = 0;

        // the mount point we are going to add to the vehicle with the rack
        point_rel_ms carry_mount;

        // the mount point on the old vehicle (carry_veh) that will be destroyed
        point_rel_ms old_mount;
    };
    remove_fake_parts( *here, /* cleanup = */ false );
    invalidate_towing( *here, true );
    // By structs, we mean all the parts of the carry vehicle that are at the structure location
    // of the vehicle (i.e. frames)
    std::vector<int> carry_veh_structs = carry_veh->all_parts_at_location( vpart_location_structure );
    std::vector<mapping> carry_data;
    carry_data.reserve( carry_veh_structs.size() );

    units::angle relative_dir = normalize( carry_veh->face.dir() - face.dir() );
    units::angle relative_180 = units::fmod( relative_dir, 180_degrees );
    units::angle face_dir_180 = normalize( face.dir(), 180_degrees );

    // if the carrier is skewed N/S and the carried vehicle isn't aligned with
    // the carrier, force the carried vehicle to be at a right angle
    if( face_dir_180 >= 45_degrees && face_dir_180 <= 135_degrees ) {
        if( relative_180 >= 45_degrees && relative_180 <= 135_degrees ) {
            if( relative_dir < 180_degrees ) {
                relative_dir = 90_degrees;
            } else {
                relative_dir = 270_degrees;
            }
        }
    }

    // We look at each of the structure parts (mount points, i.e. frames) for the
    // carry vehicle and then find a rack part adjacent to it. If we don't find a rack part,
    // then we can't merge.
    bool found_all_parts = true;
    for( const int &carry_part : carry_veh_structs ) {

        // The current position on the original vehicle for this part
        tripoint_abs_ms carry_pos = carry_veh->abs_part_pos( carry_part );

        bool merged_part = false;
        for( int rack_part : rack_parts ) {
            size_t j = 0;
            // There's no mathematical transform from bubble coordinates to vehicle mount, so search for the
            // carry part in bubble coordinates after translating
            point_rel_ms carry_mount;
            for( const point &offset : four_cardinal_directions ) {
                carry_mount = parts[ rack_part ].mount + offset;
                tripoint_abs_ms possible_pos = mount_to_tripoint_abs( carry_mount );
                if( possible_pos == carry_pos ) {
                    break;
                }
                ++j;
            }

            // We checked the adjacent points from the mounting rack and managed
            // to find the current structure part were looking for nearby. If the part was not
            // near this particular rack, we would look at each in the list of rack_parts
            const bool carry_part_next_to_this_rack = j < four_adjacent_offsets.size();
            if( carry_part_next_to_this_rack ) {
                mapping carry_map;
                point_rel_ms old_mount = carry_veh->parts[ carry_part ].mount;
                carry_map.carry_parts_here = carry_veh->parts_at_relative( old_mount, true );
                carry_map.rack_part = rack_part;
                carry_map.carry_mount = carry_mount;
                carry_map.old_mount = old_mount;
                carry_data.push_back( carry_map );
                merged_part = true;
                break;
            }
        }

        // We checked all the racks and could not find a place for this structure part.
        if( !merged_part ) {
            found_all_parts = false;
            break;
        }
    }

    // Now that we have mapped all the parts of the carry vehicle to the vehicle with the rack
    // we can go ahead and merge
    if( found_all_parts ) {
        decltype( loot_zones ) new_zones;
        for( const mapping &carry_map : carry_data ) {
            for( const int &carry_part : carry_map.carry_parts_here ) {
                parts.push_back( carry_veh->parts[ carry_part ] );
                vehicle_part &carried_part = parts.back();
                carried_part.mount = carry_map.carry_mount;
                carried_part.carried_stack.push( {
                    tripoint_rel_ms( carry_map.old_mount.x(), carry_map.old_mount.y(), 0 ),
                    relative_dir,
                    carry_veh->name
                } );
                carried_part.enabled = false;
                carried_part.set_flag( vp_flag::carried_flag );
                //give each carried part a tracked_flag so that we can re-enable overmap tracking on unloading if necessary
                if( carry_veh->tracking_on ) {
                    carried_part.set_flag( vp_flag::tracked_flag );
                }

                if( carried_part.has_flag( vp_flag::passenger_flag ) ) {
                    carried_part.remove_flag( vp_flag::passenger_flag );
                    carried_part.passenger_id = character_id();
                }

                parts[ carry_map.rack_part ].set_flag( vp_flag::carrying_flag );
            }

            const auto zones_on_point = carry_veh->loot_zones.equal_range(
                                            tripoint_rel_ms( carry_map.old_mount, 0 ) );
            for( auto it = zones_on_point.first; it != zones_on_point.second; ++it ) {
                zone_data zone = it->second;
                zone.set_vehicle_owner( *carry_veh );
                new_zones.emplace( tripoint_rel_ms( carry_map.carry_mount, 0 ), zone );
            }
        }

        for( auto &new_zone : new_zones ) {
            zone_manager::get_manager().create_vehicle_loot_zone(
                *this, new_zone.first, new_zone.second, here );
        }

        // Now that we've added zones to this vehicle, we need to make sure their positions
        // update when we next interact with them
        zones_dirty = true;
        remove_fake_parts( *here,  /* cleanup = */ true );
        refresh( );

        //~ %1$s is the vehicle being loaded onto the bicycle rack
        add_msg( _( "You load the %1$s on the rack." ), carry_veh->name );
        here->destroy_vehicle( carry_veh );
        here->dirty_vehicle_list.insert( this );
        here->set_transparency_cache_dirty( sm_pos.z() );
        here->set_seen_cache_dirty( tripoint_bub_ms::zero );
        here->invalidate_map_cache( here->get_abs_sub().z() );
        ccb::domains::maps::rebuild_vehicle_level_caches( *(here) );
    } else {
        //~ %1$s is the vehicle being loaded onto the bicycle rack
        add_msg( m_bad, _( "You can't get the %1$s on the rack." ), carry_veh->name );
    }
    return found_all_parts;
}

bool vehicle::merge_vehicle_parts( map *here, vehicle *veh )
{
    // Detach while the original parts are still available to map cleanup.
    std::unique_ptr<vehicle> source = ccb::domains::maps::detach_vehicle( *(here),  veh );
    if( !source ) {
        return false;
    }
    for( vehicle_part &part : source->parts ) {
        if( part.is_fake || part.removed ) {
            continue;
        }
        if( part.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            // Disconnect cables that are attached between the merging vehicles.
            // Delete power cords, drop extension cords on the ground.
            item drop = source->part_to_item( *here, part );
            if( ccb::domains::items::link( drop ).t_veh.get() == this ) {
                if( !source->magic && part.info().id != vpart_power_cord ) {
                    const tripoint_bub_ms drop_pos = source->bub_part_pos( *here, part );
                    ccb::domains::items::reset_link( drop,  false, nullptr, -1, true, drop_pos );
                    here->add_item_or_charges( drop_pos, drop );
                }
                source->remove_remote_part( *here, part );
                continue;
            }
        }
        const point_abs_ms part_loc = source->mount_to_tripoint_abs( part.mount ).xy();

        remove_fake_parts( *here );
        parts.push_back( std::move( part ) );
        parts.back().mount = part_loc - pos_abs().xy();

        refresh( );
    }

    ccb::domains::maps::rebuild_vehicle_level_caches( *(here) );

    return true;
}

bool vehicle::merge_appliance_into_grid( map *here, vehicle &veh_target )
{
    if( &veh_target == this ) {
        return false;
    }
    // Release grips on either grid before changing part mounts and vehicle identities.
    const auto release_grab = [&]( Character & who ) {
        if( who.get_grab_type() != object_type::VEHICLE ) {
            return;
        }
        const auto grabbed = here->veh_at( who.pos_bub( *here ) + who.body_state().grab_point );
        if( grabbed && ( &grabbed->vehicle() == this || &grabbed->vehicle() == &veh_target ) ) {
            who.add_msg_if_player( _( "You release the %s." ), grabbed->vehicle().name );
            who.grab( object_type::NONE );
        }
    };
    release_grab( get_avatar() );
    for( npc &who : g->all_npcs() ) {
        if( ccb::domains::character::is_player_controlled( who ) ) {
            release_grab( who );
        }
    }
    //Reset both grid turn_dir to prevent rotation on merge
    turn_dir = 0_degrees;
    veh_target.turn_dir = 0_degrees;

    // Ensure both vehicles have the correct position and a part at 0,0. get_bounding_box will update precalcs.
    shift_if_needed( *here );
    pos -= pivot_anchor[0];
    veh_target.shift_if_needed( *here );
    veh_target.pos -= veh_target.pivot_anchor[0];

    bounding_box vehicle_box = get_bounding_box( false, true );
    bounding_box target_vehicle_box = veh_target.get_bounding_box( false, true );
    const tripoint_bub_ms veh_pos = pos_bub( *here );
    const tripoint_bub_ms target_pos = veh_target.pos_bub( *here );
    const point_bub_ms min = { std::min( veh_pos.x() + vehicle_box.p1.x(), target_pos.x() + target_vehicle_box.p1.x() ),
                               std::min( veh_pos.y() + vehicle_box.p1.y(), target_pos.y() + target_vehicle_box.p1.y() )
                             };
    const point_bub_ms max = { std::max( veh_pos.x() + vehicle_box.p1.x(), target_pos.x() + target_vehicle_box.p1.x() ),
                               std::max( veh_pos.y() + vehicle_box.p1.y(), target_pos.y() + target_vehicle_box.p1.y() )
                             };
    point_rel_ms size;
    size.x() = std::abs( ( max - min ).x() ) + 1;
    size.y() = std::abs( ( max - min ).y() ) + 1;

    //Make sure the resulting vehicle would not be too large
    if( size.x() <= MAX_WIRE_VEHICLE_SIZE && size.y() <= MAX_WIRE_VEHICLE_SIZE ) {
        // Find all item connections to the merging network so they can be updated after merge.
        std::vector<item_reference> network_connections = ccb::domains::maps::item_network_connections( *(here),  &veh_target );
        tripoint_bub_ms old_grid_reference{veh_target.pos_bub( *here )};
        if( !merge_vehicle_parts( here, &veh_target ) ) {
            debugmsg( "failed to merge vehicle parts" );
        } else {
            // Redirect existing connections to the same port on the merged grid.
            for( const item_reference &item_ref : network_connections ) {
                if( item_ref.item_ref ) {
                    item::link_data &link = ccb::domains::items::link( *(item_ref.item_ref) );
                    link.t_mount += old_grid_reference - pos_bub( *here );
                    link.t_veh = get_safe_reference();
                    link.t_abs_pos = pos_abs();
                }
            }

            //Keep wall wiring sections from losing their flag
            //A grid with only wires needs this flag to count as a powergrid
            //But it's not a problem if a grid without any has this flag, thus we can add it without issue
            add_tag( flag_WIRING );
            name = power_grid_name.translated();
            return true;
        }
    } else {
        add_msg( m_bad, _( "Can't merge into %s, the resulting grid would be too big." ), veh_target.name );
    }
    return false;
}

bool vehicle::can_separate_from_grid( const point_rel_ms &mount ) const
{
    for( const int index : parts_at_relative( mount, true ) ) {
        const vehicle_part &part = this->part( index );
        if( part.has_flag( vp_flag::linked_flag ) || part.info().has_flag( "TOW_CABLE" ) ) {
            return false;
        }
    }
    return true;
}

void vehicle::separate_from_grid( map &here, const point_rel_ms &mount, Character &who )
{
    // Disconnect items and power cords
    unlink_cables( here, mount, who, true, true, true );
    part_removal_cleanup( here );
    if( part_count() <= 1 ) {
        // No need to split the power grid up.
        return;
    }

    // Split the target part away from the power grid.
    const int idx = part_displayed_at( mount, true );
    if( idx == -1 ) {
        debugmsg( "no part at mount point %s", mount.to_string() );
        return;
    }
    const std::string part_name = part( idx ).name();
    std::vector<std::vector<int>> split_indices( { { idx } } );
    const std::vector<vehicle *> null_vehicles( 2, nullptr );
    const std::vector<std::vector<point_rel_ms>> null_mounts( 2, std::vector<point_rel_ms>() );
    if( !split_vehicles( here, split_indices, null_vehicles, null_mounts ) ) {
        debugmsg( "unable to split %s from power grid", part( idx ).name( false ) );
        return;
    }

    // Split again if removing the target part separated the power grid into multiple sections.
    find_and_split_vehicles( here, {} );

    // Ensure the position, pivot, and precalc points are up-to-date.
    shift_if_needed( here );
    pos -= pivot_anchor[0];
    precalc_mounts( 0, turn_dir, point_rel_ms::zero );

    who.add_msg_player_or_npc( _( "You separate the %s from the power grid" ),
                               _( "<npcname> separates the %s from the power grid" ), part_name );

    part_removal_cleanup( here );
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
}

bool vehicle::is_powergrid() const
{
    if( !has_tag( flag_APPLIANCE ) ) {
        return false;
    }

    return  !solar_panels.empty() || !reactors.empty() || !wind_turbines.empty() ||
            !water_wheels.empty() || !alternators.empty() || !batteries.empty() || has_tag( flag_WIRING );
}

bool vehicle::remove_carried_vehicle( map &here, const std::vector<int> &carried_parts,
                                      const std::vector<int> &racks )
{
    if( carried_parts.empty() || racks.empty() ) {
        return false;
    }
    std::optional<vehicle_part::carried_part_data> carried_pivot;
    tripoint_bub_ms pivot_pos;
    for( int carried_part : carried_parts ) {
        const auto &carried_stack = parts[carried_part].carried_stack;
        // pivot is the stack that has zeroed mount point, only it has valid axis set
        if( !carried_stack.empty() && carried_stack.top().mount == tripoint_rel_ms::zero ) {
            carried_pivot = carried_stack.top();
            pivot_pos = bub_part_pos( here, carried_part );
            break;
        }
    }
    if( !carried_pivot.has_value() ) {
        debugmsg( "unracking failed: couldn't find pivot of carried vehicle" );
        return false;
    }
    units::angle new_dir = normalize( carried_pivot->face_dir + face.dir() );
    units::angle host_dir = normalize( face.dir(), 180_degrees );
    // if the host is skewed N/S, and the carried vehicle is going to come at an angle,
    // force it to east/west instead
    if( host_dir >= 45_degrees && host_dir <= 135_degrees ) {
        if( new_dir <= 45_degrees || new_dir >= 315_degrees ) {
            new_dir = 0_degrees;
        } else if( new_dir >= 135_degrees && new_dir <= 225_degrees ) {
            new_dir = 180_degrees;
        }
    }
    vehicle *new_vehicle = here.add_vehicle( vehicle_prototype_none, pivot_pos, new_dir );
    if( new_vehicle == nullptr ) {
        add_msg_debug( debugmode::DF_VEHICLE, "Unable to unload bike rack, host face %d, new_dir %d!",
                       to_degrees( face.dir() ), to_degrees( new_dir ) );
        return false;
    }

    std::vector<point_rel_ms> new_mounts;
    new_vehicle->name = carried_pivot->veh_name;
    new_vehicle->owner = owner;
    new_vehicle->old_owner = old_owner;
    for( int carried_part : carried_parts ) {
        const vehicle_part &pt = parts[carried_part];
        tripoint_rel_ms mount;
        if( !pt.carried_stack.empty() ) {
            mount = pt.carried_stack.top().mount;
        } else {
            // FIX #28712; if we get here it means that a part was added to the bike while the latter was a carried vehicle.
            // This part didn't get a carry_names because those are assigned when the carried vehicle is loaded.
            // We can't be sure to which vehicle it really belongs to, so it will be detached from the vehicle.
            // We can at least inform the player that there's something wrong.
            add_msg( m_warning,
                     _( "A part of the vehicle ('%s') has no containing vehicle's name.  It will be detached from the %s vehicle." ),
                     pt.name(),  new_vehicle->name );

            // check if any other parts at the same location have a valid carry name so we can still have a valid mount location.
            for( const int &local_part : parts_at_relative( pt.mount_pos3(), true ) ) {
                if( !parts[local_part].carried_stack.empty() ) {
                    mount = parts[local_part].carried_stack.top().mount;
                    break;
                }
            }
        }
        new_mounts.push_back( mount.xy() );
    }

    for( const int &rack_part : racks ) {
        parts[rack_part].remove_flag( vp_flag::carrying_flag );
        parts[rack_part].remove_flag( vp_flag::tracked_flag );
    }
    if( split_vehicles( here, { carried_parts }, { new_vehicle }, { new_mounts } ) ) {
        //~ %s is the vehicle being loaded onto the bicycle rack
        add_msg( _( "The %s is being unloaded from the bike rack." ), new_vehicle->name );
        bool tracked_parts = false; // if any of the unracked vehicle parts carry a tracked_flag
        for( vehicle_part &part : new_vehicle->parts ) {
            tracked_parts |= part.has_flag( vp_flag::tracked_flag );

            if( part.carried_stack.empty() ) {
                // note: we get here if the part was added while the vehicle was carried / mounted.
                // This is not expected, still try to remove the carried flag, if any.
                debugmsg( "unracked vehicle part had no carried flag, this is an invalid state" );
                part.remove_flag( vp_flag::carried_flag );
                part.remove_flag( vp_flag::tracked_flag );
            } else {
                part.carried_stack.pop();
                if( part.carried_stack.empty() ) {
                    part.remove_flag( vp_flag::carried_flag );
                    part.remove_flag( vp_flag::tracked_flag );
                }
            }
        }
        if( tracked_parts ) {
            new_vehicle->toggle_tracking();
        }
        here.dirty_vehicle_list.insert( this );
        part_removal_cleanup( here );
        new_vehicle->enable_refresh();
        for( const int p : new_vehicle->engines ) {
            vehicle_part &vp = new_vehicle->parts[p];
            vp.enabled = !vp.is_broken();
        }
        here.invalidate_map_cache( here.get_abs_sub().z() );
        ccb::domains::maps::rebuild_vehicle_level_caches( here );
        return true;
    } else {
        for( const int &rack_part : racks ) {
            parts[rack_part].set_flag( vp_flag::carrying_flag );
            parts[rack_part].set_flag( vp_flag::tracked_flag );
        }
        //~ %s is the vehicle being loaded onto the bicycle rack
        add_msg( m_bad, _( "You can't unload the %s from the bike rack." ), new_vehicle->name );
        return false;
    }
}
