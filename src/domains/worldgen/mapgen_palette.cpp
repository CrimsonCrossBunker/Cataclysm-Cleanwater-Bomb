#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"

namespace
{
std::map<palette_id, mapgen_palette> palettes;
} // namespace

namespace ccb::internal::mapgen_split
{
std::vector<palette_id> get_all_palette_ids()
{
    std::vector<palette_id> all_palettes;
    all_palettes.reserve( palettes.size() );
    for( const auto &pair : palettes ) {
        all_palettes.push_back( pair.first );
    }
    return all_palettes;
}
} // namespace ccb::internal::mapgen_split

template<>
const mapgen_palette &string_id<mapgen_palette>::obj() const
{
    auto it = palettes.find( *this );
    if( it == palettes.end() ) {
        static const mapgen_palette null_palette;
        return null_palette;
    }
    return it->second;
}

template<>
bool string_id<mapgen_palette>::is_valid() const
{
    return palettes.find( *this ) != palettes.end();
}

void mapgen_palette::check() const
{
    std::string context = "palette " + id.str();
    jmapgen_int fake_coord( -1 );
    mapgen_parameters no_parameters;
    for( const std::pair<const std::string, mapgen_parameter> &param : parameters.map ) {
        std::string this_context = string_format( "parameter %s in %s", param.first, context );
        param.second.check( no_parameters, this_context );
    }
    for( const std::pair<const map_key, std::vector<shared_ptr_fast<const jmapgen_piece>>> &p :
         format_placings ) {
        for( const shared_ptr_fast<const jmapgen_piece> &j : p.second ) {
            j->check( context, parameters, fake_coord, fake_coord, fake_coord );
        }
    }
}

mapgen_palette mapgen_palette::load_temp( const JsonObject &jo, std::string_view src,
        const std::string &context )
{
    return load_internal( jo, src, context, false, true );
}

void mapgen_palette::load( const JsonObject &jo, std::string_view src )
{
    mapgen_palette ret = load_internal( jo, src, "", true, false );
    if( ret.id.is_empty() ) {
        jo.throw_error( "Named palette needs an id" );
    }

    palettes[ ret.id ] = ret;
}

const mapgen_palette &mapgen_palette::get( const palette_id &id )
{
    const auto iter = palettes.find( id );
    if( iter != palettes.end() ) {
        return iter->second;
    }

    debugmsg( "Requested palette with unknown id %s", id.c_str() );
    static const mapgen_palette dummy;
    return dummy;
}

void mapgen_palette::check_definitions()
{
    for( const auto &p : palettes ) {
        p.second.check();
    }
}

void mapgen_palette::reset()
{
    palettes.clear();
}

void mapgen_palette::add( const mapgen_value<std::string> &rh, const add_palette_context &context )
{
    std::vector<std::string> possible_values =
        rh.all_possible_results( *context.current_parameters );
    if( possible_values.empty() ) {
        if( const std::string *param_name = rh.get_name_if_parameter() ) {
            debugmsg( "Parameter %s used for palette id in %s but has no possible values",
                      *param_name, context.context );
        } else {
            debugmsg( "Mapgen value for used for palette id in %s has no possible values",
                      context.context );
        }
    } else if( possible_values.size() == 1 ) {
        add( palette_id( possible_values.front() ), context );
    } else {
        std::string param_name;
        if( const std::string *name = rh.get_name_if_parameter() ) {
            param_name = *name;
        } else {
            const auto param_it =
                context.top_level_parameters->add_unique_parameter(
                    "palette_choice_", rh, cata_variant_type::palette_id,
                    mapgen_parameter_scope::overmap_special );
            param_name = param_it->first;
        }
        add_palette_context context_with_extra_constraint( context );
        for( const std::string &value : possible_values ) {
            palette_id val_id( value );
            context_with_extra_constraint.constraints.emplace_back( param_name, val_id );
            add( val_id, context_with_extra_constraint );
            context_with_extra_constraint.constraints.pop_back();
        }
    }
}

void mapgen_palette::add( const palette_id &rh, const add_palette_context &context )
{
    add( get( rh ), context );
}

void mapgen_palette::add( const mapgen_palette &rh, const add_palette_context &context )
{
    std::string actual_context = id.is_empty() ? context.context : "palette " + id.str();

    if( !rh.id.is_empty() ) {
        const std::vector<palette_id> &ancestors = context.ancestors;
        auto loop_start = std::find( ancestors.begin(), ancestors.end(), rh.id );
        if( loop_start != ancestors.end() ) {
            std::string loop_ids = enumerate_as_string( loop_start, ancestors.end(),
            []( const palette_id & i ) {
                return i.str();
            }, enumeration_conjunction::arrow );
            debugmsg( "loop in palette references: %s", loop_ids );
            return;
        }
    }
    add_palette_context new_context = context;
    new_context.ancestors.push_back( rh.id );
    new_context.current_parameters = &rh.parameters;

    for( const mapgen_value<std::string> &recursive_palette : rh.palettes_used ) {
        add( recursive_palette, new_context );
    }
    if( format_placings.empty() && !rh.format_placings.empty() ) {
        format_placings.reserve( rh.format_placings.size() );
    }
    const std::vector<mapgen_constraint<palette_id>> &constraints = context.constraints;
    for( const auto &placing : rh.format_placings ) {
        std::vector<shared_ptr_fast<const jmapgen_piece>> &these_placings =
                    format_placings[placing.first];
        if( constraints.empty() ) {
            these_placings.insert( these_placings.end(),
                                   placing.second.begin(), placing.second.end() );
        } else {
            these_placings.reserve( these_placings.size() + placing.second.size() );
            for( const shared_ptr_fast<const jmapgen_piece> &piece : placing.second ) {
                these_placings.push_back(
                    make_shared_fast<ccb::internal::mapgen_split::jmapgen_constrained<palette_id>>(
                        piece, constraints ) );
            }
        }
    }
    if( keys_with_terrain.empty() && !rh.keys_with_terrain.empty() ) {
        keys_with_terrain.reserve( rh.keys_with_terrain.size() );
    }
    for( const map_key &placing : rh.keys_with_terrain ) {
        keys_with_terrain.insert( placing );
    }
    parameters.check_and_merge( rh.parameters, actual_context );
}

