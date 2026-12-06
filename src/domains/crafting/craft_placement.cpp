#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/choice_session.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"

using ccb::internal::crafting_split::craft_placement_target;
using ccb::internal::crafting_split::set_item_inventory;
using ccb::internal::crafting_split::set_item_map_or_vehicle;
using ccb::internal::crafting_split::wield_craft;

bool can_place_craft( const Character &ch, const item &craft,
                      std::optional<tripoint_bub_ms> target, bool always_start_on_ground )
{
    target = craft_placement_target( ch, target, always_start_on_ground );
    // With empty hands the placement path wields the craft without a menu.
    // Otherwise require a ground/cargo destination before the placement menu
    // offers to put the craft down.
    if( !target && ccb::domains::character::has_two_arms_lifting( ch ) && !ch.has_wield_conflicts( craft ) &&
        ch.can_wield( craft ).success() ) {
        return true;
    }

    if( ch.world() == nullptr || ch.world()->active_map_context() == nullptr ) {
        return false;
    }
    map &here = ch.world()->current_map();
    const tripoint_bub_ms pos = target.value_or( ch.pos_bub() );
    if( const std::optional<vpart_reference> vp = here.veh_at( pos ).cargo() ) {
        if( !vp->part().is_broken() && !vp->part().get_base().is_gun() &&
            vp->vehicle().get_items( vp->part() ).amount_can_fit( craft ) > 0 ) {
            return true;
        }
    }
    // Match set_item_map's overflow radius and normal solid-item placement
    // rules.  Checking before consumption is deliberately conservative: the
    // selected components may free more space when they are removed.
    for( const tripoint_bub_ms &tile : closest_points_first( pos, 2 ) ) {
        if( here.inbounds( tile ) &&
            !here.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, tile ) &&
            !here.has_flag( ter_furn_flag::TFLAG_NOITEM, tile ) &&
            here.i_at( tile ).amount_can_fit( craft ) > 0 ) {
            return true;
        }
    }
    return false;
}

bool can_place_selected_craft( const Character &who, const item &craft,
                               std::optional<tripoint_bub_ms> target, bool on_ground,
                               craft_placement placement )
{
    target = craft_placement_target( who, target, on_ground );
    if( placement == craft_placement::automatic ) {
        if( target ) {
            return can_place_craft( who, craft, target, on_ground );
        }
        if( !ccb::domains::character::has_two_arms_lifting( who ) ) {
            return can_place_craft( who, craft, who.pos_bub(), true );
        }
        return !who.has_wield_conflicts( craft ) && who.can_wield( craft ).success();
    }
    if( target ) {
        return false;
    }
    switch( placement ) {
        case craft_placement::wield:
            return ccb::domains::character::has_two_arms_lifting( who ) && who.can_wield( craft ).success() &&
                   ( !who.has_wield_conflicts( craft ) ||
                     who.can_unwield( *who.get_wielded_item() ).success() );
        case craft_placement::work_on_ground:
        case craft_placement::drop:
            return can_place_craft( who, craft, who.pos_bub(), true );
        case craft_placement::stash:
            return who.can_pickVolume( craft ) && ccb::domains::character::can_pickWeight( who,  craft, false );
        case craft_placement::automatic:
            break;
    }
    return false;
}

std::optional<craft_placement> query_craft_placement( Character &who, const item &craft,
        std::optional<tripoint_bub_ms> target, bool on_ground )
{
    if( can_place_selected_craft( who, craft, target, on_ground, craft_placement::automatic ) ) {
        return craft_placement::automatic;
    }
    if( craft_placement_target( who, target, on_ground ) ) {
        who.add_msg_if_player( _( "There is not enough room to place the in-progress craft.  "
                                  "Try a smaller batch or clear space nearby.  "
                                  "No components or tool charges have been consumed." ) );
        return std::nullopt;
    }
    const std::string prompt_text = string_format( pgettext( "in progress craft",
        "What to do with the %s?" ),
        craft.display_name() );
    const auto enabled = [&]( craft_placement choice ) {
        return can_place_selected_craft( who, craft, target, on_ground, choice );
    };
    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "wield_craft", _( "Wield it and start working." ), enabled( craft_placement::wield ) },
        { "drop_craft", _( "Put it down and start working." ), enabled( craft_placement::work_on_ground ) },
        { "stash", _( "Store it in your inventory." ), enabled( craft_placement::stash ) },
        { "drop", _( "Drop it on the ground." ), enabled( craft_placement::drop ) }
    };
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
        who.world(),
        ccb::protocol::ChoiceSpec::select_one(
            "crafting::place_craft_or_disassembly", prompt_text, options ) );
    if( ans == nullptr || ans->cancelled ) {
        return std::nullopt;
    }
    if( ans->selected_id == "wield" || ans->selected_id == "wield_craft" ||
        ( ans->selected_id.empty() && ans->selected_index == 0 ) ) {
        return craft_placement::wield;
    }
    if( ans->selected_id == "work_on_ground" || ans->selected_id == "drop_craft" ||
        ( ans->selected_id.empty() && ans->selected_index == 1 ) ) {
        return craft_placement::work_on_ground;
    }
    if( ans->selected_id == "stash" ||
        ( ans->selected_id.empty() && ans->selected_index == 2 ) ) {
        return craft_placement::stash;
    }
    return craft_placement::drop;
}

