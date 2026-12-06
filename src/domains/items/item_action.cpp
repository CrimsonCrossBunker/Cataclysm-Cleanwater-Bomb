#include "domains/items/item_action.h"
#include "sim/scripting/domain_content_registries.h"

#include "domains/systems/translation.h"
#include <algorithm>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <utility>

#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

static const std::string errstring( "ERROR" );

static const flag_id json_flag_IRREMOVABLE( "IRREMOVABLE" );

static const item_action_id item_action_TOOLMOD_ATTACH( "TOOLMOD_ATTACH" );

static item_action nullaction;

item_action_generator::item_action_generator() = default;

item_action_generator::~item_action_generator() = default;

bool ccb::domains::items::item_has_uses_recursive( const item &item_self,  bool contents_only )
{
    if( !contents_only && !item_self.type->use_methods.empty() ) {
        return true;
    }

    return item_self.get_contents().item_has_uses_recursive();
}

bool item_contents::item_has_uses_recursive() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) &&
            pocket.item_has_uses_recursive() ) {
            return true;
        }
    }

    return false;
}

bool item_pocket::item_has_uses_recursive() const
{
    for( const item &it : contents ) {
        if( ccb::domains::items::item_has_uses_recursive( it ) ) {
            return true;
        }
    }

    return false;
}

item_action_map item_action_generator::map_actions_to_items( Character &you ) const
{
    return map_actions_to_items( you, std::vector<item *>() );
}

item_action_map item_action_generator::map_actions_to_items( Character &you,
        const std::vector<item *> &pseudos, const bool use_player_inventory ) const
{
    std::set< item_action_id > unmapped_actions;
    for( const auto &ia_ptr : item_actions ) { // Get ids of wanted actions
        unmapped_actions.insert( ia_ptr.first );
    }

    item_action_map candidates;
    std::vector< item * > items;
    // Default behavior
    if( use_player_inventory ) {
        items = you.inv_dump();
        // inv_dump omits integrated equipment because it cannot be dropped.
        // Actions must use its persistent worn instance, not the bionic's
        // temporary pseudo-item: e.g. scanned AR books belong in the save.
        for( item_location &worn : ccb::domains::character::top_items_loc( you ) ) {
            if( worn->has_flag( flag_INTEGRATED ) ) {
                items.push_back( worn.get_item() );
            }
        }
        items.reserve( items.size() + pseudos.size() );
        for( item *pseudo : pseudos ) {
            if( !pseudo->has_flag( flag_INTEGRATED ) ) {
                items.push_back( pseudo );
            }
        }
    } else {
        items = pseudos;
    }

    std::unordered_set< item_action_id > to_remove;
    for( item *i : items ) {
        if( !ccb::domains::items::item_has_uses_recursive( *(i) ) ) {
            continue;
        }

        for( const item_action_id &use : unmapped_actions ) {
            // Actually used item can be different from the "outside item"
            // For example, sheathed knife
            item *actual_item = ccb::domains::items::get_usable_item( *(i),  use );
            if( actual_item == nullptr ) {
                continue;
            }

            ccb::sim::WorldRuntime *const wr = you.world();
            cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
            map &you_map = wr->current_map();
            const use_function *func = actual_item->get_use( use );
            if( !( func && func->get_actor_ptr() &&
                   func->get_actor_ptr()->can_use( you, *actual_item, &you_map, you.pos_bub() ).success() ) ) {
                continue;
            }

            if( !ccb::domains::items::ammo_sufficient( *(actual_item),  &you, use ) ) {
                continue;
            }

            // Don't try to remove 'irremovable' toolmods
            if( ccb::domains::items::is_toolmod( *(actual_item) ) && use == item_action_TOOLMOD_ATTACH &&
                actual_item->has_flag( json_flag_IRREMOVABLE ) ) {
                continue;
            }

            // Prevent drinking frozen liquids that have specific use actions (ex: ALCOHOL)
            if( ccb::domains::items::is_frozen_liquid( *(actual_item) ) ) {
                continue;
            }

            // Add to usable items if it needs less charges per use or has less charges
            auto found = candidates.find( use );
            bool better = false;
            if( found == candidates.end() ) {
                better = true;
            } else {
                if( ccb::domains::items::expected_cost_per_use( *(actual_item),  use ) >
                    ccb::domains::items::expected_cost_per_use( *(found->second),  use ) ) {
                    continue; // Other item consumes less charges
                }

                // For heterogeneous-resource multimag tools, raw ammo_remaining
                // sums across pocket flavors and isn't a meaningful comparator.
                map &here = you_map;
                const int actual_remaining =
                    ccb::domains::items::uses_firing_requirements( *(actual_item) )
                    ? ccb::domains::items::tool_uses_remaining( *(actual_item),  here, &you )
                    : actual_item->ammo_remaining();
                const int found_remaining =
                    ccb::domains::items::uses_firing_requirements( *(found->second) )
                    ? ccb::domains::items::tool_uses_remaining( *(found->second),  here, &you )
                    : found->second->ammo_remaining();
                if( found_remaining > actual_remaining ) {
                    better = true; // Items with less charges preferred
                }
            }

            if( better ) {
                candidates[use] = actual_item;
                if( !ccb::domains::items::needs_charges_to_use( *(actual_item) ) ) {
                    to_remove.insert( use );
                }
            }
        }

        for( const item_action_id &r : to_remove ) {
            unmapped_actions.erase( r );
        }
    }

    return candidates;
}

