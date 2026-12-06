#include "domains/systems/cata_utility.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/init.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/pinyin.h"
#include "domains/systems/rng.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/unicode.h"
#include "domains/systems/wcwidth.h"

static double pow10( unsigned int n )
{
    double ret = 1;
    double tmp = 10;
    while( n ) {
        if( n & 1 ) {
            ret *= tmp;
        }
        tmp *= tmp;
        n >>= 1;
    }
    return ret;
}

double round_up( double val, unsigned int dp )
{
    // Some implementations of std::pow does not return the accurate result even
    // for small powers of 10, so we use a specialized routine to calculate them.
    const double denominator = pow10( dp );
    return std::ceil( denominator * val ) / denominator;
}

int divide_round_down( int a, int b )
{
    if( b < 0 ) {
        a = -a;
        b = -b;
    }
    if( a >= 0 ) {
        return a / b;
    } else {
        return -( ( -a + b - 1 ) / b );
    }
}

int modulo( int v, int m )
{
    // C++11: negative v and positive m result in negative v%m (or 0),
    // but this is supposed to be mathematical modulo: 0 <= v%m < m,
    const int r = v % m;
    // Adding m in that (and only that) case.
    return r >= 0 ? r : r + m;
}

bool isBetween( int test, int down, int up )
{
    return test > down && test < up;
}

bool lcmatch( std::string_view str, std::string_view qry )
{
    // It will be quite common for the query string to be empty.  Anything will
    // match in that case, so short-circuit and avoid the expensive
    // conversions.
    if( qry.empty() ) {
        return true;
    }

    std::u32string u32_str = utf8_to_utf32( str );
    std::u32string u32_qry = utf8_to_utf32( qry );
    std::transform( u32_str.begin(), u32_str.end(), u32_str.begin(), u32_to_lowercase );
    std::transform( u32_qry.begin(), u32_qry.end(), u32_qry.begin(), u32_to_lowercase );
    // First try match their lowercase forms
    if( u32_str.find( u32_qry ) != std::u32string::npos ) {
        return true;
    }
    // Then try removing accents from str ONLY
    std::for_each( u32_str.begin(), u32_str.end(), remove_accent );
    if( u32_str.find( u32_qry ) != std::u32string::npos ) {
        return true;
    }
    if( use_pinyin_search ) {
        // Finally, try to convert the string to pinyin and compare
        return pinyin::pinyin_match( u32_str, u32_qry );
    }
    return false;
}

bool lcmatch( const translation &str, std::string_view qry )
{
    return lcmatch( str.translated(), qry );
}

bool match_include_exclude( std::string_view text, std::string filter )
{
    size_t iPos;
    bool found = false;

    if( filter.empty() ) {
        return false;
    }

    do {
        iPos = filter.find( ',' );

        std::string term = iPos == std::string::npos ? filter : filter.substr( 0, iPos );
        const bool exclude = term.substr( 0, 1 ) == "-";
        if( exclude ) {
            term = term.substr( 1 );
        }

        if( ( !found || exclude ) && lcmatch( text, term ) ) {
            if( exclude ) {
                return false;
            }

            found = true;
        }

        if( iPos != std::string::npos ) {
            filter = filter.substr( iPos + 1, filter.size() );
        }
    } while( iPos != std::string::npos );

    return found;
}

// --- Library functions ---
// This stuff could be moved elsewhere, but there
// doesn't seem to be a good place to put it right now.

double logarithmic( double t )
{
    return 1 / ( 1 + std::exp( -t ) );
}

