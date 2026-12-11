#include "domains/worldgen/plant_climate_split_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/init.h"
#include "domains/game/world_ops.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/value_ptr.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "item.h"
#include "sim/world/world_runtime.h"

namespace
{
struct weighted_crop {
    field_crop crop;
    unsigned weight;
};

struct photoperiod_reference_point {
    regional_climate::coordinates location;
    std::pair<double, double> temperatures;
    double sensitivity = 0.0;
};

const itype_id itype_seed_wheat( "seed_wheat" );
const itype_id itype_seed_red_winter_wheat( "seed_red_winter_wheat" );

const options_manager *resolve_options( const ccb::sim::WorldRuntime *world )
{
    if( world != nullptr && world->options() != nullptr ) {
        return world->options();
    }
    return DynamicDataLoader::get_instance().options();
}

int crop_calendar_day( const JsonValue &value )
{
    constexpr std::array<int, 12> month_lengths{{
            31, 28, 31, 30, 31, 30,
            31, 31, 30, 31, 30, 31
        }};
    const int encoded = value.get_int();
    const int month = encoded / 100;
    const int day = encoded % 100;
    if( month < 1 || month > 12 || day < 1 || day > month_lengths[month - 1] ) {
        value.throw_error( "Expected a planting or harvest date in MMDD form" );
    }
    const int quarter = ( month - 1 ) / 3;
    const int within_quarter = ( month - 1 ) % 3;
    constexpr std::array<int, 3> month_start = { 0, 31, 61 };
    return quarter * 91 + month_start[within_quarter] +
           std::min( day, within_quarter == 0 ? 31 : 30 ) - 1;
}

weighted_crop parse_weighted_crop( const JsonValue &row )
{
    const JsonArray values = row.get_array();
    const int weight = values.get_int( 1 );
    if( weight <= 0 || weight > 100 ) {
        row.throw_error( "Field crop weights must be between 1 and 100" );
    }
    const int planting = crop_calendar_day( values[2] );
    const int harvest = crop_calendar_day( values[3] );
    const int default_offset = planting > harvest ? -1 : 0;
    int year_offset = default_offset;
    std::optional<double> photoperiod;
    if( values.size() > 4 ) {
        const JsonObject cultivar = values.get_object( 4 );
        year_offset = cultivar.get_int( "planting_year_offset", default_offset );
        if( cultivar.has_member( "photoperiod_sensitivity" ) ) {
            photoperiod = cultivar.get_float( "photoperiod_sensitivity" );
            if( *photoperiod < 0 || *photoperiod > 1 ) {
                row.throw_error( "Photoperiod sensitivity must be between 0 and 1" );
            }
        }
    }
    if( year_offset != default_offset ) {
        row.throw_error( "Field planting year must match the planting and harvest dates" );
    }
    return {
        { itype_id( values.get_string( 0 ) ), planting, harvest, year_offset, photoperiod },
        static_cast<unsigned>( weight )
    };
}

const std::vector<weighted_crop> &regional_field_options( point_abs_omt field )
{
    static const auto profiles = [] {
        std::unordered_map<std::string, std::vector<weighted_crop>> result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_field_crops.json",
                             [&]( const JsonValue & data )
        {
            const JsonObject root = data.get_object();
            root.allow_omitted_members();
            for( const JsonMember entry : root.get_object( "regions" ) ) {
                std::vector<weighted_crop> &options = result[entry.name()];
                for( const JsonValue row : entry.get_array() ) {
                    options.push_back( parse_weighted_crop( row ) );
                }
            }
        } );
        return result;
    }();
    static const std::vector<weighted_crop> empty;
    const point_abs_ms center = project_to<coords::ms>( field ) + point( SEEX, SEEY );
    const auto options = profiles.find( std::string( north_america::jurisdiction_at( center ) ) );
    return options == profiles.end() ? empty : options->second;
}

