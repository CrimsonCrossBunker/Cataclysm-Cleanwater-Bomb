#pragma once
#ifndef CATA_SRC_GENERIC_FACTORY_HDR_SPECIALIZED_READERS_H
#define CATA_SRC_GENERIC_FACTORY_HDR_SPECIALIZED_READERS_H

#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/demangle.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory_hdr_readers.h" // IWYU pragma: export
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/string_id.h"
#include "domains/systems/units.h"

class quantity;

/**
 * This reader is for any object that can be read from a JsonValue,
 * but does not otherwise need special handling in a reader.
 * This enables using extend/delete for arbitrary types without a specialized reader,
 * by implementing a deserialize function for the type and using this reader.
 * The type must be constructible with no arguments, and may need to implement some operators,
 * depending on the underlying container. (e.g. vector requires operator==() for the handler above)
 */
template<typename T>
class json_read_reader : public generic_typed_reader<json_read_reader<T>>
{
public:
    static constexpr bool read_objects = true;

    T get_next( const JsonValue &jv ) const {
        T ret;
        if( !jv.read( ret ) ) {
            jv.throw_error( string_format( "Couldn't read %s", demangle( typeid( T ).name() ) ) );
        }
        return ret;
    }

    bool do_extend( const JsonObject &jo, const std::string_view name, T &member ) const {
        if( !jo.has_member( name ) ) {
            return false;
        }
        if constexpr( supports_extend_handler<T>::value ) {
            return member.handle_extend( jo.get_member( name ) );
        } else {
            jo.throw_error( string_format( "%s (type %s) does not implement handle_extend", name,
                                           demangle( typeid( T ).name() ) ) );
        }
        return false;
    }

    bool do_delete( const JsonObject &jo, const std::string_view name, T &member ) const {
        if( !jo.has_member( name ) ) {
            return false;
        }
        if constexpr( supports_delete_handler<T>::value ) {
            return member.handle_delete( jo.get_member( name ) );
        } else {
            jo.throw_error( string_format( "%s (type %s) does not implement handle_delete", name,
                                           demangle( typeid( T ).name() ) ) );
        }
        return false;
    }
};

/**
 * Converts the JSON string to some type that must be construable from a `std::string`,
 * e.g. @ref string_id.
 * Example:
 * \code
 *   std::set<string_id<Foo>> set;
 *   mandatory( jo, was_loaded, "set", set, auto_flags_reader<string_id<Foo>>{} );
 *   // It also works for containers of simple strings:
 *   std::set<std::string> set2;
 *   mandatory( jo, was_loaded, "set2", set2, auto_flags_reader<>{} );
 * \endcode
 */
template<typename FlagType = std::string>
class auto_flags_reader : public generic_typed_reader<auto_flags_reader<FlagType>>
{
public:
    FlagType get_next( std::string &&str ) const {
        return FlagType( std::move( str ) );
    }
};

using string_reader = auto_flags_reader<>;

class volume_reader : public generic_typed_reader<volume_reader>
{
    public:
        units::volume get_next( const JsonValue &jv ) const {
            return read_from_json_string<units::volume>( jv, units::volume_units );
        }
};

class mass_reader : public generic_typed_reader<mass_reader>
{
    public:
        units::mass get_next( const JsonValue &jv ) const {
            return read_from_json_string<units::mass>( jv, units::mass_units );
        }
};

class money_reader : public generic_typed_reader<money_reader>
{
    public:
        units::money get_next( const JsonValue &jv ) const {
            return read_from_json_string<units::money>( jv, units::money_units );
        }
};

/**
 * Uses a map (unordered or standard) to convert strings from JSON to some other type
 * (the mapped type of the map: `C::mapped_type`). It works for all mapped types, not just enums.
 *
 * One can use this if the member is `std::set<some_enum>` or `some_enum` and a
 * map `std::map<std::string, some_enum>` with all the value enumeration values exists.
 *
 * The class can be conveniently instantiated for a given map `mapping` using
 * the helper function @ref make_flag_reader (see below).
 * The flag type (@ref flag_type) is used when the input contains invalid flags
 * (a string that is not contained in the map). It should sound something like
 * "my-enum-type".
 */
template<typename T>
class typed_flag_reader : public generic_typed_reader<typed_flag_reader<T>>
{
private:
    using map_t = std::unordered_map<std::string, T>;

    const map_t &flag_map;
    const std::string flag_type;

public:
    typed_flag_reader( const map_t &flag_map, const std::string_view flag_type )
        : flag_map( flag_map )
        , flag_type( flag_type ) {
    }

    explicit typed_flag_reader( const std::string_view flag_type )
        : flag_map( io::get_enum_lookup_map<T>() )
        , flag_type( flag_type ) {
    }

    T get_next( const JsonValue &jv ) const {
        const std::string flag = jv;
        const auto iter = flag_map.find( flag );

        if( iter == flag_map.cend() ) {
            jv.throw_error( string_format( "invalid %s: \"%s\"", flag_type, flag ) );
        }

        return iter->second;
    }
};

template<typename T>
typed_flag_reader<T> make_flag_reader( const std::unordered_map<std::string, T> &m,
                                       const std::string_view e )
{
    return typed_flag_reader<T>( m, e );
}

/**
 * Uses @ref io::string_to_enum to convert the string from JSON to a C++ enum.
 */
template<typename E>
class enum_flags_reader : public generic_typed_reader<enum_flags_reader<E>>
{
private:
    const std::string flag_type;

public:
    explicit enum_flags_reader( const std::string &flag_type ) : flag_type( flag_type ) {
    }

    E get_next( const JsonValue &jv ) const {
        const std::string flag = jv.get_string();
        try {
            return io::string_to_enum<E>( flag );
        } catch( const io::InvalidEnumString & ) {
            jv.throw_error( string_format( "invalid %s: \"%s\"", flag_type, flag ) );
            throw; // ^^ throws already
        }
    }
};

/**
 * Loads string_id from JSON
 */
template<typename T>
class string_id_reader : public generic_typed_reader<string_id_reader<T>>
{
public:
    string_id<T> get_next( std::string &&str ) const {
        return string_id<T>( std::move( str ) );
    }
};

/**
 * Loads std::pair of [K = string_id, V = int/float] values from JSON -- usually into an std::map
 * It can load either an array, an object, or a single value
 * Accepted formats for elements in an array:
 * 1. A named key/value pair object: "addiction_type": [ { "addiction": "caffeine", "potential": 3 } ]
 * 2. A key/value pair array: "addiction_type": [ [ "caffeine", 3 ] ]
 * 3. A single value: "addiction_type": [ "caffeine" ]
 * For an object, only the following format is supported
 * 4. "addiction_type": { "caffeine": 3, "alcohol": 2 }
 * A single value can be provided as follows:
 * 5. "addiction_type": "caffeine"
 * For single values, weights are assigned default_weight
 */
// TODO: format 1 is quite gross, and just accepts arbitrary keys. The only way it works is by limiting
// the types of V, which is unfortunate
template<typename K, typename V>
class weighted_string_id_reader : public generic_typed_reader<weighted_string_id_reader<K, V>>
{
public:
    static constexpr bool read_objects = true;

    std::optional<V> default_weight;
    explicit weighted_string_id_reader( std::optional<V> default_weight ) : default_weight(
            default_weight ) {};

    std::pair<K, V> get_next( const JsonValue &val ) const {
        if( const JsonMember *jm = val.as_json_member() ) {
            return std::pair<K, V>( jm->name(), static_cast<V>( val.get_float() ) );
        } else if( val.test_object() ) {
            JsonObject inline_pair = val.get_object();
            if( !( ( inline_pair.size() == 1 && default_weight.has_value() ) || inline_pair.size() == 2 ) ) {
                inline_pair.throw_error( "weighted_string_id_reader failed to read object" );
            }
            K pair_key;
            V pair_val = default_weight.value_or( V() );
            for( JsonMember mem : inline_pair ) {
                if( mem.test_string() ) {
                    pair_key = K( std::move( mem.get_string() ) );
                } else if( mem.test_float() ) {
                    pair_val = static_cast<V>( mem.get_float() );
                } else {
                    inline_pair.throw_error( "weighted_string_id_reader found unexpected value in object" );
                }
            }
            return std::pair<K, V>( pair_key, pair_val );
        } else if( val.test_array() ) {
            JsonArray arr = val.get_array();
            if( arr.size() != 2 ) {
                arr.throw_error( "weighted_string_id_reader read array without exactly two entries" );
            }
            return std::pair<K, V>(
                       K( std::move( arr[0].get_string() ) ),
                       static_cast<V>( arr[1].get_float() ) );
        } else if( default_weight.has_value() ) {
            if( val.test_string() ) {
                return std::pair<K, V>(
                           K( std::move( val.get_string() ) ), *default_weight );
            }
            val.throw_error( "weighted_string_id_reader provided with invalid string_id" );
        } else {
            val.throw_error( "weighted_string_id_reader requires two entries" );
        }
    }
};

// For loading pairs from a JSON object. { "a1": b1, "a2": b2 }, etc
// Only supports JSON objects! Json objects are not ordered, so if you're using something where
// the order matters, use pair_reader.
template<typename K, typename V>
class generic_map_reader : public generic_typed_reader<generic_map_reader<K, V>>
{
public:
    static constexpr bool read_objects = true;

    static_assert( key_from_json_string<K>::valid, "Type K must have a known conversion from string" );

    std::pair<K, V> get_next( const JsonValue &jv ) const {
        const JsonMember *jm = jv.as_json_member();
        if( jm == nullptr ) {
            jv.throw_error( "not part of a JsonObject" );
        }
        K key = key_from_json_string<K>()( jm->name() );
        V value;
        jv.read( value, true );
        return std::pair<K, V>( key, value );
    }
};

// Supports three formats:
// 1. [ a, b ]
// 2. { "a": b }, if there exists a key_from_json_string specialization for a
// 3. a, if T = U and a is not represented in JSON as an array or object (iff the object format is valid)
// This would load [ "a", [ "b", "c" ], { "d": "e" } ] into three pairs:
// ("a", "a"), ("b", "c"), ("d", "e")
//
// If you only need format 1, you can also use json_read_reader<std::pair<T, U>>
//
// TODO: constructor argument to enable/disable the shorthand format?
template<typename T, typename U = T>
class pair_reader : public generic_typed_reader<pair_reader<T, U>>
{
public:
    std::pair<T, U> get_next( const JsonValue &jv ) const {
        // elements of the pair to return
        T a;
        U b;
        // [ a, b ]
        if( jv.test_array() ) {
            JsonArray ja = jv.get_array();
            if( ja.size() != 2 ) {
                ja.throw_error( "Must have 2 elements" );
            }
            ja[0].read( a, true );
            ja[1].read( b, true );
            return std::make_pair( a, b );
        }
        // { "a": b }
        if constexpr( key_from_json_string<T>::valid ) {
            if( jv.test_object() ) {
                JsonObject jo = jv.get_object();
                if( jo.size() != 1 ) {
                    jo.throw_error( "bad object pair, has too many elements" );
                }
                // gross - we need to get the name of the member, this just unwraps it
                for( JsonMember jm : jo ) {
                    a = key_from_json_string<T>()( jm.name() );
                    jm.read( b, true );
                    return std::make_pair( a, b );
                }
            }
        }
        // shorthand for a = b
        if constexpr( std::is_same_v<T, U> ) {
            jv.read( a, true );
            b = a;
            return std::make_pair( a, b );
        }
        jv.throw_error( "bad pair" );
        return std::make_pair( a, b );
    }
};

// Loads pairs as objects { key1: t1, key2: t2 }, or just t1, which uses the default for the value of t2
// e.g. named_pair_reader<string, int>( "a", "b", 3 ) loads
// [ "1", { "a": "3", "b": 4 } ] -> ("1", 3), ("3", 4)
template<typename T1, typename T2>
class named_pair_reader : public generic_typed_reader<named_pair_reader<T1, T2>>
{
public:
    std::string_view key1;
    std::string_view key2;
    T2 default_value2;

    named_pair_reader( std::string_view _key1, std::string_view _key2,
                       T2 _default = T2() ) : key1( _key1 ), key2( _key2 ), default_value2( _default ) {
        cata_assert( !key1.empty() );
        cata_assert( !key2.empty() );
        cata_assert( key1 != key2 );
    }

    std::pair<T1, T2> get_next( const JsonValue &jv ) const {
        std::pair<T1, T2> ret;
        if( jv.test_object() ) {
            JsonObject jo = jv.get_object();
            jo.read( key1, ret.first, true );
            jo.read( key2, ret.second, true );
            return ret;
        }
        // TODO: support pair format? Forward to pair_reader<T1, T2>?
        if( jv.test_array() ) {
            jv.throw_error( "invalid format" );
        }
        jv.read( ret.first, true );
        ret.second = default_value2;
        return ret;
    }
};

class nc_color;
class nc_color_reader : public generic_typed_reader<nc_color_reader>
{
    public:
        nc_color get_next( const JsonValue &jv ) const;
};

template<typename T>
static T bound_check( T low, T high, const JsonValue &jv, T read_value )
{
    if( read_value < low ) {
        jv.throw_error( string_format( "value below bound_reader's defined low bound" ) );
        return low;
    } else if( read_value > high ) {
        jv.throw_error( string_format( "value above bound_reader's defined high bound" ) );
        return high;
    }
    return read_value;
}

template<typename T, typename = std::void_t<>>
struct supports_units : std::false_type {};

template<typename T>
struct supports_units < T, std::void_t < decltype( std::is_base_of<quantity, T>() )
                        >> : std::true_type {};

template<typename T, typename = std::void_t<>>
struct supports_time : std::false_type {};

template<typename T>
struct supports_time < T, std::void_t < decltype( std::is_base_of<time_duration, T>() )
                                        >> : std::true_type {};

template<typename T, typename = std::void_t<>>
struct supports_primitives : std::false_type {};

template<typename T>
struct supports_primitives < T, std::void_t < decltype( std::is_arithmetic_v<T> )
                             >> : std::true_type {};

/**
 * Throws an error if a single read value is outside those bounds,
 * then clamps that read value between low and, if included, high.
 *
 * bound_reader should not be used alone -- use an extending class
 *
 * TO-DO: handle proportional bounds?
 */
template <typename T>
class bound_reader : public generic_typed_reader<bound_reader<T>>
{
public:
    T low;
    T high;

    bound_reader() = default;
    //override relative handling from generic_typed_reader: check bounds for (original + relative) value
    bool do_relative( const JsonObject &jo, const std::string_view name, T &member ) const {
        if( jo.has_object( "relative" ) ) {
            JsonObject relative = jo.get_object( "relative" );
            relative.allow_omitted_members();
            // This needs to happen here, otherwise we get unvisited members
            if( !relative.has_member( name ) ) {
                return false;
            }
            JsonValue jv = relative.get_member( name );
            T adder = read( jv );
            member += adder;
            //note: passes copy of parameter and then assigns the result to the parameter
            member = bound_check( low, high, jv, member );
            return true;
        }
        return false;
    }

    //reads value as usual for type (i.e. without bound check)
    T read( const JsonValue &jv ) const {
        T read_member;
        if( !jv.read( read_member ) ) {
            jv.throw_error( "bound_reader failed to read value" );
        }
        return read_member;
    }

    T get_next( const JsonValue &jv ) const {
        return bound_check<T>( low, high, jv, read( jv ) );
    }
};

//bound_reader for primitive numbers
template<typename T, std::enable_if_t<supports_primitives<T>::value >* = nullptr >
class numeric_bound_reader : public bound_reader<T>
{
public:
    explicit numeric_bound_reader( T low = std::numeric_limits<T>::lowest(),
                                   T high = std::numeric_limits<T>::max() ) {
        bound_reader<T>::low = low;
        bound_reader<T>::high = high;
    };
};

//bound_reader for units:: namespace
template<typename T, std::enable_if_t<supports_units<T>::value >* = nullptr >
class units_bound_reader : public bound_reader<T>
{
public:
    explicit units_bound_reader( T low = T::min(), T high = T::max() ) {
        bound_reader<T>::low = low;
        bound_reader<T>::high = high;
    };
};

//bound_reader for time_duration, which is not a units::
template <typename T = time_duration, std::enable_if_t<supports_time<T>::value >* = nullptr >
class time_bound_reader : public bound_reader<T>
{
public:
    explicit time_bound_reader( T low = 0_seconds,
                                T high = calendar::INDEFINITELY_LONG_DURATION ) {
        bound_reader<T>::low = low;
        bound_reader<T>::high = high;
    };
};

struct percentile_reader : public generic_typed_reader<percentile_reader> {
    double lower;
    double upper;

    explicit percentile_reader( double l = std::numeric_limits<double>::max(),
                                double h = std::numeric_limits<double>::max() ) : lower( l ), upper( h ) {}

    double get_next( const JsonValue &jv ) const {
        double ret = jv.get_float() / 100.0;
        return bound_check( lower, upper, jv, ret );
    }
};

struct weakpoints;

struct weakpoints_reader : generic_typed_reader<weakpoints_reader> {
    static constexpr bool check_extend_delete_copy_from = false;

    std::set<std::string> &deleted;

    explicit weakpoints_reader( std::set<std::string> &del ) : deleted( del ) {}

    weakpoints get_next( const JsonValue &jv ) const;
    bool do_extend( const JsonObject &jo, std::string_view name, weakpoints &member ) const;
    bool do_delete( const JsonObject &jo, std::string_view name, weakpoints &member ) const;
};

/**
 * Only for external use in legacy code where migrating to `class translation`
 * is impractical. For new code load with `class translation` instead.
 */
class text_style_check_reader : public generic_typed_reader<text_style_check_reader>
{
    public:
        enum class allow_object : int {
            no,
            yes,
        };

        explicit text_style_check_reader( allow_object object_allowed = allow_object::yes );

        std::string get_next( const JsonValue &jv ) const;

    private:
        allow_object object_allowed;
};

struct time_duration_as_moves_reader : public generic_typed_reader<time_duration_as_moves_reader> {
    int64_t get_next( const JsonValue &jv ) const {
        time_duration ret;
        jv.read( ret );
        return to_moves<int64_t>( ret );
    }
};

class activity_level_reader : public generic_typed_reader<activity_level_reader>
{
    public:
        float get_next( const JsonValue &jv ) const;
};

#endif // CATA_SRC_GENERIC_FACTORY_HDR_SPECIALIZED_READERS_H
