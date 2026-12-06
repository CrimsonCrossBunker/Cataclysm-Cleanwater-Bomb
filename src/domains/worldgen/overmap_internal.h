#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H

#include "domains/map/cube_direction.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_transport.h"

#include "domains/camp/basecamp.h"
#include "domains/systems/cata_variant.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/common_types.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/creatures/horde_map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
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

#include "domains/systems/auto_note.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/filesystem.h"
#include "domains/map/flood_fill.h"
#include "domains/creatures/horde_entity.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapbuffer.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/rotatable_symbols.h"
#include "domains/systems/sets_intersect.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"

namespace ccb::internal::overmap_split
{
} // namespace ccb::internal::overmap_split

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H
