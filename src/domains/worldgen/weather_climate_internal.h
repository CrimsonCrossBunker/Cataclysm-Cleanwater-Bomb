#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_WEATHER_CLIMATE_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_WEATHER_CLIMATE_INTERNAL_H

#include <optional> // IWYU pragma: export

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

struct w_point;

namespace weather_detail
{
std::optional<double> regional_precipitation_rate( const weather_type_id &type,
        const w_point &sample );
} // namespace weather_detail

#endif // CATA_SRC_DOMAINS_WORLDGEN_WEATHER_CLIMATE_INTERNAL_H
