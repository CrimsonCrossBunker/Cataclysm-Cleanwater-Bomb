#pragma once
#ifndef CATA_SRC_UNITS_HDR_LITERALS_JSON_H
#define CATA_SRC_UNITS_HDR_LITERALS_JSON_H

// Implicitly converted to volume, which has int as value_type!
inline constexpr units::volume operator""_ml( const unsigned long long v )
{
    return units::from_milliliter( v );
}

inline constexpr units::quantity<double, units::volume_in_milliliter_tag> operator""_ml(
    const long double v )
{
    return units::from_milliliter( v );
}

// Implicitly converted to volume, which has int as value_type!
inline constexpr units::volume operator""_liter( const unsigned long long v )
{
    return units::from_milliliter( v * 1000 );
}

inline constexpr units::quantity<double, units::volume_in_milliliter_tag> operator""_liter(
    const long double v )
{
    return units::from_milliliter( v * 1000 );
}

// Implicitly converted to mass, which has int as value_type!
inline constexpr units::mass operator""_milligram( const unsigned long long v )
{
    return units::from_milligram( v );
}
inline constexpr units::mass operator""_gram( const unsigned long long v )
{
    return units::from_gram( v );
}

inline constexpr units::mass operator""_kilogram( const unsigned long long v )
{
    return units::from_kilogram( v );
}

inline constexpr units::quantity<double, units::mass_in_milligram_tag> operator""_milligram(
    const long double v )
{
    return units::from_milligram( v );
}

inline constexpr units::quantity<double, units::mass_in_milligram_tag> operator""_gram(
    const long double v )
{
    return units::from_gram( v );
}

inline constexpr units::quantity<double, units::mass_in_milligram_tag> operator""_kilogram(
    const long double v )
{
    return units::from_kilogram( v );
}

inline constexpr units::temperature operator""_K( const unsigned long long v )
{
    return units::from_kelvin( v );
}

inline constexpr units::temperature operator""_C( const unsigned long long v )
{
    return units::from_celsius( v );
}

inline constexpr units::temperature_delta operator""_K_delta( const unsigned long long v )
{
    return units::from_kelvin_delta( v );
}

inline constexpr units::temperature_delta operator""_C_delta( const unsigned long long v )
{
    return units::from_celsius_delta( v );
}

inline constexpr units::temperature operator""_mK( const long double v )
{
    return units::from_millikelvin( v );
}

inline constexpr units::quantity<double, units::temperature_in_kelvin_tag> operator""_K(
    const long double v )
{
    return units::from_kelvin( v );
}

inline constexpr units::temperature operator""_mC( const long double v )
{
    return units::from_millicelsius( v );
}

inline constexpr units::temperature operator""_C( const long double v )
{
    return units::from_celsius( v );
}

inline constexpr units::temperature_delta operator""_mC_delta( const long double v )
{
    return units::from_millicelsius_delta( v );
}

inline constexpr units::temperature_delta operator""_C_delta( const long double v )
{
    return units::from_celsius_delta( v );
}

inline constexpr units::temperature_delta operator""_mK_delta( const long double v )
{
    return units::from_millikelvin_delta( v );
}

inline constexpr units::energy operator""_mJ( const unsigned long long v )
{
    return units::from_millijoule( v );
}

inline constexpr units::quantity<double, units::energy_in_millijoule_tag> operator""_mJ(
    const long double v )
{
    return units::from_millijoule( v );
}

inline constexpr units::energy operator""_J( const unsigned long long v )
{
    return units::from_joule( v );
}

inline constexpr units::quantity<double, units::energy_in_millijoule_tag> operator""_J(
    const long double v )
{
    return units::from_joule( v );
}

inline constexpr units::energy operator""_kJ( const unsigned long long v )
{
    return units::from_kilojoule( v );
}

inline constexpr units::quantity<double, units::energy_in_millijoule_tag> operator""_kJ(
    const long double v )
{
    return units::from_kilojoule( v );
}

inline constexpr units::power operator""_mW( const unsigned long long v )
{
    return units::from_milliwatt( v );
}

inline constexpr units::power operator""_W( const unsigned long long v )
{
    return units::from_watt( v );
}

inline constexpr units::power operator""_kW( const unsigned long long v )
{
    return units::from_kilowatt( v );
}

inline constexpr units::money operator""_cent( const unsigned long long v )
{
    return units::from_cent( v );
}

inline constexpr units::quantity<double, units::money_in_cent_tag> operator""_cent(
    const long double v )
{
    return units::from_cent( v );
}

inline constexpr units::money operator""_USD( const unsigned long long v )
{
    return units::from_usd( v );
}

inline constexpr units::quantity<double, units::money_in_cent_tag> operator""_USD(
    const long double v )
{
    return units::from_usd( v );
}

inline constexpr units::money operator""_kUSD( const unsigned long long v )
{
    return units::from_kusd( v );
}

inline constexpr units::quantity<double, units::money_in_cent_tag> operator""_kUSD(
    const long double v )
{
    return units::from_kusd( v );
}

inline constexpr units::quantity<double, units::length_in_millimeter_tag> operator""_mm(
    const long double v )
{
    return units::from_millimeter( v );
}

