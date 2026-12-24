#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ELEVATION_H
#define CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ELEVATION_H

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

class map;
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
inline constexpr double floor_height_m = 4.0;
inline constexpr double altitude_limit_m = 16384.0;

// Geographic queries use the same coordinates as the existing North America atlas.
std::optional<double> dem_elevation( regional_climate::coordinates location );
std::optional<double> dem_elevation( point_abs_ms position );
// Land queries suppress ocean bathymetry bleed and small coastal/canyon negative DEM artefacts
// while leaving contiguous inland below-sea-level basins untouched.
std::optional<double> land_elevation( const ccb::sim::WorldRuntime *world,
                                      regional_climate::coordinates location );
std::optional<double> land_elevation( const ccb::sim::WorldRuntime *world,
                                      point_abs_ms position );
// STEP3-LEGACY-WRAPPER (LF-ONLY) / unworlded climate normal queries
std::optional<double> land_elevation( regional_climate::coordinates location );
std::optional<double> land_elevation( point_abs_ms position );
struct water_level {
    double metres;
    bool flat;
    std::optional<double> bed_metres = std::nullopt;
};
std::optional<water_level> water_surface_elevation( const ccb::sim::WorldRuntime *world,
        point_abs_ms position );
std::optional<water_level> generated_water_surface( const ccb::sim::WorldRuntime *world,
        point_abs_ms position );
std::optional<int> water_bed_layer( const ccb::sim::WorldRuntime *world,
                                    point_abs_omt position );
std::optional<oter_id> underwater_terrain( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_omt &position );
void grade_water_column( mapgendata &dat );
bool elevation_active( const ccb::sim::WorldRuntime *world );
double surface_elevation( const ccb::sim::WorldRuntime *world, point_abs_ms position );
double shore_bank_elevation( const ccb::sim::WorldRuntime *world, point_abs_ms position,
                             double natural_height );
double road_edge_grade( const ccb::sim::WorldRuntime *world,
                        point_abs_omt from, point_abs_omt to );
void fill_surface_corners( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                           int width, int height, std::vector<double> &out,
                           const std::vector<std::uint8_t> *needed_mask = nullptr );
double surface_elevation_from_corners( const double *corners, int stride, point local_tile );
double cardinal_edge_grade_from_corners( const double *corners, int stride, point p, point q );
double altitude_at( const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &position );
double altitude_at( const ccb::sim::WorldRuntime *world, const tripoint_abs_omt &position );
int minimum_overmap_z( const ccb::sim::WorldRuntime *world, point_abs_omt location );
int maximum_overmap_z( const ccb::sim::WorldRuntime *world, point_abs_omt location );
std::optional<tripoint_abs_omt> overmap_at_altitude( const ccb::sim::WorldRuntime *world,
        point_abs_omt location, double metres );
double altitude_at( const map &here, const tripoint_bub_ms &position );
double occupant_altitude( const map &here, const tripoint_bub_ms &position );
bool within_altitude_limits( double metres );
bool is_dirt_road_omt( const oter_id &omt );
void grade_generated_surface( mapgendata &dat );
void extend_foundation( map &here, const tripoint_bub_ms &p, double previous_altitude );

// Grade is rise divided by horizontal distance. Positive grades are uphill.
inline constexpr double walking_grade_limit = 1.0;
inline constexpr double rope_grade_limit = 4.0;
double grade_move_multiplier( double grade );
bool sheer_slope( const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to );
double grade_between( const map &here, const tripoint_bub_ms &from,
                      const tripoint_bub_ms &to );
point surface_slope( const map &here, const tripoint_bub_ms &position );
int surface_relief_shade( point slope );
double temperature_delta_at_height( double altitude_m, double reference_m );
double pressure_ratio_at_height( double altitude_m );
double air_density_ratio_at_height( double altitude_m );
double wind_speed_factor( double altitude_m, double surface_m );

enum class terrain;

namespace detail
{
terrain water_kind_at( const ccb::sim::WorldRuntime *world, point_abs_omt position );
} // namespace detail
} // namespace north_america

#endif // CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ELEVATION_H
