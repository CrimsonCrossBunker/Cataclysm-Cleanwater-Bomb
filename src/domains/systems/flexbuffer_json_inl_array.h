#pragma once
#ifndef CATA_SRC_FLEXBUFFER_JSON_INL_ARRAY_H
#define CATA_SRC_FLEXBUFFER_JSON_INL_ARRAY_H

// IWYU pragma: private, include "flexbuffer_json.h"

// array ~> vector, deque, list
template < typename T, std::enable_if_t <
               !std::is_same_v<void, typename T::value_type> > * >
auto JsonArray::read( T &v, bool throw_on_error ) const -> decltype( v.front(), true )
{
    try {
        v.clear();
        for( JsonValue value : *this ) {
            typename T::value_type element;
            if( value.read( element, throw_on_error ) ) {
                v.emplace_back( std::move( element ) );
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

inline JsonValue JsonArray::operator[]( size_t idx ) const
{
    // Manually bsearch for the key idx to store in visited_fields_bitset_.
    // flexbuffers::Map::operator[] will probably be faster but won't give us the idx,
    // which we need to track visited fields.

    if( idx < size_ ) {
        mark_visited( idx );
        flexbuffers::Reference value;
        if( json_.IsFixedTypedVector() ) {
            value = json_.AsFixedTypedVector()[ idx ];
        } else if( json_.IsTypedVector() ) {
            value = json_.AsTypedVector()[ idx ];
        } else {
            value = json_.AsVector()[ idx ];
        }
        return JsonValue{ root_, value, &path_, idx, world_ };
    }
    throw_error( std::to_string( idx ) + " index is out of bounds." );
}

inline std::string JsonArray::get_string( size_t idx ) const
{
    return ( *this )[ idx ];
}

inline int JsonArray::get_int( size_t idx ) const
{
    return ( *this )[ idx ];
}

inline double JsonArray::get_float( size_t idx ) const
{
    return ( *this )[ idx ];
}

inline JsonArray JsonArray::get_array( size_t idx ) const
{
    return ( *this )[ idx ];
}

inline JsonObject JsonArray::get_object( size_t idx ) const
{
    return ( *this )[ idx ];
}

inline bool JsonArray::has_string( size_t idx ) const
{
    return idx < size_ && ( *this )[ idx ].test_string();
}

inline bool JsonArray::has_bool( size_t idx ) const
{
    return idx < size_ && ( *this )[ idx ].test_bool();
}

inline bool JsonArray::has_int( size_t idx ) const
{
    return idx < size_ && ( *this )[ idx ].test_int();
}

inline bool JsonArray::has_float( size_t idx ) const
{
    return idx < size_ && ( *this )[ idx ].test_float();
}

inline bool JsonArray::has_array( size_t idx ) const
{
    return idx < size_ && ( *this )[ idx ].test_array();
}

inline bool JsonArray::has_object( size_t idx ) const
{
    return idx < size_ && ( *this )[ idx ].test_object();
}

inline bool JsonArray::test_string() const
{
    return has_string( next_ );
}
inline std::string JsonArray::next_string()
{
    return get_next();
}

inline bool JsonArray::test_bool() const
{
    return has_bool( next_ );
}
inline bool JsonArray::next_bool()
{
    return get_next();
}

inline bool JsonArray::test_int() const
{
    return has_int( next_ );
}
inline int JsonArray::next_int()
{
    return get_next();
}

inline bool JsonArray::test_float() const
{
    return has_float( next_ );
}

inline double JsonArray::next_float()
{
    return get_next();
}

inline bool JsonArray::test_array() const
{
    return has_array( next_ );
}
inline JsonArray JsonArray::next_array()
{
    return get_next();
}

inline bool JsonArray::test_object() const
{
    return has_object( next_ );
}
inline JsonObject JsonArray::next_object()
{
    return get_next();
}

inline JsonValue JsonArray::next_value()
{
    return get_next();
}

template<typename E, typename>
E JsonArray::next_enum_value()
{
    try {
        return io::string_to_enum<E>( next_string() );
    } catch( const io::InvalidEnumString & ) {
        --path_.last();
        throw_error( "invalid enumeration value" );
    }
}

// random-access read values by reference
template <typename T> bool JsonArray::read_next( T &t, bool throw_on_error )
{
    return get_next().read( t, throw_on_error );
}

// random-access read values by reference
template <typename T> bool JsonArray::read( size_t idx, T &t, bool throw_on_error ) const
{
    return ( *this )[ idx ].read( t, throw_on_error );
}

[[noreturn]] inline void JsonArray::string_error( size_t idx, int offset,
        const std::string &message ) const
{
    ( *this )[ idx ].string_error( path_, offset, message );
}

template <typename T, typename Res>
Res JsonArray::get_tags( const size_t idx ) const
{
    Res res;

    JsonValue jv = ( *this )[ idx ];

    // allow single string as tag
    if( jv.test_string() ) {
        res.insert( T( jv.get_string() ) );
        return res;
    }

    for( const std::string line : jv.get_array() ) {
        res.insert( T( line ) );
    }

    return res;
}

inline JsonValue JsonArray::get_next()
{
    return ( *this )[ next_++ ];
}

#endif // CATA_SRC_FLEXBUFFER_JSON_INL_ARRAY_H
