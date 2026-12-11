#pragma once
#ifndef CATA_SRC_CRAFTING_GUI_H
#define CATA_SRC_CRAFTING_GUI_H

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/crafting/recipe_categories.h"
#include "domains/systems/type_id.h"

class Character;
class JsonObject;
class temp_crafting_inventory;
class recipe;
class recipe_subset;

// ImGui still exposes the previous tab during the frame that queues SetSelected.
// Do not interpret that stale visible tab as a mouse selection.
inline bool crafting_tab_selection_changed( int selected, int visible, bool synchronizing )
{
    return !synchronizing && selected != visible;
}

/**
 * Open crafting menu where user selects who will craft what (the crafter & the recipe).
 *
 * @param crafter: who opened the menu - the initial crafter
 * @param filterstring: initial filter to execute
 *
 * Return: if recipe * is not nullptr, then Character * is not nullptr either.
 */
std::pair<Character *, const recipe *> select_crafter_and_crafting_recipe( int &batch_size_out,
        const recipe_id &goto_recipe, Character *crafter, std::string filterstring = "",
        bool camp_crafting = false, temp_crafting_inventory *inventory_override = nullptr );

#endif // CATA_SRC_CRAFTING_GUI_H
