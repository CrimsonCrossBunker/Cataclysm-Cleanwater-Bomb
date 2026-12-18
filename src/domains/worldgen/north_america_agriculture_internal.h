#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_AGRICULTURE_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_AGRICULTURE_INTERNAL_H

#include <array>
#include <string>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

namespace north_america
{
namespace detail
{

struct farm_style {
    std::vector<std::string> jurisdictions;
    std::array<double, 4> bounds = { -180, -90, 180, 90 };
    point parcel = point( 6, 10 );
    double angle = 0;
    double margin = 5;
    std::string shape;
    double pivot_fraction = 0;
    bool contour = false;
    std::vector<std::string> windward;
    int belt_rows = 1;
    int belt_spacing = 12;
    int strip_width = 0;
};

struct farm_plot {
    point key;
    double x = 0;
    double y = 0;
    int width = 1;
    int height = 1;
    double center_omt_x = 0;
    double center_omt_y = 0;
    double macro_x = 0;
    double macro_y = 0;
    int macro_w = 1;
    int macro_h = 1;
    point macro_key;
    bool pivot = false;
    bool pivot_outer = false;
    bool horizontal_rows = false;
};

double hash2d_unit( int ix, int iy, unsigned long long seed );
const farm_style &farm_style_at( point_abs_omt pos );
farm_plot farm_plot_at( const farm_style &style, point_abs_ms pos );
const oter_str_id &row_crop_terrain( const farm_plot &plot );
double windbreak_probability( point_abs_omt pos );

} // namespace detail
} // namespace north_america

#endif // CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_AGRICULTURE_INTERNAL_H
