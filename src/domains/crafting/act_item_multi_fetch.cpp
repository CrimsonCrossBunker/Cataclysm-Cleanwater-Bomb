#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activities/activity_item_handling.h" // IWYU pragma: associated

#include "domains/systems/type_id.h"
#include <algorithm>
#include <list>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_type.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_work.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "sim/world/world_runtime.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );

namespace
{

using fetch_entry = std::tuple<tripoint_bub_ms, itype_id, int>;

void scan_fetch_spot_matches(
    map &here, Character &you, const bool pickup_task,
    const std::vector<tripoint_bub_ms> &already_there_spots,
    const std::vector<tripoint_bub_ms> &spots_to_scan,
    std::vector<std::vector<item_comp>> &req_comps,
    std::vector<std::vector<tool_comp>> &tool_comps,
    std::vector<std::vector<quality_requirement>> &quality_comps,
    std::vector<fetch_entry> &requirement_map )
{
    for( const tripoint_bub_ms &point_elem : spots_to_scan ) {
        const bool is_already_there = !pickup_task &&
                                      std::find( already_there_spots.begin(), already_there_spots.end(),
                                              point_elem ) != already_there_spots.end();
        std::map<itype_id, int> temp_map;
        for( const item &stack_elem : here.i_at( point_elem ) ) {
            if( craft_reservation::contains_reserved( here.world(), stack_elem ) ) {
                continue;
            }
            for( std::vector<item_comp> &elem : req_comps ) {
                for( item_comp &comp_elem : elem ) {
                    if( comp_elem.type == stack_elem.typeId() ) {
                        if( is_already_there ) {
                            comp_elem.count -= stack_elem.count();
                        }
                        temp_map[stack_elem.typeId()] += stack_elem.count();
                    }
                }
            }
            for( std::vector<tool_comp> &elem : tool_comps ) {
                for( tool_comp &comp_elem : elem ) {
                    if( comp_elem.type == stack_elem.typeId() ) {
                        if( is_already_there ) {
                            comp_elem.count -= stack_elem.count();
                        }
                        if( comp_elem.by_charges() ) {
                            if( stack_elem.ammo_remaining( &you ) >= comp_elem.count ) {
                                temp_map[stack_elem.typeId()] += stack_elem.ammo_remaining( &you );
                            }
                        } else {
                            temp_map[stack_elem.typeId()] += stack_elem.count();
                        }
                    }
                }
            }
            for( std::vector<quality_requirement> &elem : quality_comps ) {
                for( quality_requirement &comp_elem : elem ) {
                    if( stack_elem.has_quality( comp_elem.type, comp_elem.level ) ) {
                        if( is_already_there ) {
                            comp_elem.count -= stack_elem.count();
                        }
                        temp_map[stack_elem.typeId()] += stack_elem.count();
                    }
                }
            }
        }
        if( is_already_there ) {
            continue;
        }
        for( const auto &map_elem : temp_map ) {
            requirement_map.emplace_back( point_elem, map_elem.first, map_elem.second );
        }
    }
}

void winnow_typed_fetch_requirement(
    const itype_id &target_type, const int quantity_required,
    const std::vector<fetch_entry> &requirement_map,
    std::vector<fetch_entry> &final_map, bool &line_found )
{
    int item_quantity = 0;
    auto it = requirement_map.begin();
    int remainder = 0;
    while( it != requirement_map.end() ) {
        const tripoint_bub_ms pos_here = std::get<0>( *it );
        const itype_id item_here = std::get<1>( *it );
        const int quantity_here = std::get<2>( *it );
        if( target_type == item_here ) {
            item_quantity += quantity_here;
        }
        if( item_quantity >= quantity_required ) {
            final_map.emplace_back( pos_here, item_here, std::min<int>( quantity_here, quantity_required ) );
            if( quantity_here >= quantity_required ) {
                line_found = true;
            } else {
                remainder = quantity_required - quantity_here;
            }
            break;
        }
        ++it;
    }
    if( line_found ) {
        while( it != requirement_map.begin() && remainder > 0 ) {
            const tripoint_bub_ms pos_here2 = std::get<0>( *it );
            const itype_id item_here2 = std::get<1>( *it );
            const int quantity_here2 = std::get<2>( *it );
            if( target_type == item_here2 ) {
                final_map.emplace_back( pos_here2, item_here2, remainder );
                if( quantity_here2 >= remainder ) {
                    line_found = true;
                } else {
                    remainder -= quantity_here2;
                }
            }
            --it;
        }
    }
}

} // namespace

