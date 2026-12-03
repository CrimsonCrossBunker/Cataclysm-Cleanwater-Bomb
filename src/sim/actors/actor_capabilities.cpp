#include "sim/actors/actor_capabilities.h"

#include <tuple>

namespace ccb::sim
{

ActorCapabilities ActorCapabilities::for_humanoid_character() noexcept
{
    ActorCapabilities caps;
    caps.archetype = ActorArchetype::character;
    caps.opens_doors = true;
    caps.climbs_stairs = true;
    caps.climbs_fences = true;
    caps.swims = true;
    caps.flies = false;
    caps.uses_items = true;
    caps.wears_equipment = true;
    caps.drives_vehicles = true;
    caps.interacts_furniture = true;
    caps.speaks_dialogue = true;
    caps.triggers_traps = true;
    caps.can_dodge = true;
    caps.can_bash = true;
    caps.leaves_scent = true;
    return caps;
}

ActorCapabilities ActorCapabilities::for_remote_player() noexcept
{
    return for_humanoid_character();
}

ActorCapabilities ActorCapabilities::for_autonomous_npc() noexcept
{
    return for_humanoid_character();
}

ActorCapabilities ActorCapabilities::for_monster( const bool opens_doors,
        const bool climbs,
        const bool swims,
        const bool bashes,
        const bool flies ) noexcept
{
    ActorCapabilities caps;
    caps.archetype = ActorArchetype::monster;
    caps.opens_doors = opens_doors;
    caps.climbs_stairs = climbs || flies;
    caps.climbs_fences = climbs || flies;
    caps.swims = swims;
    caps.flies = flies;
    caps.uses_items = false;
    caps.wears_equipment = false;
    caps.drives_vehicles = false;
    caps.interacts_furniture = opens_doors || bashes;
    caps.speaks_dialogue = false;
    caps.triggers_traps = !flies;
    caps.can_dodge = true;
    caps.can_bash = bashes;
    caps.leaves_scent = false;
    return caps;
}

ActorCapabilities ActorCapabilities::for_observer() noexcept
{
    ActorCapabilities caps;
    caps.archetype = ActorArchetype::observer;
    caps.triggers_traps = false;
    return caps;
}

bool ActorCapabilities::operator==( const ActorCapabilities &other ) const noexcept
{
    return std::tie( archetype, opens_doors, climbs_stairs, climbs_fences, swims, flies,
                     uses_items, wears_equipment, drives_vehicles, interacts_furniture,
                     speaks_dialogue, triggers_traps, can_dodge, can_bash,
                     leaves_scent ) ==
           std::tie( other.archetype, other.opens_doors, other.climbs_stairs,
                     other.climbs_fences, other.swims, other.flies, other.uses_items,
                     other.wears_equipment, other.drives_vehicles, other.interacts_furniture,
                     other.speaks_dialogue, other.triggers_traps, other.can_dodge,
                     other.can_bash, other.leaves_scent );
}

bool ActorCapabilities::operator!=( const ActorCapabilities &other ) const noexcept
{
    return !( *this == other );
}

} // namespace ccb::sim
