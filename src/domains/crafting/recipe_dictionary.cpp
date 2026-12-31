#include "domains/crafting/recipe_dictionary.h"

#include "domains/crafting/recipe.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/crafting/build_reqs.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_category.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_algo.h"
#include "domains/systems/cata_utility.h"
#include "item.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/mod_tracker.h"
#include "domains/crafting/requirements.h"
#include "domains/character/skill.h"
#include "domains/character/subbodypart.h"
#include "sim/world/opaque_sync.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"

static const flag_id json_flag_NUTRIENT_OVERRIDE( "NUTRIENT_OVERRIDE" );
static const itype_id itype_paper( "paper" );
static const requirement_id requirement_data_uncraft_book( "uncraft_book" );

struct ccb::domains::registries::recipe_deferred_json_state {
    DynamicDataLoader::deferred_json entries;
};

recipe_dictionary recipe_dict;

namespace
{

DynamicDataLoader::deferred_json &deferred_recipes()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::recipe_deferred_json_state>()
           .entries;
}

void delete_if( std::map<recipe_id, recipe> &data,
                const std::function<bool( const recipe & )> &pred )
{
    for( auto it = data.begin(); it != data.end(); ) {
        if( pred( it->second ) ) {
            it = data.erase( it );
        } else {
            ++it;
        }
    }
}

} // namespace

static const recipe null_recipe;
static const std::set<const recipe *> null_match;

template<>
const recipe &string_id<recipe>::obj() const
{
    const auto iter = recipe_dict.recipes.find( *this );
    if( iter != recipe_dict.recipes.end() ) {
        if( iter->second.obsolete ) {
            return null_recipe;
        }
        return iter->second;
    }
    if( *this != NULL_ID() ) {
        debugmsg( "invalid recipe id \"%s\"", c_str() );
    }
    return null_recipe;
}

template<>
bool string_id<recipe>::is_valid() const
{
    return recipe_dict.recipes.find( *this ) != recipe_dict.recipes.end();
}

const recipe &recipe_dictionary::get_uncraft( const itype_id &id )
{
    auto iter = recipe_dict.uncraft.find( recipe_id( id.str() ) );
    return iter != recipe_dict.uncraft.end() ? iter->second : null_recipe;
}

const recipe &recipe_dictionary::get_craft( const itype_id &id )
{
    auto iter = recipe_dict.recipes.find( recipe_id( id.str() ) );
    return iter != recipe_dict.recipes.end() ? iter->second : null_recipe;
}


recipe_subset::recipe_subset( const recipe_subset &other )
    : recipes( other.recipes ),
      recipe_ids( other.recipe_ids ),
      difficulties( other.difficulties ),
      category( other.category ),
      component_dirty( !other.recipes.empty() )
{
}

recipe_subset &recipe_subset::operator=( const recipe_subset &other )
{
    if( this == &other ) {
        return *this;
    }
    recipes = other.recipes;
    recipe_ids = other.recipe_ids;
    difficulties = other.difficulties;
    category = other.category;
    component.clear();
    component_dirty = !recipes.empty();
    return *this;
}

void recipe_subset::rebuild_component_index() const
{
    component.clear();
    for( const recipe *r : recipes ) {
        for( const auto &opts : r->simple_requirements().get_components() ) {
            for( const item_comp &comp : opts ) {
                component[comp.type].insert( r );
            }
        }
    }
    component_dirty = false;
}

const std::set<const recipe *> &recipe_subset::of_component( const itype_id &id ) const
{
    if( component_dirty ) {
        rebuild_component_index();
    }
    auto iter = component.find( id );
    return iter != component.end() ? iter->second : null_match;
}

bool recipe_subset::has_category( const crafting_category_id &cat ) const
{
    const auto iter = category.find( cat );
    if( iter == category.end() ) {
        return false;
    }
    return std::any_of( iter->second.begin(), iter->second.end(), []( const recipe * e ) {
        return !e->obsolete;
    } );
}

const std::set<const recipe *> &recipe_subset::in_category_set(
    const crafting_category_id &cat ) const
{
    const auto iter = category.find( cat );
    return iter != category.end() ? iter->second : null_match;
}

void recipe_dictionary::load_recipe( const JsonObject &jo, const std::string &src )
{
    load( jo, src, recipe_dict.recipes );
}

void recipe_dictionary::load_uncraft( const JsonObject &jo, const std::string &src )
{
    load( jo, src, recipe_dict.uncraft );
}

void recipe_dictionary::load_practice( const JsonObject &jo, const std::string &src )
{
    load( jo, src, recipe_dict.recipes );
}

