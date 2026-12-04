#include "scripting/lua_platform/runtime/definition_data_world.h"
#include "lua_platform_runtime.h"
#include "lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#ifdef __clang__
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wold-style-cast"
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
extern "C" {
#include <lua.h>
}
#ifdef __clang__
    #pragma clang diagnostic pop
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "game.h" // STEP3-LEGACY-WRAPPER (LF-ONLY)
#include "lua_platform_handle.h"
#include "lua_platform_state.h"
#include "mapdata.h"
#include "mod_tileset.h"
#include "type_id.h"

namespace cata::lua_platform
{

namespace runtime_detail
{

const void *lua_object_metatable_key( const sol::object &value )
{
    lua_State *L = value.lua_state();
    if( L == nullptr || !value.valid() ) {
        return nullptr;
    }
    value.push( L );
    const void *mt = nullptr;
    if( lua_getmetatable( L, -1 ) != 0 ) {
        mt = lua_topointer( L, -1 );
        lua_pop( L, 1 );
    }
    lua_pop( L, 1 );
    return mt;
}

std::size_t require_dense_array( const sol::table &values,
                                 const std::string_view description,
                                 const std::size_t minimum,
                                 const std::size_t maximum )
{
    const std::size_t count = values.size();
    if( count < minimum || count > maximum ) {
        throw std::invalid_argument( std::string( description ) +
                                     " has an invalid number of entries" );
    }
    std::size_t observed = 0;
    for( const auto &entry : values ) {
        const sol::object key = entry.first;
        if( !key.is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " must be a dense array" );
        }
        const lua_Integer index = key.as<lua_Integer>();
        if( index < 1 || static_cast<std::uint64_t>( index ) > count ) {
            throw std::invalid_argument( std::string( description ) +
                                         " must be a dense array" );
        }
        ++observed;
    }
    if( observed != count ) {
        throw std::invalid_argument( std::string( description ) +
                                     " must be a dense array" );
    }
    return count;
}

void add_or_replace_weighted_entry(
    std::vector<std::pair<std::string, std::int64_t>> &entries,
    const std::string &id,
    const std::int64_t weight )
{
    const auto existing = std::find_if( entries.begin(), entries.end(), [&id]( const auto & entry ) {
        return entry.first == id;
    } );
    if( existing != entries.end() ) {
        existing->second = weight;
    } else {
        entries.emplace_back( id, weight );
    }
}

void parse_weighted_table_entries(
    const sol::table &table,
    const std::string &label,
    std::vector<std::pair<std::string, std::int64_t>> &out_entries )
{
    const std::size_t count = require_dense_array( table, label.c_str(), 0, 1024 );
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object elem = table.raw_get<sol::object>( i );
        std::string id;
        std::int64_t weight = 1;
        if( elem.is<std::string>() ) {
            id = elem.as<std::string>();
        } else if( elem.is<sol::table>() ) {
            const sol::table item = elem.as<sol::table>();
            if( require_dense_array( item, ( label + " entry" ).c_str(), 2, 2 ) != 2 ) {
                throw std::runtime_error( label + " entries must contain exactly an id and weight" );
            }
            const sol::object id_value = item.raw_get<sol::object>( 1 );
            const sol::object weight_value = item.raw_get<sol::object>( 2 );
            if( !id_value.is<std::string>() || !weight_value.is<lua_Integer>() ) {
                throw std::runtime_error( label + " entries must contain a string id and integer weight" );
            }
            id = id_value.as<std::string>();
            weight = weight_value.as<std::int64_t>();
        } else {
            throw std::runtime_error( label + " entries must be strings or { id, weight } arrays" );
        }
        if( id.empty() || weight <= 0 ) {
            throw std::runtime_error( label + " entries need a non-empty id and positive weight" );
        }
        add_or_replace_weighted_entry( out_entries, id, weight );
    }
}

tile_bash_definition_data read_tile_bash( const sol::table &options )
{
    tile_bash_definition_data definition;
    const auto minimum = options.get_or<std::int64_t>( "minimum_strength", -1 );
    const auto maximum = options.get_or<std::int64_t>( "maximum_strength", -1 );
    if( minimum < -1 || maximum < minimum || maximum > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "tile bash strength must be an ordered native integer range" );
    }
    definition.minimum_strength = static_cast<int>( minimum );
    definition.maximum_strength = static_cast<int>( maximum );
    const detail::authored_text default_sound{ "smash!", detail::localized_text{ "smash!", {}, {} } };
    const detail::authored_text default_failure{ "thump!", detail::localized_text{ "thump!", {}, {} } };
    definition.sound = detail::read_singular_text_or( options["sound"], default_sound, "bash sound" );
    definition.failure_sound = detail::read_singular_text_or(
                                   options["failure_sound"], default_failure, "bash failure sound" );
    definition.drops = options.get_or( "drops", std::string( "EMPTY_GROUP" ) );
    definition.result = options.get_or( "result", std::string() );
    definition.result_from_above = options.get_or( "result_from_above", definition.result );
    return definition;
}

