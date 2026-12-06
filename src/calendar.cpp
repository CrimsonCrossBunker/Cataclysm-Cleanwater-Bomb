#include "calendar.h"
#include "climate_seasons.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <tuple>

#include "debug.h"
#include "display.h"
#include "init.h"
#include "line.h"
#include "options.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "units.h"
#include "units_utility.h"
/** How much light moon provides per lit-up quarter (Full-moon light is four times this value) */
static constexpr float moonlight_per_quarter = 1.5f;

// Divided by 100 to prevent overflowing when converted to moves
const int calendar::INDEFINITELY_LONG( std::numeric_limits<int>::max() / 100 );

namespace
{
struct SeasonalCycleCache {
    std::optional<regional_climate::coordinates> season_location;
    std::optional<regional_climate::seasonal_cycle> local_season_cycle;
};

const SeasonalCycleCache *find_seasonal_cycle_cache( const ccb::sim::WorldRuntime *const world ) noexcept
{
    if( world == nullptr || !world->calendar_state().seasonal_cycle_slot ) {
        return nullptr;
    }
    return static_cast<const SeasonalCycleCache *>(
               world->calendar_state().seasonal_cycle_slot.get() );
}

SeasonalCycleCache &get_or_create_seasonal_cycle_cache( ccb::sim::WorldRuntime &world )
{
    std::shared_ptr<void> &slot = world.calendar_state().seasonal_cycle_slot;
    if( !slot ) {
        slot = std::make_shared<SeasonalCycleCache>();
    }
    return *static_cast<SeasonalCycleCache *>( slot.get() );
}
} // namespace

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

namespace io
{
// *INDENT-OFF*
template<>
std::string enum_to_string<moon_phase>( moon_phase phase_num )
{
    switch( phase_num ) {
        case moon_phase::MOON_NEW: return "MOON_NEW";
        case moon_phase::MOON_WAXING_CRESCENT: return "MOON_WAXING_CRESCENT";
        case moon_phase::MOON_HALF_MOON_WAXING: return "MOON_HALF_MOON_WAXING";
        case moon_phase::MOON_WAXING_GIBBOUS: return "MOON_WAXING_GIBBOUS";
        case moon_phase::MOON_FULL: return "MOON_FULL";
        case moon_phase::MOON_WANING_CRESCENT: return "MOON_WANING_CRESCENT";
        case moon_phase::MOON_HALF_MOON_WANING: return "MOON_HALF_MOON_WANING";
        case moon_phase::MOON_WANING_GIBBOUS: return "MOON_WANING_GIBBOUS";
        case moon_phase::MOON_PHASE_MAX: break;
    }
    cata_fatal( "Invalid moon_phase %d", phase_num );
}
template<>
std::string enum_to_string<time_accuracy>( time_accuracy acc )
{
    switch( acc ) {
        case time_accuracy::PARTIAL: return "PARTIAL";
        case time_accuracy::FULL: return "FULL";
        case time_accuracy::NUM_TIME_ACCURACY:
        case time_accuracy::NONE: break;
        default:
            DebugLog( DebugLevel::D_WARNING, DebugClass::D_GAME )
                << "Invalid time_accuracy " << static_cast<int>( acc );
    }
    return "NONE";
}
// *INDENT-ON*
} // namespace io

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

static std::string to_string_clipped( const int num, const clipped_unit type,
                                      const clipped_align align )
{
    switch( align ) {
        default:
        case clipped_align::none:
            switch( type ) {
                default:
                case clipped_unit::forever:
                    return _( "forever" );
                case clipped_unit::second:
                    return string_format( n_gettext( "%d second", "%d seconds", num ), num );
                case clipped_unit::minute:
                    return string_format( n_gettext( "%d minute", "%d minutes", num ), num );
                case clipped_unit::hour:
                    return string_format( n_gettext( "%d hour", "%d hours", num ), num );
                case clipped_unit::day:
                    return string_format( n_gettext( "%d day", "%d days", num ), num );
                case clipped_unit::week:
                    return string_format( n_gettext( "%d week", "%d weeks", num ), num );
                case clipped_unit::season:
                    return string_format( n_gettext( "%d season", "%d seasons", num ), num );
                case clipped_unit::year:
                    return string_format( n_gettext( "%d year", "%d years", num ), num );
            }
        case clipped_align::right:
            switch( type ) {
                default:
                case clipped_unit::forever:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return _( "    forever" );
                case clipped_unit::second:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d  second", "%3d seconds", num ), num );
                case clipped_unit::minute:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d  minute", "%3d minutes", num ), num );
                case clipped_unit::hour:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d    hour", "%3d   hours", num ), num );
                case clipped_unit::day:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d     day", "%3d    days", num ), num );
                case clipped_unit::week:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d    week", "%3d   weeks", num ), num );
                case clipped_unit::season:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d  season", "%3d seasons", num ), num );
                case clipped_unit::year:
                    //~ Right-aligned time string. should right-align with other strings with this same comment
                    return string_format( n_gettext( "%3d    year", "%3d   years", num ), num );
            }
        case clipped_align::compact:
            switch( type ) {
                default:
                case clipped_unit::forever:
                    return _( "forever" );
                case clipped_unit::second:
                    return string_format( n_gettext( "%d sec", "%d secs", num ), num );
                case clipped_unit::minute:
                    return string_format( n_gettext( "%d min", "%d mins", num ), num );
                case clipped_unit::hour:
                    return string_format( n_gettext( "%d hr", "%d hrs", num ), num );
                case clipped_unit::day:
                    return string_format( n_gettext( "%d day", "%d days", num ), num );
                case clipped_unit::week:
                    return string_format( n_gettext( "%d wk", "%d wks", num ), num );
                case clipped_unit::season:
                    return string_format( n_gettext( "%d seas", "%d seas", num ), num );
                case clipped_unit::year:
                    return string_format( n_gettext( "%d yr", "%d yrs", num ), num );
            }
    }
}

