#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H

#include "cube_direction.h"
#include "omdata.h"
#include "overmap.h"
#include "north_america.h"
#include "north_america_ecology.h"
#include "north_america_transport.h"

#include <basecamp.h>
#include <cata_variant.h>
#include <city.h>
#include <color.h>
#include <common_types.h>
#include <enums.h>
#include <flexbuffer_json.h>
#include <horde_map.h>
#include <map_scale_constants.h>
#include <mapgendata.h>
#include <mdarray.h>
#include <memory_fast.h>
#include <point.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <vector>

#include "auto_note.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "character_id.h"
#include "coordinates.h"
#include "cuboid_rectangle.h"
#include "debug.h"
#include "dialogue.h"
#include "filesystem.h"
#include "flood_fill.h"
#include "horde_entity.h"
#include "line.h"
#include "thread_pool.h"
#include "map.h"
#include "map_extras.h"
#include "map_iterator.h"
#include "mapbuffer.h"
#include "mapgen_post_process.h"
#include "math_defines.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "overmap_connection.h"
#include "overmap_map_data_cache.h"
#include "overmap_noise.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "regional_settings.h"
#include "rng.h"
#include "rotatable_symbols.h"
#include "sets_intersect.h"
#include "simple_pathfinding.h"
#include "string_formatter.h"
#include "talker.h"
#include "text_snippets.h"
#include "translations.h"
#include "worldfactory.h"
#include "zzip.h"

namespace ccb::internal::overmap_split
{
} // namespace ccb::internal::overmap_split

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H
