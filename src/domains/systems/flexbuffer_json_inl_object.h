#pragma once
#ifndef CATA_SRC_FLEXBUFFER_JSON_INL_OBJECT_H
#define CATA_SRC_FLEXBUFFER_JSON_INL_OBJECT_H

// IWYU pragma: private, include "flexbuffer_json.h"

namespace ccb::detail
{
template<typename T>
struct is_string_or_int_id : std::false_type {};
template<typename U>
struct is_string_or_int_id<string_id<U>> : std::true_type {};
template<typename U>
struct is_string_or_int_id<int_id<U>> : std::true_type {};
} // namespace ccb::detail

inline const std::shared_ptr<const parsed_flexbuffer> &JsonObject::empty_object_()
{
    static const std::shared_ptr<const parsed_flexbuffer> empty_object =
        flexbuffer_cache::parse_buffer( "{}" );
    return empty_object;
}

inline JsonObject::JsonObject()
    : JsonWithPath( empty_object_(), flexbuffer_root_from_storage( empty_object_()->get_storage() ),
{} )
{
    init( json_ );
}

inline JsonObject::JsonObject(
    std::shared_ptr<const parsed_flexbuffer> root,
    flexbuffer json,
    JsonPath &&path,
    ccb::sim::WorldRuntime *world )
    : JsonWithPath( std::move( root ), json, std::move( path ), world )
{
    init( json_ );
}

inline JsonObject::JsonObject( const JsonObject &rhs ) : JsonWithPath( rhs )
{
    init( json_ );
}

inline JsonObject &JsonObject::operator=( const JsonObject &rhs )
{
    JsonWithPath::operator=( rhs );
    init( json_ );
    visited_fields_bitset_.clear_all();
    return *this;
}

inline JsonObject::JsonObject( JsonObject &&rhs ) noexcept
    : JsonWithPath( std::move( static_cast<JsonWithPath &>( rhs ) ) )
{
    init( json_, &rhs.visited_fields_bitset_ );
    rhs.visited_fields_bitset_.set_all();
}

inline JsonObject &JsonObject::operator=( JsonObject &&rhs ) noexcept
{
    JsonWithPath::operator=( std::move( static_cast<JsonWithPath &>( rhs ) ) );
    init( json_, &rhs.visited_fields_bitset_ );
    rhs.visited_fields_bitset_.set_all();
    return *this;
}

inline void JsonObject::init( const flexbuffer &json, tiny_bitset *moved_visited_fields )
{
    flexbuffers::Map json_map = json.AsMap();
    keys_ = json_map.Keys();
    values_ = json_map.Values();
    if( moved_visited_fields ) {
        using namespace std;
        swap( visited_fields_bitset_, *moved_visited_fields );
    } else {
        visited_fields_bitset_.resize( keys_.size() );
    }
}

inline flexbuffers::Reference JsonObject::find_value_ref( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        return values_[ idx ];
    }
    return flexbuffers::Reference();
}

inline bool JsonObject::find_map_key_idx( const std::string_view key,
        const flexbuffers::TypedVector &keys,
        size_t &idx ) noexcept
{
    std::make_signed_t<size_t> low = 0;
    std::make_signed_t<size_t> high = static_cast<std::make_signed_t<size_t>>( keys.size() ) - 1;
    const char *const key_data = key.data();
    const size_t key_len = key.size();
    while( low <= high ) {
        const std::make_signed_t<size_t> mid = ( high - low ) / 2 + low;
        const char *const test_key = keys[ mid ].AsKey();
        int res = key_len == 0 ? static_cast<unsigned char>( test_key[0] )
                  : std::strncmp( test_key, key_data, key_len );
        if( res == 0 && test_key[key_len] != '\0' ) {
            res = 1;
        }
        if( res == 0 ) {
            idx = static_cast<size_t>( mid );
            return true;
        } else if( res < 0 ) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    return false;
}

//NOLINTNEXTLINE(modernize-use-equals-default)
inline JsonObject::~JsonObject()
{
#ifndef CATA_IN_TOOL
    if( std::uncaught_exceptions() == 0 && !visited_fields_bitset_.all() ) {
        report_unvisited();
    }
#endif
}

inline std::string_view JsonObject::get_string_view( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsString() ) {
            const flexbuffers::String s = r.AsString();
            return std::string_view( s.c_str(), s.size() );
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_string_view();
    }
    error_no_member( key );
}

inline std::string JsonObject::get_string( const std::string &key ) const
{
    return get_string( std::string_view( key ) );
}
inline std::string JsonObject::get_string( const char *key ) const
{
    return get_string( std::string_view( key ) );
}
inline std::string JsonObject::get_string( std::string_view key ) const
{
    const std::string_view sv = get_string_view( key );
    return std::string( sv.data(), sv.size() );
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
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsString() ) {
            return r.AsString().str();
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_string();
    }
    return std::forward<T>( fallback );
}

inline int JsonObject::get_int( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsIntOrUint() ) {
            return static_cast<int>( r.AsInt64() );
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_int();
    }
    error_no_member( key );
}

inline int64_t JsonObject::get_int64( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsIntOrUint() ) {
            return r.AsInt64();
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_int64();
    }
    error_no_member( key );
}

