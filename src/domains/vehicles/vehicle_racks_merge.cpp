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
#include "sim/world/world_runtime.h"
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
#include "domains/character/player_control.h"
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

std::vector<vehicle::rackable_vehicle> ccb::domains::vehicles::topology::find_vehicles_to_rack( const vehicle &veh_self,  map *here, int rack )
{
    std::vector<vehicle::rackable_vehicle> rackables;
    for( const std::vector<int> &maybe_rack : ccb::domains::vehicles::topology::find_lines_of_parts( veh_self,  rack, "BIKE_RACK_VEH" ) ) {
        std::vector<int> filtered_rack; // only empty racks
        std::copy_if( maybe_rack.begin(), maybe_rack.end(), std::back_inserter( filtered_rack ),
        [&]( const int &p ) {
            return !veh_self.parts[p].has_flag( vp_flag::carrying_flag );
        } );

        for( const point &offset : four_cardinal_directions ) {
            vehicle *veh_matched = nullptr;
            std::set<tripoint_bub_ms> parts_matched;
            for( const int &rack_part : filtered_rack ) {
                const tripoint_bub_ms search_pos = veh_self.bub_part_pos( *here, rack_part ) + offset;
                const optional_vpart_position ovp = here->veh_at( search_pos );
                if( !ovp || &ovp->vehicle() == (&veh_self) || ovp->vehicle().is_appliance() ) {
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
                    [test_veh]( const vehicle::rackable_vehicle & r ) {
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

std::vector<vehicle::unrackable_vehicle> ccb::domains::vehicles::topology::find_vehicles_to_unrack( const vehicle &veh_self,  int rack,
        bool only_healthy )
{
    std::vector<vehicle::unrackable_vehicle> unrackables;
    for( const std::vector<int> &rack_parts : ccb::domains::vehicles::topology::find_lines_of_parts( veh_self,  rack, "BIKE_RACK_VEH",
            only_healthy ) ) {
        vehicle::unrackable_vehicle unrackable;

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
            [name = unrackable.name]( const vehicle::unrackable_vehicle & v ) {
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
            const vehicle_part &vp_rack = veh_self.part( rack_part );
            if( !vp_rack.has_flag( vp_flag::carrying_flag ) ) {
                commit_vehicle();
                continue;
            }
            for( const point &offset : four_cardinal_directions ) {
                const std::vector<int> near_parts = veh_self.parts_at_relative( vp_rack.mount_pos3() + offset, false );
                if( near_parts.empty() ) {
                    continue;
                }
                const vehicle_part &vp_near = veh_self.parts[ near_parts[ 0 ] ];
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
    for( const vehicle_part &vp : veh_self.real_parts() ) {
        racked_parts_per_veh[vp.carried_name()]++;
    }
    // filter out not vehicles not fully "located" on the given rack (corner-scanned)
    unrackables.erase( std::remove_if( unrackables.begin(), unrackables.end(),
    [&racked_parts_per_veh]( const vehicle::unrackable_vehicle & unrackable ) {
        return unrackable.parts.size() != racked_parts_per_veh[unrackable.name];
    } ), unrackables.end() );

    return unrackables;
}

namespace
{

struct rack_part_mapping {
    std::vector<int> carry_parts_here;
    int rack_part = 0;
    point_rel_ms carry_mount;
    point_rel_ms old_mount;
};

bool map_rackable_vehicle_parts( vehicle &veh_self, vehicle *carry_veh,
                                 const std::vector<int> &rack_parts,
                                 std::vector<rack_part_mapping> &carry_data )
{
    std::vector<int> carry_veh_structs = carry_veh->all_parts_at_location( vpart_location_structure );
    carry_data.reserve( carry_veh_structs.size() );
    for( const int &carry_part : carry_veh_structs ) {
        const tripoint_abs_ms carry_pos = carry_veh->abs_part_pos( carry_part );
        bool merged_part = false;
        for( int rack_part : rack_parts ) {
            size_t j = 0;
            point_rel_ms carry_mount;
            for( const point &offset : four_cardinal_directions ) {
                carry_mount = veh_self.parts[rack_part].mount + offset;
                if( ccb::domains::vehicles::topology::mount_to_tripoint_abs( veh_self, carry_mount ) ==
                    carry_pos ) {
                    break;
                }
                ++j;
            }
            if( j < four_adjacent_offsets.size() ) {
                rack_part_mapping carry_map;
                const point_rel_ms old_mount = carry_veh->parts[carry_part].mount;
                carry_map.carry_parts_here = carry_veh->parts_at_relative( old_mount, true );
                carry_map.rack_part = rack_part;
                carry_map.carry_mount = carry_mount;
                carry_map.old_mount = old_mount;
                carry_data.push_back( std::move( carry_map ) );
                merged_part = true;
                break;
            }
        }
        if( !merged_part ) {
            return false;
        }
    }
    return true;
}

void apply_rackable_vehicle_merge( vehicle &veh_self, map *here, vehicle *carry_veh,
                                   const std::vector<rack_part_mapping> &carry_data,
                                   units::angle relative_dir )
{
    decltype( veh_self.loot_zones ) new_zones;
    for( const rack_part_mapping &carry_map : carry_data ) {
        for( const int &carry_part : carry_map.carry_parts_here ) {
            veh_self.parts.push_back( carry_veh->parts[carry_part] );
            vehicle_part &carried_part = veh_self.parts.back();
            carried_part.mount = carry_map.carry_mount;
            carried_part.carried_stack.push( {
                tripoint_rel_ms( carry_map.old_mount.x(), carry_map.old_mount.y(), 0 ),
                relative_dir,
                carry_veh->name
            } );
            carried_part.enabled = false;
            carried_part.set_flag( vp_flag::carried_flag );
            if( carry_veh->tracking_on ) {
                carried_part.set_flag( vp_flag::tracked_flag );
            }
            if( carried_part.has_flag( vp_flag::passenger_flag ) ) {
                carried_part.remove_flag( vp_flag::passenger_flag );
                carried_part.passenger_id = character_id();
            }
            veh_self.parts[carry_map.rack_part].set_flag( vp_flag::carrying_flag );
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
        if( veh_self.world() != nullptr && veh_self.world()->zones() != nullptr ) {
            veh_self.world()->zones()->create_vehicle_loot_zone(
                veh_self, new_zone.first, new_zone.second, here );
        }
    }
    veh_self.zones_dirty = true;
    ccb::domains::vehicles::topology::remove_fake_parts( veh_self, *here, /* cleanup = */ true );
    veh_self.refresh();
    //~ %1$s is the vehicle being loaded onto the bicycle rack
    ccb::sim::messages::push( ( here != nullptr ? here->world() : nullptr ),
                              _( "You load the %1$s on the rack." ), carry_veh->name );
    here->destroy_vehicle( carry_veh );
    here->dirty_vehicle_list.insert( &veh_self );
    here->set_transparency_cache_dirty( veh_self.sm_pos.z() );
    here->set_seen_cache_dirty( tripoint_bub_ms::zero );
    here->invalidate_map_cache( here->get_abs_sub().z() );
    ccb::domains::maps::rebuild_vehicle_level_caches( *here );
}

} // namespace

bool ccb::domains::vehicles::topology::merge_rackable_vehicle( vehicle &veh_self, map *here,
        vehicle *carry_veh, const std::vector<int> &rack_parts )
{
    for( const vpart_reference &vpr : veh_self.get_any_parts( "BIKE_RACK_VEH" ) ) {
        const auto unrackables = ccb::domains::vehicles::topology::find_vehicles_to_unrack( veh_self,
                                 vpr.part_index() );
        for( const vehicle::unrackable_vehicle &unrackable : unrackables ) {
            if( unrackable.name == carry_veh->name ) {
                debugmsg( "vehicle named %s is already racked on this vehicle", unrackable.name );
                return false;
            }
        }
    }

    ccb::domains::vehicles::topology::remove_fake_parts( veh_self, *here, /* cleanup = */ false );
    ccb::domains::vehicles::kinematics::invalidate_towing( veh_self, *here, true );

    units::angle relative_dir = normalize( carry_veh->face.dir() - veh_self.face.dir() );
    units::angle relative_180 = units::fmod( relative_dir, 180_degrees );
    units::angle face_dir_180 = normalize( veh_self.face.dir(), 180_degrees );
    if( face_dir_180 >= 45_degrees && face_dir_180 <= 135_degrees ) {
        if( relative_180 >= 45_degrees && relative_180 <= 135_degrees ) {
            relative_dir = relative_dir < 180_degrees ? 90_degrees : 270_degrees;
        }
    }

    std::vector<rack_part_mapping> carry_data;
    const bool found_all_parts = map_rackable_vehicle_parts( veh_self, carry_veh, rack_parts,
                                 carry_data );
    if( found_all_parts ) {
        apply_rackable_vehicle_merge( veh_self, here, carry_veh, carry_data, relative_dir );
    } else {
        //~ %1$s is the vehicle being loaded onto the bicycle rack
        ccb::sim::messages::push( ( here != nullptr ? here->world() : nullptr ),  m_bad,
                                  _( "You can't get the %1$s on the rack." ), carry_veh->name );
    }
    return found_all_parts;
}

bool ccb::domains::vehicles::topology::merge_vehicle_parts( vehicle &veh_self,  map *here, vehicle *veh )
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
            item drop = ccb::domains::vehicles::topology::part_to_item( *(source),  *here, part );
            if( ccb::domains::items::link( drop ).t_veh.get() == (&veh_self) ) {
                if( !source->magic && part.info().id != vpart_power_cord ) {
                    const tripoint_bub_ms drop_pos = source->bub_part_pos( *here, part );
                    ccb::domains::items::reset_link( drop,  false, nullptr, -1, true, drop_pos );
                    here->add_item_or_charges( drop_pos, drop );
                }
                ccb::domains::vehicles::topology::remove_remote_part( *(source),  *here, part );
                continue;
            }
        }
        const point_abs_ms part_loc = ccb::domains::vehicles::topology::mount_to_tripoint_abs( *(source),  part.mount ).xy();

        ccb::domains::vehicles::topology::remove_fake_parts( veh_self,  *here );
        veh_self.parts.push_back( std::move( part ) );
        veh_self.parts.back().mount = part_loc - veh_self.pos_abs().xy();

        veh_self.refresh( );
    }

    ccb::domains::maps::rebuild_vehicle_level_caches( *(here) );

    return true;
}

bool ccb::domains::vehicles::topology::merge_appliance_into_grid( vehicle &veh_self,  map *here, vehicle &veh_target )
{
    if( &veh_target == (&veh_self) ) {
        return false;
    }
    // Release grips on either grid before changing part mounts and vehicle identities.
    const auto release_grab = [&]( Character & who ) {
        if( who.get_grab_type() != object_type::VEHICLE ) {
            return;
        }
        const auto grabbed = here->veh_at( who.pos_bub( *here ) + who.body_state().grab_point );
        if( grabbed && ( &grabbed->vehicle() == (&veh_self) || &grabbed->vehicle() == &veh_target ) ) {
            who.add_msg_if_player( _( "You release the %s." ), grabbed->vehicle().name );
            who.grab( object_type::NONE );
        }
    };
    if( Character *const u = veh_self.world() != nullptr ? veh_self.world()->primary_avatar() :
                          ( here != nullptr && here->world() != nullptr ? here->world()->primary_avatar() : nullptr ) ) {
        release_grab( *u );
    }
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            ( here != nullptr ? here->world() : nullptr );
    if( wr != nullptr && wr->creatures() != nullptr ) {
        for( npc &who : wr->creatures()->all_npcs() ) {
            const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : wr;
            if( rt != nullptr && rt->controls() != nullptr ?
                rt->controls()->controlled( who ) : who.has_native_player_control() ) {
                release_grab( who );
            }
        }
    }
    //Reset both grid turn_dir to prevent rotation on merge
    veh_self.turn_dir = 0_degrees;
    veh_target.turn_dir = 0_degrees;

    // Ensure both vehicles have the correct position and a part at 0,0. get_bounding_box will update precalcs.
    ccb::domains::vehicles::topology::shift_if_needed( veh_self,  *here );
    veh_self.pos -= veh_self.pivot_anchor[0];
    ccb::domains::vehicles::topology::shift_if_needed( veh_target,  *here );
    veh_target.pos -= veh_target.pivot_anchor[0];

    bounding_box vehicle_box = ccb::domains::vehicles::topology::get_bounding_box( veh_self,  false, true );
    bounding_box target_vehicle_box = ccb::domains::vehicles::topology::get_bounding_box( veh_target,  false, true );
    const tripoint_bub_ms veh_pos = veh_self.pos_bub( *here );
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
        if( !ccb::domains::vehicles::topology::merge_vehicle_parts( veh_self,  here, &veh_target ) ) {
            debugmsg( "failed to merge vehicle parts" );
        } else {
            // Redirect existing connections to the same port on the merged grid.
            for( const item_reference &item_ref : network_connections ) {
                if( item_ref.item_ref ) {
                    item::link_data &link = ccb::domains::items::link( *(item_ref.item_ref) );
                    link.t_mount += old_grid_reference - veh_self.pos_bub( *here );
                    link.t_veh = veh_self.get_safe_reference();
                    link.t_abs_pos = veh_self.pos_abs();
                }
            }

            //Keep wall wiring sections from losing their flag
            //A grid with only wires needs this flag to count as a powergrid
            //But it's not a problem if a grid without any has this flag, thus we can add it without issue
            veh_self.add_tag( flag_WIRING );
            veh_self.name = power_grid_name.translated();
            return true;
        }
    } else {
        ccb::sim::messages::push( ( here != nullptr ? here->world() : veh_self.world() ),  m_bad,
                                  _( "Can't merge into %s, the resulting grid would be too big." ), veh_target.name );
    }
    return false;
}

bool ccb::domains::vehicles::topology::can_separate_from_grid( const vehicle &veh_self,  const point_rel_ms &mount )
{
    for( const int index : veh_self.parts_at_relative( mount, true ) ) {
        const vehicle_part &part = veh_self.part( index );
        if( part.has_flag( vp_flag::linked_flag ) || part.info().has_flag( "TOW_CABLE" ) ) {
            return false;
        }
    }
    return true;
}

void ccb::domains::vehicles::topology::separate_from_grid( vehicle &veh_self,  map &here, const point_rel_ms &mount, Character &who )
{
    // Disconnect items and power cords
    ccb::domains::vehicles::topology::unlink_cables( veh_self,  here, mount, who, true, true, true );
    ccb::domains::vehicles::topology::part_removal_cleanup( veh_self,  here );
    if( veh_self.part_count() <= 1 ) {
        // No need to split the power grid up.
        return;
    }

    // Split the target part away from the power grid.
    const int idx = veh_self.part_displayed_at( mount, true );
    if( idx == -1 ) {
        debugmsg( "no part at mount point %s", mount.to_string() );
        return;
    }
    const std::string part_name = veh_self.part( idx ).name();
    std::vector<std::vector<int>> split_indices( { { idx } } );
    const std::vector<vehicle *> null_vehicles( 2, nullptr );
    const std::vector<std::vector<point_rel_ms>> null_mounts( 2, std::vector<point_rel_ms>() );
    if( !ccb::domains::vehicles::topology::split_vehicles( veh_self,  here, split_indices, null_vehicles, null_mounts ) ) {
        debugmsg( "unable to split %s from power grid", veh_self.part( idx ).name( false ) );
        return;
    }

    // Split again if removing the target part separated the power grid into multiple sections.
    ccb::domains::vehicles::topology::find_and_split_vehicles( veh_self,  here, {} );

    // Ensure the position, pivot, and precalc points are up-to-date.
    ccb::domains::vehicles::topology::shift_if_needed( veh_self,  here );
    veh_self.pos -= veh_self.pivot_anchor[0];
    ccb::domains::vehicles::topology::precalc_mounts( veh_self,  0, veh_self.turn_dir, point_rel_ms::zero );

    who.add_msg_player_or_npc( _( "You separate the %s from the power grid" ),
                               _( "<npcname> separates the %s from the power grid" ), part_name );

    ccb::domains::vehicles::topology::part_removal_cleanup( veh_self,  here );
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

bool ccb::domains::vehicles::topology::remove_carried_vehicle( vehicle &veh_self,  map &here, const std::vector<int> &carried_parts,
                                      const std::vector<int> &racks )
{
    if( carried_parts.empty() || racks.empty() ) {
        return false;
    }
    std::optional<vehicle_part::carried_part_data> carried_pivot;
    tripoint_bub_ms pivot_pos;
    for( int carried_part : carried_parts ) {
        const auto &carried_stack = veh_self.parts[carried_part].carried_stack;
        // pivot is the stack that has zeroed mount point, only it has valid axis set
        if( !carried_stack.empty() && carried_stack.top().mount == tripoint_rel_ms::zero ) {
            carried_pivot = carried_stack.top();
            pivot_pos = veh_self.bub_part_pos( here, carried_part );
            break;
        }
    }
    if( !carried_pivot.has_value() ) {
        debugmsg( "unracking failed: couldn't find pivot of carried vehicle" );
        return false;
    }
    units::angle new_dir = normalize( carried_pivot->face_dir + veh_self.face.dir() );
    units::angle host_dir = normalize( veh_self.face.dir(), 180_degrees );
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
                       to_degrees( veh_self.face.dir() ), to_degrees( new_dir ) );
        return false;
    }

    std::vector<point_rel_ms> new_mounts;
    new_vehicle->name = carried_pivot->veh_name;
    new_vehicle->owner = veh_self.owner;
    new_vehicle->old_owner = veh_self.old_owner;
    for( int carried_part : carried_parts ) {
        const vehicle_part &pt = veh_self.parts[carried_part];
        tripoint_rel_ms mount;
        if( !pt.carried_stack.empty() ) {
            mount = pt.carried_stack.top().mount;
        } else {
            // FIX #28712; if we get here it means that a part was added to the bike while the latter was a carried vehicle.
            // This part didn't get a carry_names because those are assigned when the carried vehicle is loaded.
            // We can't be sure to which vehicle it really belongs to, so it will be detached from the vehicle.
            // We can at least inform the player that there's something wrong.
            ccb::sim::messages::push( here.world(),  m_warning,
                     _( "A part of the vehicle ('%s') has no containing vehicle's name.  It will be detached from the %s vehicle." ),
                     pt.name(),  new_vehicle->name );

            // check if any other parts at the same location have a valid carry name so we can still have a valid mount location.
            for( const int &local_part : veh_self.parts_at_relative( pt.mount_pos3(), true ) ) {
                if( !veh_self.parts[local_part].carried_stack.empty() ) {
                    mount = veh_self.parts[local_part].carried_stack.top().mount;
                    break;
                }
            }
        }
        new_mounts.push_back( mount.xy() );
    }

    for( const int &rack_part : racks ) {
        veh_self.parts[rack_part].remove_flag( vp_flag::carrying_flag );
        veh_self.parts[rack_part].remove_flag( vp_flag::tracked_flag );
    }
    if( ccb::domains::vehicles::topology::split_vehicles( veh_self,  here, { carried_parts }, { new_vehicle }, { new_mounts } ) ) {
        //~ %s is the vehicle being loaded onto the bicycle rack
        ccb::sim::messages::push( here.world(),  _( "The %s is being unloaded from the bike rack." ),
                                  new_vehicle->name );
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
        here.dirty_vehicle_list.insert( (&veh_self) );
        ccb::domains::vehicles::topology::part_removal_cleanup( veh_self,  here );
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
            veh_self.parts[rack_part].set_flag( vp_flag::carrying_flag );
            veh_self.parts[rack_part].set_flag( vp_flag::tracked_flag );
        }
        //~ %s is the vehicle being loaded onto the bicycle rack
        ccb::sim::messages::push( here.world(),  m_bad, _( "You can't unload the %s from the bike rack." ),
                                  new_vehicle->name );
        return false;
    }
}
