#include "scripting/lua_platform/worldgen/impl.h" // IWYU pragma: keep

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::worldgen_detail
{

std::string operation_name( const definition_operation operation )
{
    return operation == definition_operation::add ? "add" :
           operation == definition_operation::replace ? "replace" :
           operation == definition_operation::upsert ? "upsert" : "edit";
}

void hash_part( std::uint64_t &state, const std::string_view value )
{
    const auto append = [&state]( const std::string_view part ) {
        for( const unsigned char byte : part ) {
            state ^= byte;
            state *= 1099511628211ULL;
        }
    };
    append( std::to_string( value.size() ) );
    append( ":" );
    append( value );
    append( ";" );
}

void hash_part( std::uint64_t &state, const detail::authored_text &value )
{
    hash_part( state, value.raw );
    hash_part( state, value.translated ? "localized" : "literal" );
    if( value.translated ) {
        hash_part( state, value.translated->context ? "context" : "no_context" );
        if( value.translated->context ) {
            hash_part( state, *value.translated->context );
        }
        hash_part( state, value.translated->plural ? "plural" : "singular" );
        if( value.translated->plural ) {
            hash_part( state, *value.translated->plural );
        }
    }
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

std::vector<detail::authored_text> read_authored_text_array( const sol::table &table,
        const std::string &description )
{
    const std::size_t count = require_dense_array( table, description, 0, 1024 );
    std::vector<detail::authored_text> result;
    result.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        detail::authored_text text = detail::read_singular_text(
                                         table.raw_get<sol::object>( i ), {},
                                         description + " entry" );
        if( text.empty() ) {
            throw std::runtime_error( description + " entries cannot be empty" );
        }
        result.push_back( std::move( text ) );
    }
    return result;
}

detail::authored_text read_required_authored_text( const sol::object &value,
        const std::string &field )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        throw std::invalid_argument( field + " requires string or localized text" );
    }
    return detail::read_singular_text( value, {}, field );
}

translation faction_mission_text( const detail::authored_text &text )
{
    return text.translated ? text.translated->native() : to_translation( text.raw );
}

bool fits_native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

