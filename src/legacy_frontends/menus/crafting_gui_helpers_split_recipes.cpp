#include "legacy_frontends/menus/crafting_gui_helpers.h"

#include "domains/systems/color.h"
#include "domains/character/proficiency.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <bitset>
#include <climits>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "legacy_frontends/menus/crafting_gui_helpers_split_internal.h"
#include "domains/character/character_id.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/display.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_factory.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/output_text.h"
#include "domains/character/player_control.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"

static bool query_is_yes( std::string_view query )
{
    const std::string_view subquery = query.substr( 2 );

    return subquery == "yes" || subquery == "y" || subquery == "1" ||
           subquery == "true" || subquery == "t" || subquery == "on" ||
           subquery == _( "yes" );
}

recipe_subset filter_recipes( const recipe_subset &available_recipes,
                              std::string_view qry, const Character &crafter,
                              const std::function<void( size_t, size_t )> &progress_callback )
{
    size_t qry_begin = 0;
    size_t qry_end = 0;
    recipe_subset filtered_recipes = available_recipes;
    do {
        // Find next ','
        qry_end = qry.find_first_of( ',', qry_begin );

        std::string qry_filter_str = trim( qry.substr( qry_begin, qry_end - qry_begin ) );
        // Process filter
        if( qry_filter_str.size() > 2 && qry_filter_str[1] == ':' ) {
            switch( qry_filter_str[0] ) {
                case 't':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::tool, progress_callback );
                    break;

                case 'c':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::component, progress_callback );
                    break;

                case 's':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::skill, progress_callback );
                    break;

                case 'p':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::primary_skill, progress_callback );
                    break;

                case 'Q':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::quality, progress_callback );
                    break;

                case 'q':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::quality_result, progress_callback );
                    break;

                case 'L':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::length, progress_callback );
                    break;

                case 'V':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::volume, progress_callback );
                    break;

                case 'M':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::mass, progress_callback );
                    break;

                case 'v':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::covers, progress_callback );
                    break;

                case 'e':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::layer, progress_callback );
                    break;

                case 'd':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ), crafter,
                        recipe_subset::search_type::description_result, progress_callback );
                    break;

                case 'm': {
                    // get_learned_recipes lists NO nested_recipes
                    const recipe_subset &learned = crafter.get_learned_recipes();
                    recipe_subset temp_subset;
                    if( query_is_yes( qry_filter_str ) ) {
                        temp_subset = available_recipes.intersection( learned );
                    } else {
                        // nested_recipes cannot be learned so don't show them
                        temp_subset = available_recipes.difference( learned )
                                      .difference( recipe_dict.all_nested() );
                    }
                    filtered_recipes = filtered_recipes.intersection( temp_subset );
                    break;
                }

                case 'P':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::proficiency, progress_callback );
                    break;

                case 'b':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ), crafter,
                        recipe_subset::search_type::book, progress_callback );
                    break;

                case 'l':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::difficulty, progress_callback );
                    break;

                case 'r': {
                    // TODO: this replaces filtered_recipes instead of intersecting,
                    // which breaks comma-chaining when r: appears after other filters.
                    // Prior filters in the chain are lost. Fix in a separate PR.
                    recipe_subset result;
                    for( const itype *e : item_controller->all() ) {
                        if( lcmatch( e->nname( 1 ), qry_filter_str.substr( 2 ) ) ) {
                            result.include( recipe_subset( available_recipes,
                                                           available_recipes.recipes_that_produce( e->get_id() ) ) );
                        }
                    }
                    filtered_recipes = result;

                    break;
                }

                case 'a':
                    filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 2 ),
                        recipe_subset::search_type::activity_level, progress_callback );
                    break;
                default:
                    break;
            }
        } else if( qry_filter_str.size() > 1 && qry_filter_str[0] == '-' ) {
            filtered_recipes = filtered_recipes.reduce( qry_filter_str.substr( 1 ),
                recipe_subset::search_type::exclude_name, progress_callback );
        } else {
            filtered_recipes = filtered_recipes.reduce( qry_filter_str,
                recipe_subset::search_type::name,
                std::function<void( size_t, size_t )> {} );
        }

        qry_begin = qry_end + 1;
    } while( qry_end != std::string::npos );
    return filtered_recipes;
}

