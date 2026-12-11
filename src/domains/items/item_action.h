#pragma once
#ifndef CATA_SRC_ITEM_ACTION_H
#define CATA_SRC_ITEM_ACTION_H

#include <map>
#include <string>
#include <vector>

#include "domains/systems/translation.h"
#include "sim/scripting/domain_content_registries.h"

class Character;
class JsonObject;
class item;
class item_action;

using item_action_id = std::string;
using item_action_map = std::map< item_action_id, item * >;
using action_map = std::map< item_action_id, item_action >;

namespace cata::lua_platform
{
class content_transaction;
class items_content_transaction;
namespace detail
{
const item_action *item_action_registry_find( const item_action_id &id );
std::vector<std::pair<item_action_id, item_action>> item_action_registry_snapshot();
void item_action_registry_set( const item_action &value );
void item_action_registry_erase( const item_action_id &id );
} // namespace detail
} // namespace cata::lua_platform

class item_action
{
    public:
        translation name;
        item_action_id id;
};

class item_action_generator
{
    private:
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::items_content_transaction;
        friend const item_action *ccb::domains::registries::item_action_registry_find(
            const item_action_id &id );
        friend std::vector<std::pair<item_action_id, item_action>>
                ccb::domains::registries::item_action_registry_snapshot();
        friend void ccb::domains::registries::item_action_registry_set(
            const item_action &value );
        friend void ccb::domains::registries::item_action_registry_erase(
            const item_action_id &id );
        action_map item_actions;
    public:
        static item_action_generator &generator() {
            static item_action_generator generator;

            return generator;
        }

        item_action_generator();
        ~item_action_generator();

        // Assigns items to actions they perform on use
        // Prefers items with smaller charge_per_use
        // "pseudos" are extra items not in player's inventory that should still be mapped
        item_action_map map_actions_to_items( Character &you ) const;

        /**
        * Assigns items to actions they perform on use.
        * Prefers items with smaller charge_per_use.
        * "pseudos" are extra items not in player's inventory that should still be mapped.
        * @param use_player_inventory If true then include all of player inventory.
        * @return actions mapped to items
        */
        item_action_map map_actions_to_items( Character &you, const std::vector<item *> &pseudos,
                                              bool use_player_inventory = true ) const;

        // Returns (translated) name of action
        std::string get_action_name( const item_action_id &id ) const;

        bool action_exists( const item_action_id &id ) const;
        const item_action &get_action( const item_action_id &id ) const;

        const action_map &get_item_action_map() const {
            return item_actions;
        }

        void load_item_action( const JsonObject &jo );
        void reset();
        void check_consistency() const;
};

#endif // CATA_SRC_ITEM_ACTION_H
