#pragma once
#ifndef CATA_SRC_CALENDAR_H
#define CATA_SRC_CALENDAR_H

#include <array>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <climits>

#include "domains/systems/units_fwd.h"

class JsonOut;
class JsonValue;
struct lat_long;
struct rl_vec2d;
class time_duration;
class time_point;
namespace ccb::sim
{
class TurnClock;
class WorldRuntime;
} // namespace ccb::sim
template<typename T> struct enum_traits;

/** Real world seasons */
enum season_type {
    SPRING = 0,
    SUMMER = 1,
    AUTUMN = 2,
    WINTER = 3,
    NUM_SEASONS
};

template<>
struct enum_traits<season_type> {
    static constexpr season_type last = season_type::NUM_SEASONS;
};

/** Phases of the moon */
enum moon_phase {
    /** New (completely dark) moon */
    MOON_NEW = 0,
    /** One quarter of moon lit, amount lit is increasing every day */
    MOON_WAXING_CRESCENT,
    /** One half of moon lit, amount lit is increasing every day */
    MOON_HALF_MOON_WAXING,
    /** Three quarters of moon lit, amount lit is increasing every day */
    MOON_WAXING_GIBBOUS,
    /** Full moon */
    MOON_FULL,
    /** Three quarters of moon lit, amount lit decreases every day */
    MOON_WANING_GIBBOUS,
    /** Half of moon is lit, amount lit decreases every day */
    MOON_HALF_MOON_WANING,
    /** One quarter of moon lit, amount lit decreases every day */
    MOON_WANING_CRESCENT,
    /** Not a valid moon phase, but can be used for iterating through enum */
    MOON_PHASE_MAX
};

inline auto format_as( moon_phase mp )
{
    return static_cast<std::underlying_type_t<moon_phase>>( mp );
}

enum class time_accuracy {
    /** No accuracy, no idea what time it is **/
    NONE = 0,
    /** Estimated time, can see the sky **/
    PARTIAL = 1,
    /** Full accuracy, using a timekeeping device **/
    FULL = 2,
    /** Unused, only for string conversions **/
    NUM_TIME_ACCURACY
};

template<>
struct enum_traits<time_accuracy> {
    static constexpr time_accuracy last = time_accuracy::NUM_TIME_ACCURACY;
};

/**
 * Time keeping class
 *
 * Encapsulates the current time of day, date, and year.  Also tracks seasonal variation in day
 * length, the passing of the seasons themselves, and the phases of the moon.
 */
