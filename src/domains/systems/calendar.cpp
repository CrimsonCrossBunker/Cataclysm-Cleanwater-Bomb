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

// Divided by 100 to prevent overflowing when converted to moves
const int calendar::INDEFINITELY_LONG( std::numeric_limits<int>::max() / 100 );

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

time_point::time_point()
{
    turn_ = 0;
}
