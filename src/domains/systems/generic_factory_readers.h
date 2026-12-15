#pragma once
#ifndef CATA_SRC_GENERIC_FACTORY_READERS_H
#define CATA_SRC_GENERIC_FACTORY_READERS_H

#include <string_view>
#include <type_traits>
#include <typeinfo>

#include "domains/systems/debug.h"
#include "domains/systems/demangle.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory_container_handlers.h" // IWYU pragma: export
#include "domains/systems/generic_factory_loaders.h" // IWYU pragma: export
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"

/**
 * Base class for reading generic objects from JSON.
 * It can load members being certain containers or being a single value.
 * The function get_next() needs to be implemented to read and convert the data from JSON.
 * It uses the curiously recurring template pattern, you have to derive your new class
 * `MyReader` from `generic_typed_reader<MyReader>` and implement `get_next` and
 * optionally `erase_next`.
 * Most function calls here are done on a `Derived`, which means it can "override" them.
 * This even allows changing their signature and return type.
 *
 * - If the object is new (`was_loaded` is `false`), only the given JSON member is read
 *   and assigned, overriding any existing content of it.
 * - If the object is not new and the member exists, it is read and assigned as well.
 * - If the object is not new and the member does not exists, two further members are examined:
 *   entries from `"extend"` are added to the set and entries from `"delete"`
 *   are removed. This only works if the member is actually a container, not just a single value.
 *
 * Example:
 * The JSON `{ "f": ["a","b","c"] }` would be loaded as the set `{"a","b","c"}`.
 * Loading the set again from the JSON `{ "delete": { "f": ["c","x"] }, "extend": { "f": ["h"] } }`
 * would add the "h" flag and removes the "c" and the "x" flag, resulting in `{"a","b","h"}`.
 *
 * @tparam Derived The class that inherits from this. It must implement the following:
 *   - `Foo get_next( V ) const`: reads the next value from JSON, converts it into some
 *      type `Foo` and returns it. The returned value is assigned to the loaded member (see reader
 *      interface above), or is inserted into the member (if it's a container). The type `Foo` must
 *      be compatible with those uses (read: it should be the same type). V is a type convertible from
 *      JsonValue.
 *   - (optional) `erase_next( V v, C &container ) const`, the default implementation here
 *      reads a value from JSON via `get_next` and removes the matching value in the container.
 *      The value in the container must match *exactly*. You may override this function to allow
 *      a different matching algorithm, e.g. reading a simple id from JSON and remove entries with
 *      the same id from the container. V is a value convertible from JsonValue.
 */
template<typename Derived>
class generic_typed_reader
{
public:
    static constexpr bool read_objects = false;
    static constexpr bool check_extend_delete_copy_from = true;

    template<typename C, typename Fn>
    // I tried using a member function pointer and couldn't work it out
    void apply_all_values( JsonValue &jv, C &container, Fn apply ) const {
        if constexpr( Derived::read_objects ) {
            if( jv.test_array() ) {
                for( JsonValue jav : jv.get_array() ) {
                    apply( jav, container );
                }
            } else if( jv.test_object() ) {
                for( JsonMember jam : jv.get_object() ) {
                    apply( jam, container );
                }
            } else {
                apply( jv, container );
            }
        } else {
            if( jv.test_array() ) {
                for( JsonValue jav : jv.get_array() ) {
                    apply( jav, container );
                }
            } else {
                apply( jv, container );
            }
        }
    }

    // We allow either a single value or an array of values. Note that this will not work
    // correctly if the thing we load from JSON is itself an array.
    template<typename C>
    void insert_values_from( const JsonObject &jo, const std::string_view member_name,
                             C &container ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        if( !jo.has_member( member_name ) ) {
            return;
        }
        JsonValue jv = jo.get_member( member_name );
        apply_all_values( jv, container, [&derived]( JsonValue & val, C & container ) {
            derived.insert_next( val, container );
        } );
    }

