#pragma once
#ifndef CATA_SRC_FLEXBUFFER_JSON_INL_OBJECT_H
#define CATA_SRC_FLEXBUFFER_JSON_INL_OBJECT_H

// IWYU pragma: private, include "flexbuffer_json.h"

// When the body is ifdef'd out, this tidy lint fires.
//NOLINTNEXTLINE(modernize-use-equals-default)
inline JsonObject::~JsonObject()
{
#ifndef CATA_IN_TOOL
    if( std::uncaught_exceptions() == 0 && !visited_fields_bitset_.all() ) {
        report_unvisited();
    }
#endif
}

inline std::string JsonObject::get_string( const std::string &key ) const
{
    return get_string( key.c_str() );
}
inline std::string JsonObject::get_string( const char *key ) const
{
    return get_member( key );
}
inline std::string JsonObject::get_string( std::string_view key ) const
{
    return get_member( key );
}

template<typename T, typename std::enable_if_t<std::is_convertible_v<T, std::string>>*>
std::string JsonObject::get_string( const std::string &key, T &&fallback ) const
{
    return get_string( key.c_str(), std::forward<T>( fallback ) );
}

template<typename T, typename std::enable_if_t<std::is_convertible_v<T, std::string>>*>
std::string JsonObject::get_string( const char *key, T &&fallback ) const
{
    size_t idx = 0;
    bool found = find_map_key_idx( key, keys_, idx );
    if( found ) {
        return get_string( key );
    }
    return std::forward<T>( fallback );
}

// Vanilla accessors. Just return the named member and use it's conversion function.
inline int JsonObject::get_int( const std::string_view key ) const
{
    return get_member( key );
}

inline int64_t JsonObject::get_int64( const std::string_view key ) const
{
    return get_member( key );
}

inline double JsonObject::get_float( const std::string_view key ) const
{
    return get_member( key );
}

inline bool JsonObject::get_bool( const std::string_view key ) const
{
    return get_member( key );
}

inline JsonArray JsonObject::get_array( const std::string_view key ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( key );
    if( member_opt.has_value() ) {
        return std::move( *member_opt );
    }
    return JsonArray{};
}

inline JsonObject JsonObject::get_object( const std::string_view key ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( key );
    if( member_opt.has_value() ) {
        return std::move( *member_opt );
    }
    return JsonObject{};
}

template<typename E, typename >
E JsonObject::get_enum_value( const std::string &name ) const
{
    return get_enum_value<E>( name.c_str() );
}
template<typename E, typename >
E JsonObject::get_enum_value( const char *name ) const
{
    JsonValue value = get_member( name );
    try {
        return io::string_to_enum<E>( static_cast<std::string>( value ) );
    } catch( const io::InvalidEnumString & ) {
        value.throw_error( "invalid enumeration value" );
    }
}

template<typename E, typename >
E JsonObject::get_enum_value( const std::string &name, E fallback ) const
{
    return get_enum_value<E>( name.c_str(), fallback );
}
template<typename E, typename >
E JsonObject::get_enum_value( const char *name, E fallback ) const
{
    std::optional<JsonValue> value = get_member_opt( name );
    if( value.has_value() ) {
        try {
            return io::string_to_enum<E>( static_cast<std::string>( *value ) );
        } catch( const io::InvalidEnumString & ) {
            value->throw_error( "invalid enumeration value" );
        }
    } else {
        return fallback;
    }
}

inline std::vector<int> JsonObject::get_int_array( const std::string_view name ) const
{
    std::vector<int> ret;
    JsonArray ja = get_array( name );
    ret.reserve( ja.size() );
    for( JsonValue jv : get_array( name ) ) {
        ret.emplace_back( jv );
    }
    return ret;
}
inline std::vector<std::string> JsonObject::get_string_array( const std::string_view name ) const
{
    std::vector<std::string> ret;
    JsonArray ja = get_array( name );
    ret.reserve( ja.size() );
    for( JsonValue jv : get_array( name ) ) {
        ret.emplace_back( jv );
    }
    return ret;
}
inline std::vector<std::string> JsonObject::get_as_string_array( const std::string &name ) const
{
    std::vector<std::string> ret;
    if( has_array( name ) ) {
        JsonArray ja = get_array( name );
        ret.reserve( ja.size() );
        for( JsonValue jv : get_array( name ) ) {
            ret.emplace_back( jv );
        }
    } else {
        ret.emplace_back( get_string( name ) );
    }
    return ret;
}
inline std::set<std::string> JsonObject::get_as_string_set( const std::string &name ) const
{
    std::set<std::string> ret;
    if( has_array( name ) ) {
        JsonArray ja = get_array( name );
        for( JsonValue jv : get_array( name ) ) {
            ret.insert( jv );
        }
    } else if( has_string( name ) ) {
        ret.insert( get_string( name ) );
    }
    return ret;
}

