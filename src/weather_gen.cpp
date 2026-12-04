#include "weather_gen.h"
#include "climate_seasons.h"

#include <calendar.h>
#include <coordinates.h>
#include <type_id.h>
#include <units.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <random>
#include <string>

#include "avatar.h"
#include "cata_utility.h"
#include "debug.h"
#include "dialogue.h"
#include "domains/game/sim_world.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "lua_platform_content.h"
#include "lua_platform_runtime.h"
#include "math_defines.h"
#include "north_america.h"
#include "pimpl.h"
#include "point.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "simplexnoise.h"
#include "talker.h"
#include "translation.h"
#include "weather.h"
#include "weather_type.h"

namespace
{
constexpr double tau = 2 * M_PI;
constexpr double coldest_hour = 5;
// Out of 24 hours
constexpr double daily_magnitude_K = 5;
// Greatest absolute change from a day's average temperature, in kelvins
// Daily variation on temperatures averages from 12.9-16.6F (7.16-9.22) with a stdev. of 5-7F depending on the day of the year.
constexpr double daily_seasonal_range_K = 2.0;
// Increases daily temperature variation by this much at the coldest time of the year, decreases it this much at the warmest time of the year, In kelvins.
constexpr double seasonality_magnitude_K = 12;
// Greatest absolute change from the year's average temperature, in kelvins
// Mean normal monthly temperatures over the year is 30.47-73.86F (-0.85-23.25C)
// Annual recorded minimum to maximum temperatures range from ~10-90F (-17.78-37.78C), lows of 0F & highs of 100F happen every few years. Any and all noise should stay bound within this range.
constexpr double noise_magnitude_K = 6;
// Greatest absolute change from a day's average through noise, in kelvins
constexpr double seasonal_noise_magnitude = 0.5;
// Multiplier for noise magnitude that varies with the season, 0.5 means noise is 1.5x as strong in midwinter and 1.0x as strong in midsummer.
} //namespace

weather_generator::weather_generator() = default;
int weather_generator::current_winddir = 1000;

namespace
{
generic_factory<weather_generator> weather_generator_factory( "weather_generator" );
} // namespace

generic_factory<weather_generator> &cata::lua_platform::detail::weather_generator_registry()
{
    return weather_generator_factory;
}
template<>
const weather_generator &string_id<weather_generator>::obj() const
{
    return weather_generator_factory.obj( *this );
}
template<>
bool string_id<weather_generator>::is_valid() const
{
    return weather_generator_factory.is_valid( *this );
}
void weather_generator::load_weather_generator( const JsonObject &jo,
        const std::string &src )
{
    weather_generator_factory.load( jo, src );
}
void weather_generator::reset()
{
    weather_generator_factory.reset();
}
void weather_generator::finalize()
{
    if( !climate_station.empty() && !regional_climate::station_location( climate_station ) ) {
        debugmsg( "Weather generator %s references unknown climate station %s", id.str(), climate_station );
    }
    sort_weather();
}
void weather_generator::finalize_all()
{
    weather_generator_factory.finalize();
}
namespace
{
struct weather_gen_common {
    double x = 0;
    double y = 0;
    double z = 0;
    double cyf = 0;
    unsigned modSEED = 0u;
    season_type season = season_type::SPRING;
    std::optional<regional_climate::monthly_normal> climate_month;
    double days_in_climate_month = 0;
    double normal_mean_c = 0;
    double normal_daily_range_c = 0;
    double annual_mean_c = 0;
};
} // namespace

