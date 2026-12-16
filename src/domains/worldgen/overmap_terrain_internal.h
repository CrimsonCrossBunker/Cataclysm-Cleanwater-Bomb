#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_TERRAIN_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_TERRAIN_INTERNAL_H

#include "domains/worldgen/omdata.h" // IWYU pragma: export

namespace overmap_terrain_internal
{
oter_id ot_null_id();
oter_id insert_terrain( const oter_t &peer );
} // namespace overmap_terrain_internal

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_TERRAIN_INTERNAL_H