std::pair<int, clipped_unit> clipped_time( const ccb::sim::WorldRuntime *const world,
        const time_duration &d )
{
    if( d >= calendar::INDEFINITELY_LONG_DURATION ) {
        return { 0, clipped_unit::forever };
    }

    if( d < 1_minutes ) {
        const int sec = to_seconds<int>( d );
        return { sec, clipped_unit::second };
    } else if( d < 1_hours ) {
        const int min = to_minutes<int>( d );
        return { min, clipped_unit::minute };
    } else if( d < 1_days ) {
        const int hour = to_hours<int>( d );
        return { hour, clipped_unit::hour };
    } else if( d < 7_days ) {
        const int day = to_days<int>( d );
        return { day, clipped_unit::day };
    } else if( d < calendar::season_length( world ) || calendar::eternal_season( world ) ) {
        // eternal seasons means one season is indistinguishable from the next,
        // therefore no way to count them
        const int week = to_weeks<int>( d );
        return { week, clipped_unit::week };
    } else if( d < calendar::year_length( world ) && !calendar::eternal_season( world ) ) {
        // TODO: consider a to_season function, but season length is variable, so
        // this might be misleading
        const int season = to_turns<int>( d ) / to_turns<int>( calendar::season_length( world ) );
        return { season, clipped_unit::season };
    } else {
        // TODO: consider a to_year function, but year length is variable, so
        // this might be misleading
        const int year = to_turns<int>( d ) / to_turns<int>( calendar::year_length( world ) );
        return { year, clipped_unit::year };
    }
}

std::pair<int, clipped_unit> clipped_time( const ccb::sim::WorldRuntime &world,
        const time_duration &d )
{
    return clipped_time( &world, d );
}

std::string to_string_clipped( const ccb::sim::WorldRuntime *const world,
                               const time_duration &d,
                               const clipped_align align )
{
    const std::pair<int, clipped_unit> time = clipped_time( world, d );
    return to_string_clipped( time.first, time.second, align );
}

std::string to_string_clipped( const ccb::sim::WorldRuntime &world,
                               const time_duration &d,
                               const clipped_align align )
{
    return to_string_clipped( &world, d, align );
}

std::string to_string( const ccb::sim::WorldRuntime *const world,
                       const time_duration &d, const bool compact )
{
    if( d >= calendar::INDEFINITELY_LONG_DURATION ) {
        return _( "forever" );
    }

    if( d <= 1_minutes ) {
        return to_string_clipped( world, d );
    }

    time_duration divider = 0_turns;
    if( d < 1_hours ) {
        divider = 1_minutes;
    } else if( d < 1_days ) {
        divider = 1_hours;
    } else if( d < 1_weeks ) {
        divider = 1_days;
    } else if( d < calendar::season_length( world ) || calendar::eternal_season( world ) ) {
        divider = 1_weeks;
    } else if( d < calendar::year_length( world ) ) {
        divider = calendar::season_length( world );
    } else {
        divider = calendar::year_length( world );
    }

    if( d % divider != 0_turns ) {
        if( compact ) {
            //~ %1$s - greater units of time (e.g. 3 hours), %2$s - lesser units of time (e.g. 11 minutes).
            return string_format( pgettext( "time duration", "%1$s %2$s" ),
                                  to_string_clipped( world, d, clipped_align::compact ),
                                  to_string_clipped( world, d % divider, clipped_align::compact ) );
        } else {
            //~ %1$s - greater units of time (e.g. 3 hours), %2$s - lesser units of time (e.g. 11 minutes).
            return string_format( _( "%1$s and %2$s" ),
                                  to_string_clipped( world, d ),
                                  to_string_clipped( world, d % divider ) );
        }
    }
    return to_string_clipped( world, d );
}

std::string to_string( const ccb::sim::WorldRuntime &world,
                       const time_duration &d, const bool compact )
{
    return to_string( &world, d, compact );
}

std::string to_string_approx( const ccb::sim::WorldRuntime *const world,
                              const time_duration &dur, const bool verbose )
{
    time_duration d = dur;
    const auto make_result = [world, verbose]( const time_duration & d, const char *verbose_str,
    const char *short_str ) {
        return string_format( verbose ? verbose_str : short_str, to_string_clipped( world, d ) );
    };

    time_duration divider = 0_turns;
    time_duration vicinity = 0_turns;

    // Minutes and seconds can be estimated precisely.
    if( d > 1_days ) {
        divider = 1_days;
        vicinity = 2_hours;
    } else if( d > 1_hours ) {
        divider = 1_hours;
        vicinity = 5_minutes;
    }

    if( divider != 0_turns ) {
        const time_duration remainder = d % divider;

        if( remainder >= divider - vicinity ) {
            d += divider;
        } else if( remainder > vicinity ) {
            if( remainder < divider / 2 ) {
                //~ %s - time (e.g. 2 hours).
                return make_result( d, _( "more than %s" ), ">%s" );
            } else {
                //~ %s - time (e.g. 2 hours).
                return make_result( d + divider, _( "less than %s" ), "<%s" );
            }
        }
    }
    //~ %s - time (e.g. 2 hours).
    return make_result( d, _( "about %s" ), "%s" );
}

