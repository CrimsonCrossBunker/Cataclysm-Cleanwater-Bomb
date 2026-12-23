#pragma once
#ifndef CATA_SRC_JSON_OUT_H
#define CATA_SRC_JSON_OUT_H

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "domains/systems/json_core.h" // IWYU pragma: export

/* JsonOut
 * =======
 *
 * The JsonOut class provides a straightforward interface for outputting JSON.
 *
 * It wraps a std::ostream, providing methods for writing JSON data directly.
 *
 * Typical usage might be as follows:
 *
 *     JsonOut jsout(myostream);
 *     jsout.start_object();          // {
 *     jsout.member("type", "point"); // "type":"point"
 *     jsout.member("data");          // ,"data":
 *     jsout.start_array();           // [
 *     jsout.write(5)                 // 5
 *     jsout.write(9)                 // ,9
 *     jsout.end_array();             // ]
 *     jsout.end_object();            // }
 *
 * which writes {"type":"point","data":[5,9]} to myostream.
 *
 * Separators are handled automatically,
 * and the constructor also has an option for crude pretty-printing,
 * which inserts newlines and whitespace liberally, if turned on.
 *
 * Basic containers such as maps, sets and vectors,
 * can be serialized automatically by write() and member().
 */
namespace ccb::detail::json_out_sort
{

template<typename T>
struct is_string_id : std::false_type {};
template<typename T>
struct is_string_id<string_id<T>> : std::true_type {};

template<typename T>
struct is_int_id : std::false_type {};
template<typename T>
struct is_int_id<int_id<T>> : std::true_type {};

template<typename T, typename = void>
struct is_unordered_container : std::false_type {};
template<typename T>
struct is_unordered_container<T, std::void_t<typename T::hasher>> : std::true_type {};

template<typename T, typename = void>
struct has_to_string_writable : std::false_type {};
template<typename T>
struct has_to_string_writable<T, std::void_t<decltype( std::declval<const T &>().to_string_writable() )>>
            : std::true_type {};

template<typename T>
struct needs_deterministic_sort
    : std::bool_constant<is_unordered_container<T>::value ||
      is_string_id<typename T::key_type>::value ||
      is_int_id<typename T::key_type>::value> {};

template<typename K>
bool stable_key_less( const K &a, const K &b )
{
    if constexpr( is_string_id<K>::value ) {
        return a.str() < b.str();
    } else if constexpr( is_int_id<K>::value ) {
        return a.id().str() < b.id().str();
    } else if constexpr( std::is_enum_v<K> ) {
        return static_cast<std::underlying_type_t<K>>( a ) <
               static_cast<std::underlying_type_t<K>>( b );
    } else if constexpr( has_to_string_writable<K>::value ) {
        return a.to_string_writable() < b.to_string_writable();
    } else {
        return a < b;
    }
}

} // namespace ccb::detail::json_out_sort

class JsonOut
{
    private:
        std::ostream *stream = nullptr;
        std::string *direct_out = nullptr;
        bool pretty_print;
        std::vector<bool> need_wrap;
        int indent_level = 0;
        bool need_separator = false;

        void write_raw( const char *data, std::size_t len ) {
            if( len == 0 ) {
                return;
            }
            if( direct_out != nullptr ) {
                direct_out->append( data, len );
            } else {
                stream->write( data, static_cast<std::streamsize>( len ) );
            }
        }
        void write_char( char c ) {
            if( direct_out != nullptr ) {
                direct_out->push_back( c );
            } else {
                stream->put( c );
            }
        }
        void write_floating( double val );

    public:
        explicit JsonOut( std::ostream &stream, bool pretty_print = false, int depth = 0 );
        explicit JsonOut( std::string &target, bool pretty_print = false, int depth = 0 );
        JsonOut( const JsonOut & ) = delete;
        JsonOut &operator=( const JsonOut & ) = delete;

        // punctuation
        void write_indent();
        void write_separator();
        void write_member_separator();
        void write_raw_newline() {
            write_char( '\n' );
        }
        // Emit an already-encoded JSON value (object/array/scalar), managing
        // separators automatically for both stream and direct-string backends.
        void write_raw_value( std::string_view raw_json ) {
            if( need_separator ) {
                write_separator();
            }
            write_raw( raw_json.data(), raw_json.size() );
            need_separator = true;
        }
        // Fast typed tuple writers that respect pretty_print and separator state.
        void write_point_array( int x, int y );
        void write_tripoint_array( int x, int y, int z );
        void write_string_int_pair( std::string_view str, int count );
        void write_tripoint_int_pair( int x, int y, int z, int value );
        void write_general_double( double val );
        bool get_need_separator() const {
            return need_separator;
        }
        void set_need_separator() {
            need_separator = true;
        }
        int tell();
        // On direct-string backends this truncates the target string to `pos`.
        void seek( int pos );
        void start_pretty();
        void end_pretty();

