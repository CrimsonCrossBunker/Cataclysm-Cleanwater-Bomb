#include "domains/vehicles/vehicle.h"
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

using namespace ccb::internal::vehicle_split;

bool ccb::domains::vehicles::topology::has_structural_part( const vehicle &veh_self,  const point &dp )
{
    return ccb::domains::vehicles::topology::has_structural_part( veh_self,  point_rel_ms( dp ) );
}

bool ccb::domains::vehicles::topology::has_structural_part( const vehicle &veh_self,  const tripoint_rel_ms &dp )
{
    for( const int elem : veh_self.parts_at_relative( dp, false ) ) {
        const vehicle_part &vp = veh_self.part( elem );
        const vpart_info &vpi = vp.info();
        if( vpi.location == vpart_location_structure &&
            !vp.has_flag( vp_flag::carried_flag ) &&
            !vpi.has_flag( "PROTRUSION" ) ) {
            return true;
        }
    }
    return false;
}

/**
 * Returns whether or not the vehicle has a structural part queued for removal,
 * @return true if a structural is queue for removal, false if not.
 * */
bool ccb::domains::vehicles::topology::is_structural_part_removed( const vehicle &veh_self )
{
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        if( vp.part().removed && vp.info().location == vpart_location_structure ) {
            return true;
        }
    }
    return false;
}

ret_val<void> ccb::domains::vehicles::topology::can_mount( const vehicle &veh_self,  const tripoint_rel_ms &dp, const vpart_info &vpi )
{
    if( dp.z() < 0 || dp.z() > vehicle::max_deck_level || veh_self.pos_abs().z() + dp.z() > OVERMAP_HEIGHT ) {
        return ret_val<void>::make_failure(
                   //~ Original Chinese: 该楼层超出了载具可用的高度范围。
                   _( "This deck is outside the vehicle's allowed height range." ) );
    }
    if( dp.z() != 0 && ( vpi.has_flag( VPFLAG_WHEEL ) || vpi.has_flag( VPFLAG_FLOATS ) ) ) {
        return ret_val<void>::make_failure(
                   //~ Original Chinese: 车轮和船体必须安装在底层车架上。
                   _( "Wheels and hulls must be installed on the bottom deck frame." ) );
    }
    const std::vector<int> parts_in_square = veh_self.parts_at_relative( dp,
        /* use_cache = */ false, /* include_fake = */ false );

    if( parts_in_square.empty() ) {
        // First part in an empty square MUST be a structural part or be an appliance
        if( vpi.location != vpart_location_structure ) {
            return ret_val<void>::make_failure( _( "There's no structure to support it." ) );
        }
    } else {
        const vpart_info &vpi_first_in_square = veh_self.part( parts_in_square[0] ).info();
        // Only tow cables can be placed on tiles with an animal harness or protrusion
        if( vpi_first_in_square.has_flag( "ANIMAL_CTRL" ) ||
            vpi_first_in_square.has_flag( "PROTRUSION" ) ) {
            if( !vpi.has_flag( "TOW_CABLE" ) ) {
                return ret_val<void>::make_failure( _( "%s is in the way." ), vpi_first_in_square.name() );
            }
        }
    }

    for( const int elem : parts_in_square ) {
        const vpart_info &vpi_other = veh_self.part( elem ).info();
        // No part type can stack with itself, except power cables
        if( vpi.id == vpi_other.id && !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            return ret_val<void>::make_failure( _( "%s is already installed here." ), vpi.name() );
        }
        // Only parts with empty or different locations can be on same tile
        if( !vpi.location.is_empty() && vpi.location == vpi_other.location ) {
            //~ %1$s - already installed part name, %2$s - part location name
            return ret_val<void>::make_failure( _( "The installed %1$s already occupies the '%2$s' location." ),
                                                vpi_other.name(), vpi.location->name );
        }
        // Until we have an interface for handling multiple components with CARGO space,
        // exclude them from being mounted in the same tile.
        if( vpi.has_flag( VPFLAG_CARGO ) && vpi_other.has_flag( VPFLAG_CARGO ) ) {
            return ret_val<void>::make_failure(
                       _( "There can't be two cargo parts on the same tile.  "
                          "Part conflicts with existing %1$s." ), vpi_other.name() );
        }
        // Mirrors cannot be mounted on OPAQUE parts
        if( vpi.has_flag( "VISION" ) && !vpi.has_flag( "CAMERA" ) ) {
            if( vpi_other.has_flag( VPFLAG_OPAQUE ) ) {
                return ret_val<void>::make_failure( _( "Mirrors cannot be mounted on opaque parts." ) );
            }
        }
        // Opaque parts cannot be mounted on mirrors parts
        if( vpi.has_flag( VPFLAG_OPAQUE ) ) {
            if( vpi_other.has_flag( "VISION" ) && !vpi_other.has_flag( "CAMERA" ) ) {
                return ret_val<void>::make_failure( _( "Opaque parts cannot be mounted on mirror parts." ) );
            }
        }
        // Turret mounts must NOT be installed on other (modded) turret mounts
        if( vpi.has_flag( "TURRET_MOUNT" ) ) {
            if( vpi_other.has_flag( "TURRET_MOUNT" ) ) {
                return ret_val<void>::make_failure( _( "Only one turret mount can be installed." ) );
            }
        }
    }

    // All parts after the first must be installed on or next to an existing part
    // the exception is when a single tile only structural object is being repaired
    if( !veh_self.parts.empty() ) {
        if( !ccb::domains::vehicles::topology::is_structural_part_removed( veh_self ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp + point::east ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp + point::south ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp + point::west ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp + point::north ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp + tripoint::below ) &&
            !ccb::domains::vehicles::topology::has_structural_part( veh_self,  dp + tripoint::above ) ) {
            return ret_val<void>::make_failure( _( "Part needs to be adjacent to or on existing structure." ) );
        }
    }

    if( const std::optional<std::string> conflict = ccb::domains::vehicles::fuel::has_engine_conflict( veh_self,  vpi ) ) {
        return ret_val<void>::make_failure( _( "Engine conflict: %s." ), conflict.value() );
    }

    // Check all the flags of the part to see if they require other flags
    // If other flags are required check if those flags are present
    for( const std::string &flag : vpi.get_flags() ) {
        const std::string &required_flag = json_flag::get( flag ).requires_flag();
        if( required_flag.empty() ) {
            continue;
        }
        const bool flag_found = std::any_of( parts_in_square.begin(), parts_in_square.end(),
        [&veh_self, &required_flag]( int elem ) {
            return veh_self.part( elem ).info().has_flag( required_flag );
        } );
        if( flag_found ) {
            continue;
        }
        std::set<std::string> possible_parts;
        for( const vpart_info &vpi_option : ::vehicles::parts::get_all() ) {
            if( vpi_option.has_flag( required_flag ) &&
                !vpi_option.has_flag( "NO_INSTALL_PLAYER" ) &&
                !vpi_option.has_flag( "NO_INSTALL_HIDDEN" ) ) {
                possible_parts.emplace( vpi_option.name() );
            }
        }
        if( possible_parts.empty() ) {
            return ret_val<void>::make_failure( "%s flag required but no parts provide it, this is a bug",
                                                required_flag );
        } else if( possible_parts.size() == 1 ) {
            return ret_val<void>::make_failure( _( "Part requires %s." ), *possible_parts.begin() );
        } else {
            return ret_val<void>::make_failure( _( "Part requires any of: %s." ),
                                                enumerate_as_string( possible_parts, enumeration_conjunction::or_ ) );
        }
    }

    // Anything not explicitly denied is permitted
    return ret_val<void>::make_success();
}

