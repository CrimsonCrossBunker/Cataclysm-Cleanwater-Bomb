#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEH_TYPE_POWERTRAIN_H
#define CATA_SRC_DOMAINS_VEHICLES_VEH_TYPE_POWERTRAIN_H

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/type_id.h"

class JsonObject;
class JsonValue;

enum class drive_orientation : int {
    unspecified = 0,
    longitudinal,
    transverse
};

enum class driveline_layout : int {
    unspecified = 0,
    fwd,
    rwd,
    awd
};

enum class transmission_type : int {
    manual = 0,
    automatic,
    dual_clutch,
    automated_manual,
    cvt
};

struct tire_aspect_profile {
    int width_mm = 225;
    int aspect_ratio = 55;
    int rim_diameter_in = 17;
};

struct engine_fuel_economy {
    int mass_kg;
    double litres_per_100km;
};

struct engine_acceleration_reference {
    int mass_kg = 0;
    double zero_to_100_kmh_seconds = 0;
    std::string vehicle;
    std::string transmission;
    std::string source;
};

struct vpslot_transmission {
    std::string type = "AT";
    std::vector<double> ratios = { 3.5, 2.1, 1.4, 1.0, 0.8, 0.65 };
    double final_drive = 3.7;
    double reverse_ratio = 3.2;
    double efficiency = 0.9;
    double shift_seconds = 0.25;
    double cvt_min_ratio = 0.4;
    double cvt_max_ratio = 2.5;

    transmission_type parsed_type() const;
    void deserialize( const JsonObject &jo );
};

struct vpslot_engine {
    bool was_loaded = false;

    float backfire_threshold = 0.0f;
    int backfire_freq = 1;
    int muscle_power_factor = 0;
    float damaged_power_factor = 0.0f;
    int noise_factor = 0;
    int m2c = 100;
    int displacement_ml = 0;
    int rated_rpm = 0;
    int idle_rpm = 750;
    int redline_rpm = 0;
    int continuous_rpm = 0;
    int peak_torque_nm = 0;
    int peak_torque_rpm = 0;
    int altitude_compensation_m = 0;
    bool turbine = false;
    std::optional<engine_fuel_economy> typical_fuel_economy;
    std::optional<engine_acceleration_reference> typical_acceleration;
    std::vector<std::string> exclusions;
    std::vector<itype_id> fuel_opts;

    void deserialize( const JsonObject &jo );
};

struct veh_ter_mod {
    std::string terrain_flag; // terrain flag this mod block applies to
    int move_override;        // override when on flagged terrain, ignored if 0
    int move_penalty;         // penalty added when not on flagged terrain, ignored if 0

    void deserialize( const JsonValue &jv );
    // for generic_factory delete/extend
    bool operator==( const veh_ter_mod &rhs ) const {
        return terrain_flag == rhs.terrain_flag;
    }
};

struct vpslot_tire {
    int width_mm = 225;
    int aspect_ratio = 55;
    int rim_diameter_in = 17;
    std::string type = "all_season";
    float rolling_coefficient = 0.012f;
    float dry_grip = 0.95f;
    float wet_grip = 0.75f;
    float offroad_grip = 0.55f;
    float ice_grip = 0.12f;

    bool is_valid() const;
    double diameter_m() const;
    tire_aspect_profile aspect_profile() const;
    void deserialize( const JsonObject &jo );
};

struct vpslot_wheel {
    bool was_loaded = false;

    float rolling_resistance = 1.0f;
    int contact_area = 1;
    std::vector<veh_ter_mod> terrain_modifiers;
    float offroad_rating = 0.5f;
    std::optional<vpslot_tire> tire;

    void deserialize( const JsonObject &jo );
};

struct vpslot_axle {
    driveline_layout layout = driveline_layout::unspecified;
    int track_width_mm = 0;
    bool driven = false;
    bool steered = false;
};

struct vpslot_exhaust {
    int muffler_count = 0;
    bool rear_routed = true;
};

struct vpslot_rotor {
    bool was_loaded = false;

    int rotor_diameter = 1;
    int max_flight_altitude_m = 4300;

    void deserialize( const JsonObject &jo );
};

struct vpslot_propeller {
    bool was_loaded = false;

    int propeller_diameter = 1;

    void deserialize( const JsonObject &jo );
};

struct vpslot_balloon {
    bool was_loaded = false;
    float height = 0.0f;
    int max_flight_altitude_m = 3000;
    void deserialize( const JsonObject &jo );
};

struct vpslot_shell {
    bool was_loaded = false;

    float drag_coeff = 0.35f;
    float frontal_height_m = 1.45f;
    float crumple_absorption = 0.25f;
    int hardness = 16;

    void deserialize( const JsonObject &jo );
};

drive_orientation parse_drive_orientation( std::string_view value );
driveline_layout parse_driveline_layout( std::string_view value );
transmission_type parse_transmission_type( std::string_view value );

#endif // CATA_SRC_DOMAINS_VEHICLES_VEH_TYPE_POWERTRAIN_H
