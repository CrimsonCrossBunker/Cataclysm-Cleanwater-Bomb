#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activities/activity_item_handling.h" // IWYU pragma: associated

#include "domains/systems/type_id.h"
#include <algorithm>
#include <functional>
#include <list>
#include <optional>
#include <string>
#include <unordered_set>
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
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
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
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
static const activity_id ACT_MULTIPLE_CHOP_PLANKS( "ACT_MULTIPLE_CHOP_PLANKS" );
static const activity_id ACT_MULTIPLE_CHOP_TREES( "ACT_MULTIPLE_CHOP_TREES" );
static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
static const activity_id ACT_MULTIPLE_DIS( "ACT_MULTIPLE_DIS" );
static const activity_id ACT_MULTIPLE_FARM( "ACT_MULTIPLE_FARM" );
static const activity_id ACT_MULTIPLE_FISH( "ACT_MULTIPLE_FISH" );
static const activity_id ACT_MULTIPLE_MINE( "ACT_MULTIPLE_MINE" );
static const activity_id ACT_MULTIPLE_MOP( "ACT_MULTIPLE_MOP" );
static const activity_id ACT_MULTIPLE_STUDY( "ACT_MULTIPLE_STUDY" );
static const activity_id ACT_VEHICLE_DECONSTRUCTION( "ACT_VEHICLE_DECONSTRUCTION" );
static const activity_id ACT_VEHICLE_REPAIR( "ACT_VEHICLE_REPAIR" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_soldering_iron( "soldering_iron" );
static const itype_id itype_welder( "welder" );
static const quality_id qual_WELD( "WELD" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const requirement_id requirement_data_mining_standard( "mining_standard" );
static const requirement_id requirement_data_mopping_standard( "mopping_standard" );
static const requirement_id requirement_data_multi_butcher( "multi_butcher" );
static const requirement_id requirement_data_multi_butcher_big( "multi_butcher_big" );
static const requirement_id requirement_data_multi_chopping_planks( "multi_chopping_planks" );
static const requirement_id requirement_data_multi_chopping_trees( "multi_chopping_trees" );
static const requirement_id
requirement_data_multi_farm_cut_harvesting( "multi_farm_cut_harvesting" );
static const requirement_id requirement_data_multi_farm_tilling( "multi_farm_tilling" );
static const requirement_id requirement_data_multi_fishing( "multi_fishing" );
static const zone_type_id zone_type_CAMP_STORAGE( "CAMP_STORAGE" );
static const zone_type_id zone_type_LOOT_IGNORE( "LOOT_IGNORE" );

namespace multi_activity_actor
{

static void add_map_items_to_temp_inv(
    map &here, const tripoint_bub_ms &elem, const bool in_loot_zones, const bool check_weight,
    const units::volume &volume_allowed, const units::mass &weight_allowed,
    temp_crafting_inventory &temp_inv )
{
    for( item &elem2 : here.i_at( elem ) ) {
        if( in_loot_zones && elem2.made_of_from_type( phase_id::LIQUID ) ) {
            continue;
        }
        if( in_loot_zones && check_weight &&
            ( elem2.volume() > volume_allowed || elem2.weight() > weight_allowed ) ) {
            continue;
        }
        if( craft_reservation::contains_reserved( here.world(), elem2 ) ) {
            continue;
        }
        temp_inv.add_item_ref( elem2 );
    }
}

static void add_vehicle_cargo_to_temp_inv(
    map &here, const tripoint_bub_ms &elem, temp_crafting_inventory &temp_inv )
{
    const std::optional<vpart_reference> ovp = here.veh_at( elem ).cargo();
    if( !ovp ) {
        return;
    }
    for( item &it : ovp->items() ) {
        if( craft_reservation::contains_reserved( here.world(), it ) ) {
            continue;
        }
        temp_inv.add_item_ref( it );
    }
}

bool are_requirements_nearby(
    const std::vector<tripoint_bub_ms> &loot_spots, const requirement_id &needed_things,
    Character &you, const activity_id &activity_to_restore, const bool in_loot_zones,
    const tripoint_bub_ms &src_loc )
{
    const auto query = active_zone_query( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return false;
    }
    zone_manager &mgr = *you.world()->zones();
    temp_crafting_inventory temp_inv;
    units::volume volume_allowed;
    units::mass weight_allowed;
    static const auto check_weight_if = []( const activity_id & id ) {
        return id == ACT_MULTIPLE_FARM ||
               id == ACT_MULTIPLE_CHOP_PLANKS ||
               id == ACT_MULTIPLE_BUTCHER ||
               id == ACT_VEHICLE_DECONSTRUCTION ||
               id == ACT_VEHICLE_REPAIR ||
               id == ACT_MULTIPLE_CHOP_TREES ||
               id == ACT_MULTIPLE_FISH ||
               id == ACT_MULTIPLE_MINE ||
               id == ACT_MULTIPLE_MOP;
    };
    const bool check_weight = check_weight_if( activity_to_restore ) || ( !you.mind().backlog.empty() &&
                              check_weight_if( you.mind().backlog.front().id() ) );

    if( check_weight ) {
        volume_allowed = ccb::domains::character::free_space( you );
        weight_allowed = you.weight_capacity() - you.weight_carried();
    }

    bool found_welder = false;
    for( item *elem : you.inv_dump() ) {
        // temp_crafting_inventory holds references, so visit_items would still reach a
        // reserved provider inside an added container
        if( craft_reservation::contains_reserved( you.world(), *elem ) ) {
            continue;
        }
        if( elem->has_quality( qual_WELD ) ) {
            found_welder = true;
        }
        temp_inv.add_item_ref( *elem );
    }
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    for( const tripoint_bub_ms &elem : loot_spots ) {
        // if we are searching for things to fetch, we can skip certain things.
        // if, however they are already near the work spot, then the crafting / inventory functions will have their own method to use or discount them.
        if( in_loot_zones ) {
            // skip tiles in IGNORE zone and tiles on fire
            // (to prevent taking out wood off the lit brazier)
            // and inaccessible furniture, like filled charcoal kiln
            if( mgr.has( zone_type_LOOT_IGNORE, here.get_abs( elem ),
                         ccb::internal::crafting_split::act_item_fac_id( you ), &query ) ||
                here.dangerous_field_at( elem ) ||
                !here.can_put_items_ter_furn( elem ) ) {
                continue;
            }
        }
        add_map_items_to_temp_inv( here, elem, in_loot_zones, check_weight, volume_allowed,
                                   weight_allowed, temp_inv );
        if( !in_loot_zones ) {
            add_vehicle_cargo_to_temp_inv( here, elem, temp_inv );
        }
    }
    // use nearby welding rig without needing to drag it or position yourself on the right side of the vehicle.
    if( !found_welder ) {
        int radius = pickup_range - 1;
        for( const tripoint_bub_ms &elem : here.points_in_radius( src_loc, radius, radius ) ) {
            const std::optional<vpart_reference> &vp = here.veh_at( elem ).part_with_unreserved_tool( here,
                    itype_welder );

            if( vp ) {
                const int veh_battery = vp->vehicle().fuel_left( here, itype_battery );

                item welder( itype_welder, calendar::turn_zero );
                welder.charges = veh_battery;
                welder.set_flag( flag_PSEUDO );
                temp_inv.add_item_copy( welder );
                item soldering_iron( itype_soldering_iron, calendar::turn_zero );
                soldering_iron.charges = veh_battery;
                soldering_iron.set_flag( flag_PSEUDO );
                temp_inv.add_item_copy( soldering_iron );
            }
        }
    }
    return needed_things.obj().can_make_with_inventory( &you, temp_inv, is_crafting_component );
}

} //namespace multi_activity_actor

namespace multi_activity_actor
{

bool can_do_in_dark( const activity_id &act_id )
{
    return act_id == ACT_MULTIPLE_MOP ||
           act_id == ACT_MOVE_LOOT ||
           act_id == ACT_FETCH_REQUIRED;
}

bool activity_reason_quit( do_activity_reason reason )
{
    return reason == do_activity_reason::DONT_HAVE_SKILL ||
           reason == do_activity_reason::NO_ZONE ||
           reason == do_activity_reason::NO_VEHICLE ||
           reason == do_activity_reason::ALREADY_DONE ||
           reason == do_activity_reason::BLOCKING_TILE ||
           reason == do_activity_reason::UNKNOWN_ACTIVITY;
}

bool activity_reason_continue( do_activity_reason reason )
{
    return
        reason == do_activity_reason::NO_COMPONENTS ||
        reason == do_activity_reason::NEEDS_CUT_HARVESTING ||
        reason == do_activity_reason::NEEDS_PLANTING ||
        reason == do_activity_reason::NEEDS_TILLING ||
        reason == do_activity_reason::NEEDS_CHOPPING ||
        reason == do_activity_reason::NEEDS_BUTCHERING ||
        reason == do_activity_reason::NEEDS_BIG_BUTCHERING ||
        reason == do_activity_reason::NEEDS_VEH_DECONST ||
        reason == do_activity_reason::NEEDS_VEH_REPAIR ||
        reason == do_activity_reason::NEEDS_TREE_CHOPPING ||
        reason == do_activity_reason::NEEDS_FISHING ||
        reason == do_activity_reason::NEEDS_MINING ||
        reason == do_activity_reason::NEEDS_MOP ||
        reason == do_activity_reason::NEEDS_CRAFT ||
        reason == do_activity_reason::NEEDS_DISASSEMBLE;
}

bool activity_reason_picks_up_tools( do_activity_reason reason )
{
    return
        reason == do_activity_reason::NEEDS_CUT_HARVESTING ||
        reason == do_activity_reason::NEEDS_PLANTING ||
        reason == do_activity_reason::NEEDS_TILLING ||
        reason == do_activity_reason::NEEDS_CHOPPING ||
        reason == do_activity_reason::NEEDS_BUTCHERING ||
        reason == do_activity_reason::NEEDS_BIG_BUTCHERING ||
        reason == do_activity_reason::NEEDS_VEH_DECONST ||
        reason == do_activity_reason::NEEDS_VEH_REPAIR ||
        reason == do_activity_reason::NEEDS_TREE_CHOPPING ||
        reason == do_activity_reason::NEEDS_MINING ||
        reason == do_activity_reason::NEEDS_MOP;
}
} // namespace multi_activity_actor

namespace ccb::internal::crafting_split
{
bool activity_must_be_in_zone( map &here, activity_id act_id, const tripoint_bub_ms &src_loc )
{
    return
        act_id == ACT_FETCH_REQUIRED ||
        act_id == ACT_MULTIPLE_FARM ||
        act_id == ACT_MULTIPLE_BUTCHER ||
        act_id == ACT_MULTIPLE_CHOP_PLANKS ||
        act_id == ACT_MULTIPLE_CHOP_TREES ||
        act_id == ACT_VEHICLE_DECONSTRUCTION ||
        act_id == ACT_VEHICLE_REPAIR ||
        act_id == ACT_MULTIPLE_FISH ||
        act_id == ACT_MULTIPLE_MINE ||
        act_id == ACT_MULTIPLE_DIS ||
        act_id == ACT_MULTIPLE_STUDY ||
        ( act_id == ACT_MULTIPLE_CONSTRUCTION &&
          !ccb::domains::maps::partial_con_at( here,  src_loc ) );
}
} // namespace ccb::internal::crafting_split

namespace multi_activity_actor
{

requirement_check_result requirement_fail( Character &you, const do_activity_reason &reason,
        const activity_id &act_id, const zone_data *zone )
{
    // we can discount this tile, the work can't be done.
    if( reason == do_activity_reason::DONT_HAVE_SKILL ) {
        if( zone ) {
            you.add_msg_if_player( m_info, _( "You don't have the skill for the %1$s task at zone %2$s." ),
                                   act_id.c_str(), zone->get_name() );
        } else {
            you.add_msg_if_player( m_info, _( "You don't have the skill for the %s task." ), act_id.c_str() );
        }
    } else if( reason == do_activity_reason::BLOCKING_TILE ) {
        if( zone ) {
            you.add_msg_if_player( m_info,
                                   _( "There is something blocking the location for the %1$s task at zone %2$s." ), act_id.c_str(),
                                   zone->get_name() );
        } else {
            you.add_msg_if_player( m_info, _( "There is something blocking the location for the %s task." ),
                                   act_id.c_str() );
        }
    }
    if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        if( reason == do_activity_reason::DONT_HAVE_SKILL ) {
            return requirement_check_result::SKIP_LOCATION_NO_SKILL;
        } else if( reason == do_activity_reason::NO_ZONE ) {
            return requirement_check_result::SKIP_LOCATION_NO_ZONE;
        } else if( reason == do_activity_reason::NO_VEHICLE ) {
            return requirement_check_result::SKIP_LOCATION_NO_MATCH;
        } else if( reason == do_activity_reason::ALREADY_DONE ) {
            return requirement_check_result::SKIP_LOCATION;
        } else if( reason == do_activity_reason::BLOCKING_TILE ) {
            return requirement_check_result::SKIP_LOCATION_BLOCKING;
        } else if( reason == do_activity_reason::UNKNOWN_ACTIVITY ) {
            return requirement_check_result::SKIP_LOCATION_UNKNOWN_ACTIVITY;
        }
    } else {
        return requirement_check_result::SKIP_LOCATION;
    }
    return requirement_check_result::SKIP_LOCATION_NO_MATCH;
}

requirement_id hash_and_cache_requirement_data( const requirement_data &reqs_data )
{
    const requirement_id req_id( std::to_string( reqs_data.make_hash() ) );
    if( requirement_data::all().count( req_id ) == 0 ) {
        requirement_data::save_requirement( reqs_data, req_id );
    }
    return req_id;
}

requirement_id synthesize_requirements(
    const requirement_data::alter_item_comp_vector &requirement_comp_vector,
    const requirement_data::alter_quali_req_vector &quality_comp_vector,
    const requirement_data::alter_tool_comp_vector &tool_comp_vector )
{

    requirement_data reqs_data = requirement_data( tool_comp_vector, quality_comp_vector,
                                 requirement_comp_vector );

    return hash_and_cache_requirement_data( reqs_data );
}

requirement_id remove_met_requirements( requirement_id base_req_id, Character &you )
{

    const requirement_data &reqs = base_req_id.obj();
    // Remove the requirements already met
    requirement_data::alter_tool_comp_vector tool_reqs_vector = reqs.get_tools();
    requirement_data::alter_quali_req_vector quality_reqs_vector = reqs.get_qualities();
    const requirement_data::alter_item_comp_vector &component_reqs_vector = reqs.get_components();
    requirement_data::alter_tool_comp_vector reduced_tool_reqs_vector;
    requirement_data::alter_quali_req_vector reduced_quality_reqs_vector;

    // We cannot assume that required items on the ground when the multi-activity starts
    // will *always* be in the multi-activity work area to meet requirements.
    // Therefore, items on the ground aren't counted here for met requirements.
    const temp_crafting_inventory &inv = you.crafting_inventory( tripoint_bub_ms::zero, -1 );

    for( std::vector<tool_comp> &tools : tool_reqs_vector ) {
        bool found = false;
        for( tool_comp &tool : tools ) {
            if( inv.has_tools( tool.type, tool.count ) ) {
                found = true;
            }
        }
        if( !found ) {
            reduced_tool_reqs_vector.push_back( tools );
        }
    }

    for( std::vector<quality_requirement> &qualities : quality_reqs_vector ) {
        bool found = false;
        for( quality_requirement &qual : qualities ) {
            if( inv.has_quality( qual.type, qual.level ) ) {
                found = true;
            }
        }
        if( !found ) {
            reduced_quality_reqs_vector.push_back( qualities );
        }
    }

    requirement_data reduced_reqs = requirement_data( reduced_tool_reqs_vector,
                                    reduced_quality_reqs_vector,
                                    component_reqs_vector );
    return hash_and_cache_requirement_data( reduced_reqs );
}

} //namespace multi_activity_actor

// returns nullopt if src_loc should be skipped
std::optional<requirement_id> multi_build_construction_activity_actor::multi_activity_requirements(
    Character &,
    activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NO_COMPONENTS ) {
        if( !act_info.con_idx ) {
            debugmsg( "no construction selected" );
            return std::nullopt;
        }
        // its a construction and we need the components.
        const construction &built_chosen = act_info.con_idx->obj();
        return built_chosen.requirements;
    }
    return requirement_id::NULL_ID();
}

