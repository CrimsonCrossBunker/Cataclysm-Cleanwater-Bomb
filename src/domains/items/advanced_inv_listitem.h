#pragma once
#ifndef CATA_SRC_ADVANCED_INV_LISTITEM_H
#define CATA_SRC_ADVANCED_INV_LISTITEM_H

#include <string>
#include <vector>

#include "domains/items/item_location.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class item_category;

enum aim_location : char;

/**
 * Entry that is displayed in a adv. inv. pane. It contains a single item or stack of items.
 * Most members are used only for sorting.
 */
class advanced_inv_listitem
{
    public:
        /**
         * Index of the item in the itemstack.
         */
        int idx = 0;
        /**
         * The location of the item, never AIM_ALL.
         */
        aim_location area;
        // the id of the item
        itype_id id;
        // The list of items
        std::vector<item_location> items;
        /**
         * The displayed name of the item.
         */
        std::string name;
        /**
         * Name of the item (singular) without damage (or similar) prefix, used for sorting.
         */
        std::string name_without_prefix;
        unsigned int contents_count;
        /**
         * Whether auto pickup is enabled for this item (based on the name).
         */
        bool autopickup = false;
        /**
         * The number of item stacks represented by this entry (>= 1).
         * Used for volume/weight totals and the quantity column.
         */
        int stacks = 0;
        /**
         * Total units represented by this entry: charges for merged resources,
         * item count otherwise. Merged units appear in the name suffix, while
         * the quantity column shows the separate entries in @ref stacks.
         */
        int amount = 0;
        /**
         * The volume of all the items in this stack, used for sorting.
         */
        units::volume volume;
        /**
         * The weight of all the items in this stack, used for sorting.
         */
        units::mass weight = 0_gram;
        /**
         * The item category.
         */
        const item_category *cat;
        /**
         * Precomputed sort keys populated when sorting pane items.
         */
        double sort_value = 0.0;
        std::string sort_ammo_name;
        /**
         * Is the item stored in a vehicle?
         */
        bool from_vehicle = false;
        /**
         * Create an item entry.
         * @param an_item The item pointer. Must not be null.
         * @param index The index
         * @param count The stack size
         * @param area The source area. Must not be AIM_ALL.
         * @param from_vehicle Is the item from a vehicle cargo space?
         */
        advanced_inv_listitem( const item_location &an_item, int index, int count,
                               aim_location area, bool from_vehicle );
        /**
         * Create an item entry.
         * @param list The list of item pointers.
         * @param index The index
         * @param area The source area. Must not be AIM_ALL.
         * @param from_vehicle Is the item from a vehicle cargo space?
         */
        advanced_inv_listitem( const std::vector<item_location> &list, int index,
                               aim_location area, bool from_vehicle );
};
#endif // CATA_SRC_ADVANCED_INV_LISTITEM_H
