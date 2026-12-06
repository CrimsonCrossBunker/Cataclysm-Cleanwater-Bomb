#include "domains/systems/calendar.h"
#include "domains/worldgen/climate_seasons.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <tuple>

#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/game/init.h"
#include "domains/map/line.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"

/** How much light moon provides per lit-up quarter (Full-moon light is four times this value) */
static constexpr float moonlight_per_quarter = 1.5f;

// The solar altitudes at which light changes in various ways
static constexpr units::angle astronomical_dawn = -18_degrees;
static constexpr units::angle nautical_dawn = -12_degrees;
static constexpr units::angle civil_dawn = -6_degrees;
static constexpr units::angle sunrise_angle = -1_degrees;

float default_daylight_level()
{
    return 100.0f;
}

float max_sun_irradiance()
{
    return 1000.f;
}

time_duration lunar_month()
{
    return 29.530588853 * 1_days;
}

moon_phase get_moon_phase( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const time_duration moon_phase_duration =
        calendar::season_from_default_ratio( world ) * lunar_month();
    // Switch moon phase at noon so it stays the same all night
    const int num_middays = to_days<int>( p - calendar::turn_zero + 1_days / 2 );
    const time_duration nearest_midnight = num_middays * 1_days;
    const double phase_change = nearest_midnight / moon_phase_duration;
    const int current_phase = static_cast<int>( std::round( phase_change * static_cast<int>
                              ( MOON_PHASE_MAX ) ) ) %
                              static_cast<int>( MOON_PHASE_MAX );
    return static_cast<moon_phase>( current_phase );
}

moon_phase get_moon_phase( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return get_moon_phase( &world, p );
}

static constexpr time_duration angle_to_time( const units::angle &a )
{
    return a / 15.0_degrees * 1_hours;
}

season_effective_time::season_effective_time( const ccb::sim::WorldRuntime *const world,
        const time_point &t_ )
    : t( t_ )
{
    if( calendar::eternal_season( world ) ) {
        const time_point start_game = calendar::start_of_game_for( world );
        const time_point start_midnight = start_game - time_past_midnight( start_game );
        t = start_midnight + time_past_midnight( t_ );
    }
}

season_effective_time::season_effective_time( const ccb::sim::WorldRuntime &world,
        const time_point &t_ )
    : season_effective_time( &world, t_ )
{
}

static std::pair<units::angle, units::angle> sun_ra_declination(
    const ccb::sim::WorldRuntime *const world, season_effective_time t, time_duration timezone )
{
    // This derivation is mostly from
    // https://en.wikipedia.org/wiki/Position_of_the_Sun
    // https://en.wikipedia.org/wiki/Celestial_coordinate_system#Notes_on_conversion

    // The computation is inspired by the derivation based on J2000 (Greenwich
    // noon, 2000-01-01), but because we want to be capable of handling a
    // different year length than the real Earth, we don't use the same exact
    // values.
    // Instead we use as our epoch a point that won't change arbitrarily with a
    // different year length - Greenwich midnight on the vernal equinox
    // (note that the vernal equinox happens to be Spring day 1 in the game
    // calendar, which is convenient).
    const double days_since_epoch = to_days<double>( t.t - calendar::turn_zero - timezone );

    // The angle per day the Earth moves around the Sun
    const units::angle angle_per_day =
        360_degrees / to_days<int>( calendar::year_length( world ) );

    // It turns out that we want mean longitude to be zero at the vernal
    // equinox, which simplifies the calculations.
    const units::angle mean_long = angle_per_day * days_since_epoch;
    // Roughly 77 degrees offset between mean longitude and mean anomaly at
    // J2000, so use that as our offset too.  The relative drift is slow, so we
    // neglect it.
    const units::angle mean_anomaly = 77_degrees + mean_long;
    // The two arbitrary constants in the calculation of ecliptic longitude
    // relate to the non-circularity of the Earth's orbit.
    const units::angle ecliptic_longitude =
        mean_long + 1.915_degrees * sin( mean_anomaly ) + 0.020_degrees * sin( 2 * mean_anomaly );

    // Obliquity does vary slightly, but for simplicity we'll keep it fixed at
    // its J2000 value.
    static constexpr units::angle obliquity = 23.439279_degrees;

    // ecliptic rectangular coordinates
    const rl_vec2d eclip( cos( ecliptic_longitude ), sin( ecliptic_longitude ) );
    // rotate to equatorial coordinates
    const rl_vec3d rot( eclip.x, eclip.y * cos( obliquity ), eclip.y * sin( obliquity ) );
    const units::angle right_ascension = atan2( rot.xy() );
    const units::angle declination = units::asin( rot.z );
    return { right_ascension, declination };
}

static units::angle sidereal_time_at( const ccb::sim::WorldRuntime *const world,
                                      season_effective_time t, units::angle longitude,
                                      time_duration timezone )
{
    // Repeat some calculations from sun_ra_declination
    const double days_since_epoch = to_days<double>( t.t - calendar::turn_zero - timezone );
    const units::angle angle_per_day =
        360_degrees / to_days<int>( calendar::year_length( world ) );

    // Sidereal Time
    //
    // For the origin of sidereal time consider that at the epoch at Greenwich,
    // it's midnight on the vernal equinox so sidereal time should be 180°.
    // Timezone and longitude are both zero here, so L0 = 180°.
    const units::angle L0 = 180_degrees;
    // Sidereal time advances by 360° per day plus an additional 360° per year
    const units::angle L1 = 360_degrees + angle_per_day;
    return L0 + L1 * days_since_epoch + longitude;
}

