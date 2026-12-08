#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_COORDS_COORDS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_COORDS_COORDS_INTERNAL_H

#include <array> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export

namespace cata::lua_platform::coords_detail
{
#if CATA_ENABLE_LUA_PLATFORM
struct coordinate_kind_definition {
    std::string_view name;
    coords::origin origin;
    coords::scale scale;
};

constexpr std::array<coordinate_kind_definition, 18> coordinate_kinds = {{
        { "rel_ms", coords::origin::relative, coords::scale::map_square },
        { "rel_sm", coords::origin::relative, coords::scale::submap },
        { "rel_omt", coords::origin::relative, coords::scale::overmap_terrain },
        { "rel_seg", coords::origin::relative, coords::scale::segment },
        { "rel_om", coords::origin::relative, coords::scale::overmap },
        { "abs_ms", coords::origin::abs, coords::scale::map_square },
        { "abs_sm", coords::origin::abs, coords::scale::submap },
        { "abs_omt", coords::origin::abs, coords::scale::overmap_terrain },
        { "abs_seg", coords::origin::abs, coords::scale::segment },
        { "abs_om", coords::origin::abs, coords::scale::overmap },
        { "sm_ms", coords::origin::submap, coords::scale::map_square },
        { "omt_ms", coords::origin::overmap_terrain, coords::scale::map_square },
        { "omt_sm", coords::origin::overmap_terrain, coords::scale::submap },
        { "om_ms", coords::origin::overmap, coords::scale::map_square },
        { "om_sm", coords::origin::overmap, coords::scale::submap },
        { "om_omt", coords::origin::overmap, coords::scale::overmap_terrain },
        { "bub_ms", coords::origin::reality_bubble, coords::scale::map_square },
        { "bub_sm", coords::origin::reality_bubble, coords::scale::submap }
    }
};

constexpr std::int64_t maximum_coordinate_range_points = 4096;

coords::origin parse_origin( std::string_view name );
coords::scale parse_scale( std::string_view name );
std::string_view origin_name( coords::origin origin );
std::string_view scale_name( coords::scale scale );
bool is_supported_kind( coords::origin origin, coords::scale scale );
void require_supported_kind( coords::origin origin, coords::scale scale );
int checked_axis( std::int64_t value );
int checked_axis_sum( int lhs, int rhs );
int checked_axis_difference( int lhs, int rhs );
int checked_axis_product( int value, std::int64_t factor );
std::int64_t axis_distance( int lhs, int rhs );
void require_matching_kind( coords::origin lhs_origin, coords::scale lhs_scale,
                            coords::origin rhs_origin, coords::scale rhs_scale, std::string_view operation );
coords::origin addition_result_origin( coords::origin lhs, coords::origin rhs );
coords::origin subtraction_result_origin( coords::origin lhs, coords::origin rhs );
void require_same_scale( coords::scale lhs, coords::scale rhs );
void require_relative( coords::origin origin, std::string_view operation );
int scale_size( coords::scale scale );
std::int64_t exact_projection_factor( coords::scale from, coords::scale to );
int floor_divide_axis( int value, std::int64_t divisor );
int projected_axis( int value, coords::scale from, coords::scale to );
coords::origin remainder_origin( coords::scale coarse_scale );
std::int64_t projection_down_factor( coords::scale from, coords::scale to );
void require_valid_remainder_axis( int value, std::int64_t factor );
std::size_t checked_output_limit( std::int64_t max_points );
void require_output_count( std::uint64_t count, std::size_t limit );
std::uint64_t inclusive_axis_count( int from, int to );
std::size_t checked_rectangle_count( const point &from, const point &to, std::size_t limit );
std::size_t checked_box_count( const tripoint &from, const tripoint &to, std::size_t limit );
template<typename Coordinate>
sol::table coordinate_vector_table(
    sol::this_state lua_state, const std::vector<Coordinate> &values )
{
    sol::state_view state( lua_state );
    sol::table result = state.create_table(
                            static_cast<int>( values.size() ), 0 );
    for( std::size_t index = 0; index < values.size(); ++index ) {
        result[index + 1] = values[index];
    }
    return result;
}
#endif
} // namespace cata::lua_platform::coords_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_COORDS_COORDS_INTERNAL_H
