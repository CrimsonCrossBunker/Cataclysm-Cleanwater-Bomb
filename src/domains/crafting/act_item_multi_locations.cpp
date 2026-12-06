#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activities/activity_item_handling.h" // IWYU pragma: associated

#include "domains/map/line.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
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
#include "domains/map/field_type.h"
#include "domains/map/fire.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/lightmap.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
static const activity_id ACT_MULTIPLE_CHOP_PLANKS( "ACT_MULTIPLE_CHOP_PLANKS" );
static const activity_id ACT_MULTIPLE_CHOP_TREES( "ACT_MULTIPLE_CHOP_TREES" );
static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
static const activity_id ACT_MULTIPLE_CRAFT( "ACT_MULTIPLE_CRAFT" );
static const activity_id ACT_MULTIPLE_DIS( "ACT_MULTIPLE_DIS" );
static const activity_id ACT_MULTIPLE_FARM( "ACT_MULTIPLE_FARM" );
static const activity_id ACT_MULTIPLE_FISH( "ACT_MULTIPLE_FISH" );
static const activity_id ACT_MULTIPLE_MINE( "ACT_MULTIPLE_MINE" );
static const activity_id ACT_MULTIPLE_MOP( "ACT_MULTIPLE_MOP" );
static const activity_id ACT_MULTIPLE_STUDY( "ACT_MULTIPLE_STUDY" );
static const activity_id ACT_VEHICLE_DECONSTRUCTION( "ACT_VEHICLE_DECONSTRUCTION" );
static const activity_id ACT_VEHICLE_REPAIR( "ACT_VEHICLE_REPAIR" );
static const zone_type_id zone_type_( "" );
static const zone_type_id zone_type_CHOP_TREES( "CHOP_TREES" );
static const zone_type_id zone_type_CONSTRUCTION_BLUEPRINT( "CONSTRUCTION_BLUEPRINT" );
static const zone_type_id zone_type_DISASSEMBLE( "DISASSEMBLE" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_FISHING_SPOT( "FISHING_SPOT" );
static const zone_type_id zone_type_LOOT_CORPSE( "LOOT_CORPSE" );
static const zone_type_id zone_type_LOOT_WOOD( "LOOT_WOOD" );
static const zone_type_id zone_type_MINING( "MINING" );
static const zone_type_id zone_type_MOPPING( "MOPPING" );
static const zone_type_id zone_type_STUDY_ZONE( "STUDY_ZONE" );
static const zone_type_id zone_type_VEHICLE_DECONSTRUCT( "VEHICLE_DECONSTRUCT" );
static const zone_type_id zone_type_VEHICLE_REPAIR( "VEHICLE_REPAIR" );

static std::vector<tripoint_bub_ms> route_best_workbench(
    const Character &you, const tripoint_bub_ms &dest )
{
    std::unordered_set<tripoint_bub_ms> passable_tiles;
    if( you.world() == nullptr || !you.world()->active_map_context() ||
        you.world()->creatures() == nullptr ) {
        return {};
    }
    map &here = you.world()->current_map();
    creature_tracker &creatures = *here.world()->creatures();
    for( const tripoint_bub_ms &tp : here.points_in_radius( dest, 1 ) ) {
        if( tp == you.pos_bub() || ( here.passable_through( tp ) && !creatures.creature_at( tp ) ) ) {
            passable_tiles.insert( tp );
        }
    }
    // Make sure current tile is at first
    // so that the "best" tile doesn't change on reaching our destination
    // if we are near the best workbench
    std::vector<tripoint_bub_ms> sorted =
        get_sorted_tiles_by_distance( you.pos_bub(), passable_tiles );

    const auto cmp = [&]( const tripoint_bub_ms & a, const tripoint_bub_ms & b ) {
        float best_bench_multi_a = 0.0f;
        float best_bench_multi_b = 0.0f;
        for( const tripoint_bub_ms &adj : here.points_in_radius( a, 1 ) ) {
            if( here.dangerous_field_at( adj ) ) {
                continue;
            }
            if( const cata::value_ptr<furn_workbench_info> &wb = here.furn( adj ).obj().workbench ) {
                if( wb->multiplier > best_bench_multi_a ) {
                    best_bench_multi_a = wb->multiplier;
                }
            } else if( const std::optional<vpart_reference> vp = here.veh_at(
                    adj ).part_with_feature( "WORKBENCH", true ) ) {
                if( const std::optional<vpslot_workbench> &wb_info = vp->part().info().workbench_info ) {
                    if( wb_info->multiplier > best_bench_multi_a ) {
                        best_bench_multi_a = wb_info->multiplier;
                    }
                } else {
                    debugmsg( "part '%s' with WORKBENCH flag has no workbench info", vp->part().name() );
                }
            }
        }
        for( const tripoint_bub_ms &adj : here.points_in_radius( b, 1 ) ) {
            if( here.dangerous_field_at( adj ) ) {
                continue;
            }
            if( const cata::value_ptr<furn_workbench_info> &wb = here.furn( adj ).obj().workbench ) {
                if( wb->multiplier > best_bench_multi_b ) {
                    best_bench_multi_b = wb->multiplier;
                }
            } else if( const std::optional<vpart_reference> vp = here.veh_at(
                    adj ).part_with_feature( "WORKBENCH", true ) ) {
                if( const std::optional<vpslot_workbench> &wb_info = vp->part().info().workbench_info ) {
                    if( wb_info->multiplier > best_bench_multi_b ) {
                        best_bench_multi_b = wb_info->multiplier;
                    }
                } else {
                    debugmsg( "part '%s' with WORKBENCH flag has no workbench info", vp->part().name() );
                }
            }
        }
        return best_bench_multi_a > best_bench_multi_b;
    };
    std::stable_sort( sorted.begin(), sorted.end(), cmp );
    if( sorted.front() == you.pos_bub() ) {
        // We are on the best tile
        return {};
    }
    for( const tripoint_bub_ms &tp : sorted ) {
        std::vector<tripoint_bub_ms> route =
            ccb::domains::maps::route( here,  you, pathfinding_target::point( tp ) );

        if( !route.empty() ) {
            return route;
        }
    }
    return {};

}

namespace ccb::internal::crafting_split
{
zone_type_id get_zone_for_act( const map &here, const tripoint_bub_ms &src_loc,
                               const zone_manager &mgr, const activity_id &act_id,
                               const faction_id &fac_id, const zone_query_context *query )
{
    zone_type_id ret = zone_type_;
    if( act_id == ACT_VEHICLE_DECONSTRUCTION ) {
        ret = zone_type_VEHICLE_DECONSTRUCT;
    }
    if( act_id == ACT_VEHICLE_REPAIR ) {
        ret = zone_type_VEHICLE_REPAIR;
    }
    if( act_id == ACT_MULTIPLE_CHOP_TREES ) {
        ret = zone_type_CHOP_TREES;
    }
    if( act_id == ACT_MULTIPLE_CONSTRUCTION ) {
        ret = zone_type_CONSTRUCTION_BLUEPRINT;
    }
    if( act_id == ACT_MULTIPLE_FARM ) {
        ret = zone_type_FARM_PLOT;
    }
    if( act_id == ACT_MULTIPLE_BUTCHER ) {
        ret = zone_type_LOOT_CORPSE;
    }
    if( act_id == ACT_MULTIPLE_CHOP_PLANKS ) {
        ret = zone_type_LOOT_WOOD;
    }
    if( act_id == ACT_MULTIPLE_FISH ) {
        ret = zone_type_FISHING_SPOT;
    }
    if( act_id == ACT_MULTIPLE_MINE ) {
        ret = zone_type_MINING;
    }
    if( act_id == ACT_MULTIPLE_MOP ) {
        ret = zone_type_MOPPING;
    }
    if( act_id == ACT_MULTIPLE_DIS ) {
        ret = zone_type_DISASSEMBLE;
    }
    if( act_id == ACT_MULTIPLE_STUDY ) {
        ret = zone_type_STUDY_ZONE;
    }
    if( src_loc != tripoint_bub_ms() && act_id == ACT_FETCH_REQUIRED ) {
        const zone_data *zd = mgr.get_zone_at( here.get_abs( src_loc ), false, fac_id, query );
        if( zd ) {
            ret = zd->get_type();
        }
    }
    return ret;
}
} // namespace ccb::internal::crafting_split

namespace multi_activity_actor
{

void prune_same_tile_locations( Character &you, std::unordered_set<tripoint_abs_ms> &src_set )
{
    if( you.world() == nullptr || you.world()->creatures() == nullptr ) {
        return;
    }
    for( auto src_set_iter = src_set.begin(); src_set_iter != src_set.end(); ) {
        bool skip = false;

        for( const npc &guy : you.world()->creatures()->all_npcs() ) {
            if( &guy == &you ) {
                continue;
            }
            if( guy.has_player_activity() && guy.mind().activity.placement == *src_set_iter ) {
                src_set_iter = src_set.erase( src_set_iter );
                skip = true;
                break;
            }
        }
        if( skip ) {
            continue;
        } else {
            ++src_set_iter;
        }
    }
}

void prune_dark_locations( Character &you, std::unordered_set<tripoint_abs_ms> &src_set,
                           const activity_id &act_id )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return;
    }
    map &here = you.world()->current_map();
    bool src_set_empty = src_set.empty();

    for( auto src_set_iter = src_set.begin(); src_set_iter != src_set.end(); ) {
        const tripoint_bub_ms set_pt = here.get_bub( *src_set_iter );
        if( you.fine_detail_vision_mod( set_pt ) > LIGHT_AMBIENT_DIM ) {
            src_set_iter = src_set.erase( src_set_iter );
            continue;
        }
        ++src_set_iter;
    }

    // if all pruned locations were too dark
    if( !src_set_empty && src_set.empty() ) {
        you.add_msg_if_player( m_info, _( "It is too dark to do the %s activity." ), act_id.c_str() );
    }
}
} // namespace multi_activity_actor

