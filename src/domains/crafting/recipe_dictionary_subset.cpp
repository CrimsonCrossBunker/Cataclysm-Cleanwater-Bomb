#include "domains/crafting/recipe_dictionary.h"

#include "domains/crafting/recipe.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <climits>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/character/character_id.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/output_text.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/character/world_ui_session.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_debug_item_search( "debug_item_search" );

// searches for left-anchored partial match in the relevant recipe requirements set
template <class group>
static bool search_reqs( const group &gp, std::string_view txt )
{
    return std::any_of( gp.begin(), gp.end(), [&]( const typename group::value_type & opts ) {
        return std::any_of( opts.begin(),
        opts.end(), [&]( const typename group::value_type::value_type & e ) {
            return lcmatch( e.to_string(), txt );
        } );
    } );
}
// template specialization to make component searches easier
template<>
bool search_reqs( const std::vector<std::vector<item_comp> > &gp,
                  std::string_view txt )
{
    return std::any_of( gp.begin(), gp.end(), [&]( const std::vector<item_comp> &opts ) {
        return std::any_of( opts.begin(), opts.end(), [&]( const item_comp & ic ) {
            return lcmatch( item::nname( ic.type ), txt );
        } );
    } );
}

std::vector<const recipe *> recipe_subset::favorite( const ccb::sim::WorldRuntime *const wr ) const
{
    std::vector<const recipe *> res;
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( wr );
    if( ui == nullptr || ui->favorite_recipes.empty() ) {
        return res;
    }

    std::copy_if( recipes.begin(), recipes.end(), std::back_inserter( res ), [&]( const recipe * r ) {
        if( !*r || r->obsolete ) {
            return false;
        }
        return ui->favorite_recipes.find( r->ident() ) != ui->favorite_recipes.end();
    } );

    return res;
}

std::vector<const recipe *> recipe_subset::hidden( const ccb::sim::WorldRuntime *const wr ) const
{
    std::vector<const recipe *> res;
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( wr );
    if( ui == nullptr || ui->hidden_recipes.empty() ) {
        return res;
    }

    std::copy_if( recipes.begin(), recipes.end(), std::back_inserter( res ), [&]( const recipe * r ) {
        if( !*r || r->obsolete ) {
            return false;
        }
        return ui->hidden_recipes.find( r->ident() ) != ui->hidden_recipes.end();
    } );

    return res;
}

std::vector<const recipe *> recipe_subset::expanded( const ccb::sim::WorldRuntime *const wr ) const
{
    std::vector<const recipe *> res;
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( wr );
    if( ui == nullptr ) {
        return res;
    }

    std::copy_if( recipes.begin(), recipes.end(), std::back_inserter( res ), [&]( const recipe * r ) {
        if( !*r || r->obsolete ) {
            return false;
        }
        return ui->expanded_recipes.find( r->ident() ) != ui->expanded_recipes.end();
    } );

    return res;
}

std::vector<const recipe *> recipe_subset::recent( const ccb::sim::WorldRuntime *const wr ) const
{
    std::vector<const recipe *> res;
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( wr );
    if( ui == nullptr || ui->recent_recipes.empty() ) {
        return res;
    }

    for( auto rec_id = ui->recent_recipes.rbegin(); rec_id != ui->recent_recipes.rend();
         ++rec_id ) {
        if( recipe_ids.count( *rec_id ) == 0 ) {
            continue;
        }
        const recipe *const canonical = &( *rec_id ).obj();
        if( *canonical && !canonical->obsolete && recipes.count( canonical ) > 0 ) {
            res.push_back( canonical );
            continue;
        }
        std::copy_if( recipes.begin(), recipes.end(), std::back_inserter( res ),
        [&rec_id]( const recipe * r ) {
            return *r && !( *rec_id != r->ident() || r->obsolete );
        } );
    }

    return res;
}

// Cache for the search function
struct recipe_info_cache {
    std::map<itype_id, std::string> items;
    time_point valid_turn = calendar::before_time_starts;
};

static std::string cached_item_info( const itype_id &item_type, const time_point &now,
                                     const ccb::sim::WorldRuntime *const wr )
{
    if( wr == nullptr ) {
        const item result( item_type );
        return ccb::domains::items::info( result, true, nullptr );
    }
    std::shared_ptr<recipe_info_cache> cache =
        std::static_pointer_cast<recipe_info_cache>(
            wr->get_or_init_cache_slot( ccb::sim::WorldDomainSlot::recipe_search_cache,
    []() -> std::shared_ptr<void> {
        return std::make_shared<recipe_info_cache>();
    } ) );
    if( cache->valid_turn != now ) {
        cache->valid_turn = now;
        cache->items.clear();
    }
    const auto iter = cache->items.find( item_type );
    if( iter != cache->items.end() ) {
        return iter->second;
    }
    const item result( item_type );
    return cache->items.emplace( item_type,
                                 ccb::domains::items::info( result, true, nullptr ) ).first->second;
}