static weather_gen_common get_common_data( const weather_generator &generator,
        const tripoint_abs_ms &location,
        const time_point &real_t,
        unsigned seed, bool ground = false,
        const std::optional<regional_climate::normals> *known_climate = nullptr,
        const ccb::sim::WorldRuntime *world = nullptr )
{
    season_effective_time t( real_t );
    weather_gen_common result;
    // Integer x position / widening factor of the Perlin function.
    result.x = location.x() / 2000.0;
    // Integer y position / widening factor of the Perlin function.
    result.y = location.y() / 2000.0;
    // Integer turn / widening factor of the Perlin function.
    result.z = to_days<double>( real_t - calendar::turn_zero );
    // Limit the random seed during noise calculation, a large value flattens the noise generator to zero
    // Windows has a rand limit of 32768, other operating systems can have higher limits
    result.modSEED = seed % SIMPLEX_NOISE_RANDOM_SEED_LIMIT;
    const double year_fraction( time_past_new_year( t.t ) /
                                calendar::year_length() ); // [0,1)
    // We add an offset to line up `cyf` so that 1 is at
    // midwinter and -1 at midsummer. (Cataclsym DDA years
    // start season_length - turn_zero_offset days into winter.
    // Gregorian years start when winter starts.)
    // LATER: Do gregorian years start on winter? They start ~10 days into winter...
    const double days_year_start_to_midwinter = to_days<double>( ( calendar::season_length() / 2 ) -
            ( calendar::season_length() - calendar::turn_zero_offset() ) );
    const double offset = days_year_start_to_midwinter / to_days<double>( calendar::year_length() );
    result.cyf = std::cos( tau * ( year_fraction - offset ) ); // [-1, 1]
    result.season = fixed_season_of_year( t.t );
    result.annual_mean_c = generator.base_temperature;
    const auto climate = known_climate ? *known_climate :
                         ( world != nullptr ? generator.climate_at( world, location ) :
                           generator.climate_at( location ) );
    if( climate ) {
        if( ground ) {
            result.annual_mean_c = 0;
            for( const auto &month : climate->months ) {
                result.annual_mean_c += ( month.high_c + month.low_c ) / 24.0;
            }
        }
        // Scale the January-first, 364-day calendar to the configured game year.
        const double model_day = year_fraction * regional_climate::model_year_days;
        const auto normal = regional_climate::temperature_for_day( *climate, model_day );
        result.normal_mean_c = normal.mean_c;
        result.normal_daily_range_c = normal.daily_range_c;
        result.climate_month = climate->months[normal.month];
        result.days_in_climate_month = ( normal.month % 3 == 0 ? 31.0 : 30.0 ) *
                                       to_days<double>( calendar::year_length() ) /
                                       regional_climate::model_year_days;
    }

    return result;
}

std::optional<regional_climate::normals> weather_generator::climate_at(
    const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &location ) const
{
    const auto coordinates = climate_location( world, location );
    return coordinates ? regional_climate::at( *coordinates ) : std::nullopt;
}

// WAVE2-CROSS-SHARD
std::optional<regional_climate::normals> weather_generator::climate_at(
    const tripoint_abs_ms &location ) const
{
    return climate_at( g != nullptr ? &g->runtime() : nullptr, location );
}

std::optional<regional_climate::coordinates> weather_generator::climate_location(
    const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &location ) const
{
    static const dimension_id earth_dimension( "default" );
    if( climate_station.empty() || world == nullptr ) {
        return std::nullopt;
    }
    const dimension_id dim = world->sim_world() != nullptr ?
                             world->sim_world()->dimension_prefix :
                             ( world->sim_ops() != nullptr ?
                               dimension_id( world->sim_ops()->dimension_prefix_str() ) :
                               dimension_id() );
    if( dim != earth_dimension ) {
        return std::nullopt;
    }
    if( north_america::active( world ) ) {
        return north_america::location( location.xy() );
    }
    const auto origin = regional_climate::station_location( climate_station );
    if( !origin ) {
        return std::nullopt;
    }
    const point_abs_ms anchor = world->weather() != nullptr ?
                                world->weather()->climate_origin.value_or( point_abs_ms::zero ) :
                                point_abs_ms::zero;
    const double east = static_cast<double>( location.x() ) - anchor.x();
    const double north = static_cast<double>( anchor.y() ) - location.y();
    return regional_climate::offset_metres( *origin, east, north );
}

// WAVE2-CROSS-SHARD
std::optional<regional_climate::coordinates> weather_generator::climate_location(
    const tripoint_abs_ms &location ) const
{
    return climate_location( g != nullptr ? &g->runtime() : nullptr, location );
}