std::string to_string_approx( const ccb::sim::WorldRuntime &world,
                              const time_duration &dur, const bool verbose )
{
    return to_string_approx( &world, dur, verbose );
}

std::string to_string_writable( const time_duration &dur )
{
    if( dur % 1_days == 0_seconds ) {
        return string_format( "%d d", static_cast<int>( dur / 1_days ) );
    } else if( dur % 1_hours == 0_seconds ) {
        return string_format( "%d h", static_cast<int>( dur / 1_hours ) );
    } else if( dur % 1_minutes == 0_seconds ) {
        return string_format( "%d m", static_cast<int>( dur / 1_minutes ) );
    } else {
        return string_format( "%d s", static_cast<int>( dur / 1_seconds ) );
    }
}

std::string to_string_time_of_day( const time_point &p )
{
    const int hour = hour_of_day<int>( p );
    const int minute = minute_of_hour<int>( p );
    const int second = to_seconds<int>( time_past_midnight( p ) ) % 60;
    const std::string format_type = options_manager::get_option<std::string>(
                                        DynamicDataLoader::get_instance().options(), "24_HOUR" );

    if( format_type == "military" ) {
        return string_format( "%02d%02d.%02d", hour, minute, second );
    } else if( format_type == "24h" ) {
        //~ hour:minute (24hr time display)
        return string_format( _( "%02d:%02d:%02d" ), hour, minute, second );
    } else {
        int hour_param = hour % 12;
        if( hour_param == 0 ) {
            hour_param = 12;
        }
        // Padding is removed as necessary to prevent clipping with SAFE notification in wide sidebar mode
        const std::string padding = hour_param < 10 ? " " : "";
        if( hour < 12 ) {
            return string_format( _( "%d:%02d:%02d%sAM" ), hour_param, minute, second, padding );
        } else {
            return string_format( _( "%d:%02d:%02d%sPM" ), hour_param, minute, second, padding );
        }
    }
}

weekdays day_of_week( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    /* Design rationale:
     * <kevingranade> here's a question
     * <kevingranade> what day of the week is day 0?
     * <wito> Sunday
     * <GlyphGryph> Why does it matter?
     * <GlyphGryph> For like where people are and stuff?
     * <wito> 7 is also Sunday
     * <kevingranade> NOAA weather forecasts include day of week
     * <GlyphGryph> Also by day0 do you mean the day people start day 0
     * <GlyphGryph> Or actual day 0
     * <kevingranade> good point, turn 0
     * <GlyphGryph> So day 5
     * <wito> Oh, I thought we were talking about week day numbering in general.
     * <wito> Day 5 is a thursday, I think.
     * <wito> Nah, Day 5 feels like a thursday. :P
     * <wito> Which would put the apocalypse on a saturday?
     * <Starfyre> must be a thursday.  I was never able to get the hang of those.
     * <ZChris13> wito: seems about right to me
     * <wito> kevingranade: add four for thursday. ;)
     * <kevingranade> sounds like consensus to me
     * <kevingranade> Thursday it is */
    int day_since_game_start = to_days<int>( p - calendar::start_of_game_for( world ) );
    // % 7 gives (negative) days before, add 7 to get positive
    if( day_since_game_start < 0 ) {
        day_since_game_start = ( day_since_game_start % 7 ) + 7;
    }
    static constexpr weekdays start_day = weekdays::THURSDAY;
    const int result = day_since_game_start + static_cast<int>( start_day );
    return static_cast<weekdays>( result % 7 );
}

weekdays day_of_week( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return day_of_week( &world, p );
}

bool calendar::eternal_season( const ccb::sim::WorldRuntime &world ) noexcept
{
    return world.calendar_state().eternal_season;
}

bool calendar::eternal_season( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? eternal_season( *world ) : false;
}

bool calendar::eternal_night( const ccb::sim::WorldRuntime &world ) noexcept
{
    return world.calendar_state().eternal_night;
}

bool calendar::eternal_night( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? eternal_night( *world ) : false;
}

bool calendar::eternal_day( const ccb::sim::WorldRuntime &world ) noexcept
{
    return world.calendar_state().eternal_day;
}

bool calendar::eternal_day( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? eternal_day( *world ) : false;
}

time_duration calendar::year_length( const ccb::sim::WorldRuntime &world ) noexcept
{
    return season_length( world ) * 4;
}

time_duration calendar::year_length( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return season_length( world ) * 4;
}

time_duration calendar::season_length( const ccb::sim::WorldRuntime &world ) noexcept
{
    return time_duration::from_days( std::max( world.calendar_state().cur_season_length, 1 ) );
}

time_duration calendar::season_length( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? season_length( *world ) : 1_days;
}

