#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activities/activity_item_handling.h" // IWYU pragma: associated

#include "domains/systems/type_id.h"
#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_craft_farm.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_type.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "activities/chopping_activity.h"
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
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "sim/world/world_session_hooks.h"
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
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
static const itype_id itype_disassembly( "disassembly" );
static const itype_id itype_log( "log" );
static const quality_id qual_AXE( "AXE" );
static const quality_id qual_DIG( "DIG" );
static const quality_id qual_FISHING_ROD( "FISHING_ROD" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );

// return true if activity was assigned.
// return false if it was not possible.
static bool vehicle_activity( Character &you, const tripoint_bub_ms &src_loc, int vpindex,
                              vehicle_action type )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    vehicle *veh = veh_pointer_or_null( here.veh_at( src_loc ) );
    if( !veh || vpindex < 0 ) {
        return false;
    }
    time_duration time_to_take = 0_seconds;
    if( vpindex >= veh->part_count() ) {
        // if parts got removed during our work, we can't just carry on removing, we want to repair parts!
        // so just bail out, as we don't know if the next shifted part is suitable for repair.
        if( type == VEHICLE_REPAIR ) {
            return false;
        } else if( type == VEHICLE_REMOVE ) {
            vpindex = ccb::domains::vehicles::topology::get_next_shifted_index( *( veh ),  vpindex, you );
            if( vpindex == -1 ) {
                return false;
            }
        }
    }
    const vehicle_part &vp = veh->part( vpindex );
    const vpart_info &vpi = vp.info();
    if( type == VEHICLE_REPAIR ) {
        const int frac = ( vp.damage() - vp.degradation() ) / ( vp.max_damage() - vp.degradation() );
        time_to_take = vpi.repair_time( you ) * frac;
    } else if( type == VEHICLE_REMOVE ) {
        time_to_take = vpi.removal_time( you );
    }
    you.assign_activity( vehicle_activity_actor( type, time_to_take, veh, here.get_abs( src_loc ),
                         tripoint_rel_ms::zero, veh->index_of_part( &vp ), vpi.id ) );
    // so , NPCs can remove the last part on a position, then there is no vehicle there anymore,
    // for someone else who stored that position at the start of their activity.
    // so we may need to go looking a bit further afield to find it , at activities end.
    you.mind().activity_vehicle_part_index = -1;
    return true;
}

static bool construction_activity( Character &you, const map &construction_map,
                                   const zone_data * /*zone*/,
                                   const tripoint_bub_ms &src_loc,
                                   const activity_reason_info &act_info )
{
    // the actual desired construction
    if( !act_info.con_idx ) {
        debugmsg( "no construction selected" );
        return false;
    }
    const construction &built_chosen = act_info.con_idx->obj();
    const tripoint_abs_ms site = construction_map.get_abs( src_loc );
    if( const craft_reservation_index *const idx = try_get_craft_reservations(
                construction_map.world() != nullptr ? construction_map.world() : you.world() ) ) {
        if( idx->craft_site_reserved( site ) || idx->provider_tile_reserved( site ) ) {
            return false;
        }
    }
    if( you.world() != nullptr && &you == you.world()->primary_character() &&
        you.world()->mp_hooks() != nullptr &&
        you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
        // Keep blueprint planning local; only the authoritative actor consumes
        // materials and advances the site. assign_activity preserves the planner.
        return you.world()->mp_hooks()->client_start_blueprint_construction(
                   *you.world(), built_chosen.id.str(),
                   ccb::protocol::world_coord{ site.x(), site.y(), site.z() } );
    }
    const auto selected = construction_selection::prepare( you, built_chosen, site, true );
    return selected && selected->start( you,
                                        !( you.world() != nullptr && &you == you.world()->primary_character() ) &&
                                        you.mind().activity.execution() == activity_execution::authoritative );
}

static bool butcher_corpse_activity( Character &you, const tripoint_bub_ms &src_loc,
                                     const do_activity_reason &reason )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    map_stack items = here.i_at( src_loc );
    std::vector<butchery_data> bd;
    for( item &elem : items ) {
        if( elem.is_corpse() &&
            !activity_helpers::activity_item_reserved_for_other( elem, you ) ) {
            const mtype corpse = *ccb::domains::items::get_mtype( elem );
            if( corpse.size > creature_size::medium && reason != do_activity_reason::NEEDS_BIG_BUTCHERING ) {
                continue;
            }
            item_location corpse_loc = item_location( map_cursor( here, src_loc ), &elem );
            bd.emplace_back( corpse_loc, butcher_type::FULL );
        }
    }
    if( !bd.empty() ) {
        you.assign_activity( butchery_activity_actor( bd ) );
        return true;
    }
    return false;
}

static bool chop_plank_activity( Character &you, const tripoint_bub_ms &src_loc )
{
    item &best = ccb::domains::character::best_unreserved_item_with_quality( you,  qual_AXE );
    if( best.is_null() || you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    item_location tool( you, &best );
    map &here = you.world()->current_map();
    for( item &value : here.i_at( src_loc ) ) {
        if( value.typeId() != itype_log ||
            !craft_reservation::usable_by_automation( you.world(), value ) ) {
            continue;
        }
        const lumber_selection selected{ capture_item_source( you,
                                         item_location( map_cursor( here, src_loc ), &value ) ), false };
        const character_action_guard lifetime( you );
        if( !start_plank_work( you, tool, selected, here.get_abs( src_loc ), true ) ) {
            return false;
        }
        if( lifetime && tool && tool->type->can_have_charges() ) {
            ccb::domains::items::consume_tool_uses( *( tool ),  1, here, you.pos_bub(), &you );
        }
        return true;
    }
    return false;
}

static bool mine_activity( Character &you, const tripoint_bub_ms &src_loc )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    const map &here = you.world()->current_map();
    // We pre-exclude jackhammers for wall mining here, just in case the character is carrying both a jackhammer and a pickaxe.
    // If we don't then our iteration will preferentially select the (powered) jackhammer and always fail in subsequent calls to dig_tool(). Very troublesome!
    const bool is_wall_mining = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_WALL, src_loc );
    std::vector<item *> mining_inv = you.items_with( [&you, is_wall_mining]( const item & itm ) {
        return craft_reservation::usable_by_automation( you.world(), itm ) &&
               ( ( itm.has_flag( flag_DIG_TOOL ) && !itm.type->can_use( "JACKHAMMER" ) ) ||
                 ( itm.type->can_use( "JACKHAMMER" ) && ccb::domains::items::ammo_sufficient( itm,  &you ) &&
                   ( !is_wall_mining || itm.has_flag( flag_MULTI_DRILL ) ) ) );
    } );
    // All other failure conditions are handled in subsequent calls to dig_tool() with specific messaging for the player. This is just an early short circuit.
    if( mining_inv.empty() ) {
        return false;
    }


    item *chosen_item = nullptr;
    bool powered = false;
    // is it a pickaxe or jackhammer?
    for( item *elem : mining_inv ) {
        if( chosen_item == nullptr ) {
            chosen_item = elem;
            if( elem->type->can_use( "JACKHAMMER" ) ) {
                powered = true;
            }
        } else {
            // prioritise powered tools
            if( chosen_item->type->can_use( "PICKAXE" ) && elem->type->can_use( "JACKHAMMER" ) ) {
                chosen_item = elem;
                powered = true;
                break;
            }
        }
    }
    if( chosen_item == nullptr ) {
        return false;
    }
    std::optional<int> did_we_mine = std::nullopt;
    if( powered ) {
        did_we_mine = iuse::jackhammer( &you, chosen_item, src_loc );
    } else {
        did_we_mine = iuse::pickaxe( &you, chosen_item, src_loc );
    }
    // Any value at all means that we succeeded and started the activity. Actual contained value will be 0 on success, for iuse's normal returns.
    return did_we_mine.has_value();
}

// Not really an activity like the others; relies on zone activity alerting on enemies
static bool mop_activity( Character &you, const tripoint_bub_ms &src_loc )
{
    // iuse::mop costs 15 moves per use
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    const map &here = you.world()->current_map();
    you.assign_activity( mop_activity_actor( 15 ) );
    you.mind().activity.placement = here.get_abs( src_loc );
    return true;
}

static bool chop_tree_activity( Character &you, const tripoint_bub_ms &src_loc )
{
    item &best = ccb::domains::character::best_unreserved_item_with_quality( you,  qual_AXE );
    if( best.is_null() ) {
        return false;
    }
    item_location tool( you, &best );
    const character_action_guard lifetime( you );
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    if( !start_chopping_work( you, tool, here.get_abs( src_loc ), true ) ) {
        return false;
    }
    if( lifetime && tool && tool->type->can_have_charges() ) {
        ccb::domains::items::consume_tool_uses( *( tool ),  1, here, you.pos_bub(), &you );
    }
    return true;
}

bool multi_farm_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc )
{
    const auto query = query_for( you );

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    if( you.world() == nullptr || !you.world()->active_map_context() ||
        you.world()->zones() == nullptr ) {
        return true;
    }
    const zone_manager &mgr = *you.world()->zones();
    const do_activity_reason &reason = act_info.reason;

    // Synchronize furniture flag with effective growth time before acting.
    ccb::domains::maps::grow_plant( here,  src_loc );

    // it was here earlier, in the space of one turn, maybe it got harvested by someone else.
    if( ( ( reason == do_activity_reason::NEEDS_HARVESTING ) ||
          ( reason == do_activity_reason::NEEDS_CUT_HARVESTING ) ) &&
        iexamine::is_plant_harvestable( here, src_loc ) ) {
        iexamine::harvest_plant( you, src_loc, true );
        return false;
    } else if( ( reason == do_activity_reason::NEEDS_CLEARING ) &&
               iexamine::is_plant_overgrown( here, src_loc ) ) {
        iexamine::clear_overgrown( you, src_loc );
        return false;
    } else if( reason == do_activity_reason::NEEDS_TILLING &&
               here.has_flag( ter_furn_flag::TFLAG_PLOWABLE, src_loc ) &&
               ccb::domains::character::has_unreserved_quality( you,  qual_DIG, 1 ) &&
               !here.has_furn( src_loc ) ) {
        start_tilling_work( you, item_location(), src, true );
        return false;
    } else if( reason == do_activity_reason::NEEDS_PLANTING ) {
        std::vector<zone_data> zones = mgr.get_zones( zone_type_FARM_PLOT, src,
                                       ccb::internal::crafting_split::act_item_fac_id( you ), &query );
        for( const zone_data &zone : zones ) {
            const itype_id seed =
                zone.options().get_plot_seed();
            if( seed.is_empty() || !seed.is_valid() || !seed->seed ||
                you.world()->weather() == nullptr ||
                !warm_enough_to_plant( *you.world()->weather(), src_loc, seed ).success() ||
                !here.has_flag_ter_or_furn( seed->seed->required_terrain_flag, src_loc ) ) {
                continue;
            }
            std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with( you,
                                                  "is_seed", itype_id( seed ), {},
                                                  &item::is_seed );
            seed_inv.erase( std::remove_if( seed_inv.begin(), seed_inv.end(),
            [&you]( const item_location & loc ) {
                return !loc || !craft_reservation::usable_by_automation( you.world(), *loc );
            } ), seed_inv.end() );
            if( seed_inv.empty() ) {
                // we don't have the required seed, even though we should at this point.
                // move onto the next tile, and if need be that will prompt a fetch seeds activity.
                continue;
            }
            iexamine::plant_seed( you, src_loc, itype_id( seed ) );
            return false;
        }
    } else if( reason == do_activity_reason::NEEDS_WATERING ) {
        iexamine::water_plant( you, src_loc );
        return false;
    } else if( reason == do_activity_reason::NEEDS_FERTILIZING ) {
        itype_id used_fertilizer = ccb::internal::crafting_split::get_first_fertilizer_itype( you, src );
        if( !used_fertilizer.is_null() ) {
            iexamine::fertilize_plant( you, src_loc, used_fertilizer );
        }
        return false;
    }
    return true;
}

bool multi_chop_planks_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{

    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_CHOPPING &&
        ccb::domains::character::has_unreserved_quality( you,  qual_AXE, 1 ) ) {
        if( chop_plank_activity( you, src_loc ) ) {
            return false;
        }
    }
    return true;
}

bool multi_butchery_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{

    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_BUTCHERING ||
        reason == do_activity_reason::NEEDS_BIG_BUTCHERING ) {
        if( butcher_corpse_activity( you, src_loc, reason ) ) {
            return false;
        }
    }
    return true;
}

bool multi_read_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms & )
{
    if( act_info.reason == do_activity_reason::NEEDS_BOOK_TO_LEARN ) {
        if( ccb::internal::crafting_split::start_automatic_reading( you,
                ccb::internal::crafting_split::carried_study_book( you ) ) ) {
            return false;
        }
    }
    return true;
}

bool multi_study_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &src, const tripoint_bub_ms & )
{
    if( act_info.reason == do_activity_reason::NEEDS_BOOK_TO_LEARN ) {
        // Recheck ownership, zone edits and physical book/reader before handing off.
        item_location book = ccb::internal::crafting_split::find_study_book( src, you );
        if( book && ccb::internal::crafting_split::start_automatic_reading( you, book ) ) {
            return false;
        }
        you.add_msg_player_or_npc( m_info, _( "You found no readable books at this location." ),
                                   _( "%s found no readable books at this location." ), you.disp_name() );
    }
    return true;
}

