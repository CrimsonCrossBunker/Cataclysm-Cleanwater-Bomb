#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/itype.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

bool Character::has_recipe( const recipe *r ) const
{
    return knows_recipe( r ) ||
           ccb::domains::character::get_group_available_recipes( *this ).contains( r );
}

bool Character::knows_recipe( const recipe *rec ) const
{
    return ccb::domains::character::get_learned_recipes( *this ).contains( rec );
}

void Character::learn_recipe( const recipe *const rec, bool override_never_learn )
{
    if( rec->never_learn && !override_never_learn ) {
        return;
    }
    progression_.learned_recipes->include( rec );
}

void ccb::domains::character::forget_recipe( Character &char_self,  const recipe *const rec )
{
    char_self.progression().learned_recipes->remove( rec );
}

void ccb::domains::character::forget_all_recipes( Character &char_self )
{
    char_self.progression().learned_recipes->clear();
}

int ccb::domains::character::exceeds_recipe_requirements( const Character &char_self,
        const recipe &rec )
{
    return ccb::domains::character::get_all_skills( char_self ).exceeds_recipe_requirements( rec );
}

bool ccb::domains::character::has_recipe_requirements( const Character &char_self,
        const recipe &rec )
{
    return ccb::domains::character::get_all_skills( char_self ).has_recipe_requirements( rec );
}

bool ccb::domains::character::can_decomp_learn( const Character &char_self,  const recipe &rec )
{
    return !rec.learn_by_disassembly.empty() &&
           char_self.meets_skill_requirements( rec.learn_by_disassembly );
}

bool ccb::domains::character::studied_all_recipes( const Character &char_self,  const itype &book )
{
    if( !book.book ) {
        return true;
    }
    for( const islot_book::recipe_with_description_t &elem : book.book->recipes ) {
        if( !char_self.knows_recipe( elem.recipe ) ) {
            return false;
        }
    }
    return true;
}
const recipe_subset &ccb::domains::character::get_learned_recipes( const Character &char_self )
{
    // Cache validity check
    if( !char_self.progression()._skills->has_same_levels_as(
            *char_self.progression().valid_autolearn_skills ) ) {
        for( const recipe * const &r : recipe_dict.all_autolearn() ) {
            // skip nested recipes they will be covered in get_available_nested
            if( char_self.meets_skill_requirements( r->autolearn_requirements ) && !r->is_nested() ) {
                char_self.progression().learned_recipes->include( r );
            }
        }
        *char_self.progression().valid_autolearn_skills =
            *char_self.progression()._skills; // Reassign the validity stamp
    }

    return *char_self.progression().learned_recipes;
}

static bool check_nested_has_recipes( const recipe *r, const recipe_subset &res )
{
    for( const recipe_id &nestedr : r->nested_category_data ) {
        if( nestedr->is_nested() ) {
            // recursively check for a category that has stuff in it
            if( check_nested_has_recipes( &nestedr.obj(), res ) ) {
                return true;
            }
        } else if( res.contains( &nestedr.obj() ) ) {
            return true;
        }
    }

    return false;
}

recipe_subset ccb::domains::character::get_available_nested( const Character & /*char_self*/,
        const recipe_subset &res )
{
    recipe_subset nested_recipes;
    for( const recipe * const &r : recipe_dict.all_nested() ) {
        // only display a nested category if you know at least one recipe within it
        if( check_nested_has_recipes( r, res ) ) {
            nested_recipes.include( r );
        }
    }

    return nested_recipes;
}

recipe_subset ccb::domains::character::get_recipes_from_books( const Character &char_self,
        const temp_crafting_inventory &crafting_inv )
{
    recipe_subset res;

    crafting_inv.visit_items(
    [&]( item * candidate, item * ) {
        for( std::pair<const recipe *, int> recipe_entry :
             ccb::domains::items::get_available_recipes( *( candidate ),  char_self ) ) {
            res.include( recipe_entry.first, recipe_entry.second );
        }
        return VisitResponse::NEXT;
    }
    );

    return res;
}

recipe_subset ccb::domains::character::get_recipes_from_ebooks( const Character &char_self,
        const temp_crafting_inventory &crafting_inv )

