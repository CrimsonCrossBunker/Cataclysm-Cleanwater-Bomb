#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_EXTRAS_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAP_EXTRAS_INTERNAL_H

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class map;

namespace ccb::internal::map_extras_split
{
extern const mongroup_id GROUP_FUNGI_FUNGALOID;
extern const ter_str_id ter_t_dirt;
extern const ter_str_id ter_t_dirtmound;
extern const map_extra_id map_extra_mx_fungal_zone;
} // namespace ccb::internal::map_extras_split

namespace MapExtras
{
bool mx_null( map &, const tripoint_abs_sm & );
bool mx_helicopter( map &m, const tripoint_abs_sm &abs_sub );
bool mx_portal_in( map &m, const tripoint_abs_sm &abs_sub );
bool mx_shrubbery( map &m, const tripoint_abs_sm &abs_sub );
bool mx_grove( map &m, const tripoint_abs_sm &abs_sub );
bool mx_pond( map &m, const tripoint_abs_sm &abs_sub );
bool mx_reed( map &m, const tripoint_abs_sm &abs_sub );
bool mx_roadworks( map &m, const tripoint_abs_sm &abs_sub );
bool mx_casings( map &m, const tripoint_abs_sm &abs_sub );
bool mx_looters( map &m, const tripoint_abs_sm &abs_sub );
bool mx_corpses( map &m, const tripoint_abs_sm &abs_sub );
bool mx_fungal_zone( map &m, const tripoint_abs_sm &abs_sub );
bool mx_sandy_beach( map &m, const tripoint_abs_sm &abs_sub );
} // namespace MapExtras

#endif // CATA_SRC_DOMAINS_MAP_MAP_EXTRAS_INTERNAL_H