inline bool JsonObject::has_member( const std::string_view key ) const
{
    size_t idx;
    return find_map_key_idx( key, keys_, idx );
}

inline bool JsonObject::has_null( const std::string_view key ) const
{
    flexbuffers::Reference ref = find_value_ref( key );
    return ref.IsNull();
}

inline bool JsonObject::has_int( const std::string_view key ) const
{
    return has_number( key );
}

inline bool JsonObject::has_float( const std::string_view key ) const
{
    return has_number( key );
}

inline bool JsonObject::has_number( const std::string_view key ) const
{
    flexbuffers::Reference ref = find_value_ref( key );
    return ref.IsNumeric();
}

inline bool JsonObject::has_string( const std::string_view key ) const
{
    flexbuffers::Reference ref = find_value_ref( key );
    return ref.IsString();
}

inline bool JsonObject::has_bool( const std::string_view key ) const
{
    flexbuffers::Reference ref = find_value_ref( key );
    return ref.IsBool();
}

inline bool JsonObject::has_array( const std::string_view key ) const
{
    flexbuffers::Reference ref = find_value_ref( key );
    return ref.IsAnyVector() && !ref.IsMap();
}

inline bool JsonObject::has_object( const std::string_view key ) const
{
    flexbuffers::Reference ref = find_value_ref( key );
    return ref.IsMap();
}

// Fallback accessors. Test if the named member exists, and if yes, return it,
// else will return the fallback value. Does *not* test the member is the type
// being requested.
inline int JsonObject::get_int( const std::string_view key, int fallback ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( key );
    if( member_opt.has_value() ) {
        return *member_opt;
    }
    return fallback;
}

inline double JsonObject::get_float( const std::string_view key, double fallback ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( key );
    if( member_opt.has_value() ) {
        return *member_opt;
    }
    return fallback;
}

inline bool JsonObject::get_bool( const std::string_view key, bool fallback ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( key );
    if( member_opt.has_value() ) {
        return *member_opt;
    }
    return fallback;
}

// Tries to get the member, and if found, calls it visited.
inline std::optional<JsonValue> JsonObject::get_member_opt( const std::string_view key ) const
{
    size_t idx = 0;
    bool found = find_map_key_idx( key, keys_, idx );
    if( found ) {
        mark_visited( idx );
        return JsonValue{ root_, values_[ idx ], &path_, idx, world_ };
    }
    return std::nullopt;
}

inline JsonValue JsonObject::get_member( const std::string_view key ) const
{
    // Manually bsearch for the key idx to store in visited_fields_bitset_.
    // flexbuffers::Map::operator[] will probably be faster but won't give us the idx,
    // which we need to track visited fields.
    size_t idx = 0;
    bool found = find_map_key_idx( key, keys_, idx );
    if( found ) {
        mark_visited( idx );
        return JsonValue{ root_, values_[ idx ], &path_, idx, world_ };
    }
    error_no_member( key );
    return ( *this )[key];
}

inline JsonValue JsonObject::operator[]( const std::string_view key ) const
{
    return get_member( key );
}

template <typename T>
bool JsonObject::read( std::string_view name, T &t, bool throw_on_error ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( name );
    if( !member_opt.has_value() ) {
        return false;
    }
    return ( *member_opt ).read( t, throw_on_error );
}

template <typename T, typename Res>
Res JsonObject::get_tags( const std::string_view name ) const
{
    Res res;
    std::optional<JsonValue> member_opt = get_member_opt( name );
    if( !member_opt.has_value() ) {
        return res;
    }

    JsonValue &member = *member_opt;

    // allow single string as tag
    if( member.test_string() ) {
        res.insert( T{ static_cast<std::string>( member ) } );
        return res;
    }

    // otherwise assume it's an array and error if it isn't.
    for( const std::string line : static_cast<JsonArray>( member ) ) {
        res.insert( T( line ) );
    }

    return res;
}

inline JsonValue JsonObject::operator[]( size_t idx ) const
{
    mark_visited( idx );
    return JsonValue{ root_, values_[ idx ], &path_, idx, world_ };
}

template<typename T>
void deserialize( std::optional<T> &obj, const JsonValue &jsin )
{
    if( jsin.test_null() ) {
        obj.reset();
    } else {
        obj.emplace( T{} );
        jsin.read( *obj, true );
    }
}

inline void add_array_to_set( std::set<std::string> &s, const JsonObject &json,
                              const std::string_view name )
{
    for( const std::string line : json.get_array( name ) ) {
        s.insert( line );
    }
}

#endif // CATA_SRC_FLEXBUFFER_JSON_INL_OBJECT_H
