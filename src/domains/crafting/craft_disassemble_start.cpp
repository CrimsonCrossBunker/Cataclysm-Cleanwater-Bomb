#include "crafting.h"

#include <item_wakeup.h>

#define MP_ENABLED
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

#include "activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activity_liquid_handling.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "crafting_gui.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "input_popup.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "item_location.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "safe_reference.h"
#include "item_unload.h"
#include "mp_inventory_activity.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"

static const itype_id itype_disassembly( "disassembly" );

using ccb::internal::crafting_split::craft_placement_target;
using ccb::internal::crafting_split::deliver_immediate_disassembly_liquids;
using ccb::internal::crafting_split::disassembly_extra;
using ccb::internal::crafting_split::place_disassembly_result;
using ccb::internal::crafting_split::strip_disassembly_contents;

ret_val < void > Character::can_disassemble( const item &obj,
        const temp_crafting_inventory &inv ) const
{
    if( !obj.is_disassemblable() ) {
        return ret_val < void >::make_failure( _( "You cannot disassemble this." ) );
    }

    const recipe &r = recipe_dictionary::get_uncraft( ( obj.typeId() == itype_disassembly ) ?
        obj.components.only_item().typeId() : obj.typeId() );

    // check sufficient light
    if( lighting_craft_speed_multiplier( r ) == 0.0f ) {
        return ret_val < void >::make_failure( _( "You can't see to craft!" ) );
    }

    // refuse to disassemble rotten items
    if( obj.goes_bad() && obj.rotten() ) {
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
            if( !qual.has( this, inv, return_true < item > ) ) {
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

item_location Character::create_in_progress_disassembly( item_location target,
        const disassembly_preparation *preparation, std::vector < item_location > *liquids )
{
    if( !accessible_disassembly( *this, target ) || !target->is_disassemblable() ) {
        return {};
    }
    const character_action_guard lifetime( *this );
    map &here = get_map();
    const auto context = here.get_context_reference();
    const auto generation = activity.identity_generation();
    const tripoint_abs_ms origin = pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && activity.identity_generation() == generation && pos_abs() == origin;
    };
    const bool resume = target->typeId() == itype_disassembly;
    const int quantity = resume ? target->get_making_batch_size() : std::max( 1, activity.position );
    if( quantity <= 0 || ( !resume && quantity > target->count() ) ) {
        return {};
    }
    item original( *target );
    item stripped( original );
    std::vector < disassembly_extra > extras;
    if( !resume ) {
        strip_disassembly_contents( stripped, &extras );
        if( stripped.count_by_charges() ) {
            stripped.charges = quantity;
        }
    }
    item work = resume ? item( original ) :
                item( &recipe_dictionary::get_uncraft( original.typeId() ), quantity, stripped );
    activity_helpers::clear_activity_item( work );
    std::optional < craft_placement > placement;
    if( preparation ) {
        placement = preparation->placement;
    } else if( target == get_wielded_item() ) {
        placement = craft_placement::wield;
    } else if( is_avatar() ) {
        placement = query_craft_placement( *this, work, std::nullopt, false );
    } else {
        placement = can_place_selected_craft( *this, work, std::nullopt, false,
                                              craft_placement::automatic ) ?
                    craft_placement::automatic : craft_placement::work_on_ground;
    }
    if( !placement || !continuing() || !target || target->count() != original.count() ||
        !target->stacks_with( original, true, false, false, 0, 999, true ) ) {
        return {};
    }
    const auto destination = craft_placement_target( *this, std::nullopt, false );
    const auto stage_position = pos_bub();
    item &stored = here.add_item_unprocessed( stage_position, std::move( work ) );
    if( stored.is_null() ) {
        return {}; // Nothing consumed if even the initial workpiece cannot be published.
    }
    item_location workpiece( map_cursor( origin ), &stored );
    std::vector < std::pair < item_location, bool>> staged;
    std::vector < item_location > pending_liquids;
    for( disassembly_extra &extra : extras ) {
        const bool liquid = extra.value.made_of( phase_id::LIQUID );
        item &placed = here.add_item_unprocessed( stage_position, std::move( extra.value ), liquid );
        if( !placed.is_null() ) {
            item_location location( map_cursor( origin ), &placed );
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
        strip_disassembly_contents( *target, nullptr );
        target->charges -= quantity;
        target.on_contents_changed();
    } else {
        target.remove_item();
    }
    if( !continuing() ) {
        return workpiece;
    }
    if( !destination && ( *placement == craft_placement::wield ||
                          ( *placement == craft_placement::automatic && has_two_arms_lifting() &&
                            !has_wield_conflicts( *workpiece ) && can_wield( *workpiece ).success() ) ) ) {
        if( !has_wield_conflicts( *workpiece ) ) {
            item moving( *workpiece );
            item_location wielded;
            wield_impl( moving, std::nullopt, false, &workpiece, &wielded );
            if( wielded ) {
                workpiece = wielded;
            }
        }
    } else if( !destination && *placement == craft_placement::stash ) {
        item_location stashed = transfer_item_to_inventory( workpiece, item( *workpiece ), false );
        if( stashed ) {
            workpiece = stashed;
        }
    } else {
        workpiece = place_disassembly_result( *this, here, workpiece,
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
            transfer_item_to_inventory( location, item( *location ) );
        }
        if( continuing() && location ) {
            place_disassembly_result( *this, here, location, stage_position );
        }
    }
    if( !liquids && continuing() ) {
        deliver_immediate_disassembly_liquids( *this, pending_liquids );
    }
    return workpiece;
}

bool Character::disassemble()
{
    return disassemble( game_menus::inv::disassemble( *this ), false );
}

bool Character::disassemble( item_location target, bool interactive, bool all_charges )
{
    const auto selected = query_disassembly_selection( *this, target, interactive, all_charges );
    if( !selected ) {
        return false;
    }
    if( is_avatar() && cata_mp::client_start_disassembly( { *selected }, false ) ) {
        return true;
    }
    return start_owned_disassembly( *this, { *selected } );
}

void Character::disassemble_all( bool one_pass )
{
    std::vector < item_location > originals;
    for( item &value : get_map().i_at( pos_bub() ) ) {
        if( value.is_disassemblable() ) {
            originals.emplace_back( map_cursor( pos_abs() ), &value );
        }
    }
    std::vector < disassembly_selection > selected;
    for( const item_location &original : originals ) {
        if( const auto choice = query_disassembly_selection( *this, original, false, true ) ) {
            selected.push_back( *choice );
        }
    }
    if( !selected.empty() && !( is_avatar() &&
                                cata_mp::client_start_disassembly( selected, !one_pass ) ) ) {
        start_owned_disassembly( *this, selected, !one_pass );
    }
}