        void start_object( bool wrap = false );
        void end_object();
        void start_array( bool wrap = false );
        void end_array();

        // write data to the output stream as JSON
        void write_null();

        void write( bool val ) {
            if( need_separator ) {
                if( !pretty_print ) {
                    write_raw( val ? ",true" : ",false", val ? 5 : 6 );
                    need_separator = true;
                    return;
                }
                write_separator();
            }
            write_raw( val ? "true" : "false", val ? 4 : 5 );
            need_separator = true;
        }

        template < typename T, std::enable_if_t <
                       std::is_integral_v<T> &&
                       !std::is_same_v<T, bool> &&
                       !std::is_same_v<T, char> &&
                       !std::is_same_v<T, signed char> &&
                       !std::is_same_v<T, unsigned char> &&
                       !std::is_same_v<T, wchar_t> &&
                       !std::is_same_v<T, char16_t> &&
                       !std::is_same_v<T, char32_t>,
                       int > = 0 >
        void write( T val ) {
            char buf[32];
            char *p = buf;
            if( need_separator ) {
                if( !pretty_print ) {
                    *p++ = ',';
                } else {
                    write_separator();
                }
            }
            const auto res = std::to_chars( p, buf + sizeof( buf ), val );
            write_raw( buf, static_cast<std::size_t>( res.ptr - buf ) );
            need_separator = true;
        }

        template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
        void write( T val ) {
            if( direct_out == nullptr ) {
                if( need_separator ) {
                    write_separator();
                }
                *stream << val;
                need_separator = true;
                return;
            }
            write_floating( static_cast<double>( val ) );
        }

        /// Overload that calls a global function `serialize(const T&,JsonOut&)`, if available.
        template<typename T>
        auto write( const T &v ) -> decltype( serialize( v, *this ), void() ) {
            serialize( v, *this );
        }

        /// Overload that calls a member function `T::serialize(JsonOut&) const`, if available.
        template<typename T>
        auto write( const T &v ) -> decltype( v.serialize( *this ), void() ) {
            v.serialize( *this );
        }

        /// Overload to be able to write reference_wrapper as normal references.
        template<typename T>
        auto write( const std::reference_wrapper<const T> &v ) -> decltype( v.get().serialize( *this ),
                void() ) {
            v.get().serialize( *this );
        }

        template <typename T, std::enable_if_t<std::is_enum_v<T>, int> = 0>
        void write( T val ) {
            write( static_cast<std::underlying_type_t<T>>( val ) );
        }

        // strings need escaping and quoting
        void write( std::string_view val );
        void write( const char *val ) {
            write( val != nullptr ? std::string_view( val ) : std::string_view() );
        }

        // char should always be written as an unquoted numeral
        void write( char val ) {
            write( static_cast<int>( val ) );
        }
        void write( signed char val ) {
            write( static_cast<int>( val ) );
        }
        void write( unsigned char val ) {
            write( static_cast<int>( val ) );
        }

        template<size_t N>
        void write( const std::bitset<N> &b );

        template <typename T>
        auto write( const string_id<T> &thing ) {
            write( thing.str() );
        }

        template <typename T>
        auto write( const int_id<T> &thing ) {
            write( thing.id().str() );
        }

        // enum ~> string
        template <typename E, std::enable_if_t<std::is_enum_v<E>> * = nullptr>
        void write_as_string( const E value ) {
            write( io::enum_to_string<E>( value ) );
        }

        void write_as_string( const std::string_view s ) {
            write( s );
        }

        template<typename T>
        void write_as_string( const string_id<T> &s ) {
            write( s );
        }

        template<typename T>
        void write_as_string( const int_id<T> &s ) {
            write( s.id() );
        }

        template <typename T>
        auto write_as_string( const T &value ) -> decltype( std::declval<T &>().to_string_writable(),
                void() ) {
            write( value.to_string_writable() );
        }