namespace ccb::internal::crafting_split
{
void prune_dangerous_field_locations( map &here, std::unordered_set<tripoint_abs_ms> &src_set )
{
    for( auto src_set_iter = src_set.begin(); src_set_iter != src_set.end(); ) {
        // remove dangerous tiles
        const tripoint_bub_ms set_pt = here.get_bub( *src_set_iter );
        if( here.dangerous_field_at( set_pt ) ) {
            src_set_iter = src_set.erase( src_set_iter );
            continue;
        }
        ++src_set_iter;
    }
}
} // namespace ccb::internal::crafting_split

namespace multi_activity_actor
{

std::unordered_set<tripoint_abs_ms> generic_locations( Character &you, const activity_id &act_id,
        const zone_query_context *query )
{
    const auto owned_query = active_zone_query( you );
    if( !query ) {
        query = &owned_query;
    }
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return {};
    }
    map &here = you.world()->current_map();
    zone_manager &mgr = *you.world()->zones();
    std::unordered_set<tripoint_abs_ms> src_set;

    zone_type_id zone_type = ccb::internal::crafting_split::get_zone_for_act(
        here, tripoint_bub_ms::zero, mgr, act_id,
        ccb::internal::crafting_split::act_item_fac_id( you ), query );
    src_set = mgr.get_near( zone_type, you.pos_abs(), MAX_VIEW_DISTANCE, nullptr,
                            ccb::internal::crafting_split::act_item_fac_id( you ),
                            query );

