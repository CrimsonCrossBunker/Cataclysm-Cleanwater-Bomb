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
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_world_ops.h"

static const flag_id json_flag_CUT_HARVEST( "CUT_HARVEST" );
static const itype_id itype_disassembly( "disassembly" );
static const itype_id itype_log( "log" );
static const quality_id qual_AXE( "AXE" );
static const quality_id qual_DIG( "DIG" );
static const quality_id qual_GRASS_CUT( "GRASS_CUT" );
static const zone_type_id zone_type_CONSTRUCTION_BLUEPRINT( "CONSTRUCTION_BLUEPRINT" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_STUDY_ZONE( "STUDY_ZONE" );

namespace
{

bool _can_construct(
    const map &here, tripoint_bub_ms const &loc, construction_id const &idx, construction const &check,
    std::optional<construction_id> const &part_con_idx )
{
    return ( part_con_idx && *part_con_idx == check.id ) ||
           ( ( check.pre_terrain.find( idx->post_terrain ) == check.pre_terrain.end() ) &&
             can_construct( here, check, loc ) );
}

construction const *
_find_alt_construction( const map &here, tripoint_bub_ms const &loc, construction_id const &idx,
                        std::optional<construction_id> const &part_con_idx,
                        std::function<bool( construction const & )> const &filter )
{
    std::vector<const construction *> cons = constructions_by_filter( filter );
    for( construction const *el : cons ) {
        if( _can_construct( here, loc, idx, *el, part_con_idx ) ) {
            return el;
        }
    }
    return nullptr;
}

template <class ID>
ID _get_id( construction_id const &idx )
{
    return idx->post_terrain.empty() ? ID() : ID( idx->post_terrain );
}

construction const *_find_prereq( const map &here, tripoint_bub_ms const &loc,
                                  construction_id const &target,
                                  std::optional<construction_id> const &part_con_idx )
{
    // Search all variants breadth-first. A depth-first walk can choose to build
    // a coffin and grave before noticing that the required pit can be dug here.
    using search_node = std::pair<construction_id, construction_id>;
    std::deque<search_node> pending;
    std::set<search_node> checked;
    for( const construction *variant : constructions_by_group( target->group ) ) {
        pending.emplace_back( variant->id, variant->id );
    }
    while( !pending.empty() ) {
        const construction_id idx = pending.front().first;
        const construction_id top_idx = pending.front().second;
        pending.pop_front();
        if( !checked.emplace( idx, top_idx ).second ) {
            continue;
        }
        const std::vector<const construction *> cons = constructions_by_filter( [&idx, &top_idx](
        construction const & it ) {
            furn_id const f = top_idx->post_is_furniture ? _get_id<furn_id>( top_idx ) : furn_id();
            ter_id const t = top_idx->post_is_furniture ? ter_id() : _get_id<ter_id>( top_idx );
            return it.group != idx->group && !it.post_terrain.empty() &&
                   ( idx->pre_terrain.find( it.post_terrain ) != idx->pre_terrain.end() ) &&
                   // Do not undo the result of the requested construction.
                   ( it.pre_terrain.find( top_idx->post_terrain ) == it.pre_terrain.end() ) &&
                   ( it.pre_flags.empty() || !has_pre_flags( it, f, t ) );
        } );
        for( const construction *candidate : cons ) {
            if( _can_construct( here, loc, idx, *candidate, part_con_idx ) ) {
                return candidate;
            }
            if( !candidate->pre_terrain.empty() || !candidate->pre_flags.empty() ) {
                pending.emplace_back( candidate->id, top_idx );
            }
        }
    }
    return nullptr;
}

bool already_done( const map &here, construction const &build, tripoint_bub_ms const &loc )
{
    const furn_id &furn = here.furn( loc );
    const ter_id &ter = here.ter( loc );
    return !build.post_terrain.empty() &&
           ( ( !build.post_is_furniture && ter_id( build.post_terrain ) == ter ) ||
             ( build.post_is_furniture && furn_id( build.post_terrain ) == furn ) );
}

} // namespace

static activity_reason_info find_base_construction(
    Character &you,
    const tripoint_bub_ms &inv_from_loc,
    const tripoint_bub_ms &loc,
    const std::optional<construction_id> &part_con_idx,
    const construction_id &idx )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    const map &here = you.world()->current_map();
    if( already_done( here, idx.obj(), loc ) ) {
        return activity_reason_info::build( do_activity_reason::ALREADY_DONE, false, idx->id );
    }
    bool cc = can_construct( here, idx.obj(), loc );
    construction const *con = nullptr;

    if( !cc ) {
        // try to build a variant from the same group
        con = _find_alt_construction( here, loc, idx, part_con_idx, [&idx]( construction const & it ) {
            return it.group == idx->group;
        } );
        if( !idx->strict && con == nullptr ) {
            con = _find_prereq( here, loc, idx, part_con_idx );
        }
        cc = con != nullptr;
    }

    const construction &build = con == nullptr ? idx.obj() : *con;
    if( already_done( here, build, loc ) ) {
        return activity_reason_info::build( do_activity_reason::ALREADY_DONE, false, build.id );
    }
    if( !you.meets_skill_requirements( build ) ) {
        return activity_reason_info::build( do_activity_reason::DONT_HAVE_SKILL, false, build.id );
    }
    //if there's an appropriate partial construction on the tile, then we can work on it, no need to check inventories.
    if( part_con_idx ) {
        if( *part_con_idx != build.id ) {
            //have a partial construction which is not leading to the required construction
            return activity_reason_info::build( do_activity_reason::BLOCKING_TILE, false, idx );
        }
        return activity_reason_info::build( do_activity_reason::CAN_DO_CONSTRUCTION, true, build.id );
    }
    if( !cc ) {
        return activity_reason_info::build( do_activity_reason::BLOCKING_TILE, false, idx );
    }
    const temp_crafting_inventory &inv = you.crafting_inventory( inv_from_loc, pickup_range );
    if( !player_can_build( you, inv, build, true ) ) {
        //can't build with current inventory, do not look for pre-req
        return activity_reason_info::build( do_activity_reason::NO_COMPONENTS, false, build.id );
    }
    return activity_reason_info::build( do_activity_reason::CAN_DO_CONSTRUCTION, true, build.id );
}