        template<typename T, typename U>
        void write( const std::pair<T, U> &p ) {
            start_array();
            write( p.first );
            write( p.second );
            end_array();
        }

        template <typename T>
        void write_as_array( const T &container ) {
            start_array();
            for( const auto &e : container ) {
                write( e );
            }
            end_array();
        }

        // containers with front() ~> array
        // vector, deque, forward_list, list
        template < typename T, typename std::enable_if_t <
                       !std::is_same_v<void, typename T::value_type> &&
                       !is_string_like<T>::value
                       > * = nullptr >
        auto write( const T &container ) -> decltype( container.front(), ( void )0 ) {
            write_as_array( container );
        }

        // containers with matching key_type and value_type ~> array
        // set, unordered_set
        template <typename T, std::enable_if_t<
                      std::is_same_v<typename T::key_type, typename T::value_type>> * = nullptr
                  >
        void write( const T &container ) {
            if constexpr( ccb::detail::json_out_sort::needs_deterministic_sort<T>::value ) {
                std::vector<const typename T::value_type *> sorted;
                sorted.reserve( container.size() );
                for( const auto &e : container ) {
                    sorted.push_back( &e );
                }
                std::sort( sorted.begin(), sorted.end(), []( const auto * a, const auto * b ) {
                    return ccb::detail::json_out_sort::stable_key_less( *a, *b );
                } );
                start_array();
                for( const auto *e : sorted ) {
                    write( *e );
                }
                end_array();
            } else {
                write_as_array( container );
            }
        }

        // special case for item colony, adds simple RLE-based compression
        template <typename T, std::enable_if_t<std::is_same_v<T, item>> * = nullptr>
        void write( const cata::colony<T> &container ) {
            start_array();
            // simple RLE implementation:
            // run_l is the length of the "running sequence" of identical items, ending with the current item.
            // when sequence ends, it's written as either the single item object (run_l==1) or as a two-element
            // array (run_l > 1), where the first element is the item and second element is the size of the sequence.
            int run_l = 1;
            for( auto it = container.begin(); it != container.end(); ++it ) {
                const auto nxt = std::next( it );
                if( nxt == container.end() || !ccb::domains::items::same_for_rle( *it, *nxt ) ) {
                    if( run_l == 1 ) {
                        write( *it );
                    } else {
                        start_array();
                        write( *it );
                        write( run_l );
                        end_array();
                    }
                    run_l = 1;
                } else {
                    run_l++;
                }
            }
            end_array();
        }

        // special case for colony, since it doesn't fit in other categories
        // for colony of items there is another specialization with RLE
        template < typename T, std::enable_if_t < !std::is_same_v<T, item> > * = nullptr >
        void write( const cata::colony<T> &container ) {
            write_as_array( container );
        }

        // containers with unmatching key_type and value_type ~> object
        // map, unordered_map ~> object
        template < typename T, std::enable_if_t <
                       !std::is_same_v<typename T::key_type, typename T::value_type> > * = nullptr
                   >
        void write( const T &map ) {
            start_object();
            if constexpr( ccb::detail::json_out_sort::needs_deterministic_sort<T>::value ) {
                std::vector<const typename T::value_type *> sorted;
                sorted.reserve( map.size() );
                for( const auto &it : map ) {
                    sorted.push_back( &it );
                }
                std::sort( sorted.begin(), sorted.end(), []( const auto * a, const auto * b ) {
                    return ccb::detail::json_out_sort::stable_key_less( a->first, b->first );
                } );
                for( const auto *it : sorted ) {
                    write_as_string( it->first );
                    write_member_separator();
                    write( it->second );
                }
            } else {
                for( const auto &it : map ) {
                    write_as_string( it->first );
                    write_member_separator();
                    write( it->second );
                }
            }
            end_object();
        }

        // convenience methods for writing named object members
        // TODO: enforce value after
        void member( std::string_view name );
        void null_member( std::string_view name );
        template <typename T> void member( const std::string_view name, const T &value ) {
            member( name );
            write( value );
        }
        template <typename T> void member( const std::string_view name, const T &value,
                                           const T &value_default ) {
            if( value != value_default ) {
                member( name, value );
            }
        }
        template <typename T> void member_as_string( const std::string_view name, const T &value ) {
            member( name );
            write_as_string( value );
        }
};

// Append `val` as a JSON-quoted and escaped string directly into `out`.
void json_append_escaped( std::string &out, std::string_view val );

#endif // CATA_SRC_JSON_OUT_H