mapgen_palette mapgen_palette::load_internal( const JsonObject &jo, std::string_view src,
        const std::string &context, bool require_id, bool allow_recur )
{
    mapgen_palette new_pal;
    bool extending = !is_core_data_source( src ) && jo.has_bool( "extending" ) &&
                     jo.get_bool( "extending" );
    require_id |= extending;
    mapgen_palette::placing_map &format_placings = new_pal.format_placings;
    auto &keys_with_terrain = new_pal.keys_with_terrain;
    if( require_id ) {
        new_pal.id = palette_id( jo.get_string( "id" ) );
        const auto iter = palettes.find( new_pal.id );
        extending &= iter != palettes.end();
    }

    jo.read( "parameters", new_pal.parameters.map );

    if( jo.has_array( "palettes" ) ) {
        jo.read( "palettes", new_pal.palettes_used );
        if( allow_recur ) {
            add_palette_context add_context{ context, &new_pal.parameters };
            for( auto &p : new_pal.palettes_used ) {
                new_pal.add( p, add_context );
            }
            new_pal.palettes_used.clear();
        }
    }

    if( extending ) {
        add_palette_context add_context{ context, &new_pal.parameters };
        new_pal.add( new_pal.id, add_context );
    }

    if( jo.has_member( "terrain" ) ) {
        for( const JsonMember member : jo.get_object( "terrain" ) ) {
            keys_with_terrain.insert( map_key( member ) );
        }
    }

    std::string c = "palette " + new_pal.id.str();
    using namespace ccb::internal::mapgen_split;
    const bool has_mapping = jo.has_object( "mapping" );
    using palette_loader_fn = void ( * )( mapgen_palette &, const JsonObject &,
                                          const std::string &, const std::string & );
    static constexpr std::array<std::pair<const char *, palette_loader_fn>, 25> section_loaders = { {
            { "terrain", &load_terrain_palette },
            { "furniture", &load_terrain_palette },
            { "fields", &load_prop_palette },
            { "npcs", &load_spawn_palette },
            { "signs", &load_prop_palette },
            { "vendingmachines", &load_item_palette },
            { "toilets", &load_item_palette },
            { "gaspumps", &load_item_palette },
            { "items", &load_item_palette },
            { "monsters", &load_spawn_palette },
            { "vehicles", &load_spawn_palette },
            { "item", &load_item_palette },
            { "remove_vehicles", &load_spawn_palette },
            { "remove_all", &load_spawn_palette },
            { "traps", &load_terrain_palette },
            { "monster", &load_spawn_palette },
            { "rubble", &load_terrain_palette },
            { "computers", &load_prop_palette },
            { "sealed_item", &load_item_palette },
            { "nested", &load_nested_palette },
            { "liquids", &load_item_palette },
            { "corpses", &load_item_palette },
            { "graffiti", &load_prop_palette },
            { "zones", &load_prop_palette },
            { "ter_furn_transforms", &load_terrain_palette },
        }
    };
    std::uint32_t mapping_mask = 0;
    if( has_mapping ) {
        for( const JsonMember member : jo.get_object( "mapping" ) ) {
            JsonObject sub = member.get_object();
            sub.allow_omitted_members();
            for( const JsonMember sub_member : sub ) {
                const std::string_view name = sub_member.name();
                for( std::size_t idx = 0; idx < section_loaders.size(); ++idx ) {
                    if( name == section_loaders[idx].first ) {
                        mapping_mask |= ( 1U << static_cast<unsigned>( idx ) );
                        break;
                    }
                }
            }
        }
    }
    for( std::size_t idx = 0; idx < section_loaders.size(); ++idx ) {
        const auto &[section_name, loader] = section_loaders[idx];
        if( ( ( mapping_mask & ( 1U << static_cast<unsigned>( idx ) ) ) != 0U ) ||
            jo.has_object( section_name ) ) {
            loader( new_pal, jo, section_name, c );
        }
    }

    for( mapgen_palette::placing_map::value_type &p : format_placings ) {
        p.second.erase(
            std::remove_if(
                p.second.begin(), p.second.end(),
        []( const shared_ptr_fast<const jmapgen_piece> &placing ) {
            return placing->is_nop();
        } ), p.second.end() );
    }
    return new_pal;
}

mapgen_palette::add_palette_context::add_palette_context(
    const std::string &ctx, mapgen_parameters *params )
    : context( ctx )
    , top_level_parameters( params )
    , current_parameters( params )
{}
