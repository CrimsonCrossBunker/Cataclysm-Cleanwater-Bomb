#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ECOLOGY_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ECOLOGY_INTERNAL_H

#include <cstdint>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class mapgendata;

namespace north_america
{
namespace detail
{
struct biome_settings {
    float forest_adjustment = 0;
    ter_str_id groundcover;
    int open_shrub_percent = 0;
};

struct plant {
    ter_str_id terrain;
    int weight = 0;
    bool shrub = false;
};

struct ecology_profile {
    std::string ecoregion;
    biome_settings biome;
    std::vector<plant> plants;
};

enum class habitat_surface { wilderness, roadside, natural_margin };

const ecology_profile *ecology_profile_at( point_abs_omt pos );
double habitat_roll( point_abs_omt pos, std::uint32_t salt = 0 );
bool draw_habitat_margin_for_tile( mapgendata &dat, habitat_surface surface );
void draw_profile_habitat_cover( mapgendata &dat, const ecology_profile &profile,
                                 habitat_surface surface );
} // namespace detail
} // namespace north_america

#endif // CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ECOLOGY_INTERNAL_H
