#include "domains/systems/calendar.h"
#include "domains/worldgen/climate_seasons.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>

#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"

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

namespace
{
int regional_model_day( const ccb::sim::WorldRuntime *const world, const time_point &p )
{
    constexpr int year_days = regional_climate::model_year_days;
    const long long elapsed = to_turns<int>( time_past_new_year( world, p ) );
    const int day = static_cast<int>( elapsed * year_days /
                                      to_turns<int>( calendar::year_length( world ) ) );
    return std::clamp( day, 0, year_days - 1 );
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
    const time_duration year = calendar::year_length( world );
    const time_duration elapsed = ( p - calendar::turn_zero ) % year;
    return static_cast<season_type>( static_cast<int>(
                                         ( elapsed < 0_turns ? elapsed + year : elapsed ) /
                                         calendar::season_length( world ) ) );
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

std::optional<time_duration> time_until_season_change( const ccb::sim::WorldRuntime *const world,
        const time_point &p )
{
    if( calendar::eternal_season( world ) ) {
        return std::nullopt;
    }
    const SeasonalCycleCache *const cache = find_seasonal_cycle_cache( world );
    if( cache == nullptr || !cache->local_season_cycle ) {
        const time_duration quarter = calendar::season_length( world );
        const time_duration elapsed = ( p - calendar::turn_zero ) % quarter;
        return quarter - ( elapsed < 0_turns ? elapsed + quarter : elapsed );
    }

    constexpr int year_days = regional_climate::model_year_days;
    const auto &seasons = cache->local_season_cycle->air;
    const int day = regional_model_day( world, p );
    const time_duration year = calendar::year_length( world );
    for( int offset = 1; offset < year_days; ++offset ) {
        if( seasons[( day + offset ) % year_days] != seasons[day] ) {
            const auto boundary = static_cast<long long>( day + offset ) * to_turns<int>( year );
            return time_duration::from_turns( ( boundary + year_days - 1 ) / year_days -
                                              to_turns<int>( time_past_new_year( world, p ) ) );
        }
    }
    return std::nullopt;
}

std::optional<time_duration> time_until_season_change( const ccb::sim::WorldRuntime &world,
        const time_point &p )
{
    return time_until_season_change( &world, p );
}

std::string to_string( const ccb::sim::WorldRuntime *const world, const time_point &p,
                       bool ignore_eternal_season )
{
    const int calendar_year = calendar::years_since_cataclysm( world, p );
    const int year = calendar_year < 0 ? calendar_year : calendar_year + 1;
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
    const time_duration elapsed = turn - turn_zero + turn_zero_offset( world );
    return static_cast<int>( ( elapsed - time_past_new_year( world, turn ) ) / year_length( world ) );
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
    static const std::array<translation, 12> months = {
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