map_shoot_info read_tile_shoot( const sol::table &options )
{
    const auto read_damage = [&options]( const char *key ) {
        const sol::table range = options.get<sol::table>( key );
        require_dense_array( range, key, 2, 2 );
        const auto minimum = range.raw_get<std::int64_t>( 1 );
        const auto maximum = range.raw_get<std::int64_t>( 2 );
        if( minimum < 0 || maximum < minimum || maximum > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( std::string( key ) + " must be an ordered native damage range" );
        }
        return std::pair( static_cast<int>( minimum ), static_cast<int>( maximum ) );
    };
    const auto chance = options.get_or<std::int64_t>( "chance_to_hit", 100 );
    if( chance < 0 || chance > 100 ) {
        throw std::runtime_error( "tile projectile hit chance must be a percentage" );
    }
    map_shoot_info shoot;
    shoot.chance_to_hit = static_cast<int>( chance );
    std::tie( shoot.reduce_dmg_min, shoot.reduce_dmg_max ) = read_damage( "reduce_damage" );
    std::tie( shoot.reduce_dmg_min_laser, shoot.reduce_dmg_max_laser ) =
        read_damage( "reduce_damage_laser" );
    std::tie( shoot.destroy_dmg_min, shoot.destroy_dmg_max ) = read_damage( "destroy_damage" );
    shoot.no_laser_destroy = options.get_or( "no_laser_destroy", false );
    return shoot;
}

void apply_tile_bash( map_common_bash_info &native, const tile_bash_definition_data &source )
{
    native.str_min = source.minimum_strength;
    native.str_max = source.maximum_strength;
    native.sound = source.sound.native();
    native.sound_fail = source.failure_sound.native();
    native.drop_group = item_group_id( source.drops );
    native.damage_profile = bash_damage_profile_id( "default" );
    native.hit_field = { field_type_str_id::NULL_ID(), 0 };
    native.destroyed_field = { field_type_str_id::NULL_ID(), 0 };
}

std::string operation_name( definition_operation operation )
{
    switch( operation ) {
        case definition_operation::add:
            return "add";
        case definition_operation::replace:
            return "replace";
        case definition_operation::edit:
            return "edit";
        case definition_operation::extend:
            return "extend";
        case definition_operation::upsert:
            return "upsert";
    }
    return "unknown";
}

void validate_monster_group_entry( const std::string &id,
                                   std::int64_t weight, std::int64_t cost,
                                   std::int64_t pack_minimum, std::int64_t pack_maximum )
{
    if( id.empty() ) {
        throw std::runtime_error( "monster group entry id cannot be empty" );
    }
    const int native_int_max = std::numeric_limits<int>::max();
    if( weight < 0 || weight > native_int_max || cost < 0 || cost > native_int_max ||
        pack_minimum < 0 || pack_maximum < 0 ||
        pack_minimum > native_int_max || pack_maximum > native_int_max ||
        pack_minimum > pack_maximum ) {
        throw std::runtime_error(
            "monster group entries require non-negative weight, cost, and ordered pack bounds" );
    }
}

std::optional<vfx_easing> platform_vfx_easing( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "linear" ) {
        return vfx_easing::linear;
    }
    if( value == "ease_in" ) {
        return vfx_easing::ease_in;
    }
    if( value == "ease_out" ) {
        return vfx_easing::ease_out;
    }
    if( value == "smoothstep" ) {
        return vfx_easing::smoothstep;
    }
    return std::nullopt;
}

std::optional<ot_match_type> platform_ot_match_type( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "exact" ) {
        return ot_match_type::exact;
    }
    if( value == "type" ) {
        return ot_match_type::type;
    }
    if( value == "subtype" ) {
        return ot_match_type::subtype;
    }
    if( value == "prefix" ) {
        return ot_match_type::prefix;
    }
    if( value == "contains" ) {
        return ot_match_type::contains;
    }
    return std::nullopt;
}

