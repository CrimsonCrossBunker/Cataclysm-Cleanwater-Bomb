#include "domains/vehicles/veh_type_powertrain.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"

namespace
{

bool is_positive_finite( double val )
{
    return std::isfinite( val ) && val > 0.0;
}

void deserialize_engine_rpm_spec( const JsonObject &jo, vpslot_engine &engine )
{
    optional( jo, engine.was_loaded, "displacement_ml", engine.displacement_ml, 0 );
    optional( jo, engine.was_loaded, "rated_rpm", engine.rated_rpm, 0 );
    optional( jo, engine.was_loaded, "idle_rpm", engine.idle_rpm, 750 );
    optional( jo, engine.was_loaded, "redline_rpm", engine.redline_rpm, 0 );
    optional( jo, engine.was_loaded, "continuous_rpm", engine.continuous_rpm, 0 );
    if( engine.idle_rpm <= 0 || engine.rated_rpm < 0 || engine.redline_rpm < 0 ||
        engine.continuous_rpm < 0 ||
        ( engine.redline_rpm > 0 && engine.redline_rpm <= engine.idle_rpm ) ||
        ( engine.continuous_rpm > 0 && engine.redline_rpm > 0 &&
          engine.continuous_rpm > engine.redline_rpm ) ) {
        jo.throw_error( "Invalid engine idle, continuous or redline RPM" );
    }
    optional( jo, engine.was_loaded, "peak_torque_nm", engine.peak_torque_nm, 0 );
    optional( jo, engine.was_loaded, "peak_torque_rpm", engine.peak_torque_rpm, 0 );
    optional( jo, engine.was_loaded, "altitude_compensation_m", engine.altitude_compensation_m, 0 );
    optional( jo, engine.was_loaded, "fuel_model_turbine", engine.turbine, false );
}

void deserialize_engine_typical_economy( const JsonObject &jo, vpslot_engine &engine )
{
    const std::optional<JsonValue> value = jo.get_member_opt( "typical_fuel_economy" );
    if( !value ) {
        return;
    }
    if( value->test_null() ) {
        engine.typical_fuel_economy.reset();
        return;
    }
    const JsonObject economy = value->get_object();
    const int mass = economy.get_int( "mass_kg" );
    const double consumption = economy.get_float( "litres_per_100km" );
    if( mass <= 0 ) {
        economy.throw_error_at( "mass_kg", "Reference vehicle mass must be positive" );
    }
    if( !is_positive_finite( consumption ) ) {
        economy.throw_error_at( "litres_per_100km",
                                "Reference fuel consumption must be positive and finite" );
    }
    engine.typical_fuel_economy = engine_fuel_economy{ mass, consumption };
}

void deserialize_engine_typical_acceleration( const JsonObject &jo, vpslot_engine &engine )
{
    const std::optional<JsonValue> value = jo.get_member_opt( "typical_acceleration" );
    if( !value ) {
        return;
    }
    if( value->test_null() ) {
        engine.typical_acceleration.reset();
        return;
    }
    const JsonObject ref = value->get_object();
    engine_acceleration_reference result;
    result.mass_kg = ref.get_int( "mass_kg" );
    result.zero_to_100_kmh_seconds = ref.get_float( "zero_to_100_kmh_seconds" );
    result.vehicle = ref.get_string( "vehicle", "" );
    result.transmission = ref.get_string( "transmission" );
    result.source = ref.get_string( "source", "" );
    if( result.mass_kg <= 0 || !is_positive_finite( result.zero_to_100_kmh_seconds ) ||
        result.transmission.empty() ) {
        ref.throw_error( "Acceleration reference requires positive mass/time and transmission" );
    }
    engine.typical_acceleration = std::move( result );
}

} // namespace

drive_orientation parse_drive_orientation( std::string_view value )
{
    if( value == "longitudinal" ) {
        return drive_orientation::longitudinal;
    }
    if( value == "transverse" ) {
        return drive_orientation::transverse;
    }
    return drive_orientation::unspecified;
}

