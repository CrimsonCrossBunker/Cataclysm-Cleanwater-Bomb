#include "domains/crafting/crafting.h"
#include "sim/world/choice_session.h"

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
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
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
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_items_ops.h"

static const itype_id itype_disassembly( "disassembly" );

using ccb::internal::crafting_split::craft_placement_target;
using ccb::internal::crafting_split::deliver_immediate_disassembly_liquids;
using ccb::internal::crafting_split::disassembly_extra;
using ccb::internal::crafting_split::place_disassembly_result;
using ccb::internal::crafting_split::strip_disassembly_contents;

ret_val < void > ccb::domains::character::can_disassemble( const Character &char_self,  const item &obj,
        const temp_crafting_inventory &inv )
{
    if( !ccb::domains::items::is_disassemblable( obj ) ) {
        return ret_val < void >::make_failure( _( "You cannot disassemble this." ) );
    }

    const recipe &r = recipe_dictionary::get_uncraft( ( obj.typeId() == itype_disassembly ) ?
        obj.components.only_item().typeId() : obj.typeId() );

    // check sufficient light
    if( ccb::domains::character::lighting_craft_speed_multiplier( char_self,  r ) == 0.0f ) {
        return ret_val < void >::make_failure( _( "You can't see to craft!" ) );
    }

    // refuse to disassemble rotten items
    if( ccb::domains::items::goes_bad( obj ) && ccb::domains::items::rotten( obj ) ) {
        return ret_val < void >::make_failure( _( "It's too rotten to salvage anything." ) );
    }

    // refuse to disassemble items containing monsters/pets
    std::string monster = obj.get_var( "contained_name" );
    if( !monster.empty() ) {
        return ret_val < void >::make_failure(
                   _( "You must remove the %s before you can disassemble this." ),
                   monster );
    }

    if( !obj.is_ammo() ) { //we get ammo quantity to disassemble later on
        if( obj.count_by_charges() ) {
            // Create a new item to get the default charges
            int qty = 0;
            // it should always only create one item if batch size is 1, but just to be sure loop over results
            for( item &it : r.create_results() ) {
                qty += it.charges;
            }
            if( obj.charges < qty ) {
                const char *msg = n_gettext( "You need at least %d charge of %s.",
                                             "You need at least %d charges of %s.", qty );
                return ret_val < void >::make_failure( msg, qty, obj.tname() );
            }
        }
    }
    const requirement_data &dis = r.disassembly_requirements();

    for( const auto &opts : dis.get_qualities() ) {
        for( const quality_requirement &qual : opts ) {
            if( !qual.has( (&char_self), inv, return_true < item > ) ) {
                // Here should be no dot at the end of the string as 'to_string()' provides it.
                return ret_val < void >::make_failure( _( "You need %s" ), qual.to_string() );
            }
        }
    }

    for( const auto &opts : dis.get_tools() ) {
        const bool found = std::any_of( opts.begin(), opts.end(),
        [&]( const tool_comp & tool ) {
            return ( tool.count <= 0 && inv.has_tools( tool.type, 1 ) ) ||
                   ( tool.count  > 0 && inv.has_charges( tool.type, tool.count ) );
        } );

        if( !found ) {
            const tool_comp &tool_required = opts.front();
            if( tool_required.count <= 0 ) {
                return ret_val < void >::make_failure( _( "You need %s." ),
                                                       item::nname( tool_required.type ) );
            } else {
                //~ %1$s: tool name, %2$d: needed charges
                return ret_val < void >::make_failure( n_gettext( "You need a %1$s with %2$d charge.",
                        "You need a %1$s with %2$d charges.", tool_required.count ),
                                                       item::nname( tool_required.type ),
                                                       tool_required.count );
            }
        }
    }

    return ret_val < void >::make_success();
}

