#pragma once
#ifndef CATA_SRC_DOMAINS_CRAFTING_TRACKED_RECIPE_TYPES_H
#define CATA_SRC_DOMAINS_CRAFTING_TRACKED_RECIPE_TYPES_H

#include "domains/systems/type_id.h"

namespace ccb::domains::crafting
{

struct tracked_recipe_entry {
    recipe_id recipe = recipe_id::NULL_ID();
    int batch_size = 1;
    bool auto_pickup = true;

    bool operator==( const tracked_recipe_entry &rhs ) const {
        return recipe == rhs.recipe && batch_size == rhs.batch_size &&
               auto_pickup == rhs.auto_pickup;
    }
};

} // namespace ccb::domains::crafting

#endif // CATA_SRC_DOMAINS_CRAFTING_TRACKED_RECIPE_TYPES_H