std::optional<field_crop> weighted_field_crop( const ccb::sim::WorldRuntime *world,
        const std::vector<weighted_crop> &options, point_abs_omt field )
{
    const unsigned total = std::accumulate( options.begin(), options.end(), 0u,
    []( unsigned sum, const weighted_crop &choice ) {
        return sum + choice.weight;
    } );
    if( total == 0 ) {
        return std::nullopt;
    }
    unsigned roll = static_cast<unsigned>(
                        ccb::internal::plant_climate_split::field_hash( world, field ) % total );
    for( const weighted_crop &choice : options ) {
        if( roll < choice.weight ) {
            return choice.crop;
        }
        roll -= choice.weight;
    }
    return std::nullopt;
}

double crop_solar_angle( const ccb::sim::WorldRuntime *world, time_point date )
{
    constexpr double pi = 3.14159265358979323846;
    const season_effective_time effective( world, date );
    return 2 * pi * ( time_past_new_year( world, effective.t ) /
                      calendar::year_length( world ) +
                      1.0 / ccb::internal::plant_climate_split::model_days );
}

double crop_daylight_hours( const ccb::sim::WorldRuntime *world, double latitude, time_point date )
{
    constexpr double pi = 3.14159265358979323846;
    const double declination = 0.409 * std::sin( crop_solar_angle( world, date ) - 1.39 );
    const double phi = std::clamp( latitude, -89.9, 89.9 ) * pi / 180;
    return 24 / pi * std::acos( std::clamp( -std::tan( phi ) * std::tan( declination ),
                                            -1.0, 1.0 ) );
}

double reference_evapotranspiration( const ccb::sim::WorldRuntime *world, double latitude,
                                     time_point date, double low, double high )
{
    constexpr double pi = 3.14159265358979323846;
    const double angle = crop_solar_angle( world, date );
    const double phi = std::clamp( latitude, -89.9, 89.9 ) * pi / 180;
    const double declination = 0.409 * std::sin( angle - 1.39 );
    const double sunset = std::acos(
                              std::clamp( -std::tan( phi ) * std::tan( declination ), -1.0, 1.0 ) );
    const double radiation = 24 * 60 / pi * 0.0820 * ( 1 + 0.033 * std::cos( angle ) ) *
                             ( sunset * std::sin( phi ) * std::sin( declination ) +
                               std::cos( phi ) * std::cos( declination ) * std::sin( sunset ) );
    // FAO-56 Hargreaves: radiation in MJ/m²/day becomes equivalent evaporation in mm/day.
    return std::max( 0.0, 0.0023 * ( ( low + high ) / 2 + 17.8 ) *
                     std::sqrt( std::max( 0.0, high - low ) ) * 0.408 * radiation );
}

std::pair<double, double> seasonal_temperature_range( const regional_climate::normals &climate )
{
    double coldest = 100.0;
    double warmest = -100.0;
    for( const auto &month : climate.months ) {
        const double mean = ( month.low_c + month.high_c ) / 2;
        coldest = std::min( coldest, mean );
        warmest = std::max( warmest, mean );
    }
    return { coldest, warmest };
}

const std::unordered_map<itype_id, std::vector<photoperiod_reference_point>> &
photoperiod_references()
{
    static const auto references = [] {
        std::unordered_map<itype_id, std::vector<photoperiod_reference_point>> result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_crop_phenology.json",
                             [&]( const JsonValue & data )
        {
            const JsonObject root = data.get_object();
            root.allow_omitted_members();
            for( const JsonMember crop : root.get_object( "photoperiod_reference_points" ) ) {
                for( const JsonValue row : crop.get_array() ) {
                    const JsonArray values = row.get_array();
                    const auto location = regional_climate::station_location( values.get_string( 0 ) );
                    const double sensitivity = values.get_float( 1 );
                    if( !location || sensitivity < 0 || sensitivity > 1 ) {
                        row.throw_error( "Invalid crop photoperiod reference point" );
                    }
                    if( const auto normals = regional_climate::at( *location ) ) {
                        result[itype_id( crop.name() )].push_back( {
                            *location, seasonal_temperature_range( *normals ), sensitivity
                        } );
                    }
                }
            }
        } );
        return result;
    }();
    return references;
}

ccb::internal::plant_climate_split::crop_day build_crop_day(
    const ccb::sim::WorldRuntime *world, const weather_manager &weather,
    const weather_generator &generator, const ccb::internal::plant_climate_split::crop_weather_cell &cell,
    const tripoint_abs_ms &location, time_point start, bool field_history )
{
    const std::string eternal = options_manager::get_option<std::string>(
                                    resolve_options( world ), "ETERNAL_WEATHER" );
    const weather_type_id forced = field_history ? WEATHER_NULL :
                                   eternal == "normal" ? weather.weather_override : weather_type_id( eternal );
    const unsigned int seed = world != nullptr ? ccb::domains::game::get_seed( *world ) : 0;
    // Historical fields use the same regional rain events as live weather, without debug overrides.
    ccb::internal::plant_climate_split::crop_day result{ 100.0, -100.0, {}, 0.0, 12.0 };
    for( int hour = 0; hour < 24; ++hour ) {
        const w_point sample = generator.sample_weather( location, start + hour * 1_hours, seed,
                               false, &cell.normals, world );
        const double c = units::to_celsius( field_history ? sample.temperature :
                                            weather.forced_temperature.value_or( sample.temperature ) );
        result.low = std::min( result.low, c );
        result.high = std::max( result.high, c );
        if( c <= 1.0 ) {
            continue;
        }
        if( forced == WEATHER_NULL && sample.climate_precipitation_mm_per_hour ) {
            result.rain[hour] = *sample.climate_precipitation_mm_per_hour;
            continue;
        }
        const weather_type_id type = forced == WEATHER_NULL ?
                                     generator.get_weather_conditions(
                                         const_cast<ccb::sim::WorldRuntime *>( world ), sample ) :
                                     forced;
        if( type->rains ) {
            result.rain[hour] = precip_mm_per_hour( type->precip );
        }
    }
    const auto geographic = north_america::active( world ) ?
                            std::optional<regional_climate::coordinates>(
                                north_america::location( location.xy() ) ) :
                            generator.climate_location( world, location );
    const double lat = geographic ? geographic->latitude : 42.0;
    result.reference_et_mm = reference_evapotranspiration( world, lat, start, result.low, result.high );
    result.daylight_hours = crop_daylight_hours( world, lat, start );
    return result;
}

std::optional<time_point> field_sowing_at( const ccb::sim::WorldRuntime *world,
        const field_crop &crop, point_abs_omt field, time_point when )
{
    field_crop local = crop;
    // Stagger adjacent fields within the local planting window without varying within a field.
    const int planting_delay = static_cast<int>(
                                   ( ccb::internal::plant_climate_split::field_hash( world, field ) >> 8 ) % 10 );
    if( crop.seed.is_valid() && crop.seed->seed && crop.seed->seed->climate &&
        crop.planting_year_offset == 0 && crop.planting_day < crop.harvest_day ) {
        if( world == nullptr || world->weather() == nullptr ) {
            return std::nullopt;
        }
        const crop_climate_profile &growth = *crop.seed->seed->climate;
        const auto *cell = ccb::internal::plant_climate_split::cell_at(
                               world, snow_climate_cell( tripoint_abs_omt( field, 0 ) ),
                               world->weather()->get_cur_weather_gen() );
        const int latest = std::min( crop.harvest_day - 1, crop.planting_day + 35 );
        local.planting_day = std::min( latest, crop.planting_day + planting_delay );
        if( cell != nullptr && cell->normals ) {
            const double minimum = std::max( 5.0, growth.base_c + 2.0 );
            for( int day = crop.planting_day; day <= latest; ++day ) {
                const auto temperature = regional_climate::temperature_for_day( *cell->normals, day );
                if( temperature.mean_c >= minimum && temperature.mean_c - temperature.daily_range_c >=
                    std::max( growth.min_c, growth.base_c - 5 ) ) {
                    local.planting_day = std::min( latest, day + planting_delay );
                    return local.sowing_date( world, when );
                }
            }
            return std::nullopt;
        }
    } else if( crop.planting_year_offset < 0 ) {
        local.planting_day = std::min( crop.planting_day + planting_delay,
                                       regional_climate::model_year_days - 1 );
    }
    return local.sowing_date( world, when );
}