double logarithmic_range( int min, int max, int pos )
{
    const double LOGI_CUTOFF = 4;
    const double LOGI_MIN = logarithmic( -LOGI_CUTOFF );
    const double LOGI_MAX = logarithmic( +LOGI_CUTOFF );
    const double LOGI_RANGE = LOGI_MAX - LOGI_MIN;

    if( min >= max ) {
        debugmsg( "Invalid interval (%d, %d).", min, max );
        return 0.0;
    }

    // Anything beyond (min,max) gets clamped.
    if( pos <= min ) {
        return 1.0;
    } else if( pos >= max ) {
        return 0.0;
    }

    // Normalize the pos to [0,1]
    double range = max - min;
    double unit_pos = ( pos - min ) / range;

    // Scale and flip it to [+LOGI_CUTOFF,-LOGI_CUTOFF]
    double scaled_pos = LOGI_CUTOFF - 2 * LOGI_CUTOFF * unit_pos;

    // Get the raw logistic value.
    double raw_logistic = logarithmic( scaled_pos );

    // Scale the output to [0,1]
    return ( raw_logistic - LOGI_MIN ) / LOGI_RANGE;
}

int bound_mod_to_vals( int val, int mod, int max, int min )
{
    if( val + mod > max && max != 0 ) {
        mod = std::max( max - val, 0 );
    }
    if( val + mod < min && min != 0 ) {
        mod = std::min( min - val, 0 );
    }
    return mod;
}

const char *velocity_units( const units_type vel_units )
{
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    if( options_manager::get_option<std::string>( opts, "USE_METRIC_SPEEDS" ) == "mph" ) {
        return _( "mph" );
    } else if( options_manager::get_option<std::string>( opts, "USE_METRIC_SPEEDS" ) == "t/t" ) {
        //~ vehicle speed tiles per turn
        return _( "t/t" );
    } else {
        switch( vel_units ) {
            case VU_VEHICLE:
                return _( "km/h" );
            case VU_WIND:
                return _( "m/s" );
        }
    }
    return "error: unknown units!";
}

double kelvin_to_fahrenheit( double kelvin )
{
    return 1.8 * ( kelvin - 273.15 ) + 32;
}

double clamp_to_width( double value, int width, int &scale )
{
    return clamp_to_width( value, width, scale, nullptr );
}

double clamp_to_width( double value, int width, int &scale, bool *out_truncated )
{
    if( out_truncated != nullptr ) {
        *out_truncated = false;
    }
    if( value >= std::pow( 10.0, width ) ) {
        // above the maximum number we can fit in the width without decimal
        // show the biggest number we can without decimal
        // flag as truncated
        value = std::pow( 10.0, width ) - 1.0;
        scale = 0;
        if( out_truncated != nullptr ) {
            *out_truncated = true;
        }
    } else if( scale > 0 ) {
        for( int s = 1; s <= scale; s++ ) {
            // 1 decimal separator + "s"
            int scale_width = 1 + s;
            if( width > scale_width && value >= std::pow( 10.0, width - scale_width ) ) {
                // above the maximum number we can fit in the width with "s" decimals
                // show this number with one less decimal than "s"
                scale = s - 1;
                break;
            }
        }
    }
    return value;
}

float multi_lerp( const std::vector<std::pair<float, float>> &points, float x )
{
    size_t i = 0;
    while( i < points.size() && points[i].first <= x ) {
        i++;
    }

    if( i == 0 ) {
        return points.front().second;
    } else if( i >= points.size() ) {
        return points.back().second;
    }

    // How far are we along the way from last threshold to current one
    const float t = ( x - points[i - 1].first ) /
                    ( points[i].first - points[i - 1].first );

    // Linear interpolation of values at relevant thresholds
    return ( t * points[i].second ) + ( ( 1 - t ) * points[i - 1].second );
}