const std::vector<SearchPrefix> prefixes = {
    //~ Example result description search term
    { 'q', to_translation( "metal sawing" ), to_translation( "<color_cyan>quality</color> of resulting item" ) },
    { 'd', to_translation( "reach attack" ), to_translation( "<color_cyan>full description</color> of resulting item (slow)" ) },
    { 'c', to_translation( "plank" ), to_translation( "<color_cyan>component</color> required to craft" ) },
    { 'p', to_translation( "tailoring" ), to_translation( "<color_cyan>primary skill</color> used to craft" ) },
    { 's', to_translation( "food handling" ), to_translation( "<color_cyan>any skill</color> used to craft" ) },
    { 'Q', to_translation( "fine bolt turning" ), to_translation( "<color_cyan>quality</color> required to craft" ) },
    { 't', to_translation( "soldering iron" ), to_translation( "<color_cyan>tool</color> required to craft" ) },
    { 'm', to_translation( "yes" ), to_translation( "recipe <color_cyan>memorized</color> (or not)" ) },
    { 'P', to_translation( "Blacksmithing" ), to_translation( "<color_cyan>proficiency</color> used to craft" ) },
    { 'b', to_translation( "chemistry textbook" ), to_translation( "<color_cyan>source</color> of the recipe" ) },
    { 'l', to_translation( "5" ), to_translation( "<color_cyan>difficulty</color> of the recipe as a number or range" ) },
    { 'r', to_translation( "buttermilk" ), to_translation( "recipe's (<color_cyan>by</color>)<color_cyan>products</color>" ) },
    { 'L', to_translation( "122 cm" ), to_translation( "result can contain item of <color_cyan>length</color>" ) },
    { 'V', to_translation( "450 ml" ), to_translation( "result can contain item of <color_cyan>volume</color>" ) },
    { 'M', to_translation( "250 kg" ), to_translation( "result can contain item of <color_cyan>mass</color>" ) },
    { 'v', to_translation( "head" ), to_translation( "<color_cyan>body part</color> the result covers" ) },
    { 'e', to_translation( "close to skin" ), to_translation( "<color_cyan>layer</color> the result covers" ) },
    { 'a', to_translation( "brisk" ), to_translation( "recipe's <color_cyan>activity level</color>" ) }
};

const translation filter_help_start = to_translation(
        "The default is to search result names.  Some single-character prefixes "
        "can be used with a colon <color_red>:</color> to search in other ways.  Additional filters "
        "are separated by commas <color_red>,</color>.\n"
        "Filtering by difficulty can accept range; "
        "<color_yellow>l</color><color_white>:5~10</color> for all recipes from difficulty 5 to 10.\n"
        "\n\n"
        "<color_white>Examples:</color>\n" );

// --- Recipe result info ---

static void insert_block_separator( std::vector<iteminfo> &info_vec,
                                    const std::string &title, int panel_width )
{
    info_vec.emplace_back( "DESCRIPTION", "--" );
    info_vec.emplace_back( "DESCRIPTION", std::string( center_text_pos( title, 0,
            panel_width ), ' ' ) +
                           "<bold>" + title + "</bold>" );
    info_vec.emplace_back( "DESCRIPTION", "--" );
}

