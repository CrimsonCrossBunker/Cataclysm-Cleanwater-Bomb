#pragma once
#ifndef CATA_SRC_CLIMATE_SEASONS_H
#define CATA_SRC_CLIMATE_SEASONS_H

#include <array>
#include <optional>

#include "domains/systems/calendar.h"
#include "domains/worldgen/regional_climate.h"

namespace regional_climate
{
constexpr int model_year_days = 364;

struct temperature_normal {
    int month;
    double mean_c;
    double daily_range_c;
};

temperature_normal temperature_for_day( const normals &climate, double model_day );

struct seasonal_cycle {
    std::array<season_type, model_year_days> air;
    std::array<season_type, model_year_days> foliage;
};

seasonal_cycle seasonal_calendar( const normals &climate );
void set_calendar_location( ccb::sim::WorldRuntime &world, std::optional<coordinates> location );
void set_calendar_location( ccb::sim::WorldRuntime *world, std::optional<coordinates> location );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_calendar_location( std::optional<coordinates> location );
} // namespace regional_climate

// Calendar season-change query forward-declarations (defined in calendar_split_formatting.cpp).
std::optional<time_duration> time_until_season_change( const ccb::sim::WorldRuntime &world,
        const time_point &p );
std::optional<time_duration> time_until_season_change( const ccb::sim::WorldRuntime *world,
        const time_point &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::optional<time_duration> time_until_season_change( const time_point &p );

#endif // CATA_SRC_CLIMATE_SEASONS_H