    // prune the set to remove tiles that are never gonna work out.
    ccb::internal::crafting_split::prune_dangerous_field_locations( here, src_set );
    if( !multi_activity_actor::can_do_in_dark( act_id ) ) {
        multi_activity_actor::prune_dark_locations( you, src_set, act_id );
    }
    return src_set;
}

std::unordered_set<tripoint_abs_ms> no_same_tile_locations( Character &you,
        const activity_id &act_id, const zone_query_context *query )
{
    std::unordered_set<tripoint_abs_ms> src_set = multi_activity_actor::generic_locations( you,
        act_id, query );
    multi_activity_actor::prune_same_tile_locations( you, src_set );

    return src_set;
}

} // namespace multi_activity_actor

std::unordered_set<tripoint_abs_ms>
multi_build_construction_activity_actor::multi_activity_locations(
    Character &you )
{
    const auto query = query_for( you );
    const activity_id act_id = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return {};
    }
    map &here = you.world()->current_map();

    // multiple construction will form a list of targets based on blueprint zones and unfinished constructions
    std::unordered_set<tripoint_abs_ms> src_set = multi_activity_actor::generic_locations( you,
        act_id, &query );
    for( const tripoint_bub_ms &elem : here.points_in_radius( you.pos_bub(), MAX_VIEW_DISTANCE ) ) {
        partial_con *pc = ccb::domains::maps::partial_con_at( here,  elem );
        if( pc ) {
            src_set.insert( here.get_abs( elem ) );
        }
    }
    ccb::internal::crafting_split::prune_dangerous_field_locations( here, src_set );
    multi_activity_actor::prune_same_tile_locations( you, src_set );
    multi_activity_actor::prune_dark_locations( you, src_set, act_id );

    return src_set;
}

