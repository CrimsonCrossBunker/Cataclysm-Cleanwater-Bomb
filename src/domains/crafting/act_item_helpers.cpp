#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activity_item_handling.h" // IWYU pragma: associated

#include <line.h>
#include <type_id.h>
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

#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_action_guard.h"
#include "chopping_activity.h"
#include "clzones.h"
#include "zone_work.h"
#include "vehicle_uid.h"
#include "construction.h"
#include "coordinates.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enums.h"
#include "faction.h"
#include "field.h"
#include "field_type.h"
#include "fire.h"
#include "flag.h"
#include "game_constants.h"
#include "iexamine.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mtype.h"
#include "options.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "stomach.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_STUDY_ZONE( "STUDY_ZONE" );

namespace ccb::internal::crafting_split
{

faction_id act_item_fac_id( Character &you )
{
    faction const *fac = you.get_faction();
    return fac == nullptr ? faction_id() : fac->id;
}

static bool is_valid_study_book( const item_location &book, const Character &you,
                                 const std::set<skill_id> *skill_prefs, bool ignore_darkness = false )
{
    if( !book || !book->is_book() || book->get_use( "learn_spell" ) ||
        activity_helpers::activity_item_reserved_for_other( *book, you ) ) {
        return false;
    }
    // Automatic study stops once the operator can no longer learn from this book.
    if( you.has_identified( book->typeId() ) &&
        ccb::domains::character::get_book_mastery( you,  *book ) != book_mastery::LEARNING ) {
        return false;
    }
    if( skill_prefs && skill_prefs->count( book->type->book->skill ) == 0 ) {
        return false;
    }
    if( book.is_efile() ) {
        const item_location device = book.parent_item();
        if( !ccb::domains::items::ammo_sufficient( *(device),  &you ) ||
            activity_helpers::activity_item_reserved_for_other( *device, you ) ) {
            return false;
        }
    }
    if( ignore_darkness && ccb::domains::character::check_read_condition( you,  *book ) == read_condition_result::TOO_DARK ) {
        return true;
    }
    std::vector<std::string> reasons;
    return ccb::domains::character::get_book_reader( you,  *book, reasons ) != nullptr;
}

static item_location find_study_book_in( item_location location, const Character &you,
        const std::set<skill_id> *skills, bool ignore_darkness = false )
{
    if( !location || activity_helpers::activity_item_reserved_for_other( *location, you ) ) {
        return {};
    }
    if( is_valid_study_book( location, you, skills, ignore_darkness ) ) {
        return location;
    }
    for( const pocket_type pocket : {
             pocket_type::CONTAINER, pocket_type::E_FILE_STORAGE
         } ) {
        for( item *child : location->all_items_top( pocket ) ) {
            if( item_location found = find_study_book_in( item_location( location, child ), you, skills,
                ignore_darkness ) ) {
                return found;
            }
        }
    }
    return {};
}

item_location carried_study_book( Character &you, bool ignore_darkness )
{
    if( item_location book = find_study_book_in( you.get_wielded_item(), you, nullptr,
        ignore_darkness ) ) {
        return book;
    }
    for( const item_location &root : ccb::domains::character::top_items_loc( you ) ) {
        if( item_location book = find_study_book_in( root, you, nullptr, ignore_darkness ) ) {
            return book;
        }
    }
    return {};
}

item_location find_study_book( const tripoint_abs_ms &zone_pos, Character &you )
{
    const auto query = active_zone_query( you );
    ccb::sim::WorldRuntime *const world = you.world();
    if( world == nullptr || !world->active_map_context() || world->zones() == nullptr ) {
        return {};
    }
    map &here = world->current_map();
    const zone_data *zone = world->zones()->get_zone_at(
                                zone_pos, zone_type_STUDY_ZONE, act_item_fac_id( you ), &query );
    if( !zone || !zone->get_enabled() || !here.inbounds( zone_pos ) ) {
        return {};
    }
    const std::set<skill_id> *skill_prefs = zone->options().get_skill_preferences( you );
    const tripoint_bub_ms zone_loc = here.get_bub( zone_pos );
    for( item &root : here.i_at( zone_loc ) ) {
        if( item_location found = find_study_book_in( item_location( map_cursor( here, zone_loc ), &root ), you,
            skill_prefs ) ) {
            return found;
        }
    }
    return {};
}

bool start_automatic_reading( Character &you, item_location book )
{
    if( !is_valid_study_book( book, you, nullptr ) ) {
        return false;
    }
    std::vector<std::string> reasons;
    const Character *reader = ccb::domains::character::get_book_reader( you,  *book, reasons );
    if( !reader ) {
        return false;
    }
    item_location ereader = book.is_efile() ? book.parent_item() : item_location();
    if( ( you.world() != nullptr && &you == you.world()->primary_character() ) &&
        you.world()->mp_hooks() != nullptr &&
        you.world()->mp_hooks()->client_start_read( *you.world(), book, ereader, true,
                you.getID().get_value() ) ) {
        return true;
    }
    activity_helpers::reserve_activity_item( you, book );
    player_activity activity( read_activity_actor( you.time_to_read( *book, *reader ), book, ereader,
            true, you.getID().get_value() ) );
    activity.set_execution( you.mind().activity.execution() );
    you.assign_activity( activity );
    return true;
}

itype_id get_first_fertilizer_itype( Character &you, const tripoint_abs_ms &src )
{
    const auto query = active_zone_query( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return itype_id::NULL_ID();
    }
    const zone_manager &mgr = *you.world()->zones();
    std::vector<zone_data> zones = mgr.get_zones( zone_type_FARM_PLOT, src,
        act_item_fac_id( you ), &query );
    for( const zone_data &zone : zones ) {
        const itype_id fertilizer =
            zone.options().get_plot_fertilizer();
        if( fertilizer.is_valid() ) {
            std::vector<item_location> fertilizer_inv = ccb::domains::character::cache_get_items_with( you,  fertilizer );
            fertilizer_inv.erase( std::remove_if( fertilizer_inv.begin(), fertilizer_inv.end(),
            [&you]( const item_location & loc ) {
                return !loc || !craft_reservation::usable_by_automation( you.world(), *loc );
            } ), fertilizer_inv.end() );
            if( fertilizer_inv.empty() ) {
                continue;
            }
            return fertilizer_inv.front()->typeId();
        } else {
            // If the farm plot has no specific fertilizer configured,
            // fall back to any item with the FERTILIZER flag.
            std::vector<item_location> fertilizer_inv = ccb::domains::character::cache_get_items_with( you,  flag_FERTILIZER );
            if( fertilizer_inv.empty() ) {
                continue;
            }
            return fertilizer_inv.front()->typeId();
        }
    }
    return itype_id::NULL_ID();
}

void act_move_item( Character &you, item &it, const int quantity, const tripoint_bub_ms &src,
                    const tripoint_bub_ms &dest, const std::optional<vpart_reference> &vpr_src,
                    const activity_id &activity_to_restore )
{
    item leftovers = it;

    if( quantity != 0 && it.count_by_charges() ) {
        // Reinserting leftovers happens after item removal to avoid stacking issues.
        leftovers.charges = it.charges - quantity;
        if( leftovers.charges > 0 ) {
            it.charges = quantity;
        }
    } else {
        leftovers.charges = 0;
    }

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return;
    }
    map &here = you.world()->current_map();
    // Check that we can pick it up.
    if( !it.made_of_from_type( phase_id::LIQUID ) ) {
        you.mod_moves( -activity_helpers::move_cost( you, it, src, dest ) );
        if( activity_to_restore == ACT_FETCH_REQUIRED ) {
            activity_helpers::mark_activity_item( it, you );
        }
        const std::vector<item_location> moved = put_into_vehicle_or_drop_ret_locs(
                you, item_drop_reason::deliberate, { it }, &here, dest );
        if( activity_to_restore == ACT_FETCH_REQUIRED ) {
            for( const item_location &loc : moved ) {
                activity_helpers::reserve_activity_item( you, loc );
            }
        }
        // Remove from map or vehicle.
        if( vpr_src ) {
            vpr_src->vehicle().remove_item( vpr_src->part(), &it );
        } else {
            here.i_rem( src, &it );
        }
    }

    // If we didn't pick up a whole stack, put the remainder back where it came from.
    if( leftovers.charges > 0 ) {
        if( vpr_src ) {
            if( !vpr_src->vehicle().add_item( here, vpr_src->part(), leftovers ) ) {
                debugmsg( "SortLoot: Source vehicle failed to receive leftover charges." );
            }
        } else {
            here.add_item_or_charges( src, leftovers );
        }
    }
}

} // namespace ccb::internal::crafting_split