void recipe_dictionary::load_nested_category( const JsonObject &jo, const std::string &src )
{
    load( jo, src, recipe_dict.recipes );
}

void recipe_dictionary::load( const JsonObject &jo, const std::string &src,
                              std::map<recipe_id, recipe> &out )
{
    recipe r;

    // defer entries dependent upon as-yet unparsed definitions
    if( jo.has_string( "copy-from" ) ) {
        recipe_id base = recipe_id( jo.get_string( "copy-from" ) );
        if( !out.count( base ) ) {
            deferred_recipes().emplace_back( jo, src );
            jo.allow_omitted_members();
            return;
        }
        r = out[ base ];
    }

    r.load( jo, src );
    mod_tracker::assign_src( r, src );
    r.was_loaded = true;

    // Check for duplicate recipe_ids before assigning it to the map
    auto duplicate = out.find( r.ident() );
    if( duplicate != out.end() ) {
        mod_tracker::check_duplicate_entries( r, duplicate->second );
    }

    out[ r.ident() ] = std::move( r );
}

size_t recipe_dictionary::size() const
{
    return recipes.size();
}

std::map<recipe_id, recipe>::const_iterator recipe_dictionary::begin() const
{
    return recipes.begin();
}

std::map<recipe_id, recipe>::const_iterator recipe_dictionary::end() const
{
    return recipes.end();
}

std::map<recipe_id, const recipe *> recipe_dictionary::find_obsoletes(
    const itype_id &item_id ) const
{
    std::map<recipe_id, const recipe *> ret;
    auto p = obsoletes.equal_range( item_id );
    for( auto it = p.first; it != p.second; ++it ) {
        const recipe *r = it->second;
        ret.emplace( r->ident(), r );
    }
    return ret;
}

bool recipe_dictionary::is_item_on_loop( const itype_id &i ) const
{
    return items_on_loops.count( i );
}

void recipe_dictionary::finalize_internal( std::map<recipe_id, recipe> &obj )
{
    static const construction_category_id construction_category_REPAIR( "REPAIR" );
    static const construction_category_id construction_category_DECONSTRUCT( "DECONSTRUCT" );

    std::vector<recipe *> parallel_recipes;
    std::vector<recipe *> serial_recipes;
    parallel_recipes.reserve( obj.size() );
    bool any_blueprints = false;

    for( auto &elem : obj ) {
        erase_if( elem.second.nested_category_data, [&]( const recipe_id & nest ) {
            return !nest.is_valid() || !nest.obj() || nest->will_be_blacklisted();
        } );
        recipe &r = elem.second;
        const bool is_blueprint =
            r.bp_autocalc || !r.blueprint.is_empty() ||
            ( test_mode && r.check_blueprint_needs );
        if( is_blueprint ) {
            any_blueprints = true;
        }
        if( !is_blueprint && !r.is_nested() && r.name_.empty() ) {
            parallel_recipes.push_back( &r );
        } else {
            serial_recipes.push_back( &r );
        }
    }

    build_reqs_lookup_cache base_bp_cache;
    if( any_blueprints ) {
        for( const construction &cons : get_constructions() ) {
            if( cons.post_terrain.empty() || cons.pre_terrain.size() > 1 ||
                cons.category == construction_category_REPAIR ||
                cons.category == construction_category_DECONSTRUCT ||
                cons.is_blacklisted() ) {
                continue;
            }
            base_bp_cache.construction_map.insert( { cons.post_terrain, &cons } );
        }
        base_bp_cache.initialized = true;
    }

    ccb::sim::session::pump_input_events();
    if( !parallel_recipes.empty() ) {
        const int total_parallel = static_cast<int>( parallel_recipes.size() );
        const int worker_tasks = std::min( total_parallel, 64 );
        std::atomic<int> next_recipe_idx{ 0 };
        ccb::sim::parallel_for_compute_indices( worker_tasks, [&]( int ) {
            for( ;; ) {
                const int idx = next_recipe_idx.fetch_add( 1, std::memory_order_relaxed );
                if( idx >= total_parallel ) {
                    break;
                }
                parallel_recipes[static_cast<std::size_t>( idx )]->finalize( nullptr );
            }
        } );
    }
    flush_worker_debugmsgs();

    for( recipe *r : serial_recipes ) {
        r->finalize( &base_bp_cache );
        ccb::sim::session::pump_input_events();
    }
    // remove any blacklisted or invalid recipes...
    ::delete_if( obj, []( const recipe & elem ) {
        if( elem.is_blacklisted() ) {
            return true;
        }

        if( elem.obsolete ) {
            return false;
        }

        const std::string error = elem.get_consistency_error();

        if( !error.empty() ) {
            debugmsg( "Recipe %s %s.", elem.ident().c_str(), error.c_str() );
        }

        return !error.empty();
    } );
}

