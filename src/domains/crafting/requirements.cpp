#include "domains/crafting/requirements.h"

#include "domains/crafting/crafting.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdlib>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/inventory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"

struct ccb::domains::registries::requirement_catalog_state {
    struct layered_requirement {
        std::optional<requirement_data> base;
        std::vector<requirement_source_layer> layers;
    };

    std::map<requirement_id, requirement_data> requirements_all;
    std::map<requirement_id, layered_requirement> requirement_layers;
    std::unordered_map<std::string, std::size_t> requirement_mod_indices;
    std::unordered_map<std::string, std::size_t> requirement_companion_indices;
};

namespace
{
ccb::domains::registries::requirement_catalog_state &requirement_catalog()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::requirement_catalog_state>();
}

std::tuple<int, std::size_t, std::size_t> requirement_source_order( const std::string &source )
{
    if( source == "core" ) {
        return { 0, 0, {} };
    }
    const auto &catalog = requirement_catalog();
    const std::size_t separator = source.find( '#' );
    const auto owner = catalog.requirement_mod_indices.find( source.substr( 0, separator ) );
    if( owner == catalog.requirement_mod_indices.end() ) {
        return { 3, 0, {} };
    }
    if( separator == std::string::npos ) {
        return { 1, owner->second, {} };
    }
    const auto companion = catalog.requirement_companion_indices.find( source.substr( separator + 1 ) );
    return { 2, owner->second, companion == catalog.requirement_companion_indices.end() ?
             catalog.requirement_companion_indices.size() : companion->second };
}
} // namespace

void requirement_data::set_mod_load_order( const std::vector<mod_id> &mods )
{
    auto &catalog = requirement_catalog();
    catalog.requirement_mod_indices.clear();
    for( std::size_t i = 0; i < mods.size(); ++i ) {
        catalog.requirement_mod_indices.emplace( mods[i].str(), i );
    }
    std::vector<mod_id> companions = mods;
    std::sort( companions.begin(), companions.end() );
    catalog.requirement_companion_indices.clear();
    for( std::size_t i = 0; i < companions.size(); ++i ) {
        catalog.requirement_companion_indices.emplace( companions[i].str(), i );
    }
}

std::map<requirement_id, requirement_data> &requirement_data::registry()
{
    return requirement_catalog().requirements_all;
}

/** @relates string_id */
template<>
bool string_id<requirement_data>::is_valid() const
{
    return requirement_catalog().requirements_all.count( *this );
}

/** @relates string_id */
template<>
const requirement_data &string_id<requirement_data>::obj() const
{
    const auto &reqs = requirement_catalog().requirements_all;
    const auto found = reqs.find( *this );
    if( found == reqs.end() ) {
        debugmsg( "Tried to get invalid requirements: %s", c_str() );
        static const requirement_data null_requirement{};
        return null_requirement;
    }
    return found->second;
}

std::vector<requirement_data> requirement_data::get_all()
{
    const auto &reqs = requirement_catalog().requirements_all;
    std::vector<requirement_data> ret;
    ret.reserve( reqs.size() );
    for( const std::pair<const requirement_id, requirement_data> &pair : reqs ) {
        ret.push_back( pair.second );
    }
    return ret;
}

namespace
{
generic_factory<quality> quality_factory( "tool quality" );
} // namespace

generic_factory<quality> &ccb::domains::registries::tool_quality_registry()
{
    return quality_factory;
}

void quality::reset()
{
    quality_factory.reset();
}

void quality::load_static( const JsonObject &jo, const std::string &src )
{
    quality_factory.load( jo, src );
}

void quality::finalize_all()
{
    quality_factory.finalize();
}

void quality::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", name );

    for( JsonArray levels : jo.get_array( "usages" ) ) {
        const int level = levels.get_int( 0 );
        for( const std::string line : levels.get_array( 1 ) ) {
            usages.emplace_back( level, line );
        }
    }
}

