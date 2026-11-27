#pragma once
#ifndef CATA_SRC_SIM_WORLD_CONTENT_DATABASE_H
#define CATA_SRC_SIM_WORLD_CONTENT_DATABASE_H

#include <cstdint>

#include "core/world_services_fwd.h"

namespace ccb::sim
{

/**
 * Shared read-only view of static game definitions once content loading finishes.
 * Kept strictly separated from mutable per-world runtime state in WorldRuntime.
 */
struct ContentDatabase {
    const Item_factory *items = nullptr;
    const recipe_dictionary *recipes = nullptr;
    const MonsterGenerator *monsters = nullptr;
    bool frozen = false;
    std::uint64_t content_generation = 0;

    void freeze( std::uint64_t generation ) noexcept;
    bool is_ready() const noexcept;
    static const ContentDatabase &empty() noexcept;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_CONTENT_DATABASE_H