void recipe_dictionary::find_items_on_loops()
{
    // Check for infinite recipe loops in food (which are problematic for
    // nutrient calculations).
    //
    // Start by building a directed graph of itypes to potential components of
    // those itypes.
    items_on_loops.clear();
    std::unordered_map<itype_id, std::vector<itype_id>> potential_components_of;
    for( const itype *i : item_controller->all() ) {
        if( !i->comestible || i->has_flag( json_flag_NUTRIENT_OVERRIDE ) ) {
            continue;
        }
        std::vector<itype_id> &potential_components = potential_components_of[i->get_id()];
        for( const recipe_id &rec : i->recipes ) {
            const requirement_data &requirements = rec->simple_requirements();
            const requirement_data::alter_item_comp_vector &component_requirements =
                requirements.get_components();

            for( const std::vector<item_comp> &component_options : component_requirements ) {
                for( const item_comp &component_option : component_options ) {
                    potential_components.push_back( component_option.type );
                }
            }
        }
    }

    // Now check that graph for loops
    std::vector<std::vector<itype_id>> loops = cata::find_cycles( potential_components_of );
    for( const std::vector<itype_id> &loop : loops ) {
        std::string error_message =
            "loop in comestible recipes detected: " + loop.back().str();
        for( const itype_id &i : loop ) {
            error_message += " -> " + i.str();
            items_on_loops.insert( i );
        }
        error_message += ".  Such loops can be broken by either removing or altering "
                         "recipes or marking one of the items involved with the NUTRIENT_OVERRIDE "
                         "flag";
        debugmsg( error_message );
    }
}

void recipe_dictionary::resolve_deferred()
{
    DynamicDataLoader::get_instance().load_deferred( deferred_recipes(), false );
}

void recipe_dictionary::finalize()
{
    static const bool profile_startup = std::getenv( "CCB_STARTUP_PROFILE" ) != nullptr;
    using clock = std::chrono::steady_clock;
    const auto elapsed_since = []( const clock::time_point t ) {
        return std::chrono::duration<double, std::milli>( clock::now() - t ).count();
    };
    const clock::time_point t_deferred = profile_startup ? clock::now() : clock::time_point{};
    DynamicDataLoader::get_instance().load_deferred( deferred_recipes() );

    // remove abstract recipes
    delete_if( []( const recipe & element ) {
        return element.abstract;
    } );
    const double ms_deferred = profile_startup ? elapsed_since( t_deferred ) : 0.0;

    const clock::time_point t_recipes = profile_startup ? clock::now() : clock::time_point{};
    finalize_internal( recipe_dict.recipes );
    const double ms_recipes = profile_startup ? elapsed_since( t_recipes ) : 0.0;

    const clock::time_point t_uncraft = profile_startup ? clock::now() : clock::time_point{};
    finalize_internal( recipe_dict.uncraft );
    const double ms_uncraft = profile_startup ? elapsed_since( t_uncraft ) : 0.0;

    const clock::time_point t_book = profile_startup ? clock::now() : clock::time_point{};

    for( const auto &e : recipe_dict.recipes ) {
        const recipe &r = e.second;

        if( r.obsolete ) {
            continue;
        }

        for( const auto &bk : r.booksets ) {
            const itype *booktype = item::find_type( bk.first );
            int req = bk.second.skill_req > 0 ? bk.second.skill_req : std::max( booktype->book->req,
                      r.difficulty );
            islot_book::recipe_with_description_t desc{ &r, req, bk.second.alt_name, bk.second.hidden };
            const_cast<islot_book &>( *booktype->book ).recipes.insert( desc );
        }

        // if reversible and no specific uncraft recipe exists use this recipe

        const string_id<recipe> uncraft_id = recipe_id( r.result().str() );
        if( r.is_reversible() && !recipe_dict.uncraft.count( uncraft_id ) ) {
            recipe_dict.uncraft[ uncraft_id ] = r;

            if( r.uncraft_time > 0 ) {
                // If a specified uncraft time has been given, use that in the uncraft
                // recipe rather than the original.
                recipe_dict.uncraft[ uncraft_id ].time = r.uncraft_time;
            }
        }
    }

    // add pseudo uncrafting recipes
    for( const itype *e : item_controller->all() ) {
        const itype_id id = e->get_id();
        const recipe_id rid = recipe_id( id.str() );

        // books that don't already have an uncrafting recipe
        if( e->book && !recipe_dict.uncraft.count( rid ) && e->weight > 0_gram ) {
            const int pages = e->weight / itype_paper->weight;
            recipe &bk = recipe_dict.uncraft[rid];
            bk.id = rid;
            bk.result_ = id;
            bk.reversible = true;
            bk.requirements_ = *requirement_data_uncraft_book * pages;
            // TODO: allow specifying time in requirement_data
            bk.time = pages * 10;
        }
    }

    // Check for nested items without a category to make sure nothing is getting lost
    std::unordered_set<recipe_id> nested_members;
    for( const auto &nest : recipe_dict.recipes ) {
        if( nest.second.is_nested() ) {
            nested_members.insert( nest.second.nested_category_data.begin(),
                                   nest.second.nested_category_data.end() );
        }
    }
    for( const auto &rec : recipe_dict.recipes ) {
        if( rec.second.subcategory == "CSC_*_NESTED" &&
            nested_members.count( rec.first ) == 0 ) {
            debugmsg( "recipe %s is nested but isn't in a nested group.  It will be impossible to path to by the player.",
                      rec.first.str() );
        }
    }

    // Cache auto-learn recipes and blueprints
    for( const auto &e : recipe_dict.recipes ) {
        if( e.second.obsolete ) {
            recipe_dict.obsoletes.emplace( e.second.result(), &e.second );
        }
        if( e.second.autolearn ) {
            recipe_dict.autolearn.insert( &e.second );
        }
        if( e.second.is_nested() ) {
            recipe_dict.nested.insert( &e.second );
        }
        if( e.second.is_blueprint() ) {
            recipe_dict.blueprints.insert( &e.second );
        }
    }

    const double ms_book = profile_startup ? elapsed_since( t_book ) : 0.0;
    const clock::time_point t_loops = profile_startup ? clock::now() : clock::time_point{};
    recipe_dict.find_items_on_loops();
    if( profile_startup ) {
        const double ms_loops = elapsed_since( t_loops );
        DebugLog( D_INFO, D_MAIN )
                << "[startup_profile] Finalizing/Crafting recipes subphases: load_deferred="
                << ms_deferred << "ms recipes=" << ms_recipes << "ms uncraft=" << ms_uncraft
                << "ms booksets_reversible=" << ms_book << "ms loops=" << ms_loops << "ms";
    }
}

