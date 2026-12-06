#pragma once
#ifndef CATA_SRC_RECIPE_CATEGORIES_H
#define CATA_SRC_RECIPE_CATEGORIES_H

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/type_id.h"

class JsonObject;
class recipe;
class recipe_subset;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

std::pair<std::vector<const recipe *>, bool> recipes_from_cat( const recipe_subset
        &available_recipes, const crafting_category_id &cat, const std::string &subcat,
        const ccb::sim::WorldRuntime *wr = nullptr );

void load_recipe_category( const JsonObject &jsobj, const std::string &src );
void reset_recipe_categories();

// Returns nullptr if the category does not exist, or a pointer to its vector
// of subcategories it the category does exist
const std::vector<std::string> *subcategories_for_category( const std::string &category );

struct crafting_category {
    crafting_category_id id;
    bool was_loaded = false;

    bool is_hidden;
    bool is_practice;
    bool is_building;
    bool is_wildcard;
    std::vector<std::string> subcategories;

    void load( const JsonObject &jo, std::string_view src );
    static void finalize_all();
};

#endif // CATA_SRC_RECIPE_CATEGORIES_H