std::string item_action_generator::get_action_name( const item_action_id &id ) const
{
    const item_action &act = get_action( id );
    if( !act.name.empty() ) {
        return act.name.translated();
    }

    return id;
}

bool item_action_generator::action_exists( const item_action_id &id ) const
{
    return item_actions.find( id ) != item_actions.end();
}

const item_action &item_action_generator::get_action( const item_action_id &id ) const
{
    const auto &iter = item_actions.find( id );
    if( iter != item_actions.end() ) {
        return iter->second;
    }

    debugmsg( "Couldn't find item action named %s", id.c_str() );
    return nullaction;
}

const item_action *ccb::domains::registries::item_action_registry_find(
    const item_action_id &id )
{
    const auto iter = item_action_generator::generator().item_actions.find( id );
    return iter == item_action_generator::generator().item_actions.end() ?
           nullptr : &iter->second;
}

std::vector<std::pair<item_action_id, item_action>>
        ccb::domains::registries::item_action_registry_snapshot()
{
    std::vector<std::pair<item_action_id, item_action>> result;
    result.reserve( item_action_generator::generator().item_actions.size() );
    for( const auto &[id, value] : item_action_generator::generator().item_actions ) {
        result.emplace_back( id, value );
    }
    return result;
}

void ccb::domains::registries::item_action_registry_set( const item_action &value )
{
    item_action_generator::generator().item_actions[value.id] = value;
}

void ccb::domains::registries::item_action_registry_erase(
    const item_action_id &id )
{
    item_action_generator::generator().item_actions.erase( id );
}

void item_action_generator::load_item_action( const JsonObject &jo )
{
    item_action ia;

    ia.id = jo.get_string( "id" );
    if( !jo.read( "name", ia.name ) || ia.name.empty() ) {
        ia.name = no_translation( ia.id );
    }

    item_actions[ia.id] = ia;
}

void item_action_generator::reset()
{
    item_actions.clear();
}

void item_action_generator::check_consistency() const
{
    for( const auto &elem : item_actions ) {
        const item_action &action = elem.second;
        if( !Item_factory::has_iuse( action.id ) ) {
            debugmsg( "Item action \"%s\" isn't known to the game.  Check item action definitions in JSON.",
                      action.id.c_str() );
        }
    }
}

std::string use_function::get_type() const
{
    if( actor ) {
        return actor->type;
    } else {
        return errstring;
    }
}

ret_val<void> iuse_actor::can_use( const Character &, const item &, map *,
                                   const tripoint_bub_ms & ) const
{
    return ret_val<void>::make_success();
}

bool iuse_actor::is_immediate_consumption() const
{
    return false;
}

bool iuse_actor::is_valid() const
{
    return item_action_generator::generator().action_exists( type );
}

std::string iuse_actor::get_name() const
{
    return item_action_generator::generator().get_action_name( type );
}

std::string iuse_actor::get_description() const
{
    return std::string();
}

ret_val<void> iuse_actor::can_use_from_sling( const Character &, const item &, map *,
        const tripoint_bub_ms & ) const
{
    return ret_val<void>::make_failure();
}

std::optional<int> iuse_actor::use_from_sling( Character &, item &, map *,
        const tripoint_bub_ms & ) const
{
    return std::nullopt;
}

bool iuse_actor::query_cable_link_choices( Character &, map &, const item_location &,
        cable_link_selection & ) const
{
    return false;
}

bool iuse_actor::valid_cable_link_choice( Character &, map &, const item &,
        const cable_link_selection & ) const
{
    return false;
}

bodypart_id iuse_actor::choose_healing_part( Character &, Character &, item &, bool ) const
{
    return bodypart_id();
}

std::string use_function::get_name() const
{
    if( actor ) {
        return actor->get_name();
    } else {
        return errstring;
    }
}

std::string use_function::get_description() const
{
    if( actor ) {
        return actor->get_description();
    } else {
        return errstring;
    }
}