// Keep search filter state stack-local to a single search cycle
struct recipe_search_scratch {
    itype filtered_fake_itype;
    item filtered_fake_item;
    std::unordered_set<bodypart_id> filtered_bodyparts;
    std::unordered_set<sub_bodypart_id> filtered_sub_bodyparts;
    std::unordered_set<layer_level> filtered_layers;
};

template<typename Unit, size_t N>
static Unit can_contain_filter( std::string_view hint, std::string_view txt, Unit max,
                                const std::array<std::pair<std::string_view, Unit>, N> &units,
                                recipe_search_scratch &scratch, const ccb::sim::WorldRuntime *wr )
{
    // TODO: LAMBDA_NORETURN_CLANG21x1 can be replaced with [[noreturn]] once we switch to C++23 on all compilers
    auto const error = [hint, txt]( char const *, size_t /* offset */ ) LAMBDA_NORETURN_CLANG21x1 {
        throw std::runtime_error( _( string_format( hint, txt ) ) );
    };
    // Start at max. On convert failure: results are empty and user knows it is unusable.
    Unit uni = max;
    try {
        uni = detail::read_from_json_string_common<Unit>( txt, units, error );
    } catch( std::runtime_error &err ) {
        ccb::sim::messages::push( wr, m_info, "%s", err.what() );
    }
    // copy the debug item template (itype)
    scratch.filtered_fake_itype = itype( *item_controller->find_template( itype_debug_item_search ) );
    return uni;
}