std::unordered_set<tripoint_abs_ms> multi_read_activity_actor::multi_activity_locations(
    Character &you )
{
    const activity_id act_id = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return {};
    }
    map &here = you.world()->current_map();
    const tripoint_bub_ms localpos = you.pos_bub();
    std::unordered_set<tripoint_abs_ms> src_set;

    // anywhere well lit
    for( const tripoint_bub_ms &elem : here.points_in_radius( localpos, MAX_VIEW_DISTANCE ) ) {
        src_set.insert( here.get_abs( elem ) );
    }
    ccb::internal::crafting_split::prune_dangerous_field_locations( here, src_set );
    multi_activity_actor::prune_dark_locations( you, src_set, act_id );
    return src_set;
}

std::unordered_set<tripoint_abs_ms> multi_study_activity_actor::multi_activity_locations(
    Character &you )
{
    const auto query = query_for( you );
    const activity_id act_id = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return {};
    }
    map &here = you.world()->current_map();
    zone_manager &mgr = *you.world()->zones();
    const tripoint_abs_ms abspos = here.get_abs( you.pos_bub() );
    std::unordered_set<tripoint_abs_ms> src_set;

    std::unordered_set<tripoint_abs_ms> all_zone_tiles = mgr.get_near( zone_type_STUDY_ZONE, abspos,
        MAX_VIEW_DISTANCE, nullptr, ccb::internal::crafting_split::act_item_fac_id( you ), &query );
    for( const tripoint_abs_ms &zone_pos : all_zone_tiles ) {
        if( ccb::internal::crafting_split::find_study_book( zone_pos, you ) ) {
            src_set.insert( zone_pos );
        }
    }
    ccb::internal::crafting_split::prune_dangerous_field_locations( here, src_set );
    multi_activity_actor::prune_dark_locations( you, src_set, act_id );
    return src_set;
}

std::unordered_set<tripoint_abs_ms> multi_craft_activity_actor::multi_activity_locations(
    Character &you )
{
    const activity_id act_id = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return {};
    }
    map &here = you.world()->current_map();
    const tripoint_bub_ms localpos = you.pos_bub();
    std::unordered_set<tripoint_abs_ms> src_set;

    // Craft only with what is on the spot
    // TODO: add zone type like zone_type_CRAFT?
    src_set.insert( here.get_abs( localpos ) );
    ccb::internal::crafting_split::prune_dangerous_field_locations( here, src_set );
    multi_activity_actor::prune_dark_locations( you, src_set, act_id );

    return src_set;
}

std::unordered_set<tripoint_abs_ms> multi_fish_activity_actor::multi_activity_locations(
    Character &you )
{
    const auto query = query_for( you );
    const activity_id act_id = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return {};
    }
    map &here = you.world()->current_map();
    std::unordered_set<tripoint_abs_ms> src_set = multi_activity_actor::generic_locations( you,
        act_id, &query );

    for( auto src_set_iter = src_set.begin(); src_set_iter != src_set.end(); ) {
        const tripoint_bub_ms set_pt = here.get_bub( *src_set_iter );
        const ter_id &terrain_id = here.ter( set_pt );
        if( !terrain_id.obj().has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
            src_set_iter = src_set.erase( src_set_iter );
        } else {
            ++src_set_iter;
        }
    }
    return src_set;
}

std::unordered_set<tripoint_abs_ms> multi_mop_activity_actor::multi_activity_locations(
    Character &you )
{
    const auto query = query_for( you );
    const activity_id act_id = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return {};
    }
    map &here = you.world()->current_map();
    std::unordered_set<tripoint_abs_ms> src_set = multi_activity_actor::generic_locations( you,
        act_id, &query );
    for( auto src_set_iter = src_set.begin(); src_set_iter != src_set.end(); ) {
        const tripoint_bub_ms set_pt = here.get_bub( *src_set_iter );
        if( !ccb::domains::maps::mopsafe_field_at( here,  set_pt ) ) {
            src_set_iter = src_set.erase( src_set_iter );
            continue;
        }
        ++src_set_iter;
    }
    return src_set;
}