bool multi_build_construction_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc )
{
    const auto query = query_for( you );
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    const do_activity_reason &reason = act_info.reason;
    if( you.world() == nullptr || !you.world()->active_map_context() ||
        you.world()->zones() == nullptr ) {
        return true;
    }
    const zone_manager &mgr = *you.world()->zones();
    const zone_data *zone =
        mgr.get_zone_at( src, ccb::internal::crafting_split::get_zone_for_act( here, src_loc, mgr,
                         ACT_MULTIPLE_CONSTRUCTION, ccb::internal::crafting_split::act_item_fac_id( you ), &query ),
                         ccb::internal::crafting_split::act_item_fac_id( you ), &query );

    if( reason == do_activity_reason::CAN_DO_CONSTRUCTION ) {
        if( const partial_con *site = ccb::domains::maps::partial_con_at( here,  src_loc ) ) {
            if( &you == you.world()->primary_character() &&
                you.world()->mp_hooks() != nullptr &&
                you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
                return !you.world()->mp_hooks()->client_change_construction(
                           *you.world(), ccb::protocol::world_coord{ src.x(), src.y(), src.z() },
                           site->uid, false );
            }
            you.assign_activity( build_construction_activity_actor( src,
                                 &you != you.world()->primary_character() &&
                                 you.mind().activity.execution() == activity_execution::authoritative ? &you : nullptr ) );
            return false;
        }
        if( construction_activity( you, here, zone, src_loc, act_info ) ) {
            return false;
        }
    }
    return true;
}

bool multi_chop_trees_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_TREE_CHOPPING &&
        ccb::domains::character::has_unreserved_quality( you,  qual_AXE, 1 ) ) {
        if( chop_tree_activity( you, src_loc ) ) {
            return false;
        }
    }
    return true;
}

bool multi_fish_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_FISHING &&
        ccb::domains::character::has_unreserved_quality( you,  qual_FISHING_ROD, 1 ) ) {
        if( you.world() == nullptr ) {
            return true;
        }
        // we don't want to keep repeating the fishing activity, just piggybacking on this functions structure to find requirements.
        you.mind().activity = player_activity();
        item_location best_rod_loc( you, &ccb::domains::character::best_unreserved_item_with_quality( you,
                                    qual_FISHING_ROD ) );
        you.assign_activity( fish_activity_actor( best_rod_loc,
                             ccb::domains::game::get_fishable_locations_abs( *you.world(), MAX_VIEW_DISTANCE, src_loc ),
                             5_hours ) );
        return false;
    }
    return true;
}

bool multi_mine_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_MINING ) {
        // if have enough batteries to continue etc.
        if( mine_activity( you, src_loc ) ) {
            return false;
        }
    }
    return true;
}

bool multi_mop_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_MOP ) {
        if( mop_activity( you, src_loc ) ) {
            return false;
        }
    }
    return true;
}

bool multi_vehicle_deconstruct_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_VEH_DECONST ) {
        if( vehicle_activity( you, src_loc, you.mind().activity_vehicle_part_index, VEHICLE_REMOVE ) ) {
            return false;
        }
        you.mind().activity_vehicle_part_index = -1;
    }
    return true;
}

bool multi_vehicle_repair_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_VEH_REPAIR ) {
        if( vehicle_activity( you, src_loc, you.mind().activity_vehicle_part_index, VEHICLE_REPAIR ) ) {
            return false;
        }

        you.mind().activity_vehicle_part_index = -1;
    }
    return true;
}

bool multi_craft_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms & )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::NEEDS_CRAFT ) {
        // only npc is supported
        npc *p = you.as_npc();
        if( p ) {
            item_location to_craft = p->get_item_to_craft();
            if( to_craft && to_craft->is_craft() &&
                ccb::domains::character::lighting_craft_speed_multiplier( you,
                        ccb::domains::items::get_making( *( to_craft ) ) ) > 0 ) {
                player_activity act = player_activity( craft_activity_actor( to_craft, false ) );
                you.assign_activity( act );
                return false;
            }
        }
    }
    return true;
}

bool multi_disassemble_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();

    if( reason == do_activity_reason::NEEDS_DISASSEMBLE ) {
        map_stack items = here.i_at( src_loc );
        for( item &elem : items ) {
            if( ccb::domains::items::is_disassemblable( elem ) ) {
                // Disassemble the checked one.
                if( activity_helpers::activity_item_owned_by( elem, you ) ) {
                    const recipe &r = ( elem.typeId() == itype_disassembly ) ? ccb::domains::items::get_making( elem ) :
                                      recipe_dictionary::get_uncraft( elem.typeId() );
                    int const qty = std::max( 1, elem.typeId() == itype_disassembly ?
                                              ccb::domains::items::get_making_batch_size( elem ) :
                                              elem.charges );
                    player_activity act = player_activity( disassemble_activity_actor( r.time_to_craft_moves( you, {},
                                                           recipe_time_flag::ignore_proficiencies ) * qty ) );
                    act.targets.emplace_back( map_cursor( here, src_loc ), &elem );
                    act.placement = here.get_abs( src_loc );
                    act.position = qty;
                    act.index = false;
                    you.assign_activity( act );
                    break;
                }
            }
        }
        return false;
    }
    return true;
}
