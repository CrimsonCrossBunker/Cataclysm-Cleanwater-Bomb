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
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const flag_id json_flag_MOP( "MOP" );
static const quality_id qual_AXE( "AXE" );
static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_FISHING_ROD( "FISHING_ROD" );
static const quality_id qual_SAW_M( "SAW_M" );
static const quality_id qual_SAW_W( "SAW_W" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_trunk( "t_trunk" );

//common function for deconstruction/repair
static activity_reason_info vehicle_work_can_do( map &here, const activity_id &, Character &you,
        const tripoint_bub_ms &src_loc, std::vector<int> &already_working_indexes,
        vehicle *veh )
{
    if( !veh || veh->is_appliance() || std::abs( veh->velocity ) > 100 ) {
        return activity_reason_info::fail( do_activity_reason::NO_VEHICLE );
    }
    const auto check_character = [&]( const Character & other ) -> std::optional<do_activity_reason> {
        if( veh->player_in_control( here, other ) )
    {
        return do_activity_reason::NO_VEHICLE;
    }
    if( &other == &you )
    {
        return std::nullopt;
    }
    if( other.pos_bub() == src_loc )
    {
        return do_activity_reason::ALREADY_WORKING;
    }
    if( other.mind().activity.actor )
        {
            if( const auto index = other.mind().activity.actor->target_vehicle_part_index( *veh ) ) {
                already_working_indexes.push_back( *index );
            }
        }
        if( other.mind().activity && other.mind().activity.placement != player_activity::invalid_place )
    {
        const auto work_spot = here.get_bub( other.mind().activity.placement );
            if( work_spot == src_loc ) {
                return do_activity_reason::ALREADY_WORKING;
            }
            const vehicle *other_vehicle = veh_pointer_or_null( here.veh_at( work_spot ) );
            if( other_vehicle == veh && other.mind().activity_vehicle_part_index >= 0 ) {
                already_working_indexes.push_back( other.mind().activity_vehicle_part_index );
            }
        }
        return std::nullopt;
    };
    if( you.world() == nullptr || you.world()->primary_avatar() == nullptr ||
        you.world()->creatures() == nullptr ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    if( const auto blocked = check_character( you.world()->u() ) ) {
        return activity_reason_info::fail( *blocked );
    }
    for( const npc &other : you.world()->creatures()->all_npcs() ) {
        if( const auto blocked = check_character( other ) ) {
            return activity_reason_info::fail( *blocked );
        }
    }
    return activity_reason_info::ok( do_activity_reason::NO_ZONE );
}

activity_reason_info multi_vehicle_deconstruct_activity_actor::multi_activity_can_do(
    Character &you,
    const tripoint_bub_ms &src_loc )
{
    const activity_id act = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    std::vector<int> already_working_indexes;
    vehicle *veh = veh_pointer_or_null( here.veh_at( src_loc ) );

    activity_reason_info common_vehicle_work = vehicle_work_can_do( here, act, you, src_loc,
        already_working_indexes, veh );
    if( !common_vehicle_work.can_do ) {
        return common_vehicle_work;
    }
    do_activity_reason failed_work = common_vehicle_work.reason;

    // find out if there is a vehicle part here we can remove.
    std::vector<vehicle_part *> parts =
        veh->get_parts_at( &here, src_loc, "", part_status_flag::any );
    const craft_reservation_index *const res_idx =
        try_get_craft_reservations( here.world() != nullptr ? here.world() : you.world() );
    for( vehicle_part *part_elem : parts ) {
        const int vpindex = veh->index_of_part( part_elem, true );
        // if part is not on this vehicle, or if its attached to another part that needs to be removed first.
        if( vpindex < 0 || !ccb::domains::vehicles::topology::can_unmount( *(veh),  *part_elem ).success() ) {
            continue;
        }
        if( res_idx != nullptr &&
            res_idx->vehicle_part_reserved( part_elem->get_base().uid().get_value() ) ) {
            continue;
        }
        const vpart_info &vpinfo = part_elem->info();
        // If removing this part would make the vehicle non-flyable, avoid it
        if( ccb::domains::vehicles::kinematics::would_removal_prevent_flyable( *(veh),  *part_elem, you ) ) {
            return activity_reason_info::fail( do_activity_reason::WOULD_PREVENT_VEH_FLYING );
        }
        // this is the same part that somebody else wants to work on, or already is.
        if( std::find( already_working_indexes.begin(), already_working_indexes.end(),
                       vpindex ) != already_working_indexes.end() ) {
            continue;
        }
        // don't have skill to remove it
        if( !you.meets_skill_requirements( vpinfo.removal_skills ) ) {
            if( failed_work == do_activity_reason::NO_ZONE ) {
                failed_work = do_activity_reason::DONT_HAVE_SKILL;
            }
            continue;
        }
        item base( vpinfo.base_item );
        const units::mass max_lift = ccb::domains::character::best_nearby_lifting_assist( you,  src_loc );
        const bool use_aid = max_lift >= base.weight();
        const bool use_str = ccb::domains::character::can_lift( you,  base );
        if( !( use_aid || use_str ) ) {
            failed_work = do_activity_reason::NO_COMPONENTS;
            continue;
        }
        const requirement_data &reqs = vpinfo.removal_requirements();
        const temp_crafting_inventory &inv = you.crafting_inventory( false );

        const bool can_make = reqs.can_make_with_inventory( &you, inv, is_crafting_component );
        you.set_value( "veh_index_type", vpinfo.name() );
        // temporarily store the intended index, we do this so two NPCs don't try and work on the same part at same time.
        you.mind().activity_vehicle_part_index = vpindex;
        if( !can_make ) {
            return activity_reason_info::fail( do_activity_reason::NEEDS_VEH_DECONST );
        } else {
            return activity_reason_info::ok( do_activity_reason::NEEDS_VEH_DECONST );
        }
    }
    you.mind().activity_vehicle_part_index = -1;
    return activity_reason_info::fail( failed_work );
}

activity_reason_info multi_vehicle_repair_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{
    const activity_id act = get_type();
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    std::vector<int> already_working_indexes;
    vehicle *veh = veh_pointer_or_null( here.veh_at( src_loc ) );

    activity_reason_info common_vehicle_work = vehicle_work_can_do( here, act, you, src_loc,
        already_working_indexes, veh );
    if( !common_vehicle_work.can_do ) {
        return common_vehicle_work;
    }
    do_activity_reason failed_work = common_vehicle_work.reason;

    // find out if there is a vehicle part here we can repair.
    std::vector<vehicle_part *> parts = veh->get_parts_at( &here, src_loc, "", part_status_flag::any );
    for( vehicle_part *part_elem : parts ) {
        const vpart_info &vpinfo = part_elem->info();
        int vpindex = veh->index_of_part( part_elem, true );
        // if part is undamaged or beyond repair - can skip it.
        if( !part_elem->is_repairable() ) {
            continue;
        }
        // If repairing this part would make the vehicle non-flyable, avoid it
        if( ccb::domains::vehicles::kinematics::would_repair_prevent_flyable( *(veh),  *part_elem, you ) ) {
            return activity_reason_info::fail( do_activity_reason::WOULD_PREVENT_VEH_FLYING );
        }
        if( std::find( already_working_indexes.begin(), already_working_indexes.end(),
                       vpindex ) != already_working_indexes.end() ) {
            continue;
        }
        // don't have skill to repair it

        if( !you.meets_skill_requirements( vpinfo.repair_skills ) ) {
            if( failed_work == do_activity_reason::NO_ZONE ) {
                failed_work = do_activity_reason::DONT_HAVE_SKILL;
            }
            continue;
        }
        const requirement_data &reqs = vpinfo.repair_requirements();
        const temp_crafting_inventory &inv =
            you.crafting_inventory( src_loc, pickup_range - 1, false );
        const bool can_make = reqs.can_make_with_inventory( &you, inv, is_crafting_component );
        you.set_value( "veh_index_type", vpinfo.name() );
        // temporarily store the intended index, we do this so two NPCs don't try and work on the same part at same time.
        you.mind().activity_vehicle_part_index = vpindex;
        if( !can_make ) {
            return activity_reason_info::fail( do_activity_reason::NEEDS_VEH_REPAIR );
        } else {
            return activity_reason_info::ok( do_activity_reason::NEEDS_VEH_REPAIR );
        }
    }
    you.mind().activity_vehicle_part_index = -1;
    return activity_reason_info::fail( failed_work );
}

activity_reason_info multi_mine_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    if( !here.has_flag( ter_furn_flag::TFLAG_MINEABLE, src_loc ) ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    const bool is_wall_mining = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_WALL, src_loc );
    std::vector<item *> mining_inv = you.items_with( [&you, is_wall_mining]( const item & itm ) {
        return craft_reservation::usable_by_automation( you.world(), itm ) &&
               ( ( itm.has_flag( flag_DIG_TOOL ) && !itm.type->can_use( "JACKHAMMER" ) ) ||
                 ( itm.type->can_use( "JACKHAMMER" ) && ccb::domains::items::ammo_sufficient( itm,  &you ) &&
                   ( !is_wall_mining || itm.has_flag( flag_MULTI_DRILL ) ) ) );
    } );
    if( mining_inv.empty() ) {
        return activity_reason_info::fail( do_activity_reason::NEEDS_MINING );
    } else {
        return activity_reason_info::ok( do_activity_reason::NEEDS_MINING );
    }
}

activity_reason_info multi_mop_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    if( !ccb::domains::maps::terrain_moppable( here,  src_loc ) ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }

    // flag cache is fast negative only; a hit still pays for a filtered pass since the
    // cache can't express which mop a craft has claimed
    if( you.cache_has_item_with( json_flag_MOP ) &&
    !you.items_with( [&you]( const item & itm ) {
    return craft_reservation::usable_by_automation( you.world(), itm ) && itm.has_flag( json_flag_MOP );
    } ).empty() ) {
        return activity_reason_info::ok( do_activity_reason::NEEDS_MOP );
    } else {
        return activity_reason_info::fail( do_activity_reason::NEEDS_MOP );
    }
}