static units::temperature weather_temperature_from_common_data( const weather_generator &wg,
        const weather_gen_common &common, const season_effective_time &t )
{
    const double x( common.x );
    const double y( common.y );
    const double z( common.z );

    const unsigned modSEED = common.modSEED;
    const double seasonality = -common.cyf;
    // -1 in midwinter, +1 in midsummer
    const season_type season = common.season;
    const double dayFraction = time_past_midnight( t.t ) / 1_days;
    const double dayv = std::cos( tau * ( dayFraction + .5 - coldest_hour / 24 ) );
    // -1 at coldest_hour, +1 twelve hours later

    // manually specified seasonal temp variation from region_settings.json
    const std::array<int, 4> seasonal_temp_mod = {
        wg.spring_temp_manual_mod, wg.summer_temp_manual_mod, wg.autumn_temp_manual_mod,
        wg.winter_temp_manual_mod
    };
    const double mean = common.climate_month ? common.normal_mean_c :
                        wg.base_temperature + seasonality * seasonality_magnitude_K;
    const double daily_range = common.climate_month ? common.normal_daily_range_c :
                               daily_magnitude_K + daily_seasonal_range_K * ( -seasonality + 1 ) / 2;
    const double baseline = mean + seasonal_temp_mod[season] + dayv * daily_range;

    const double T = baseline + raw_noise_4d( x, y, z, modSEED ) *
                     ( 1 + ( 1 + -seasonality ) * seasonal_noise_magnitude / 2 ) * noise_magnitude_K;

    return units::from_celsius( T );
}

units::temperature weather_generator::get_weather_temperature(
    const tripoint_abs_ms &location, const time_point &real_t, unsigned seed,
    const std::optional<regional_climate::normals> *known_climate,
    const ccb::sim::WorldRuntime *world ) const
{
    return weather_temperature_from_common_data( *this, get_common_data( *this, location, real_t,
            seed, false, known_climate, world ),
            season_effective_time( real_t ) );
}
units::temperature weather_generator::get_ground_temperature( const tripoint_abs_ms &location,
        const time_point &real_t, unsigned seed, const ccb::sim::WorldRuntime *world ) const
{
    const weather_gen_common climate = get_common_data( *this, location, real_t, seed, true,
                                       nullptr, world );
    if( !climate.climate_month || location.z() <= -6 ) {
        return units::from_celsius( climate.annual_mean_c );
    }
    const double depth = -location.z();
    const double surface = units::to_celsius( weather_temperature_from_common_data( *this, climate,
                           season_effective_time( real_t ) ) );
    // Daily variations decay faster than the seasonal cycle.
    const double seasonal = ( climate.normal_mean_c - climate.annual_mean_c ) * std::exp( -depth );
    const double daily = ( surface - climate.normal_mean_c ) * std::exp( -3.0 * depth );
    return units::from_celsius( climate.annual_mean_c + seasonal + daily );
}

