#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_HIGHWAY_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_HIGHWAY_INTERNAL_H

#include <utility> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/worldgen/omdata.h" // IWYU pragma: export

namespace ccb::internal::overmap_highway_split
{
std::pair<tripoint_om_omt, om_direction::type> closest_corner_in_direction(
    const tripoint_om_omt &p1,
    const tripoint_om_omt &p2, const om_direction::type &direction );
bool point_outside_overmap_corner( const tripoint_om_omt &p, int corner_length );
void highway_special_offset( tripoint_om_omt &special_point,
                             om_direction::type special_dir );
} // namespace ccb::internal::overmap_highway_split

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_HIGHWAY_INTERNAL_H
