#pragma once
#ifndef CATA_SRC_NPC_H
#define CATA_SRC_NPC_H

#include <array>
#include <cstdint>
#include <iosfwd>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/items/auto_pickup.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/systems/enum_conversions.h" // IWYU pragma: keep
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/systems/lru_cache.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npc_attack.h"
#include "domains/npc/npc_autonomy.h"
#include "domains/npc/npc_opinion.h"
#include "domains/character/pimpl.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/dialogue/dialogue_tags.h"

class Creature;
class JsonObject;
class JsonOut;
class JsonValue;
class cata_path;
class const_talker;
class faction;
class map;
class mission;
class monster;
class talker;
class vehicle;
template<typename E>
struct enum_traits;

namespace npc_factions
{
enum class relationship : int;
}  // namespace npc_factions
struct Target_attributes;
struct const_dialogue;
struct faction_price_rule;

#include "domains/npc/npc_hdr_types.h" // IWYU pragma: export

const std::unordered_map<std::string, combat_engagement> combat_engagement_strs = { {
        { "ENGAGE_NONE", combat_engagement::NONE },
        { "ENGAGE_CLOSE", combat_engagement::CLOSE },
        { "ENGAGE_WEAK", combat_engagement::WEAK },
        { "ENGAGE_HIT", combat_engagement::HIT },
        { "ENGAGE_ALL", combat_engagement::ALL },
        { "ENGAGE_FREE_FIRE", combat_engagement::FREE_FIRE },
        { "ENGAGE_NO_MOVE", combat_engagement::NO_MOVE }
    }
};

const std::unordered_map<std::string, aim_rule> aim_rule_strs = { {
        { "AIM_WHEN_CONVENIENT", aim_rule::WHEN_CONVENIENT },
        { "AIM_SPRAY", aim_rule::SPRAY },
        { "AIM_PRECISE", aim_rule::PRECISE },
        { "AIM_STRICTLY_PRECISE", aim_rule::STRICTLY_PRECISE }
    }
};

const std::unordered_map<std::string, cbm_recharge_rule> cbm_recharge_strs = { {
        { "CBM_RECHARGE_AUTO", cbm_recharge_rule::CBM_RECHARGE_AUTO },
        { "CBM_RECHARGE_ALL", cbm_recharge_rule::CBM_RECHARGE_ALL },
        { "CBM_RECHARGE_MOST", cbm_recharge_rule::CBM_RECHARGE_MOST },
        { "CBM_RECHARGE_SOME", cbm_recharge_rule::CBM_RECHARGE_SOME },
        { "CBM_RECHARGE_LITTLE", cbm_recharge_rule::CBM_RECHARGE_LITTLE },
        { "CBM_RECHARGE_NONE", cbm_recharge_rule::CBM_RECHARGE_NONE }
    }
};

const std::unordered_map<std::string, cbm_reserve_rule> cbm_reserve_strs = { {
        { "CBM_RESERVE_AUTO", cbm_reserve_rule::CBM_RESERVE_AUTO },
        { "CBM_RESERVE_ALL", cbm_reserve_rule::CBM_RESERVE_ALL },
        { "CBM_RESERVE_MOST", cbm_reserve_rule::CBM_RESERVE_MOST },
        { "CBM_RESERVE_SOME", cbm_reserve_rule::CBM_RESERVE_SOME },
        { "CBM_RESERVE_LITTLE", cbm_reserve_rule::CBM_RESERVE_LITTLE },
        { "CBM_RESERVE_NONE", cbm_reserve_rule::CBM_RESERVE_NONE }
    }
};