std::string obscure_message( const std::string_view str,
                             const std::function<obscure_message_action()> &f,
                             const ccb::sim::WorldRuntime *world )
{
    //~ translators: place some random 1-width characters here in your language if possible, or leave it as is
    std::string gibberish_narrow = _( "abcdefghijklmnopqrstuvwxyz" );
    std::string gibberish_wide =
        //~ translators: place some random 2-width characters here in your language if possible, or leave it as is
        _( "に坂索トし荷測のンおク妙免イロコヤ梅棋厚れ表幌" );
    std::u32string u32_gibberish_narrow = utf8_to_utf32( gibberish_narrow );
    std::u32string u32_gibberish_wide = utf8_to_utf32( gibberish_wide );
    const std::u32string u32_str = utf8_to_utf32( str );
    std::u32string u32_result;
    u32_result.reserve( u32_str.size() );
    for( const char32_t ch : u32_str ) {
        const int width = mk_wcwidth( ch );
        std::visit( overloaded{[&]( do_not_replace_character )
        {
            u32_result.push_back( ch );
        },
        [&]( const replace_character_with replace_ch )
        {
            for( int i = 0; i < width; i++ ) {
                u32_result.push_back( replace_ch.ch );
            }
        },
        [&]( replace_character_randomly )
        {
            if( width == 1 ) {
                u32_result.push_back( random_entry( world,  u32_gibberish_narrow ) );
            } else if( width == 2 ) {
                u32_result.push_back( random_entry( world,  u32_gibberish_wide ) );
            }
        }}, f() );
    }
    return utf32_to_utf8( u32_result );
}

std::string serialize_wrapper( const std::function<void( JsonOut & )> &callback )
{
    std::ostringstream buffer;
    JsonOut jsout( buffer );
    callback( jsout );
    return buffer.str();
}

void deserialize_wrapper( const std::function<void( const JsonValue & )> &callback,
                          const std::string &data )
{
    JsonValue jsin = json_loader::from_string( data );
    callback( jsin );
}

bool string_empty_or_whitespace( const std::string_view s )
{
    if( s.empty() ) {
        return true;
    }

    const std::u32string u32_str = utf8_to_utf32( s );
    return std::all_of( u32_str.begin(), u32_str.end(), u32_isspace );
}

int string_view_cmp( std::string_view l, std::string_view r )
{
    size_t min_len = std::min( l.size(), r.size() );
    int result = memcmp( l.data(), r.data(), min_len );
    if( result ) {
        return result;
    }
    if( l.size() == r.size() ) {
        return 0;
    }
    return l.size() < r.size() ? -1 : 1;
}

template<typename Integer>
Integer svto( std::string_view s )
{
    Integer result = 0;
    const char *end = s.data() + s.size();
    // from_chars takes a [first, last) pointer pair, not a null-terminated string.
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    std::from_chars_result r = std::from_chars( s.data(), end, result );
    if( r.ptr != end ) {
        cata_fatal( "could not parse string_view as an integer" );
    }
    return result;
}

template int svto<int>( std::string_view );

std::vector<std::string> string_split( std::string_view string, char delim )
{
    std::vector<std::string> elems;

    if( string.empty() ) {
        return elems; // Well, that was easy.
    }

    std::stringstream ss( std::string{ string } );
    std::string item;
    while( std::getline( ss, item, delim ) ) {
        elems.push_back( item );
    }

    if( string.back() == delim ) {
        elems.emplace_back( "" );
    }

    return elems;
}

template<>
std::string io::enum_to_string<holiday>( holiday data )
{
    switch( data ) {
        // *INDENT-OFF*
        case holiday::none:             return "none";
        case holiday::new_year:         return "new_year";
        case holiday::easter:           return "easter";
        case holiday::independence_day: return "independence_day";
        case holiday::halloween:        return "halloween";
        case holiday::thanksgiving:     return "thanksgiving";
        case holiday::christmas:        return "christmas";
            // *INDENT-ON*
        case holiday::num_holiday:
            break;
    }
    cata_fatal( "Invalid holiday." );
}

/* compare against table of easter dates */
static bool is_easter( int day, int month, int year )
{
    if( month == 3 ) {
        switch( year ) {
            // *INDENT-OFF*
            case 2024: return day == 31;
            case 2027: return day == 28;
            default: break;
            // *INDENT-ON*
        }
    } else if( month == 4 ) {
        switch( year ) {
            // *INDENT-OFF*
            case 2021: return day == 4;
            case 2022: return day == 17;
            case 2023: return day == 9;
            case 2025: return day == 20;
            case 2026: return day == 5;
            case 2028: return day == 16;
            case 2029: return day == 1;
            case 2030: return day == 21;
            default: break;
            // *INDENT-ON*
        }
    }
    return false;
}

