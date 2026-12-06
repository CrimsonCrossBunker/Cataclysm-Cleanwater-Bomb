#include "domains/worldgen/plant_climate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

#include "domains/worldgen/climate_seasons.h"
#include "domains/game/world_ops.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_fields_scent_ops.h"

crop_climate_profile crop_climate_profile::load( const JsonObject &jo )
{
    const crop_climate_profile result{
        jo.get_float( "base_c" ), jo.get_float( "optimum_c" ),
        jo.get_float( "min_c" ), jo.get_float( "max_c" ),
        jo.get_float( "degree_days" ), jo.get_float( "water_mm" ), jo.get_int( "growing_days" ),
        jo.get_float( "water_peak", 0.5 )
    };
    if( result.min_c > result.base_c || result.base_c >= result.optimum_c ||
        result.optimum_c >= result.max_c || result.degree_days <= 0 ||
        result.water_mm <= 0 || result.growing_days <= 0 ||
        result.water_peak < 0 || result.water_peak > 1 ) {
        jo.throw_error( "Invalid crop climate profile" );
    }
    return result;
}

double crop_climate_profile::heat_units( double low, double high ) const
{
    if( low < min_c || high > max_c ) {
        return 0;
    }
    // Growth saturates at the optimum. Excess heat within the viable
    // range suppresses growth as the daytime high approaches the limit.
    const double mean = std::min( ( low + high ) / 2, optimum_c );
    const double heat_stress = 1 - std::max( 0.0, high - optimum_c ) / ( max_c - optimum_c );
    return std::max( 0.0, mean - base_c ) * heat_stress;
}

fruit_climate_profile fruit_climate_profile::load( const JsonObject &jo )
{
    fruit_climate_profile result{
        crop_climate_profile::load( jo.get_object( "growth" ) ),
        harvest_id( jo.get_string( "harvest" ) ), jo.get_int( "bearing_days" )
    };
    if( result.bearing_days < 1 || result.bearing_days > 90 ) {
        jo.get_member( "bearing_days" ).throw_error( "Invalid fruit bearing period" );
    }
    return result;
}

namespace
{
constexpr int model_days = regional_climate::model_year_days;
constexpr double charge_mm = 0.25; // A 250 mL water charge spread over a 1 m² tile.
constexpr time_duration crop_history = 2 * 364_days;

struct crop_day {
    double low;
    double high;
    double rain;
};

struct crop_weather_cell {
    std::optional<regional_climate::normals> normals;
    std::unordered_map<int, crop_day> days;
    std::unordered_map<harvest_id, std::optional<int>> ripening;
};

std::unordered_map<tripoint_abs_omt, crop_weather_cell> cells;

crop_weather_cell &cell_at( const tripoint_abs_omt &cell, const weather_generator &generator,
                            const ccb::sim::WorldRuntime *const world )
{
    const auto found = cells.find( cell );
    if( found != cells.end() ) {
        return found->second;
    }
    if( cells.size() >= 32 ) {
        cells.clear();
    }
    crop_weather_cell &sample = cells[cell];
    sample.normals = generator.climate_at( world, project_to<coords::ms>( cell ) );
    return sample;
}

crop_day sample_day( const tripoint_abs_ms &pos, time_point date, const weather_manager &weather )
{
    // Uses explicit weather_manager
    const auto &generator = weather.get_cur_weather_gen();
    ccb::sim::WorldRuntime *const wr = weather.world();
    const auto cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    crop_weather_cell &cached = cell_at( cell, generator, wr );
    const auto start = date - time_past_midnight( date );
    const int day = to_days<int>( start - calendar::turn_zero );
    const auto found = cached.days.find( day );
    if( found != cached.days.end() ) {
        return found->second;
    }
    if( cached.days.size() >= 768 ) {
        cached.days.clear();
    }
    const auto location = project_to<coords::ms>( cell ) + point( 384, 384 );
    const options_manager *const opts = ( wr != nullptr && wr->options() != nullptr ) ?
                                        wr->options() : DynamicDataLoader::get_instance().options();
    const std::string eternal = options_manager::get_option<std::string>( opts, "ETERNAL_WEATHER" );
    const weather_type_id forced = eternal == "normal" ? weather.weather_override :
                                   weather_type_id( eternal );
    const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0;
    crop_day result{ 100, -100, 0 };
    for( int hour = 3; hour < 24; hour += 6 ) {
        const w_point sample = generator.sample_weather( location, start + hour * 1_hours, seed,
                               false, &cached.normals, wr );
        const double c = units::to_celsius( weather.forced_temperature.value_or( sample.temperature ) );
        result.low = std::min( result.low, c );
        result.high = std::max( result.high, c );
        if( c > 1 ) {
            const weather_type_id type = forced == WEATHER_NULL ?
                                         generator.get_weather_conditions( wr, sample ) :
                                         forced;
            const double rate = forced == WEATHER_NULL ? sample.climate_precipitation_mm_per_hour.value_or(
                                    precip_mm_per_hour( type->precip ) ) : precip_mm_per_hour( type->precip );
            result.rain += 6 * rate;
        }
    }
    cached.days.emplace( day, result );
    return result;
}
} // namespace