w_point weather_generator::sample_weather( const tripoint_abs_ms &location,
        const time_point &real_t,
        unsigned seed, bool randomize_wind,
        const std::optional<regional_climate::normals> *known_climate,
        const ccb::sim::WorldRuntime *world ) const
{
    season_effective_time t( real_t );
    const weather_gen_common common = get_common_data( *this, location, real_t, seed, false,
                                      known_climate, world );

    const double x( common.x );
    const double y( common.y );
    const double z( common.z );

    const unsigned modSEED = common.modSEED;
    const double cyf( common.cyf );
    const double seasonality = -common.cyf;
    // -1 in midwinter, +1 in midsummer
    const season_type season = common.season;

    // Noise factors
    const units::temperature T( weather_temperature_from_common_data( *this, common, t ) );
    double W( raw_noise_4d( x / 2.5, y / 2.5, z / 200, modSEED ) * 10.0 );

    // Humidity variation
    double mod_h( 0 );
    if( season == WINTER ) {
        mod_h += winter_humidity_manual_mod;
    } else if( season == SPRING ) {
        mod_h += spring_humidity_manual_mod;
    } else if( season == SUMMER ) {
        mod_h += summer_humidity_manual_mod;
    } else if( season == AUTUMN ) {
        mod_h += autumn_humidity_manual_mod;
    }
    // Relative humidity, a percentage.
    double H = std::min( 100., std::max( 0.,
                                         base_humidity + mod_h + 100 * (
                                                 .15 * seasonality +
                                                 raw_noise_4d( x, y, z, modSEED + 101 ) *
                                                 .2 * ( -seasonality + 2 ) ) ) );

    // Pressure
    double P =
        base_pressure +
        raw_noise_4d( x, y, z, modSEED + 211 ) *
        15 * ( -seasonality + 2 );

    // Wind power
    if( randomize_wind ) {
        const double variation = base_wind_season_variation == 0 ? 0 :
                                 cyf * base_wind_season_variation * rng_float( world,  0, 2 );
        W = std::max( 0, static_cast<int>( base_wind * ccb::sim::random::range( world,  1,
                                           2 ) / std::pow( ( P + W ) / 1014.78, ccb::sim::random::range( world,  9,
                                                   base_wind_distrib_peaks ) ) + variation ) );
        if( current_winddir == 1000 || ccb::sim::random::chance( world,  W * 2160 ) ) {
            current_winddir = convert_winddir( get_wind_direction( season, world ) );
        }
    } else {
        // Background queries must not consume the gameplay RNG or steer the wind.
        W = std::max( 0.0, base_wind * 1.5 + W + cyf * base_wind_season_variation );
    }
    std::optional<double> precipitation;
    if( common.climate_month ) {
        const double hour = std::fmod( to_hours<double>( time_past_midnight( real_t ) ) + 24.0, 24.0 );
        const int day = static_cast<int>( std::floor( z ) );
        // Keep weather coherent across nearby tiles while varying its footprint regionally.
        const double spatial_phase = raw_noise_4d( x / 30, y / 30, day / 3.0, modSEED + 431 ) * 0.5;
        precipitation = regional_climate::precipitation_rate( *common.climate_month,
                        common.days_in_climate_month, hour, day, seed, spatial_phase );
        if( *precipitation > 0 ) {
            H = std::max( H, 90.0 );
            P = std::min( P, 1008.0 );
        }
    }
    std::string wind_desc = get_wind_desc( W );
    return w_point{ T, H, P, W, wind_desc, randomize_wind ? current_winddir : 0, t, location,
                    precipitation };
}

weather_type_id weather_generator::get_weather_conditions( ccb::sim::WorldRuntime *world,
        const tripoint_abs_ms &location, const time_point &t, unsigned seed ) const
{
    w_point w( sample_weather( location, t, seed, true, nullptr, world ) );
    weather_type_id wt = get_weather_conditions( world, w );
    return wt;
}

// WAVE2-CROSS-SHARD
weather_type_id weather_generator::get_weather_conditions( const tripoint_abs_ms &location,
        const time_point &t, unsigned seed ) const
{
    w_point w( sample_weather( location, t, seed ) );
    weather_type_id wt = get_weather_conditions( w );
    return wt;
}

weather_type_id weather_generator::get_weather_conditions( ccb::sim::WorldRuntime *world,
        const w_point &w ) const
{
    // We're being asked for the weather condition given a set of parameters (humidity, pressure, etc),
    // but the dialogue condition system which drives that logic has no way for us to provide them
    // directly; it can only reference the current game state. Until it's overhauled, we'll just hack
    // the current game state while checking the conditions.
    if( world == nullptr || world->weather() == nullptr ) {
        return WEATHER_CLEAR;
    }
    ccb::sim::WorldRuntime &rt = *world;
    const weather_manager &game_weather = *rt.weather();
    w_point original_weather_precise = *game_weather.weather_precise;
    *game_weather.weather_precise = w;
    weather_type_id current_conditions = WEATHER_CLEAR;
    dialogue d( talker::create( rt.u() ), nullptr );
    d.set_value( "weather_location", w.location );

    static const weather_type_id light_drizzle( "light_drizzle" );
    static const weather_type_id drizzle( "drizzle" );
    static const weather_type_id rain( "rain" );
    static const weather_type_id flurries( "flurries" );
    static const weather_type_id snowing( "snowing" );
    weather_type_id climate_weather = WEATHER_CLEAR;
    if( w.climate_precipitation_mm_per_hour && *w.climate_precipitation_mm_per_hour > 0 ) {
        const double rate = *w.climate_precipitation_mm_per_hour;
        climate_weather = w.temperature < units::from_fahrenheit( 33 ) ?
                          ( rate < 2.0 ? flurries : snowing ) :
                          ( rate < 0.75 ? light_drizzle : rate < 2.0 ? drizzle : rain );
    }
    for( const weather_type_id &type : sorted_weather ) {
        // The climate model drives ordinary precipitation. Custom weather and
        // Lua overrides still run through their existing priority and conditions.
        const bool regular_precipitation = type == light_drizzle || type == drizzle || type == rain ||
                                           type == flurries || type == snowing;
        if( w.climate_precipitation_mm_per_hour && regular_precipitation &&
            ( current_conditions->precip == precip_class::none || type != climate_weather ) ) {
            const std::optional<bool> lua_condition =
                cata::lua_platform::invoke_weather_type_handler( type.str(), w, type == climate_weather );
            if( lua_condition.value_or( type == climate_weather ) ) {
                current_conditions = type;
            }
            continue;
        }
        bool required_weather = type->required_weathers.empty();
        if( !required_weather ) {
            for( const weather_type_id &weather : type->required_weathers ) {
                if( weather == current_conditions ) {
                    required_weather = true;
                    break;
                }
            }
        }

        if( !required_weather ) {
            continue;
        }
        const std::optional<bool> lua_condition =
            cata::lua_platform::invoke_weather_type_handler( type.str(), w );
        const bool condition_matches = lua_condition ? *lua_condition : type->condition( d );
        if( condition_matches ) {
            current_conditions = type;
            continue;
        }
    }

    // Cleanup our conditional hack.
    *game_weather.weather_precise = original_weather_precise;
    return current_conditions;
}