namespace ccb::internal::crafting_split
{

item_location place_craft_or_disassembly(
    Character &ch, item &craft, std::optional<tripoint_bub_ms> target,
    bool always_start_on_ground,
    std::optional<craft_placement> selected )
{
    item_location craft_in_world;

    if( always_start_on_ground ) {
        craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
        return craft_in_world;
    }

    target = craft_placement_target( ch, target, false );

    auto craft_wield = [&craft_in_world, &ch, &craft]() {
        if( std::optional<item_location> it_loc = wield_craft( ch, craft ) ) {
            craft_in_world = *it_loc;
        }  else {
            // This almost certainly shouldn't happen
            put_into_vehicle_or_drop( ch, item_drop_reason::tumbling, {craft} );
        }
    };

    if( selected && !target ) {
        switch( *selected ) {
            case craft_placement::automatic:
                if( ccb::domains::character::has_two_arms_lifting( ch ) && !ch.has_wield_conflicts( craft ) &&
                    ch.can_wield( craft ).success() ) {
                    craft_wield();
                } else {
                    craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
                }
                break;
            case craft_placement::wield:
                if( !ch.has_wield_conflicts( craft ) ) {
                    craft_wield();
                } else {
                    craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
                }
                break;
            case craft_placement::work_on_ground:
                craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
                break;
            case craft_placement::stash:
                set_item_inventory( ch, craft );
                break;
            case craft_placement::drop:
                put_into_vehicle_or_drop( ch, item_drop_reason::deliberate, { craft } );
                break;
        }
        return craft_in_world;
    }

    // Crafting without a workbench
    if( !target ) {
        if( !ccb::domains::character::has_two_arms_lifting( ch ) ) {
            craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
        } else if( !ch.has_wield_conflicts( craft ) ||
                   !( ch.world() != nullptr && &ch == &ch.world()->player() ) ) {
            craft_wield();
        } else {
            enum option : int {
                WIELD_CRAFT = 0,
                DROP_CRAFT,
                STASH,
                DROP
            };

            const std::string prompt_text = string_format( pgettext( "in progress craft",
                "What to do with the %s?" ),
                craft.display_name() );
            const bool can_wield_craft = ch.can_unwield( *ch.get_wielded_item() ).success();
            const std::string wield_label = string_format(
                                                _( "Dispose of your wielded %s and start working." ),
                                                ch.get_wielded_item()->tname() );
            const bool can_stash = ch.can_pickVolume( craft ) &&
                                   ccb::domains::character::can_pickWeight( ch,  craft, false );

            const std::vector<ccb::protocol::ChoiceOption> options = {
                { "wield_craft", wield_label, can_wield_craft },
                { "drop_craft", _( "Put it down and start working." ), true },
                { "stash", _( "Store it in your inventory." ), can_stash },
                { "drop", _( "Drop it on the ground." ), true }
            };
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                ch.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "crafting::place_craft_or_disassembly", prompt_text, options ) );
            option choice = DROP;
            if( ans != nullptr && !ans->cancelled ) {
                if( ans->selected_id == "wield_craft" || ans->selected_id == "wield" ||
                    ( ans->selected_id.empty() && ans->selected_index == 0 ) ) {
                    choice = WIELD_CRAFT;
                } else if( ans->selected_id == "drop_craft" || ans->selected_id == "work_on_ground" ||
                           ( ans->selected_id.empty() && ans->selected_index == 1 ) ) {
                    choice = DROP_CRAFT;
                } else if( ans->selected_id == "stash" ||
                           ( ans->selected_id.empty() && ans->selected_index == 2 ) ) {
                    choice = STASH;
                }
            }
            switch( choice ) {
                case WIELD_CRAFT: {
                    craft_wield();
                    break;
                }
                case DROP_CRAFT: {
                    craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
                    break;
                }
                case STASH: {
                    set_item_inventory( ch, craft );
                    break;
                }
                case DROP: {
                    put_into_vehicle_or_drop( ch, item_drop_reason::deliberate, {craft} );
                    break;
                }
            }
        }
    } else {
        // We have a workbench, put the item there.

        craft_in_world = set_item_map_or_vehicle( ch, *target, craft );
    }

    if( !craft_in_world ) {
        ch.add_msg_if_player( _( "Wield and activate the %s to start working." ), craft.tname() );
    }

    return craft_in_world;
}

} // namespace ccb::internal::crafting_split