namespace calendar
{
/**
 * Predicate to handle rate-limiting. Returns `true` after every @p event_frequency duration.
 * The clock/world/time_point overloads are declared after time_point is defined below.
 */

/**
 * A number that represents the longest possible action.
 *
 * This number should be regarded as a number of turns, and can safely be converted to a
 * number of seconds or moves (movement points) without integer overflow.  If used to
 * represent a larger unit (hours/days/years), then this will result in integer overflow.
 */
extern const int INDEFINITELY_LONG;

/// @returns Whether the eternal season is enabled.
bool eternal_season( const ccb::sim::WorldRuntime &world ) noexcept;
bool eternal_season( const ccb::sim::WorldRuntime *world ) noexcept;
void set_eternal_season( ccb::sim::WorldRuntime &world, bool is_eternal_season ) noexcept;
void set_eternal_season( ccb::sim::WorldRuntime *world, bool is_eternal_season ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool eternal_season();
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_eternal_season( bool is_eternal_season );

/// @returns Whether the eternal night is enabled.
bool eternal_night( const ccb::sim::WorldRuntime &world ) noexcept;
bool eternal_night( const ccb::sim::WorldRuntime *world ) noexcept;
void set_eternal_night( ccb::sim::WorldRuntime &world, bool is_eternal_night ) noexcept;
void set_eternal_night( ccb::sim::WorldRuntime *world, bool is_eternal_night ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool eternal_night();
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_eternal_night( bool is_eternal_night );

/// @returns Whether the eternal day is enabled.
bool eternal_day( const ccb::sim::WorldRuntime &world ) noexcept;
bool eternal_day( const ccb::sim::WorldRuntime *world ) noexcept;
void set_eternal_day( ccb::sim::WorldRuntime &world, bool is_eternal_day ) noexcept;
void set_eternal_day( ccb::sim::WorldRuntime *world, bool is_eternal_day ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool eternal_day();
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_eternal_day( bool is_eternal_day );

/** @returns Time in a year, (configured in current world settings) */
time_duration year_length( const ccb::sim::WorldRuntime &world ) noexcept;
time_duration year_length( const ccb::sim::WorldRuntime *world ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration year_length();

/** @returns Time of a season (configured in current world settings) */
time_duration season_length( const ccb::sim::WorldRuntime &world ) noexcept;
time_duration season_length( const ccb::sim::WorldRuntime *world ) noexcept;
void set_season_length( ccb::sim::WorldRuntime &world, int dur ) noexcept;
void set_season_length( ccb::sim::WorldRuntime *world, int dur ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration season_length();
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_season_length( int dur );

lat_long get_location( const ccb::sim::WorldRuntime &world ) noexcept;
lat_long get_location( const ccb::sim::WorldRuntime *world ) noexcept;
void set_location( ccb::sim::WorldRuntime &world, float latitude, float longitude ) noexcept;
void set_location( ccb::sim::WorldRuntime *world, float latitude, float longitude ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
lat_long get_location();
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_location( float latitude, float longitude );

void reset( ccb::sim::WorldRuntime &world ) noexcept;
void reset( ccb::sim::WorldRuntime *world ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void reset();

// time from the start of the year to calendar::turn_zero
time_duration turn_zero_offset( const ccb::sim::WorldRuntime &world ) noexcept;
time_duration turn_zero_offset( const ccb::sim::WorldRuntime *world ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration turn_zero_offset();
int years_since_cataclysm( const ccb::sim::WorldRuntime &world, time_point );
int years_since_cataclysm( const ccb::sim::WorldRuntime *world, time_point );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
int years_since_cataclysm( time_point );

/// @returns relative length of game season to real life season.
float season_ratio( const ccb::sim::WorldRuntime &world ) noexcept;
float season_ratio( const ccb::sim::WorldRuntime *world ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float season_ratio();

/**
 * @returns ratio of actual season length (a world option) to default season length. This
 * should be used to convert JSON values (that assume the default for the season length
 * option) to actual in-game length.
 */
float season_from_default_ratio( const ccb::sim::WorldRuntime &world ) noexcept;
float season_from_default_ratio( const ccb::sim::WorldRuntime *world ) noexcept;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
float season_from_default_ratio();

/** Returns the translated name of the season (with first letter being uppercase). */
std::string name_season( season_type s );

// STEP3-LEGACY-WRAPPER (LF-ONLY)
extern time_point start_of_cataclysm;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
extern time_point start_of_game;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
extern season_type initial_season;

time_point start_of_cataclysm_for( const ccb::sim::WorldRuntime &world ) noexcept;
time_point start_of_cataclysm_for( const ccb::sim::WorldRuntime *world ) noexcept;
void set_start_of_cataclysm( ccb::sim::WorldRuntime &world, const time_point &tp ) noexcept;
void set_start_of_cataclysm( ccb::sim::WorldRuntime *world, const time_point &tp ) noexcept;
time_point start_of_game_for( const ccb::sim::WorldRuntime &world ) noexcept;
time_point start_of_game_for( const ccb::sim::WorldRuntime *world ) noexcept;
void set_start_of_game( ccb::sim::WorldRuntime &world, const time_point &tp ) noexcept;
void set_start_of_game( ccb::sim::WorldRuntime *world, const time_point &tp ) noexcept;
season_type initial_season_for( const ccb::sim::WorldRuntime &world ) noexcept;
season_type initial_season_for( const ccb::sim::WorldRuntime *world ) noexcept;
void set_initial_season( ccb::sim::WorldRuntime &world, season_type s ) noexcept;
void set_initial_season( ccb::sim::WorldRuntime *world, season_type s ) noexcept;

} // namespace calendar

template<typename T>
constexpr T to_turns( const time_duration &duration );
template<typename T>
constexpr T to_seconds( const time_duration &duration );
template<typename T>
constexpr T to_minutes( const time_duration &duration );
template<typename T>
constexpr T to_hours( const time_duration &duration );
template<typename T>
constexpr T to_days( const time_duration &duration );
template<typename T>
constexpr T to_weeks( const time_duration &duration );
template<typename T>
constexpr T to_moves( const time_duration &duration );

template<typename T>
constexpr T to_turn( const time_point &point );

template<typename T>
constexpr time_duration operator/( const time_duration &lhs, T rhs );
template<typename T>
inline time_duration &operator/=( time_duration &lhs, T rhs );
template<typename T>
constexpr time_duration operator*( const time_duration &lhs, T rhs );
template<typename T>
constexpr time_duration operator*( T lhs, const time_duration &rhs );
template<typename T>
inline time_duration &operator*=( time_duration &lhs, T rhs );

/**
 * A duration defined as a number of specific time units.
 * Currently it stores the number (as integer) of turns.
 * Note: currently variable season length is ignored by this class (N turns are
 * always N turns) and there is no way to create an instance from units larger
 * than days (e.g. seasons or years) and no way to convert a duration into those
 * units directly. (You can still use @ref calendar to do this.)
 *
 * Operators for time points and time duration are defined as one may expect them:
 * -duration ==> duration (inverse)
 * point - point ==> duration (duration between to points in time)
 * point + duration ==> point (the revers of above)
 * point - duration ==> point (same as: point + -duration)
 * duration + duration ==> duration
 * duration - duration ==> duration (same as: duration + -duration)
 * duration * scalar ==> duration (simple scaling yields a double with precise value)
 * scalar * duration ==> duration (same as above)
 * duration / duration ==> scalar (revers of above)
 * duration / scalar ==> duration (same as: duration * 1/scalar)
 * duration % duration ==> duration ("remainder" of duration / some integer)
 * Also shortcuts: += and -= and *= and /=
 */
class time_duration
{
    private:
        friend class time_point;
        int turns_;

        explicit constexpr time_duration( const int t ) : turns_( t ) { }

    public:
        time_duration() : turns_( 0 ) {}

        void serialize( JsonOut &jsout ) const;
        void deserialize( const JsonValue &jsin );

        /**
         * Named constructors to get a duration representing a multiple of the named time
         * units. Note that a duration is stored as integer number of turns, so
         * `from_minutes( 0.0001 )` will be stored as "0 turns".
         * The template type is used for the conversion from given time unit to turns, so
         * `from_hours( 0.5 )` will yield "1800 turns".
         * Conversion of units greater than days (seasons) is not supported because they
         * depend on option settings ("season length").
         */
        /**@{*/
        template<typename T>
        static constexpr time_duration from_turns( const T t ) {
            return time_duration( t );
        }
        template<typename T>
        static constexpr time_duration from_moves( const T t ) {
            return time_duration( t / 100 );
        }
        template<typename T>
        static constexpr time_duration from_seconds( const T t ) {
            return time_duration( t );
        }
        template<typename T>
        static constexpr time_duration from_minutes( const T m ) {
            return from_turns( m * 60 );
        }
        template<typename T>
        static constexpr time_duration from_hours( const T h ) {
            return from_minutes( h * 60 );
        }
        template<typename T>
        static constexpr time_duration from_days( const T d ) {
            return from_hours( d * 24 );
        }
        template<typename T>
        static constexpr time_duration from_weeks( const T d ) {
            return from_days( d * 7 );
        }
        /**@}*/

        /**
         * Converts the duration to an amount of the given units. The conversions are
         * done with values of the given template type. That means using an integer
         * type (e.g. `int`) will return a truncated value (amount of *full* minutes
         * that make up the duration, discarding the remainder).
         * Calling `to_minutes<double>` will return a precise number.
         * Example:
         * `to_hours<int>( from_minutes( 90 ) ) == 1`
         * `to_hours<double>( from_minutes( 90 ) ) == 1.5`
         */
        /**@{*/
        template<typename T>
        friend constexpr T to_turns( const time_duration &duration ) {
            return duration.turns_;
        }
        template<typename T>
        friend constexpr T to_seconds( const time_duration &duration ) {
            return duration.turns_;
        }
        template<typename T>
        friend constexpr T to_minutes( const time_duration &duration ) {
            return static_cast<T>( duration.turns_ ) / static_cast<T>( 60 );
        }
        template<typename T>
        friend constexpr T to_hours( const time_duration &duration ) {
            return static_cast<T>( duration.turns_ ) / static_cast<T>( 60 * 60 );
        }
        template<typename T>
        friend constexpr T to_days( const time_duration &duration ) {
            return static_cast<T>( duration.turns_ ) / static_cast<T>( 60 * 60 * 24 );
        }
        template<typename T>
        friend constexpr T to_weeks( const time_duration &duration ) {
            return static_cast<T>( duration.turns_ ) / static_cast<T>( 60 * 60 * 24 * 7 );
        }
        template<typename T>
        friend constexpr T to_moves( const time_duration &duration ) {
            return to_turns<int>( duration ) * 100;
        }
        /**@{*/

        constexpr bool operator<( const time_duration &rhs ) const {
            return turns_ < rhs.turns_;
        }
        constexpr bool operator<=( const time_duration &rhs ) const {
            return turns_ <= rhs.turns_;
        }
        constexpr bool operator>( const time_duration &rhs ) const {
            return turns_ > rhs.turns_;
        }
        constexpr bool operator>=( const time_duration &rhs ) const {
            return turns_ >= rhs.turns_;
        }
        constexpr bool operator==( const time_duration &rhs ) const {
            return turns_ == rhs.turns_;
        }
        constexpr bool operator!=( const time_duration &rhs ) const {
            return turns_ != rhs.turns_;
        }

        friend constexpr time_duration operator-( const time_duration &duration ) {
            return time_duration( -duration.turns_ );
        }
        friend constexpr time_duration operator+( const time_duration &lhs, const time_duration &rhs ) {
            return time_duration( lhs.turns_ + rhs.turns_ );
        }
        friend time_duration &operator+=( time_duration &lhs, const time_duration &rhs ) {
            return lhs = time_duration( lhs.turns_ + rhs.turns_ );
        }
        friend constexpr time_duration operator-( const time_duration &lhs, const time_duration &rhs ) {
            return time_duration( lhs.turns_ - rhs.turns_ );
        }
        friend time_duration &operator-=( time_duration &lhs, const time_duration &rhs ) {
            return lhs = time_duration( lhs.turns_ - rhs.turns_ );
        }
        // Using double here because it has the highest precision. Callers can cast it to whatever they want.
        friend double operator/( const time_duration &lhs, const time_duration &rhs ) {
            return static_cast<double>( lhs.turns_ ) / static_cast<double>( rhs.turns_ );
        }
        template<typename T>
        friend constexpr time_duration operator/( const time_duration &lhs, const T rhs ) {
            return time_duration( lhs.turns_ / rhs );
        }
        template<typename T>
        friend time_duration &operator/=( time_duration &lhs, const T rhs ) {
            return lhs = time_duration( lhs.turns_ / rhs );
        }
        template<typename T>
        friend constexpr time_duration operator*( const time_duration &lhs, const T rhs ) {
            return time_duration( lhs.turns_ * rhs );
        }
        template<typename T>
        friend constexpr time_duration operator*( const T lhs, const time_duration &rhs ) {
            return time_duration( lhs * rhs.turns_ );
        }
        template<typename T>
        friend time_duration &operator*=( time_duration &lhs, const T rhs ) {
            return lhs = time_duration( lhs.turns_ * rhs );
        }
        friend time_duration operator%( const time_duration &lhs, const time_duration &rhs ) {
            return time_duration( lhs.turns_ % rhs.turns_ );
        }

        static const std::array<std::pair<std::string_view, time_duration>, 15> units;
};

namespace ccb::sim::random
{
time_duration range( const ccb::sim::WorldRuntime *world, time_duration lo, time_duration hi );
bool ratio( const ccb::sim::WorldRuntime *world, const time_duration &a, const time_duration &b );
} // namespace ccb::sim::random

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

/**
 * A point in the game time. Use `calendar::turn` to get the current point.
 * Modify it by adding/subtracting @ref time_duration.
 * This can be compared with the usual comparison operators.
 * It can be (de)serialized via JSON.
 *
 * Note that it does not handle variable sized season length. Changing the
 * season length has no effect on it.
 */
class time_point
{
    private:
        friend class time_duration;
        int turn_;

    public:
        time_point();
        // TODO: make private
        explicit constexpr time_point( const int t ) : turn_( t ) { }

        // TODO: remove this, nobody should need it, one should use a constant `time_point`
        // (representing turn 0) and a `time_duration` instead.
        static constexpr time_point from_turn( const int t ) {
            return time_point( t );
        }

        void serialize( JsonOut &jsout ) const;
        void deserialize( int );

        // TODO: try to get rid of this
        template<typename T>
        friend constexpr T to_turn( const time_point &point ) {
            return point.turn_;
        }

        friend constexpr inline bool operator<( const time_point &lhs, const time_point &rhs ) {
            return to_turn<int>( lhs ) < to_turn<int>( rhs );
        }
        friend constexpr inline bool operator<=( const time_point &lhs, const time_point &rhs ) {
            return to_turn<int>( lhs ) <= to_turn<int>( rhs );
        }
        friend constexpr inline bool operator>( const time_point &lhs, const time_point &rhs ) {
            return to_turn<int>( lhs ) > to_turn<int>( rhs );
        }
        friend constexpr inline bool operator>=( const time_point &lhs, const time_point &rhs ) {
            return to_turn<int>( lhs ) >= to_turn<int>( rhs );
        }
        friend constexpr inline bool operator==( const time_point &lhs, const time_point &rhs ) {
            return to_turn<int>( lhs ) == to_turn<int>( rhs );
        }
        friend constexpr inline bool operator!=( const time_point &lhs, const time_point &rhs ) {
            return to_turn<int>( lhs ) != to_turn<int>( rhs );
        }

        friend constexpr inline time_duration operator-(
            const time_point &lhs, const time_point &rhs ) {
            return time_duration::from_turns( to_turn<int>( lhs ) - to_turn<int>( rhs ) );
        }
        friend constexpr inline time_point operator+(
            const time_point &lhs, const time_duration &rhs ) {
            return time_point::from_turn( to_turn<int>( lhs ) + to_turns<int>( rhs ) );
        }
        friend time_point inline &operator+=( time_point &lhs, const time_duration &rhs ) {
            return lhs = time_point::from_turn( to_turn<int>( lhs ) + to_turns<int>( rhs ) );
        }
        friend constexpr inline time_point operator-(
            const time_point &lhs, const time_duration &rhs ) {
            return time_point::from_turn( to_turn<int>( lhs ) - to_turns<int>( rhs ) );
        }
        friend time_point inline &operator-=( time_point &lhs, const time_duration &rhs ) {
            return lhs = time_point::from_turn( to_turn<int>( lhs ) - to_turns<int>( rhs ) );
        }

        // kinda gross
        friend constexpr inline time_point operator/( const time_point &lhs, const time_duration &rhs ) {
            return time_point::from_turn( to_turn<int>( lhs ) / to_turns<int>( rhs ) );
        }
        friend constexpr inline time_point operator*( const time_point &lhs, const time_duration &rhs ) {
            return time_point::from_turn( to_turn<int>( lhs ) * to_turns<int>( rhs ) );
        }
        friend time_point inline &operator/=( time_point &lhs, const time_duration &rhs ) {
            return lhs = time_point::from_turn( to_turn<int>( lhs ) / to_turns<int>( rhs ) );
        }
        friend time_point inline &operator*=( time_point &lhs, const time_duration &rhs ) {
            return lhs = time_point::from_turn( to_turn<int>( lhs ) * to_turns<int>( rhs ) );
        }

        // TODO: implement minutes_of_hour and so on and use it.
};

namespace calendar
{

/**
 * The expected duration of the cataclysm
 *
 * Large duration that can be used to approximate infinite amounts of time.
 *
 * This number can't be safely converted to a number of moves without causing
 * an integer overflow.
 */
inline constexpr time_duration INDEFINITELY_LONG_DURATION(
    time_duration::from_turns( std::numeric_limits<int>::max() ) );

/**
 * A time point that is always before the current turn, even when the game has
 * just started. This implies `before_time_starts < calendar::turn` is always
 * true. It can be used to initialize `time_point` values that denote the last
 * time a cache was update.
 */
constexpr time_point before_time_starts = time_point::from_turn( -1 );
/**
 * Represents time point 0.
 * TODO: flesh out the documentation
 */

constexpr time_point turn_zero = time_point::from_turn( 0 );

/**
 * Largest possible time point. About 69 years after turn_zero
 */
constexpr time_point turn_max = time_point::from_turn( INT_MAX );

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

#include "domains/systems/calendar_hdr_queries.h" // IWYU pragma: export

#endif // CATA_SRC_CALENDAR_H
