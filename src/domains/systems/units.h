#pragma once
#ifndef CATA_SRC_UNITS_H
#define CATA_SRC_UNITS_H

#include "domains/systems/units_fwd.h" // IWYU pragma: export
#include "domains/systems/units_hdr_quantity.h" // IWYU pragma: export

namespace units
{

template<typename value_type>
inline constexpr quantity<value_type, volume_in_milliliter_tag> from_milliliter(
    const value_type v )
{
    return quantity<value_type, volume_in_milliliter_tag>( v, volume_in_milliliter_tag{} );
}

template<typename value_type>
inline constexpr quantity<value_type, volume_in_milliliter_tag> from_liter( const value_type v )
{
    return from_milliliter<value_type>( v * 1000 );
}

template<typename value_type>
inline constexpr value_type to_milliliter( const quantity<value_type, volume_in_milliliter_tag> &v )
{
    return v / from_milliliter<value_type>( 1 );
}

inline constexpr double to_liter( const volume &v )
{
    return v.value() / 1000.0;
}

template<typename value_type>
inline constexpr quantity<value_type, mass_in_milligram_tag> from_milligram(
    const value_type v )
{
    return quantity<value_type, mass_in_milligram_tag>( v, mass_in_milligram_tag{} );
}

template<typename value_type>
inline constexpr quantity<value_type, mass_in_milligram_tag> from_gram(
    const value_type v )
{
    return from_milligram( v * 1000 );
}

template<typename value_type>
inline constexpr quantity<value_type, mass_in_milligram_tag> from_kilogram(
    const value_type v )
{
    return from_gram( v * 1000 );
}

template<typename value_type>
inline constexpr value_type to_milligram( const quantity<value_type, mass_in_milligram_tag> &v )
{
    return v.value();
}

template<typename value_type>
inline constexpr value_type to_gram( const quantity<value_type, mass_in_milligram_tag> &v )
{
    return v.value() / 1000.0;
}

inline constexpr double to_kilogram( const mass &v )
{
    return v.value() / 1000000.0;
}

template<typename value_type>
inline constexpr quantity<value_type, specific_energy_in_joule_per_gram_tag>
from_joule_per_gram( const value_type v )
{
    return quantity<value_type, specific_energy_in_joule_per_gram_tag>( v,
            specific_energy_in_joule_per_gram_tag{} );
}

template<typename value_type>
inline constexpr value_type to_joule_per_gram( const
        quantity<value_type, specific_energy_in_joule_per_gram_tag> &v )
{
    return v.value();
}

template<typename value_type>
inline constexpr quantity<units::temperature::value_type, temperature_in_kelvin_tag>
from_millikelvin(
    const value_type v )
{
    return quantity<value_type, temperature_in_kelvin_tag>( v / 1000.0, temperature_in_kelvin_tag{} );
}

template<typename value_type>
inline constexpr quantity<units::temperature::value_type, temperature_in_kelvin_tag> from_kelvin(
    const value_type v )
{
    return quantity<value_type, temperature_in_kelvin_tag>( v, temperature_in_kelvin_tag{} );
}

template<typename value_type>
inline constexpr value_type to_millikelvin( const
        quantity<value_type, temperature_in_kelvin_tag> &v )
{
    return v.value() * 1000;
}

template<typename value_type>
inline constexpr value_type to_kelvin( const
                                       quantity<value_type, temperature_in_kelvin_tag> &v )
{
    return v.value();
}

template<typename value_type>
inline constexpr quantity<units::temperature::value_type, temperature_in_kelvin_tag>
from_millicelsius(
    const value_type v )
{
    return from_kelvin( ( v / 1000.0 ) + 273.150f );
}

template<typename value_type>
inline constexpr quantity<units::temperature::value_type, temperature_in_kelvin_tag> from_celsius(
    const value_type v )
{
    return from_kelvin( v + 273.150f );
}

template<typename value_type>
inline constexpr quantity<units::temperature::value_type, temperature_in_kelvin_tag>
from_fahrenheit(
    const value_type v )
{
    return from_kelvin( ( v + 459.67f ) / 1.8f );
}

template<typename value_type>
inline constexpr value_type to_millicelsius( const
        quantity<value_type, temperature_in_kelvin_tag> &v )
{
    return ( v - from_kelvin( 273.150f ) ).value() * 1000;
}

template<typename value_type>
inline constexpr value_type to_celsius( const
                                        quantity<value_type, temperature_in_kelvin_tag> &v )
{
    return ( v - from_kelvin( 273.150f ) ).value();
}

template<typename value_type>
inline constexpr value_type to_fahrenheit( const
        quantity<value_type, temperature_in_kelvin_tag> &v )
{
    return ( v * 1.8f - from_kelvin( 459.67f ) ).value();
}

// Conversions from legacy temperature units. Do not use without a good reason.

inline constexpr units::temperature from_legacy_bodypart_temp( int temp )
{
    return units::from_celsius( 37.0 + ( temp - 5000.0 ) * 0.002 );
}

template<typename value_type>
inline constexpr int to_legacy_bodypart_temp( const
        quantity<value_type, temperature_in_kelvin_tag> &v )
{
    const auto c = units::to_celsius( v );
    return static_cast<int>( ( c - 37.0 ) * 500.0 + 5000.0 );
}

template<typename value_type>
inline constexpr quantity<units::temperature_delta::value_type, temperature_delta_in_kelvin_tag>
from_millikelvin_delta(
    const value_type v )
{
    return quantity<value_type, temperature_delta_in_kelvin_tag>( v / 1000.0,
            temperature_delta_in_kelvin_tag{} );
}

template<typename value_type>
inline constexpr quantity<units::temperature_delta::value_type, temperature_delta_in_kelvin_tag>
from_kelvin_delta(
    const value_type v )
{
    return quantity<value_type, temperature_delta_in_kelvin_tag>( v, temperature_delta_in_kelvin_tag{} );
}

template<typename value_type>
inline constexpr value_type to_millikelvin_delta( const
        quantity<value_type, temperature_delta_in_kelvin_tag> &v )
{
    return v.value() * 1000;
}

template<typename value_type>
inline constexpr value_type to_kelvin_delta( const
        quantity<value_type, temperature_delta_in_kelvin_tag> &v )
{
    return v.value();
}

template<typename value_type>
inline constexpr quantity<units::temperature_delta::value_type, temperature_delta_in_kelvin_tag>
from_millicelsius_delta(
    const value_type v )
{
    return from_millikelvin_delta( v );
}

template<typename value_type>
inline constexpr quantity<units::temperature_delta::value_type, temperature_delta_in_kelvin_tag>
from_celsius_delta(
    const value_type v )
{
    return from_kelvin_delta( v );
}

template<typename value_type>
inline constexpr quantity<units::temperature_delta::value_type, temperature_delta_in_kelvin_tag>
from_fahrenheit_delta(
    const value_type v )
{
    return from_kelvin_delta( v / 1.8f );
}

template<typename value_type>
inline constexpr value_type to_millicelsius_delta( const
        quantity<value_type, temperature_delta_in_kelvin_tag> &v )
{
    return v.value() * 1000;
}

template<typename value_type>
inline constexpr value_type to_celsius_delta( const
        quantity<value_type, temperature_delta_in_kelvin_tag> &v )
{
    return v.value();
}

template<typename value_type>
inline constexpr value_type to_fahrenheit_delta( const
        quantity<value_type, temperature_delta_in_kelvin_tag> &v )
{
    return ( v * 1.8f ).value();
}

// Conversions from legacy temperature units. Do not use without a good reason.

inline constexpr units::temperature_delta from_legacy_bodypart_temp_delta( int temp )
{
    return units::from_kelvin_delta( temp * 0.002 );
}

template<typename value_type>
inline constexpr int to_legacy_bodypart_temp_delta( const
        quantity<value_type, temperature_delta_in_kelvin_tag> &v )
{
    return static_cast<int>( units::to_kelvin_delta( v ) * 500.0 );
}

// Energy
template<typename value_type>
inline constexpr quantity<value_type, energy_in_millijoule_tag> from_millijoule(
    const value_type v )
{
    return quantity<value_type, energy_in_millijoule_tag>( v, energy_in_millijoule_tag{} );
}

template<typename value_type>
inline constexpr quantity<value_type, energy_in_millijoule_tag> from_joule( const value_type v )
{
    const value_type max_energy_joules = std::numeric_limits<value_type>::max() / 1000;
    // Check for overflow - if the energy provided is greater than max energy, then it
    // if overflow when converted to millijoules
    const value_type energy = v > max_energy_joules ? max_energy_joules : v;
    return from_millijoule<value_type>( energy * 1000 );
}

template<typename value_type>
inline constexpr quantity<value_type, energy_in_millijoule_tag> from_kilojoule( const value_type v )
{
    const value_type max_energy_joules = std::numeric_limits<value_type>::max() / 1000;
    // This checks for value_type overflow - if the energy we are given in Joules is greater
    // than the max energy in Joules, overflow will occur when it is converted to millijoules
    // The value we are given is in kJ, multiply by 1000 to convert it to joules, for use in from_joule
    value_type energy = v * 1000 > max_energy_joules ? max_energy_joules : v * 1000;
    return from_joule<value_type>( energy );
}

template<typename value_type>
inline constexpr value_type to_millijoule( const quantity<value_type, energy_in_millijoule_tag> &v )
{
    return v / from_millijoule<value_type>( 1 );
}

template<typename value_type>
inline constexpr value_type to_joule( const quantity<value_type, energy_in_millijoule_tag> &v )
{
    return to_millijoule( v ) / 1000.0;
}

template<typename value_type>
inline constexpr value_type to_kilojoule( const quantity<value_type, energy_in_millijoule_tag> &v )
{
    return to_joule( v ) / 1000.0;
}

// Power (watts)
template<typename value_type>
inline constexpr quantity<value_type, power_in_milliwatt_tag> from_milliwatt(
    const value_type v )
{
    return quantity<value_type, power_in_milliwatt_tag>( v, power_in_milliwatt_tag{} );
}

template<typename value_type>
inline constexpr quantity<value_type, power_in_milliwatt_tag> from_watt( const value_type v )
{
    constexpr value_type max_power_watts = std::numeric_limits<value_type>::max() / 1000;
    // Check for overflow - if the power provided is greater than max power, then it
    // will overflow when converted to milliwatt
    const value_type power = v > max_power_watts ? max_power_watts : v;
    return from_milliwatt<value_type>( power * 1000 );
}

template<typename value_type>
inline constexpr quantity<value_type, power_in_milliwatt_tag> from_kilowatt( const value_type v )
{
    constexpr value_type max_power_watts = std::numeric_limits<value_type>::max() / 1000;
    // This checks for value_type overflow - if the power we are given in watts is greater
    // than the max power in watts, overflow will occur when it is converted to milliwatts
    // The value we are given is in kilowatts, multiply by 1000 to convert it to watts, for use in from_watt
    value_type power = v * 1000 > max_power_watts ? max_power_watts : v * 1000;
    return from_watt<value_type>( power );
}

template<typename value_type>
inline constexpr value_type to_milliwatt( const quantity<value_type, power_in_milliwatt_tag> &v )
{
    return v / from_milliwatt<value_type>( 1 );
}

template<typename value_type>
inline constexpr value_type to_watt( const quantity<value_type, power_in_milliwatt_tag> &v )
{
    return to_milliwatt( v ) / 1000.0;
}

template<typename value_type>
inline constexpr value_type to_kilowatt( const quantity<value_type, power_in_milliwatt_tag> &v )
{
    return to_watt( v ) / 1000.0;
}

// Money(cents)
template<typename value_type>
inline constexpr quantity<value_type, money_in_cent_tag> from_cent(
    const value_type v )
{
    return quantity<value_type, money_in_cent_tag>( v, money_in_cent_tag{} );
}

template<typename value_type>
inline constexpr quantity<value_type, money_in_cent_tag> from_usd( const value_type v )
{
    return from_cent<value_type>( v * 100 );
}

template<typename value_type>
inline constexpr quantity<value_type, money_in_cent_tag> from_kusd( const value_type v )
{
    return from_usd<value_type>( v * 1000 );
}

template<typename value_type>
inline constexpr value_type to_cent( const quantity<value_type, money_in_cent_tag> &v )
{
    return v / from_cent<value_type>( 1 );
}

template<typename value_type>
inline constexpr value_type to_usd( const quantity<value_type, money_in_cent_tag> &v )
{
    return to_cent( v ) / 100.0;
}

template<typename value_type>
inline constexpr value_type to_kusd( const quantity<value_type, money_in_cent_tag> &v )
{
    return to_usd( v ) / 1000.0;
}

template<typename value_type>
inline constexpr quantity<value_type, length_in_millimeter_tag> from_millimeter(
    const value_type v )
{
    return quantity<value_type, length_in_millimeter_tag>( v, length_in_millimeter_tag{} );
}

template<typename value_type>
inline constexpr quantity<value_type, length_in_millimeter_tag> from_centimeter(
    const value_type v )
{
    return from_millimeter<value_type>( v * 10 );
}

template<typename value_type>
inline constexpr quantity<value_type, length_in_millimeter_tag> from_meter(
    const value_type v )
{
    return from_millimeter<value_type>( v * 1000 );
}

template<typename value_type>
inline constexpr quantity<value_type, length_in_millimeter_tag> from_kilometer(
    const value_type v )
{
    return from_millimeter<value_type>( v * 1000000 );
}

template<typename value_type>
inline constexpr value_type to_millimeter( const quantity<value_type, length_in_millimeter_tag> &v )
{
    return v / from_millimeter<value_type>( 1 );
}

template<typename value_type>
inline constexpr value_type to_centimeter( const quantity<value_type, length_in_millimeter_tag> &v )
{
    return to_millimeter( v ) / 10.0;
}

template<typename value_type>
inline constexpr value_type to_meter( const quantity<value_type, length_in_millimeter_tag> &v )
{
    return to_millimeter( v ) / 1000.0;
}

template<typename value_type>
inline constexpr value_type to_kilometer( const quantity<value_type, length_in_millimeter_tag> &v )
{
    return to_millimeter( v ) / 1000000.0;
}

template<typename value_type>
inline constexpr quantity<value_type, angle_in_radians_tag> from_radians( const value_type v )
{
    return quantity<value_type, angle_in_radians_tag>( v, angle_in_radians_tag{} );
}

inline constexpr double to_radians( const units::angle v )
{
    return v.value();
}

template<typename value_type>
inline constexpr quantity<double, angle_in_radians_tag> from_degrees( const value_type v )
{
    return from_radians( v * M_PI / 180 );
}

inline constexpr double to_degrees( const units::angle v )
{
    return to_radians( v ) * 180 / M_PI;
}

template<typename value_type>
inline constexpr quantity<double, angle_in_radians_tag> from_arcmin( const value_type v )
{
    return from_degrees( v / 60.0 );
}

inline constexpr double to_arcmin( const units::angle v )
{
    return to_degrees( v ) * 60;
}

template<typename value_type>
inline constexpr quantity<value_type, ememory_in_kilobytes_tag> from_kilobytes( const value_type v )
{
    return quantity<value_type, ememory_in_kilobytes_tag>( v, ememory_in_kilobytes_tag{} );
}
template<typename value_type>
inline constexpr quantity<value_type, ememory_in_kilobytes_tag> from_megabytes( const value_type v )
{
    return from_kilobytes<value_type>( v ) * 1000;
}
template<typename value_type>
inline constexpr quantity<value_type, ememory_in_kilobytes_tag> from_gigabytes( const value_type v )
{
    return from_megabytes<value_type>( v ) * 1000;
}
template<typename value_type>
inline constexpr quantity<value_type, ememory_in_kilobytes_tag> from_terabytes( const value_type v )
{
    return from_gigabytes<value_type>( v ) * 1000;
}

// converts a volume as if it were a cube to the length of one side
template<typename value_type>
inline constexpr quantity<value_type, length_in_millimeter_tag> default_length_from_volume(
    const quantity<value_type, volume_in_milliliter_tag> &v )
{
    return units::from_centimeter<int>(
        std::round(
            std::cbrt( units::to_milliliter( v ) ) ) );
}

// Streaming operators for debugging and tests
// (for UI output other functions should be used which render in the user's
// chosen units)
inline std::ostream &operator<<( std::ostream &o, mass_in_milligram_tag )
{
    return o << "mg";
}

inline std::ostream &operator<<( std::ostream &o, volume_in_milliliter_tag )
{
    return o << "ml";
}

inline std::ostream &operator<<( std::ostream &o, energy_in_millijoule_tag )
{
    return o << "mJ";
}

inline std::ostream &operator<<( std::ostream &o, power_in_milliwatt_tag )
{
    return o << "mW";
}

inline std::ostream &operator<<( std::ostream &o, money_in_cent_tag )
{
    return o << "cent";
}

inline std::ostream &operator<<( std::ostream &o, length_in_millimeter_tag )
{
    return o << "mm";
}

inline std::ostream &operator<<( std::ostream &o, angle_in_radians_tag )
{
    return o << "rad";
}

inline std::ostream &operator<<( std::ostream &o, temperature )
{
    return o << "K";
}

template<typename value_type, typename tag_type>
inline std::ostream &operator<<( std::ostream &o, const quantity<value_type, tag_type> &v )
{
    return o << v.value() << tag_type{};
}

          template<typename value_type, typename tag_type>
          inline std::string quantity_to_string( const quantity<value_type, tag_type> &v )
{
    std::ostringstream os;
    os << v;
    return os.str();
}

std::string display( const units::energy &v );
std::string display( const units::ememory &v );
std::string display( units::power v );

} // namespace units

#include "domains/systems/units_hdr_literals_json.h" // IWYU pragma: export

#endif // CATA_SRC_UNITS_H
