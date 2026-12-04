#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_CHARGEN_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_CHARGEN_OPS_H

#include <string>
#include <vector>

#include "player_difficulty.h"

class Character;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

constexpr int CHARACTER_CREATOR_LEGACY_STAT_MAX = 14;

enum class point_pool_error : int {
    NONE,
    TOTAL,
    TRAIT,
    STAT
};

struct point_pool_status {
    int pure_stat_points;
    int pure_trait_points;
    int pure_skill_points;
    int stat_points_left;
    int trait_points_left;
    int skill_points_left;

    explicit point_pool_status( const Character &u );

    int one_pool_points_left() const;
    int spendable_points( pool_type pool ) const;
    bool has_unspent_points() const;
    point_pool_error get_error( pool_type pool ) const;
    bool is_valid( pool_type pool ) const;
};

inline bool legacy_point_pool( pool_type pool )
{
    return pool == pool_type::ONE_POOL || pool == pool_type::MULTI_POOL;
}

std::vector<pool_type> allowed_point_pools( const std::string &world_option );
int character_creation_stat_cost( int stat );
int character_creation_skill_cost( int level );
int character_creation_stat_max( pool_type pool );
int character_creation_adjust_skill( pool_type pool, int level, int change );
int character_creation_normalize_skill( pool_type pool, int level );
bool character_creation_trait_limit_allows( int selected_points, int added_points,
        int maximum );

namespace ccb::domains::character
{
bool &chargen_outfit_gender();
bool chargen_cities_enabled( const ccb::sim::WorldRuntime *world );
bool chargen_cities_enabled(); // STEP3-LEGACY-WRAPPER (LF-ONLY)
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_CHARGEN_OPS_H
