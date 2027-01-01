#pragma once
#ifndef CATA_SRC_FLEXBUFFER_JSON_INL_CONTAINERS_H
#define CATA_SRC_FLEXBUFFER_JSON_INL_CONTAINERS_H

// IWYU pragma: private, include "flexbuffer_json.h"

namespace ccb::detail
{
template <typename T>
inline void insert_loaded_colony_item( cata::colony<T> &v, T &&loaded )
{
    if( stackable_container_contents_need_split( loaded ) ) {
        T empty_stack;
        split_stackable_container_contents_from_stack( loaded, empty_stack );
        v.insert( std::move( loaded ) );
        v.insert( std::move( empty_stack ) );
    } else {
        v.insert( std::move( loaded ) );
    }
}

template <typename T>
inline void read_colony_item_entry( const JsonValue &jv, cata::colony<T> &v,
                                    bool throw_on_error )
{
    T element;
    if( !jv.test_array() ) {
        if( jv.read( element, throw_on_error ) ) {
            insert_loaded_colony_item( v, std::move( element ) );
        }
        return;
    }
    JsonArray rle_element = jv;
    if( rle_element.size() != 2 ) {
        rle_element.error_or_false( throw_on_error, "Not enough values for RLE" );
        return;
    }
    int run_l = 0;
    if( !rle_element[0].read( element, throw_on_error ) ||
        !rle_element[1].read( run_l, throw_on_error ) ) {
        rle_element.error_or_false( throw_on_error, "Expected end of array" );
        return;
    }
    for( int i = 0; i < run_l - 1; i++ ) {
        T copy = element;
        insert_loaded_colony_item( v, std::move( copy ) );
    }
    insert_loaded_colony_item( v, std::move( element ) );
}
} // namespace ccb::detail

// special case for colony<item> as it supports RLE
// see corresponding `write` for details
template <typename T, std::enable_if_t<std::is_same_v<T, item>>* >
bool JsonValue::read( cata::colony<T> &v, bool throw_on_error ) const
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array" );
    }
    try {
        v.clear();
        for( JsonValue jv : get_array() ) {
            ccb::detail::read_colony_item_entry( jv, v, throw_on_error );
        }
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }

    return true;
}

// special case for colony as it uses `insert()` instead of `push_back()`
// and therefore doesn't fit with vector/deque/list
// for colony of items there is another specialization with RLE
template < typename T, std::enable_if_t < !std::is_same_v<T, item> > * >
bool JsonValue::read( cata::colony<T> &v, bool throw_on_error ) const
{
    if( !test_array() ) {
        return error_or_false( throw_on_error, "Expected json array" );
    }
    try {
        v.clear();
        for( JsonValue jv : get_array() ) {
            typename cata::colony<T>::value_type element;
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

// object ~> containers with unmatching key_type and value_type
// map, unordered_map ~> object
template < typename T, std::enable_if_t <
               !std::is_same_v<typename T::key_type, typename T::value_type> > * >
bool JsonValue::read( T &m, bool throw_on_error ) const
{
    if( !test_object() ) {
        return error_or_false( throw_on_error, "Expected json object" );
    }
    try {
        m.clear();
        for( JsonMember jm : get_object() ) {
            using key_type = typename T::key_type;
            key_type key = [&jm]() -> key_type {
                if constexpr( !std::is_same_v<key_type, std::string> &&
                              std::is_constructible_v<key_type, std::string_view> )
                {
                    return key_type( jm.name_view() );
                } else
                {
                    return key_from_json_string<key_type>()( jm.name() );
                }
            }
            ();
            typename T::mapped_type element;
            if( jm.read( element, throw_on_error ) ) {
                m[ std::move( key ) ] = std::move( element );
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

#endif // CATA_SRC_FLEXBUFFER_JSON_INL_CONTAINERS_H