void calendar::set_eternal_season( ccb::sim::WorldRuntime &world, bool is_eternal ) noexcept
{
    world.calendar_state().eternal_season = is_eternal;
}

void calendar::set_eternal_season( ccb::sim::WorldRuntime *const world, bool is_eternal ) noexcept
{
    if( world != nullptr ) {
        set_eternal_season( *world, is_eternal );
    }
}

void calendar::set_eternal_night( ccb::sim::WorldRuntime &world, bool is_eternal ) noexcept
{
    world.calendar_state().eternal_night = is_eternal;
}

void calendar::set_eternal_night( ccb::sim::WorldRuntime *const world, bool is_eternal ) noexcept
{
    if( world != nullptr ) {
        set_eternal_night( *world, is_eternal );
    }
}

void calendar::set_eternal_day( ccb::sim::WorldRuntime &world, bool is_eternal ) noexcept
{
    world.calendar_state().eternal_day = is_eternal;
}

void calendar::set_eternal_day( ccb::sim::WorldRuntime *const world, bool is_eternal ) noexcept
{
    if( world != nullptr ) {
        set_eternal_day( *world, is_eternal );
    }
}

void calendar::set_season_length( ccb::sim::WorldRuntime &world, const int dur ) noexcept
{
    world.calendar_state().cur_season_length = dur;
}

void calendar::set_season_length( ccb::sim::WorldRuntime *const world, const int dur ) noexcept
{
    if( world != nullptr ) {
        set_season_length( *world, dur );
    }
}

lat_long calendar::get_location( const ccb::sim::WorldRuntime &world ) noexcept
{
    const ccb::sim::CalendarState &cs = world.calendar_state();
    return { units::from_degrees( cs.location_latitude_deg ),
             units::from_degrees( cs.location_longitude_deg ) };
}

lat_long calendar::get_location( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? get_location( *world ) : lat_long{ 42.36_degrees, -71.06_degrees };
}

void calendar::set_location( ccb::sim::WorldRuntime &world, float latitude, float longitude ) noexcept
{
    ccb::sim::CalendarState &cs = world.calendar_state();
    cs.location_latitude_deg = latitude;
    cs.location_longitude_deg = longitude;
}

void calendar::set_location( ccb::sim::WorldRuntime *const world, float latitude,
                             float longitude ) noexcept
{
    if( world != nullptr ) {
        set_location( *world, latitude, longitude );
    }
}

void calendar::reset( ccb::sim::WorldRuntime &world ) noexcept
{
    ccb::sim::CalendarState &cs = world.calendar_state();
    const ccb::sim::CalendarState::LegacyExternalHooks saved_hooks = cs.legacy_hooks;
    cs = ccb::sim::CalendarState{};
    cs.legacy_hooks = saved_hooks;
    if( cs.legacy_hooks.write_start_of_cataclysm != nullptr ) {
        cs.legacy_hooks.write_start_of_cataclysm( cs.legacy_hooks.ctx,
                cs.start_of_cataclysm_turns );
    }
    if( cs.legacy_hooks.write_start_of_game != nullptr ) {
        cs.legacy_hooks.write_start_of_game( cs.legacy_hooks.ctx, cs.start_of_game_turns );
    }
    if( cs.legacy_hooks.write_initial_season != nullptr ) {
        cs.legacy_hooks.write_initial_season( cs.legacy_hooks.ctx, cs.initial_season );
    }
}

void calendar::reset( ccb::sim::WorldRuntime *const world ) noexcept
{
    if( world != nullptr ) {
        reset( *world );
    }
}

time_point calendar::start_of_cataclysm_for( const ccb::sim::WorldRuntime &world ) noexcept
{
    const ccb::sim::CalendarState &cs = world.calendar_state();
    if( cs.legacy_hooks.read_start_of_cataclysm != nullptr ) {
        return time_point::from_turn( static_cast<int>(
                                          cs.legacy_hooks.read_start_of_cataclysm( cs.legacy_hooks.ctx ) ) );
    }
    return time_point::from_turn( static_cast<int>( cs.start_of_cataclysm_turns ) );
}

time_point calendar::start_of_cataclysm_for( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? start_of_cataclysm_for( *world ) : calendar::turn_zero;
}

void calendar::set_start_of_cataclysm( ccb::sim::WorldRuntime &world, const time_point &tp ) noexcept
{
    ccb::sim::CalendarState &cs = world.calendar_state();
    cs.start_of_cataclysm_turns = to_turn<int>( tp );
    if( cs.legacy_hooks.write_start_of_cataclysm != nullptr ) {
        cs.legacy_hooks.write_start_of_cataclysm( cs.legacy_hooks.ctx,
                cs.start_of_cataclysm_turns );
    }
}

void calendar::set_start_of_cataclysm( ccb::sim::WorldRuntime *const world,
                                       const time_point &tp ) noexcept
{
    if( world != nullptr ) {
        set_start_of_cataclysm( *world, tp );
    }
}

time_point calendar::start_of_game_for( const ccb::sim::WorldRuntime &world ) noexcept
{
    const ccb::sim::CalendarState &cs = world.calendar_state();
    if( cs.legacy_hooks.read_start_of_game != nullptr ) {
        return time_point::from_turn( static_cast<int>(
                                          cs.legacy_hooks.read_start_of_game( cs.legacy_hooks.ctx ) ) );
    }
    return time_point::from_turn( static_cast<int>( cs.start_of_game_turns ) );
}

