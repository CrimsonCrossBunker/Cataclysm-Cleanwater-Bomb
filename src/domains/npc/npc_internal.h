#pragma once
#ifndef CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H
#define CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H

#include "npc.h"
#include "npc_lifetime.h"
#include "item_disposition.h"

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

#include "active_item_cache.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "basecamp.h"
#include "behavior.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_algo.h"
#include "cata_assert.h"
#include "catacharset.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "character_oracle.h"
#include "clzones.h"
#include "color.h"
#include "compatibility.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_chatbin.h"
#include "dispersion.h"
#include "effect.h"
#include "enum_conversions.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field.h"
#include "field_type.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gates.h"
#include "gun_mode.h"
#include "harvest.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_group.h"
#include "item_location.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "lru_cache.h"
#include "magic.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "message_routing.h"
#include "messages.h"
#include "mission.h"
#include "mission_companion.h"
#include "monster.h"
#include "mp_player_feedback.h"
#include "mtype.h"
#include "mutation.h"
#include "npc_attack.h"
#include "npc_autonomy.h"
#include "npc_class.h"
#include "npc_decision_category.h"
#include "npc_opinion.h"
#include "npctalk.h"
#include "npctrade.h"
#include "npctrade_utils.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_location.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "regional_settings.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "shop_cons_rate.h"
#include "simple_pathfinding.h"
#include "skill.h"
#include "sleep.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "talker.h"
#include "talker_npc.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"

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
