#pragma once
#ifndef CATA_SRC_CALENDAR_HDR_QUERIES_H
#define CATA_SRC_CALENDAR_HDR_QUERIES_H

#include <optional>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/units_fwd.h"

struct rl_vec2d;

namespace ccb::sim
{
class TurnClock;
class WorldRuntime;
} // namespace ccb::sim

/**
 * Convert the given number into a duration by calling the matching
 * `time_duration::from_*` function.
 */
/**@{*/
constexpr time_duration operator""_turns( const unsigned long long int v )
{
    return time_duration::from_turns( v );
}
constexpr time_duration operator""_seconds( const unsigned long long int v )
{
    return time_duration::from_seconds( v );
}
constexpr time_duration operator""_minutes( const unsigned long long int v )
{
    return time_duration::from_minutes( v );
}
constexpr time_duration operator""_hours( const unsigned long long int v )
{
    return time_duration::from_hours( v );
}
constexpr time_duration operator""_days( const unsigned long long int v )
{
    return time_duration::from_days( v );
}
constexpr time_duration operator""_weeks( const unsigned long long int v )
{
    return time_duration::from_weeks( v );
}
/**@}*/

namespace calendar
{
/** Current simulation time of an explicit turn clock / world runtime. */
time_point now( const ccb::sim::TurnClock &clock ) noexcept;
time_point now( const ccb::sim::WorldRuntime &rt ) noexcept;
time_point now( const ccb::sim::WorldRuntime *rt ) noexcept;
void set_now( ccb::sim::TurnClock &clock, const time_point &tp ) noexcept;
void set_now( ccb::sim::WorldRuntime &rt, const time_point &tp ) noexcept;
void advance( ccb::sim::WorldRuntime &rt, const time_duration &delta ) noexcept;

/** Rate-limiting predicates against an explicit time source. */
bool once_every( const time_point &current, const time_duration &event_frequency );
bool once_every( const ccb::sim::TurnClock &clock, const time_duration &event_frequency );
bool once_every( const ccb::sim::WorldRuntime &rt, const time_duration &event_frequency );
bool once_every( const ccb::sim::WorldRuntime *rt, const time_duration &event_frequency );
} // namespace calendar

/**
 * Returns a string showing a duration. The string contains at most two numbers
 * along with their units. E.g. 3661 seconds will return "1 hour and 1 minute"
 * (the 1 additional second is clipped). An input of 3601 will return "1 hour"
 * (the second is clipped again and the number of additional minutes would be
 * 0 so it's skipped).
 * @param compact True for compact display of time. Example: 1 min 15 secs
 */
std::string to_string( const ccb::sim::WorldRuntime &world, const time_duration &d,
                       bool compact = false );
std::string to_string( const ccb::sim::WorldRuntime *world, const time_duration &d,
                       bool compact = false );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string( const time_duration &d, bool compact = false );

enum class clipped_align : int {
    none,
    right,
    compact
};

enum class clipped_unit : int {
    forever,
    second,
    minute,
    hour,
    day,
    week,
    season,
    year,
};

/**
 * Returns a value representing the passed in duration truncated to an appropriate unit
 * along with the unit in question.
 * "10 days" or "1 minute".
 * The chosen unit will be the smallest unit, that is at least as much as the
 * given duration. E.g. an input of 60 minutes will return "1 hour", an input of
 * 59 minutes will return "59 minutes".
 */
std::pair<int, clipped_unit> clipped_time( const ccb::sim::WorldRuntime &world,
        const time_duration &d );
std::pair<int, clipped_unit> clipped_time( const ccb::sim::WorldRuntime *world,
        const time_duration &d );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<int, clipped_unit> clipped_time( const time_duration &d );

/**
 * Returns a string showing a duration as whole number of appropriate units, e.g.
 * "10 days" or "1 minute".
 * The chosen unit will be the smallest unit, that is at least as much as the
 * given duration. E.g. an input of 60 minutes will return "1 hour", an input of
 * 59 minutes will return "59 minutes".
 * @param align none, right, or compact.
 */