ret_val<void> ccb::domains::vehicles::topology::can_unmount( const vehicle &veh_self,  const vehicle_part &vp_to_remove, bool allow_splits )
{
    const vpart_info &vpi_to_remove = vp_to_remove.info();
    const std::vector<int> parts_here = veh_self.parts_at_relative( vp_to_remove.mount_pos3(), false );

    // make sure there are no parts which require flags from this part
    for( const int elem : parts_here ) {
        const vehicle_part &vp_here = veh_self.parts[elem];
        for( const std::string &flag : vp_here.info().get_flags() ) {
            if( vpi_to_remove.has_flag( json_flag::get( flag ).requires_flag() ) ) {
                return ret_val<void>::make_failure( _( "Remove the attached %s first." ), vp_here.name() );
            }
        }
    }

    if( vp_to_remove.has_flag( vp_flag::animal_flag ) ) {
        return ret_val<void>::make_failure( _( "Remove carried animal first." ) );
    }

    if( vp_to_remove.has_flag( vp_flag::carrying_flag ) ||
        vp_to_remove.has_flag( vp_flag::carried_flag ) ) {
        return ret_val<void>::make_failure( _( "Unracking is required before removing this part." ) );
    }

    const int p = veh_self.index_of_part( &vp_to_remove );
    if( vpi_to_remove.has_flag( "DOOR_LOCKING" ) && ccb::domains::vehicles::interaction::next_part_to_unlock( veh_self,  p ) >= 0 ) {
        return ret_val<void>::make_failure( _( "Unlock this part first." ) );
    }

    if( vpi_to_remove.location != vpart_location_structure ) {
        return ret_val<void>::make_success(); // non-structure parts don't have extra requirements
    }

    if( vp_to_remove.mount_level == 0 &&
    std::any_of( veh_self.parts.begin(), veh_self.parts.end(), []( const vehicle_part & part ) {
    return !part.removed && !part.is_fake && part.mount_level > 0;
} ) && std::none_of( veh_self.parts.begin(), veh_self.parts.end(), [&]( const vehicle_part & part ) {
    return &part != &vp_to_remove && !part.removed && !part.is_fake &&
           part.mount_level == 0 && part.info().location == vpart_location_structure;
    } ) ) {
        return ret_val<void>::make_failure(
                   //~ Original Chinese: 请先拆卸上层，再拆卸最后一块底层车架。
                   _( "Remove the upper decks before removing the last bottom-deck frame." ) );
    }

    // structure parts can only be removed when no non-structure/non-cable parts are on tile
    bool cable_here = false;
    for( const int elem : parts_here ) {
        const vehicle_part &vp_here = veh_self.parts[elem];
        bool vp_is_cable = vp_here.info().has_flag( VPFLAG_POWER_TRANSFER ) ||
                           vp_here.info().has_flag( "TOW_CABLE" );
        cable_here = cable_here || vp_is_cable;
        if( vp_here.info().location != vpart_location_structure && !vp_is_cable ) {
            return ret_val<void>::make_failure( _( "Remove all other attached parts first." ) );
        }
    }

    // reaching here means only structure parts and/or cables left on this tile
    if( parts_here.size() > 1 && !cable_here ) {
        return ret_val<void>::make_success(); // wrecks can have more than one structure part, so it's valid for removal
    }

    // find all the vehicle's tiles adjacent to the one we're removing
    std::vector<vehicle_part> adjacent_parts;
    for( const tripoint &offset : vehicle_structure_neighbors ) {
        const std::vector<int> parts_over_there = veh_self.parts_at_relative( vp_to_remove.mount_pos3() + offset,
            false );
        if( !parts_over_there.empty() ) {
            //Just need one part from the square to track the x/y
            adjacent_parts.push_back( veh_self.parts[parts_over_there[0]] );
        }
    }

    if( adjacent_parts.empty() ) {
        return ret_val<void>::make_success(); // this is the only vehicle tile left, valid to remove
    }

    if( adjacent_parts.size() == 1 ) {
        // removing this will create invalid vehicle with only a PROTRUSION part (wing mirror, forklift etc)
        if( adjacent_parts[0].info().has_flag( "PROTRUSION" ) ) {
            return ret_val<void>::make_failure(
                       _( "Remove other parts before removing last structure part." ) );
        }
    }

    if( !allow_splits && adjacent_parts.size() > 1 ) {
        // Reaching here means there is more than one adjacent tile, which means it's possible
        // for removal of this part to split the vehicle in two or more disjoint parts, for
        // example removing the middle section of a quad bike. To prevent that we'll run BFS
        // on every pair combination of adjacent parts to verify each pair is connected.
        for( size_t i = 0; i < adjacent_parts.size(); i++ ) {
            for( size_t j = i + 1; j < adjacent_parts.size(); j++ ) {
                if( !ccb::domains::vehicles::topology::is_connected( veh_self,  adjacent_parts[i], adjacent_parts[j], vp_to_remove ) ) {
                    return ret_val<void>::make_failure( _( "Removing this part would split the vehicle." ) );
                }
            }
        }
    }

    return ret_val<void>::make_success(); // Anything not explicitly denied is permitted
}

/**
 * Performs a breadth-first search from one part to another, to see if a path
 * exists between the two without going through the excluded part. Used to see
 * if a part can be legally removed.
 * @param to The part to reach.
 * @param from The part to start the search from.
 * @param excluded_part The part that is being removed and, therefore, should not
 *        be included in the path.
 * @return true if a path exists without the excluded part, false otherwise.
 */
bool ccb::domains::vehicles::topology::is_connected( const vehicle &veh_self,  const vehicle_part &to, const vehicle_part &from,
                            const vehicle_part &excluded_part )
{
    const auto to_mount_coord = []( const tripoint_rel_ms &pt ) {
        return ccb::sim::vehicles::MountCoord3{ pt.x(), pt.y(), pt.z() };
    };
    return build_vehicle_topology_graph( veh_self ).is_connected_without(
               to_mount_coord( from.mount_pos3() ),
               to_mount_coord( to.mount_pos3() ),
               to_mount_coord( excluded_part.mount_pos3() ) );
}