static void result_item_header( item &dummy_item, int quantity_per_batch,
                                std::vector<iteminfo> &info, const std::string &classification,
                                bool uses_charges, const recipe &rec, int batch_size,
                                const std::string &description = {} )
{
    int total_quantity = quantity_per_batch * batch_size;
    if( uses_charges ) {
        std::string display_name = ( description.empty() ? dummy_item.display_name() : description );
        dummy_item.charges = total_quantity;
        info.emplace_back( "DESCRIPTION",
                           "<bold>" + classification + ": </bold>" + display_name );
        dummy_item.charges /= total_quantity;
    } else {
        std::string display_name = ( description.empty() ? dummy_item.display_name(
                                         total_quantity ) : description );
        info.emplace_back( "DESCRIPTION",
                           "<bold>" + classification + ": </bold>" + display_name +
                           ( total_quantity == 1 ? "" : string_format( " (%d)", total_quantity ) ) );
    }
    if( dummy_item.has_flag( flag_VARSIZE ) &&
        dummy_item.has_flag( flag_FIT ) ) {
        std::vector<std::vector<item_comp> > item_component_reqs =
            rec.simple_requirements().get_components();
        bool has_varsize_components = false;
        for( const std::vector<item_comp> &component_options : item_component_reqs ) {
            for( const item_comp &component : component_options ) {
                const itype *type = item::find_type( component.type );
                if( type->has_flag( flag_VARSIZE ) ) {
                    has_varsize_components = true;
                    break;
                }
            }
            if( has_varsize_components ) {
                break;
            }
        }
        if( has_varsize_components ) {
            info.emplace_back( "DESCRIPTION",
                               _( "<bold>Note:</bold> If crafted from poorly-fitting components, the resulting item may also be poorly-fitted." ) );
        }
    }
}

static void result_item_details( item &dummy_item, int quantity_per_batch,
                                 std::vector<iteminfo> &details_info, const std::string &classification,
                                 bool uses_charges, const recipe &rec, int batch_size,
                                 const ccb::sim::WorldRuntime *world,
                                 const std::string &description = {},
                                 const iteminfo_query *query = nullptr )
{
    std::vector<iteminfo> temp_info;
    int total_quantity = quantity_per_batch * batch_size;
    result_item_header( dummy_item, quantity_per_batch, details_info, classification, uses_charges,
                        rec, batch_size, description );
    const iteminfo_query *q = query ? query : &iteminfo_query::all;
    if( uses_charges ) {
        dummy_item.charges *= total_quantity;
        ccb::domains::items::info( dummy_item, temp_info, q, 1, world );
        dummy_item.charges /= total_quantity;
    } else {
        ccb::domains::items::info( dummy_item, temp_info, q, total_quantity, world );
    }
    details_info.insert( std::end( details_info ), std::begin( temp_info ), std::end( temp_info ) );
}

static void result_byproducts( const recipe &rec,
                               std::vector<iteminfo> &summary_info, std::vector<iteminfo> &details_info,
                               int batch_size, int panel_width, const ccb::sim::WorldRuntime *world )
{
    const std::string byproduct_string = _( "Byproduct" );

    for( const std::pair<const itype_id, int> &bp : rec.get_byproducts() ) {
        insert_block_separator( details_info, byproduct_string, panel_width );
        item dummy_item = item( bp.first, calendar::turn_zero, -1, world );
        bool uses_charges = dummy_item.count_by_charges();
        result_item_header( dummy_item, bp.second, summary_info, _( "With byproduct" ), uses_charges,
                            rec, batch_size );
        result_item_details( dummy_item, bp.second, details_info, byproduct_string, uses_charges,
                             rec, batch_size, world );
    }
}

item get_recipe_result_item( const recipe &rec, Character &crafter )
{
    item dummy_result = item( rec.result(), calendar::now( crafter.world() ),
                              item::default_charges_tag{}, crafter.world() );
    if( !rec.variant().empty() ) {
        ccb::domains::items::set_itype_variant( dummy_result,  rec.variant(), crafter.world() );
    }
    if( dummy_result.has_flag( flag_VARSIZE ) && !dummy_result.has_flag( flag_FIT ) ) {
        item::sizing general_fit = ccb::domains::items::get_sizing( dummy_result,  crafter );
        if( general_fit == item::sizing::small_sized_small_char ||
            general_fit == item::sizing::human_sized_human_char ||
            general_fit == item::sizing::big_sized_big_char ||
            general_fit == item::sizing::ignore ) {
            dummy_result.set_flag( flag_FIT );
        }
    }
    if( dummy_result.count_by_charges() ) {
        dummy_result.charges = 1;
    }
    dummy_result.set_var( "recipe_exemplar", rec.ident().str() );
    return dummy_result;
}