std::pair<units::angle, units::angle> sun_azimuth_altitude(
    const ccb::sim::WorldRuntime *const world, time_point ti )
{
    const season_effective_time t( world, ti );
    const lat_long loc = calendar::get_location( world );
    units::angle right_ascension;
    units::angle declination;
    time_duration timezone = angle_to_time( loc.longitude );
    std::tie( right_ascension, declination ) = sun_ra_declination( world, t, timezone );
    const units::angle sidereal_time = sidereal_time_at( world, t, loc.longitude, timezone );

    const units::angle hour_angle = sidereal_time - right_ascension;

    // Use a two-step transformation to convert equatorial coordinates to
    // horizontal.
    // https://en.wikipedia.org/wiki/Celestial_coordinate_system#Equatorial_%E2%86%94_horizontal
    const rl_vec3d intermediate(
        cos( hour_angle ) * cos( declination ),
        sin( hour_angle ) * cos( declination ),
        sin( declination ) );

    const rl_vec3d horizontal(
        -intermediate.x * sin( loc.latitude ) +
        intermediate.z * cos( loc.latitude ),
        intermediate.y,
        intermediate.x * cos( loc.latitude ) +
        intermediate.z * sin( loc.latitude )
    );

    // Azimuth is from the South, turning positive to the west
    const units::angle azimuth = normalize( -atan2( horizontal.xy() ) + 180_degrees );
    units::angle altitude = units::asin( horizontal.z );

    if( calendar::eternal_day( world ) ) {
        altitude = 90_degrees;
    }
    if( calendar::eternal_night( world ) ) {
        altitude = astronomical_dawn - 10_degrees;
    }

    return std::make_pair( azimuth, altitude );
}

std::pair<units::angle, units::angle> sun_azimuth_altitude(
    const ccb::sim::WorldRuntime &world, time_point ti )
{
    return sun_azimuth_altitude( &world, ti );
}

static units::angle sun_altitude( const ccb::sim::WorldRuntime *const world, time_point t )
{
    return sun_azimuth_altitude( world, t ).second;
}

std::optional<rl_vec2d> sunlight_angle( const ccb::sim::WorldRuntime *const world,
                                        const time_point &t )
{
    units::angle azimuth;
    units::angle altitude;
    std::tie( azimuth, altitude ) = sun_azimuth_altitude( world, t );
    if( altitude <= sunrise_angle ) {
        // Sun below horizon
        return std::nullopt;
    }
    rl_vec2d horizontal_direction( -sin( azimuth ), cos( azimuth ) );
    rl_vec3d direction( horizontal_direction * cos( altitude ), sin( altitude ) );
    direction /= -direction.z;
    return direction.xy();
}

std::optional<rl_vec2d> sunlight_angle( const ccb::sim::WorldRuntime &world,
                                        const time_point &t )
{
    return sunlight_angle( &world, t );
}

static time_point solar_noon_near( const time_point &t )
{
    const time_point prior_midnight = t - time_past_midnight( t );
    return prior_midnight + 12_hours;
    // If we were using a timezone rather than local solar time this would be
    // calculated as follows:
    //constexpr time_duration longitude_hours = angle_to_time( location_boston.longitude );
    //return prior_midnight + 12_hours - longitude_hours + timezone;
}

static units::angle offset_to_sun_altitude(
    const ccb::sim::WorldRuntime *const world, const units::angle &altitude,
    const lat_long &loc, const season_effective_time &approx_time, const bool evening )
{
    units::angle ra;
    units::angle declination;
    time_duration timezone = angle_to_time( loc.longitude );
    std::tie( ra, declination ) = sun_ra_declination( world, approx_time, timezone );
    double cos_hour_angle =
        ( sin( altitude ) - sin( loc.latitude ) * sin( declination ) ) /
        cos( loc.latitude ) / cos( declination );
    if( std::abs( cos_hour_angle ) > 1 ) {
        // It doesn't actually reach that angle, so we pretend that it does at
        // its maximum possible angle
        cos_hour_angle = cos_hour_angle > 0 ? 1 : -1;
    }
    units::angle hour_angle = units::acos( cos_hour_angle );
    if( !evening ) {
        hour_angle = -hour_angle;
    }
    const units::angle target_sidereal_time = hour_angle + ra;
    const units::angle sidereal_time_at_approx_time =
        sidereal_time_at( world, approx_time, loc.longitude, timezone );
    return normalize( target_sidereal_time - sidereal_time_at_approx_time );
}

