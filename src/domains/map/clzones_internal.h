#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_CLZONES_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_CLZONES_INTERNAL_H

#include "core/map_fwd.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class zone_manager;

namespace ccb::internal::clzones_split
{

map *zone_map( const zone_manager &mgr );

} // namespace ccb::internal::clzones_split

#endif // CATA_SRC_DOMAINS_MAP_CLZONES_INTERNAL_H