std::pair<std::int64_t, std::int64_t> read_exact_coordinate_table(
    const sol::table &table, const std::string_view description )
{
    bool has_x = false;
    bool has_y = false;
    bool named_coordinate = true;
    std::size_t observed = 0;
    for( const auto &entry : table ) {
        ++observed;
        const sol::object key = entry.first;
        if( !key.is<std::string>() ) {
            named_coordinate = false;
            continue;
        }
        const std::string name = key.as<std::string>();
        if( name == "x" ) {
            has_x = true;
        } else if( name == "y" ) {
            has_y = true;
        } else {
            throw std::runtime_error( std::string( description ) +
                                      " contains an unknown coordinate member" );
        }
    }

    sol::object x;
    sol::object y;
    if( named_coordinate ) {
        if( observed != 2 || !has_x || !has_y ) {
            throw std::runtime_error( std::string( description ) +
                                      " must contain exactly x and y" );
        }
        x = table.raw_get<sol::object>( "x" );
        y = table.raw_get<sol::object>( "y" );
    } else {
        require_dense_array( table, description, 2, 2 );
        x = table.raw_get<sol::object>( 1 );
        y = table.raw_get<sol::object>( 2 );
    }
    if( !x.is<lua_Integer>() || !y.is<lua_Integer>() ) {
        throw std::runtime_error( std::string( description ) +
                                  " coordinates must be native integers" );
    }
    // Keep both Lua axes wide until their native integer range has been checked.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t native_x = x.as<std::int64_t>();
    const std::int64_t native_y = y.as<std::int64_t>();
    if( !fits_native_int( native_x ) || !fits_native_int( native_y ) ) {
        throw std::runtime_error( std::string( description ) +
                                  " coordinate is outside the native integer range" );
    }
    return { native_x, native_y };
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
    const std::size_t count = require_dense_array( table, label, 0, 1024 );
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object elem = table.raw_get<sol::object>( i );
        std::string id;
        std::int64_t weight = 1;
        if( elem.is<std::string>() ) {
            id = elem.as<std::string>();
        } else if( elem.is<sol::table>() ) {
            const sol::table item = elem.as<sol::table>();
            if( require_dense_array( item, label + " entry", 2, 2 ) != 2 ) {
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

std::optional<std::string> read_region_profile_id( const sol::object &value, const char *field )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( value.get_type() == sol::type::boolean && !value.as<bool>() ) {
        return std::string();
    }
    if( value.get_type() != sol::type::string || value.as<std::string>().empty() ) {
        throw std::runtime_error( std::string( "region settings " ) + field +
                                  " must be a non-empty id or false" );
    }
    return value.as<std::string>();
}

detail::option_slider_native_level read_option_slider_level(
    const sol::table &value )
{
    detail::option_slider_native_level result;
    const sol::object level_value = value.raw_get<sol::object>( "level" );
    const sol::object name_value = value.raw_get<sol::object>( "name" );
    if( !level_value.is<lua_Integer>() || !name_value.is<std::string>() ) {
        throw std::runtime_error(
            "option slider levels require a native integer level and string name" );
    }
    result.level = level_value.as<std::int64_t>();
    result.name = name_value.as<std::string>();
    result.description = value.get_or( "description", std::string() );

    const sol::optional<sol::table> options =
        value.get<sol::optional<sol::table>>( "options" );
    if( !options ) {
        return result;
    }
    const std::size_t count = require_dense_array(
                                  *options, "option slider level options", 0, 512 );
    result.options.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object entry = options->raw_get<sol::object>( index );
        if( !entry.is<sol::table>() ) {
            throw std::runtime_error( "option slider options must be tables" );
        }
        const sol::table option = entry.as<sol::table>();
        detail::option_slider_native_option native_option;
        native_option.option = option.get_or( "option", std::string() );
        native_option.type = option.get_or( "type", std::string() );
        const sol::object option_value = option.raw_get<sol::object>( "value" );
        if( native_option.type == "int" ) {
            if( !option_value.is<lua_Integer>() ) {
                throw std::runtime_error(
                    "option slider int values must be native integers" );
            }
            const std::int64_t integer = option_value.as<std::int64_t>();
            if( !fits_native_int( integer ) ) {
                throw std::runtime_error(
                    "option slider int value is outside the native range" );
            }
            native_option.value = std::to_string( integer );
        } else if( native_option.type == "float" ) {
            if( !option_value.is<double>() ) {
                throw std::runtime_error( "option slider float values must be numbers" );
            }
            const double number = option_value.as<double>();
            if( !std::isfinite( number ) ) {
                throw std::runtime_error( "option slider float values must be finite" );
            }
            std::ostringstream stream;
            stream << std::setprecision( std::numeric_limits<double>::max_digits10 ) << number;
            native_option.value = stream.str();
        } else if( native_option.type == "bool" ) {
            if( !option_value.is<bool>() ) {
                throw std::runtime_error( "option slider bool values must be booleans" );
            }
            native_option.value = option_value.as<bool>() ? "true" : "false";
        } else if( native_option.type == "string" ) {
            if( !option_value.is<std::string>() ) {
                throw std::runtime_error( "option slider string values must be strings" );
            }
            native_option.value = option_value.as<std::string>();
        } else {
            throw std::runtime_error( "option slider option has unknown value type '" +
                                      native_option.type + "'" );
        }
        result.options.push_back( std::move( native_option ) );
    }
    return result;
}

void require_valid_id( const std::string &id, const char *kind )
{
    if( id.empty() || id.find( '#' ) != std::string::npos ||
        id.find( '\0' ) != std::string::npos || id.size() > 256 ) {
        throw std::runtime_error( std::string( "invalid " ) + kind + " id '" + id + "'" );
    }
}

void validate_operation( const bool check_engine_state, const definition_operation operation,
                         const bool exists, const std::string &id, const char *kind )
{
    if( !check_engine_state ) {
        return;
    }
    if( operation == definition_operation::add && exists ) {
        throw std::runtime_error( std::string( "add would overwrite existing " ) +
                                  kind + " '" + id + "'; use replace explicitly" );
    }
    if( operation == definition_operation::replace && !exists ) {
        throw std::runtime_error( std::string( "replace requires existing " ) +
                                  kind + " '" + id + "'" );
    }
}

bool native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

bool staged_oter_type( const worldgen_validation_index &index, const std::string &id )
{
    return index.defines_overmap_terrain_type && index.defines_overmap_terrain_type( id );
}

bool staged_special( const worldgen_validation_index &index, const std::string &id )
{
    return index.defines_overmap_special && index.defines_overmap_special( id );
}

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM
