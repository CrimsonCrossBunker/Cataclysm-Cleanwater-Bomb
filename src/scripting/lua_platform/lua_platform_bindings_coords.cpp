#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_bindings_coords.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/line.h"
#include "domains/map/point.h"

#include "scripting/lua_platform/coords/coords_internal.h"

namespace cata::lua_platform
{
using namespace coords_detail;

script_tripoint_coord::script_tripoint_coord(
    const coords::origin origin, const coords::scale scale,
    const tripoint &value )
    : origin_( origin ), scale_( scale ), value_( value )
{
    require_supported_kind( origin_, scale_ );
}

// Scalar Lua arguments stay wide until checked_axis rejects out-of-range values.
// NOLINTNEXTLINE(cata-xy)
script_tripoint_coord script_tripoint_coord::from(
    const std::string_view origin, const std::string_view scale,
    const std::int64_t x, const std::int64_t y, const std::int64_t z )
{
    return script_tripoint_coord( parse_origin( origin ), parse_scale( scale ),
                                  tripoint( checked_axis( x ), checked_axis( y ), checked_axis( z ) ) );
}

script_tripoint_coord script_tripoint_coord::from_native(
    const coords::origin origin, const coords::scale scale,
    const tripoint &value )
{
    return script_tripoint_coord( origin, scale, value );
}

int script_tripoint_coord::x() const noexcept
{
    return value_.x;
}

int script_tripoint_coord::y() const noexcept
{
    return value_.y;
}

int script_tripoint_coord::z() const noexcept
{
    return value_.z;
}

std::string script_tripoint_coord::origin() const
{
    return std::string( origin_name( origin_ ) );
}

std::string script_tripoint_coord::scale() const
{
    return std::string( scale_name( scale_ ) );
}

std::string script_tripoint_coord::type_name() const
{
    return "Tripoint_" + origin() + "_" + scale();
}

tripoint script_tripoint_coord::to_native() const
{
    return value_;
}

script_point_coord script_tripoint_coord::xy() const
{
    return script_point_coord::from_native(
               origin_, scale_, value_.xy() );
}

script_tripoint_coord script_tripoint_coord::add(
    const script_tripoint_coord &rhs ) const
{
    require_same_scale( scale_, rhs.scale_ );
    return script_tripoint_coord( addition_result_origin( origin_, rhs.origin_ ), scale_,
                                  tripoint( checked_axis_sum( value_.x, rhs.value_.x ), checked_axis_sum( value_.y, rhs.value_.y ),
                                            checked_axis_sum( value_.z, rhs.value_.z ) ) );
}

script_tripoint_coord script_tripoint_coord::add_xy(
    const script_point_coord &rhs ) const
{
    require_same_scale( scale_, rhs.native_scale() );
    require_relative( rhs.native_origin(), "point offset addition" );
    return script_tripoint_coord( origin_, scale_, tripoint( checked_axis_sum( value_.x, rhs.x() ),
            checked_axis_sum( value_.y, rhs.y() ), value_.z ) );
}

script_tripoint_coord script_tripoint_coord::subtract(
    const script_tripoint_coord &rhs ) const
{
    require_same_scale( scale_, rhs.scale_ );
    return script_tripoint_coord( subtraction_result_origin( origin_, rhs.origin_ ), scale_,
                                  tripoint( checked_axis_difference( value_.x, rhs.value_.x ), checked_axis_difference( value_.y,
                                          rhs.value_.y ), checked_axis_difference( value_.z, rhs.value_.z ) ) );
}

script_tripoint_coord script_tripoint_coord::subtract_xy(
    const script_point_coord &rhs ) const
{
    require_same_scale( scale_, rhs.native_scale() );
    require_relative( rhs.native_origin(), "point offset subtraction" );
    return script_tripoint_coord( origin_, scale_, tripoint( checked_axis_difference( value_.x,
            rhs.x() ), checked_axis_difference( value_.y, rhs.y() ), value_.z ) );
}

script_tripoint_coord script_tripoint_coord::mirror_around(
    const script_tripoint_coord &center ) const
{
    require_matching_kind( origin_, scale_, center.origin_, center.scale_, "reflect" );
    return from_native( origin_, scale_, to_native().mirror_around( center.to_native() ) );
}

script_tripoint_coord script_tripoint_coord::scale_by(
    const std::int64_t factor ) const
{
    require_relative( origin_, "scaling" );
    return script_tripoint_coord( origin_, scale_, tripoint( checked_axis_product( value_.x, factor ),
            checked_axis_product( value_.y, factor ), checked_axis_product( value_.z, factor ) ) );
}

script_tripoint_coord script_tripoint_coord::negate() const
{
    return scale_by( -1 );
}

script_tripoint_coord script_tripoint_coord::project_to(
    const std::string_view result_scale ) const
{
    const coords::scale target = parse_scale( result_scale );
    require_supported_kind( origin_, target );
    exact_projection_factor( scale_, target );
    return script_tripoint_coord( origin_, target, tripoint( projected_axis( value_.x, scale_, target ),
            projected_axis( value_.y, scale_, target ), value_.z ) );
}

std::tuple<script_tripoint_coord, script_point_coord>
script_tripoint_coord::project_remain(
    const std::string_view result_scale ) const
{
    const coords::scale coarse_scale = parse_scale( result_scale );
    const std::int64_t factor =
        projection_down_factor( scale_, coarse_scale );
    const coords::origin fine_origin = remainder_origin( coarse_scale );
    require_supported_kind( origin_, coarse_scale );
    require_supported_kind( fine_origin, scale_ );

    const point coarse( floor_divide_axis( value_.x, factor ),
                        floor_divide_axis( value_.y, factor ) );
    const point remainder(
        checked_axis( static_cast<std::int64_t>( value_.x ) -
                      static_cast<std::int64_t>( coarse.x ) * factor ),
        checked_axis( static_cast<std::int64_t>( value_.y ) -
                      static_cast<std::int64_t>( coarse.y ) * factor ) );
    return {
        script_tripoint_coord( origin_, coarse_scale, tripoint( coarse, value_.z ) ),
        script_point_coord::from_native(
        fine_origin, scale_, remainder )
    };
}

script_tripoint_coord script_tripoint_coord::project_combine(
    const script_point_coord &remainder ) const
{
    const std::int64_t factor =
        projection_down_factor( remainder.native_scale(), scale_ );
    if( remainder.native_origin() != remainder_origin( scale_ ) ) {
        throw std::invalid_argument(
            "services.coords project_combine received the wrong remainder origin" );
    }
    require_supported_kind( origin_, remainder.native_scale() );
    require_valid_remainder_axis( remainder.x(), factor );
    require_valid_remainder_axis( remainder.y(), factor );
    return script_tripoint_coord( origin_, remainder.native_scale(), tripoint( checked_axis(
                static_cast<std::int64_t>( value_.x ) * factor + remainder.x() ), checked_axis(
                static_cast<std::int64_t>( value_.y ) * factor + remainder.y() ), value_.z ) );
}

std::vector<script_tripoint_coord> script_tripoint_coord::line_to(
    const script_tripoint_coord &rhs, const std::int64_t max_points ) const
{
    require_matching_kind( origin_, scale_, rhs.origin_, rhs.scale_, "trace a line between" );
    const std::size_t limit = checked_output_limit( max_points );
    const std::uint64_t count =
        static_cast<std::uint64_t>( square_distance( rhs ) ) + 1U;
    require_output_count( count, limit );

    std::vector<script_tripoint_coord> result;
    result.reserve( static_cast<std::size_t>( count ) );
    result.push_back( *this );
    if( !( *this == rhs ) ) {
        const std::vector<tripoint> native_line =
            ::line_to( to_native(), rhs.to_native() );
        for( const tripoint &value : native_line ) {
            result.push_back( from_native( origin_, scale_, value ) );
        }
    }
    return result;
}

std::int64_t script_tripoint_coord::manhattan_distance(
    const script_tripoint_coord &rhs ) const
{
    require_matching_kind( origin_, scale_, rhs.origin_, rhs.scale_, "measure" );
    return axis_distance( value_.x, rhs.value_.x ) + axis_distance( value_.y, rhs.value_.y ) +
           axis_distance( value_.z, rhs.value_.z );
}

std::int64_t script_tripoint_coord::square_distance(
    const script_tripoint_coord &rhs ) const
{
    require_matching_kind( origin_, scale_, rhs.origin_, rhs.scale_, "measure" );
    return std::max( {
        axis_distance( value_.x, rhs.value_.x ),
        axis_distance( value_.y, rhs.value_.y ),
        axis_distance( value_.z, rhs.value_.z )
    } );
}

std::int64_t script_tripoint_coord::game_distance( const script_tripoint_coord &rhs ) const
{
    require_matching_kind( origin_, scale_, rhs.origin_, rhs.scale_, "measure" );
    if( !trigdist ) {
        return square_distance( rhs );
    }
    const double dx = axis_distance( value_.x, rhs.value_.x );
    const double dy = axis_distance( value_.y, rhs.value_.y );
    const double dz = axis_distance( value_.z, rhs.value_.z );
    // Retain rl_dist's float rounding and integer truncation, without squaring
    // native ints or overflowing the result for distant absolute coordinates.
    return static_cast<std::int64_t>( static_cast<float>( std::sqrt( dx * dx + dy * dy + dz * dz ) ) );
}

double script_tripoint_coord::euclidean_distance(
    const script_tripoint_coord &rhs ) const
{
    require_matching_kind( origin_, scale_, rhs.origin_, rhs.scale_, "measure" );
    return std::hypot(
               static_cast<double>( axis_distance( value_.x, rhs.value_.x ) ),
               static_cast<double>( axis_distance( value_.y, rhs.value_.y ) ),
               static_cast<double>( axis_distance( value_.z, rhs.value_.z ) ) );
}

int script_tripoint_coord::compare( const script_tripoint_coord &rhs ) const
{
    require_matching_kind( origin_, scale_, rhs.origin_, rhs.scale_, "compare" );
    if( value_.x == rhs.value_.x && value_.y == rhs.value_.y && value_.z == rhs.value_.z ) {
        return 0;
    }
    return std::tie( value_.x, value_.y, value_.z ) < std::tie( rhs.value_.x, rhs.value_.y,
            rhs.value_.z ) ? -1 : 1;
}

std::string script_tripoint_coord::to_string() const
{
    return type_name() + "(" + std::to_string( value_.x ) + "," +
           std::to_string( value_.y ) + "," + std::to_string( value_.z ) + ")";
}

coords::origin script_tripoint_coord::native_origin() const noexcept
{
    return origin_;
}

coords::scale script_tripoint_coord::native_scale() const noexcept
{
    return scale_;
}

std::vector<std::string> supported_script_coordinate_kinds()
{
    std::vector<std::string> result;
    result.reserve( coordinate_kinds.size() );
    for( const coordinate_kind_definition &definition : coordinate_kinds ) {
        result.emplace_back( definition.name );
    }
    return result;
}

std::vector<script_tripoint_coord> script_coordinate_box(
    const script_tripoint_coord &from, const script_tripoint_coord &to,
    const std::int64_t max_points )
{
    require_matching_kind(
        from.native_origin(), from.native_scale(),
        to.native_origin(), to.native_scale(), "iterate" );
    const std::size_t limit = checked_output_limit( max_points );
    const std::size_t count =
        checked_box_count( from.to_native(), to.to_native(), limit );
    const std::int64_t minimum_x = std::min( from.x(), to.x() );
    const std::int64_t maximum_x = std::max( from.x(), to.x() );
    const std::int64_t minimum_y = std::min( from.y(), to.y() );
    const std::int64_t maximum_y = std::max( from.y(), to.y() );
    const std::int64_t minimum_z = std::min( from.z(), to.z() );
    const std::int64_t maximum_z = std::max( from.z(), to.z() );

    std::vector<script_tripoint_coord> result;
    result.reserve( count );
    for( std::int64_t z = minimum_z; z <= maximum_z; ++z ) {
        for( std::int64_t y = minimum_y; y <= maximum_y; ++y ) {
            for( std::int64_t x = minimum_x; x <= maximum_x; ++x ) {
                result.push_back( script_tripoint_coord::from_native(
                                      from.native_origin(), from.native_scale(),
                                      tripoint(
                                          checked_axis( x ), checked_axis( y ),
                                          checked_axis( z ) ) ) );
            }
        }
    }
    return result;
}

namespace
{

void install_coordinate_constructors_and_projections(
    sol::table &coord_api,
    const std::function<void()> &require_values )
{
    coord_api.set_function(
        "point",
        // Raw Lua axes must stay wide until the native range checks.
        // NOLINTNEXTLINE(cata-xy)
        [require_values](
            const std::string_view origin, const std::string_view scale,
    const std::int64_t x, const std::int64_t y ) {
        require_values();
        return script_point_coord::from( origin, scale, x, y );
    } );
    coord_api.set_function(
        "tripoint",
        // Raw Lua axes must stay wide until the native range checks.
        // NOLINTNEXTLINE(cata-xy)
        [require_values](
            const std::string_view origin, const std::string_view scale,
    const std::int64_t x, const std::int64_t y, const std::int64_t z ) {
        require_values();
        return script_tripoint_coord::from( origin, scale, x, y, z );
    } );
    coord_api.set_function( "kinds", [require_values]( sol::this_state lua_state ) {
        require_values();
        sol::state_view state( lua_state );
        sol::table result = state.create_table();
        const std::vector<std::string> kinds =
            supported_script_coordinate_kinds();
        for( std::size_t index = 0; index < kinds.size(); ++index ) {
            result[index + 1] = kinds[index];
        }
        return result;
    } );
    coord_api.set_function(
        "project_to",
        sol::overload(
            [require_values](
    const script_point_coord & value, const std::string_view scale ) {
        require_values();
        return value.project_to( scale );
    },
    [require_values](
        const script_tripoint_coord & value, const std::string_view scale ) {
        require_values();
        return value.project_to( scale );
    } ) );
    coord_api.set_function(
        "project_remain",
        sol::overload(
            [require_values](
    const script_point_coord & value, const std::string_view scale ) {
        require_values();
        return value.project_remain( scale );
    },
    [require_values](
        const script_tripoint_coord & value, const std::string_view scale ) {
        require_values();
        return value.project_remain( scale );
    } ) );
    coord_api.set_function(
        "project_combine",
        sol::overload(
            [require_values](
                const script_point_coord & coarse,
    const script_point_coord & remainder ) {
        require_values();
        return coarse.project_combine( remainder );
    },
    [require_values](
        const script_tripoint_coord & coarse,
        const script_point_coord & remainder ) {
        require_values();
        return coarse.project_combine( remainder );
    } ) );
}

void install_coordinate_ranges_and_kind_constructors(
    sol::table &coord_api,
    const std::function<void()> &require_values )
{
    coord_api.set_function(
        "line",
        sol::overload(
            [require_values](
                sol::this_state lua_state, const script_point_coord & from,
    const script_point_coord & to, const std::int64_t max_points ) {
        require_values();
        return coordinate_vector_table(
                   lua_state, from.line_to( to, max_points ) );
    },
    [require_values](
        sol::this_state lua_state, const script_tripoint_coord & from,
        const script_tripoint_coord & to, const std::int64_t max_points ) {
        require_values();
        return coordinate_vector_table(
                   lua_state, from.line_to( to, max_points ) );
    } ) );
    coord_api.set_function(
        "rectangle",
        [require_values](
            sol::this_state lua_state, const script_point_coord & from,
    const script_point_coord & to, const std::int64_t max_points ) {
        require_values();
        return coordinate_vector_table(
                   lua_state,
                   script_coordinate_rectangle( from, to, max_points ) );
    } );
    coord_api.set_function(
        "box",
        [require_values](
            sol::this_state lua_state, const script_tripoint_coord & from,
    const script_tripoint_coord & to, const std::int64_t max_points ) {
        require_values();
        return coordinate_vector_table(
                   lua_state,
                   script_coordinate_box( from, to, max_points ) );
    } );
    coord_api["max_range_points"] = maximum_coordinate_range_points;

    for( const coordinate_kind_definition &definition : coordinate_kinds ) {
        const std::string point_name = "point_" + std::string( definition.name );
        coord_api.set_function(
            point_name,
            // Scalar Lua axes must remain wide until checked_axis validates them.
            // NOLINTNEXTLINE(cata-xy)
            [require_values, definition](
        const std::int64_t x, const std::int64_t y ) {
            require_values();
            return script_point_coord::from_native(
                       definition.origin, definition.scale,
                       point( checked_axis( x ), checked_axis( y ) ) );
        } );

        const std::string tripoint_name =
            "tripoint_" + std::string( definition.name );
        coord_api.set_function(
            tripoint_name,
            // Scalar Lua axes must remain wide until checked_axis validates them.
            // NOLINTNEXTLINE(cata-xy)
            [require_values, definition](
        const std::int64_t x, const std::int64_t y, const std::int64_t z ) {
            require_values();
            return script_tripoint_coord::from_native(
                       definition.origin, definition.scale,
                       tripoint(
                           checked_axis( x ), checked_axis( y ),
                           checked_axis( z ) ) );
        } );
    }
}

} // namespace

void install_coordinate_value_api(
    sol::state &lua, sol::table &services, const std::function<void()> &require_values )
{
    lua.new_usertype<script_point_coord>(
        "PointCoord", sol::no_constructor,
        "x", sol::property( &script_point_coord::x ),
        "y", sol::property( &script_point_coord::y ),
        "origin", sol::property( &script_point_coord::origin ),
        "scale", sol::property( &script_point_coord::scale ),
        "type", sol::property( &script_point_coord::type_name ),
        "add", &script_point_coord::add,
        "subtract", &script_point_coord::subtract,
        "scale_by", &script_point_coord::scale_by,
        "to", &script_point_coord::project_to,
        "project_to", &script_point_coord::project_to,
        "project_remain", &script_point_coord::project_remain,
        "project_combine", &script_point_coord::project_combine,
        "manhattan_distance", &script_point_coord::manhattan_distance,
        "square_distance", &script_point_coord::square_distance,
        "game_distance", &script_point_coord::game_distance,
        "euclidean_distance", &script_point_coord::euclidean_distance,
        "compare", &script_point_coord::compare,
        sol::meta_function::to_string, &script_point_coord::to_string,
        sol::meta_function::equal_to,
    []( const script_point_coord & lhs, const script_point_coord & rhs ) {
        return lhs == rhs;
    },
    sol::meta_function::less_than,
    []( const script_point_coord & lhs, const script_point_coord & rhs ) {
        return lhs.compare( rhs ) < 0;
    },
    sol::meta_function::less_than_or_equal_to,
    []( const script_point_coord & lhs, const script_point_coord & rhs ) {
        return lhs.compare( rhs ) <= 0;
    },
    sol::meta_function::addition, &script_point_coord::add,
    sol::meta_function::subtraction, &script_point_coord::subtract,
    sol::meta_function::multiplication, &script_point_coord::scale_by,
    sol::meta_function::unary_minus, &script_point_coord::negate );

    lua.new_usertype<script_tripoint_coord>(
        "TripointCoord", sol::no_constructor,
        "x", sol::property( &script_tripoint_coord::x ),
        "y", sol::property( &script_tripoint_coord::y ),
        "z", sol::property( &script_tripoint_coord::z ),
        "origin", sol::property( &script_tripoint_coord::origin ),
        "scale", sol::property( &script_tripoint_coord::scale ),
        "type", sol::property( &script_tripoint_coord::type_name ),
        "xy", &script_tripoint_coord::xy,
        "add", sol::overload(
            &script_tripoint_coord::add,
            &script_tripoint_coord::add_xy ),
        "subtract", sol::overload(
            &script_tripoint_coord::subtract,
            &script_tripoint_coord::subtract_xy ),
        "mirror_around", &script_tripoint_coord::mirror_around,
        "scale_by", &script_tripoint_coord::scale_by,
        "to", &script_tripoint_coord::project_to,
        "project_to", &script_tripoint_coord::project_to,
        "project_remain", &script_tripoint_coord::project_remain,
        "project_combine", &script_tripoint_coord::project_combine,
        "manhattan_distance", &script_tripoint_coord::manhattan_distance,
        "square_distance", &script_tripoint_coord::square_distance,
        "game_distance", &script_tripoint_coord::game_distance,
        "euclidean_distance", &script_tripoint_coord::euclidean_distance,
        "compare", &script_tripoint_coord::compare,
        sol::meta_function::to_string, &script_tripoint_coord::to_string,
        sol::meta_function::equal_to,
    []( const script_tripoint_coord & lhs, const script_tripoint_coord & rhs ) {
        return lhs == rhs;
    },
    sol::meta_function::less_than,
    []( const script_tripoint_coord & lhs, const script_tripoint_coord & rhs ) {
        return lhs.compare( rhs ) < 0;
    },
    sol::meta_function::less_than_or_equal_to,
    []( const script_tripoint_coord & lhs, const script_tripoint_coord & rhs ) {
        return lhs.compare( rhs ) <= 0;
    },
    sol::meta_function::addition,
    sol::overload(
        &script_tripoint_coord::add,
        &script_tripoint_coord::add_xy ),
    sol::meta_function::subtraction,
    sol::overload(
        &script_tripoint_coord::subtract,
        &script_tripoint_coord::subtract_xy ),
    sol::meta_function::multiplication, &script_tripoint_coord::scale_by,
    sol::meta_function::unary_minus, &script_tripoint_coord::negate );

    sol::table coord_api = lua.create_table();
    install_coordinate_constructors_and_projections( coord_api, require_values );
    install_coordinate_ranges_and_kind_constructors( coord_api, require_values );
    services["coords"] = std::move( coord_api );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