// WAVE2-CROSS-SHARD
weather_type_id weather_generator::get_weather_conditions( const w_point &w ) const
{
    return get_weather_conditions( g != nullptr ? &g->runtime() : nullptr, w );
}

int weather_generator::get_wind_direction( const season_type season,
        const ccb::sim::WorldRuntime *world ) const
{
    cata_default_random_engine &wind_dir_gen = ccb::sim::random::engine( world );
    // Assign chance to angle direction
    if( season == SPRING ) {
        //TODO: Unhardcode?
        std::discrete_distribution<int> distribution {3, 3, 5, 8, 11, 10, 5, 2, 5, 6, 6, 5, 8, 10, 8, 6};
        return distribution( wind_dir_gen );
    } else if( season == SUMMER ) {
        std::discrete_distribution<int> distribution {3, 4, 4, 8, 8, 9, 8, 3, 7, 8, 10, 7, 7, 7, 5, 3};
        return distribution( wind_dir_gen );
    } else if( season == AUTUMN ) {
        std::discrete_distribution<int> distribution {4, 6, 6, 7, 6, 5, 4, 3, 5, 6, 8, 8, 10, 10, 8, 5};
        return distribution( wind_dir_gen );
    } else if( season == WINTER ) {
        std::discrete_distribution<int> distribution {5, 3, 2, 3, 2, 2, 2, 2, 4, 6, 10, 8, 12, 19, 13, 9};
        return distribution( wind_dir_gen );
    } else {
        return 0;
    }
}

int weather_generator::convert_winddir( const int inputdir ) const
{
    // Convert from discrete distribution output to angle
    float finputdir = inputdir * 22.5f;
    return static_cast<int>( finputdir );
}

units::temperature weather_generator::get_water_temperature( const time_point &now ) const
{
    /**
    WATER TEMPERATURE
    source : http://echo2.epfl.ch/VICAIRE/mod_2/chapt_5/main.htm
    source : http://www.grandriver.ca/index/document.cfm?Sec=2&Sub1=7&sub2=1
    **/

    season_effective_time t( now );
    int season_length = to_days<int>( calendar::season_length() );
    int day = to_days<int>( time_past_new_year( t.t ) );
    int hour = hour_of_day<int>( t.t );

    float water_temperature = 0;

    if( season_length == 0 ) {
        season_length = 1;
    }

    // Temperature varies between 33.8F and 75.2F depending on the time of year. Day = 0 corresponds to the start of spring.
    float annual_mean_water_temperature = 54.5 + 20.7 * std::sin( tau * ( day - season_length * 0.5 ) /
                                          ( season_length * 4.0 ) );
    // Temperature varies between +2F and -2F depending on the time of day. Hour = 0 corresponds to midnight.
    float daily_water_temperature_variation = 2.0 + 2.0 * std::sin( tau * ( hour - 6.0 ) / 24.0 );

    water_temperature = annual_mean_water_temperature + daily_water_temperature_variation;

    return units::from_fahrenheit( water_temperature );
}