time_point calendar::start_of_game_for( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? start_of_game_for( *world ) : calendar::turn_zero;
}

void calendar::set_start_of_game( ccb::sim::WorldRuntime &world, const time_point &tp ) noexcept
{
    ccb::sim::CalendarState &cs = world.calendar_state();
    cs.start_of_game_turns = to_turn<int>( tp );
    if( cs.legacy_hooks.write_start_of_game != nullptr ) {
        cs.legacy_hooks.write_start_of_game( cs.legacy_hooks.ctx, cs.start_of_game_turns );
    }
}

void calendar::set_start_of_game( ccb::sim::WorldRuntime *const world, const time_point &tp ) noexcept
{
    if( world != nullptr ) {
        set_start_of_game( *world, tp );
    }
}

season_type calendar::initial_season_for( const ccb::sim::WorldRuntime &world ) noexcept
{
    const ccb::sim::CalendarState &cs = world.calendar_state();
    if( cs.legacy_hooks.read_initial_season != nullptr ) {
        return static_cast<season_type>(
                   cs.legacy_hooks.read_initial_season( cs.legacy_hooks.ctx ) );
    }
    return static_cast<season_type>( cs.initial_season );
}

season_type calendar::initial_season_for( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return world != nullptr ? initial_season_for( *world ) : SPRING;
}

void calendar::set_initial_season( ccb::sim::WorldRuntime &world, season_type s ) noexcept
{
    ccb::sim::CalendarState &cs = world.calendar_state();
    cs.initial_season = static_cast<int>( s );
    if( cs.legacy_hooks.write_initial_season != nullptr ) {
        cs.legacy_hooks.write_initial_season( cs.legacy_hooks.ctx, cs.initial_season );
    }
}

void calendar::set_initial_season( ccb::sim::WorldRuntime *const world, season_type s ) noexcept
{
    if( world != nullptr ) {
        set_initial_season( *world, s );
    }
}

static constexpr int real_world_season_length = 91;
static constexpr int default_season_length = real_world_season_length;

float calendar::season_ratio( const ccb::sim::WorldRuntime &world ) noexcept
{
    return to_days<float>( season_length( world ) ) / real_world_season_length;
}

float calendar::season_ratio( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return to_days<float>( season_length( world ) ) / real_world_season_length;
}

float calendar::season_from_default_ratio( const ccb::sim::WorldRuntime &world ) noexcept
{
    return to_days<float>( season_length( world ) ) / default_season_length;
}

float calendar::season_from_default_ratio( const ccb::sim::WorldRuntime *const world ) noexcept
{
    return to_days<float>( season_length( world ) ) / default_season_length;
}

time_point calendar::now( const ccb::sim::TurnClock &clock ) noexcept
{
    return time_point::from_turn( static_cast<int>( clock.current_turn() ) );
}

time_point calendar::now( const ccb::sim::WorldRuntime &rt ) noexcept
{
    return now( rt.clock() );
}

time_point calendar::now( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    return rt != nullptr ? now( *rt ) : calendar::turn_zero;
}

void calendar::set_now( ccb::sim::TurnClock &clock, const time_point &tp ) noexcept
{
    clock.set_turn( to_turn<int>( tp ) );
}

void calendar::set_now( ccb::sim::WorldRuntime &rt, const time_point &tp ) noexcept
{
    set_now( rt.clock(), tp );
}

void calendar::advance( ccb::sim::WorldRuntime &rt, const time_duration &delta ) noexcept
{
    rt.clock().advance( to_turns<int>( delta ) );
}

bool calendar::once_every( const time_point &current, const time_duration &event_frequency )
{
    return ( current - calendar::turn_zero ) % event_frequency == 0_turns;
}

bool calendar::once_every( const ccb::sim::TurnClock &clock, const time_duration &event_frequency )
{
    return once_every( now( clock ), event_frequency );
}

bool calendar::once_every( const ccb::sim::WorldRuntime &rt, const time_duration &event_frequency )
{
    return once_every( now( rt ), event_frequency );
}

bool calendar::once_every( const ccb::sim::WorldRuntime *const rt,
                           const time_duration &event_frequency )
{
    return once_every( now( rt ), event_frequency );
}

std::string calendar::name_season( season_type s )
{
    static const std::array<std::string, 5> season_names_untranslated = {{
            //~First letter is supposed to be uppercase
            std::string( translate_marker( "Spring" ) ),
            //~First letter is supposed to be uppercase
            std::string( translate_marker( "Summer" ) ),
            //~First letter is supposed to be uppercase
            std::string( translate_marker( "Autumn" ) ),
            //~First letter is supposed to be uppercase
            std::string( translate_marker( "Winter" ) ),
            std::string( translate_marker( "End times" ) )
        }
    };
    if( s >= SPRING && s <= WINTER ) {
        return _( season_names_untranslated[ s ] );
    }

    return _( season_names_untranslated[ 4 ] );
}

time_duration ccb::sim::random::range( const ccb::sim::WorldRuntime *const world,
                                       const time_duration lo, const time_duration hi )
{
    return time_duration::from_turns(
               ccb::sim::random::range( world, to_turns<int>( lo ), to_turns<int>( hi ) ) );
}