/** @relates string_id */
template<>
const quality &string_id<quality>::obj() const
{
    return quality_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<quality>::is_valid() const
{
    return quality_factory.is_valid( *this );
}

template<typename T>
void requirement_data::load_obj_list( const JsonArray &jsarr, std::vector< std::vector<T> > &objs )
{
    for( const JsonValue entry : jsarr ) {
        if( entry.test_array() ) {
            std::vector<T> choices;
            for( const JsonValue subentry : entry.get_array() ) {
                choices.push_back( T() );
                choices.back().load( subentry );
            }
            if( !choices.empty() ) {
                objs.push_back( choices );
            }
        } else {
            // tool qualities don't normally use a list of alternatives
            // each quality is mandatory.
            objs.push_back( std::vector<T>( 1 ) );
            objs.back().back().load( entry );
        }
    }
}

void requirement_data::load_requirement( const JsonObject &jsobj, const requirement_id &id,
        const bool check_extend, const bool is_abstract, const std::string_view source )
{
    requirement_data req;
    requirement_data ext;

    if( check_extend && jsobj.has_object( "extend" ) ) {
        JsonObject jext = jsobj.get_object( "extend" );
        if( jext.has_member( "components" ) ) {
            load_obj_list( jext.get_array( "components" ), ext.components );
        }
        if( jext.has_member( "qualities" ) ) {
            load_obj_list( jext.get_array( "qualities" ), ext.qualities );
        }
        if( jext.has_member( "tools" ) ) {
            load_obj_list( jext.get_array( "tools" ), ext.tools );
        }
    }

    if( ext.components.empty() || jsobj.has_member( "components" ) ) {
        load_obj_list( jsobj.get_array( "components" ), req.components );
        if( is_abstract && !req.components.empty() ) {
            debugmsg( "Abstract recipe %s has components, which cannot be inherited.  "
                      "This is probably an error.", id.str() );
        }
    }
    if( ext.qualities.empty() || jsobj.has_member( "qualities" ) ) {
        load_obj_list( jsobj.get_array( "qualities" ), req.qualities );
        if( is_abstract && !req.qualities.empty() ) {
            debugmsg( "Abstract recipe %s has qualities, which cannot be inherited.  "
                      "This is probably an error.", id.str() );
        }
    }
    if( ext.tools.empty() || jsobj.has_member( "tools" ) ) {
        load_obj_list( jsobj.get_array( "tools" ), req.tools );
        if( is_abstract && !req.tools.empty() ) {
            debugmsg( "Abstract recipe %s has tools, which cannot be inherited.  "
                      "This is probably an error.", id.str() );
        }
    }

    if( !id.is_null() ) {
        req.id_ = id;
    } else if( jsobj.has_string( "id" ) ) {
        req.id_ = requirement_id( jsobj.get_string( "id" ) );
    } else {
        jsobj.throw_error( "id was not specified for requirement" );
    }

    // Only read display name from standalone requirement definitions,
    // not from recipes/constructions that also pass through load_requirement.
    if( id.is_null() && jsobj.has_member( "name" ) ) {
        jsobj.read( "name", req.name_ );
    }

    if( source.empty() ) {
        save_requirement( req, requirement_id::NULL_ID(), &ext );
    } else {
        register_requirement_layer( { std::move( req ), std::move( ext ), std::string( source ), false } );
    }
}

void requirement_data::save_requirement( const requirement_data &req, const requirement_id &id,
        const requirement_data *extend )
{
    requirement_data dup = req;
    if( !id.is_null() ) {
        dup.id_ = id;
    }

    auto &reqs = requirement_catalog().requirements_all;
    requirement_data &target = reqs.try_emplace( dup.id_, dup ).first->second;
    merge_requirement( target, dup, extend );
}

void requirement_data::merge_requirement( requirement_data &target,
        const requirement_data &definition, const requirement_data *alternatives )
{
    const auto merge = []( auto &current, const auto &replacement, const auto *additions ) {
        if( !replacement.empty() ) {
            current = replacement;
        }
        if( additions ) {
            for( std::size_t i = 0; i < std::min( current.size(), additions->size() ); ++i ) {
                current[i].insert( current[i].end(), ( *additions )[i].begin(), ( *additions )[i].end() );
            }
        }
    };
    merge( target.components, definition.components, alternatives ? &alternatives->components : nullptr );
    merge( target.tools, definition.tools, alternatives ? &alternatives->tools : nullptr );
    merge( target.qualities, definition.qualities, alternatives ? &alternatives->qualities : nullptr );
}

void requirement_data::register_requirement_layer( requirement_source_layer layer )
{
    auto &catalog = requirement_catalog();
    const requirement_id id = layer.definition.id_;
    auto &requirement = catalog.requirement_layers[id];
    if( requirement.layers.empty() ) {
        const auto original = catalog.requirements_all.find( id );
        if( original != catalog.requirements_all.end() ) {
            requirement.base = original->second;
        }
    }

    requirement.layers.push_back( std::move( layer ) );
    catalog.requirements_all[id] = *resolve_requirement_layers( id, {} );
}

std::optional<requirement_data> requirement_data::resolve_requirement_layers( const requirement_id &id,
        const std::vector<requirement_source_layer> &pending )
{
    const auto &catalog = requirement_catalog();
    std::optional<requirement_data> result;
    std::vector<const requirement_source_layer *> ordered;
    const auto authored = catalog.requirement_layers.find( id );
    if( authored != catalog.requirement_layers.end() ) {
        result = authored->second.base;
        ordered.reserve( authored->second.layers.size() + pending.size() );
        for( const requirement_source_layer &layer : authored->second.layers ) {
            ordered.push_back( &layer );
        }
    } else {
        const auto existing = catalog.requirements_all.find( id );
        if( existing != catalog.requirements_all.end() ) {
            result = existing->second;
        }
    }
    for( const requirement_source_layer &layer : pending ) {
        ordered.push_back( &layer );
    }
    // Lua is prepared after JSON. Replay contributions by pack so a legacy
    // Mod loaded later still extends or overrides earlier Lua definitions.
    std::stable_sort( ordered.begin(), ordered.end(), []( const requirement_source_layer * lhs,
    const requirement_source_layer * rhs ) {
        return requirement_source_order( lhs->source ) < requirement_source_order( rhs->source );
    } );
    for( const requirement_source_layer *layer : ordered ) {
        if( !result || layer->replace ) {
            result = layer->definition;
        }
        merge_requirement( *result, layer->definition,
                           layer->alternatives ? &*layer->alternatives : nullptr );
    }
    return result;
}

void requirement_data::pop_requirement_layer( const requirement_id &id )
{
    auto &layers = requirement_catalog().requirement_layers;
    auto found = layers.find( id );
    cata_assert( found != layers.end() && !found->second.layers.empty() );
    found->second.layers.pop_back();
    if( found->second.layers.empty() ) {
        layers.erase( found );
    }
}

const std::map<requirement_id, requirement_data> &requirement_data::all()
{
    return requirement_catalog().requirements_all;
}

template <typename T>
static void inline_requirements( std::vector<std::vector<T>> &list,
                                 const std::function<const std::vector<std::vector<T>> & ( const requirement_data & )> &getter )
{
    // add a single component to the vector. If component already exists, chooses min count
    const auto add_component = []( const T & comp, std::vector<T> &accum ) {
        auto iter = std::find_if( accum.begin(), accum.end(), [&]( const T & req ) {
            return !req.requirement && req.type == comp.type;
        } );
        if( iter == accum.end() ) {
            accum.push_back( comp ); // component doesn't exist yet, adding it
        } else {
            // this is the list of alternatives (a OR b OR c), so if there are two identical components
            // with the different counts as an alternatives, the one with the lowest count is selected
            iter->count = std::min( comp.count, iter->count );
        }
    };

    // if `comp` is a component, adds it to the `accum`
    // if it's a requirement, recursively expands it into simple components and adds them to the vector
    const auto inline_one = [&]( const T & comp, std::vector<T> &accum ) {
        std::set<requirement_id> already_nested;
        std::list<requirement_id> stack;

        std::function<void( const T &comp )> rec;
        rec = [&]( const T & comp ) {
            // add simple component to the vector
            if( !comp.requirement ) {
                add_component( comp, accum );
                return;
            }
            // otherwise expand component as requirement
            const requirement_id r( comp.type.str() );
            if( !r.is_valid() ) {
                debugmsg( "Tried to inline unknown requirement %s", r.c_str() );
                return;
            }
            // stack just holds the current path of inlining for debug purposes
            stack.push_back( r );
            if( already_nested.count( r ) ) {
                // print debug msg and skip just this one requirement
                debugmsg( "Tried to inline requirement %s which forms a cycle: %s",
                r.c_str(),  debug_menu::iterable_to_string( stack, " -> ", []( const requirement_id & r ) {
                    return r.str();
                } ) );
                stack.pop_back();
                return;
            }
            already_nested.insert( r );

            const requirement_data &req = r.obj();
            if( comp.count == 1 ) {
                const std::vector<std::vector<T>> &to_inline = getter( req );
                if( !to_inline.empty() ) {
                    for( const T &nested_comp : to_inline.front() ) {
                        rec( nested_comp );
                    }
                }
            } else {
                const requirement_data multiplied = req * comp.count;
                const std::vector<std::vector<T>> &to_inline = getter( multiplied );
                if( !to_inline.empty() ) {
                    for( const T &nested_comp : to_inline.front() ) {
                        rec( nested_comp );
                    }
                }
            }
            already_nested.erase( r );
            stack.pop_back();
        };

        rec( comp );
    };

    for( std::vector<T> &vec : list ) {
        if( std::none_of( vec.begin(), vec.end(), []( const T & c ) {
        return c.requirement;
    } ) ) {
            continue;
        }
        const std::vector<T> vec_copy = vec;
        vec.clear();
        for( const T &comp : vec_copy ) {
            inline_one( comp, vec );
        }
    }
}

void requirement_data::finalize()
{
    for( auto &r : const_cast<std::map<requirement_id, requirement_data> &>( all() ) ) {
        inline_requirements<tool_comp>( r.second.tools, []( const requirement_data & d ) -> const auto & {
            return d.get_tools();
        } );
        inline_requirements<item_comp>( r.second.components,
        []( const requirement_data & d ) -> const auto & {
            return d.get_components();
        } );
        requirement_data::alter_tool_comp_vector &vec = r.second.tools;
        for( auto &list : vec ) {
            if( list.empty() ) {
                debugmsg( "Requirements data %s tools vector contains impossible requirements.  Recipes using this requirement set will be impossible to make.",
                          r.first.c_str() );
            }
            std::vector<tool_comp> new_list;
            for( tool_comp &comp : list ) {
                const auto replacements = item_controller->subtype_replacement( comp.type );
                for( const auto &replaced_type : replacements ) {
                    new_list.emplace_back( replaced_type, comp.count );
                }
            }

            list = new_list;
        }
    }
}

void requirement_data::reset()
{
    if( auto *catalog = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::requirement_catalog_state>() ) {
        catalog->requirements_all.clear();
        catalog->requirement_layers.clear();
        catalog->requirement_mod_indices.clear();
        catalog->requirement_companion_indices.clear();
    }
}
