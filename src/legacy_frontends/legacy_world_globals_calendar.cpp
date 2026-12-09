#include "legacy_frontends/legacy_world_globals.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/display.h"
#include "domains/combat/explosion.h"
#include "game.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/map/map_helpers.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"

namespace
{
const ccb::sim::WorldRuntime *legacy_calendar_world() noexcept
{
    return g != nullptr ? &g->runtime() : nullptr;
}

ccb::sim::WorldRuntime *legacy_mutable_calendar_world() noexcept
{
    return g != nullptr ? &g->runtime() : nullptr;
}

std::int64_t legacy_start_of_cataclysm_read( void * )
{
    return to_turn<int>( calendar::start_of_cataclysm );
}

void legacy_start_of_cataclysm_write( void *, std::int64_t t )
{
    calendar::start_of_cataclysm = time_point::from_turn( static_cast<int>( t ) );
}

std::int64_t legacy_start_of_game_read( void * )
{
    return to_turn<int>( calendar::start_of_game );
}

void legacy_start_of_game_write( void *, std::int64_t t )
{
    calendar::start_of_game = time_point::from_turn( static_cast<int>( t ) );
}

int legacy_initial_season_read( void * )
{
    return static_cast<int>( calendar::initial_season );
}

void legacy_initial_season_write( void *, int s )
{
    calendar::initial_season = static_cast<season_type>( s );
}
} // namespace

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point calendar::start_of_cataclysm = calendar::turn_zero;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point calendar::start_of_game = calendar::turn_zero;
// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type calendar::initial_season = SPRING;