activity_reason_info multi_read_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms & )
{
    if( ccb::internal::crafting_split::carried_study_book( you, true ) ) {
        return activity_reason_info::ok( do_activity_reason::NEEDS_BOOK_TO_LEARN );
    }
    return activity_reason_info::fail( do_activity_reason::ALREADY_DONE );
}

activity_reason_info multi_study_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{
    const auto query = query_for( you );
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    const map &here = you.world()->current_map();
    zone_manager &mgr = *you.world()->zones();
    const tripoint_abs_ms abspos = here.get_abs( src_loc );
    if( !mgr.has( zone_type_STUDY_ZONE, abspos, ccb::internal::crafting_split::act_item_fac_id( you ),
                  &query ) ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }

    item_location book = ccb::internal::crafting_split::find_study_book( abspos, you );
    if( book ) {
        activity_helpers::reserve_activity_item( you, book );
        return activity_reason_info::ok( do_activity_reason::NEEDS_BOOK_TO_LEARN );
    }

    return activity_reason_info::fail( do_activity_reason::ALREADY_DONE );
}

activity_reason_info multi_chop_planks_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();
    //are there even any logs there?
    for( item &i : here.i_at( src_loc ) ) {
        if( i.typeId() == itype_log ) {
            // do we have an axe?
            if( ccb::domains::character::has_unreserved_quality( you,  qual_AXE, 1 ) ) {
                return activity_reason_info::ok( do_activity_reason::NEEDS_CHOPPING );
            } else {
                return activity_reason_info::fail( do_activity_reason::NEEDS_CHOPPING );
            }
        }
    }
    return activity_reason_info::fail( do_activity_reason::NO_ZONE );
}