    template<typename C>
    void insert_next( JsonValue &jv, C &container ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        if( !reader_detail::handler<C>().insert( container, derived.get_next( jv ) ) ) {
            jv.throw_error( "insert failed" );
        }
    }

    template<typename C>
    void erase_values_from( const JsonObject &jo, const std::string_view member_name,
                            C &container ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        if( !jo.has_member( member_name ) ) {
            return;
        }
        JsonValue jv = jo.get_member( member_name );
        apply_all_values( jv, container, [&derived]( JsonValue & val, C & container ) {
            derived.erase_next( val, container );
        } );
    }
    template<typename C>
    void erase_next( JsonValue &jv, C &container ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        if( !reader_detail::handler<C>().erase( container, derived.get_next( jv ) ) ) {
            jv.throw_error( "no value to delete" );
        }
    }
    template<typename C>
    void relative_values_from( const JsonObject &jo, const std::string_view member_name,
                               C &container ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        if( !jo.has_member( member_name ) ) {
            return;
        }
        JsonValue jv = jo.get_member( member_name );
        apply_all_values( jv, container, [&derived]( JsonValue & val, C & container ) {
            derived.relative_next( val, container );
        } );
    }
    template<typename C>
    void relative_next( JsonValue &jv, C &container ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        if( !reader_detail::handler<C>().relative( container, derived.get_next( jv ) ) ) {
            jv.throw_error( "relative not supported or no value to modify" );
        }
    }

    /**
     * Implements the reader interface, handles members that are containers of flags.
     * The functions forwards the actual changes to assign(), insert()
     * and erase(), which are specialized for various container types.
     * The `enable_if` is here to prevent the compiler from considering it
     * when called on a simple data member, the other `operator()` will be used.
     */
    template<typename C, std::enable_if_t<reader_detail::handler<C>::is_container, int> = 0>
    bool operator()( const JsonObject &jo, const std::string_view member_name,
                     C &container, bool was_loaded ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        // If you get an error about "incomplete type 'struct reader_detail::handler...",
        // you have to implement a specialization of your container type, so above for
        // existing specializations in namespace reader_detail.
        if( jo.has_member( member_name ) ) {
            reader_detail::handler<C>().clear( container );
            derived.insert_values_from( jo, member_name, container );
            return true;
        } else if( !was_loaded ) {
            warn_disabled_feature( jo, "relative", member_name, "no copy-from" );
            warn_disabled_feature( jo, "proportional", member_name, "no copy-from" );
            warn_disabled_feature( jo, "extend", member_name, "no copy-from" );
            warn_disabled_feature( jo, "delete", member_name, "no copy-from" );
            return false;
        } else {
            warn_disabled_feature( jo, "proportional", member_name, "not implemented" );
            if( jo.has_object( "relative" ) ) {
                JsonObject tmp = jo.get_object( "relative" );
                tmp.allow_omitted_members();
                derived.relative_values_from( tmp, member_name, container );
            }
            if( jo.has_object( "extend" ) ) {
                JsonObject tmp = jo.get_object( "extend" );
                tmp.allow_omitted_members();
                derived.insert_values_from( tmp, member_name, container );
            }
            if( jo.has_object( "delete" ) ) {
                JsonObject tmp = jo.get_object( "delete" );
                tmp.allow_omitted_members();
                derived.erase_values_from( tmp, member_name, container );
            }
            return true;
        }
    }

    /*
     * These two functions are effectively handle_relative but they need to
     * use the reader, so they must be here.
     * proportional does not need these, because it's only reading a float
     * whereas these are reading values of the same type.
     */
    // Type does not support relative
    template < typename C, std::enable_if_t < !reader_detail::handler<C>::is_container,
               int > = 0,
               std::enable_if_t < !supports_relative<C>::value > * = nullptr
               >
    bool do_relative( const JsonObject &jo, const std::string_view name, C & ) const {
        if( jo.has_object( "relative" ) ) {
            JsonObject relative = jo.get_object( "relative" );
            relative.allow_omitted_members();
            if( !relative.has_member( name ) ) {
                return false;
            }
            debugmsg( "Member %s of type %s does not support relative",
                      name, demangle( typeid( C ).name() ) );
        }
        return false;
    }