static time_point sun_at_altitude( const ccb::sim::WorldRuntime *const world,
                                   const units::angle &altitude, const lat_long &loc,
                                   const time_point &t, const bool evening )
{
    const time_point solar_noon = solar_noon_near( t );
    units::angle initial_offset =
        offset_to_sun_altitude( world, altitude, loc,
                                season_effective_time( world, solar_noon ), evening );
    if( !evening ) {
        initial_offset -= 360_degrees;
    }
    const time_duration initial_offset_time = angle_to_time( initial_offset );
    const time_point initial_approximation = solar_noon + initial_offset_time;
    // Now we should have the correct time to within a few minutes; iterate to
    // get a more precise estimate
    units::angle correction_offset =
        offset_to_sun_altitude( world, altitude, loc,
                                season_effective_time( world, initial_approximation ),
                                evening );
    if( correction_offset > 180_degrees ) {
        correction_offset -= 360_degrees;
    }
    const time_duration correction_offset_time = angle_to_time( correction_offset );
    return initial_approximation + correction_offset_time;
}

time_point sunrise( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_at_altitude( world, sunrise_angle, calendar::get_location( world ), p, false );
}

time_point sunrise( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return sunrise( &world, p );
}

time_point sunset( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_at_altitude( world, sunrise_angle, calendar::get_location( world ), p, true );
}

time_point sunset( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return sunset( &world, p );
}

time_point night_time( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_at_altitude( world, civil_dawn, calendar::get_location( world ), p, true );
}

time_point night_time( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return night_time( &world, p );
}

time_point daylight_time( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_at_altitude( world, civil_dawn, calendar::get_location( world ), p, false );
}

time_point daylight_time( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return daylight_time( &world, p );
}

time_point noon( const time_point &p )
{
    const time_duration time_of_day = ( p - calendar::turn_zero ) % 1_days;
    const time_duration till_noon = time_of_day - 12_hours;
    return ( till_noon > 0_seconds ) ? p - till_noon : p + till_noon;
}

bool is_night( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_altitude( world, p ) <= civil_dawn;
}

bool is_night( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return is_night( &world, p );
}

bool is_day( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_altitude( world, p ) >= sunrise_angle;
}

bool is_day( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return is_day( &world, p );
}

bool is_twilight( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    units::angle altitude = sun_altitude( world, p );
    return altitude >= civil_dawn && altitude <= sunrise_angle;
}

bool is_twilight( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return is_twilight( &world, p );
}

bool is_dusk( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const time_duration now = time_past_midnight( p );
    return now > 12_hours && is_twilight( world, p );
}

bool is_dusk( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return is_dusk( &world, p );
}

bool is_dawn( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const time_duration now = time_past_midnight( p );
    return now < 12_hours && is_twilight( world, p );
}

bool is_dawn( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return is_dawn( &world, p );
}

float moon_light_at( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    int current_phase = static_cast<int>( get_moon_phase( world, p ) );
    if( current_phase > static_cast<int>( MOON_PHASE_MAX ) / 2 ) {
        current_phase = static_cast<int>( MOON_PHASE_MAX ) - current_phase;
    }

    return 1. + moonlight_per_quarter * current_phase;
}

float moon_light_at( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return moon_light_at( &world, p );
}

float sun_light_at( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const units::angle solar_alt = sun_altitude( world, p );

    if( solar_alt < astronomical_dawn ) {
        return 0;
    } else if( solar_alt <= nautical_dawn ) {
        // Sunlight rises exponentially from 0 to 3.7f as sun rises from -18° to -12°
        return 3.7f * ( std::exp2( to_degrees( solar_alt - astronomical_dawn ) / 6.f ) - 1 );
    } else if( solar_alt <= civil_dawn ) {
        // Sunlight rises exponentially from 3.7f to 5.0f as sun rises from -12° to -6°
        return ( 5.0f - 3.7f ) * ( std::exp2( to_degrees( solar_alt - nautical_dawn ) / 6.f ) - 1 ) + 3.7f;
    } else if( solar_alt <= sunrise_angle ) {
        // Sunlight rises exponentially from 5.0f to 60 as sun rises from -6° to -1°
        return ( 60 - 5.0f ) * ( std::exp2( to_degrees( solar_alt - civil_dawn ) / 5.f ) - 1 ) + 5.0f;
    } else if( solar_alt <= 60_degrees ) {
        // Linear increase from -1° to 60° degrees light increases from 60 to 125 brightness.
        return ( 65.f / 61 ) * to_degrees( solar_alt ) + 65.f / 61  + 60;
    } else {
        return 125.f;
    }
}

float sun_light_at( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return sun_light_at( &world, p );
}

float sun_irradiance( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const units::angle solar_alt = sun_altitude( world, p );

    if( solar_alt < 0_degrees ) {
        return 0;
    }
    return max_sun_irradiance() * sin( solar_alt );
}

float sun_irradiance( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return sun_irradiance( &world, p );
}

float sun_moon_light_at( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    return sun_light_at( world, p ) + moon_light_at( world, p );
}

float sun_moon_light_at( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return sun_moon_light_at( &world, p );
}

float sun_moon_light_at_noon_near( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const time_point solar_noon = solar_noon_near( p );
    return sun_moon_light_at( world, solar_noon );
}

float sun_moon_light_at_noon_near( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return sun_moon_light_at_noon_near( &world, p );
}
