#pragma once
#ifndef CATA_SRC_OVERMAP_TERRAIN_SPLIT_INTERNAL_H
#define CATA_SRC_OVERMAP_TERRAIN_SPLIT_INTERNAL_H

#include "domains/worldgen/omdata.h" // IWYU pragma: export

namespace overmap_terrain_internal
{
const oter_id &ot_null_id();
oter_id insert_terrain( const oter_t &peer );
} // namespace overmap_terrain_internal

#endif // CATA_SRC_OVERMAP_TERRAIN_SPLIT_INTERNAL_H
