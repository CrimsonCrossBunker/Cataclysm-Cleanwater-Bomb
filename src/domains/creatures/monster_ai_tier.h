#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_MONSTER_AI_TIER_H
#define CATA_SRC_DOMAINS_CREATURES_MONSTER_AI_TIER_H

#include <cstdint>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"

class Character;
class map;
class monster;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::creatures
{

enum class MonsterAiTier : std::uint8_t {
    full = 0,
    distant_occluded = 1,
    deep_occluded = 2,
};

struct MonsterTierTurnContext {
    tripoint_bub_ms player_pos = tripoint_bub_ms::zero;
    time_point now = calendar::turn_zero;
    std::int64_t turn_index = 0;
    bool daily_tick = false;
    bool world_valid = false;
    std::vector<tripoint_bub_ms> npc_positions;
    std::vector<tripoint_bub_ms> moving_veh_positions;
};

MonsterTierTurnContext build_monster_tier_context(
    const ccb::sim::WorldRuntime &wr, const Character &player, const map &primary );

MonsterAiTier classify_monster_ai_tier(
    const MonsterTierTurnContext &ctx, const ccb::sim::WorldRuntime &wr,
    const map &here, const monster &mon );

std::uint64_t monster_ai_bucket_key( const monster &mon ) noexcept;

bool should_run_ai_this_turn(
    const MonsterTierTurnContext &ctx, const monster &mon, MonsterAiTier tier ) noexcept;

} // namespace ccb::domains::creatures

#endif // CATA_SRC_DOMAINS_CREATURES_MONSTER_AI_TIER_H