std::optional<climbing_aid::category> platform_climbing_category( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "special" ) {
        return climbing_aid::category::special;
    }
    if( value == "terrain_or_furniture" ) {
        return climbing_aid::category::ter_furn;
    }
    if( value == "vehicle" ) {
        return climbing_aid::category::veh;
    }
    if( value == "item" ) {
        return climbing_aid::category::item;
    }
    if( value == "character" ) {
        return climbing_aid::category::character;
    }
    if( value == "trait" ) {
        return climbing_aid::category::trait;
    }
    return std::nullopt;
}

std::optional<precip_class> platform_precipitation( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "none" ) {
        return precip_class::none;
    }
    if( value == "very_light" ) {
        return precip_class::very_light;
    }
    if( value == "light" ) {
        return precip_class::light;
    }
    if( value == "heavy" ) {
        return precip_class::heavy;
    }
    return std::nullopt;
}

std::optional<weather_sound_category> platform_weather_sound_category( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    static const std::map<std::string, weather_sound_category> values = {
        { "silent", weather_sound_category::silent },
        { "drizzle", weather_sound_category::drizzle },
        { "rainy", weather_sound_category::rainy },
        { "rainstorm", weather_sound_category::rainstorm },
        { "thunder", weather_sound_category::thunder },
        { "flurries", weather_sound_category::flurries },
        { "snowstorm", weather_sound_category::snowstorm },
        { "snow", weather_sound_category::snow },
        { "portal_storm", weather_sound_category::portal_storm },
        { "clear", weather_sound_category::clear },
        { "sunny", weather_sound_category::sunny },
        { "cloudy", weather_sound_category::cloudy },
    };
    const auto found = values.find( value );
    return found == values.end() ? std::nullopt : std::optional<weather_sound_category>
           ( found->second );
}

std::uint64_t fnv1a( std::string_view value, std::uint64_t state )
{
    for( const unsigned char byte : value ) {
        state ^= byte;
        state *= 1099511628211ULL;
    }
    return state;
}

void hash_part( std::uint64_t &state, std::string_view value )
{
    state = fnv1a( std::to_string( value.size() ), state );
    state = fnv1a( ":", state );
    state = fnv1a( value, state );
    state = fnv1a( ";", state );
}

void hash_part( std::uint64_t &state, const detail::authored_text &text )
{
    hash_part( state, text.raw );
    hash_part( state, text.translated ? "localized" : "literal" );
    if( text.translated ) {
        hash_part( state, text.translated->context ? "context" : "no_context" );
        if( text.translated->context ) {
            hash_part( state, *text.translated->context );
        }
    }
}

bool platform_filesystem_path_is_within(
    const std::filesystem::path &path,
    const std::filesystem::path &directory )
{
    auto path_part = path.begin();
    for( auto directory_part = directory.begin();
         directory_part != directory.end(); ++directory_part, ++path_part ) {
        if( path_part == path.end() || *path_part != *directory_part ) {
            return false;
        }
    }
    return true;
}

} // namespace runtime_detail

using runtime_detail::fnv1a;
using runtime_detail::platform_filesystem_path_is_within;
using runtime_detail::require_dense_array;

runtime::runtime( std::string id, const std::size_t candidate_generation,
                  sol::state &state, std::filesystem::path root ) :
    mod_id( std::move( id ) ),
    generation( candidate_generation ),
    lua( &state ),
    content( mod_id, generation ),
    mod_root( std::move( root ) ),
    random_engine( fnv1a( mod_id ) ^ static_cast<std::uint64_t>( generation ) )
{
}

cata::lua_platform::game_handle_runtime runtime::handle_runtime() const
{
    return cata::lua_platform::game_handle_runtime( game_handle_owner, generation );
}

std::uint64_t detail::runtime_hash( const std::string_view value )
{
    return fnv1a( value );
}

std::size_t detail::checked_dense_array( const sol::table &values,
        const std::string_view description, const std::size_t minimum,
        const std::size_t maximum )
{
    return require_dense_array( values, description, minimum, maximum );
}

bool runtime_has_handler( const runtime &value, const std::string_view handler_id )
{
    return value.handlers.count( std::string( handler_id ) ) != 0;
}

