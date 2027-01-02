#pragma once
#ifndef CATA_SRC_VEHICLE_PART_SPRITE_H
#define CATA_SRC_VEHICLE_PART_SPRITE_H

#include <cstdint>
#include <optional>
#include <string>
#include <tuple>

#include "domains/systems/hsv_color.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonOut;

struct vehicle_part_sprite {
    vpart_id id;
    int subtile = 0;
    int rotation = 0;
    int z_order = 0;
    double exact_angle_deg = 0.0;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    // Recomputed for orthographic drawing, not part of map memory.
    float sort_y = 0.0f; // NOLINT(cata-serialize)
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    bool is_roof = false;
    bool has_cargo = false;
    std::string variant;
    std::string carried_furn;
    std::optional<RGBColor> tint;

    // Runtime-only semantic rendering fields (not serialized in map memory).
    int render_layer_z = 0; // NOLINT(cata-serialize)
    int local_mount_x = 0; // NOLINT(cata-serialize)
    int local_mount_y = 0; // NOLINT(cata-serialize)
    bool is_point_accessory = false; // NOLINT(cata-serialize)
    bool is_emissive = false; // NOLINT(cata-serialize)
    std::uint8_t roof_neighbor_mask = 0; // NOLINT(cata-serialize)

    bool operator==( const vehicle_part_sprite &rhs ) const {
        return std::tie( id, subtile, rotation, z_order, exact_angle_deg, offset_x, offset_y,
                         scale_x, scale_y, is_roof, has_cargo, variant, carried_furn, tint ) ==
               std::tie( rhs.id, rhs.subtile, rhs.rotation, rhs.z_order, rhs.exact_angle_deg,
                         rhs.offset_x, rhs.offset_y, rhs.scale_x, rhs.scale_y, rhs.is_roof,
                         rhs.has_cargo, rhs.variant, rhs.carried_furn, rhs.tint );
    }

    void serialize( JsonOut &jsout ) const;
    void deserialize( const JsonObject &jo );
};

#endif // CATA_SRC_VEHICLE_PART_SPRITE_H
