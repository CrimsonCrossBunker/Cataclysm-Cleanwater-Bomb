#pragma once
#ifndef CATA_SRC_DOMAINS_CRAFTING_RECIPE_TRACKING_H
#define CATA_SRC_DOMAINS_CRAFTING_RECIPE_TRACKING_H

#include <vector>

#include "domains/crafting/tracked_recipe_types.h"
#include "domains/systems/type_id.h"

class Character;
class item;
class recipe;
class temp_crafting_inventory;

namespace ccb::domains::crafting
{

const std::vector<tracked_recipe_entry> &get_tracked_recipes( const Character &who );
const tracked_recipe_entry *find_tracked_recipe( const Character &who, const recipe_id &rec );
bool is_recipe_tracked( const Character &who, const recipe_id &rec );
bool has_tracked_recipes( const Character &who );
bool has_autopickup_tracked_recipes( const Character &who );

void track_recipe( Character &who, const recipe_id &rec, int batch_size = 1,
                   bool auto_pickup = true );
bool untrack_recipe( Character &who, const recipe_id &rec );
bool toggle_tracked_recipe_autopickup( Character &who, const recipe_id &rec );
void clear_tracked_recipes( Character &who );

/** Decrement tracked batch count when crafting completes; auto-removes at <= 0. */
void on_recipe_crafted( Character &who, const recipe_id &rec, int crafted_batches );

/**
 * Returns true if `candidate` helps satisfy any currently unmet component, tool,
 * or tool-quality requirement among `who`'s tracked recipes relative to `carried_inv`.
 */
bool item_matches_tracked_recipes( const Character &who,
                                   const temp_crafting_inventory &carried_inv,
                                   const item &candidate );

/**
 * Returns the remaining quantity of `candidate` that should be auto-picked-up for
 * tracked recipes with `auto_pickup == true`:
 * - 0 if not needed, already satisfied in `working_inv`, liquid/corpse, or oversized
 * - 1 for discrete tools/components/quality-providers
 * - 1..candidate.charges for count_by_charges items
 */
int tracked_autopickup_quantity( const Character &who,
                                 const temp_crafting_inventory &working_inv,
                                 const item &candidate );

/**
 * Collects unique item types from unsatisfied OR-component and OR-tool groups of `rec`
 * for `batch_size` (skipping OR groups where at least one alternative is already met).
 */
std::vector<itype_id> collect_unsatisfied_recipe_items(
    const recipe &rec, const Character &crafter,
    const temp_crafting_inventory &crafting_inv, int batch_size );

/** Collects all unique component and tool item types referenced by `rec`. */
std::vector<itype_id> collect_all_recipe_items( const recipe &rec );

} // namespace ccb::domains::crafting

#endif // CATA_SRC_DOMAINS_CRAFTING_RECIPE_TRACKING_H