void recipe_dictionary::check_consistency()
{
    for( const auto &e : recipe_dict.recipes ) {
        const recipe &r = e.second;

        if( r.category.str().empty() ) {
            if( !r.subcategory.empty() ) {
                debugmsg( "recipe %s has subcategory but no category", r.ident().str() );
            }

            continue;
        }

        if( !r.category.is_valid() ) {
            debugmsg( "recipe %s has invalid category %s", r.ident().str(), r.category.str() );
            continue;
        }

        const std::vector<std::string> &subcategories = r.category->subcategories;

        if( !r.subcategory.empty() ) {
            auto it = std::find( subcategories.begin(), subcategories.end(), r.subcategory );
            if( it == subcategories.end() ) {
                debugmsg(
                    "recipe %s has subcategory %s which is invalid or doesn't match category %s",
                    r.ident().str(), r.subcategory, r.category.str() );
            }
        }
    }

    for( const auto &e : recipe_dict.recipes ) {
        const recipe &r = e.second;

        if( !r.blueprint.is_empty() && !has_update_mapgen_for( r.blueprint ) ) {
            debugmsg( "recipe %s specifies invalid construction_blueprint %s; that should be a "
                      "defined update_mapgen_id but is not", r.ident().str(), r.blueprint.str() );
        }
    }
}

void recipe_dictionary::reset()
{
    recipe_dict.blueprints.clear();
    recipe_dict.autolearn.clear();
    recipe_dict.nested.clear();
    recipe_dict.obsoletes.clear();
    recipe_dict.recipes.clear();
    recipe_dict.uncraft.clear();
    recipe_dict.items_on_loops.clear();
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::recipe_deferred_json_state>() ) {
        for( std::pair<JsonObject, std::string> &deferred_json : state->entries ) {
            deferred_json.first.allow_omitted_members();
        }
        state->entries.clear();
    }
}

void recipe_dictionary::delete_if( const std::function<bool( const recipe & )> &pred )
{
    ::delete_if( recipe_dict.recipes, pred );
    ::delete_if( recipe_dict.uncraft, pred );
}