bool ccb::sim::random::ratio( const ccb::sim::WorldRuntime *const world,
                              const time_duration &a, const time_duration &b )
{
    return ccb::sim::random::ratio( world, to_turns<int>( a ), to_turns<int>( b ) );
}

constexpr const std::array<std::pair<std::string_view, time_duration>, 15> time_duration::units
= { {
        { "turns", 1_turns },
        { "turn", 1_turns },
        { "t", 1_turns },
        { "seconds", 1_seconds },
        { "second", 1_seconds },
        { "s", 1_seconds },
        { "minutes", 1_minutes },
        { "minute", 1_minutes },
        { "m", 1_minutes },
        { "hours", 1_hours },
        { "hour", 1_hours },
        { "h", 1_hours },
        { "days", 1_days },
        { "day", 1_days },
        { "d", 1_days },
        // TODO: maybe add seasons?
        // TODO: maybe add years? Those two things depend on season length!
    }
};

namespace
{
int regional_model_day( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const double fraction = time_past_new_year( world, p ) / calendar::year_length( world );
    return std::clamp( static_cast<int>( fraction * regional_climate::model_year_days ),
                       0, regional_climate::model_year_days - 1 );
}

std::pair<int, int> season_day_and_length( const ccb::sim::WorldRuntime *const world,
        const time_point &p, bool ignore_eternal = false )
{
    const int quarter_length = to_days<int>( calendar::season_length( world ) );
    const SeasonalCycleCache *const cache = find_seasonal_cycle_cache( world );
    if( cache == nullptr || !cache->local_season_cycle ||
        ( !ignore_eternal && calendar::eternal_season( world ) ) ) {
        return { day_of_season<int>( world, p ) + 1, quarter_length };
    }
    const auto &seasons = cache->local_season_cycle->air;
    const int day = regional_model_day( world, p );
    constexpr int year_days = regional_climate::model_year_days;
    int elapsed = 0;
    while( elapsed < year_days - 1 && seasons[( day - elapsed - 1 + year_days ) % year_days] ==
           seasons[day] ) {
        ++elapsed;
    }
    int length = elapsed + 1;
    if( length == year_days ) {
        return { to_days<int>( time_past_new_year( world, p ) ) + 1, quarter_length * 4 };
    }
    while( length < year_days && seasons[( day + length - elapsed ) % year_days] == seasons[day] ) {
        ++length;
    }
    const double scale = static_cast<double>( quarter_length * 4 ) / year_days;
    return { static_cast<int>( elapsed * scale ) + 1,
             std::max( 1, static_cast<int>( std::ceil( length * scale ) ) ) };
}
} // namespace

void regional_climate::set_calendar_location( ccb::sim::WorldRuntime &world,
        std::optional<coordinates> location )
{
    if( !location ) {
        world.calendar_state().seasonal_cycle_slot.reset();
        return;
    }
    // Daily normals are smooth across several kilometres. Quantize the lookup
    // so crossing one map square does not rebuild the annual cycle.
    location->latitude = std::round( location->latitude * 16 ) / 16;
    location->longitude = std::round( location->longitude * 16 ) / 16;
    SeasonalCycleCache &cache = get_or_create_seasonal_cycle_cache( world );
    if( cache.season_location && cache.season_location->latitude == location->latitude &&
        cache.season_location->longitude == location->longitude ) {
        return;
    }
    cache.season_location = location;
    const auto climate = at( *location );
    cache.local_season_cycle = climate ? std::optional<seasonal_cycle>( seasonal_calendar( *climate ) ) :
                               std::nullopt;
}

void regional_climate::set_calendar_location( ccb::sim::WorldRuntime *const world,
        std::optional<coordinates> location )
{
    if( world != nullptr ) {
        set_calendar_location( *world, std::move( location ) );
    }
}

season_type fixed_season_of_year( const ccb::sim::WorldRuntime *const world, const time_point &p,
                                  bool ignore_eternal_season )
{
    if( calendar::eternal_season( world ) && !ignore_eternal_season ) {
        // Keep the opening season even if the season length changes during play.
        return calendar::initial_season_for( world );
    }
    return static_cast<season_type>(
               to_turn<int>( p ) / to_turns<int>( calendar::season_length( world ) ) % 4 );
}

season_type fixed_season_of_year( const ccb::sim::WorldRuntime &world, const time_point &p,
                                  bool ignore_eternal_season )
{
    return fixed_season_of_year( &world, p, ignore_eternal_season );
}

season_type season_of_year( const ccb::sim::WorldRuntime *const world, const time_point &p,
                            bool ignore_eternal_season )
{
    const SeasonalCycleCache *const cache = find_seasonal_cycle_cache( world );
    if( cache != nullptr && cache->local_season_cycle &&
        ( ignore_eternal_season || !calendar::eternal_season( world ) ) ) {
        return cache->local_season_cycle->air[regional_model_day( world, p )];
    }
    return fixed_season_of_year( world, p, ignore_eternal_season );
}

season_type season_of_year( const ccb::sim::WorldRuntime &world, const time_point &p,
                            bool ignore_eternal_season )
{
    return season_of_year( &world, p, ignore_eternal_season );
}

