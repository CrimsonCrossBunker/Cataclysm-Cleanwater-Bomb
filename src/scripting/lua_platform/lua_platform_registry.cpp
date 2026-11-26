#include "lua_platform_registry.h"

#include <translation.h>
#include <translation_cache.h>
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "bionics.h"
#include "bodypart.h"
#include "enum_conversions.h"
#include "flag.h"
#include "item_factory.h"
#include "itype.h"
#include "lua_platform_bindings_values.h"
#include "mapdata.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "mutation.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "skill.h"
#include "type_id.h"
#include "units.h"

#include "scripting/lua_platform/registry/registry_internal.h"

namespace cata::lua_platform
{
using namespace registry_detail;

namespace
{
struct registry_metadata {
    std::string id;
    std::string name;
};

template<typename Range, typename Id, typename Name>
std::vector<registry_metadata> make_index( const Range &range, Id id, Name name )
{
    std::vector<registry_metadata> result;
    result.reserve( range.size() );
    for( const auto &entry : range ) {
        result.push_back( { id( entry ), name( entry ) } );
    }
    return result;
}

sol::table string_array( sol::state_view lua, const std::vector<std::string> &values )
{
    sol::table result = lua.create_table();
    for( std::size_t index = 0; index < values.size(); ++index ) {
        result[index + 1] = values[index];
    }
    return result;
}

class script_registry_catalog
{
    public:
        const std::vector<registry_metadata> &index( const std::string &kind,
                const bool native_order = false ) {
            refresh_language();
            const std::string cache_key = native_order ? kind + ":native" : kind;
            const auto existing = indexes_.find( cache_key );
            if( existing != indexes_.end() ) {
                return existing->second;
            }

            std::vector<registry_metadata> built;
            if( kind == "item" ) {
                if( item_controller ) {
                    const std::vector<const itype *> &items = item_controller->all();
                    built = make_index(
                                items,
                    []( const itype * entry ) {
                        return entry->id.str();
                    },
                    []( const itype * entry ) {
                        return entry->nname( 1 );
                    } );
                }
            } else if( kind == "monster" ) {
                const std::vector<mtype> &monsters =
                    MonsterGenerator::generator().get_all_mtypes();
                built = make_index(
                            monsters,
                []( const mtype & entry ) {
                    return entry.id.str();
                },
                []( const mtype & entry ) {
                    return entry.nname();
                } );
            } else if( kind == "terrain" ) {
                built.reserve( ter_t::count() );
                for( std::size_t index = 0; index < ter_t::count(); ++index ) {
                    const ter_id definition_id( static_cast<int>( index ) );
                    const ter_t &entry = definition_id.obj();
                    built.push_back( { entry.id.str(), entry.name() } );
                }
            } else if( kind == "furniture" ) {
                built.reserve( furn_t::count() );
                for( std::size_t index = 0; index < furn_t::count(); ++index ) {
                    const furn_id definition_id( static_cast<int>( index ) );
                    const furn_t &entry = definition_id.obj();
                    built.push_back( { entry.id.str(), entry.name() } );
                }
            } else if( kind == "recipe" ) {
                built = make_index(
                            recipe_dict,
                []( const auto & entry ) {
                    return entry.second.ident().str();
                },
                []( const auto & entry ) {
                    return entry.second.result_name();
                } );
            } else if( kind == "mutation" ) {
                built = make_index(
                            mutation_branch::get_all(),
                []( const mutation_branch & entry ) {
                    return entry.id.str();
                },
                []( const mutation_branch & entry ) {
                    return entry.name();
                } );
            } else if( kind == "bionic" ) {
                built = make_index(
                            bionic_data::get_all(),
                []( const bionic_data & entry ) {
                    return entry.id.str();
                },
                []( const bionic_data & entry ) {
                    return entry.name.translated();
                } );
            } else if( kind == "body_part" ) {
                built = make_index(
                            body_part_type::get_all(),
                []( const body_part_type & entry ) {
                    return entry.id.str();
                },
                []( const body_part_type & entry ) {
                    return entry.name.translated();
                } );
            } else if( kind == "json_flag" ) {
                built = make_index(
                            json_flag::get_all(),
                []( const json_flag & entry ) {
                    return entry.id.str();
                },
                []( const json_flag & entry ) {
                    return entry.name();
                } );
            } else if( kind == "skill" ) {
                built = make_index(
                            Skill::skills,
                []( const Skill & entry ) {
                    return entry.ident().str();
                },
                []( const Skill & entry ) {
                    return entry.name();
                } );
            }
            if( !native_order ) {
                std::sort( built.begin(), built.end(),
                []( const registry_metadata & lhs, const registry_metadata & rhs ) {
                    return lhs.id < rhs.id;
                } );
            }
            return indexes_.emplace( cache_key, std::move( built ) ).first->second;
        }