std::optional<field_crop> match_existing_field_crop( const ccb::sim::WorldRuntime *world,
        const std::vector<weighted_crop> &options, point_abs_omt origin,
        const itype_id &existing_seed )
{
    const weighted_crop *matching = nullptr;
    const weighted_crop *winter_wheat = nullptr;
    for( const weighted_crop &choice : options ) {
        if( choice.crop.seed == existing_seed ) {
            matching = &choice;
        }
        if( choice.crop.seed == itype_seed_red_winter_wheat ) {
            winter_wheat = &choice;
        }
    }
    if( existing_seed == itype_seed_wheat && winter_wheat != nullptr ) {
        const std::size_t h = ccb::internal::plant_climate_split::field_hash( world, origin );
        if( !matching || h % ( matching->weight + winter_wheat->weight ) < winter_wheat->weight ) {
            return winter_wheat->crop;
        }
    }
    if( matching != nullptr ) {
        return matching->crop;
    }
    if( existing_seed.is_valid() && existing_seed->seed && existing_seed->seed->climate ) {
        const crop_climate_profile &climate = *existing_seed->seed->climate;
        if( climate.vernalization_days > 0 ) {
            return field_crop{ existing_seed, 273, 211, -1 };
        }
        return field_crop{ existing_seed, climate.base_c >= 8 ? 125 : 105, 303, 0 };
    }
    return std::nullopt;
}

std::optional<int> compute_fruit_ripe_day( const fruit_climate_profile &fruit,
        const regional_climate::normals &normals )
{
    std::array<regional_climate::temperature_normal,
        ccb::internal::plant_climate_split::model_days> means;
    for( int day = 0; day < ccb::internal::plant_climate_split::model_days; ++day ) {
        means[day] = regional_climate::temperature_for_day( normals, day + 0.5 );
    }
    const int coldest = std::min_element( means.begin(), means.end(), []( const auto & a,
    const auto & b ) {
        return a.mean_c < b.mean_c;
    } ) - means.begin();
    const crop_climate_profile &growth = fruit.growth;
    double progressed = 0.0;
    double stored_rain = growth.water_mm / growth.growing_days * 10;
    const double need = growth.water_mm / growth.growing_days;
    for( int elapsed = 1; elapsed < ccb::internal::plant_climate_split::model_days; ++elapsed ) {
        const int day = ( elapsed + coldest ) % ccb::internal::plant_climate_split::model_days;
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
            return day;
        }
    }
    return std::nullopt;
}
} // namespace