std::pair<std::vector<const recipe *>, bool> recipes_from_cat( const recipe_subset
        &available_recipes, const crafting_category_id &cat, const std::string &subcat,
        const ccb::sim::WorldRuntime *const wr )
{
    if( subcat == "CSC_*_FAVORITE" ) {
        return std::make_pair( available_recipes.favorite( wr ), false );
    } else if( subcat == "CSC_*_RECENT" ) {
        return std::make_pair( available_recipes.recent( wr ), false );
    } else if( subcat == "CSC_*_HIDDEN" ) {
        return std::make_pair( available_recipes.hidden( wr ), true );
    } else {
        return std::make_pair( available_recipes.in_category( cat, subcat != "CSC_ALL" ? subcat : "" ),
                               false );
    }
}

namespace
{

generic_factory<crafting_category> craft_cat_list( "recipe_category" );

std::string get_cat_unprefixed( std::string_view prefixed_name )
{
    return std::string( prefixed_name.substr( 3, prefixed_name.size() - 3 ) );
}

} // namespace

generic_factory<crafting_category> &ccb::domains::registries::crafting_category_registry()
{
    return craft_cat_list;
}

template<>
const crafting_category &string_id<crafting_category>::obj() const
{
    return craft_cat_list.obj( *this );
}

template<>
bool string_id<crafting_category>::is_valid() const
{
    return craft_cat_list.is_valid( *this );
}

void load_recipe_category( const JsonObject &jsobj, const std::string &src )
{
    craft_cat_list.load( jsobj, src );
}

void crafting_category::finalize_all()
{
    craft_cat_list.finalize();
}

void crafting_category::load( const JsonObject &jo, std::string_view )
{
    // Ensure id is correct
    if( id.str().find( "CC_" ) != 0 ) {
        jo.throw_error( "Crafting category id has to be prefixed with 'CC_'" );
    }

    optional( jo, was_loaded, "is_hidden", is_hidden, false );
    optional( jo, was_loaded, "is_practice", is_practice, false );
    optional( jo, was_loaded, "is_building", is_building, false );
    optional( jo, was_loaded, "is_wildcard", is_wildcard, false );
    mandatory( jo, was_loaded, "recipe_subcategories", subcategories,
               auto_flags_reader<> {} );

    // Ensure subcategory ids are correct and remove dupes
    std::string cat_name = get_cat_unprefixed( id.str() );
    std::unordered_set<std::string> known;
    for( auto it = subcategories.begin(); it != subcategories.end(); ) {
        const std::string &subcat_id = *it;
        if( subcat_id.find( "CSC_" + cat_name + "_" ) != 0 && subcat_id != "CSC_ALL" ) {
            jo.throw_error( "Crafting sub-category id has to be prefixed with CSC_<category_name>_" );
        }
        if( known.find( subcat_id ) != known.end() ) {
            it = subcategories.erase( it );
            continue;
        }
        known.emplace( subcat_id );
        ++it;
    }
}

void reset_recipe_categories()
{
    craft_cat_list.reset();
}

const std::vector<std::string> *subcategories_for_category( const std::string &category )
{
    crafting_category_id cat( category );
    if( !cat.is_valid() ) {
        return nullptr;
    }
    return &cat->subcategories;
}
