#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_COMMON_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_COMMON_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform::content_detail
{

enum class handle_lifecycle : int { building, committed, discarded };
enum class definition_operation : int { add, replace, edit, extend, upsert };

struct owner_token {
    std::string mod_id;
    std::size_t generation = 0;
    handle_lifecycle lifecycle = handle_lifecycle::building;
};

/** Verify that a Lua table is a dense 1..N array within [minimum, maximum]. */
inline std::size_t require_dense_array(
    const sol::table &values,
    const std::string_view description,
    const std::size_t minimum,
    const std::size_t maximum = std::numeric_limits<std::size_t>::max() )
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

inline bool fits_native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

template<typename Definition, typename = void>
struct has_registered_flag : std::false_type {};

template<typename Definition>
struct has_registered_flag<Definition, std::void_t<decltype( std::declval<const Definition &>().registered )>>
    : std::true_type {};

template<typename Definition>
void require_building_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &definition, const std::string_view kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( kind ) +
                                  " handle is no longer building" );
    }
    if constexpr( has_registered_flag<Definition>::value ) {
        if( definition.registered ) {
            throw std::runtime_error( std::string( kind ) +
                                      " definition is already registered" );
        }
    } else {
        static_cast<void>( definition );
    }
}

template<typename Definition>
void require_readable_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &definition, const std::string_view kind )
{
    if( !token || token->lifecycle == handle_lifecycle::discarded ) {
        throw std::runtime_error( std::string( kind ) +
                                  " handle is no longer readable" );
    }
    static_cast<void>( definition );
}

template<typename Definition>
struct catalog_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<Definition> definition;
};

template<typename Registration>
bool registration_id_exists( const std::vector<Registration> &entries,
                             const std::string_view id )
{
    return std::any_of( entries.begin(), entries.end(), [id]( const Registration & entry ) {
        return entry.definition && entry.definition->id == id;
    } );
}

inline const char *operation_name( const definition_operation operation )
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

inline void hash_part( std::uint64_t &state, const std::string_view value )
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

inline void hash_authored_text( std::uint64_t &state, const detail::authored_text &text,
                                const bool include_plural = false )
{
    hash_part( state, text.raw );
    hash_part( state, text.translated ? "localized" : "literal" );
    if( text.translated ) {
        if( include_plural ) {
            hash_part( state, text.translated->plural ? "plural" : "singular" );
            if( text.translated->plural ) {
                hash_part( state, *text.translated->plural );
            }
        }
        hash_part( state, text.translated->context ? "context" : "no_context" );
        if( text.translated->context ) {
            hash_part( state, *text.translated->context );
        }
    }
}

/** Restore a generic_factory<T>-like registry from its reverse undo journal. */
template<typename Factory, typename UndoVec>
void restore_factory_undo( Factory &factory, UndoVec &undo )
{
    for( auto it = undo.rbegin(); it != undo.rend(); ++it ) {
        if( it->second ) {
            factory.restore( *it->second );
        } else {
            factory.erase( it->first );
        }
    }
    undo.clear();
}

/** Restore a set/erase registry from its reverse undo journal. */
template<typename UndoVec, typename SetFn, typename EraseFn>
void restore_registry_undo( UndoVec &undo, SetFn set_fn, EraseFn erase_fn )
{
    for( auto it = undo.rbegin(); it != undo.rend(); ++it ) {
        if( it->second ) {
            set_fn( *it->second );
        } else {
            erase_fn( it->first );
        }
    }
    undo.clear();
}

/** Clone the latest staged definition with `id` for `edit_*` builders. */
template<typename Registrations>
auto clone_staged_for_edit( const std::string &id, const Registrations &registrations,
                            const std::shared_ptr<owner_token> &token, const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const auto found = std::find_if( registrations.rbegin(), registrations.rend(),
    [&id]( const auto & entry ) {
        return entry.definition->id == id;
    } );
    if( found == registrations.rend() ) {
        throw std::runtime_error( std::string( "edit_" ) + kind +
                                  " requires a definition staged earlier by this Mod" );
    }
    auto definition = std::make_shared < std::decay_t < decltype( *found->definition ) >> (
                          *found->definition );
    definition->registered = false;
    return definition;
}

/** Register or replace a catalog definition handle into a staged registration list. */
template<typename Handle, typename Registrations>
void register_catalog_handle( const Handle &handle, Registrations &registrations,
                              const std::shared_ptr<owner_token> &token,
                              const definition_operation operation, const char *kind )
{
    if( handle.token != token ) {
        throw std::runtime_error( std::string( "cannot register a " ) + kind +
                                  " definition owned by another Mod" );
    }
    require_building_handle( handle.token, *handle.definition, kind );
    handle.definition->registered = true;
    if( operation == definition_operation::edit ) {
        const auto target = std::find_if( registrations.rbegin(), registrations.rend(),
        [&handle]( const auto & entry ) {
            return entry.definition->id == handle.definition->id;
        } );
        if( target == registrations.rend() ) {
            handle.definition->registered = false;
            throw std::runtime_error( std::string( "edit requires a " ) + kind +
                                      " staged earlier by this Mod" );
        }
        target->definition = handle.definition;
        return;
    }
    registrations.push_back( { operation, handle.definition } );
}

} // namespace cata::lua_platform::content_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_COMMON_H