namespace ccb::internal::plant_climate_split
{

crop_climate_world_state *try_slot_state( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    std::shared_ptr<void> slot = world->get_or_init_cache_slot(
                                     ccb::sim::WorldDomainSlot::crop_climate,
    []() -> std::shared_ptr<void> {
        return std::make_shared<crop_climate_world_state>();
    } );
    return static_cast<crop_climate_world_state *>( slot.get() );
}

std::size_t field_hash( const ccb::sim::WorldRuntime *world, point_abs_omt field )
{
    const unsigned int seed = world != nullptr ? ccb::domains::game::get_seed( *world ) : 0;
    return std::hash<point_abs_omt>{}( field ) ^ seed;
}

bool is_crop_field( const ccb::sim::WorldRuntime *world, point_abs_omt field )
{
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const oter_id &terrain = omb->ter_existing( tripoint_abs_omt( field, 0 ) );
    return terrain && terrain->get_travel_cost_type() == oter_travel_cost_type::crop_field;
}

point_abs_omt field_origin( const ccb::sim::WorldRuntime *world, point_abs_omt field )
{
    crop_climate_world_state *const state = try_slot_state( world );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( state == nullptr || omb == nullptr ) {
        return field;
    }
    if( const auto known = state->field_origins.find( field ); known != state->field_origins.end() ) {
        return known->second;
    }
    if( !is_crop_field( world, field ) ) {
        return field;
    }
    // Farmland specials stay within an overmap. Roads and other terrain separate parcels.
    const auto region = project_to<coords::om>( field );
    const auto special = omb->overmap_special_at( tripoint_abs_omt( field, 0 ) );
    std::vector<point_abs_omt> parcel{ field };
    std::unordered_set<point_abs_omt> seen{ field };
    point_abs_omt origin = field;
    for( std::size_t i = 0; i < parcel.size(); ++i ) {
        for( const point &step : four_cardinal_directions ) {
            const point_abs_omt next = parcel[i] + step;
            if( project_to<coords::om>( next ) == region && seen.insert( next ).second &&
                is_crop_field( world, next ) &&
                omb->overmap_special_at( tripoint_abs_omt( next, 0 ) ) == special ) {
                parcel.push_back( next );
                origin = std::min( origin, next );
            }
        }
    }
    for( const point_abs_omt &member : parcel ) {
        state->field_origins.emplace( member, origin );
    }
    return origin;
}

crop_weather_cell *cell_at( const ccb::sim::WorldRuntime *world, const tripoint_abs_omt &cell,
                            const weather_generator &generator )
{
    crop_climate_world_state *const state = try_slot_state( world );
    if( state == nullptr || world->weather() == nullptr ) {
        return nullptr;
    }
    const weather_manager &weather = *world->weather();
    const crop_climate_cache_key current{
        ccb::domains::game::get_seed( *world ), &generator, calendar::year_length( world ),
        calendar::eternal_season( world ), calendar::start_of_game_for( world ),
        options_manager::get_option<std::string>( resolve_options( world ), "ETERNAL_WEATHER" ),
        weather.weather_override, weather.forced_temperature, weather.climate_origin,
        north_america::active( world )
    };
    if( state->previous_key != current ) {
        state->cells.clear();
        state->previous_key = current;
    }
    if( const auto found = state->cells.find( cell ); found != state->cells.end() ) {
        return &found->second;
    }
    if( state->cells.size() >= 32 ) {
        state->cells.clear();
    }
    crop_weather_cell &sample = state->cells[cell];
    const tripoint_abs_ms center = project_to<coords::ms>( cell ) + point( 384, 384 );
    sample.normals = north_america::active( world ) ?
                     regional_climate::at( north_america::location( center.xy() ),
                                           north_america::elevation_active( world ) ) :
                     generator.climate_at( world, center );
    return &sample;
}

const crop_day *sample_day( const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &pos,
                            time_point date, bool field_history )
{
    if( world == nullptr || world->weather() == nullptr ) {
        return nullptr;
    }
    const weather_manager &weather = *world->weather();
    const weather_generator &generator = weather.get_cur_weather_gen();
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    crop_weather_cell *const cached = cell_at( world, cell, generator );
    if( cached == nullptr ) {
        return nullptr;
    }
    const time_point start = date - time_past_midnight( date );
    const int day = to_days<int>( start - calendar::turn_zero );
    auto &days = field_history ? cached->field_history : cached->days;
    if( const auto found = days.find( day ); found != days.end() ) {
        return &found->second;
    }
    if( days.size() >= 768 ) {
        days.clear();
    }
    const tripoint_abs_ms location = project_to<coords::ms>( cell ) + point( 384, 384 );
    crop_day built = build_crop_day( world, weather, generator, *cached, location, start, field_history );
    return &days.emplace( day, std::move( built ) ).first->second;
}

double estimated_photoperiod_sensitivity( const ccb::sim::WorldRuntime *world,
        const itype_id &seed, const tripoint_abs_ms &pos, double fallback )
{
    if( world == nullptr || world->weather() == nullptr ) {
        return fallback;
    }
    const tripoint_abs_omt climate_cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    crop_weather_cell *const cell = cell_at( world, climate_cell,
                                    world->weather()->get_cur_weather_gen() );
    if( cell == nullptr ) {
        return fallback;
    }
    if( const auto found = cell->photoperiod.find( seed ); found != cell->photoperiod.end() ) {
        return found->second;
    }
    const auto &refs = photoperiod_references();
    const auto found = refs.find( seed );
    if( found == refs.end() || !cell->normals ) {
        return fallback;
    }
    constexpr double radians = 3.14159265358979323846 / 180;
    const auto location = north_america::location(
                              ( project_to<coords::ms>( climate_cell ) + point( 384, 384 ) ).xy() );
    const auto temperatures = seasonal_temperature_range( *cell->normals );
    std::vector<std::pair<double, double>> candidates;
    for( const photoperiod_reference_point &ref : found->second ) {
        const double north_km = ( location.latitude - ref.location.latitude ) * 111.195;
        const double east_km = std::remainder( location.longitude - ref.location.longitude, 360.0 ) *
                               111.195 * std::cos( ( location.latitude + ref.location.latitude ) / 2 * radians );
        const double cold = ( temperatures.first - ref.temperatures.first ) / 4;
        const double warm = ( temperatures.second - ref.temperatures.second ) / 4;
        const double score = ( north_km * north_km + east_km * east_km ) / ( 750 * 750 ) +
                             cold * cold + warm * warm;
        candidates.emplace_back( score, ref.sensitivity );
    }
    std::sort( candidates.begin(), candidates.end() );
    double total_weight = 0.0;
    double weighted = 0.0;
    for( std::size_t i = 0; i < std::min<std::size_t>( 3, candidates.size() ); ++i ) {
        const double weight = 1 / std::pow( 1 + candidates[i].first, 2 );
        total_weight += weight;
        weighted += weight * candidates[i].second;
    }
    const double sensitivity = total_weight > 0 ?
                               std::clamp( weighted / total_weight, 0.0, 1.0 ) : fallback;
    return cell->photoperiod.emplace( seed, sensitivity ).first->second;
}

} // namespace ccb::internal::plant_climate_split