// Build an iteminfo_query that hides sections irrelevant for crafting decisions,
// based on the result item type.  Always hidden: price, disassembly,
// "you know nothing you could craft with it".  Conditionally hidden: melee stats
// (unless it's a weapon), gun stats (unless it's a gun), armor stats (unless armor).
static const iteminfo_query &crafting_query_for_item( const item &it )
{
    // Sections always hidden during crafting
    static const std::vector<iteminfo_parts> always_hide = {
        iteminfo_parts::BASE_PRICE,
        iteminfo_parts::BASE_BARTER,
        iteminfo_parts::DESCRIPTION,
        iteminfo_parts::DESCRIPTION_COMPONENTS_DISASSEMBLE,
        iteminfo_parts::DESCRIPTION_CONTENTS,
        iteminfo_parts::DESCRIPTION_APPLICABLE_RECIPES,
        iteminfo_parts::DESCRIPTION_REPAIREDWITH,
    };

    static const std::vector<iteminfo_parts> melee_parts = {
        iteminfo_parts::BASE_DAMAGE,
        iteminfo_parts::BASE_TOHIT,
        iteminfo_parts::BASE_MOVES,
        iteminfo_parts::BASE_DPS,
        iteminfo_parts::BASE_STAMINA,
        iteminfo_parts::BASE_DPSTAM,
        iteminfo_parts::DESCRIPTION_MELEEDMG,
        iteminfo_parts::DESCRIPTION_MELEEDMG_CRIT,
        iteminfo_parts::DESCRIPTION_MELEEDMG_TYPES,
        iteminfo_parts::DESCRIPTION_MELEEDMG_MOVES,
        iteminfo_parts::DESCRIPTION_TECHNIQUES,
        iteminfo_parts::DESCRIPTION_APPLICABLEMARTIALARTS,
    };

    // Default: hide always_hide + melee
    static const iteminfo_query q_default = [&]() {
        std::vector<iteminfo_parts> hide = always_hide;
        hide.insert( hide.end(), melee_parts.begin(), melee_parts.end() );
        return iteminfo_query( iteminfo_query::all & ~iteminfo_query( hide ) );
    }
    ();

    // Weapons: hide always_hide only (keep melee)
    static const iteminfo_query q_melee = iteminfo_query(
            iteminfo_query::all & ~iteminfo_query( always_hide ) );

    if( it.is_melee() ) {
        return q_melee;
    }
    return q_default;
}

