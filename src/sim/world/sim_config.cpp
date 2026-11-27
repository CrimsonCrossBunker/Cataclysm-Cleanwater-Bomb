#include "sim/world/sim_config.h"

#include <tuple>

namespace ccb::sim
{

SimConfig SimConfig::defaults() noexcept
{
    return SimConfig{};
}

bool SimConfig::operator==( const SimConfig &other ) const noexcept
{
    return std::tie( item_spawnrate, monster_speed_mult, monster_resilience_mult,
                     eternal_season, season_length_days, wandering_monsters,
                     no_npc_food, classic_zombies, debug_mode ) ==
           std::tie( other.item_spawnrate, other.monster_speed_mult, other.monster_resilience_mult,
                     other.eternal_season, other.season_length_days, other.wandering_monsters,
                     other.no_npc_food, other.classic_zombies, other.debug_mode );
}

bool SimConfig::operator!=( const SimConfig &other ) const noexcept
{
    return !( *this == other );
}

} // namespace ccb::sim
