#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_HUSBANDRY_TYPES_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_HUSBANDRY_TYPES_H

#include <string>
#include <vector>

namespace ccb::sim::scripting
{

/** Pure L1 item drop entry shared by shearing and butchery hooks. */
struct MonsterDropEntry {
    std::string item_id;
    int amount = 0;
    bool drop_at_actor = false;
};

/** Pure L1 plan returned from `on_monster_refill_udders`. */
struct MonsterRefillUddersPlan {
    bool allowed = true;
    int amount = 0;
    int cooldown_turns = 0;
    bool cooldown_overridden = false;
};

/** Pure L1 plan returned from `on_monster_shear`. */
struct MonsterShearPlan {
    bool allowed = true;
    bool drops_replaced = false;
    std::vector<MonsterDropEntry> drops;
    int cooldown_turns = 0;
};

/** Pure L1 plan returned from `on_butchery_harvest`. */
struct ButcheryHarvestPlan {
    bool allowed = true;
    bool products_replaced = false;
    std::vector<MonsterDropEntry> products;
};

/** Pure L1 plan returned from `on_monster_before_reproduce`. */
struct MonsterBeforeReproducePlan {
    bool will_spawn = false;
    int count = 0;
    int next_interval_turns = 1;
};

} // namespace ccb::sim::scripting

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_HUSBANDRY_TYPES_H
