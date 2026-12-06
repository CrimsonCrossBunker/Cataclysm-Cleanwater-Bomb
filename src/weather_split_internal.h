#pragma once
#ifndef CATA_SRC_WEATHER_SPLIT_INTERNAL_H
#define CATA_SRC_WEATHER_SPLIT_INTERNAL_H

#include <optional>

#include "type_id.h"
#include "character.h" // IWYU pragma: export
#include "map.h" // IWYU pragma: export

struct w_point;

namespace weather_detail
{
std::optional<double> regional_precipitation_rate( const weather_type_id &type,
        const w_point &sample );
} // namespace weather_detail

#endif // CATA_SRC_WEATHER_SPLIT_INTERNAL_H