std::vector<std::tuple<tripoint_bub_ms, itype_id, int>>
        fetch_required_activity_actor::requirements_map( Character &you,
                const int distance )
{
    const auto query = query_for( you );
    std::vector<fetch_entry> requirement_map;
    if( !fetch_activity_valid( you ) ) {
        return requirement_map;
    }
    requirement_id things_to_fetch_id = fetch_requirements;
    const requirement_data things_to_fetch = *fetch_requirements;
    const activity_id activity_to_restore = you.mind().backlog.front().id();
    std::vector<std::vector<item_comp>> req_comps = things_to_fetch.get_components();
    std::vector<std::vector<tool_comp>> tool_comps = things_to_fetch.get_tools();
    std::vector<std::vector<quality_requirement>> quality_comps = things_to_fetch.get_qualities();
    if( you.world() == nullptr || !you.world()->active_map_context() ||
        you.world()->zones() == nullptr ) {
        return requirement_map;
    }
    zone_manager &mgr = *you.world()->zones();
    const bool pickup_task = activity_to_restore->fetch_items_to_zone();

    std::vector<fetch_entry> final_map;
    std::vector<tripoint_bub_ms> loot_spots;
    std::vector<tripoint_bub_ms> already_there_spots;
    std::vector<tripoint_bub_ms> combined_spots;
    map &here = you.world()->current_map();
    const tripoint_bub_ms &src_loc = here.get_bub( fetch_for_activity_position );
    for( const tripoint_bub_ms &elem : here.points_in_radius( src_loc, pickup_range - 1 ) ) {
        already_there_spots.push_back( elem );
        combined_spots.push_back( elem );
    }
    const auto fac_id = ccb::internal::crafting_split::act_item_fac_id( you );
    for( const tripoint_bub_ms &elem : mgr.get_point_set_loot(
             you.pos_abs(), distance, you.uses_zone_npc_rules(),
             fac_id, &query ) ) {
        if( std::find( already_there_spots.begin(), already_there_spots.end(),
                       elem ) != already_there_spots.end() ) {
            if( pickup_task ) {
                loot_spots.emplace_back( elem );
            }
        } else {
            loot_spots.emplace_back( elem );
            combined_spots.emplace_back( elem );
        }
    }
    static const zone_type_id zone_type_CRAFTING_STORAGE( "CRAFTING_STORAGE" );
    if( !pickup_task && mgr.has_defined( zone_type_CRAFTING_STORAGE, fac_id ) ) {
        for( const tripoint_abs_ms &abs_elem :
             mgr.get_near( zone_type_CRAFTING_STORAGE, you.pos_abs(), distance, nullptr,
                           fac_id, &query ) ) {
            const tripoint_bub_ms elem = here.get_bub( abs_elem );
            if( !here.inbounds( elem ) ||
                std::find( combined_spots.begin(), combined_spots.end(),
                           elem ) != combined_spots.end() ) {
                continue;
            }
            loot_spots.emplace_back( elem );
            combined_spots.emplace_back( elem );
        }
    }
    multi_activity_actor::add_basecamp_storage_to_loot_zone_list(
        mgr, src_loc, you, loot_spots, combined_spots );
    if( !multi_activity_actor::are_requirements_nearby(
            pickup_task ? loot_spots : combined_spots, things_to_fetch_id, you,
            activity_to_restore, pickup_task, src_loc ) ) {
        return requirement_map;
    }
    if( !pickup_task &&
        multi_activity_actor::are_requirements_nearby(
            already_there_spots, things_to_fetch_id, you, activity_to_restore, false, src_loc ) ) {
        return requirement_map;
    }

    scan_fetch_spot_matches(
        here, you, pickup_task, already_there_spots,
        pickup_task ? loot_spots : combined_spots,
        req_comps, tool_comps, quality_comps, requirement_map );

    for( const std::vector<item_comp> &elem : req_comps ) {
        bool line_found = false;
        for( const item_comp &comp_elem : elem ) {
            if( line_found || comp_elem.count <= 0 ) {
                break;
            }
            winnow_typed_fetch_requirement( comp_elem.type, comp_elem.count,
                                            requirement_map, final_map, line_found );
        }
    }
    for( const std::vector<tool_comp> &elem : tool_comps ) {
        bool line_found = false;
        for( const tool_comp &comp_elem : elem ) {
            if( line_found || comp_elem.count < -1 ) {
                break;
            }
            winnow_typed_fetch_requirement( comp_elem.type, std::max( 1, comp_elem.count ),
                                            requirement_map, final_map, line_found );
        }
    }
    for( const std::vector<quality_requirement> &elem : quality_comps ) {
        bool line_found = false;
        for( const quality_requirement &comp_elem : elem ) {
            if( line_found || comp_elem.count <= 0 ) {
                break;
            }
            for( const fetch_entry &entry : requirement_map ) {
                item test_item( std::get<1>( entry ), calendar::turn_zero );
                if( test_item.has_quality( comp_elem.type, comp_elem.level ) ) {
                    final_map.emplace_back( std::get<0>( entry ), std::get<1>( entry ), 1 );
                    line_found = true;
                    break;
                }
            }
        }
    }
    for( const fetch_entry &elem : final_map ) {
        add_msg_debug( debugmode::DF_REQUIREMENTS_MAP, "%s is fetching %s from %s ",
                       you.disp_name(),
                       std::get<1>( elem ).str(), std::get<0>( elem ).to_string_writable() );
    }
    return final_map;
}

