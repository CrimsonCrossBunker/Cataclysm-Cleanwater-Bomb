#pragma once
#ifndef CATA_SRC_SIM_WORLD_MUTATION_SCOPE_H
#define CATA_SRC_SIM_WORLD_MUTATION_SCOPE_H

#include <cstdint>
#include <utility>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim
{

enum class MutationDomain : std::uint8_t {
    none = 0,
    actor_state = 1U << 0,
    inventory = 1U << 1,
    local_tiles = 1U << 2,
    nearby_entities = 1U << 3,
    vehicle = 1U << 4,
    overmap = 1U << 5
};

struct MutationScope {
    std::uint8_t domains = 0;
    std::vector<protocol::world_coord> target_tiles;
    std::vector<protocol::entity_ref> target_entities;
    bool mutates_actor_inventory = false;
    bool mutates_world_tiles = false;

    constexpr bool touches( const MutationDomain d ) const noexcept {
        return ( domains & static_cast<std::uint8_t>( d ) ) != 0;
    }

    static MutationScope actor_only() {
        MutationScope s;
        s.domains = static_cast<std::uint8_t>( MutationDomain::actor_state );
        return s;
    }

    static MutationScope inventory_only() {
        MutationScope s;
        s.domains = static_cast<std::uint8_t>( MutationDomain::actor_state ) |
                    static_cast<std::uint8_t>( MutationDomain::inventory );
        s.mutates_actor_inventory = true;
        return s;
    }

    static MutationScope tiles_and_inventory( std::vector<protocol::world_coord> tiles = {} ) {
        MutationScope s;
        s.domains = static_cast<std::uint8_t>( MutationDomain::actor_state ) |
                    static_cast<std::uint8_t>( MutationDomain::inventory ) |
                    static_cast<std::uint8_t>( MutationDomain::local_tiles );
        s.target_tiles = std::move( tiles );
        s.mutates_actor_inventory = true;
        s.mutates_world_tiles = true;
        return s;
    }
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_MUTATION_SCOPE_H