void bind_legacy_world_calendar( ccb::sim::WorldRuntime &rt ) noexcept
{
    ccb::sim::CalendarState::LegacyExternalHooks &hooks = rt.calendar_state().legacy_hooks;
    hooks.read_start_of_cataclysm = legacy_start_of_cataclysm_read;
    hooks.write_start_of_cataclysm = legacy_start_of_cataclysm_write;
    hooks.read_start_of_game = legacy_start_of_game_read;
    hooks.write_start_of_game = legacy_start_of_game_write;
    hooks.read_initial_season = legacy_initial_season_read;
    hooks.write_initial_season = legacy_initial_season_write;
    hooks.ctx = nullptr;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool calendar::eternal_season()
{
    return eternal_season( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void calendar::set_eternal_season( bool is_eternal_season )
{
    set_eternal_season( legacy_mutable_calendar_world(), is_eternal_season );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool calendar::eternal_night()
{
    return eternal_night( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void calendar::set_eternal_night( bool is_eternal_night )
{
    set_eternal_night( legacy_mutable_calendar_world(), is_eternal_night );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool calendar::eternal_day()
{
    return eternal_day( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void calendar::set_eternal_day( bool is_eternal_day )
{
    set_eternal_day( legacy_mutable_calendar_world(), is_eternal_day );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration calendar::year_length()
{
    return year_length( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration calendar::season_length()
{
    return season_length( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void calendar::set_season_length( int dur )
{
    set_season_length( legacy_mutable_calendar_world(), dur );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
lat_long calendar::get_location()
{
    return get_location( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void calendar::set_location( float latitude, float longitude )
{
    set_location( legacy_mutable_calendar_world(), latitude, longitude );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void calendar::reset()
{
    reset( legacy_mutable_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration calendar::turn_zero_offset()
{
    return turn_zero_offset( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
int calendar::years_since_cataclysm( time_point tp )
{
    return years_since_cataclysm( legacy_calendar_world(), tp );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float calendar::season_ratio()
{
    return season_ratio( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float calendar::season_from_default_ratio()
{
    return season_from_default_ratio( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string( const time_duration &d, bool compact )
{
    return to_string( legacy_calendar_world(), d, compact );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<int, clipped_unit> clipped_time( const time_duration &d )
{
    return clipped_time( legacy_calendar_world(), d );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string_clipped( const time_duration &d, clipped_align align )
{
    return to_string_clipped( legacy_calendar_world(), d, align );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string_approx( const time_duration &dur, bool verbose )
{
    return to_string_approx( legacy_calendar_world(), dur, verbose );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_duration time_past_new_year( const time_point &p )
{
    return time_past_new_year( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
template<typename T>
T day_of_season( const time_point &p )
{
    return day_of_season<T>( legacy_calendar_world(), p );
}

template int day_of_season<int>( const time_point &p );
template float day_of_season<float>( const time_point &p );
template double day_of_season<double>( const time_point &p );

// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type season_of_year( const time_point &p, bool ignore_eternal_season )
{
    return season_of_year( legacy_calendar_world(), p, ignore_eternal_season );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type fixed_season_of_year( const time_point &p, bool ignore_eternal_season )
{
    return fixed_season_of_year( legacy_calendar_world(), p, ignore_eternal_season );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_type foliage_season_of_year( const time_point &p )
{
    return foliage_season_of_year( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::optional<time_duration> time_until_season_change( const time_point &p )
{
    return time_until_season_change( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string to_string( const time_point &p, bool ignore_eternal_season )
{
    return to_string( legacy_calendar_world(), p, ignore_eternal_season );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string get_diary_time_str( const time_point &turn, time_accuracy acc )
{
    return get_diary_time_str( legacy_calendar_world(), turn, acc );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
moon_phase get_moon_phase( const time_point &p )
{
    return get_moon_phase( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point sunrise( const time_point &p )
{
    return sunrise( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point sunset( const time_point &p )
{
    return sunset( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point daylight_time( const time_point &p )
{
    return daylight_time( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
time_point night_time( const time_point &p )
{
    return night_time( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_night( const time_point &p )
{
    return is_night( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_day( const time_point &p )
{
    return is_day( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_dusk( const time_point &p )
{
    return is_dusk( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_dawn( const time_point &p )
{
    return is_dawn( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_twilight( const time_point &p )
{
    return is_twilight( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_light_at( const time_point &p )
{
    return sun_light_at( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float moon_light_at( const time_point &p )
{
    return moon_light_at( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_irradiance( const time_point &p )
{
    return sun_irradiance( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_moon_light_at( const time_point &p )
{
    return sun_moon_light_at( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float sun_moon_light_at_noon_near( const time_point &p )
{
    return sun_moon_light_at_noon_near( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<units::angle, units::angle> sun_azimuth_altitude( time_point ti )
{
    return sun_azimuth_altitude( legacy_calendar_world(), ti );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::optional<rl_vec2d> sunlight_angle( const time_point &t )
{
    return sunlight_angle( legacy_calendar_world(), t );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
weekdays day_of_week( const time_point &p )
{
    return day_of_week( legacy_calendar_world(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair<month, int> month_and_day( time_point turn )
{
    return month_and_day( legacy_calendar_world(), turn );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
season_effective_time::season_effective_time( const time_point &t_ )
    : season_effective_time( legacy_calendar_world(), t_ )
{
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void regional_climate::set_calendar_location( std::optional<coordinates> location )
{
    set_calendar_location( legacy_mutable_calendar_world(), std::move( location ) );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string display::date_string( const time_point &now )
{
    return date_string( legacy_calendar_world(), now );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string display::time_approx( const time_point &turn )
{
    return time_approx( legacy_calendar_world(), turn );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float incident_sunlight( const weather_type_id &wtype, const time_point &t )
{
    return incident_sunlight( legacy_calendar_world(), wtype, t );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float incident_moonlight( const weather_type_id &wtype, const time_point &t )
{
    return incident_moonlight( legacy_calendar_world(), wtype, t );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
float incident_sun_irradiance( const weather_type_id &wtype, const time_point &t )
{
    return incident_sun_irradiance( legacy_calendar_world(), wtype, t );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
units::temperature weather_generator::get_water_temperature( const time_point &now ) const
{
    return get_water_temperature( legacy_calendar_world(), now );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/light_color_test.cpp
light_color_rgb dawn_dusk_color_for_lightmap( dimension_id dimension, const time_point &now )
{
    return dawn_dusk_color_for_lightmap( legacy_calendar_world(), dimension, now );
}

namespace explosion_handler
{

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool explosion_processing_active()
{
    return explosion_processing_active( legacy_calendar_world() );
}

} // namespace explosion_handler

namespace craft_reservation
{

// STEP3-LEGACY-WRAPPER (LF-ONLY)
uint64_t search_expansions_total()
{
    return search_expansions_total( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void note_search_expansion()
{
    note_search_expansion( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void reset_search_expansions()
{
    reset_search_expansions( legacy_mutable_calendar_world() );
}

} // namespace craft_reservation

// STEP3-LEGACY-WRAPPER (LF-ONLY)
craft_reservation_index &get_craft_reservations()
{
    return get_craft_reservations( legacy_calendar_world() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/player_helpers.cpp
void clear_reservations()
{
    if( g != nullptr ) {
        clear_reservations( g->runtime() );
    }
}