{
    recipe_subset res;

    crafting_inv.visit_items(
    [&]( item * ereader, item * ) {
        if( !ccb::domains::items::is_estorage( *( ereader ) ) ||
            !ccb::domains::items::ammo_sufficient( *( ereader ), ( &char_self ) ) ||
            ccb::domains::items::is_broken_on_active( *( ereader ) ) ) {
            return VisitResponse::NEXT;
        }

        for( const item *it : ereader->get_contents().ebooks() ) {
            for( std::pair<const recipe *, int> recipe_entry :
                 ccb::domains::items::get_available_recipes( *( it ),  char_self ) ) {
                res.include( recipe_entry.first, recipe_entry.second );
            }
        }
        return VisitResponse::SKIP;
    }
    );

    return res;
}

recipe_subset ccb::domains::character::get_available_recipes( const Character &char_self,
        const temp_crafting_inventory &crafting_inv,
        const std::vector<Character *> *helpers )
{
    recipe_subset res( ccb::domains::character::get_learned_recipes( char_self ) );
    res.include( ccb::domains::character::get_recipes_from_books( char_self,  crafting_inv ) );
    res.include( ccb::domains::character::get_recipes_from_ebooks( char_self,  crafting_inv ) );

    if( helpers != nullptr ) {
        for( Character *guy : *helpers ) {
            // Directly form the helper's inventory
            res.include( ccb::domains::character::get_recipes_from_books( char_self,
                         guy->crafting_inventory( tripoint_bub_ms::zero, -1 ) ) );
            // Being told what to do
            res.include_if( ccb::domains::character::get_learned_recipes( *guy ), [ &char_self ](
            const recipe & r ) {
                return char_self.get_knowledge_level( r.skill_used ) >= static_cast<int>( r.get_difficulty(
                            char_self ) * 0.8f ); // Skilled enough to understand
            } );
        }
    }

    res.include( ccb::domains::character::get_available_nested( char_self,  res ) );

    return res;
}

recipe_subset &ccb::domains::character::get_group_available_recipes( const Character &char_self,
        temp_crafting_inventory *inventory_override )

{
    const time_point now = calendar::now( char_self.world() );
    if( !test_mode && now == char_self.inventory_state().cached_recipe_turn &&
        char_self.inventory_state().cached_recipe_subset->size() > 0 ) {
        return *char_self.inventory_state().cached_recipe_subset;
    }

    char_self.inventory_state().cached_recipe_turn = now;
    char_self.inventory_state().cached_recipe_subset->clear();

    if( inventory_override ) {
        *char_self.inventory_state().cached_recipe_subset =
            ccb::domains::character::get_available_recipes( char_self, *inventory_override );
        return *char_self.inventory_state().cached_recipe_subset;
    }

    const std::vector<Character *> group = ccb::domains::character::get_crafting_group( char_self );
    if( group.empty() ) {
        return *char_self.inventory_state().cached_recipe_subset;
    }
    const temp_crafting_inventory &crafting_inv = char_self.crafting_inventory();
    *char_self.inventory_state().cached_recipe_subset =
        ccb::domains::character::get_available_recipes( *group.front(), crafting_inv );
    for( size_t i = 1; i < group.size(); ++i ) {
        char_self.inventory_state().cached_recipe_subset->include(
            ccb::domains::character::get_available_recipes( *group[i], crafting_inv ) );
    }

    return *char_self.inventory_state().cached_recipe_subset;
}

std::set<itype_id> ccb::domains::character::get_books_for_recipe( const Character &char_self,
        const temp_crafting_inventory &crafting_inv,
        const recipe *r )
{
    std::set<itype_id> book_ids;
    const int skill_level = char_self.get_knowledge_level( r->skill_used );
    for( const auto &book_lvl : r->booksets ) {
        itype_id book_id = book_lvl.first;
        int required_skill_level = book_lvl.second.skill_req;
        // NPCs don't need to identify books
        if( !char_self.has_identified( book_id ) ) {
            continue;
        }

        if( skill_level >= required_skill_level && crafting_inv.amount_of( book_id ) > 0 ) {
            book_ids.insert( book_id );
        }
    }
    return book_ids;
}

int ccb::domains::character::get_num_crafting_helpers( const Character &char_self,  int max )
{
    std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers( char_self );
    return std::min( max, static_cast<int>( helpers.size() ) );
}
