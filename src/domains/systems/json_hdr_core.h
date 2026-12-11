#pragma once
#ifndef CATA_SRC_JSON_HDR_CORE_H
#define CATA_SRC_JSON_HDR_CORE_H

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/colony.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/json_error.h"
#include "domains/systems/int_id.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/string_id.h"

/* Cataclysm-DDA homegrown JSON tools
 * copyright CC-BY-SA-3.0 2013 CleverRaven
 *
 * Consists of four JSON manipulation tools:
 * TextJsonIn - for low-level parsing of an input JSON stream
 * JsonOut - for outputting JSON
 * TextJsonObject - convenience-wrapper for reading JSON objects from a TextJsonIn
 * TextJsonArray - convenience-wrapper for reading JSON arrays from a TextJsonIn
 *
 * Further documentation can be found below.
 */

template<typename E>
class enum_bitset;
class TextJsonArray;
class TextJsonIn;
class TextJsonObject;
class TextJsonValue;
class item;
#ifndef CATA_ITEM_SAME_FOR_RLE_DECLARED
#define CATA_ITEM_SAME_FOR_RLE_DECLARED
namespace ccb::domains::items
{
bool same_for_rle( const item &item_self, const item &rhs );
} // namespace ccb::domains::items
#endif

// Traits class to distinguish sequences which are string like from others
template< class, class = void >
struct is_string_like : std::false_type { };
template< class T >
struct is_string_like<T, std::void_t<decltype( std::declval<T &>().substr() )>> :
std::true_type { };

template<typename T, typename Enable = void>
struct key_from_json_string {
    static constexpr bool valid = false;
};

template<>
struct key_from_json_string<std::string, void> {
    static constexpr bool valid = true;
    std::string operator()( const std::string &s ) {
        return s;
    }
};

template<typename T>
struct key_from_json_string<string_id<T>, void> {
    static constexpr bool valid = true;
    string_id<T> operator()( const std::string &s ) {
        return string_id<T>( s );
    }
};

template<typename T>
struct key_from_json_string<int_id<T>, void> {
    static constexpr bool valid = true;
    int_id<T> operator()( const std::string &s ) {
        return int_id<T>( s );
    }
};

template<typename Enum>
struct key_from_json_string<Enum, std::enable_if_t<std::is_enum_v<Enum>>> {
    static constexpr bool valid = true;
    Enum operator()( const std::string &s ) {
        return io::string_to_enum<Enum>( s );
    }
};

template<typename T>
struct key_from_json_string<T, std::void_t<decltype( std::declval<T &>().to_string_writable() )>> {
    static constexpr bool valid = true;
    T operator()( const std::string &s ) {
        return T::from_string( s );
    }
};

struct number_sci_notation {
    bool negative = false;
    // AKA the significand
    uint64_t number = 0;
    // AKA the order of magnitude
    int64_t exp = 0;
};

struct json_source_location {
    shared_ptr_fast<std::string> path;
    int offset = 0;
};

// careful when deleting values from this enum; they're used outside cdda code (in formatter tools)
// please make sure to update or file an issue that an update is needed for:
// * in CDDA repository; tools/format_emscripten/shell.html
// * VS Code extension; https://github.com/cdda-toys/cdda-json-formatter-vscode-extension/issues/
enum class json_error_output_colors_t : int32_t {
    unset = 0,        // default value, will print a warning
    no_colors = 1,    // use when error output is a redirected pipe
    color_tags = 2,   // use when debugmsg will handle the errors in either SDL or curses mode
    ansi_escapes = 3, // use when error output will end up in stdout: in tooling, formatters or CI
};

extern json_error_output_colors_t json_error_output_colors;

class TextJsonValue
{
    private:
        TextJsonIn &jsin_;
        int pos_;

        TextJsonIn &seek() const;

    public:
        TextJsonValue( TextJsonIn &jsin, int pos ) : jsin_( jsin ), pos_( pos ) { }

        // NOLINTNEXTLINE(google-explicit-constructor)
        operator std::string() const;
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator int() const;
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator bool() const;
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator double() const;
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator TextJsonObject() const;
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator TextJsonArray() const;
        template<typename T>
        bool read( T &t, bool throw_on_error = false ) const;

        bool test_string() const;
        bool test_int() const;
        bool test_bool() const;
        bool test_float() const;
        bool test_object() const;
        bool test_array() const;
        bool test_null() const;

        std::string get_string() const;
        int get_int() const;
        bool get_bool() const;
        double get_float() const;
        TextJsonObject get_object() const;
        TextJsonArray get_array() const;
        // Consumes null value in the underlying JsonIn.
        void get_null() const;

        [[noreturn]] void string_error( const std::string &err ) const;
        [[noreturn]] void string_error( int offset, const std::string &err ) const;
        [[noreturn]] void throw_error( const std::string &err ) const;
        [[noreturn]] void throw_error( int offset, const std::string &err ) const;
        [[noreturn]] void throw_error_after( const std::string &err ) const;
};


#endif // CATA_SRC_JSON_HDR_CORE_H
