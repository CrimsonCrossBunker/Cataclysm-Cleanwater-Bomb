#pragma once
#ifndef CATA_SRC_SIM_WORLD_SIM_CONFIG_H
#define CATA_SRC_SIM_WORLD_SIM_CONFIG_H

namespace ccb::sim
{

/** Pure value snapshot of simulation-relevant rule knobs. */
struct SimConfig {
    double item_spawnrate = 1.0;
    double monster_speed_mult = 1.0;
    double monster_resilience_mult = 1.0;
    bool eternal_season = false;
    int season_length_days = 91;
    bool wandering_monsters = false;
    bool no_npc_food = false;
    bool classic_zombies = false;
    bool debug_mode = false;

    static SimConfig defaults() noexcept;
    bool operator==( const SimConfig &other ) const noexcept;
    bool operator!=( const SimConfig &other ) const noexcept;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_SIM_CONFIG_H
