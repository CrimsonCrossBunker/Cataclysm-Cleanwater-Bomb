#pragma once
#ifndef CATA_SRC_SIM_ACTORS_ACTOR_CAPABILITIES_H
#define CATA_SRC_SIM_ACTORS_ACTOR_CAPABILITIES_H

#include <cstdint>

namespace ccb::sim
{

enum class ActorArchetype : std::uint8_t {
    character = 0,
    monster,
    vehicle_turret,
    observer
};

/**
 * Capability flags describing what simulation subsystems an actor may access
 * without branching on avatar / NPC / monster concrete types.
 */
struct ActorCapabilities {
    ActorArchetype archetype = ActorArchetype::character;
    bool opens_doors = false;
    bool climbs_stairs = false;
    bool climbs_fences = false;
    bool swims = false;
    bool flies = false;
    bool uses_items = false;
    bool wears_equipment = false;
    bool drives_vehicles = false;
    bool interacts_furniture = false;
    bool speaks_dialogue = false;
    bool triggers_traps = true;
    bool can_dodge = false;
    bool can_bash = false;
    bool controllable_by_player = false;
    bool leaves_scent = false;
    bool requires_prompts = false;

    static ActorCapabilities for_humanoid_character() noexcept;
    static ActorCapabilities for_remote_player() noexcept;
    static ActorCapabilities for_autonomous_npc() noexcept;
    static ActorCapabilities for_monster( bool opens_doors, bool climbs,
                                          bool swims, bool bashes, bool flies ) noexcept;
    static ActorCapabilities for_observer() noexcept;

    constexpr bool is_character_archetype() const noexcept {
        return archetype == ActorArchetype::character;
    }
    constexpr bool is_monster_archetype() const noexcept {
        return archetype == ActorArchetype::monster;
    }
    constexpr bool is_ai_controlled() const noexcept {
        return !controllable_by_player;
    }

    bool operator==( const ActorCapabilities &other ) const noexcept;
    bool operator!=( const ActorCapabilities &other ) const noexcept;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_ACTORS_ACTOR_CAPABILITIES_H
