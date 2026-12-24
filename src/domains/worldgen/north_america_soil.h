#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_SOIL_H
#define CATA_SRC_NORTH_AMERICA_SOIL_H

#include <array>

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class map;
class mapgendata;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america
{

ter_str_id mapped_soil_at( point_abs_ms position );
int permafrost_coverage_at( point_abs_ms position );
struct ground_profile {
    int bedrock_depth_m = -1;
    char deposit = '.';
    char wetland = '.';
};

ground_profile mapped_ground_at( point_abs_ms position );
struct ground_sample {
    ground_profile ground;
    double weight = 0;
};

std::array<ground_sample, 4> mapped_ground_samples_at( point_abs_ms position );
// Detail cells use lowercase letters for crop classes, P for pasture/fallow, H
// for headlands, G for grassland, N for other land cover and '.' for no observation.
char detailed_cropland_class_at( point_abs_omt position );
inline bool is_detailed_crop_class( char cover )
{
    return cover >= 'a' && cover <= 'z';
}

// -1 means outside the agricultural atlas, zero is an observed non-crop cell.
int cropland_coverage_at( point_abs_ms position );
// Smooth visual density; the observed cell above remains the farm eligibility source.
double cropland_fraction_at( point_abs_ms position );
struct underground_soil_column {
    int bedrock_depth_m = -1;
    bool frozen = false;
    bool applicable = false;
};

void place_native_soil( mapgendata &dat );
underground_soil_column prepare_underground_soil_column( const ccb::sim::WorldRuntime *wr,
        point_abs_omt omt_xy );
void place_native_underground_soil_uniform( map &m, point_abs_omt omt_xy, int gridz );
void place_native_underground_soil_uniform( map &m, int gridz,
        const underground_soil_column &col );
ter_str_id resolve_native_underground_soil_uniform( const ccb::sim::WorldRuntime *wr,
        point_abs_omt omt_xy, int gridz, const ter_str_id &original );
void prewarm_soil_atlases();
void prewarm_soil_atlases_async();

// Use these for legacy exact terrain checks and transitions between the two
// states of a dirt tile. Classic dirt and dirt mounds remain valid inputs.
ter_id canonical_soil( ter_id terrain );
ter_id preserve_soil( ter_id terrain, ter_id replacement );
ter_id tilled_soil( ter_id surface );
ter_id planted_soil( ter_id mound );

struct crop_soil_properties {
    double water_capacity = 1.0;
    double infiltration = 1.0;
    double drainage = 0.0;
    double root_growth = 1.0;
};

crop_soil_properties crop_soil_at( ter_id terrain );

} // namespace north_america

#endif // CATA_SRC_NORTH_AMERICA_SOIL_H
