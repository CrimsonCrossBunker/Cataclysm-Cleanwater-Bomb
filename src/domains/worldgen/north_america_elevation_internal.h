#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ELEVATION_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ELEVATION_INTERNAL_H

#include <array>
#include <optional>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_elevation.h"

class map;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america::grading_detail
{

inline constexpr int grid_w = 2 * SEEX;
inline constexpr int grid_h = 2 * SEEY;
inline constexpr int grid_area = grid_w * grid_h;

struct grading_context {
    map &here;
    const ccb::sim::WorldRuntime *world;
    point_abs_ms origin;
    point_abs_omt tile_pos;
    bool dirt_road_omt = false;
    bool allow_lot_terrace = false;
    bool is_commercial_or_lot = false;
    bool divided = false;
    bool airfield = false;
    int pad_height = 0;
    point median_offset{};
    std::vector<point> arms{};
    std::optional<point_abs_ms> special_center{};
    bool checked_special = false;
    std::array<bool, grid_area> covered{};
    std::array<bool, grid_area> is_terrace{};
    std::array<bool, grid_area> is_lot_leveled{};
    std::array<double, grid_area> terrace_height_m{};
    std::array<int, grid_area> comp_id{};
    std::vector<double> comp_height_m{};

    bool is_transport( point p ) const;
    double exact_tile_elevation( double lx, double ly ) const;
};

bool foundation_terrain( ter_id id );
bool entrance_terrain( ter_id id );
bool transport_terrain( ter_id id );
bool natural_surface( ter_id id );
bool is_lot_terrace_ter( ter_id id );
bool is_road_like_omt( const oter_id &omt );
int to_centimetres( double metres );
double smoothstep01( double t );
double interpolate( double a, double b, double fraction );
bool local_pt( point p );
int cell_idx( point p );
tripoint_bub_ms flat_pt( point p );

void stamp_terrace_cells( grading_context &ctx, const std::vector<point> &cells,
                          graded_surface grade, double grade_m, int cid, bool lot_leveled );
void level_enclosed_pockets( grading_context &ctx );
void blend_lot_road_aprons( grading_context &ctx );
void apply_vegetation_skirt( grading_context &ctx );

} // namespace north_america::grading_detail

#endif // CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_ELEVATION_INTERNAL_H