        int revision() {
            refresh_language();
            return revision_;
        }

    private:
        void refresh_language() {
            const int language_revision = ::detail::get_current_language_version();
            if( language_revision_ == language_revision ) {
                return;
            }
            language_revision_ = language_revision;
            indexes_.clear();
            ++revision_;
        }

        int language_revision_ = -1;
        int revision_ = 0;
        std::unordered_map<std::string, std::vector<registry_metadata>> indexes_;
};

struct list_options {
    bool native_order = false;
    int offset = 0;
    int limit = default_page_limit;
    std::string query;
    bool details = false;
};

list_options read_list_options( const sol::optional<sol::table> &options )
{
    list_options result;
    if( options ) {
        result.offset = options->get_or( "offset", 0 );
        result.limit = options->get_or( "limit", default_page_limit );
        result.query = options->get_or( "query", std::string() );
        result.details = options->get_or( "details", false );
        const sol::object order = ( *options )["order"];
        if( order.valid() && order.get_type() != sol::type::nil ) {
            if( order.get_type() != sol::type::string ) {
                throw std::invalid_argument( "registry.list order must be id or native" );
            }
            const std::string name = order.as<std::string>();
            if( name != "id" && name != "native" ) {
                throw std::invalid_argument( "registry.list order must be id or native" );
            }
            result.native_order = name == "native";
        }
    }
    if( result.offset < 0 || result.offset > maximum_offset ) {
        throw std::invalid_argument( "registry.list offset must be within 0..1000000" );
    }
    if( result.limit < 0 || result.limit > maximum_page_limit ) {
        throw std::invalid_argument( "registry.list limit must be within 0..256" );
    }
    if( result.query.size() > maximum_query_bytes ) {
        throw std::invalid_argument( "registry.list query exceeds 128 bytes" );
    }
    return result;
}

} // namespace

void install_registry_api(
    sol::state &lua, sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_typed_read )
{
    auto catalog = std::make_shared<script_registry_catalog>();
    sol::table registry = lua.create_table();
    registry.set_function( "kinds", [require_read]( sol::this_state lua_state ) {
        require_read();
        return string_array( sol::state_view( lua_state ), registry_kinds() );
    } );
    registry.set_function( "monster_default_faction", [require_read]( const std::string & id ) {
        require_read();
        // Preserve the native factory diagnostic and fallback definition for
        // unknown raw IDs rather than using registry.get's snapshot contract.
        return mtype_id( id )->default_faction.str();
    } );
    registry.set_function(
        "get",
        [require_read]( sol::this_state lua_state, const std::string & kind,
    const std::string & id ) {
        require_read();
        if( !valid_kind( kind ) ) {
            throw std::invalid_argument( "registry.get received an unknown registry kind" );
        }
        if( id.empty() || id.size() > 256 ) {
            throw std::invalid_argument( "registry.get id must contain 1..256 bytes" );
        }
        return definition_snapshot( sol::state_view( lua_state ), kind, id );
    } );
    registry.set_function(
        "list",
        [catalog, require_read]( sol::this_state lua_state, const std::string & kind,
    const sol::optional<sol::table> &raw_options ) {
        require_read();
        if( !valid_kind( kind ) ) {
            throw std::invalid_argument( "registry.list received an unknown registry kind" );
        }
        const list_options options = read_list_options( raw_options );
        sol::state_view state( lua_state );
        const std::vector<registry_metadata> &index = catalog->index( kind, options.native_order );
        std::vector<const registry_metadata *> matches;
        matches.reserve( index.size() );
        for( const registry_metadata &entry : index ) {
            if( contains_query( entry.id, entry.name, options.query ) ) {
                matches.push_back( &entry );
            }
        }

        const std::size_t first = std::min<std::size_t>(
                                      static_cast<std::size_t>( options.offset ), matches.size() );
        const std::size_t last = std::min<std::size_t>(
                                     first + static_cast<std::size_t>( options.limit ), matches.size() );
        sol::table entries = state.create_table();
        for( std::size_t index = first; index < last; ++index ) {
            const registry_metadata &metadata = *matches[index];
            if( options.details ) {
                entries[index - first + 1] =
                    definition_snapshot( state, kind, metadata.id );
            } else {
                sol::table entry = state.create_table();
                entry["id"] = metadata.id;
                entry["name"] = metadata.name;
                entries[index - first + 1] = std::move( entry );
            }
        }

        sol::table result = state.create_table();
        result["kind"] = kind;
        result["revision"] = catalog->revision();
        result["offset"] = options.offset;
        result["limit"] = options.limit;
        result["total"] = matches.size();
        result["returned"] = last - first;
        result["has_more"] = last < matches.size();
        result["entries"] = std::move( entries );
        return result;
    } );
    registry.set_function( "revision", [catalog, require_read]() {
        require_read();
        return catalog->revision();
    } );

    sol::table definitions = lua.create_table();
    definitions.set_function(
        "kinds",
    [require_typed_read]( sol::this_state lua_state ) {
        require_typed_read();
        return string_array(
                   sol::state_view( lua_state ), supported_game_id_kinds() );
    } );
    definitions.set_function(
        "describe",
        [catalog, require_typed_read](
    sol::this_state lua_state, const std::string & kind ) {
        require_typed_read();
        if( !is_supported_game_id_kind( kind ) ) {
            throw std::invalid_argument(
                "services.registry.definitions.describe received an unknown id kind" );
        }
        sol::state_view state( lua_state );
        sol::table result = state.create_table();
        const bool enumerable = valid_kind( kind );
        result["kind"] = kind;
        result["typed"] = true;
        result["enumerable"] = enumerable;
        result["detail_level"] = enumerable ? "snapshot" : "identity";
        result["fields"] = string_array( state, snapshot_fields( kind ) );
        result["revision"] = catalog->revision();
        if( enumerable ) {
            result["count"] = catalog->index( kind ).size();
        }
        return result;
    } );
    definitions.set_function(
        "exists",
    [require_typed_read]( const script_game_id & id ) {
        require_typed_read();
        return id.is_valid();
    } );
    definitions.set_function(
        "get",
        [require_typed_read](
    sol::this_state lua_state, const script_game_id & id ) {
        require_typed_read();
        return typed_definition_snapshot(
                   sol::state_view( lua_state ), id );
    } );
    definitions.set_function(
        "list",
        [catalog, require_typed_read](
            sol::this_state lua_state, const std::string & kind,
    const sol::optional<sol::table> &raw_options ) {
        require_typed_read();
        if( !is_supported_game_id_kind( kind ) ) {
            throw std::invalid_argument(
                "services.registry.definitions.list received an unknown id kind" );
        }
        if( !valid_kind( kind ) ) {
            throw std::invalid_argument(
                "services.registry.definitions.list cannot enumerate this id kind" );
        }
        const list_options options = read_list_options( raw_options );
        sol::state_view state( lua_state );
        const std::vector<registry_metadata> &index = catalog->index( kind, options.native_order );
        std::vector<const registry_metadata *> matches;
        matches.reserve( index.size() );
        for( const registry_metadata &entry : index ) {
            if( contains_query( entry.id, entry.name, options.query ) ) {
                matches.push_back( &entry );
            }
        }

        const std::size_t first = std::min<std::size_t>(
                                      static_cast<std::size_t>( options.offset ), matches.size() );
        const std::size_t last = std::min<std::size_t>(
                                     first + static_cast<std::size_t>( options.limit ), matches.size() );
        sol::table entries = state.create_table();
        for( std::size_t index = first; index < last; ++index ) {
            const registry_metadata &metadata = *matches[index];
            const script_game_id typed_id( kind, metadata.id );
            if( options.details ) {
                entries[index - first + 1] =
                    typed_definition_snapshot( state, typed_id );
            } else {
                sol::table entry = state.create_table();
                entry["id"] = typed_id;
                entry["value"] = metadata.id;
                entry["name"] = metadata.name;
                entries[index - first + 1] = std::move( entry );
            }
        }

        sol::table result = state.create_table();
        result["kind"] = kind;
        result["revision"] = catalog->revision();
        result["offset"] = options.offset;
        result["limit"] = options.limit;
        result["total"] = matches.size();
        result["returned"] = last - first;
        result["has_more"] = last < matches.size();
        result["entries"] = std::move( entries );
        return result;
    } );
    definitions.set_function( "revision", [catalog, require_typed_read]() {
        require_typed_read();
        return catalog->revision();
    } );
    registry["definitions"] = std::move( definitions );
    services["registry"] = std::move( registry );
}

} // namespace cata::lua_platform