inline double JsonObject::get_float( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsNumeric() ) {
            return r.AsDouble();
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_float();
    }
    error_no_member( key );
}

inline bool JsonObject::get_bool( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsBool() ) {
            return r.AsBool();
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_bool();
    }
    error_no_member( key );
}

inline JsonArray JsonObject::get_array( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsAnyVector() && !r.IsMap() ) {
            return JsonArray( root_, r, path_ + idx, world_ );
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_array();
    }
    return JsonArray{};
}

inline JsonObject JsonObject::get_object( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsMap() ) {
            return JsonObject( root_, r, path_ + idx, world_ );
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_object();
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
    for( size_t i = 0, n = ja.size(); i < n; ++i ) {
        ret.emplace_back( ja.get_int( i ) );
    }
    return ret;
}
inline std::vector<std::string> JsonObject::get_string_array( const std::string_view name ) const
{
    std::vector<std::string> ret;
    JsonArray ja = get_array( name );
    ret.reserve( ja.size() );
    for( size_t i = 0, n = ja.size(); i < n; ++i ) {
        ret.emplace_back( ja.get_string( i ) );
    }
    return ret;
}
inline std::vector<std::string> JsonObject::get_as_string_array( const std::string &name ) const
{
    std::vector<std::string> ret;
    if( has_array( name ) ) {
        JsonArray ja = get_array( name );
        ret.reserve( ja.size() );
        for( size_t i = 0, n = ja.size(); i < n; ++i ) {
            ret.emplace_back( ja.get_string( i ) );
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
        for( size_t i = 0, n = ja.size(); i < n; ++i ) {
            ret.insert( ja.get_string( i ) );
        }
    } else if( has_string( name ) ) {
        ret.insert( get_string( name ) );
    }
    return ret;
}

inline bool JsonObject::has_member( const std::string_view key ) const
{
    size_t idx = 0;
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

inline int JsonObject::get_int( const std::string_view key, int fallback ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsIntOrUint() ) {
            return static_cast<int>( r.AsInt64() );
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_int();
    }
    return fallback;
}

inline double JsonObject::get_float( const std::string_view key, double fallback ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsNumeric() ) {
            return r.AsDouble();
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_float();
    }
    return fallback;
}

inline bool JsonObject::get_bool( const std::string_view key, bool fallback ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        const flexbuffers::Reference r = values_[ idx ];
        if( r.IsBool() ) {
            return r.AsBool();
        }
        return JsonValue{ root_, r, &path_, idx, world_ }.get_bool();
    }
    return fallback;
}

inline std::optional<JsonValue> JsonObject::get_member_opt( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
        mark_visited( idx );
        return JsonValue{ root_, values_[ idx ], &path_, idx, world_ };
    }
    return std::nullopt;
}

inline JsonValue JsonObject::get_member( const std::string_view key ) const
{
    size_t idx = 0;
    if( find_map_key_idx( key, keys_, idx ) ) {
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
    size_t idx = 0;
    if( !find_map_key_idx( name, keys_, idx ) ) {
        return false;
    }
    mark_visited( idx );
    const flexbuffers::Reference r = values_[ idx ];
    if constexpr( std::is_same_v<T, bool> ) {
        if( r.IsBool() ) {
            t = r.AsBool();
            return true;
        }
    } else if constexpr( std::is_same_v<T, int> ) {
        if( r.IsIntOrUint() ) {
            t = static_cast<int>( r.AsInt64() );
            return true;
        }
    } else if constexpr( std::is_same_v<T, int64_t> ) {
        if( r.IsIntOrUint() ) {
            t = r.AsInt64();
            return true;
        }
    } else if constexpr( std::is_same_v<T, uint64_t> ) {
        if( r.IsUInt() ) {
            t = r.AsUInt64();
            return true;
        }
        if( r.IsInt() ) {
            const int64_t v = r.AsInt64();
            if( v >= 0 ) {
                t = static_cast<uint64_t>( v );
                return true;
            }
        }
    } else if constexpr( std::is_same_v<T, float> ) {
        if( r.IsNumeric() ) {
            t = static_cast<float>( r.AsDouble() );
            return true;
        }
    } else if constexpr( std::is_same_v<T, double> ) {
        if( r.IsNumeric() ) {
            t = r.AsDouble();
            return true;
        }
    } else if constexpr( std::is_same_v<T, std::string> ) {
        if( r.IsString() ) {
            const flexbuffers::String s = r.AsString();
            t.assign( s.c_str(), s.size() );
            return true;
        }
    } else if constexpr( ccb::detail::is_string_or_int_id<T>::value ) {
        if( r.IsString() ) {
            const flexbuffers::String s = r.AsString();
            t = T( std::string_view( s.c_str(), s.size() ) );
            return true;
        }
    }
    return JsonValue{ root_, r, &path_, idx, world_ }.read( t, throw_on_error );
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
    if( member.test_string() ) {
        res.insert( T{ static_cast<std::string>( member ) } );
        return res;
    }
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
    JsonArray ja = json.get_array( name );
    for( size_t i = 0, n = ja.size(); i < n; ++i ) {
        s.insert( ja.get_string( i ) );
    }
}

#endif // CATA_SRC_FLEXBUFFER_JSON_INL_OBJECT_H
