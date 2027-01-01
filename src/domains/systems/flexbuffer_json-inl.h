#pragma once
#ifndef CATA_SRC_FLEXBUFFER_JSON_INL_H
#define CATA_SRC_FLEXBUFFER_JSON_INL_H

// IWYU pragma: private, include "flexbuffer_json.h"

#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include <flatbuffers/flexbuffers.h>

#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/json.h"
#include "domains/systems/json_error.h"
#include "domains/systems/int_id.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/string_id.h"

inline JsonPath &JsonPath::push_back( size_t idx )
{
    if( idx < std::numeric_limits<index_type>::max() ) {
        path_.push_back( static_cast<index_type>( idx ) );
    } else {
        throw std::runtime_error( "Json index out of range of uint32_t" );
    }
    return *this;
}

inline void JsonValue::string_error( const std::string &message ) const noexcept( false )
{
    string_error( 0, message );
}

inline void JsonValue::string_error( int offset,
                                     const std::string &message ) const noexcept( false )
{
    JsonPath p;
    if( parent_path_ ) {
        p = *parent_path_ + path_index_;
    }
    string_error( p, offset, message );
}

inline void JsonValue::throw_error( const std::string &message ) const noexcept( false )
{
    throw_error( 0, message );
}

inline void JsonValue::throw_error( int offset,
                                    const std::string &message ) const noexcept( false )
{
    JsonPath p;
    if( parent_path_ ) {
        p = *parent_path_ + path_index_;
    }
    throw_error( p, offset, message );
}

inline void JsonValue::throw_error_after( const std::string &message ) const noexcept( false )
{
    JsonPath p;
    if( parent_path_ ) {
        p = *parent_path_ + path_index_;
    }
    throw_error_after( p, message );
}

// The iterators have to come first because clang requires complete definitions when we call begin/end in definitions later in the header.
class JsonArray::const_iterator
{
        const_iterator( const JsonArray &object, size_t pos )
            : array_{ object }, pos_{ pos }
        {}

    public:
        const_iterator &operator++() {
            pos_++;
            return *this;
        }

        bool operator==( const const_iterator &other ) const {
            return pos_ == other.pos_ && &array_ == &other.array_;
        }

        bool operator!=( const const_iterator &other ) const {
            return !( *this == other );
        }

        JsonValue operator*() const {
            array_.mark_visited( pos_ );
            return array_[pos_];
        }

    private:
        const JsonArray &array_;
        size_t pos_;

        friend JsonArray;
};

inline auto JsonArray::begin() const -> const_iterator
{
    return const_iterator( *this, 0 );
}

inline auto JsonArray::end() const -> const_iterator
{
    return const_iterator( *this, size_ );
}

class JsonObject::const_iterator
{
        const_iterator( const JsonObject &object, size_t pos )
            : object_{ object }, pos_{ pos }
        {}

    public:
        const_iterator &operator++() {
            pos_++;
            return *this;
        }

        bool operator==( const const_iterator &other ) const {
            return pos_ == other.pos_ && &object_ == &other.object_;
        }

        bool operator!=( const const_iterator &other ) const {
            return !( *this == other );
        }

        JsonMember operator*() const {
            object_.mark_visited( pos_ );
            return JsonMember(
                       object_.keys_[pos_].AsString(),
                       object_[pos_] );
        }

    private:
        const JsonObject &object_;
        size_t pos_;

        friend JsonObject;
};

inline auto JsonObject::begin() const -> const_iterator
{
    return const_iterator( *this, 0 );
}

inline auto JsonObject::end() const -> const_iterator
{
    return const_iterator( *this, keys_.size() );
}