const std::unordered_map<std::string, ally_rule_data> ally_rule_strs = { {
        {
            "use_guns", {
                ally_rule::use_guns,
                "<ally_rule_use_guns_true_text>",
                "<ally_rule_use_guns_false_text>"
            }
        },
        {
            "use_grenades", {
                ally_rule::use_grenades,
                "<ally_rule_use_grenades_true_text>",
                "<ally_rule_use_grenades_false_text>"
            }
        },
        {
            "use_silent", {
                ally_rule::use_silent,
                "<ally_rule_use_silent_true_text>",
                "<ally_rule_use_silent_false_text>"
            }
        },
        {
            "avoid_friendly_fire", {
                ally_rule::avoid_friendly_fire,
                "<ally_rule_avoid_friendly_fire_true_text>",
                "<ally_rule_avoid_friendly_fire_false_text>"
            }
        },
        {
            "allow_pick_up", {
                ally_rule::allow_pick_up,
                "<ally_rule_allow_pick_up_true_text>",
                "<ally_rule_allow_pick_up_false_text>"
            }
        },
        {
            "allow_bash", {
                ally_rule::allow_bash,
                "<ally_rule_allow_bash_true_text>",
                "<ally_rule_allow_bash_false_text>"
            }
        },
        {
            "allow_sleep", {
                ally_rule::allow_sleep,
                "<ally_rule_allow_sleep_true_text>",
                "<ally_rule_allow_sleep_false_text>"
            }
        },
        {
            "allow_complain", {
                ally_rule::allow_complain,
                "<ally_rule_allow_complain_true_text>",
                "<ally_rule_allow_complain_false_text>"
            }
        },
        {
            "allow_pulp", {
                ally_rule::allow_pulp,
                "<ally_rule_allow_pulp_true_text>",
                "<ally_rule_allow_pulp_false_text>"
            }
        },
        {
            "close_doors", {
                ally_rule::close_doors,
                "<ally_rule_close_doors_true_text>",
                "<ally_rule_close_doors_false_text>"
            }
        },
        {
            "lock_doors", {
                ally_rule::lock_doors,
                "<ally_rule_lock_doors_true_text>",
                "<ally_rule_lock_doors_false_text>"
            }
        },
        {
            "follow_close", {
                ally_rule::follow_close,
                "<ally_rule_follow_close_true_text>",
                "<ally_rule_follow_close_false_text>"
            }
        },
        {
            "avoid_doors", {
                ally_rule::avoid_doors,
                "<ally_rule_avoid_doors_true_text>",
                "<ally_rule_avoid_doors_false_text>"
            }
        },
        {
            "share_supplies", {
                ally_rule::share_supplies,
                "<ally_rule_share_supplies_true_text>",
                "<ally_rule_share_supplies_false_text>"
            }
        },
        {
            "avoid_locks", {
                ally_rule::avoid_locks,
                "<ally_rule_avoid_locks_true_text>",
                "<ally_rule_avoid_locks_false_text>"
            }
        },
        {
            "hold_the_line", {
                ally_rule::hold_the_line,
                "<ally_rule_hold_the_line_true_text>",
                "<ally_rule_hold_the_line_false_text>"
            }
        },
        {
            "ignore_noise", {
                ally_rule::ignore_noise,
                "<ally_rule_ignore_noise_true_text>",
                "<ally_rule_ignore_noise_false_text>"
            }
        },
        {
            "forbid_engage", {
                ally_rule::forbid_engage,
                "<ally_rule_forbid_engage_true_text>",
                "<ally_rule_forbid_engage_false_text>"
            }
        },
        {
            "follow_distance_2", {
                ally_rule::follow_distance_2,
                "<ally_rule_follow_distance_2_true_text>",
                "<ally_rule_follow_distance_2_false_text>"
            }
        }
    }
};

#include "domains/npc/npc_hdr_cache.h" // IWYU pragma: export
#include "domains/npc/npc_hdr_class.h" // IWYU pragma: export
#include "domains/npc/npc_hdr_inl.h" // IWYU pragma: export
#include "domains/npc/npc_hdr_templates.h" // IWYU pragma: export

#endif // CATA_SRC_NPC_H
