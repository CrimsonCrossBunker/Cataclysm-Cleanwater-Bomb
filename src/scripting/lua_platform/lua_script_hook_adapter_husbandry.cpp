#include "scripting/lua_platform/lua_script_hook_adapter.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/rt_hooks/impl.h"
#endif

namespace cata::lua_platform
{

ccb::sim::scripting::MonsterRefillUddersPlan
LuaDomainScriptPortAdapter::dispatch_monster_refill_udders(
    const Creature &monster, const std::string_view item_id,
    const int current_amount, const int default_amount, const int cooldown_turns )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::dispatch_monster_refill_udders(
               monster, item_id, current_amount, default_amount, cooldown_turns );
#else
    return ccb::sim::scripting::IDomainScriptPortExt::dispatch_monster_refill_udders(
               monster, item_id, current_amount, default_amount, cooldown_turns );
#endif
}

ccb::sim::scripting::MonsterShearPlan
LuaDomainScriptPortAdapter::dispatch_monster_shear(
    const Character &actor, const Creature &monster,
    const std::vector<ccb::sim::scripting::MonsterDropEntry> &default_drops,
    const int default_cooldown_turns )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::dispatch_monster_shear(
               actor, monster, default_drops, default_cooldown_turns );
#else
    return ccb::sim::scripting::IDomainScriptPortExt::dispatch_monster_shear(
               actor, monster, default_drops, default_cooldown_turns );
#endif
}

ccb::sim::scripting::ButcheryHarvestPlan
LuaDomainScriptPortAdapter::dispatch_butchery_harvest(
    const Character &actor, const item &corpse,
    const std::string_view monster_type_id, const std::string_view action,
    const std::vector<ccb::sim::scripting::MonsterDropEntry> &default_products )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::dispatch_butchery_harvest(
               actor, corpse, monster_type_id, action, default_products );
#else
    return ccb::sim::scripting::IDomainScriptPortExt::dispatch_butchery_harvest(
               actor, corpse, monster_type_id, action, default_products );
#endif
}

ccb::sim::scripting::MonsterBeforeReproducePlan
LuaDomainScriptPortAdapter::dispatch_monster_before_reproduce(
    const Creature &monster, const std::int64_t due_turn,
    const std::string_view season, const bool season_match,
    const bool native_will_spawn, const int default_count,
    const int default_next_interval_turns )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return cata::lua_platform::dispatch_monster_before_reproduce(
               monster, due_turn, season, season_match,
               native_will_spawn, default_count, default_next_interval_turns );
#else
    return ccb::sim::scripting::IDomainScriptPortExt::dispatch_monster_before_reproduce(
               monster, due_turn, season, season_match,
               native_will_spawn, default_count, default_next_interval_turns );
#endif
}

void LuaDomainScriptPortAdapter::dispatch_monster_reproduce(
    const Creature &parent,
    const std::vector<const Creature *> &offspring,
    const std::vector<const item *> &eggs,
    const ccb::sim::scripting::DomainPoint3 position, const std::int64_t due_turn )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::dispatch_monster_reproduce(
        parent, offspring, eggs, position, due_turn );
#else
    ccb::sim::scripting::IDomainScriptPortExt::dispatch_monster_reproduce(
        parent, offspring, eggs, position, due_turn );
#endif
}

void LuaDomainScriptPortAdapter::dispatch_egg_hatch(
    const item &egg,
    const std::vector<const Creature *> &offspring,
    const ccb::sim::scripting::DomainPoint3 position )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::dispatch_egg_hatch( egg, offspring, position );
#else
    ccb::sim::scripting::IDomainScriptPortExt::dispatch_egg_hatch(
        egg, offspring, position );
#endif
}

} // namespace cata::lua_platform
