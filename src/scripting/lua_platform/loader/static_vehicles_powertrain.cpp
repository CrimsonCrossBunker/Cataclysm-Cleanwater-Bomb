#include "scripting/lua_platform/loader/static_writers.h"

#include <limits>
#include <stdexcept>
#include <string>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{

void write_static_vpart_sub_size( native_flex_writer &json, const sol::table &options )
{
    const sol::object sub_size = options.raw_get<sol::object>( "sub_size" );
    if( sub_size.get_type() == sol::type::nil ) {
        return;
    }
    if( sub_size.get_type() != sol::type::table ) {
        throw std::invalid_argument( "vehicle part sub_size must be a 2-element table" );
    }
    const sol::table dims = sub_size.as<sol::table>();
    if( checked_dense_array_size( dims, "sub_size", 2 ) != 2 ) {
        throw std::invalid_argument( "vehicle part sub_size requires exactly 2 integers" );
    }
    const int length = dims.raw_get<int>( 1 );
    const int width = dims.raw_get<int>( 2 );
    if( length < 1 || width < 1 ) {
        throw std::invalid_argument( "vehicle part sub_size dimensions must be positive" );
    }
    json.member( "sub_size" );
    json.start_array();
    json.write( length );
    json.write( width );
    json.end_array();
}

void write_static_vpart_fuel_economy( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_object( json, options, "typical_fuel_economy", "typical_fuel_economy",
    []( native_flex_writer & out, const sol::table & economy ) {
        out.start_object();
        out.member( "mass_kg", economy.get<int>( "mass_kg" ) );
        out.member( "litres_per_100km", economy.get<double>( "litres_per_100km" ) );
        out.end_object();
    } );
}

void write_static_vpart_acceleration( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_object( json, options, "typical_acceleration", "typical_acceleration",
    []( native_flex_writer & out, const sol::table & reference ) {
        out.start_object();
        out.member( "mass_kg", reference.get<int>( "mass_kg" ) );
        out.member( "zero_to_100_kmh_seconds",
                    reference.get<double>( "zero_to_100_kmh_seconds" ) );
        write_item_fields<std::string>( out, reference, {
            { "vehicle", "vehicle" }, { "transmission", "transmission" }, { "source", "source" }
        } );
        out.end_object();
    } );
}

void write_static_vpart_transmission( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_object( json, options, "transmission", "transmission",
    []( native_flex_writer & out, const sol::table & gearbox ) {
        out.start_object();
        write_item_fields<std::string>( out, gearbox, { { "type", "type" } } );
        if( const auto ratios = gearbox.get<sol::optional<sol::table>>( "ratios" ) ) {
            const std::size_t count = checked_dense_array_size(
                                          *ratios, "transmission ratios", 18 );
            out.member( "ratios" );
            out.start_array();
            for( std::size_t i = 1; i <= count; ++i ) {
                out.write( ratios->raw_get<double>( i ) );
            }
            out.end_array();
        }
        write_item_fields<double>( out, gearbox, {
            { "final_drive", "final_drive" }, { "reverse_ratio", "reverse_ratio" },
            { "efficiency", "efficiency" }, { "shift_seconds", "shift_seconds" },
            { "cvt_min_ratio", "cvt_min_ratio" }, { "cvt_max_ratio", "cvt_max_ratio" }
        } );
        out.end_object();
    } );
}

void write_static_vpart_tire( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_object( json, options, "tire", "tire",
    []( native_flex_writer & out, const sol::table & tire ) {
        out.start_object();
        write_item_fields<int>( out, tire, {
            { "width_mm", "width_mm" }, { "aspect_ratio", "aspect_ratio" },
            { "rim_diameter_in", "rim_diameter_in" }
        } );
        write_item_fields<std::string>( out, tire, { { "type", "type" } } );
        write_item_fields<double>( out, tire, {
            { "rolling_coefficient", "rolling_coefficient" }, { "dry_grip", "dry_grip" },
            { "wet_grip", "wet_grip" }, { "offroad_grip", "offroad_grip" },
            { "ice_grip", "ice_grip" }
        } );
        out.end_object();
    } );
}

void write_static_vpart_shell( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_object( json, options, "shell", "shell",
    []( native_flex_writer & out, const sol::table & shell ) {
        out.start_object();
        write_item_fields<double>( out, shell, {
            { "drag_coeff", "drag_coeff" }, { "frontal_height_m", "frontal_height_m" },
            { "crumple_absorption", "crumple_absorption" }
        } );
        write_item_fields<int>( out, shell, { { "hardness", "hardness" } } );
        out.end_object();
    } );
}

void write_static_vehicle_replace_parts( native_flex_writer &json, const sol::table &options )
{
    const auto replacements = options.get<sol::optional<sol::table>>( "replace_parts" );
    if( !replacements ) {
        return;
    }
    json.member( "replace_parts" );
    write_static_values<sol::table>( json, *replacements, "replace_parts",
    []( native_flex_writer & out, const sol::table & entry ) {
        out.start_object();
        out.member( "from", entry.get<std::string>( "from" ) );
        out.member( "to", entry.get<std::string>( "to" ) );
        out.end_object();
    } );
}

} // namespace

void write_static_vehicle_part_powertrain( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<int>( json, options, {
        { "hardness", "hardness" },
        { "max_flight_altitude_m", "max_flight_altitude_m" },
        { "displacement_ml", "displacement_ml" },
        { "rated_rpm", "rated_rpm" },
        { "idle_rpm", "idle_rpm" },
        { "redline_rpm", "redline_rpm" },
        { "continuous_rpm", "continuous_rpm" },
        { "peak_torque_nm", "peak_torque_nm" },
        { "peak_torque_rpm", "peak_torque_rpm" },
        { "altitude_compensation_m", "altitude_compensation_m" }
    } );
    write_item_fields<bool>( json, options, { { "fuel_model_turbine", "fuel_model_turbine" } } );
    write_static_vpart_sub_size( json, options );
    write_static_vpart_fuel_economy( json, options );
    write_static_vpart_acceleration( json, options );
    write_static_vpart_transmission( json, options );
    write_static_vpart_tire( json, options );
    write_static_vpart_shell( json, options );
}

void write_static_vehicle_powertrain( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<int>( json, options, { { "grid_scale", "grid_scale" } } );
    write_item_fields<std::string>( json, options, {
        { "curb_mass", "curb_mass" },
        { "drive_layout", "drive_layout" },
        { "engine_orientation", "engine_orientation" },
        { "gear_selector", "gear_selector" },
        { "front_tire", "front_tire" },
        { "rear_tire", "rear_tire" }
    } );
    write_static_vehicle_replace_parts( json, options );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