inline constexpr units::length operator""_mm( const unsigned long long v )
{
    return units::from_millimeter( v );
}

inline constexpr units::quantity<double, units::length_in_millimeter_tag> operator""_cm(
    const long double v )
{
    return units::from_centimeter( v );
}

inline constexpr units::length operator""_cm( const unsigned long long v )
{
    return units::from_centimeter( v );
}

inline constexpr units::quantity<double, units::length_in_millimeter_tag> operator""_meter(
    const long double v )
{
    return units::from_meter( v );
}

inline constexpr units::length operator""_meter( const unsigned long long v )
{
    return units::from_meter( v );
}

inline constexpr units::quantity<double, units::length_in_millimeter_tag> operator""_km(
    const long double v )
{
    return units::from_kilometer( v );
}

inline constexpr units::length operator""_km( const unsigned long long v )
{
    return units::from_kilometer( v );
}

inline constexpr units::angle operator""_radians( const long double v )
{
    return units::from_radians( v );
}

inline constexpr units::angle operator""_radians( const unsigned long long v )
{
    return units::from_radians( v );
}

inline constexpr units::angle operator""_pi_radians( const long double v )
{
    return units::from_radians( v * M_PI );
}

inline constexpr units::angle operator""_pi_radians( const unsigned long long v )
{
    return units::from_radians( v * M_PI );
}

inline constexpr units::angle operator""_degrees( const long double v )
{
    return units::from_degrees( v );
}

inline constexpr units::angle operator""_degrees( const unsigned long long v )
{
    return units::from_degrees( v );
}

inline constexpr units::angle operator""_arcmin( const long double v )
{
    return units::from_arcmin( v );
}

inline constexpr units::angle operator""_arcmin( const unsigned long long v )
{
    return units::from_arcmin( v );
}
inline constexpr units::ememory operator""_KB( const unsigned long long b )
{
    return units::from_kilobytes( b );
}
inline constexpr units::ememory operator""_MB( const unsigned long long b )
{
    return units::from_megabytes( b );
}
inline constexpr units::ememory operator""_GB( const unsigned long long b )
{
    return units::from_gigabytes( b );
}
inline constexpr units::ememory operator""_TB( const unsigned long long b )
{
    return units::from_terabytes( b );
}

namespace units
{

inline double sin( angle a )
{
    return std::sin( to_radians( a ) );
}

inline double cos( angle a )
{
    return std::cos( to_radians( a ) );
}

inline double tan( angle a )
{
    return std::tan( to_radians( a ) );
}

inline double cot( angle a )
{
    return std::tan( M_PI_2 - to_radians( a ) );
}

inline units::angle atan2( double y, double x )
{
    return from_radians( std::atan2( y, x ) );
}

inline units::angle asin( double x )
{
    return from_radians( std::asin( x ) );
}

inline units::angle acos( double x )
{
    return from_radians( std::acos( x ) );
}

constexpr std::array<std::pair<std::string_view, energy>, 3> energy_units = { {
        { "mJ", 1_mJ },
        { "J", 1_J },
        { "kJ", 1_kJ },
    }
};
constexpr std::array<std::pair<std::string_view, power>, 3> power_units = { {
        { "mW", 1_mW },
        { "W", 1_W },
        { "kW", 1_kW },
    }
};
constexpr std::array<std::pair<std::string_view, mass>, 3> mass_units = { {
        { "mg", 1_milligram },
        { "g", 1_gram },
        { "kg", 1_kilogram },
    }
};
// NOTE: Due to string matching, any string that is a subset of another must come after the one it partially matches.
// Because e.g. 'cent' will be read as a valid unit before 'cents', our order-of-iteration must check if the string is actually
// 'cents' first, otherwise it will assume it is 'cent' and fail when parsing the 's' in 'cents'.
constexpr std::array<std::pair<std::string_view, money>, 6> money_units = { {
        { "cents", 1_cent },
        { "cent", 1_cent },
        { "dollars", 1_USD },
        { "dollar", 1_USD },
        { "USD", 1_USD },
        { "kUSD", 1_kUSD },
    }
};
constexpr std::array<std::pair<std::string_view, volume>, 2> volume_units = { {
        { "ml", 1_ml },
        { "L", 1_liter }
    }
};
constexpr std::array<std::pair<std::string_view, length>, 4> length_units = { {
        { "mm", 1_mm },
        { "cm", 1_cm },
        { "meter", 1_meter },
        { "km", 1_km }
    }
};
constexpr std::array<std::pair<std::string_view, angle>, 3> angle_units = { {
        { "arcmin", 1_arcmin },
        { "°", 1_degrees },
        { "rad", 1_radians },
    }
};
// AFAIK unused, and it's probably not wise to use them...
// If you need to serialize/deserialize, because of the offset, temperature_delta_units is more appropriate.
constexpr std::array<std::pair<std::string_view, temperature>, 1> temperature_units = { {
        { "K", 1_K }
    }
};
constexpr std::array<std::pair<std::string_view, temperature_delta>, 2> temperature_delta_units
= { {
        { "mC", 1.0_mC_delta },
        { "C", 1_C_delta }
    }
};
constexpr std::array<std::pair<std::string_view, ememory>, 4> ememory_units = { {
        { "KB", 1_KB },
        { "MB", 1_MB },
        { "GB", 1_GB },
        { "TB", 1_TB }
    }
};

units::energy operator*( const units::power &power, const time_duration &time );
units::energy operator*( const time_duration &time, const units::power &power );

units::power operator/( const units::energy &energy, const time_duration &time );
time_duration operator/( const units::energy &energy, const units::power &power );

units::temperature_delta operator-( const units::temperature &T1, const units::temperature &T2 );

units::temperature operator+( const units::temperature &T,
                              const units::temperature_delta &T_delta );
units::temperature operator-( const units::temperature &T,
                              const units::temperature_delta &T_delta );
units::temperature operator+( const units::temperature_delta &T_delta,
                              const units::temperature &T );
units::temperature operator+( const units::temperature &, const units::temperature & ) = delete;

units::temperature &operator+=( units::temperature &T, const units::temperature_delta &T_delta );

} // namespace units

