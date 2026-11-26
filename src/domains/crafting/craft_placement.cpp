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

using ccb::internal::crafting_split::craft_placement_target;
using ccb::internal::crafting_split::resolve_headless_choice;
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
    if( !target && ch.has_two_arms_lifting() && !ch.has_wield_conflicts( craft ) &&
        ch.can_wield( craft ).success() ) {
        return true;
    }

    map &here = get_map();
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
        if( !who.has_two_arms_lifting() ) {
            return can_place_craft( who, craft, who.pos_bub(), true );
        }
        return !who.has_wield_conflicts( craft ) && who.can_wield( craft ).success();
    }
    if( target ) {
        return false;
    }
    switch( placement ) {
        case craft_placement::wield:
            return who.has_two_arms_lifting() && who.can_wield( craft ).success() &&
                   ( !who.has_wield_conflicts( craft ) ||
                     who.can_unwield( *who.get_wielded_item() ).success() );
        case craft_placement::work_on_ground:
        case craft_placement::drop:
            return can_place_craft( who, craft, who.pos_bub(), true );
        case craft_placement::stash:
            return who.can_pickVolume( craft ) && who.can_pickWeight( craft, false );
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
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.push_back( {
            static_cast<int>( craft_placement::wield ),
            "wield",
            _( "Wield it and start working." ),
            enabled( craft_placement::wield )
        } );
        options.push_back( {
            static_cast<int>( craft_placement::work_on_ground ),
            "work_on_ground",
            _( "Put it down and start working." ),
            enabled( craft_placement::work_on_ground )
        } );
        options.push_back( {
            static_cast<int>( craft_placement::stash ),
            "stash",
            _( "Store it in your inventory." ),
            enabled( craft_placement::stash )
        } );
        options.push_back( {
            static_cast<int>( craft_placement::drop ),
            "drop",
            _( "Drop it on the ground." ),
            enabled( craft_placement::drop )
        } );
        chosen_ret = resolve_headless_choice(
                         ccb::core::try_headless_choose(
                             "crafting::query_craft_placement", prompt_text, options, true ),
                         options );
    } else {
        uilist menu;
        menu.text = prompt_text;
        menu.addentry( static_cast<int>( craft_placement::wield ), enabled( craft_placement::wield ),
                       '1', _( "Wield it and start working." ) );
        menu.addentry( static_cast<int>( craft_placement::work_on_ground ),
                       enabled( craft_placement::work_on_ground ), '2', _( "Put it down and start working." ) );
        menu.addentry( static_cast<int>( craft_placement::stash ), enabled( craft_placement::stash ),
                       '3', _( "Store it in your inventory." ) );
        menu.addentry( static_cast<int>( craft_placement::drop ), enabled( craft_placement::drop ),
                       '4', _( "Drop it on the ground." ) );
        menu.query();
        chosen_ret = menu.ret;
    }
    return chosen_ret == UILIST_CANCEL ? craft_placement::drop :
           static_cast<craft_placement>( chosen_ret );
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
                if( ch.has_two_arms_lifting() && !ch.has_wield_conflicts( craft ) &&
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
        if( !ch.has_two_arms_lifting() ) {
            craft_in_world = set_item_map_or_vehicle( ch, ch.pos_bub(), craft );
        } else if( !ch.has_wield_conflicts( craft ) || ch.is_npc() ) {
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
                                   ch.can_pickWeight( craft, false );

            int chosen_ret = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.push_back( { WIELD_CRAFT, "wield_craft", wield_label, can_wield_craft } );
                options.push_back( { DROP_CRAFT, "drop_craft", _( "Put it down and start working." ), true } );
                options.push_back( { STASH, "stash", _( "Store it in your inventory." ), can_stash } );
                options.push_back( { DROP, "drop", _( "Drop it on the ground." ), true } );
                chosen_ret = resolve_headless_choice(
                                 ccb::core::try_headless_choose(
                                     "crafting::place_craft_or_disassembly", prompt_text, options, true ),
                                 options );
            } else {
                uilist amenu;
                amenu.text = prompt_text;

                amenu.addentry( WIELD_CRAFT, can_wield_craft, '1', wield_label );
                amenu.addentry( DROP_CRAFT, true, '2', _( "Put it down and start working." ) );
                amenu.addentry( STASH, can_stash, '3', _( "Store it in your inventory." ) );
                amenu.addentry( DROP, true, '4', _( "Drop it on the ground." ) );

                amenu.query();
                chosen_ret = amenu.ret;
            }
            const option choice = chosen_ret == UILIST_CANCEL ? DROP : static_cast<option>( chosen_ret );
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
