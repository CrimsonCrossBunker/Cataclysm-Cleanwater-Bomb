#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_DEPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_DEPS_H

#include <array>
#include <bitset>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "domains/map/map_viewpoint.h"
#include "domains/items/active_item_cache.h"
#include "domains/creatures/ai_reachability_fwd.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/cata_type_traits.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/colony.h"
#include "domains/map/coords_fwd.h"
#include "domains/map/map_types.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_stack.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/lru_cache.h"
#include "domains/map/map_altitude_window.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/options.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/map/submap_grid_view.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"

struct scent_block;
struct graded_surface;
struct terrain_growth_state;

namespace cata::lua_platform
{
class script_mapgen_context;
} // namespace cata::lua_platform
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
struct map_draw_ui;
class Character;
class Creature;
class basecamp;
class character_id;
class computer;
class creature_tracker;
class event_bus;
class field;
class field_entry;
class item_location;
class map;
class mapgendata;
class map_simulation_regions;
class mapbuffer;
class monster;
class overmapbuffer;
class relic_procgen_data;
class scent_map;
class submap;
class vehicle;
class weather_manager;
class zone_data;
class zone_manager;
struct fragment_cloud;
struct partial_con;
struct spawn_data;
struct trap;
template<typename Tripoint>
class tripoint_range;

enum class special_item_type : int;
class npc_template;
class tileray;
class vpart_reference;
struct MonsterGroupResult;
struct mongroup;
struct projectile;
struct veh_collision;

class weather_generator;

enum class ter_furn_flag : int;
struct pathfinding_cache;
struct pathfinding_settings;
struct pathfinding_target;
template<typename T>
struct weighted_int_list;
struct field_proc_data;

class PathfindingFlags;

class map_stack : public item_stack
{
    private:
        tripoint_bub_ms location;
        map *myorigin;
    public:
        map_stack( cata::colony<item> *newstack, tripoint_bub_ms newloc, map *neworigin ) :
            item_stack( newstack ), location( newloc ), myorigin( neworigin ) {}
        void insert( map &, const item &newitem ) override;
        void insert( const item &newitem );
        iterator erase( const_iterator it ) override;
        int count_limit() const override {
            return max_item_in_square;
        }
        units::volume max_volume() const override;
};

#endif // CATA_SRC_DOMAINS_MAP_MAP_DEPS_H