season_type foliage_season_of_year( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const SeasonalCycleCache *const cache = find_seasonal_cycle_cache( world );
    if( cache != nullptr && cache->local_season_cycle && !calendar::eternal_season( world ) ) {
        return cache->local_season_cycle->foliage[regional_model_day( world, p )];
    }
    return fixed_season_of_year( world, p );
}

season_type foliage_season_of_year( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    return foliage_season_of_year( &world, p );
}

std::string to_string( const ccb::sim::WorldRuntime *const world, const time_point &p,
                       bool ignore_eternal_season )
{
    const int year = calendar::years_since_cataclysm( world, p ) + 1;
    const std::string time = to_string_time_of_day( p );
    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "SHOW_MONTHS" ) && calendar::year_length( world ) == 364_days ) {
        const std::pair<month, int> month_day = month_and_day( world, p );

        //~ 1 is the year, 2 is the month, 3 is the day, 4 is the time of the day in its usual format
        return string_format( _( "Year %1$d, %2$s %3$d %4$s" ), year, to_string( month_day.first ),
                              month_day.second, time );
    } else if( calendar::eternal_season( world ) && !ignore_eternal_season ) {
        const int day = to_days<int>( time_past_new_year( world, p ) );
        //~ 1 is the year, 2 is the day (of the *year*), 3 is the time of the day in its usual format
        return string_format( _( "Year %1$d, day %2$d %3$s" ), year, day, time );
    }
    const int day = season_day_and_length( world, p, ignore_eternal_season ).first;
    //~ 1 is the year, 2 is the season name, 3 is the day (of the season), 4 is the time of the day in its usual format
    return string_format( _( "Year %1$d, %2$s, day %3$d %4$s" ), year,
                          calendar::name_season( season_of_year( world, p, ignore_eternal_season ) ), day, time );

}

std::string to_string( const ccb::sim::WorldRuntime &world, const time_point &p,
                       bool ignore_eternal_season )
{
    return to_string( &world, p, ignore_eternal_season );
}

time_duration calendar::turn_zero_offset( const ccb::sim::WorldRuntime *const world ) noexcept
{
    // turn zero is the first day of spring, so the winter part of the year is otherwise not counted
    // Jan 31 days, Feb 30 days, seasons start on the 21th (so Mar 21)
    time_duration winter_at_start = 31_days + 30_days + 20_days;
    if( calendar::year_length( world ) == 364_days ) {
        return winter_at_start;
    }
    // just do something proportional for non-standard settings
    const time_duration season_len = calendar::season_length( world );
    double fraction = to_days<double>( winter_at_start ) / 91.0;
    return fraction * season_len;
}

time_duration calendar::turn_zero_offset( const ccb::sim::WorldRuntime &world ) noexcept
{
    return turn_zero_offset( &world );
}

int calendar::years_since_cataclysm( const ccb::sim::WorldRuntime *const world, time_point turn )
{
    return to_turn<int>( ( turn + turn_zero_offset( world ) ) / calendar::year_length( world ) );
}

int calendar::years_since_cataclysm( const ccb::sim::WorldRuntime &world, time_point turn )
{
    return years_since_cataclysm( &world, turn );
}

std::pair<month, int> month_and_day( const ccb::sim::WorldRuntime *const world, time_point turn )
{
    if( calendar::year_length( world ) != 364_days ) {
        return std::make_pair( month::UNKNOWN, to_days<int>( time_past_new_year( world, turn ) ) );
    }
    // months are:
    // Dec Jan Feb  Mar Apr May  Jun Jul Aug  Sep Oct Nov
    // each month has 30 days, except Jan/Apr/Jul/Oct have 31
    // seasons are:
    // Winter: Dec 21-Mar 20
    // Spring: Mar 21-Jun 20
    // Summer: Jun 21-Sep 20
    // Autumn: Sep 21-Dec 20
    static constexpr std::array<month, 12> months = {
        month::JANUARY, month::FEBRUARY, month::MARCH, month::APRIL, month::MAY, month::JUNE,
        month::JULY, month::AUGUST, month::SEPTEMBER, month::OCTOBER, month::NOVEMBER, month::DECEMBER
    };

    int day = to_days<int>( time_past_new_year( world, turn ) );
    // calculate which group (jan/feb/mar, apr/may/jun, etc) of month it is
    int month = ( day / 91 ) * 3;
    // then within the group, determine the actual month and day
    day %= 91;
    if( day < 31 ) {
        day += 1;
    } else if( day < 61 ) {
        month += 1;
        day = day - 31 + 1;
    } else {
        month += 2;
        day = day - 61 + 1;
    }
    return std::make_pair( months[month], day );
}

std::pair<month, int> month_and_day( const ccb::sim::WorldRuntime &world, time_point turn )
{
    return month_and_day( &world, turn );
}

std::string to_string( month m )
{
    static std::array<translation, 12> months = {
        to_translation( "month", "Jan" ), to_translation( "month", "Feb" ),
        to_translation( "month", "Mar" ), to_translation( "month", "Apr" ),
        to_translation( "month", "May" ), to_translation( "month", "Jun" ),
        to_translation( "month", "Jul" ), to_translation( "month", "Aug" ),
        to_translation( "month", "Sep" ), to_translation( "month", "Oct" ),
        to_translation( "month", "Nov" ), to_translation( "month", "Dec" )
    };

    static_assert( static_cast<month>( 0 ) == month::JANUARY, "month enum out of phase" );

    if( m == month::UNKNOWN ) {
        return _( "Cataclysm" );
    }

    return months[static_cast<int>( m )].translated();
}