namespace multi_activity_actor
{

std::optional<requirement_id> vehicle_work_requirements( Character &you,
        activity_reason_info &act_info, const tripoint_bub_ms &src_loc )
{

    const do_activity_reason &reason = act_info.reason;
    if( reason == do_activity_reason::NEEDS_VEH_DECONST ||
        reason == do_activity_reason::NEEDS_VEH_REPAIR ) {

        const map &here = you.world()->current_map();
        const vehicle *veh = veh_pointer_or_null( here.veh_at( src_loc ) );
        // we already checked this in can_do_activity() but check again just incase.
        if( !veh ) {
            you.mind().activity_vehicle_part_index = 1;
            return std::nullopt;
        }
        requirement_data reqs;
        if( you.mind().activity_vehicle_part_index >= 0 &&
            you.mind().activity_vehicle_part_index < static_cast<int>( veh->part_count() ) ) {
            const vpart_info &vpi = veh->part( you.mind().activity_vehicle_part_index ).info();
            if( reason == do_activity_reason::NEEDS_VEH_DECONST ) {
                reqs = vpi.removal_requirements();
            } else if( reason == do_activity_reason::NEEDS_VEH_REPAIR ) {
                reqs = vpi.repair_requirements();
            }
        }
        return multi_activity_actor::hash_and_cache_requirement_data( reqs );
    }
    return requirement_id::NULL_ID();
}

} //namespace multi_activity_actor