void weather_generator::test_weather( unsigned seed, const time_point &now ) const
{
    // Outputs a Cata year's worth of weather data to a CSV file.
    // Usage:
    // weather_generator WEATHERGEN; // Instantiate the class.
    // WEATHERGEN.test_weather(); // Runs this test.
    write_to_file( "weather.output", [&]( std::ostream & testfile ) {
        testfile <<
                 "|;year;season;day;hour;minute;temperature(F);humidity(%);pressure(mB);weatherdesc;windspeed(mph);winddirection"
                 << std::endl;

        const time_point begin = now;
        const time_point end = begin + 2 * calendar::year_length();
        for( time_point i = begin; i < end; i += 20_minutes ) {
            w_point w = sample_weather( tripoint_abs_ms::zero, i, seed );
            weather_type_id conditions = get_weather_conditions( w );

            int year = to_turns<int>( i - calendar::turn_zero ) / to_turns<int>
                       ( calendar::year_length() ) + 1;
            const int hour = hour_of_day<int>( i );
            const int minute = minute_of_hour<int>( i );
            int day;
            if( calendar::eternal_season() ) {
                day = to_days<int>( time_past_new_year( i ) );
            } else {
                day = day_of_season<int>( i );
            }
            testfile << "|;" << year << ";" << season_of_year( i ) << ";" << day << ";" << hour << ";" << minute
                     << ";" << units::to_fahrenheit( w.temperature ) << ";" << w.humidity << ";" << w.pressure << ";" <<
                     conditions->name << ";"
                     <<
                     w.windpower << ";" << w.winddirection << std::endl;
        }

    }, "weather test file" );
}

void weather_generator::sort_weather()
{
    sorted_weather.clear();
    for( const weather_type &wt : weather_types::get_all() ) {
        // if we have a white list, only add those, if we have a black list, add all but those
        if( weather_white_list.empty() ) {
            if( std::find( weather_black_list.begin(), weather_black_list.end(),
                           wt.id.c_str() ) == weather_black_list.end() ) {
                sorted_weather.push_back( wt.id );
            }
        } else if( std::find( weather_white_list.begin(), weather_white_list.end(),
                              wt.id.c_str() ) != weather_white_list.end() || wt.id == WEATHER_CLEAR ) {
            sorted_weather.push_back( wt.id );
        }
    }
    std::sort( sorted_weather.begin(), sorted_weather.end(), []( const weather_type_id & a,
    const weather_type_id & b ) {
        return a->priority < b->priority;
    } );
}

void weather_generator::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "base_temperature", base_temperature );
    optional( jo, was_loaded, "climate_station", climate_station );
    mandatory( jo, was_loaded, "base_humidity", base_humidity );
    mandatory( jo, was_loaded, "base_pressure", base_pressure );
    mandatory( jo, was_loaded, "base_wind", base_wind );
    optional( jo, was_loaded, "base_wind_distrib_peaks", base_wind_distrib_peaks );
    optional( jo, was_loaded, "base_wind_season_variation", base_wind_season_variation );
    optional( jo, was_loaded, "summer_temp_manual_mod", summer_temp_manual_mod, 0 );
    optional( jo, was_loaded, "spring_temp_manual_mod", spring_temp_manual_mod, 0 );
    optional( jo, was_loaded, "autumn_temp_manual_mod", autumn_temp_manual_mod, 0 );
    optional( jo, was_loaded, "winter_temp_manual_mod", winter_temp_manual_mod, 0 );
    optional( jo, was_loaded, "spring_humidity_manual_mod", spring_humidity_manual_mod, 0 );
    optional( jo, was_loaded, "summer_humidity_manual_mod", summer_humidity_manual_mod, 0 );
    optional( jo, was_loaded, "autumn_humidity_manual_mod", autumn_humidity_manual_mod, 0 );
    optional( jo, was_loaded, "winter_humidity_manual_mod", winter_humidity_manual_mod, 0 );
    optional( jo, was_loaded, "weather_black_list", weather_black_list );
    optional( jo, was_loaded, "weather_white_list", weather_white_list );
    if( !weather_black_list.empty() && !weather_white_list.empty() ) {
        jo.throw_error( "weather_black_list and weather_white_list are mutually exclusive" );
    }
}