namespace
{

bool recipe_matches_book_search( const recipe *r, std::string_view txt, const Character *crafter )
{
    if( crafter == nullptr ) {
        debugmsg( "search_type::book requires a crafter to be provided, since it checks crafting group and crafters inventory" );
        return false;
    }
    const Character &crafter_ref = *crafter;
    const temp_crafting_inventory &crafting_inventory = crafter_ref.crafting_inventory();

    bool found = false;
    crafting_inventory.visit_items(
    [&]( item * node, item * ) {
        for( const auto &recipe : ccb::domains::items::get_available_recipes( *node, crafter_ref ) ) {
            if( recipe.first == r && ( lcmatch( node->display_name(), txt ) ||
                                       lcmatch( item::nname( node->typeId() ), txt ) ) ) {
                found = true;
                return VisitResponse::ABORT;
            }
        }
        return VisitResponse::NEXT;
    } );

    if( found ) {
        return true;
    }

    std::vector<const Character *> knowing_helpers;
    for( const Character *helper : ccb::domains::character::get_crafting_group( crafter_ref ) ) {
        if( crafter_ref.getID() != helper->getID() && helper->knows_recipe( r ) ) {
            knowing_helpers.push_back( helper );
        }
    }

    return std::any_of( knowing_helpers.begin(), knowing_helpers.end(),
    [&txt]( const Character * helper ) {
        const ccb::sim::WorldRuntime *const wr = helper->world();
        const bool is_u = wr != nullptr && wr->primary_avatar() != nullptr && helper == &wr->u();
        return lcmatch( is_u ? _( "You" ) : helper->get_name(), txt );
    } );
}

bool recipe_matches_difficulty_search( const recipe *r, std::string_view txt )
{
    std::string range_start;
    std::string range_end;
    bool use_range = false;
    for( const char &chr : txt ) {
        if( std::isdigit( chr ) ) {
            if( use_range ) {
                range_end += chr;
            } else {
                range_start += chr;
            }
        } else if( chr == '~' ) {
            use_range = true;
        } else {
            // unexpected character
            return true;
        }
    }

    int start = 0;
    int end = INT_MAX;

    if( use_range ) {
        if( !range_start.empty() ) {
            start = std::stoi( range_start );
        }
        if( !range_end.empty() ) {
            end = std::stoi( range_end );
        }
        if( range_start.empty() && range_end.empty() ) {
            return true;
        }
    } else {
        if( !range_start.empty() ) {
            start = std::stoi( range_start );
        }
        if( range_start.empty() && range_end.empty() ) {
            return true;
        }
    }

    if( use_range && start > end ) {
        std::swap( start, end );
    }

    if( use_range ) {
        // check if number is between two numbers inclusive
        return r->difficulty == clamp( r->difficulty, start, end );
    }
    return r->difficulty == start;
}

bool recipe_matches_search( const recipe *r, std::string_view txt,
                            const recipe_subset::search_type key, const Character *crafter,
                            const recipe_search_scratch &scratch )
{
    if( !*r || r->obsolete ) {
        return false;
    }
    switch( key ) {
        case recipe_subset::search_type::name:
            return lcmatch( r->result_name(), txt );

        case recipe_subset::search_type::exclude_name:
            return !lcmatch( r->result_name(), txt );

        case recipe_subset::search_type::skill: {
            if( r->skill_used && lcmatch( r->skill_used->name(), txt ) ) {
                return true;
            }
            const auto &skills = r->required_skills;
            return std::any_of( skills.begin(), skills.end(), [&]( const std::pair<skill_id, int> &e ) {
                return lcmatch( e.first->name(), txt );
            } );
        }

        case recipe_subset::search_type::primary_skill:
            return lcmatch( r->skill_used->name(), txt );

        case recipe_subset::search_type::component:
            return search_reqs( r->simple_requirements().get_components(), txt );

        case recipe_subset::search_type::tool:
            return search_reqs( r->simple_requirements().get_tools(), txt );

        case recipe_subset::search_type::quality:
            return search_reqs( r->simple_requirements().get_qualities(), txt );

        case recipe_subset::search_type::quality_result:
            return item::find_type( r->result() )->has_any_quality( txt );

        case recipe_subset::search_type::length:
        case recipe_subset::search_type::volume:
        case recipe_subset::search_type::mass:
            return ccb::domains::items::can_contain( item( r->result() ),
                    scratch.filtered_fake_item ).success();

        case recipe_subset::search_type::covers: {
            const item result_item( r->result() );
            return std::any_of( scratch.filtered_bodyparts.begin(), scratch.filtered_bodyparts.end(),
            [&result_item]( const bodypart_id & bp ) {
                return ccb::domains::items::covers( result_item, bp );
            } )
            || std::any_of( scratch.filtered_sub_bodyparts.begin(), scratch.filtered_sub_bodyparts.end(),
            [&result_item]( const sub_bodypart_id & sbp ) {
                return ccb::domains::items::covers( result_item, sbp );
            } );
        }

        case recipe_subset::search_type::layer: {
            const std::vector<layer_level> layers = ccb::domains::items::get_layer( item( r->result() ) );
            return std::any_of( layers.begin(), layers.end(), [&scratch]( layer_level l ) {
                return scratch.filtered_layers.count( l );
            } );
        }

        case recipe_subset::search_type::description_result: {
            if( r->is_practice() ) {
                return lcmatch( r->description.translated(), txt );
            }
            // Info is always rendered for avatar anyway, no need to cache per Character then.
            const ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
            return lcmatch( remove_color_tags( cached_item_info( r->result(),
                                               wr != nullptr ? calendar::now( wr ) : calendar::turn_zero,
                                               wr ) ), txt );
        }

        case recipe_subset::search_type::proficiency:
            return lcmatch( r->recipe_proficiencies_string(), txt );

        case recipe_subset::search_type::book:
            return recipe_matches_book_search( r, txt, crafter );

        case recipe_subset::search_type::difficulty:
            return recipe_matches_difficulty_search( r, txt );

        case recipe_subset::search_type::activity_level:
            return lcmatch( display::activity_level_str( r->exertion_level() ), txt );

        default:
            return false;
    }
}

void prepare_recipe_search_filters( std::string_view txt, const recipe_subset::search_type key,
                                    recipe_search_scratch &scratch, const ccb::sim::WorldRuntime *wr )
{
    switch( key ) {
        case recipe_subset::search_type::length: {
            units::length len = can_contain_filter(
                                    "Failed to convert '%s' to length.\nValid examples:\n122 cm\n1101mm\n2   meter",
                                    txt, units::length::max(), units::length_units, scratch, wr );

            scratch.filtered_fake_itype.longest_side = len;
            scratch.filtered_fake_item = item( &scratch.filtered_fake_itype );
            // make the item hard, otherwise longest_side is ignored
            scratch.filtered_fake_item.set_flag( flag_HARD );
            break;
        }
        case recipe_subset::search_type::volume: {
            units::volume vol = can_contain_filter(
                                    "Failed to convert '%s' to volume.\nValid examples:\n750 ml\n4L",
                                    txt, units::volume::max(), units::volume_units, scratch, wr );

            scratch.filtered_fake_itype.volume = vol;
            scratch.filtered_fake_item = item( &scratch.filtered_fake_itype );
            break;
        }
        case recipe_subset::search_type::mass: {
            units::mass mas = can_contain_filter(
                                  "Failed to convert '%s' to mass.\nValid examples:\n12 mg\n400g\n25  kg",
                                  txt, units::mass::max(), units::mass_units, scratch, wr );

            scratch.filtered_fake_itype.weight = mas;
            scratch.filtered_fake_item = item( &scratch.filtered_fake_itype );
            break;
        }
        case recipe_subset::search_type::covers: {
            scratch.filtered_bodyparts.clear();
            scratch.filtered_sub_bodyparts.clear();
            for( const body_part &bp : all_body_parts ) {
                const bodypart_str_id &bp_str_id = convert_bp( bp );
                if( lcmatch( body_part_name( bp_str_id, 1 ), txt )
                    || lcmatch( body_part_name( bp_str_id, 2 ), txt ) ) {
                    scratch.filtered_bodyparts.insert( bp_str_id->id );
                }
                for( const sub_bodypart_str_id &sbp : bp_str_id->sub_parts ) {
                    if( lcmatch( sbp->name.translated(), txt )
                        || lcmatch( sbp->name_multiple.translated(), txt ) ) {
                        scratch.filtered_sub_bodyparts.insert( sbp->id );
                    }
                }
            }
            break;
        }
        case recipe_subset::search_type::layer: {
            scratch.filtered_layers.clear();
            for( layer_level layer = layer_level( 0 ); layer != layer_level::NUM_LAYER_LEVELS; ++layer ) {
                if( lcmatch( ccb::domains::items::layer_to_string( layer ), txt ) ) {
                    scratch.filtered_layers.insert( layer );
                }
            }
            break;
        }
        default:
            break;
    }
}

} // namespace

