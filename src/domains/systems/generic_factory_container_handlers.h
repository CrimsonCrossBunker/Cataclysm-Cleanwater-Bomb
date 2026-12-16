#pragma once
#ifndef CATA_SRC_GENERIC_FACTORY_CONTAINER_HANDLERS_H
#define CATA_SRC_GENERIC_FACTORY_CONTAINER_HANDLERS_H

#include <algorithm>
#include <bitset>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/demangle.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory_loaders.h" // IWYU pragma: export
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"

template <typename E> class enum_bitset;
template<typename T> struct weighted_int_list;
template <typename T, typename W> struct weighted_list;

namespace reader_detail
{

template<typename T, typename = std::void_t<>>
struct stringify : std::false_type {};

template<typename T, typename = std::void_t<>>
struct has_to_string : std::false_type {};

template<typename T>
struct has_to_string<T, std::void_t<decltype( std::declval<T &>().to_string() )>> :
std::true_type {};

template<typename T, typename = std::void_t<>>
struct has_to_string_writable : std::false_type {};

template<typename T>
struct has_to_string_writable<T, std::void_t<decltype( std::declval<T &>().to_string_writable() )>> :
std::true_type {};

template<typename T, typename = std::void_t<>>
struct has_to_string_writable_call : std::false_type {};

template<typename T>
struct has_to_string_writable_call<T, std::void_t<decltype( to_string_writable( std::declval<T &>() ) )>> :
std::true_type {};

template<typename T, typename = std::void_t<>>
struct has_to_string_call : std::false_type {};

template<typename T>
struct has_to_string_call<T, std::void_t<decltype( to_string( std::declval<T &>() ) )>> :
std::true_type {};

template<typename T, typename = std::void_t<>>
struct has_str : std::false_type {};

template<typename T>
struct has_str<T, std::void_t<decltype( std::declval<T &>().str() )> > : std::true_type {};

template<typename T>
struct stringify < T, std::enable_if_t < has_to_string<T>::value ||
                   has_to_string_writable<T>::value ||
                   has_to_string_writable_call<T>::value ||
                   has_to_string_call<T>::value ||
                   has_str<T>::value >> : std::true_type {
    static std::string string( const T &data ) {
        if constexpr( has_to_string<T>::value ) {
            return data.to_string();
        }
        if constexpr( has_to_string_writable<T>::value ) {
            return data.to_string_writable();
        }
        if constexpr( has_to_string_writable_call<T>::value ) {
            return to_string_writable( data );
        }
        if constexpr( has_to_string_call<T>::value ) {
            return to_string( data );
        }
        if constexpr( has_str<T>::value ) {
            return data.str();
        }
    }
};

template<typename T, std::enable_if_t<stringify<T>::value>* = nullptr>
static std::string data_string( const T &data )
{
    return stringify<T>::string( data );
}

template < typename T, std::enable_if_t < !stringify<T>::value > * = nullptr >
static std::string data_string( const T & )
{
    return string_format( "type '%s'", demangle( typeid( T ).name() ) );
}


template<typename T>
struct handler {
    static constexpr bool is_container = false;
};

template<typename T>
struct handler<cata::flat_set<T>> {
    void clear( cata::flat_set<T> &container ) const {
        container.clear();
    }
    bool insert( cata::flat_set<T> &container, const T &data ) const {
        container.insert( data );
        return true;
    }
    bool relative( cata::flat_set<T> &, const T & ) const {
        return false;
    }
    bool erase( cata::flat_set<T> &container, const T &data ) const {
        if( container.erase( data ) < 1 ) {
            debugmsg( "Did not remove %s in delete", data_string( data ) );
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename T>
struct handler<std::set<T>> {
    void clear( std::set<T> &container ) const {
        container.clear();
    }
    bool insert( std::set<T> &container, const T &data ) const {
        container.insert( data );
        return true;
    }
    bool relative( std::set<T> &, const T & ) const {
        return false;
    }
    bool erase( std::set<T> &container, const T &data ) const {
        if( container.erase( data ) < 1 ) {
            debugmsg( "Did not remove %s in delete", data_string( data ) );
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename T>
struct handler<std::unordered_set<T>> {
    void clear( std::unordered_set<T> &container ) const {
        container.clear();
    }
    bool insert( std::unordered_set<T> &container, const T &data ) const {
        container.insert( data );
        return true;
    }
    bool relative( std::unordered_set<T> &, const T & ) const {
        return false;
    }
    bool erase( std::unordered_set<T> &container, const T &data ) const {
        if( container.erase( data ) < 1 ) {
            debugmsg( "Did not remove %s in delete", data_string( data ) );
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<size_t N>
struct handler<std::bitset<N>> {
    void clear( std::bitset<N> &container ) const {
        container.reset();
    }
    template<typename T>
    bool insert( std::bitset<N> &container, const T &data ) const {
        container.set( data );
        return true;
    }
    template<typename T>
    bool relative( std::bitset<N> &, const T & ) const {
        return false;
    }
    template<typename T>
    bool erase( std::bitset<N> &container, const T &data ) const {
        container.reset( data );
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename E>
struct handler<enum_bitset<E>> {
    void clear( enum_bitset<E> &container ) const {
        container.reset();
    }
    template<typename T>
    bool insert( enum_bitset<E> &container, const T &data ) const {
        container.set( data );
        return true;
    }
    template<typename T>
    bool relative( enum_bitset<E> &, const T & ) const {
        return false;
    }
    template<typename T>
    bool erase( enum_bitset<E> &container, const T &data ) const {
        container.reset( data );
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename T>
struct handler<std::vector<T>> {
    void clear( std::vector<T> &container ) const {
        container.clear();
    }
    bool insert( std::vector<T> &container, const T &data ) const {
        container.push_back( data );
        return true;
    }
    bool relative( std::vector<T> &, const T & ) const {
        return false;
    }
    template<typename E>
    bool erase( std::vector<T> &container, const E &data ) const {
        const auto pred = [&data]( const T & e ) {
            return e == data;
        };
        if( !erase_if( container, pred ) ) {
            debugmsg( "Did not remove %s in delete", data_string( data ) );
            return false;
        }
        return true;
    }
    template<typename P>
    bool erase_if( std::vector<T> &container, const P &predicate ) const {
        const auto iter = std::find_if( container.begin(), container.end(), predicate );
        if( iter != container.end() ) {
            container.erase( iter );
        } else {
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename T>
struct handler<weighted_int_list<T>> {
    void clear( weighted_int_list<T> &container ) const {
        container.clear();
    }
    bool insert( weighted_int_list<T> &container, const std::pair<T, int> &data ) const {
        return !!container.add_or_replace( data.first, data.second );
    }
    bool relative( weighted_int_list<T> &, const std::pair<T, int> & ) const {
        return false;
    }
    template<typename E>
    bool erase( weighted_int_list<T> &container, const E &data ) const {
        const auto pred = [&data]( const std::pair<T, int> &e ) {
            return e.first == data.first;
        };
        if( !erase_if( container, pred ) ) {
            debugmsg( "Did not remove %s in delete", data_string( data ) );
            return false;
        }
        return true;
    }
    template<typename P>
    bool erase_if( weighted_int_list<T> &container, P &predicate ) const {
        const auto iter = std::find_if( container.begin(), container.end(), predicate );
        if( iter != container.end() ) {
            container.remove( iter->first );
        } else {
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename T, typename W>
struct handler<weighted_list<T, W>> {
    void clear( weighted_list<T, W> &container ) const {
        container.clear();
    }
    bool insert( weighted_list<T, W> &container, const std::pair<T, W> &data ) const {
        return !!container.add_or_replace( data.first, data.second );
    }
    bool relative( weighted_list<T, W> &, const std::pair<T, W> & ) const {
        return false;
    }
    template<typename E>
    bool erase( weighted_list<T, W> &container, const E &data ) const {
        const auto pred = [&data]( const T & e ) {
            return e == data;
        };
        if( !erase_if( container, pred ) ) {
            debugmsg( "Did not remove %s in delete", data_string( data ) );
            return false;
        }
        return true;
    }
    template<typename P>
    bool erase_if( weighted_list<T, W> &container, P &predicate ) const {
        const auto iter = std::find_if( container.begin(), container.end(), predicate );
        if( iter != container.end() ) {
            container.remove( *iter.obj );
        } else {
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename Key, typename Val>
struct handler<std::map<Key, Val>> {
    void clear( std::map<Key, Val> &container ) const {
        container.clear();
    }
    bool insert( std::map<Key, Val> &container, const std::pair<Key, Val> &data ) const {
        // emplace can fail if the key already exists
        if( !container.emplace( data ).second ) {
            debugmsg( "Insert of <%s, %s> failed, key already exists",
                      data_string( data.first ), data_string( data.second ) );
            return false;
        }
        return true;
    }
    bool relative( std::map<Key, Val> &container, const std::pair<Key, Val> &data ) const {
        if constexpr( !supports_relative<Val>::value ) {
            debugmsg( "relative not supported by type %s", demangle( typeid( Val ).name() ) );
            return false;
        } else {
            const auto iter = container.find( data.first );
            if( iter == container.end() ) {
                debugmsg( "No %s to perform relative of %s on",
                          data_string( data.first ),  data_string( data.second ) );
                return false;
            }
            iter->second += data.second;
        }
        return true;
    }
    bool erase( std::map<Key, Val> &container, const std::pair<Key, Val> &data ) const {
        const auto iter = container.find( data.first );
        if( iter != container.end() ) {
            container.erase( iter );
        } else {
            debugmsg( "Did not remove <%s, %s> in delete", data_string( data.first ),
                      data_string( data.second ) );
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};

template<typename Key, typename Val>
struct handler<std::unordered_map<Key, Val>> {
    void clear( std::unordered_map<Key, Val> &container ) const {
        container.clear();
    }
    bool insert( std::unordered_map<Key, Val> &container, const std::pair<Key, Val> &data ) const {
        // emplace can fail if the key already exists
        if( !container.emplace( data ).second ) {
            debugmsg( "Insert of <%s, %s> failed, key already exists",
                      data_string( data.first ), data_string( data.second ) );
            return false;
        }
        return true;
    }
    bool relative( std::unordered_map<Key, Val> &container, const std::pair<Key, Val> &data ) const {
        if constexpr( !supports_relative<Val>::value ) {
            debugmsg( "relative not supported by type %s", demangle( typeid( Val ).name() ) );
            return false;
        } else {
            const auto iter = container.find( data.first );
            if( iter == container.end() ) {
                debugmsg( "No %s to perform relative of %s on",
                          data_string( data.first ),  data_string( data.second ) );
                return false;
            }
            iter->second += data.second;
        }
        return true;
    }
    bool erase( std::unordered_map<Key, Val> &container, const std::pair<Key, Val> &data ) const {
        const auto iter = container.find( data.first );
        if( iter != container.end() ) {
            container.erase( iter );
        } else {
            debugmsg( "Did not remove <%s, %s> in delete", data_string( data.first ),
                      data_string( data.second ) );
            return false;
        }
        return true;
    }
    static constexpr bool is_container = true;
};
} // namespace reader_detail

template<typename T, typename = void>
struct T_has_do_extend : std::false_type {};

template<typename T>
struct T_has_do_extend<T, std::void_t<decltype( &T::do_extend )>> : std::true_type {};

template<typename T, typename = void>
struct T_has_do_delete : std::false_type {};

template<typename T>
struct T_has_do_delete<T, std::void_t<decltype( &T::do_delete )>> : std::true_type {};

#endif // CATA_SRC_GENERIC_FACTORY_CONTAINER_HANDLERS_H