std::vector<iteminfo> recipe_result_info( const recipe &rec, Character &crafter,
        int batch_size, int panel_width, bool full_info )
{
    std::vector<iteminfo> info;
    std::vector<iteminfo> details_info;

    item dummy_result = get_recipe_result_item( rec, crafter );
    std::string result_description;
    if( dummy_result.is_null() ) {
        result_description = rec.get_description( crafter );
    }
    bool result_uses_charges = dummy_result.count_by_charges();
    int const makes_amount = rec.makes_amount();
    item dummy_container;

    const iteminfo_query *query = full_info ? nullptr : &crafting_query_for_item( dummy_result );

    const std::string result_string = _( "Result" );
    const std::string recipe_output_string = _( "Recipe Outputs" );
    const std::string recipe_result_string = _( "Recipe Result" );
    const std::string container_string = _( "Container" );
    const std::string in_container_string = _( "In sealed container" );
    const std::string container_info_string = _( "Container Information" );

    const ccb::sim::WorldRuntime *const world = crafter.world();
    if( rec.container_id() == itype_id::NULL_ID() && !rec.has_byproducts() ) {
        insert_block_separator( details_info, recipe_result_string, panel_width );
        result_item_details( dummy_result, makes_amount, details_info, result_string,
                             result_uses_charges, rec, batch_size, world, result_description, query );
    } else {
        insert_block_separator( info, recipe_output_string, panel_width );
        if( rec.container_id() != itype_id::NULL_ID() ) {
            dummy_container = item( rec.container_id(), calendar::now( world ),
                                    item::default_charges_tag{}, world );
            result_item_header( dummy_result, makes_amount, info, recipe_result_string,
                                result_uses_charges, rec, batch_size );
            result_item_header( dummy_container, 1, info, in_container_string, false, rec, batch_size );
            insert_block_separator( details_info, recipe_result_string, panel_width );
            result_item_details( dummy_result, makes_amount, details_info, recipe_result_string,
                                 result_uses_charges, rec, batch_size, world, {}, query );
            insert_block_separator( details_info, container_info_string, panel_width );
            result_item_details( dummy_container, 1, details_info, container_string, false,
                                 rec, batch_size, world, {}, query );
        } else {
            result_item_header( dummy_result, makes_amount, info, recipe_result_string,
                                result_uses_charges, rec, batch_size );
            insert_block_separator( details_info, recipe_result_string, panel_width );
            result_item_details( dummy_result, makes_amount, details_info, recipe_result_string,
                                 result_uses_charges, rec, batch_size, world, {}, query );
        }
        if( rec.has_byproducts() ) {
            result_byproducts( rec, info, details_info, batch_size, panel_width, world );
        }
        info.emplace_back( "DESCRIPTION", "  " );
    }
    info.insert( std::end( info ), std::begin( details_info ), std::end( details_info ) );
    return info;
}

// --- Recipe list pipeline ---

static void recursively_expand_recipes( std::vector<const recipe *> &current,
                                        std::vector<int> &indent,
                                        std::map<const recipe *, availability> &availability_cache, int i,
                                        Character &crafter, bool unread_recipes_first, bool highlight_unread_recipes,
                                        const recipe_subset &available_recipes, const std::set<recipe_id> &hidden_recipes,
                                        bool camp_crafting, temp_crafting_inventory *inventory_override )
{
    std::vector<const recipe *> tmp;
    for( const recipe_id &nested : current[i]->nested_category_data ) {

        if( available_recipes.contains( &nested.obj() )
            && hidden_recipes.find( nested ) == hidden_recipes.end()
          ) {
            tmp.push_back( &nested.obj() );
            indent.insert( indent.begin() + i + 1, indent[i] + 2 );
            cached_availability( availability_cache, crafter, nested.obj(), camp_crafting,
                                 inventory_override );
        }
    }

    const bool want_unread = highlight_unread_recipes && unread_recipes_first;
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( crafter.world() );
    const crafting_cost_context sort_ctx{ ccb::domains::character::book_bonuses_nearby( crafter ), {} };
    std::unordered_map<const recipe *, std::string> sort_name_cache;
    std::stable_sort( tmp.begin(), tmp.end(), [
                          &crafter, &availability_cache, want_unread, ui, &sort_ctx, &sort_name_cache
    ]( const recipe * const a, const recipe * const b ) {
        const bool a_read = !want_unread || ( ui != nullptr && ui->read_recipes.count( a->ident() ) );
        const bool b_read = !want_unread || ( ui != nullptr && ui->read_recipes.count( b->ident() ) );
        return recipe_sort_compare( a, b,
                                    availability_cache.at( a ), availability_cache.at( b ),
                                    crafter, sort_ctx, a_read, b_read, want_unread, sort_name_cache );
    } );

    current.insert( current.begin() + i + 1, tmp.begin(), tmp.end() );
}

// TODO: Make this more efficient
static void expand_recipes( std::vector<const recipe *> &current,
                            std::vector<int> &indent,
                            std::map<const recipe *, availability> &availability_cache,
                            Character &crafter, bool unread_recipes_first, bool highlight_unread_recipes,
                            const recipe_subset &available_recipes, const std::set<recipe_id> &hidden_recipes,
                            bool camp_crafting, temp_crafting_inventory *inventory_override )
{
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( crafter.world() );
    if( ui == nullptr ) {
        return;
    }
    for( size_t i = 0; i < current.size(); ++i ) {
        if( current[i]->is_nested()
            && ui->expanded_recipes.find( current[i]->ident() ) != ui->expanded_recipes.end()
          ) {
            recursively_expand_recipes( current, indent, availability_cache, i, crafter,
                                        unread_recipes_first, highlight_unread_recipes, available_recipes,
                                        hidden_recipes, camp_crafting, inventory_override );
        }
    }
}