namespace detail
{

std::vector<std::shared_ptr<runtime>> active_runtimes;
std::size_t active_world_generation = 0;

const std::vector<std::shared_ptr<runtime>> &active_runtime_values()
{
    return active_runtimes;
}

std::size_t &runtime_world_generation_storage()
{
    return active_world_generation;
}

std::shared_ptr<runtime> find_active_runtime( const std::string_view id )
{
    const std::size_t separator = id.find( '#' );
    const std::string_view runtime_id =
        separator == std::string_view::npos ? id : id.substr( 0, separator );
    const auto found = std::find_if( active_runtimes.begin(), active_runtimes.end(),
    [runtime_id]( const std::shared_ptr<runtime> &value ) {
        return value && value->mod_id == runtime_id;
    } );
    return found == active_runtimes.end() ? nullptr : *found;
}

} // namespace detail

std::shared_ptr<runtime> make_runtime( const std::string &mod_id,
                                       std::size_t generation,
                                       sol::state &lua,
                                       const std::filesystem::path &mod_root,
                                       ccb::sim::WorldRuntime *const world )
{
    std::shared_ptr<runtime> created = std::make_shared<runtime>( mod_id, generation, lua, mod_root );
    if( world != nullptr ) {
        created->world_runtime = world;
        created->game_handle_owner->set_world_runtime( created->world_runtime );
    }
    return created;
}

cata::lua_platform::game_handle_runtime detail::runtime_handle_identity(
    const std::shared_ptr<runtime> &value )
{
    return value ? value->handle_runtime() :
           cata::lua_platform::game_handle_runtime();
}

bool detail::runtime_has_dialogue_topic(
    const std::string_view topic_id,
    const cata::lua_platform::game_handle_runtime &current_runtime,
    const std::size_t current_world_generation )
{
    if( current_world_generation != active_world_generation ||
        !current_runtime.has_live_owner() ) {
        return false;
    }
    const auto owner = std::find_if(
                           active_runtimes.begin(), active_runtimes.end(),
    [&current_runtime]( const std::shared_ptr<runtime> &candidate ) {
        return candidate && candidate->lua != nullptr &&
               candidate->handle_runtime().is_active_match( current_runtime );
    } );
    if( owner == active_runtimes.end() ) {
        return false;
    }
    const std::string id( topic_id );
    return ( *owner )->declarative_dialogue_topics.count( id ) != 0 ||
           ( *owner )->dialogue_topics.count( id ) != 0;
}