std::string to_string_clipped( const ccb::sim::WorldRuntime &world, const time_duration &d,
                               clipped_align align = clipped_align::none );
std::string to_string_clipped( const ccb::sim::WorldRuntime *world, const time_duration &d,
                               clipped_align align = clipped_align::none );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string_clipped( const time_duration &d,
                               clipped_align align = clipped_align::none );
/**
 * Returns approximate duration.
 * @param verbose If true, 'less than' and 'more than' will be printed instead of '<' and '>' respectively.
 */
std::string to_string_approx( const ccb::sim::WorldRuntime &world, const time_duration &dur,
                              bool verbose = true );
std::string to_string_approx( const ccb::sim::WorldRuntime *world, const time_duration &dur,
                              bool verbose = true );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string_approx( const time_duration &dur, bool verbose = true );
/**
 * Returns a string that is writable to JSON that is also readable from JSON
 */
std::string to_string_writable( const time_duration &dur );

inline time_duration time_past_midnight( const time_point &p )
{
    const time_duration elapsed = ( p - calendar::turn_zero ) % 1_days;
    return elapsed < 0_turns ? elapsed + 1_days : elapsed;
}

inline time_duration time_past_new_year( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    const time_duration year = calendar::year_length( world );
    const time_duration elapsed = ( p - calendar::turn_zero + calendar::turn_zero_offset( world ) ) % year;
    return elapsed < 0_turns ? elapsed + year : elapsed;
}