activity_reason_info multi_build_construction_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{
    const auto query = query_for( you );

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();
    zone_manager &mgr = *you.world()->zones();
    std::vector<zone_data> zones;

    zones = mgr.get_zones( zone_type_CONSTRUCTION_BLUEPRINT,
                           here.get_abs( src_loc ), ccb::internal::crafting_split::act_item_fac_id( you ), &query );
    const partial_con *part_con = ccb::domains::maps::partial_con_at( here,  src_loc );
    std::optional<construction_id> part_con_idx;
    if( part_con ) {
        part_con_idx = part_con->id;
    }

    tripoint_bub_ms nearest_src_loc;
    if( square_dist( you.pos_bub(), src_loc ) == 1 ) {
        nearest_src_loc = you.pos_bub();
    } else {
        std::vector<tripoint_bub_ms> const route = route_adjacent( you, src_loc );
        if( route.empty() ) {
            return activity_reason_info::fail( do_activity_reason::BLOCKING_TILE );
        }
        nearest_src_loc = route.back();
    }
    if( !zones.empty() ) {
        const construction_id index = zones.front().options().get_blueprint_index();
        return find_base_construction( you, nearest_src_loc, src_loc, part_con_idx,
                                       index );
    }
    return activity_reason_info::fail( do_activity_reason::NO_ZONE );
}
activity_reason_info multi_farm_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{
    const auto query = query_for( you );

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    if( you.world() == nullptr || !you.world()->active_map_context() ||
        you.world()->zones() == nullptr || you.world()->weather() == nullptr ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    // Synchronize furniture flag and effective growth time before deciding
    // what this farm tile needs.
    ccb::domains::maps::grow_plant( here,  src_loc );

    zone_manager &mgr = *you.world()->zones();
    std::vector<zone_data> zones;

    zones = mgr.get_zones( zone_type_FARM_PLOT, here.get_abs( src_loc ),
                           ccb::internal::crafting_split::act_item_fac_id( you ), &query );
    for( const zone_data &zone : zones ) {
        const itype_id seed = zone.options().get_plot_seed();
        ret_val<void>can_plant = !seed.is_empty() ?
                                 warm_enough_to_plant( *here.world()->weather(), src_loc,
                                     seed ) : ret_val<void>::make_success();

        if( iexamine::is_plant_overgrown( here, src_loc ) ) {
            return activity_reason_info::ok( do_activity_reason::NEEDS_CLEARING );
        }

        if( iexamine::is_plant_harvestable( here, src_loc ) ) {
            map_stack items = here.i_at( src_loc );
            const map_stack::iterator seed_iter =
            std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.is_seed();
            } );
            if( seed_iter == items.end() ) {
                debugmsg( "Missing seed item at %s", src_loc.to_string() );
                return activity_reason_info::fail( do_activity_reason::ALREADY_DONE );
            } else if( seed_iter->has_flag( json_flag_CUT_HARVEST ) ) {
                // The plant in this location needs a grass cutting tool.
                if( ccb::domains::character::has_unreserved_quality( you,  quality_id( qual_GRASS_CUT ), 1 ) ) {
                    return activity_reason_info::ok( do_activity_reason::NEEDS_CUT_HARVESTING );
                } else {
                    return activity_reason_info::fail( do_activity_reason::NEEDS_CUT_HARVESTING );
                }
            } else {
                // We can harvest this plant without any tools.
                return activity_reason_info::ok( do_activity_reason::NEEDS_HARVESTING );
            }
        }
        // there's a plant that isn't overgrown or harvestable, water it if needed and possible
        else if( here.has_flag_furn( ter_furn_flag::TFLAG_PLANT, src_loc ) &&
                 iexamine::can_water_plant( you, src_loc ) ) {
            return activity_reason_info::ok( do_activity_reason::NEEDS_WATERING );
        }
        // there's a plant that isn't overgrown or harvestable, apply fertilizer if possible
        else if( here.has_flag_furn( ter_furn_flag::TFLAG_PLANT, src_loc ) &&
                 multi_farm_activity_actor::can_fertilize( you, src_loc ).success() &&
                 !ccb::internal::crafting_split::get_first_fertilizer_itype( you,
                         here.get_abs( src_loc ) ).is_null() ) {
            return activity_reason_info::ok( do_activity_reason::NEEDS_FERTILIZING );
        } else if( here.has_flag( ter_furn_flag::TFLAG_PLOWABLE, src_loc ) && !here.has_furn( src_loc ) ) {
            if( ccb::domains::character::has_unreserved_quality( you,  qual_DIG, 1 ) ) {
                // we have a shovel/hoe already, great
                return activity_reason_info::ok( do_activity_reason::NEEDS_TILLING );
            } else {
                // we need a shovel/hoe
                return activity_reason_info::fail( do_activity_reason::NEEDS_TILLING );
            }
            // do we have the required seed on our person?
            // If its a farm zone with no specified seed, and we've checked for tilling and harvesting.
            // then it means no further work can be done here
        } else if( !seed.is_empty() &&
                   can_plant.success() &&
                   here.has_flag_ter_or_furn( seed->seed->required_terrain_flag, src_loc ) ) {
            if( here.has_items( src_loc ) ) {
                return activity_reason_info::fail( do_activity_reason::BLOCKING_TILE );
            } else {
                if( you.cache_has_item_with( "is_seed", &item::is_seed, [&seed, &you]( const item & it ) {
                return it.typeId() == itype_id( seed ) &&
                           craft_reservation::usable_by_automation( you.world(), it );
                } ) ) {
                    return activity_reason_info::ok( do_activity_reason::NEEDS_PLANTING );
                }
                // didn't find the seed, but maybe there are overlapping farm zones
                // and another of the zones is for a seed that we have
                // so loop again, and return false once all zones are done.
            }

        } else {
            // Extra, specific messaging returned from warm_enough_to_plant()
            if( !can_plant.success() ) {
                you.add_msg_if_player( can_plant.c_str() );
            }
            // can't plant, till or harvest
            return activity_reason_info::fail( do_activity_reason::ALREADY_DONE );
        }

    }
    // looped through all zones, and only got here if its plantable, but have no seeds.
    return activity_reason_info::fail( do_activity_reason::NEEDS_PLANTING );
}

