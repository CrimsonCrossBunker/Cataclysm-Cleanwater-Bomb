#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_PLANT_CLIMATE_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_PLANT_CLIMATE_INTERNAL_H

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/regional_climate.h"

class weather_generator;
struct map_data_common_t;

namespace ccb::internal::plant_climate_split
{

inline constexpr int model_days = regional_climate::model_year_days;
inline constexpr double charge_mm = 0.25; // A 250 mL water charge spread over a 1 m² tile.

struct crop_day {
    double low = 0.0;
    double high = 0.0;
    std::array<double, 24> rain{};
    double reference_et_mm = 0.0;
    double daylight_hours = 12.0;
};

struct crop_weather_cell {
    std::optional<regional_climate::normals> normals;
    std::unordered_map<int, crop_day> days;
    std::unordered_map<int, crop_day> field_history;
    std::unordered_map<harvest_id, std::optional<int>> ripening;
    std::unordered_map<itype_id, double> photoperiod;
};

struct crop_climate_cache_key {
    unsigned int seed = 0;
    const weather_generator *generator = nullptr;
    time_duration year_length = 0_turns;
    bool eternal_season = false;
    time_point start_of_game = calendar::turn_zero;
    std::string eternal_weather;
    weather_type_id weather_override;
    std::optional<units::temperature> forced_temperature;
    std::optional<point_abs_ms> climate_origin;
    bool na_active = false;

    bool operator==( const crop_climate_cache_key &rhs ) const {
        return std::tie( seed, generator, year_length, eternal_season, start_of_game,
                         eternal_weather, weather_override, forced_temperature,
                         climate_origin, na_active ) ==
               std::tie( rhs.seed, rhs.generator, rhs.year_length, rhs.eternal_season,
                         rhs.start_of_game, rhs.eternal_weather, rhs.weather_override,
                         rhs.forced_temperature, rhs.climate_origin, rhs.na_active );
    }
    bool operator!=( const crop_climate_cache_key &rhs ) const {
        return !( *this == rhs );
    }
};

struct crop_climate_world_state {
    std::unordered_map<tripoint_abs_omt, crop_weather_cell> cells;
    std::unordered_map<point_abs_omt, point_abs_omt> field_origins;
    std::unordered_map<point_abs_omt, std::optional<field_crop>> field_crops;
    std::optional<crop_climate_cache_key> previous_key;
};

crop_climate_world_state *try_slot_state( const ccb::sim::WorldRuntime *world );
crop_weather_cell *cell_at( const ccb::sim::WorldRuntime *world,
                            const tripoint_abs_omt &cell,
                            const weather_generator &generator );
const crop_day *sample_day( const ccb::sim::WorldRuntime *world,
                            const tripoint_abs_ms &pos, time_point date,
                            bool field_history = false );

double crop_rain_for_interval( const crop_day &day, time_duration elapsed,
                               time_duration duration );
north_america::crop_soil_properties crop_soil( const map &here, const tripoint_bub_ms &p,
        const furn_t &furniture );
double effective_crop_turns( const item &seed );
double crop_water_need( const ccb::sim::WorldRuntime *world, const item &seed,
                        const furn_t &furniture, double stage,
                        double water_use, double reference_et );
double crop_base_water_capacity( const crop_climate_profile &climate );
bool winter_crop_dormant( const crop_climate_profile &climate, double mean_c );
double crop_temperature_offset( const map &here, const tripoint_bub_ms &p, bool sheltered );
double crop_heat_fraction( const map &here, const tripoint_bub_ms &p,
                           const crop_climate_profile &climate, const crop_day &day,
                           bool sheltered );
double vernalization_fraction( double low, double high );
double crop_photoperiod_factor( double sensitivity, double daylight_hours );
double estimated_photoperiod_sensitivity( const ccb::sim::WorldRuntime *world,
        const itype_id &seed,
        const tripoint_abs_ms &pos, double fallback );

std::size_t field_hash( const ccb::sim::WorldRuntime *world, point_abs_omt field );
bool is_crop_field( const ccb::sim::WorldRuntime *world, point_abs_omt field );
point_abs_omt field_origin( const ccb::sim::WorldRuntime *world, point_abs_omt field );
std::optional<time_point> field_sowing_at( const ccb::sim::WorldRuntime *world,
        const field_crop &crop, point_abs_omt field, time_point when );

} // namespace ccb::internal::plant_climate_split

#endif // CATA_SRC_DOMAINS_WORLDGEN_PLANT_CLIMATE_INTERNAL_H