item_location ccb::domains::character::create_in_progress_disassembly( Character &char_self,  item_location target,
        const disassembly_preparation *preparation, std::vector < item_location > *liquids )
{
    if( !accessible_disassembly( char_self, target ) || !ccb::domains::items::is_disassemblable( *(target) ) ) {
        return {};
    }
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return {};
    }
    const character_action_guard lifetime( char_self );
    map &here = char_self.world()->current_map();
    const auto context = here.get_context_reference();
    const auto generation = char_self.mind().activity.identity_generation();
    const tripoint_abs_ms origin = char_self.pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && char_self.mind().activity.identity_generation() == generation &&
               char_self.pos_abs() == origin;
    };
    const bool resume = target->typeId() == itype_disassembly;
    const int quantity = resume ? ccb::domains::items::get_making_batch_size( *( target ) ) : std::max(
                             1, char_self.mind().activity.position );
    if( quantity <= 0 || ( !resume && quantity > target->count() ) ) {
        return {};
    }
    const time_point now = calendar::now( char_self.world() != nullptr ? char_self.world() :
                                          here.world() );
    item original( *target );
    item stripped( original );
    std::vector < disassembly_extra > extras;
    if( !resume ) {
        strip_disassembly_contents( stripped, &extras, now );
        if( stripped.count_by_charges() ) {
            stripped.charges = quantity;
        }
    }
    item work = resume ? item( original ) :
                item( &recipe_dictionary::get_uncraft( original.typeId() ), quantity, stripped, now );
    activity_helpers::clear_activity_item( work );
    std::optional < craft_placement > placement;
    if( preparation ) {
        placement = preparation->placement;
    } else if( target == char_self.get_wielded_item() ) {
        placement = craft_placement::wield;
    } else if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
        placement = query_craft_placement( char_self, work, std::nullopt, false );
    } else {
        placement = can_place_selected_craft( char_self, work, std::nullopt, false,
                                              craft_placement::automatic ) ?
                    craft_placement::automatic : craft_placement::work_on_ground;
    }
    if( !placement || !continuing() || !target || target->count() != original.count() ||
        !target->stacks_with( original, true, false, false, 0, 999, true ) ) {
        return {};
    }
    const auto destination = craft_placement_target( char_self, std::nullopt, false );
    const auto stage_position = char_self.pos_bub();
    item &stored = ccb::domains::maps::add_item_unprocessed( here,  stage_position, std::move( work ) );
    if( stored.is_null() ) {
        return {}; // Nothing consumed if even the initial workpiece cannot be published.
    }
    item_location workpiece( map_cursor( here, origin ), &stored );
    std::vector < std::pair < item_location, bool>> staged;
    std::vector < item_location > pending_liquids;
    for( disassembly_extra &extra : extras ) {
        const bool liquid = extra.value.made_of( phase_id::LIQUID );
        item &placed = ccb::domains::maps::add_item_unprocessed( here,  stage_position, std::move( extra.value ), liquid );
        if( !placed.is_null() ) {
            item_location location( map_cursor( here, origin ), &placed );
            if( liquid ) {
                pending_liquids.push_back( location );
            } else {
                staged.emplace_back( location, extra.inventory );
            }
        }
    }
    if( liquids ) {
        liquids->insert( liquids->end(), pending_liquids.begin(), pending_liquids.end() );
    }
    // Publish the workpiece and every recoverable extra before an unwield or
    // acquisition callback can replace the activity or retire its character.
    if( !resume && target->count_by_charges() && target->charges > quantity ) {
        strip_disassembly_contents( *target, nullptr, now );
        target->charges -= quantity;
        target.on_contents_changed();
    } else {
        target.remove_item();
    }
    if( !continuing() ) {
        return workpiece;
    }
    if( !destination && ( *placement == craft_placement::wield ||
                          ( *placement == craft_placement::automatic && ccb::domains::character::has_two_arms_lifting( char_self ) &&
                            !char_self.has_wield_conflicts( *workpiece ) && char_self.can_wield( *workpiece ).success() ) ) ) {
        if( !char_self.has_wield_conflicts( *workpiece ) ) {
            item moving( *workpiece );
            item_location wielded;
            ccb::domains::character::wield_impl( char_self,  moving, std::nullopt, false, &workpiece, &wielded );
            if( wielded ) {
                workpiece = wielded;
            }
        }
    } else if( !destination && *placement == craft_placement::stash ) {
        item_location stashed = ccb::domains::character::transfer_item_to_inventory( char_self,  workpiece, item( *workpiece ), false );
        if( stashed ) {
            workpiece = stashed;
        }
    } else {
        workpiece = place_disassembly_result( char_self, here, workpiece,
                                              destination.value_or( stage_position ) );
    }
    for( auto &[location, inventory] : staged ) {
        if( !continuing() ) {
            return workpiece;
        }
        if( !location ) {
            continue;
        }
        if( inventory ) {
            ccb::domains::character::transfer_item_to_inventory( char_self,  location, item( *location ) );
        }
        if( continuing() && location ) {
            place_disassembly_result( char_self, here, location, stage_position );
        }
    }
    if( !liquids && continuing() ) {
        deliver_immediate_disassembly_liquids( char_self, pending_liquids );
    }
    return workpiece;
}

bool ccb::domains::character::disassemble( Character &char_self )
{
    std::vector<item_location> candidates;
    for( item_location &loc : char_self.all_items_loc() ) {
        if( loc && ccb::domains::items::is_disassemblable( *loc ) ) {
            candidates.push_back( loc );
        }
    }
    if( candidates.empty() ) {
        return false;
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        opts.push_back( { std::to_string( i ), candidates[i]->display_name(), true } );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
        char_self.world(),
        ccb::protocol::ChoiceSpec::select_one(
            "crafting::disassemble_item", _( "Disassemble what?" ), std::move( opts ) ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index ||
        *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= candidates.size() ) {
        return false;
    }
    return ccb::domains::character::disassemble( char_self, candidates[*ans->selected_index], false );
}

bool ccb::domains::character::disassemble( Character &char_self,  item_location target, bool interactive, bool all_charges )
{
    const auto selected = query_disassembly_selection( char_self, target, interactive, all_charges );
    if( !selected ) {
        return false;
    }
    if( char_self.world() != nullptr && &char_self == &char_self.world()->player() &&
        char_self.world()->mp_hooks() != nullptr &&
        char_self.world()->mp_hooks()->client_start_disassembly(
            *char_self.world(), { *selected }, false ) ) {
        return true;
    }
    return start_owned_disassembly( char_self, { *selected } );
}

void ccb::domains::character::disassemble_all( Character &char_self,  bool one_pass )
{
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return;
    }
    std::vector < item_location > originals;
    map &here = char_self.world()->current_map();
    for( item &value : here.i_at( char_self.pos_bub() ) ) {
        if( ccb::domains::items::is_disassemblable( value ) ) {
            originals.emplace_back( map_cursor( here, char_self.pos_abs() ), &value );
        }
    }
    std::vector < disassembly_selection > selected;
    for( const item_location &original : originals ) {
        if( const auto choice = query_disassembly_selection( char_self, original, false, true ) ) {
            selected.push_back( *choice );
        }
    }
    if( !selected.empty() &&
        !( char_self.world() != nullptr && &char_self == &char_self.world()->player() &&
           char_self.world()->mp_hooks() != nullptr &&
           char_self.world()->mp_hooks()->client_start_disassembly(
               *char_self.world(), selected, !one_pass ) ) ) {
        start_owned_disassembly( char_self, selected, !one_pass );
    }
}