driveline_layout parse_driveline_layout( std::string_view value )
{
    if( value == "FWD" ) {
        return driveline_layout::fwd;
    }
    if( value == "RWD" ) {
        return driveline_layout::rwd;
    }
    if( value == "AWD" ) {
        return driveline_layout::awd;
    }
    return driveline_layout::unspecified;
}

transmission_type parse_transmission_type( std::string_view value )
{
    if( value == "MT" ) {
        return transmission_type::manual;
    }
    if( value == "DCT" ) {
        return transmission_type::dual_clutch;
    }
    if( value == "AMT" ) {
        return transmission_type::automated_manual;
    }
    if( value == "CVT" ) {
        return transmission_type::cvt;
    }
    return transmission_type::automatic;
}

transmission_type vpslot_transmission::parsed_type() const
{
    return parse_transmission_type( type );
}

void vpslot_transmission::deserialize( const JsonObject &jo )
{
    jo.read( "type", type );
    jo.read( "ratios", ratios );
    jo.read( "final_drive", final_drive );
    jo.read( "reverse_ratio", reverse_ratio );
    jo.read( "efficiency", efficiency );
    jo.read( "shift_seconds", shift_seconds );
    jo.read( "cvt_min_ratio", cvt_min_ratio );
    jo.read( "cvt_max_ratio", cvt_max_ratio );
    if( type != "MT" && type != "AT" && type != "DCT" && type != "AMT" && type != "CVT" ) {
        jo.throw_error_at( "type", "Expected MT, AT, DCT, AMT or CVT" );
    }
    if( ratios.empty() || ratios.size() > 18 || !is_positive_finite( final_drive ) ||
        !is_positive_finite( reverse_ratio ) || !is_positive_finite( efficiency ) || efficiency > 1.0 ||
        !std::isfinite( shift_seconds ) || shift_seconds < 0.0 || shift_seconds > 1.0 ||
        !is_positive_finite( cvt_min_ratio ) || !is_positive_finite( cvt_max_ratio ) ||
        cvt_min_ratio > cvt_max_ratio ) {
        jo.throw_error( "Invalid transmission ratios, efficiency or shift duration" );
    }
    double previous = std::numeric_limits<double>::max();
    for( double ratio : ratios ) {
        if( !is_positive_finite( ratio ) || ratio >= previous ) {
            jo.throw_error_at( "ratios", "Forward ratios must be positive, finite and strictly descending" );
        }
        previous = ratio;
    }
}

void vpslot_engine::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "backfire_threshold", backfire_threshold, 0.f );
    optional( jo, was_loaded, "backfire_freq", backfire_freq, 1 );
    optional( jo, was_loaded, "noise_factor", noise_factor, 0 );
    optional( jo, was_loaded, "damaged_power_factor", damaged_power_factor, 0.f );
    optional( jo, was_loaded, "m2c", m2c, 100 );
    deserialize_engine_rpm_spec( jo, *this );
    deserialize_engine_typical_economy( jo, *this );
    optional( jo, was_loaded, "muscle_power_factor", muscle_power_factor, 0 );
    deserialize_engine_typical_acceleration( jo, *this );
    optional( jo, was_loaded, "exclusions", exclusions, string_reader{} );
    optional( jo, was_loaded, "fuel_options", fuel_opts, string_id_reader<itype> {} );

    was_loaded = true;
}

void veh_ter_mod::deserialize( const JsonValue &jv )
{
    const JsonMember *jm = jv.as_json_member();
    if( jm == nullptr ) {
        jv.throw_error( "Invalid format" );
    }

    JsonArray ja = jm->get_array();

    terrain_flag = jm->name();
    move_override = ja.get_int( 0 );
    move_penalty = ja.get_int( 1 );
}