namespace detail
{

template<typename T, size_t N, typename Error>
T read_from_json_string_common( const std::string_view s,
                                const std::array<std::pair<std::string_view, T>, N> &units, Error &&error )
{
    size_t i = 0;
    // returns whether we are at the end of the string
    const auto skip_spaces = [&]() {
        while( i < s.size() && s[ i ] == ' ' ) {
            ++i;
        }
        return i >= s.size();
    };
    const auto get_unit = [&]() {
        if( skip_spaces() ) {
            error( "invalid quantity string: missing unit", i );
        }
        for( const std::pair<std::string_view, T> &p : units ) {
            const std::string_view &unit = p.first;
            if( s.size() >= unit.size() + i && s.compare( i, unit.size(), unit ) == 0 ) {
                i += unit.size();
                return p.second;
            }
        }
        std::string error_msg = "Invalid quantity string: unknown unit.  Valid units are:";
        for( const std::pair<std::string_view, T> &p : units ) {
            error_msg += "\n";
            error_msg += p.first;
        }
        error( error_msg.c_str(), i );
        // above always throws but lambdas cannot be marked [[noreturn]]
        throw std::string( "Exceptionally impossible" );
    };

    if( skip_spaces() ) {
        error( "invalid quantity string: empty string", i );
        // above always throws but lambdas cannot be marked [[noreturn]]
        throw std::string( "Exceptionally impossible" );
    }
    T result{};
    do {
        int sign_value = +1;
        if( s[ i ] == '-' ) {
            sign_value = -1;
            ++i;
        } else if( s[ i ] == '+' ) {
            ++i;
        }
        if( i >= s.size() || !isdigit( s[ i ] ) ) {
            error( "invalid quantity string: number expected", i );
            // above always throws but lambdas cannot be marked [[noreturn]]
            throw std::string( "Exceptionally impossible" );
        }
        int64_t value = 0;
        for( ; i < s.size() && isdigit( s[ i ] ); ++i ) {
            value = value * 10 + ( s[ i ] - '0' );
        }
        result += sign_value * value * get_unit();
    } while( !skip_spaces() );
    return result;
}

} // namespace detail

template<typename T, size_t N>
T read_from_json_string( const JsonValue &jv,
                         const std::array<std::pair<std::string_view, T>, N> &units )
{
    const auto error = [&]( const char *const msg, size_t offset ) {
        jv.throw_error( offset, msg );
    };

    const std::string s = jv;

    return detail::read_from_json_string_common<T>( s, units, error );
}

template<typename T, size_t N>
void dump_to_json_string( T t, JsonOut &jsout,
                          const std::array<std::pair<std::string_view, T>, N> &units )
{
    // deduplicate unit strings and choose the shortest representations
    std::map<T, std::string> sorted_units;
    for( const std::pair<std::string_view, T> &p : units ) {
        const auto it = sorted_units.find( p.second );
        if( it != sorted_units.end() ) {
            if( p.first.length() < it->second.length() ) {
                it->second = p.first;
            }
        } else {
            sorted_units.emplace( p.second, p.first );
        }
    }
    std::string str;
    bool written = false;
    for( auto it = sorted_units.rbegin(); it != sorted_units.rend(); ++it ) {
        const int val = static_cast<int>( t / it->first );
        if( val != 0 ) {
            if( written ) {
                str += ' ';
            }
            int tmp = val;
            if( tmp < 0 ) {
                str += '-';
                tmp = -tmp;
            }
            const size_t val_beg = str.size();
            while( tmp != 0 ) {
                str += static_cast<char>( '0' + tmp % 10 );
                tmp /= 10;
            }
            std::reverse( str.begin() + val_beg, str.end() );
            str += ' ';
            str += it->second;
            written = true;
            t -= it->first * val;
        }
    }
    if( str.empty() ) {
        str = "0 " + sorted_units.begin()->second;
    }
    jsout.write( str );
}

#endif // CATA_SRC_UNITS_HDR_LITERALS_JSON_H