std::vector<const recipe *> recipe_subset::search(
    std::string_view txt, const search_type key,
    const Character *crafter,
    const std::function<void( size_t, size_t )> &progress_callback ) const
{
    recipe_search_scratch scratch;
    prepare_recipe_search_filters( txt, key, scratch,
                                   crafter != nullptr ? crafter->world() : nullptr );

    // search
    std::vector<const recipe *> res;
    size_t i = 0;
    std::chrono::steady_clock::time_point next_input_check = std::chrono::steady_clock::now();
    for( const recipe *r : recipes ) {
        if( !test_mode && std::chrono::steady_clock::now() > next_input_check ) {
            next_input_check = std::chrono::steady_clock::now() + std::chrono::milliseconds( 250 );
            if( ccb::sim::session::poll_search_cancel() ) {
                return res;
            }
        }
        if( progress_callback ) {
            progress_callback( i, recipes.size() );
        }
        if( recipe_matches_search( r, txt, key, crafter, scratch ) ) {
            res.push_back( r );
        }
        ++i;
    }

    return res;
}

recipe_subset::recipe_subset( const recipe_subset &src, const std::vector<const recipe *> &recipes )
{
    for( const recipe *elem : recipes ) {
        include( elem, src.get_custom_difficulty( elem ) );
    }
}

recipe_subset recipe_subset::reduce(
    std::string_view txt, const search_type key,
    const std::function<void( size_t, size_t )> &progress_callback ) const
{
    return recipe_subset( *this, search( txt, key, nullptr, progress_callback ) );
}

recipe_subset recipe_subset::reduce(
    std::string_view txt, const Character &crafter, const search_type key,
    const std::function<void( size_t, size_t )> &progress_callback ) const
{
    return recipe_subset( *this, search( txt, key, &crafter, progress_callback ) );
}
recipe_subset recipe_subset::intersection( const recipe_subset &subset ) const
{
    std::vector<const recipe *> intersection_result;
    std::set_intersection( this->begin(), this->end(), subset.begin(), subset.end(),
                           std::back_inserter( intersection_result ) );
    return recipe_subset( *this, intersection_result );
}
recipe_subset recipe_subset::difference( const recipe_subset &subset ) const
{
    return difference( subset.recipes );
}
recipe_subset recipe_subset::difference( const std::set<const recipe *> &recipe_set ) const
{
    std::vector<const recipe *> difference_result;
    std::set_difference( this->begin(), this->end(), recipe_set.begin(), recipe_set.end(),
                         std::back_inserter( difference_result ) );
    return recipe_subset( *this, difference_result );
}