crop_climate_profile crop_climate_profile::load( const JsonObject &jo )
{
    const crop_climate_profile result{
        jo.get_float( "base_c" ), jo.get_float( "optimum_c" ),
        jo.get_float( "min_c" ), jo.get_float( "max_c" ),
        jo.get_float( "degree_days" ), jo.get_float( "water_mm" ), jo.get_int( "growing_days" ),
        jo.get_float( "water_peak", 0.5 ), jo.get_int( "vernalization_days", 0 ),
        jo.get_float( "root_zone_water_mm", 0.0 ), jo.get_float( "harvest_yield_g_per_m2", 0.0 ),
        jo.get_float( "photoperiod_sensitivity", 0.0 )
    };
    if( result.min_c > result.base_c || result.base_c >= result.optimum_c ||
        result.optimum_c >= result.max_c || result.degree_days <= 0 ||
        result.water_mm <= 0 || result.growing_days <= 0 ||
        result.water_peak < 0 || result.water_peak > 1 || result.vernalization_days < 0 ||
        result.root_zone_water_mm < 0 || result.harvest_yield_g_per_m2 < 0 ||
        result.photoperiod_sensitivity < 0 || result.photoperiod_sensitivity > 1 ) {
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

std::optional<time_point> field_crop::sowing_date( const ccb::sim::WorldRuntime *world,
        time_point when ) const
{
    constexpr int calendar_days = ccb::internal::plant_climate_split::model_days;
    const time_duration year = calendar::year_length( world );
    const auto day_offset = [year]( int day ) {
        return time_duration::from_turns( std::lround(
                                              to_turns<double>( year ) * day / calendar_days ) );
    };
    time_point harvest_year = when - time_past_new_year( world, when );
    if( when >= harvest_year + day_offset( harvest_day + 1 ) ) {
        harvest_year += year;
    }
    const time_point planted = harvest_year + year * planting_year_offset + day_offset( planting_day );
    return planted <= when ? std::optional<time_point>( planted ) : std::nullopt;
}

std::optional<field_crop> regional_field_crop( const ccb::sim::WorldRuntime *world,
        point_abs_omt field, const itype_id &existing_seed )
{
    const point_abs_omt origin = existing_seed.is_null() ?
                                 ccb::internal::plant_climate_split::field_origin( world, field ) : field;
    const auto &options = regional_field_options( origin );
    if( !existing_seed.is_null() ) {
        return match_existing_field_crop( world, options, origin, existing_seed );
    }
    auto *const state = ccb::internal::plant_climate_split::try_slot_state( world );
    if( state == nullptr ) {
        return std::nullopt;
    }
    if( const auto known = state->field_crops.find( origin ); known != state->field_crops.end() ) {
        return known->second;
    }
    const time_point cataclysm_start = calendar::start_of_cataclysm_for( world );
    std::vector<weighted_crop> in_season;
    std::copy_if( options.begin(), options.end(), std::back_inserter( in_season ),
    [&]( const weighted_crop &choice ) {
        return choice.crop.seed.is_valid() && choice.crop.seed->seed &&
               regional_field_sowing( world, choice.crop, origin, cataclysm_start );
    } );
    if( options.empty() && ccb::internal::plant_climate_split::is_crop_field( world, field ) ) {
        const auto wheat = regional_field_crop( world, origin, itype_seed_wheat );
        if( wheat && regional_field_sowing( world, *wheat, origin, cataclysm_start ) ) {
            in_season.push_back( { *wheat, 1 } );
        }
    }
    return state->field_crops.emplace( origin,
                                       weighted_field_crop( world, in_season, origin ) ).first->second;
}

std::optional<time_point> regional_field_sowing( const ccb::sim::WorldRuntime *world,
        const field_crop &crop, point_abs_omt field, time_point when )
{
    return field_sowing_at( world, crop,
                            ccb::internal::plant_climate_split::field_origin( world, field ), when );
}

int fruit_model_day( const ccb::sim::WorldRuntime *const world, time_point when )
{
    const time_duration year = calendar::year_length( world );
    return static_cast<int>( ( ( time_past_new_year( world, when ) + year ) % year ) / year *
                             ccb::internal::plant_climate_split::model_days );
}

bool has_local_fruit_climate( const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &pos )
{
    if( world == nullptr || world->weather() == nullptr ) {
        return false;
    }
    const weather_generator &generator = world->weather()->get_cur_weather_gen();
    if( !generator.climate_location( world, pos ) ) {
        return false;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    const auto *cached = ccb::internal::plant_climate_split::cell_at( world, cell, generator );
    return cached != nullptr && cached->normals.has_value();
}

std::optional<int> local_fruit_ripe_day( const ccb::sim::WorldRuntime *world,
        const fruit_climate_profile &fruit, const tripoint_abs_ms &pos )
{
    if( world == nullptr || world->weather() == nullptr ) {
        return std::nullopt;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( pos ) );
    const weather_generator &generator = world->weather()->get_cur_weather_gen();
    auto *const cached = ccb::internal::plant_climate_split::cell_at( world, cell, generator );
    if( cached == nullptr ) {
        return std::nullopt;
    }
    if( const auto previous = cached->ripening.find( fruit.harvest ); previous != cached->ripening.end() ) {
        return previous->second;
    }
    auto result = cached->ripening.emplace( fruit.harvest, std::nullopt ).first;
    if( !cached->normals ) {
        return std::nullopt;
    }
    result->second = compute_fruit_ripe_day( fruit, *cached->normals );
    return result->second;
}

bool local_fruit_is_ripe( const ccb::sim::WorldRuntime *world, const fruit_climate_profile &fruit,
                          const tripoint_abs_ms &pos, time_point when )
{
    const auto ripe = local_fruit_ripe_day( world, fruit, pos );
    if( !ripe ) {
        return false;
    }
    const int model_days = ccb::internal::plant_climate_split::model_days;
    const int elapsed = ( fruit_model_day( world, when ) - *ripe + model_days ) % model_days;
    return elapsed < fruit.bearing_days;
}

void clear_plant_climate_cache( ccb::sim::WorldRuntime *world )
{
    auto *const state = ccb::internal::plant_climate_split::try_slot_state( world );
    if( state == nullptr ) {
        return;
    }
    state->cells.clear();
    state->field_origins.clear();
    state->field_crops.clear();
    state->previous_key.reset();
}