std::optional<requirement_id> multi_mine_activity_actor::multi_activity_requirements( Character &,
        activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_MINING ) {
        return requirement_data_mining_standard;
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_farm_activity_actor::multi_activity_requirements(
    Character &you, activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
    const zone_data *zone )
{

    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_TILLING ) {
        return requirement_data_multi_farm_tilling;
    } else if( reason == do_activity_reason::NEEDS_WATERING ||
               reason == do_activity_reason::NEEDS_FERTILIZING ) {
        // no requirements, water is consumed directly by the action or fertilizer is used directly
    } else if( reason == do_activity_reason::NEEDS_PLANTING ) {
        if( you.world() == nullptr || !you.world()->active_map_context() ||
            you.world()->zones() == nullptr || you.world()->weather() == nullptr ) {
            return requirement_id::NULL_ID();
        }
        const auto query = query_for( you );
        map &here = you.world()->current_map();
        const zone_manager &mgr = *you.world()->zones();
        const std::vector<zone_data> zones = mgr.get_zones( zone_type_FARM_PLOT, here.get_abs( src_loc ),
                                             ccb::internal::crafting_split::act_item_fac_id( you ), &query );
        std::vector<item_comp> seed_comps;
        const auto add_zone_seed = [&]( const zone_data & farm_zone ) {
            const itype_id seed = farm_zone.options().get_plot_seed();
            if( seed.is_empty() || !seed.is_valid() || !seed->seed ||
                !warm_enough_to_plant( *you.world()->weather(), src_loc, seed ).success() ||
                !here.has_flag_ter_or_furn( seed->seed->required_terrain_flag, src_loc ) ) {
                return;
            }
            if( std::none_of( seed_comps.begin(), seed_comps.end(), [&seed]( const item_comp & comp ) {
            return comp.type == seed;
        } ) ) {
                seed_comps.emplace_back( seed, 1 );
            }
        };
        for( const zone_data &farm_zone : zones ) {
            add_zone_seed( farm_zone );
        }
        if( seed_comps.empty() && zone != nullptr ) {
            add_zone_seed( *zone );
        }
        if( seed_comps.empty() ) {
            return requirement_id::NULL_ID();
        }
        // we can't hardcode individual seed types in JSON, so make a custom requirement
        requirement_data::alter_item_comp_vector requirement_comp_vector = { std::move( seed_comps ) };
        requirement_data::alter_quali_req_vector quality_comp_vector; //no qualities required
        requirement_data::alter_tool_comp_vector tool_comp_vector; //no tools required
        return multi_activity_actor::synthesize_requirements( requirement_comp_vector, quality_comp_vector,
                tool_comp_vector );
    } else if( reason == do_activity_reason::NEEDS_CUT_HARVESTING ) {
        return requirement_data_multi_farm_cut_harvesting;
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_chop_planks_activity_actor::multi_activity_requirements(
    Character &,
    activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_CHOPPING ) {
        return requirement_data_multi_chopping_planks;
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_chop_trees_activity_actor::multi_activity_requirements(
    Character &,
    activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_TREE_CHOPPING ) {
        return requirement_data_multi_chopping_trees;
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_butchery_activity_actor::multi_activity_requirements(
    Character &,
    activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_BUTCHERING ) {
        return requirement_data_multi_butcher;
    } else if( act_info.reason == do_activity_reason::NEEDS_BIG_BUTCHERING ) {
        return requirement_data_multi_butcher_big;
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_fish_activity_actor::multi_activity_requirements( Character &,
        activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_FISHING ) {
        return requirement_data_multi_fishing;
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_craft_activity_actor::multi_activity_requirements( Character &,
        activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_CRAFT ) {
        return multi_activity_actor::synthesize_requirements( act_info.req.get_components(),
                act_info.req.get_qualities(), act_info.req.get_tools() );
    }
    return requirement_id::NULL_ID();
}

std::optional<requirement_id> multi_disassemble_activity_actor::multi_activity_requirements(
    Character &,
    activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_DISASSEMBLE ) {
        requirement_data::alter_item_comp_vector requirement_comp_vector; //no items required
        return multi_activity_actor::synthesize_requirements( requirement_comp_vector,
                act_info.req.get_qualities(), act_info.req.get_tools() );
    }
    return requirement_id::NULL_ID();
}

namespace multi_activity_actor
{

void add_basecamp_storage_to_loot_zone_list(
    zone_manager &mgr, const tripoint_bub_ms &src_loc, Character &you,
    std::vector<tripoint_bub_ms> &loot_zone_spots, std::vector<tripoint_bub_ms> &combined_spots )
{
    const auto query = active_zone_query( you );
    if( npc *const guy = ( you.world() != nullptr && you.world()->controls() != nullptr ?
                           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ?
                         nullptr : dynamic_cast<npc *>( &you ) ) {
        const map &here = you.world()->current_map();
        if( guy->assigned_camp &&
            mgr.has_near( zone_type_CAMP_STORAGE, here.get_abs( src_loc ), MAX_VIEW_DISTANCE,
                          ccb::internal::crafting_split::act_item_fac_id( you ), &query ) ) {
            std::unordered_set<tripoint_abs_ms> bc_storage_set =
                mgr.get_near( zone_type_CAMP_STORAGE, here.get_abs( src_loc ),
                              MAX_VIEW_DISTANCE, nullptr, ccb::internal::crafting_split::act_item_fac_id( you ), &query );
            for( const tripoint_abs_ms &elem : bc_storage_set ) {
                tripoint_bub_ms here_local = here.get_bub( elem );

                // Check that a coordinate is not already in the combined list, otherwise actions
                // like construction may erroneously count materials twice if an object is both
                // in the camp zone and in a loot zone.
                if( std::find( combined_spots.begin(), combined_spots.end(),
                               here_local ) == combined_spots.end() ) {
                    loot_zone_spots.push_back( here_local );
                    combined_spots.push_back( here_local );
                }
            }
        }
    }
}
} //namespace multi_activity_actor

std::optional<requirement_id> multi_mop_activity_actor::multi_activity_requirements( Character &,
        activity_reason_info &act_info, const tripoint_bub_ms &, const zone_data * )
{
    if( act_info.reason == do_activity_reason::NEEDS_MOP ) {
        return requirement_data_mopping_standard;
    }
    return requirement_id::NULL_ID();
}