bool vpslot_tire::is_valid() const
{
    return width_mm >= 100 && width_mm <= 600 && aspect_ratio >= 15 && aspect_ratio <= 100 &&
           rim_diameter_in >= 10 && rim_diameter_in <= 30 &&
           ( type == "all_season" || type == "summer" || type == "performance" ||
             type == "semi_slick" || type == "slick" || type == "winter" ||
             type == "all_terrain" || type == "mud_terrain" ) &&
           is_positive_finite( rolling_coefficient ) && rolling_coefficient <= 0.1f &&
           is_positive_finite( dry_grip ) && dry_grip <= 2.0f &&
           is_positive_finite( wet_grip ) && wet_grip <= 2.0f &&
           is_positive_finite( offroad_grip ) && offroad_grip <= 2.0f &&
           is_positive_finite( ice_grip ) && ice_grip <= 2.0f;
}

double vpslot_tire::diameter_m() const
{
    return rim_diameter_in * 0.0254 + 2.0 * width_mm * aspect_ratio / 100000.0;
}

tire_aspect_profile vpslot_tire::aspect_profile() const
{
    return tire_aspect_profile{ width_mm, aspect_ratio, rim_diameter_in };
}

void vpslot_tire::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "width_mm", width_mm );
    mandatory( jo, false, "aspect_ratio", aspect_ratio );
    mandatory( jo, false, "rim_diameter_in", rim_diameter_in );
    optional( jo, false, "type", type, std::string( "all_season" ) );
    optional( jo, false, "rolling_coefficient", rolling_coefficient, 0.012f );
    optional( jo, false, "dry_grip", dry_grip, 0.95f );
    optional( jo, false, "wet_grip", wet_grip, 0.75f );
    optional( jo, false, "offroad_grip", offroad_grip, 0.55f );
    optional( jo, false, "ice_grip", ice_grip, 0.12f );
    if( !is_valid() ) {
        jo.throw_error( "Invalid tire dimensions, type, rolling coefficient or grip" );
    }
}

void vpslot_wheel::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "rolling_resistance", rolling_resistance, 1.f );
    optional( jo, was_loaded, "contact_area", contact_area, 1 );
    optional( jo, was_loaded, "wheel_offroad_rating", offroad_rating, 0.5f );
    if( jo.has_null( "tire" ) ) {
        tire.reset();
    } else if( jo.has_object( "tire" ) ) {
        tire.emplace();
        tire->deserialize( jo.get_object( "tire" ) );
    }
    optional( jo, was_loaded, "wheel_terrain_modifiers", terrain_modifiers,
              json_read_reader<veh_ter_mod> {} );

    was_loaded = true;
}

void vpslot_shell::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "drag_coeff", drag_coeff, 0.35f );
    optional( jo, was_loaded, "frontal_height_m", frontal_height_m, 1.45f );
    optional( jo, was_loaded, "crumple_absorption", crumple_absorption, 0.25f );
    optional( jo, was_loaded, "hardness", hardness, 16 );
    drag_coeff = std::clamp( drag_coeff, 0.12f, 1.50f );
    frontal_height_m = std::clamp( frontal_height_m, 0.5f, 5.0f );
    crumple_absorption = std::clamp( crumple_absorption, 0.0f, 0.85f );
    hardness = std::clamp( hardness, 1, 120 );

    was_loaded = true;
}

void vpslot_rotor::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "rotor_diameter", rotor_diameter, 1 );
    optional( jo, was_loaded, "max_flight_altitude_m", max_flight_altitude_m, 4300 );

    was_loaded = true;
}

void vpslot_propeller::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "propeller_diameter", propeller_diameter, 1 );

    was_loaded = true;
}

void vpslot_balloon::deserialize( const JsonObject &jo )
{
    // CBN-faithful: "height" is the per-part lift in kilograms.
    optional( jo, was_loaded, "height", height, 1.0f );
    optional( jo, was_loaded, "max_flight_altitude_m", max_flight_altitude_m, 3000 );

    was_loaded = true;
}