std::string get_diary_time_since_str( const time_duration &turn_diff, time_accuracy acc,
                                      bool include_postfix )
{
    const int days = to_days<int>( turn_diff );
    const int hours = to_hours<int>( turn_diff ) % 24;
    const int minutes = to_minutes<int>( turn_diff ) % 60;
    std::string days_text;
    std::string hours_text;
    std::string minutes_text;
    switch( acc ) {
        case time_accuracy::FULL:
            if( days > 0 ) {
                days_text = string_format( n_gettext( "%d day, ", "%d days, ", days ), days );
            }
            if( hours > 0 ) {
                hours_text = string_format( n_gettext( "%d hour, ", "%d hours, ", hours ), hours );
            }
            minutes_text = string_format( n_gettext( "%d minute", "%d minutes", minutes ), minutes );
            break;
        case time_accuracy::PARTIAL:
            if( days > 0 ) {
                days_text = string_format( n_gettext( "%d day", "%d days", days ), days );
            } else if( hours > 0 ) {
                //~ Estimate of how much time has passed since the last entry
                days_text = _( "Less than a day" );
            } else {
                //~ Estimate of how much time has passed since the last entry
                days_text = _( "Not long" );
            }
            break;
        default:
            DebugLog( DebugLevel::D_WARNING, DebugClass::D_GAME )
                    << "Unknown time_accuracy " << io::enum_to_string<time_accuracy>( acc );
            [[fallthrough]];
        case time_accuracy::NUM_TIME_ACCURACY:
        case time_accuracy::NONE:
            //~ Estimate of how much time has passed since the last entry
            days_text = days > 0 ? _( "A long while" ) : hours > 0 ? _( "A while" ) : _( "A short while" );
            break;

    }
    if( include_postfix ) {
        //~ %1$s is xx days, %2$s is xx hours, %3$s is xx minutes
        return string_format( _( "%1$s%2$s%3$s since last entry" ), days_text, hours_text, minutes_text );
    }
    //~ %1$s is xx days, %2$s is xx hours, %3$s is xx minutes
    return string_format( _( "%1$s%2$s%3$s" ), days_text, hours_text, minutes_text );
}

std::string get_diary_time_str( const ccb::sim::WorldRuntime *const world, const time_point &turn,
                                time_accuracy acc )
{
    const int year = calendar::years_since_cataclysm( world, turn );
    const std::pair<month, int> month_day = month_and_day( world, turn );
    switch( acc ) {
        case time_accuracy::FULL:
            return to_string( world, turn );
        case time_accuracy::PARTIAL:
            if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                                   "SHOW_MONTHS" ) ) {
                // partial accuracy, able to see the sky
                //~ Time of year:
                //~ $1 = year since Cataclysm
                //~ $2 = month
                //~ $3 = day of month
                //~ $4 = approximate time of day
                return string_format( _( "Year %1$d, %2$s day %3$d, %4$s" ), year,
                                      to_string( month_day.first ), month_day.second,
                                      display::time_approx( world, turn ) );
            } else {
                //~ Time of year:
                //~ $1 = year since Cataclysm
                //~ $2 = season
                //~ $3 = day of season
                //~ $4 = approximate time of day
                return string_format( _( "Year %1$d, %2$s day %3$d, %4$s" ), year,
                                      calendar::name_season( season_of_year( world, turn ) ),
                                      season_day_and_length( world, turn ).first,
                                      display::time_approx( world, turn ) );
            }
        default:
            DebugLog( DebugLevel::D_WARNING, DebugClass::D_GAME )
                    << "Unknown time_accuracy " << io::enum_to_string<time_accuracy>( acc );
            [[fallthrough]];
        case time_accuracy::NUM_TIME_ACCURACY:
        case time_accuracy::NONE: {
            // normalized to 100 day seasons
            const auto [day, length] = season_day_and_length( world, turn );
            const int day_norm = ( day - 1 ) * 100 / length;
            std::string seas_point;
            if( day_norm < 33 ) {
                //~ Estimated point in the current season
                seas_point = pgettext( "time of season", "Early" );
            } else if( day_norm < 66 ) {
                //~ Estimated point in the current season
                seas_point = pgettext( "time of season", "Mid" );
            } else {
                //~ Estimated point in the current season
                seas_point = pgettext( "time of season", "Late" );
            }
            //~ Estimated day-of-season string: $1 = Early/Mid/Late, $2 = Spring/Summer/Fall/Winter
            std::string season = string_format( _( "%1$s %2$s" ), seas_point,
                                                calendar::name_season( season_of_year( world, turn ) ) );
            //~ Time of year: $1 = year since Cataclysm, $2 = season
            return string_format( _( "Year %1$d, %2$s" ), year, season );
        }
    }
    return std::string();
}

std::string get_diary_time_str( const ccb::sim::WorldRuntime &world, const time_point &turn,
                                time_accuracy acc )
{
    return get_diary_time_str( &world, turn, acc );
}

time_point::time_point()
{
    turn_ = 0;
}