holiday get_holiday_from_time( std::time_t time, bool force_refresh )
{
    static holiday cached_holiday = holiday::none;
    static bool is_cached = false;

    if( force_refresh ) {
        is_cached = false;
    }
    if( is_cached ) {
        return cached_holiday;
    }

    is_cached = true;

    bool success = false;

    std::tm local_time;
    std::time_t current_time = time == 0 ? std::time( nullptr ) : time;

    /* necessary to pass LGTM, as threadsafe version of localtime differs by platform */
#if defined(_WIN32)

    errno_t err = localtime_s( &local_time, &current_time );
    if( err == 0 ) {
        success = true;
    }

#else

    success = !!localtime_r( &current_time, &local_time );

#endif

    if( success ) {

        const int month = local_time.tm_mon + 1;
        const int day = local_time.tm_mday;
        const int wday = local_time.tm_wday;
        const int year = local_time.tm_year + 1900;

        /* check date against holidays */
        if( month == 1 && day == 1 ) {
            cached_holiday = holiday::new_year;
            return cached_holiday;
        }
        // only run easter date calculation if currently March or April
        else if( ( month == 3 || month == 4 ) && is_easter( day, month, year ) ) {
            cached_holiday = holiday::easter;
            return cached_holiday;
        } else if( month == 7 && day == 4 ) {
            cached_holiday = holiday::independence_day;
            return cached_holiday;
        }
        // 13 days seems appropriate for Halloween
        else if( month == 10 && day >= 19 ) {
            cached_holiday = holiday::halloween;
            return cached_holiday;
        } else if( month == 11 && ( day >= 22 && day <= 28 ) && wday == 4 ) {
            cached_holiday = holiday::thanksgiving;
            return cached_holiday;
        }
        // For the 12 days of Christmas, my true love gave to me...
        else if( month == 12 && ( day >= 14 && day <= 25 ) ) {
            cached_holiday = holiday::christmas;
            return cached_holiday;
        }
    }
    // fall through to here if localtime fails, or none of the day tests hit
    cached_holiday = holiday::none;
    return cached_holiday;
}

int bucket_index_from_weight_list( const std::vector<int> &weights,
                                   const ccb::sim::WorldRuntime *world )
{
    int total_weight = std::accumulate( weights.begin(), weights.end(), int( 0 ) );
    if( total_weight < 1 ) {
        return 0;
    }
    const int roll = ccb::sim::random::range( world,  0, total_weight - 1 );
    int index = 0;
    int accum = 0;
    for( int w : weights ) {
        accum += w;
        if( accum > roll ) {
            break;
        }
        index++;
    }
    return index;
}

template<>
std::string io::enum_to_string<aggregate_type>( aggregate_type agg )
{
    switch( agg ) {
        // *INDENT-OFF*
        case aggregate_type::FIRST:   return "first";
        case aggregate_type::LAST:    return "last";
        case aggregate_type::MIN:     return "min";
        case aggregate_type::MAX:     return "max";
        case aggregate_type::SUM:     return "sum";
        case aggregate_type::AVERAGE: return "average";
        // *INDENT-ON*
        case aggregate_type::num_aggregate_types:
            break;
    }
    cata_fatal( "Invalid aggregate type." );
}

std::optional<double> svtod( std::string_view token, bool debugmsg_on_fail )
{
    // strtod requires a null-terminated string; copy through std::string.
    std::string token_owned( token );
    char *pEnd = nullptr;
    errno = 0;
    double const val = std::strtod( token_owned.c_str(), &pEnd );
    if( pEnd == token_owned.data() + token_owned.size() ) {
        return { val };
    }
    char block = *pEnd;
    if( block == ',' || block == '.' ) {
        // likely localized with a different locale
        std::string unlocalized = token_owned;
        unlocalized[pEnd - token_owned.data()] = block == ',' ? '.' : ',';
        return svtod( unlocalized );
    }
    if( debugmsg_on_fail ) {
        debugmsg( R"(Failed to convert string value "%s" to double: %s)", token, std::strerror( errno ) );
    }

    errno = 0;

    return std::nullopt;
}
