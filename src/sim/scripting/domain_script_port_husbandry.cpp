#include "sim/scripting/domain_script_port_ext.h"

namespace ccb::sim::scripting
{

MonsterRefillUddersPlan IDomainScriptPortExt::dispatch_monster_refill_udders(
    const Creature &, const std::string_view, const int,
    const int default_amount, const int cooldown_turns )
{
    return MonsterRefillUddersPlan{ true, default_amount, cooldown_turns, false };
}

MonsterShearPlan IDomainScriptPortExt::dispatch_monster_shear(
    const Character &, const Creature &,
    const std::vector<MonsterDropEntry> &default_drops,
    const int default_cooldown_turns )
{
    return MonsterShearPlan{ true, false, default_drops, default_cooldown_turns };
}

ButcheryHarvestPlan IDomainScriptPortExt::dispatch_butchery_harvest(
    const Character &, const item &, const std::string_view,
    const std::string_view,
    const std::vector<MonsterDropEntry> &default_products )
{
    return ButcheryHarvestPlan{ true, false, default_products };
}

MonsterBeforeReproducePlan IDomainScriptPortExt::dispatch_monster_before_reproduce(
    const Creature &, const std::int64_t, const std::string_view,
    const bool, const bool native_will_spawn, const int default_count,
    const int default_next_interval_turns )
{
    return MonsterBeforeReproducePlan{
        native_will_spawn, default_count, default_next_interval_turns
    };
}

void IDomainScriptPortExt::dispatch_monster_reproduce(
    const Creature &, const std::vector<const Creature *> &,
    const std::vector<const item *> &, const DomainPoint3,
    const std::int64_t )
{
}

void IDomainScriptPortExt::dispatch_egg_hatch(
    const item &, const std::vector<const Creature *> &,
    const DomainPoint3 )
{
}

} // namespace ccb::sim::scripting
