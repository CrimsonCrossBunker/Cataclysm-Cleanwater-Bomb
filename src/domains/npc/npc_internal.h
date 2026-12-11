#pragma once
#ifndef CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H
#define CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H

#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/npc/npc_lifetime.h" // IWYU pragma: export
#include "domains/items/item_disposition.h" // IWYU pragma: export

#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <atomic> // IWYU pragma: export
#include <cfloat> // IWYU pragma: export
#include <climits> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <cstdlib> // IWYU pragma: export
#include <exception> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <initializer_list> // IWYU pragma: export
#include <iterator> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <numeric> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <ostream> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <tuple> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/items/active_item_cache.h" // IWYU pragma: export
#include "activities/activity_actor_definitions.h" // IWYU pragma: export
#include "activities/activity_type.h" // IWYU pragma: export
#include "domains/items/auto_pickup.h" // IWYU pragma: export
#include "domains/camp/basecamp.h" // IWYU pragma: export
#include "domains/creatures/behavior.h" // IWYU pragma: export
#include "domains/character/bionics.h" // IWYU pragma: export
#include "domains/character/body_part_set.h" // IWYU pragma: export
#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_algo.h" // IWYU pragma: export
#include "domains/systems/cata_assert.h" // IWYU pragma: export
#include "domains/systems/catacharset.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/character/character_action_guard.h" // IWYU pragma: export
#include "domains/character/character_attire.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/character/character_martial_arts.h" // IWYU pragma: export
#include "domains/character/character_oracle.h" // IWYU pragma: export
#include "domains/map/clzones.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/systems/compatibility.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/crafting/craft_reservation.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/dialogue/dialogue_chatbin.h" // IWYU pragma: export
#include "domains/combat/dispersion.h" // IWYU pragma: export
#include "domains/character/effect.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/systems/enum_traits.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/event.h" // IWYU pragma: export
#include "domains/systems/event_bus.h" // IWYU pragma: export
#include "domains/combat/explosion.h" // IWYU pragma: export
#include "domains/npc/faction.h" // IWYU pragma: export
#include "domains/map/field.h" // IWYU pragma: export
#include "domains/map/field_type.h" // IWYU pragma: export
#include "domains/map/finite_water.h" // IWYU pragma: export
#include "domains/items/flag.h" // IWYU pragma: export
#include "domains/systems/flat_set.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/systems/game_constants.h" // IWYU pragma: export
#include "domains/items/game_inventory.h" // IWYU pragma: export
#include "domains/map/gates.h" // IWYU pragma: export
#include "domains/items/gun_mode.h" // IWYU pragma: export
#include "domains/items/harvest.h" // IWYU pragma: export
#include "domains/iexamine/iexamine.h" // IWYU pragma: export
#include "domains/items/inventory.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_transformation.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/iuse/iuse.h" // IWYU pragma: export
#include "domains/iuse/iuse_actor.h" // IWYU pragma: export
#include "domains/map/line.h" // IWYU pragma: export
#include "domains/systems/lru_cache.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/map/map_selector.h" // IWYU pragma: export
#include "domains/map/mapdata.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/systems/message_routing.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/missions/mission.h" // IWYU pragma: export
#include "domains/missions/mission_companion.h" // IWYU pragma: export
#include "domains/creatures/monster.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/character/mutation.h" // IWYU pragma: export
#include "domains/npc/npc_attack.h" // IWYU pragma: export
#include "domains/npc/npc_autonomy.h" // IWYU pragma: export
#include "domains/npc/npc_class.h" // IWYU pragma: export
#include "domains/npc/npc_decision_category.h" // IWYU pragma: export
#include "domains/npc/npc_opinion.h" // IWYU pragma: export
#include "domains/npc/npctalk.h" // IWYU pragma: export
#include "domains/npc/npctrade.h" // IWYU pragma: export
#include "domains/npc/npctrade_utils.h" // IWYU pragma: export
#include "domains/worldgen/omdata.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/worldgen/overmap.h" // IWYU pragma: export
#include "domains/worldgen/overmap_location.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/map/pathfinding.h" // IWYU pragma: export
#include "domains/character/pimpl.h" // IWYU pragma: export
#include "activities/player_activity.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/combat/projectile.h" // IWYU pragma: export
#include "domains/combat/ranged.h" // IWYU pragma: export
#include "domains/worldgen/regional_settings.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
#include "domains/systems/shop_cons_rate.h" // IWYU pragma: export
#include "domains/map/simple_pathfinding.h" // IWYU pragma: export
#include "domains/character/skill.h" // IWYU pragma: export
#include "domains/character/sleep.h" // IWYU pragma: export
#include "domains/systems/sounds.h" // IWYU pragma: export
#include "domains/character/stomach.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/dialogue/talker_npc.h" // IWYU pragma: export
#include "domains/systems/text_snippets.h" // IWYU pragma: export
#include "domains/character/trait_group.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export
#include "domains/vehicles/vehicle_selector.h" // IWYU pragma: export
#include "domains/game/viewer.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export
#include "domains/vehicles/vpart_range.h" // IWYU pragma: export
#include "domains/worldgen/weather.h" // IWYU pragma: export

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
bool leaves_moving_vehicle( const map &here, const tripoint_bub_ms &from,
                            const tripoint_bub_ms &to );
float rate_food( const Character &who, const item &it, int want_nutr, int want_quench );

} // namespace ccb::internal::npc_split

#endif // CATA_SRC_DOMAINS_NPC_NPC_INTERNAL_H
