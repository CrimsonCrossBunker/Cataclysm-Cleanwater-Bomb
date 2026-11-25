#include "scripting/lua_platform/world/world_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

namespace
{

std::string read_map_tile_id(
    const sol::object &requested, const std::string &kind,
    const std::string &api_name )
{
    if( !requested.is<script_game_id>() ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" + kind + ">" );
    }
    const script_game_id &id = requested.as<const script_game_id &>();
    require_id_kind( id, kind, api_name );
    return id.value();
}

std::string read_nested_map_tile_id(
    const sol::table &descriptor, const std::string &kind,
    const std::string &api_name )
{
    const sol::object id = descriptor.raw_get<sol::object>( "id" );
    if( !id.valid() || id.get_type() == sol::type::nil ) {
        throw std::invalid_argument(
            api_name + " requires an id" );
    }
    return read_map_tile_id( id, kind, api_name );
}

void require_map_tile_change_keys(
    const sol::table &descriptor,
    const std::set<std::string> &allowed,
    const std::string &api_name )
{
    for( const auto &entry : descriptor ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( allowed.count( key ) == 0 ) {
            std::string message = api_name;
            message += " received unknown field '";
            message += key;
            message += '\'';
            throw std::invalid_argument( message );
        }
    }
}

map_tile_field_change read_map_tile_field_change(
    const sol::table &descriptor, const std::string &api_name )
{
    require_map_tile_change_keys(
        descriptor, { "id", "intensity", "age", "hit_player", "remove" },
        api_name );
    map_tile_field_change result;
    result.id = read_nested_map_tile_id( descriptor, "field", api_name );
    const sol::object intensity = descriptor.raw_get<sol::object>( "intensity" );
    if( intensity.valid() && intensity.get_type() != sol::type::nil ) {
        if( !intensity.is<lua_Integer>() ) {
            throw std::invalid_argument(
                api_name + " intensity must be an integer" );
        }
        const lua_Integer value = intensity.as<lua_Integer>();
        if( value < 1 || value > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                api_name + " intensity is outside the native integer range" );
        }
        result.intensity = static_cast<int>( value );
    }
    const sol::object age = descriptor.raw_get<sol::object>( "age" );
    if( age.valid() && age.get_type() != sol::type::nil ) {
        if( !age.is<script_time_duration>() ) {
            throw std::invalid_argument(
                api_name + " age must be a TimeDuration" );
        }
        result.age = age.as<const script_time_duration &>().to_native();
    }
    if( result.age < 0_turns || result.age > maximum_field_age ) {
        throw std::invalid_argument(
            api_name + " age must be between zero turns and 365 days" );
    }
    const sol::object hit_player = descriptor.raw_get<sol::object>( "hit_player" );
    if( hit_player.valid() && hit_player.get_type() != sol::type::nil ) {
        if( !hit_player.is<bool>() ) {
            throw std::invalid_argument(
                api_name + " hit_player must be a boolean" );
        }
        result.hit_player = hit_player.as<bool>();
    }
    const sol::object remove = descriptor.raw_get<sol::object>( "remove" );
    if( remove.valid() && remove.get_type() != sol::type::nil ) {
        if( !remove.is<bool>() ) {
            throw std::invalid_argument(
                api_name + " remove must be a boolean" );
        }
        result.remove = remove.as<bool>();
    }
    if( result.remove && result.hit_player ) {
        throw std::invalid_argument(
            api_name + " remove cannot request hit_player" );
    }
    return result;
}

void append_map_tile_field_change(
    map_tile_changes &result, const map_tile_field_change &change,
    const std::string &api_name )
{
    const auto duplicate = std::find_if(
                               result.fields.begin(), result.fields.end(),
    [&change]( const map_tile_field_change & existing ) {
        return existing.id == change.id;
    } );
    if( duplicate != result.fields.end() ) {
        throw std::invalid_argument(
            api_name + " cannot change the same field more than once" );
    }
    if( result.fields.size() >= maximum_map_snapshot_field_limit ) {
        throw std::invalid_argument(
            api_name + " field changes exceed the 128-entry limit" );
    }
    result.fields.push_back( change );
}

void read_map_tile_field_changes(
    map_tile_changes &result, const sol::object &requested,
    const std::string &api_name )
{
    if( requested.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            api_name + " must be a field descriptor or an array of descriptors" );
    }
    const sol::table values = requested.as<sol::table>();
    const sol::object id = values.raw_get<sol::object>( "id" );
    if( id.valid() && id.get_type() != sol::type::nil ) {
        append_map_tile_field_change(
            result, read_map_tile_field_change( values, api_name ), api_name );
        return;
    }
    const std::size_t count = require_dense_lua_array(
                                  values, api_name, 0,
                                  maximum_map_snapshot_field_limit );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object entry = values.raw_get<sol::object>( index );
        if( entry.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                api_name + " array entries must be descriptor tables" );
        }
        append_map_tile_field_change(
            result,
            read_map_tile_field_change( entry.as<sol::table>(), api_name ),
            api_name );
    }
}

} // namespace