inline std::string_view JsonValue::get_string_view() const
{
    if( json_.IsString() ) {
        const flexbuffers::String s = json_.AsString();
        return std::string_view( s.c_str(), s.size() );
    }
    throw_error( "Expected a string, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator std::string() const
{
    if( json_.IsString() ) {
        return json_.AsString().str();
    }
    throw_error( "Expected a string, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator int() const
{
    if( json_.IsIntOrUint() ) {
        return static_cast<int>( json_.AsInt64() );
    }
    throw_error( "Expected an int, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator int64_t() const
{
    if( json_.IsIntOrUint() ) {
        return static_cast<int64_t>( json_.AsInt64() );
    }
    throw_error( "Expected an int64_t, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator unsigned() const
{
    if( json_.IsIntOrUint() ) {
        int64_t signed_value = json_.AsInt64();
        if( signed_value >= 0 ) {
            return static_cast<unsigned int>( signed_value );
        }
        throw_error( "unsigned int value out of range" );
    }
    throw_error( "Expected an uint32_t, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator bool() const
{
    if( json_.IsBool() ) {
        return json_.AsBool();
    }
    throw_error( "Expected a bool, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator double() const
{
    if( json_.IsNumeric() ) {
        return json_.AsDouble();
    }
    throw_error( "Expected a double, got " + flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator JsonObject() const
{
    JsonPath new_path;
    if( parent_path_ ) {
        new_path = *parent_path_ + path_index_;
    }
    if( json_.IsMap() ) {
        return JsonObject( root_, flexbuffer( json_ ), std::move( new_path ), world_ );
    }
    throw_error( new_path, 0, "Expected an object, got " +
                 flexbuffer_type_to_string( json_.GetType() ) );
}

inline JsonValue::operator JsonArray() const
{
    JsonPath new_path;
    if( parent_path_ ) {
        new_path = *parent_path_ + path_index_;
    }
    if( json_.IsAnyVector() && !json_.IsMap() ) {
        return JsonArray( root_, flexbuffer( json_ ), std::move( new_path ), world_ );
    }
    throw_error( new_path, 0, "Expected an array, got " +
                 flexbuffer_type_to_string( json_.GetType() ) );
}

inline bool JsonValue::test_string() const
{
    return json_.IsString();
}
inline bool JsonValue::test_bool() const
{
    return json_.IsBool();
}
inline bool JsonValue::test_number() const
{
    return json_.IsNumeric();
}
inline bool JsonValue::test_int() const
{
    return json_.IsIntOrUint();
}
inline bool JsonValue::test_float() const
{
    return json_.IsNumeric();
}
inline bool JsonValue::test_object() const
{
    return json_.IsMap();
}
inline bool JsonValue::test_array() const
{
    return json_.IsVector() && !json_.IsMap();
}
inline bool JsonValue::test_null() const
{
    return json_.IsNull();
}

inline bool JsonValue::is_member() const
{
    return false;
}

inline std::string JsonValue::get_string() const
{
    return static_cast<std::string>( *this );
}
inline bool JsonValue::get_bool() const
{
    return static_cast<bool>( *this );
}
inline int JsonValue::get_int() const
{
    return static_cast<int>( *this );
}
inline unsigned int JsonValue::get_uint() const
{
    return static_cast<unsigned int>( *this );
}
inline int64_t JsonValue::get_int64() const
{
    return static_cast<int64_t>( *this );
}
inline uint64_t JsonValue::get_uint64() const
{
    return static_cast<uint64_t>( *this );
}
inline double JsonValue::get_float() const
{
    return static_cast<double>( *this );
}

inline JsonArray JsonValue::get_array() const
{
    return static_cast<JsonArray>( *this );
}

inline JsonObject JsonValue::get_object() const
{
    return static_cast<JsonObject>( *this );
}

// Zero-allocation read for string_id<T> directly from FlexBuffer string view
template <typename T>
auto JsonValue::read( string_id<T> &thing, bool throw_on_error ) const -> bool
{
    if( !test_string() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected string" );
    }
    thing = string_id<T>( get_string_view() );
    return true;
}

// Zero-allocation read for int_id<T> directly from FlexBuffer string view
template <typename T>
auto JsonValue::read( int_id<T> &thing, bool throw_on_error ) const -> bool
{
    if( !test_string() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected string" );
    }
    thing = int_id<T>( get_string_view() );
    return true;
}

/// Overload that calls a global function `deserialize(T&,JsonIn&)`, if available.
template<typename T>
auto JsonValue::read( T &v, bool throw_on_error ) const ->
decltype( deserialize( v, *this ), true )
{
    try {
        deserialize( v, *this );
        return true;
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }
}

/// Overload that calls a member function `T::deserialize(JsonIn&)`, if available.
template<typename T>
auto JsonValue::read( T &v, bool throw_on_error ) const -> decltype( v.deserialize( *this ),
        true )
{
    try {
        v.deserialize( *this );
        return true;
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }
}

template<typename T, std::enable_if_t<std::is_enum_v<T>, int>>
bool JsonValue::read( T &val, bool throw_on_error ) const
{
    if( json_.IsIntOrUint() ) {
        val = static_cast<T>( static_cast<int>( json_.AsInt64() ) );
        return true;
    }
    std::string s;
    if( read( s, throw_on_error ) ) {
        val = io::string_to_enum<T>( s );
        return true;
    }
    return false;
}

/// Overload for std::pair
template<typename T, typename U>
bool JsonValue::read( std::pair<T, U> &p, bool throw_on_error ) const
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array encoding pair" );
    }
    try {
        JsonArray ja = get_array();
        if( ja.size() != 2 ) {
            return error_or_false( throw_on_error, "Array had wrong number of elements for pair" );
        }
        bool result = ja[ 0 ].read( p.first, throw_on_error ) &&
                      ja[ 1 ].read( p.second, throw_on_error );
        if( !result && throw_on_error ) {
            throw_error( "Array had wrong number of elements for pair" );
        }
        return result;
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }
}

// array ~> vector, deque, list
template < typename T, std::enable_if_t <
               !std::is_same_v<void, typename T::value_type> > * >
auto JsonValue::read( T &v, bool throw_on_error ) const -> decltype( v.front(), true )
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array" );
    }
    try {
        v.clear();
        for( JsonValue jv : get_array() ) {
            typename T::value_type element;
            if( jv.read( element, throw_on_error ) ) {
                v.push_back( std::move( element ) );
            }
        }
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }

    return true;
}

// array ~> array
template <typename T, size_t N>
bool JsonValue::read( std::array<T, N> &v, bool throw_on_error ) const
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array" );
    }
    try {
        JsonArray ja = get_array();
        if( ja.size() != N ) {
            if( ja.size() < N ) {
                return error_or_false( throw_on_error, "Json array is too short" );
            } else {
                return error_or_false( throw_on_error, "Json array is too long" );
            }
        }
        size_t i = 0;
        for( JsonValue jv : ja ) {
            if( !jv.read( v[ i ], throw_on_error ) ) {
                return false;
            }
            ++i;
        }
        return true;
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }
}

// object ~> containers with matching key_type and value_type
template <typename T, std::enable_if_t<
              std::is_same_v<typename T::key_type, typename T::value_type>> *>
bool JsonValue::read( T &v, bool throw_on_error ) const
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array" );
    }
    try {
        v.clear();
        for( JsonValue jv : get_array() ) {
            typename T::value_type element;
            if( jv.read( element, throw_on_error ) ) {
                v.insert( std::move( element ) );
            }
        }
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }

    return true;
}

// special case for enum_bitset
template <typename T>
bool JsonValue::read( enum_bitset<T> &v, bool throw_on_error ) const
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array" );
    }
    try {
        v = {};
        for( JsonValue jv : get_array() ) {
            T element;
            if( jv.read( element, throw_on_error ) ) {
                if( v.test( element ) ) {
                    return error_or_false(
                               throw_on_error,
                               "Duplicate entry in set defined by json array" );
                }
                v.set( element );
            }
        }
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }

    return true;
}

#include "domains/systems/flexbuffer_json_inl_array.h"
#include "domains/systems/flexbuffer_json_inl_containers.h"
#include "domains/systems/flexbuffer_json_inl_object.h"

#endif // CATA_SRC_FLEXBUFFER_JSON_INL_H
