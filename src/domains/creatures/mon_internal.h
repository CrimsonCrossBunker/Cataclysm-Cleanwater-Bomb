#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_MON_INTERNAL_H
#define CATA_SRC_DOMAINS_CREATURES_MON_INTERNAL_H

#include "domains/creatures/monster.h" // IWYU pragma: export
#include "domains/creatures/monattack.h" // IWYU pragma: export

#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <climits> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/systems/compatibility.h" // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <cstdlib> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include "domains/creatures/monster_goal_policy.h" // IWYU pragma: export
#include "domains/creatures/monster_uid.h" // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <sstream> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <tuple> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/items/active_item_cache.h" // IWYU pragma: export
#include "domains/worldgen/ascii_art.h" // IWYU pragma: export
#include "domains/combat/ballistics.h" // IWYU pragma: export
#include "domains/character/bionics.h" // IWYU pragma: export
#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/systems/cached_options.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_assert.h" // IWYU pragma: export
#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/systems/catacharset.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/character/character_martial_arts.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/dialogue/dialogue_helpers.h" // IWYU pragma: export
#include "domains/combat/dispersion.h" // IWYU pragma: export
#include "domains/character/effect.h" // IWYU pragma: export
#include "domains/character/effect_source.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/event.h" // IWYU pragma: export
#include "domains/systems/event_bus.h" // IWYU pragma: export
#include "domains/combat/explosion.h" // IWYU pragma: export
#include "domains/npc/faction.h" // IWYU pragma: export
#include "domains/map/field_type.h" // IWYU pragma: export
#include "domains/items/flag.h" // IWYU pragma: export
#include "domains/systems/flat_set.h" // IWYU pragma: export
#include "domains/creatures/fungal_effects.h" // IWYU pragma: export
#include "domains/systems/game_constants.h" // IWYU pragma: export
#include "domains/items/harvest.h" // IWYU pragma: export
#include "domains/iexamine/iexamine.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_contents.h" // IWYU pragma: export
#include "domains/items/item_factory.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_pocket.h" // IWYU pragma: export
#include "domains/items/item_transformation.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/iuse/iuse.h" // IWYU pragma: export
#include "domains/iuse/iuse_actor.h" // IWYU pragma: export
#include "domains/map/line.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "domains/systems/magic_enchantment.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/map/mapdata.h" // IWYU pragma: export
#include "domains/character/martialarts.h" // IWYU pragma: export
#include "domains/items/material.h" // IWYU pragma: export
#include "domains/creatures/mattack_common.h" // IWYU pragma: export
#include "domains/combat/melee.h" // IWYU pragma: export
#include "domains/systems/memorial_logger.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/missions/mission.h" // IWYU pragma: export
#include "domains/systems/mod_manager.h" // IWYU pragma: export
#include "domains/creatures/mondeath.h" // IWYU pragma: export
#include "domains/creatures/mondefense.h" // IWYU pragma: export
#include "domains/creatures/monfaction.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/character/mutation.h" // IWYU pragma: export
#include "domains/worldgen/north_america.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/map/pathfinding.h" // IWYU pragma: export
#include "domains/creatures/pet_slot.h" // IWYU pragma: export
#include "domains/character/pimpl.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/combat/projectile.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/crafting/shearing.h" // IWYU pragma: export
#include "domains/systems/sounds.h" // IWYU pragma: export
#include "domains/dialogue/speech.h" // IWYU pragma: export
#include "domains/systems/speed_description.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/systems/text_snippets.h" // IWYU pragma: export
#include "domains/systems/timed_event.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/map/trap.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include "domains/game/viewer.h" // IWYU pragma: export
#include "domains/combat/weakpoint.h" // IWYU pragma: export
#include "domains/worldgen/weather.h" // IWYU pragma: export
#include "domains/systems/weighted_list.h" // IWYU pragma: export

namespace ccb::internal::mon_split
{
bool within_target_range( const monster *z, const Creature *target, int range );
bodypart_id body_part_hit_by_plant( const ccb::sim::WorldRuntime *world = nullptr );
void react_to_friend_event( const monster &subject, map &here, const Creature *instigator,
                            mon_trigger trigger, const char *message );
} // namespace ccb::internal::mon_split

#endif // CATA_SRC_DOMAINS_CREATURES_MON_INTERNAL_H