activity_reason_info multi_fish_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    if( !here.has_flag( ter_furn_flag::TFLAG_FISHABLE, src_loc ) ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    std::vector<item *> rod_inv = you.items_with( [&you]( const item & itm ) {
        return craft_reservation::usable_by_automation( you.world(), itm ) &&
               provider_quality_level( itm, qual_FISHING_ROD, &you, false ) >= 1;
    } );
    if( rod_inv.empty() ) {
        return activity_reason_info::fail( do_activity_reason::NEEDS_FISHING );
    } else {
        return activity_reason_info::ok( do_activity_reason::NEEDS_FISHING );
    }
}

activity_reason_info multi_chop_trees_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    const ter_id &t = here.ter( src_loc );
    if( t == ter_t_trunk || t == ter_t_stump || here.has_flag( ter_furn_flag::TFLAG_TREE, src_loc ) ) {
        if( ccb::domains::character::has_unreserved_quality( you,  qual_AXE ) ) {
            return activity_reason_info::ok( do_activity_reason::NEEDS_TREE_CHOPPING );
        } else {
            return activity_reason_info::fail( do_activity_reason::NEEDS_TREE_CHOPPING );
        }
    } else {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
}

activity_reason_info multi_butchery_activity_actor::multi_activity_can_do( Character &you,
        const tripoint_bub_ms &src_loc )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return activity_reason_info::fail( do_activity_reason::NO_ZONE );
    }
    map &here = you.world()->current_map();

    std::vector<item> corpses;
    int big_count = 0;
    int small_count = 0;
    for( const item &i : here.i_at( src_loc ) ) {
        // make sure nobody else is working on that corpse right now
        if( i.is_corpse() &&
            !activity_helpers::activity_item_reserved_for_other( i, you ) ) {
            const mtype corpse = *ccb::domains::items::get_mtype( i );
            if( corpse.size > creature_size::medium ) {
                big_count += 1;
            } else {
                small_count += 1;
            }
            corpses.push_back( i );
        }
    }
    if( corpses.empty() ) {
        return activity_reason_info::fail( do_activity_reason::NO_COMPONENTS );
    }
    bool b_rack_present = false;
    for( const tripoint_bub_ms &pt : here.points_in_radius( src_loc, 2 ) ) {
        if( here.has_flag_furn( ter_furn_flag::TFLAG_BUTCHER_EQ, pt ) ) {
            b_rack_present = true;
        }
    }
    if( !corpses.empty() ) {
        for( item &body : corpses ) {
            const mtype &corpse = *ccb::domains::items::get_mtype( body );
            if( character_has_butchery_empathy( you, corpse.id ) ) {
                return activity_reason_info::fail( do_activity_reason::REFUSES_THIS_WORK );
            }
        }
        if( big_count > 0 && small_count == 0 ) {
            if( !b_rack_present ) {
                return activity_reason_info::fail( do_activity_reason::NO_ZONE );
            }
            if( ccb::domains::character::has_unreserved_quality( you,  quality_id( qual_BUTCHER ), 1 ) &&
                ( ccb::domains::character::has_unreserved_quality( you,  qual_SAW_W ) ||
                  ccb::domains::character::has_unreserved_quality( you,  qual_SAW_M ) ) ) {
                return activity_reason_info::ok( do_activity_reason::NEEDS_BIG_BUTCHERING );
            } else {
                return activity_reason_info::fail( do_activity_reason::NEEDS_BIG_BUTCHERING );
            }
        }
        if( ( big_count > 0 && small_count > 0 ) || ( big_count == 0 ) ) {
            // there are small corpses here, so we can ignore any big corpses here for the moment.
            if( ccb::domains::character::has_unreserved_quality( you,  qual_BUTCHER, 1 ) ) {
                return activity_reason_info::ok( do_activity_reason::NEEDS_BUTCHERING );
            } else {
                return activity_reason_info::fail( do_activity_reason::NEEDS_BUTCHERING );
            }
        }
    }
    return activity_reason_info::fail( do_activity_reason::NO_ZONE );
}