std::vector<const recipe *> recipe_subset::recipes_that_produce( const itype_id &item ) const
{
    std::vector<const recipe *> res;

    std::copy_if( recipes.begin(), recipes.end(), std::back_inserter( res ), [&]( const recipe * r ) {
        return !r->obsolete && ( item == r->result() || r->in_byproducts( item ) );
    } );

    return res;
}

bool recipe_subset::empty_category( const crafting_category_id &cat,
                                    const std::string &subcat,
                                    const ccb::sim::WorldRuntime *const wr ) const
{
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( wr );
    if( subcat == "CSC_*_FAVORITE" ) {
        return ui == nullptr || ui->favorite_recipes.empty();
    } else if( subcat == "CSC_*_RECENT" ) {
        return ui == nullptr || ui->recent_recipes.empty();
    } else if( subcat == "CSC_*_HIDDEN" ) {
        return ui == nullptr || ui->hidden_recipes.empty();
    } else if( cat->is_wildcard ) {
        //any other category in CC_* is populated
        return false;
    }

    auto iter = category.find( cat );
    if( iter != category.end() ) {
        if( subcat.empty() ) {
            return false;
        } else {
            for( const recipe *e : iter->second ) {
                if( e->subcategory == subcat ) {
                    return false;
                }
            }
        }
    }
    return true;
}

std::vector<const recipe *> recipe_subset::in_category( const crafting_category_id &cat,
        const std::string &subcat ) const
{
    std::vector<const recipe *> res;
    auto iter = category.find( cat );
    if( iter != category.end() ) {
        if( subcat.empty() ) {
            std::copy_if( iter->second.begin(), iter->second.end(),
            std::back_inserter( res ), [&]( const recipe * e ) {
                return !e->obsolete;
            } );
        } else {
            std::copy_if( iter->second.begin(), iter->second.end(),
            std::back_inserter( res ), [&subcat]( const recipe * e ) {
                if( e->obsolete ) {
                    return false;
                }
                return e->subcategory == subcat;
            } );
        }
    }
    return res;
}

void recipe_subset::include( const recipe *r, int custom_difficulty )
{
    // Removed and obsolete saved recipe IDs resolve to the shared null recipe.
    // Admitting it makes every such child of a nested group appear available.
    if( r == nullptr || !*r || r->obsolete ) {
        return;
    }
    if( custom_difficulty < 0 ) {
        custom_difficulty = r->difficulty;
    }
    // We always prefer lower difficulty for the subset, but we save it only if it's not default
    if( recipes.count( r ) > 0 ) {
        const auto iter = difficulties.find( r );
        // See if we need to lower the difficulty of the existing recipe
        if( iter != difficulties.end() && custom_difficulty < iter->second ) {
            if( custom_difficulty != r->difficulty ) {
                iter->second = custom_difficulty; // Added again with lower difficulty
            } else {
                difficulties.erase( iter ); // No need to keep the default difficulty. Free some memory
            }
        } else if( custom_difficulty < r->difficulty ) {
            difficulties[r] = custom_difficulty; // Added again with lower difficulty
        }
    } else {
        category[r->category].insert( r );
        // Set the difficulty if it's not the default
        if( custom_difficulty != r->difficulty ) {
            difficulties[r] = custom_difficulty;
        }
        // insert the recipe; component index is rebuilt lazily on of_component()
        recipes.insert( r );
        recipe_ids.insert( r->ident() );
        component_dirty = true;
    }
}

void recipe_subset::remove( const recipe *r )
{
    if( recipes.erase( r ) == 0 || r == nullptr ) {
        return;
    }
    difficulties.erase( r );
    if( auto cat_it = category.find( r->category ); cat_it != category.end() ) {
        cat_it->second.erase( r );
        if( cat_it->second.empty() ) {
            category.erase( cat_it );
        }
    }
    const recipe_id &removed_id = r->ident();
    const bool still_present = std::any_of( recipes.begin(), recipes.end(),
    [&removed_id]( const recipe * elem ) {
        return elem->ident() == removed_id;
    } );
    if( !still_present ) {
        recipe_ids.erase( removed_id );
    }
    component_dirty = true;
}

void recipe_subset::include( const recipe_subset &subset )
{
    for( const recipe * const &elem : subset ) {
        include( elem, subset.get_custom_difficulty( elem ) );
    }
}

int recipe_subset::get_custom_difficulty( const recipe *r ) const
{
    const auto iter = difficulties.find( r );
    if( iter != difficulties.end() ) {
        return iter->second;
    }
    return r->difficulty;
}