bool fetch_required_activity_actor::fetch_activity(
    Character &you, const tripoint_bub_ms &src_loc, const activity_id &activity_to_restore,
    int distance )
{
    if( !fetch_activity_valid( you ) ) {
        return false;
    }
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    const activity_id fetch_for_activity = you.mind().backlog.front().id();
    map &here = you.world()->current_map();
    if( !here.can_put_items_ter_furn( here.get_bub( fetched_item_destination ) ) ) {
        return false;
    }
    const std::vector<std::tuple<tripoint_bub_ms, itype_id, int>> mental_item_map =
                requirements_map( you, distance );
    int pickup_count = 1;
    map_stack items_there = here.i_at( src_loc );
    const units::volume volume_allowed = ccb::domains::character::free_space( you );
    const units::mass weight_allowed = you.weight_capacity() - you.weight_carried();

    // if the items are in vehicle cargo, move them to their position
    const std::optional<vpart_reference> ovp = here.veh_at( src_loc ).cargo();
    if( ovp ) {
        for( item &veh_elem : ovp->items() ) {
            // These loops match by itype_id alone, so a reserved instance would be
            // fetched in place of the free one planning cleared.
            if( craft_reservation::contains_reserved( here.world(), veh_elem ) ) {
                continue;
            }
            for( auto elem : mental_item_map ) {
                if( std::get<0>( elem ) == src_loc && veh_elem.typeId() == std::get<1>( elem ) ) {
                    if( fetch_for_activity == ACT_MULTIPLE_CONSTRUCTION ) {
                        //TODO: this teleports the item, assign an item moving activity
                        ccb::internal::crafting_split::act_move_item( you, veh_elem,
                                veh_elem.count_by_charges() ? std::get<2>( elem ) : 1, src_loc,
                                here.get_bub( fetched_item_destination ), ovp,
                                activity_to_restore );
                        return true;
                    }
                }
            }
        }
    }
    for( auto item_iter = items_there.begin(); item_iter != items_there.end(); item_iter++ ) {
        item &it = *item_iter;
        if( craft_reservation::contains_reserved( here.world(), it ) ) {
            continue;
        }
        for( auto elem : mental_item_map ) {
            if( std::get<0>( elem ) == src_loc && it.typeId() == std::get<1>( elem ) ) {
                // some tasks (construction/crafting) want the required item moved near the work spot.
                if( !fetch_for_activity->fetch_items_to_zone() ) {
                    //TODO: this teleports the item, assign an item moving activity
                    ccb::internal::crafting_split::act_move_item( you, it,
                            it.count_by_charges() ? std::get<2>( elem ) : 1, src_loc,
                            here.get_bub( fetched_item_destination ), ovp, activity_to_restore );

                    return true;
                    // other tasks want the item picked up
                } else {
                    // TODO: most of this `else` block should be handled by exactly one function call

                    if( it.volume() > volume_allowed || it.weight() > weight_allowed ) {
                        add_msg_if_player_sees( you, _( "%1s failed to fetch tools." ), you.identity().name );
                        continue;
                    }
                    item leftovers = it;
                    if( pickup_count != 1 && it.count_by_charges() ) {
                        // Reinserting leftovers happens after item removal to avoid stacking issues.
                        leftovers.charges = it.charges - pickup_count;
                        if( leftovers.charges > 0 ) {
                            it.charges = pickup_count;
                        }
                    } else {
                        leftovers.charges = 0;
                    }
                    activity_helpers::mark_activity_item( it, you );
                    activity_helpers::reserve_activity_item( you, you.i_add( it ) );
                    if( !( you.world() != nullptr && &you == you.world()->primary_character() ) ) {
                        if( pickup_count == 1 ) {
                            const std::string item_name = it.tname();
                            ccb::sim::messages::push( you.world(),  _( "%1$s picks up a %2$s." ), you.disp_name(), item_name );
                        } else {
                            ccb::sim::messages::push( you.world(),  _( "%s picks up several items." ),  you.disp_name() );
                        }
                    }
                    items_there.erase( item_iter );
                    // If we didn't pick up a whole stack, put the remainder back where it came from.
                    if( leftovers.charges > 0 ) {
                        here.add_item_or_charges( src_loc, leftovers );
                    }
                    return true;
                }
            }
        }
    }
    // if we got here, then the fetch failed for reasons that weren't predicted before assigning it.
    // nothing was moved or picked up, and nothing can be moved or picked up
    // so call the whole thing off to stop it looping back to this point ad nauseum.
    you.set_moves( 0 );
    you.mind().activity = player_activity();
    you.mind().backlog.clear();
    return false;
}
