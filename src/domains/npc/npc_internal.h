#pragma once
#ifndef CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H
#define CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H

#include "domains/npc/npc.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/items/item_disposition.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/items/active_item_cache.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/items/auto_pickup.h"
#include "domains/camp/basecamp.h"
#include "domains/creatures/behavior.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_algo.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/character_oracle.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/gun_mode.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/lru_cache.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/message_routing.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_attack.h"
#include "domains/npc/npc_autonomy.h"
#include "domains/npc/npc_class.h"
#include "domains/npc/npc_decision_category.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/npc/npctrade_utils.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/shop_cons_rate.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/character/skill.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"

enum class direction : unsigned int;
enum class side : int;

enum npc_action : int {
    npc_undecided = 0,
    npc_pause,
    npc_reload, npc_sleep,
    npc_pickup,
    npc_heal, npc_use_painkiller, npc_drop_items,
    npc_flee, npc_melee, npc_shoot,
    npc_look_for_player, npc_heal_player, npc_follow_player, npc_follow_embarked,
    npc_talk_to_player, npc_mug_player,
    npc_goto_to_this_pos,
    npc_goto_destination,
    npc_avoid_friendly_fire,
    npc_escape_explosion,
    npc_noop,
    npc_reach_attack,
    npc_do_attack,
    npc_aim,
    npc_investigate_sound,
    npc_return_to_guard_pos,
    npc_player_activity,
    npc_worker_downtime,
    num_npc_actions
};

namespace ccb::internal::npc_split
{

inline constexpr int NPC_THIRST_CONSUME = 40;  // "Thirsty"
inline constexpr int NPC_HUNGER_CONSUME = 80;  // 50% of what's needed to refuse training.

item random_item_from( const time_point &now, const npc_class_id &type, const std::string &what,
                       const item_group_id &fallback,
                       const ccb::sim::WorldRuntime *world = nullptr );
item random_item_from( const time_point &now, const npc_class_id &type, const std::string &what,
                       const ccb::sim::WorldRuntime *world = nullptr );
std::string npc_action_name( npc_action action );
void print_action( const char *prepend, npc_action action );
std::optional<tripoint_bub_ms> nearest_passable( const map &here, const tripoint_bub_ms &p,
        const tripoint_bub_ms &closest_to );
float rate_food( const Character &who, const item &it, int want_nutr, int want_quench );

} // namespace ccb::internal::npc_split

#endif // CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H