activity_reason_info fetch_required_activity_actor::multi_activity_can_do( Character &,
        const tripoint_bub_ms & )
{
    // We check if it's possible to get all the requirements for fetching at two other places:
    // 1. before we even assign the fetch activity and;
    // 2. when we form the src_set to loop through at the beginning of the fetch activity.
    return activity_reason_info::ok( do_activity_reason::CAN_DO_FETCH );
}

activity_reason_info multi_craft_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{
    // only npc is supported
    npc *p = you.as_npc();
    if( p ) {
        item_location to_craft = p->get_item_to_craft();
        if( to_craft && to_craft->is_craft() ) {
            const temp_crafting_inventory &inv = you.crafting_inventory( src_loc, pickup_range, false );
            const recipe &r = ccb::domains::items::get_making( *(to_craft) );
            std::vector<std::vector<item_comp>> item_comp_vector =
                ccb::domains::items::get_continue_reqs( *(to_craft) ).get_components();
            std::vector<std::vector<quality_requirement>> quality_comp_vector;
            std::vector<std::vector<tool_comp>> tool_comp_vector;
            if( r.has_steps() ) {
                // Step recipes consume tools per step; gate continuation on the
                // current step's tools and qualities plus the recipe-root tools,
                // not the whole recipe, so a later step's tool cannot block the
                // current one.
                const int n_steps = static_cast<int>( r.steps().size() );
                const int cur = std::clamp( ccb::domains::items::get_current_step( *(to_craft) ), 0, n_steps - 1 );
                const recipe_step &step = r.steps()[cur];
                const requirement_data &root = r.root_requirements();
                quality_comp_vector = step.requirements.get_qualities();
                const std::vector<std::vector<quality_requirement>> &root_quals = root.get_qualities();
                quality_comp_vector.insert( quality_comp_vector.end(), root_quals.begin(),
                                            root_quals.end() );
                tool_comp_vector = step.requirements.get_tools();
                const std::vector<std::vector<tool_comp>> &root_tools = root.get_tools();
                tool_comp_vector.insert( tool_comp_vector.end(), root_tools.begin(), root_tools.end() );
            } else {
                quality_comp_vector = r.simple_requirements().get_qualities();
                tool_comp_vector = r.simple_requirements().get_tools();
            }
            requirement_data req = requirement_data( tool_comp_vector, quality_comp_vector, item_comp_vector );
            if( req.can_make_with_inventory( &you, inv, is_crafting_component ) ) {
                return activity_reason_info::ok( do_activity_reason::NEEDS_CRAFT );
            } else {
                return activity_reason_info( do_activity_reason::NEEDS_CRAFT, false, req );
            }
        }
    }
    return activity_reason_info::fail( do_activity_reason::ALREADY_DONE );
}

activity_reason_info multi_disassemble_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();
    // Is there anything to be disassembled?
    const temp_crafting_inventory &inv = you.crafting_inventory( src_loc, pickup_range, false );
    requirement_data req;
    for( item &i : here.i_at( src_loc ) ) {
        // Skip items marked by other ppl.
        if( activity_helpers::activity_item_reserved_for_other( i, you ) ) {
            continue;
        }
        //unmark the item before check
        activity_helpers::clear_activity_item( i );
        if( ccb::domains::items::is_disassemblable( i ) ) {
            // Are the requirements fulfilled?
            const recipe &r = recipe_dictionary::get_uncraft( ( i.typeId() == itype_disassembly ) ?
                i.components.only_item().typeId() : i.typeId() );
            req = r.disassembly_requirements();
            if( !std::all_of( req.get_qualities().begin(),
            req.get_qualities().end(), [&inv, &you]( const std::vector<quality_requirement> &cur ) {
            return cur.empty() ||
                std::any_of( cur.begin(), cur.end(), [&inv, &you]( const quality_requirement & curr ) {
                    return curr.has( &you, inv, return_true<item> );
                } );
            } ) ) {
                continue;
            }
            if( !std::all_of( req.get_tools().begin(),
            req.get_tools().end(), [&inv, &you]( const std::vector<tool_comp> &cur ) {
            return cur.empty() || std::any_of( cur.begin(), cur.end(), [&inv, &you]( const tool_comp & curr ) {
                    return  curr.has( &you, inv, return_true<item> );
                } );
            } ) ) {
                continue;
            }
            // check passed, mark the item
            activity_helpers::reserve_activity_item( you, item_location( map_cursor( here, src_loc ), &i ) );
            return activity_reason_info::ok( do_activity_reason::NEEDS_DISASSEMBLE );
        }
    }
    if( !req.is_null() || !req.is_empty() ) {
        // need tools
        return activity_reason_info( do_activity_reason::NEEDS_DISASSEMBLE, false, req );
    } else {
        // nothing to disassemble
        return activity_reason_info::fail( do_activity_reason::NO_COMPONENTS );
    }
}
