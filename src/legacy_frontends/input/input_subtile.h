#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_SUBTILE_H
#define CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_SUBTILE_H

#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"

class map;

namespace ccb::legacy_frontends::input_subtile
{

bool has_subtile_vehicle_at( const map &here, const tripoint_bub_ms &tile,
                             const std::optional<point> &sub );

} // namespace ccb::legacy_frontends::input_subtile

#endif // CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_SUBTILE_H