    // Type supports relative
    template < typename C, std::enable_if_t < !reader_detail::handler<C>::is_container,
               int > = 0, std::enable_if_t<supports_relative<C>::value> * = nullptr >
    bool do_relative( const JsonObject &jo, const std::string_view name, C &member ) const {
        if( jo.has_object( "relative" ) ) {
            JsonObject relative = jo.get_object( "relative" );
            relative.allow_omitted_members();
            const Derived &derived = static_cast<const Derived &>( *this );
            // This needs to happen here, otherwise we get unvisited members
            if( !relative.has_member( name ) ) {
                return false;
            }
            C adder = derived.get_next( relative.get_member( name ) );
            member += adder;
            return true;
        }
        return false;
    }

    // These functions enable readers for non-container types to implement extend/delete functions
    template<typename T>
    bool do_extend( const JsonObject &jo, const std::string_view name, T &member ) const {
        if( !jo.has_member( name ) ) {
            return false;
        }
        if constexpr( T_has_do_extend<Derived>::value ) {
            const Derived &derived = static_cast<const Derived &>( *this );
            return derived.do_extend( jo, name, member );
        } else {
            jo.throw_error( string_format( "%s (reader %s) does not support extend outside of a container",
                                           name, demangle( typeid( Derived ).name() ) ) );
        }
        return false;
    }

    template<typename T>
    bool do_delete( const JsonObject &jo, const std::string_view name, T &member ) const {
        if( !jo.has_member( name ) ) {
            return false;
        }
        if constexpr( T_has_do_delete<Derived>::value ) {
            const Derived &derived = static_cast<const Derived &>( *this );
            return derived.do_delete( jo, name, member );
        } else {
            jo.throw_error( string_format( "%s (reader %s) does not support delete outside of a container",
                                           name, demangle( typeid( Derived ).name() ) ) );
        }
        return false;
    }

    template<typename C>
    bool read_normal( const JsonObject &jo, const std::string_view name, C &member ) const {
        if( jo.has_member( name ) ) {
            const Derived &derived = static_cast<const Derived &>( *this );
            member = derived.get_next( jo.get_member( name ) );
            return true;
        }
        return false;
    }

    /**
     * Implements the reader interface, handles a simple data member.
     */
    // was_loaded is ignored here, if the value is not found in JSON, report to
    // the caller, which will take action on their own.
    template < typename C, std::enable_if_t < !reader_detail::handler<C>::is_container,
               int > = 0 >
    bool operator()( const JsonObject &jo, const std::string_view member_name,
                     C &member, bool was_loaded ) const {
        const Derived &derived = static_cast<const Derived &>( *this );
        // or no handler for the container
        if( !was_loaded ) {
            // this is gross, but some JSON wants to delete from things loaded by a different member on the same entity
            if( Derived::check_extend_delete_copy_from ) {
                warn_disabled_feature( jo, "extend", member_name, "no copy-from" );
                warn_disabled_feature( jo, "delete", member_name, "no copy-from" );
            }
            warn_disabled_feature( jo, "relative", member_name, "no copy-from" );
            warn_disabled_feature( jo, "proportional", member_name, "no copy-from" );
        }
        if( jo.has_object( "extend" ) ) {
            JsonObject tmp = jo.get_object( "extend" );
            tmp.allow_omitted_members();
            do_extend( tmp, member_name, member );
        }
        if( jo.has_object( "delete" ) ) {
            JsonObject tmp = jo.get_object( "delete" );
            tmp.allow_omitted_members();
            do_delete( tmp, member_name, member );
        }
        return derived.read_normal( jo, member_name, member ) ||
               // not every reader handles proportional
               handle_proportional( jo, member_name, member ) ||
               // readers can override relative handling
               derived.do_relative( jo, member_name, member );
    }
};

#endif // CATA_SRC_GENERIC_FACTORY_READERS_H