inline time_duration time_past_new_year( const ccb::sim::WorldRuntime *const world,
        const time_point &p )
{
    const time_duration year = calendar::year_length( world );
    const time_duration elapsed = ( p - calendar::turn_zero + calendar::turn_zero_offset( world ) ) % year;
    return elapsed < 0_turns ? elapsed + year : elapsed;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration time_past_new_year( const time_point &p );

template<typename T>
inline T minute_of_hour( const time_point &p )
{
    return to_minutes<T>( time_past_midnight( p ) % 1_hours );
}

template<typename T>
inline T hour_of_day( const time_point &p )
{
    return to_hours<T>( time_past_midnight( p ) );
}

/// This uses the current season length.
template<typename T>
inline T day_of_season( const ccb::sim::WorldRuntime &world, const time_point &p )
{
    const time_duration season = calendar::season_length( world );
    const time_duration elapsed = ( p - calendar::turn_zero ) % season;
    return to_days<T>( elapsed < 0_turns ? elapsed + season : elapsed );
}

template<typename T>
inline T day_of_season( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    const time_duration season = calendar::season_length( world );
    const time_duration elapsed = ( p - calendar::turn_zero ) % season;
    return to_days<T>( elapsed < 0_turns ? elapsed + season : elapsed );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
template<typename T>
T day_of_season( const time_point &p );

/// @returns The season of the of the given time point. Returns the same season for
/// any input if the calendar::eternal_season yields true.
/// With ignore_eternal_season, use the date itself (e.g. when choosing an opening date).
season_type season_of_year( const ccb::sim::WorldRuntime &world, const time_point &p,
                            bool ignore_eternal_season = false );
season_type season_of_year( const ccb::sim::WorldRuntime *world, const time_point &p,
                            bool ignore_eternal_season = false );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type season_of_year( const time_point &p, bool ignore_eternal_season = false );

season_type fixed_season_of_year( const ccb::sim::WorldRuntime &world, const time_point &p,
                                  bool ignore_eternal_season = false );
season_type fixed_season_of_year( const ccb::sim::WorldRuntime *world, const time_point &p,
                                  bool ignore_eternal_season = false );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type fixed_season_of_year( const time_point &p, bool ignore_eternal_season = false );

season_type foliage_season_of_year( const ccb::sim::WorldRuntime &world, const time_point &p );
season_type foliage_season_of_year( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type foliage_season_of_year( const time_point &p );

std::optional<time_duration> time_until_season_change( const ccb::sim::WorldRuntime &world,
        const time_point &p );
std::optional<time_duration> time_until_season_change( const ccb::sim::WorldRuntime *world,
        const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::optional<time_duration> time_until_season_change( const time_point &p );

/// @returns The time point formatted to be shown to the player. Contains year, season, day and time of day.
/// With ignore_eternal_season, show the date's season even before the game starts.
std::string to_string( const ccb::sim::WorldRuntime &world, const time_point &p,
                       bool ignore_eternal_season = false );
std::string to_string( const ccb::sim::WorldRuntime *world, const time_point &p,
                       bool ignore_eternal_season = false );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string( const time_point &p, bool ignore_eternal_season = false );

/// @returns The time point formatted to be shown to the player. Contains only the time of day, not the year, day or season.
std::string to_string_time_of_day( const time_point &p );
/** Time approximation based on the player's timekeeping capability, formatted for diary pages **/
std::string get_diary_time_str( const ccb::sim::WorldRuntime &world, const time_point &turn,
                                time_accuracy acc );
std::string get_diary_time_str( const ccb::sim::WorldRuntime *world, const time_point &turn,
                                time_accuracy acc );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string get_diary_time_str( const time_point &turn, time_accuracy acc );
/** Time approximation based on the player's timekeeping capability, formatted for diary pages **/
std::string get_diary_time_since_str( const time_duration &turn_diff, time_accuracy acc,
                                      bool include_postfix = true );
/** Returns the default duration of a lunar month (duration between syzygies) */
time_duration lunar_month();
/** Returns the current phase of the moon. */
moon_phase get_moon_phase( const ccb::sim::WorldRuntime &world, const time_point &p );
moon_phase get_moon_phase( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
moon_phase get_moon_phase( const time_point &p );
/** Returns the current sunrise time based on the time of year. */
time_point sunrise( const ccb::sim::WorldRuntime &world, const time_point &p );
time_point sunrise( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point sunrise( const time_point &p );
/** Returns the current sunset time based on the time of year. */
time_point sunset( const ccb::sim::WorldRuntime &world, const time_point &p );
time_point sunset( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point sunset( const time_point &p );
/** Returns the time it gets light based on sunrise */
time_point daylight_time( const ccb::sim::WorldRuntime &world, const time_point &p );
time_point daylight_time( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point daylight_time( const time_point &p );
/** Returns the time it gets dark based on sunset */
time_point night_time( const ccb::sim::WorldRuntime &world, const time_point &p );
time_point night_time( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point night_time( const time_point &p );
/** Returns the time when the clock displays 12:00 */
time_point noon( const time_point &p );
/** Returns true if it's currently night time - after dusk and before dawn. */
bool is_night( const ccb::sim::WorldRuntime &world, const time_point &p );
bool is_night( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_night( const time_point &p );
/** Returns true if it's currently day time - after dawn and before dusk. */
bool is_day( const ccb::sim::WorldRuntime &world, const time_point &p );
bool is_day( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_day( const time_point &p );
/** Returns true if it's currently dusk - between sunset and twilight_duration after sunset. */
bool is_dusk( const ccb::sim::WorldRuntime &world, const time_point &p );
bool is_dusk( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_dusk( const time_point &p );
/** Returns true if it's currently dawn - between sunrise and twilight_duration after sunrise. */
bool is_dawn( const ccb::sim::WorldRuntime &world, const time_point &p );
bool is_dawn( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_dawn( const time_point &p );
/** Returns true if it's currently dusk or dawn */
bool is_twilight( const ccb::sim::WorldRuntime &world, const time_point &p );
bool is_twilight( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_twilight( const time_point &p );
/** How much light is provided in full daylight */
float default_daylight_level();
/* Irradiance (W/m2) on clear day when sun is at 90 degrees */
float max_sun_irradiance();
/** Returns the current sunlight.
 *  Based entirely on astronomical circumstances; does not account for e.g.
 *  weather.
 *  For most situations you actually want to call the below function which also
 *  includes moonlight. */
float sun_light_at( const ccb::sim::WorldRuntime &world, const time_point &p );
float sun_light_at( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_light_at( const time_point &p );
float moon_light_at( const ccb::sim::WorldRuntime &world, const time_point &p );
float moon_light_at( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float moon_light_at( const time_point &p );

/* Returns sun irradiance (W/m2) on a flat surface*/
float sun_irradiance( const ccb::sim::WorldRuntime &world, const time_point &p );
float sun_irradiance( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_irradiance( const time_point &p );

/** Returns the current sunlight plus moonlight level.
 *  Based entirely on astronomical circumstances; does not account for e.g.
 *  weather. */
float sun_moon_light_at( const ccb::sim::WorldRuntime &world, const time_point &p );
float sun_moon_light_at( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_moon_light_at( const time_point &p );
/** How much light is provided at the solar noon nearest to given time */
float sun_moon_light_at_noon_near( const ccb::sim::WorldRuntime &world, const time_point &p );
float sun_moon_light_at_noon_near( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_moon_light_at_noon_near( const time_point &p );

std::pair<units::angle, units::angle> sun_azimuth_altitude( const ccb::sim::WorldRuntime &world,
        time_point );
std::pair<units::angle, units::angle> sun_azimuth_altitude( const ccb::sim::WorldRuntime *world,
        time_point );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<units::angle, units::angle> sun_azimuth_altitude( time_point );

/** Returns the offset by which a ray of sunlight would move when shifting down
 * one z-level, or nullopt if the sun is below the horizon.
 */
std::optional<rl_vec2d> sunlight_angle( const ccb::sim::WorldRuntime &world,
                                        const time_point & );
std::optional<rl_vec2d> sunlight_angle( const ccb::sim::WorldRuntime *world,
                                        const time_point & );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::optional<rl_vec2d> sunlight_angle( const time_point & );

enum class weekdays : int {
    SUNDAY = 0,
    MONDAY,
    TUESDAY,
    WEDNESDAY,
    THURSDAY,
    FRIDAY,
    SATURDAY,
};

weekdays day_of_week( const ccb::sim::WorldRuntime &world, const time_point &p );
weekdays day_of_week( const ccb::sim::WorldRuntime *world, const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
weekdays day_of_week( const time_point &p );
std::string to_string( const weekdays &d );

enum class month : int {
    JANUARY = 0,
    FEBRUARY,
    MARCH,
    APRIL,
    MAY,
    JUNE,
    JULY,
    AUGUST,
    SEPTEMBER,
    OCTOBER,
    NOVEMBER,
    DECEMBER,
    UNKNOWN
};

std::pair<month, int> month_and_day( const ccb::sim::WorldRuntime &world, time_point );
std::pair<month, int> month_and_day( const ccb::sim::WorldRuntime *world, time_point );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<month, int> month_and_day( time_point );
std::string to_string( month m );


// To support the eternal season option we create a strong typedef of timepoint
// which is a season_effective_time.  This converts a regular time to a time
// which would be relevant for sun position and weather calculations.  Normally
// the two times are the same, but when eternal seasons are used the effective
// time is always set to the same day, so that the sun position and weather
// doesn't change from day to day.
struct season_effective_time {
    season_effective_time() = default;
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    explicit season_effective_time( const time_point & );
    season_effective_time( const ccb::sim::WorldRuntime &world, const time_point & );
    season_effective_time( const ccb::sim::WorldRuntime *world, const time_point & );
    time_point t;
};

#endif // CATA_SRC_CALENDAR_HDR_QUERIES_H