void clear_plant_climate_cache()
{
    cells.clear();
}

time_duration update_crop_climate( const map &here, const tripoint_bub_ms &p, item &seed,
                                   const furn_t &furniture, float growth_speed, float water_use )
{
    const islot_seed &slot = *seed.type->seed;
    const crop_climate_profile &climate = *slot.climate;
    const auto &thresholds = slot.get_cumulative_stage_thresholds();
    const int harvest = slot.get_harvest_stage_idx();
    const time_duration maturity = thresholds[std::max( 0, harvest - 1 )];
    const double per_model_day = model_days / to_days<double>( calendar::year_length( here.world() ) );
    const double average_need = climate.water_mm / climate.growing_days * per_model_day *
                                std::max( 0.01f, water_use ) *
                                iexamine::get_plant_water_consumption_multiplier( furniture );
    const bool covered = ccb::domains::maps::is_roofed( here,  p ) || p.z() < 0;
    const int max_water = iexamine::get_plant_max_water( furniture );
    const north_america::crop_soil_properties soil = max_water > 0 ?
            north_america::crop_soil_properties{} :
            north_america::crop_soil_at( here.ter( p ) );
    const double capacity = std::max( 12.0, average_need * 5 ) * soil.water_capacity;
    int irrigation = max_water > 0 ? iexamine::get_plant_water( seed ) : 0;
    double moisture = std::clamp( seed.get_var( "crop_soil_moisture_mm", capacity * 0.65 ),
                                  0.0, capacity );
    const time_point now = calendar::now( here.world() );
    time_point start = iexamine::get_plant_last_water_check( seed );
    if( start == time_point::from_turn( 0 ) ) {
        start = now - ccb::domains::items::age( seed, now );
    }

    time_duration effective = time_duration::from_turns( iexamine::get_plant_effective_growth_turns(
                                  seed ) );
    const int current_stage = iexamine::get_plant_current_stage_idx( here, p,
                              slot.get_growth_stages() );
    if( current_stage > 0 && current_stage <= static_cast<int>( thresholds.size() ) ) {
        effective = std::max( effective, thresholds[current_stage - 1] );
    }
    start = std::max( start, now - crop_history );
    const auto position = here.get_abs( p );
    const double rate = growth_speed * furniture.plant->growth_multiplier;
    double temperature_offset = 0;
    const ccb::sim::WorldRuntime *const wr = here.world();
    if( wr == nullptr || wr->weather() == nullptr ) {
        return 0_turns;
    }
    weather_manager &weather = *wr->weather();
    if( wr->active_map_context() != nullptr && &here == &wr->current_map() ) {
        const units::temperature ambient = weather.forced_temperature.value_or( weather.temperature );
        // Historical weather has no heater state; use the current local temperature offset.
        temperature_offset = units::to_celsius( weather.get_temperature( p ) ) -
                             units::to_celsius( ambient );
    }
    for( ; start + 1_days <= now; start += 1_days ) {
        const crop_day day = sample_day( position, start, weather );
        const double stage = std::clamp( effective / maturity, 0.0, 1.0 );
        const double need = average_need * ( 1.25 - 0.6 * std::abs( stage - climate.water_peak ) );
        const double rain = covered ? 0 : day.rain;
        if( max_water > 0 && rain > 0 ) {
            irrigation = std::min( max_water, irrigation + static_cast<int>( rain / charge_mm ) );
        } else {
            moisture = std::min( capacity, moisture + rain * soil.infiltration );
        }
        const int consumed = std::min( irrigation, static_cast<int>( std::ceil( need / charge_mm ) ) );
        irrigation -= consumed;
        const double available = moisture + consumed * charge_mm;
        const double water_ratio = std::clamp( available / need, 0.0, 1.0 );
        moisture = std::clamp( available - need, 0.0, capacity );
        moisture -= std::max( 0.0, moisture - 0.5 * capacity ) * soil.drainage;

        if( effective >= maturity ) {
            effective += 1_days * rate;
            if( effective >= thresholds.back() ) {
                start = now;
                break;
            }
            continue;
        }
        const double mean = ( day.low + day.high ) / 2;
        const double restraint = covered ? ( day.high - day.low ) * 0.2 : 0;
        const double low = std::min( mean, day.low + restraint ) + temperature_offset;
        const double high = std::max( mean, day.high - restraint ) + temperature_offset;
        const double heat_fraction = climate.heat_units( low, high ) * per_model_day / climate.degree_days;
        const double day_fraction = per_model_day / climate.growing_days;
        const double progress = std::min( heat_fraction, day_fraction ) * water_ratio * rate *
                                soil.root_growth;
        effective += maturity * progress;
    }

    if( max_water > 0 ) {
        iexamine::set_plant_water( seed, irrigation );
    }
    seed.set_var( "crop_soil_moisture_mm", moisture );
    iexamine::set_plant_last_water_check( seed, start );
    iexamine::set_plant_effective_growth_turns( seed, to_turns<int>( effective ) );
    return effective;
}