namespace multi_activity_actor
{

void activity_failure_message( Character &you, activity_id new_activity,
                               const requirement_failure_reasons &fail_reason, bool no_locations )
{

    if( no_locations ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because no suitable locations were found." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.no_path ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because no path to a suitable location could be found." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location_no_zone ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because no required zone was found." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location_blocking ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because the target location is blocked or cannot be reached." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location_no_skill ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                                  _( "%1$s failed to perform the %2$s activity because of insufficient skills." ),
                                  you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location_unknown_activity ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because the activity couldn't be found.  This is probably an error." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location_no_location ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because no suitable location could be found." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location_no_match ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because no criteria could be matched." ),
                 you.disp_name(), new_activity.c_str() );
    } else if( fail_reason.skip_location ) {
        // Assumed to have been reported already.
    } else if( fail_reason.no_craft_disassembly_location_route_found ) {
        ccb::sim::messages::push( you.world(),  m_neutral,
                 _( "%1$s failed to perform the %2$s activity because no path to a suitable crafting/disassembly location could be found." ),
                 you.disp_name(), new_activity.c_str() );
    }
}

//returns nullopt for no route to src_bub, true for restarted activity, false otherwise
std::optional<bool> route( Character &you, player_activity &act, const tripoint_bub_ms &src_bub,
                           requirement_failure_reasons &fail_reason, bool check_only )
{
    activity_id act_id = act.id();
    //route to destination if needed
    std::vector<tripoint_bub_ms> route_workbench;
    if( act_id == ACT_MULTIPLE_CRAFT || act_id == ACT_MULTIPLE_DIS ) {
        // returns empty vector if we can't reach best tile
        // or we are already on the best tile
        route_workbench = route_best_workbench( you, src_bub );
    }
    // If we are doing disassemble we need to stand on the "best" tile
    if( square_dist( you.pos_bub(), src_bub ) > 1 || !route_workbench.empty() ) {
        std::vector<tripoint_bub_ms> route;
        // find best workbench if possible
        if( !route_workbench.empty() ) {
            route = route_workbench;
        } else {
            route = route_adjacent( you, src_bub );
        }
        // check if we found path to source / adjacent tile
        if( route.empty() ) {
            check_npc_revert( you );
            fail_reason.no_craft_disassembly_location_route_found = true;
            return std::nullopt;
        }
        if( !check_only ) {
            if( you.get_moves() <= 0 ) {
                // Keep the current activity for the next turn. Reassigning it
                // would push another copy into the backlog for non-resumable
                // multi-activities such as crafting and disassembly.
                return true;
            }
            // set the destination and restart activity after player arrives there
            // we don't need to check for safe mode,
            // activity will be restarted only if
            // player arrives on destination tile
            ccb::domains::character::set_destination( you,  route, act );
            return true;
        }
    }
    return false;
}

bool out_of_moves( Character &you )
{
    if( you.get_moves() <= 0 ) {
        // Restart activity and break from cycle.
        you.mind().activity_vehicle_part_index = -1;
        return true;
    }
    return false;
}

void revert_npc_post_activity( Character &you, activity_id, bool no_locations )
{
    // if we got here, we need to revert otherwise NPC will be stuck in AI Limbo and have a head explosion.
    if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) &&
        ( you.mind().backlog.empty() || no_locations ) ) {
        /**
        * This should really be a debug message, but too many places rely on this broken behavior.
        * debugmsg( "Reverting %s activity for %s, probable infinite loop", activity_to_restore.c_str(),
        *           you.get_name() );
        */
        check_npc_revert( you );
    }
    you.mind().activity_vehicle_part_index = -1;
}

} //namespace multi_activity_actor

void requirement_failure_reasons::convert_requirement_check_result( requirement_check_result
        req_res )
{
    if( req_res == requirement_check_result::SKIP_LOCATION ) {
        skip_location = true;
    } else if( req_res == requirement_check_result::SKIP_LOCATION_NO_ZONE ) {
        skip_location_no_zone = true;
    } else if( req_res == requirement_check_result::SKIP_LOCATION_NO_SKILL ) {
        skip_location_no_skill = true;
    } else if( req_res == requirement_check_result::SKIP_LOCATION_BLOCKING ) {
        skip_location_blocking = true;
    } else if( req_res == requirement_check_result::SKIP_LOCATION_UNKNOWN_ACTIVITY ) {
        skip_location_unknown_activity = true;
    } else if( req_res == requirement_check_result::SKIP_LOCATION_NO_LOCATION ) {
        skip_location_no_location = true;
    } else if( req_res == requirement_check_result::SKIP_LOCATION_NO_MATCH ) {
        skip_location_no_match = true;
    }
}

bool requirement_failure_reasons::check_skip_location() const
{
    return
        skip_location ||
        skip_location_no_zone ||
        skip_location_no_skill ||
        skip_location_blocking ||
        skip_location_unknown_activity ||
        skip_location_no_location ||
        skip_location_no_match;
}