map_snapshot_options read_map_snapshot_options(
    const sol::optional<sol::table> &requested )
{
    map_snapshot_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.map.snapshot";
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "field_limit" ) {
            result.field_limit = std::min(
                                     require_integer_option(
                                         entry.second, std::string( api_name ), key ),
                                     maximum_map_snapshot_field_limit );
        } else if( key == "signage_limit" ) {
            const int limit = require_integer_option(
                                  entry.second, std::string( api_name ), key );
            result.signage_limit = std::min<std::size_t>(
                                       static_cast<std::size_t>( limit ),
                                       maximum_map_snapshot_signage_bytes );
        } else {
            throw std::invalid_argument(
                std::string( api_name ) + " received unknown option '" + key + "'" );
        }
    }
    return result;
}

map_tile_changes read_map_tile_changes( const sol::table &requested )
{
    constexpr std::string_view api_name = "services.map.edit changes";
    map_tile_changes result;
    require_map_tile_change_keys(
    requested, {
        "terrain", "furniture", "furniture_clear", "trap", "trap_clear",
        "field", "fields", "remove_field"
    },
    std::string( api_name ) );
    for( const auto &entry : requested ) {
        const std::string key = entry.first.as<std::string>();
        const sol::object value = entry.second;
        if( key == "terrain" ) {
            result.terrain = read_map_tile_id(
                                 value, "terrain", std::string( api_name ) );
        } else if( key == "furniture" ) {
            if( value.get_type() == sol::type::table ) {
                const sol::table descriptor = value.as<sol::table>();
                require_map_tile_change_keys(
                    descriptor, { "id", "clear" },
                    std::string( api_name ) + " furniture" );
                const sol::object clear = descriptor.raw_get<sol::object>( "clear" );
                if( clear.valid() && clear.get_type() != sol::type::nil &&
                    ( !clear.is<bool>() || !clear.as<bool>() ) ) {
                    throw std::invalid_argument(
                        std::string( api_name ) + " furniture clear must be true" );
                }
                if( clear.valid() && clear.is<bool>() && clear.as<bool>() ) {
                    result.furniture_requested = true;
                    result.furniture.reset();
                } else {
                    result.furniture_requested = true;
                    result.furniture = read_nested_map_tile_id(
                                           descriptor, "furniture",
                                           std::string( api_name ) + " furniture" );
                }
            } else {
                result.furniture_requested = true;
                result.furniture = read_map_tile_id(
                                       value, "furniture", std::string( api_name ) );
            }
        } else if( key == "furniture_clear" ) {
            if( !value.is<bool>() || !value.as<bool>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " furniture_clear must be true" );
            }
            result.furniture_requested = true;
            result.furniture.reset();
        } else if( key == "trap" ) {
            if( value.get_type() == sol::type::table ) {
                const sol::table descriptor = value.as<sol::table>();
                require_map_tile_change_keys(
                    descriptor, { "id", "clear" },
                    std::string( api_name ) + " trap" );
                const sol::object clear = descriptor.raw_get<sol::object>( "clear" );
                if( clear.valid() && clear.get_type() != sol::type::nil &&
                    ( !clear.is<bool>() || !clear.as<bool>() ) ) {
                    throw std::invalid_argument(
                        std::string( api_name ) + " trap clear must be true" );
                }
                if( clear.valid() && clear.is<bool>() && clear.as<bool>() ) {
                    result.trap_requested = true;
                    result.trap.reset();
                } else {
                    result.trap_requested = true;
                    result.trap = read_nested_map_tile_id(
                                      descriptor, "trap",
                                      std::string( api_name ) + " trap" );
                }
            } else {
                result.trap_requested = true;
                result.trap = read_map_tile_id(
                                  value, "trap", std::string( api_name ) );
            }
        } else if( key == "trap_clear" ) {
            if( !value.is<bool>() || !value.as<bool>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " trap_clear must be true" );
            }
            result.trap_requested = true;
            result.trap.reset();
        } else if( key == "field" ) {
            read_map_tile_field_changes( result, value,
                                         std::string( api_name ) + " field" );
        } else if( key == "fields" ) {
            read_map_tile_field_changes( result, value,
                                         std::string( api_name ) + " fields" );
        } else if( key == "remove_field" ) {
            if( value.get_type() == sol::type::table ) {
                const sol::table values = value.as<sol::table>();
                const std::size_t count = require_dense_lua_array(
                                              values,
                                              std::string( api_name ) + " remove_field",
                                              0, maximum_map_snapshot_field_limit );
                for( std::size_t index = 1; index <= count; ++index ) {
                    const sol::object id = values.raw_get<sol::object>( index );
                    append_map_tile_field_change(
                    result, {
                        read_map_tile_id( id, "field", std::string( api_name ) +
                                          " remove_field" ), 1, 0_turns, false, true
                    },
                    std::string( api_name ) + " remove_field" );
                }
            } else {
                append_map_tile_field_change(
                result, {
                    read_map_tile_id( value, "field", std::string( api_name ) +
                                      " remove_field" ), 1, 0_turns, false, true
                },
                std::string( api_name ) + " remove_field" );
            }
        }
    }
    if( !result.terrain && !result.furniture_requested &&
        !result.trap_requested && result.fields.empty() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " must contain at least one change" );
    }
    return result;
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