namespace
{

bool validate_runtime_handlers_and_migrations( const runtime &value, std::string &error )
{
    for( const auto &[event_name, handler_ids] : value.subscriptions ) {
        for( const std::string &handler_id : handler_ids ) {
            if( value.handlers.count( handler_id ) == 0 ) {
                error = "Lua-first Mod '" + value.mod_id + "' event '" + event_name +
                        "' references missing handler '" + handler_id + "'";
                return false;
            }
        }
    }
    for( const auto &[handler_id, migrations] : value.task_migrations ) {
        const auto handler = value.handlers.find( handler_id );
        if( handler == value.handlers.end() ) {
            error = "Lua-first Mod '" + value.mod_id +
                    "' registers task migrations for missing handler '" + handler_id + "'";
            return false;
        }
        for( const auto &[source_version, migration] : migrations ) {
            std::set<int> visited;
            int version = source_version;
            while( version != handler->second.payload_version ) {
                if( !visited.insert( version ).second ) {
                    error = "Lua-first Mod '" + value.mod_id + "' task migration for '" +
                            handler_id + "' contains a cycle at version " +
                            std::to_string( version );
                    return false;
                }
                const auto transition = migrations.find( version );
                if( transition == migrations.end() ) {
                    error = "Lua-first Mod '" + value.mod_id + "' task migration for '" +
                            handler_id + "' has no route from version " +
                            std::to_string( source_version ) + " to handler version " +
                            std::to_string( handler->second.payload_version );
                    return false;
                }
                version = transition->second.target_version;
            }
            static_cast<void>( migration );
        }
    }
    for( const auto &[hook_name, handler_ids] : value.hooks ) {
        for( const runtime::hook_subscription &subscription : handler_ids ) {
            const std::string &handler_id = subscription.handler_id;
            if( value.handlers.count( handler_id ) == 0 ) {
                error = "Lua-first Mod '" + value.mod_id + "' native hook '" +
                        hook_name + "' references missing handler '" + handler_id + "'";
                return false;
            }
        }
    }
    for( const runtime::mapgen_registration &registration :
         value.mapgen_handlers ) {
        if( value.handlers.count( registration.handler_id ) == 0 ) {
            error = "Lua-first Mod '" + value.mod_id +
                    "' mapgen registration references missing handler '" +
                    registration.handler_id + "'";
            return false;
        }
    }
    return true;
}

bool validate_runtime_mapgen_palettes_and_defs( const runtime &value,
        const bool check_engine_state, std::string &error )
{
    std::set<std::string> resolved_palettes;
    std::set<std::string> resolving_palettes;
    std::function<bool( const std::string & )> validate_palette =
    [&]( const std::string & id ) {
        if( resolved_palettes.count( id ) != 0 ) {
            return true;
        }
        const auto found = value.mapgen_palettes.find( id );
        if( found == value.mapgen_palettes.end() ) {
            error = "Lua-first Mod '" + value.mod_id +
                    "' references missing mapgen palette '" + id + "'";
            return false;
        }
        if( !resolving_palettes.insert( id ).second ) {
            error = "Lua-first Mod '" + value.mod_id +
                    "' mapgen palette inheritance contains a cycle at '" + id + "'";
            return false;
        }
        for( const std::string &parent : found->second.parents ) {
            if( !validate_palette( parent ) ) {
                return false;
            }
        }
        resolving_palettes.erase( id );
        resolved_palettes.insert( id );
        return true;
    };
    for( const auto &entry : value.mapgen_palettes ) {
        if( !validate_palette( entry.first ) ) {
            return false;
        }
    }
    for( const runtime::declarative_mapgen_definition &definition :
         value.declarative_mapgens ) {
        for( const std::string &palette : definition.palettes ) {
            if( !validate_palette( palette ) ) {
                return false;
            }
        }
        if( check_engine_state && !definition.fill_terrain.empty() &&
            !ter_str_id( definition.fill_terrain ).is_valid() ) {
            error = "Lua-first Mod '" + value.mod_id + "' mapgen definition '" +
                    definition.id + "' references unknown fill terrain '" +
                    definition.fill_terrain + "'";
            return false;
        }
    }
    return true;
}

bool validate_runtime_dialogue_and_tilesets( const runtime &value,
        const bool check_engine_state, std::string &error )
{
    for( const auto &[topic_id, handler_id] : value.dialogue_topics ) {
        if( value.handlers.count( handler_id ) == 0 ) {
            error = "Lua-first Mod '" + value.mod_id +
                    "' dialogue topic '" + topic_id +
                    "' references missing handler '" + handler_id + "'";
            return false;
        }
    }
    if( check_engine_state && !value.native_tilesets.empty() ) {
        std::error_code filesystem_error;
        const std::filesystem::path canonical_root = std::filesystem::canonical(
                value.mod_root, filesystem_error );
        if( filesystem_error ||
            !std::filesystem::is_directory( canonical_root, filesystem_error ) ||
            filesystem_error ) {
            error = "Lua-first Mod '" + value.mod_id +
                    "' tileset root cannot be resolved";
            return false;
        }
        for( const mod_tileset_definition &definition : value.native_tilesets ) {
            for( const mod_tileset_atlas_definition &atlas : definition.atlases ) {
                filesystem_error.clear();
                const std::filesystem::path image = std::filesystem::canonical(
                                                        canonical_root / std::filesystem::u8path( atlas.file ),
                                                        filesystem_error );
                if( filesystem_error ||
                    !platform_filesystem_path_is_within( image, canonical_root ) ||
                    !std::filesystem::is_regular_file( image, filesystem_error ) ||
                    filesystem_error ) {
                    error = "Lua-first Mod '" + value.mod_id +
                            "' tileset '" + definition.id +
                            "' image escapes its Mod root or is not a regular file: " +
                            atlas.file;
                    return false;
                }
            }
        }
    }
    return true;
}

} // namespace

bool validate_runtime( const std::shared_ptr<runtime> &value,
                       bool check_engine_state,
                       std::string &error )
{
    if( !value ) {
        error = "missing Platform runtime";
        return false;
    }
    if( !validate_runtime_handlers_and_migrations( *value, error ) ||
        !validate_runtime_mapgen_palettes_and_defs( *value, check_engine_state, error ) ||
        !validate_runtime_dialogue_and_tilesets( *value, check_engine_state, error ) ) {
        return false;
    }
    return value->content.validate( *value, check_engine_state, error );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::shared_ptr<runtime> make_runtime( const std::string &mod_id,
                                       std::size_t generation,
                                       sol::state &lua,
                                       const std::filesystem::path &mod_root )
{
    return make_runtime( mod_id, generation, lua, mod_root,
                         g != nullptr ? &g->runtime() : nullptr );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