std::string list_nested( Character &crafter, const recipe *rec,
                         const recipe_subset &available_recipes,
                         int indent_level )
{
    std::string description;
    availability avail( crafter, rec );
    if( rec->is_nested() ) {
        description += colorize( std::string( indent_level,
                                              ' ' ) + rec->result_name() + ":\n", avail.color() );
        for( const recipe_id &r : rec->nested_category_data ) {
            description += list_nested( crafter, &r.obj(), available_recipes, indent_level + 2 );
        }
    } else if( available_recipes.contains( rec ) ) {
        description += colorize( std::string( indent_level,
                                              ' ' ) + rec->result_name() + "\n", avail.color() );
    }

    return description;
}

recipe_list_data build_recipe_list(
    std::vector<const recipe *> picking,
    bool skip_hidden_filter,
    bool skip_sort,
    Character &crafter,
    bool camp_crafting,
    temp_crafting_inventory *inventory_override,
    bool highlight_unread,
    bool unread_first,
    std::map<const recipe *, availability> &availability_cache,
    const recipe_subset &available_recipes )
{
    recipe_list_data result;
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( crafter.world() );

    if( skip_hidden_filter ) {
        result.entries = std::move( picking );
    } else {
        for( const recipe *r : picking ) {
            if( ui != nullptr && ui->hidden_recipes.find( r->ident() ) != ui->hidden_recipes.end() ) {
                continue;
            }
            // Hide nested groups with no available child recipes
            if( r->is_nested() ) {
                bool has_child = false;
                for( const recipe_id &child : r->nested_category_data ) {
                    if( available_recipes.contains( &child.obj() ) ) {
                        has_child = true;
                        break;
                    }
                }
                if( !has_child ) {
                    continue;
                }
            }
            result.entries.push_back( r );
        }
        result.num_hidden = picking.size() - result.entries.size();
    }

    // Cache availability on first display
    for( const recipe *e : result.entries ) {
        cached_availability( availability_cache, crafter, *e, camp_crafting, inventory_override );
    }

    if( !skip_sort ) {
        const bool want_unread = highlight_unread && unread_first;
        const crafting_cost_context sort_ctx{ ccb::domains::character::book_bonuses_nearby( crafter ), {} };
        std::unordered_map<const recipe *, std::string> sort_name_cache;
        std::stable_sort( result.entries.begin(), result.entries.end(), [
                              &crafter, &availability_cache, want_unread, ui, &sort_ctx, &sort_name_cache
        ]( const recipe * const a, const recipe * const b ) {
            const bool a_read = !want_unread || ( ui != nullptr && ui->read_recipes.count( a->ident() ) );
            const bool b_read = !want_unread || ( ui != nullptr && ui->read_recipes.count( b->ident() ) );
            return recipe_sort_compare( a, b,
                                        availability_cache.at( a ), availability_cache.at( b ),
                                        crafter, sort_ctx, a_read, b_read, want_unread, sort_name_cache );
        } );
    }

    // Set up indents and expand nested categories (must happen after sort)
    result.indent.assign( result.entries.size(), 0 );
    const std::set<recipe_id> empty_hidden;
    expand_recipes( result.entries, result.indent, availability_cache, crafter,
                    unread_first, highlight_unread, available_recipes,
                    ui != nullptr ? ui->hidden_recipes : empty_hidden,
                    camp_crafting, inventory_override );

    // Build the parallel availability vector
    result.available.reserve( result.entries.size() );
    std::transform( result.entries.begin(), result.entries.end(),
    std::back_inserter( result.available ), [&]( const recipe * e ) {
        return availability_cache.at( e );
    } );

    return result;
}