int fruit_model_day( const ccb::sim::WorldRuntime *const world, time_point when )
{
    const time_duration year = calendar::year_length( world );
    return static_cast<int>( ( ( time_past_new_year( world, when ) + year ) % year ) / year *
                             model_days );
}

bool has_local_fruit_climate( const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &pos )
{
    if( world == nullptr || world->weather() == nullptr ) {
        return false;
    }
    const auto &generator = world->weather()->get_cur_weather_gen();
    if( !generator.climate_location( world, pos ) ) {
        return false;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    return cell_at( cell, generator, world ).normals.has_value();
}

std::optional<int> local_fruit_ripe_day( const ccb::sim::WorldRuntime *world,
        const fruit_climate_profile &fruit, const tripoint_abs_ms &pos )
{
    if( world == nullptr || world->weather() == nullptr ) {
        return std::nullopt;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    const auto &generator = world->weather()->get_cur_weather_gen();
    crop_weather_cell &cached = cell_at( cell, generator, world );
    const auto previous = cached.ripening.find( fruit.harvest );
    if( previous != cached.ripening.end() ) {
        return previous->second;
    }
    auto result = cached.ripening.emplace( fruit.harvest, std::nullopt ).first;
    if( !cached.normals ) {
        return std::nullopt;
    }
    const auto &normals = *cached.normals;
    std::array<regional_climate::temperature_normal, model_days> means;
    for( int day = 0; day < model_days; ++day ) {
        means[day] = regional_climate::temperature_for_day( normals, day + 0.5 );
    }
    const int coldest = std::min_element( means.begin(), means.end(), []( const auto & a,
    const auto & b ) {
        return a.mean_c < b.mean_c;
    } ) - means.begin();
    const crop_climate_profile &growth = fruit.growth;
    double progressed = 0;
    double stored_rain = growth.water_mm / growth.growing_days * 10;
    const double need = growth.water_mm / growth.growing_days;
    for( int elapsed = 1; elapsed < model_days; ++elapsed ) {
        const int day = ( elapsed + coldest ) % model_days;
        const auto &sample = means[day];
        const double rain = normals.months[sample.month].precipitation_mm /
                            ( sample.month % 3 == 0 ? 31 : 30 );
        stored_rain = std::min( stored_rain + rain, need * 14 );
        const double heat = growth.heat_units( sample.mean_c - sample.daily_range_c,
                                               sample.mean_c + sample.daily_range_c );
        const double water_ratio = std::clamp( stored_rain / need, 0.2, 1.0 );
        if( heat > 0 ) {
            stored_rain = std::max( 0.0, stored_rain - need );
        }
        progressed += std::min( heat / growth.degree_days, 1.0 / growth.growing_days ) * water_ratio;
        if( progressed >= 1.0 ) {
            result->second = day;
            break;
        }
    }
    return result->second;
}

bool local_fruit_is_ripe( const ccb::sim::WorldRuntime *world, const fruit_climate_profile &fruit,
                          const tripoint_abs_ms &pos, time_point when )
{
    const auto ripe = local_fruit_ripe_day( world, fruit, pos );
    if( !ripe ) {
        return false;
    }
    const int elapsed = ( fruit_model_day( world, when ) - *ripe + model_days ) % model_days;
    return elapsed < fruit.bearing_days;
}
