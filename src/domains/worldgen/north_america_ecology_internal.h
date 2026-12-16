#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ECOLOGY_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ECOLOGY_INTERNAL_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class JsonObject;
class mapgendata;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace regional_climate
{
struct coordinates;
} // namespace regional_climate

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
bool contains_location( const std::array<double, 4> &bounds,
                        regional_climate::coordinates location );
std::array<double, 4> habitat_bounds( const JsonObject &jo );
bool is_habitat_terrain( const oter_id &terrain );
std::optional<oter_id> cropland_terrain_at( const ccb::sim::WorldRuntime *world,
                                            point_abs_omt pos, const oter_id &original );
bool draw_habitat_margin_for_tile( mapgendata &dat, habitat_surface surface );
void draw_profile_habitat_cover( mapgendata &dat, const ecology_profile &profile,
                                 habitat_surface surface );
} // namespace detail
} // namespace north_america

#endif // CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ECOLOGY_INTERNAL_H
