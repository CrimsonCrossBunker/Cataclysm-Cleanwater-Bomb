#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_RENDER_PLAN_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_RENDER_PLAN_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/type_id.h"

class vehicle;
class vpart_info;
struct vehicle_part;

namespace ccb::domains::vehicles::render_plan
{

// 8-bit neighbor mask for roof autotiling in vehicle-local coordinates
// (+X = front, +Y = right, -X = rear, -Y = left).
inline constexpr std::uint8_t roof_mask_front       = 1u << 0;
inline constexpr std::uint8_t roof_mask_right       = 1u << 1;
inline constexpr std::uint8_t roof_mask_rear        = 1u << 2;
inline constexpr std::uint8_t roof_mask_left        = 1u << 3;
inline constexpr std::uint8_t roof_mask_front_right = 1u << 4;
inline constexpr std::uint8_t roof_mask_rear_right  = 1u << 5;
inline constexpr std::uint8_t roof_mask_rear_left   = 1u << 6;
inline constexpr std::uint8_t roof_mask_front_left  = 1u << 7;

enum class render_layer : int {
    under_chassis  = 10, // Exhaust pipe, wood-gas pipe, driveshaft, suspension
    wheel          = 20, // Wheels, tracks
    floor          = 30, // Frames, floor, aisle, cargo floor
    interior_low   = 40, // Engines, batteries, fuel tanks (hidden when hood is closed)
    interior_mid   = 50, // Seats, beds, storage boxes, appliances
    interior_high  = 55, // Controls, dashboard, gear selector
    body_wall      = 60, // Boards, quarterpanels, closed doors, hoods, bumpers
    glass          = 65, // Windshields and cabin windows
    exterior_trim  = 70, // Illumination fixtures, mirrors, external trim, armor
    roof_deck      = 80, // Physical roof deck (subject to interior cutaway / hiding)
    on_roof        = 90, // Roof racks, solar panels, emergency lightbars, turrets
};

enum class composite_bucket : int {
    floor_pass      = 0, // L10~L30: drawn before in-vehicle field_or_item (fires/items)
    hull_interior   = 1, // L40~L70: cabin interior and static hull enclosure
    canopy          = 2, // L80~L90: roof deck and roof-mounted parts (cutaway when boarded)
    dynamic_overlay = 3, // Open doors, turrets, steered wheels, highlight overlays
};

struct render_part_item {
    int part_index = -1;
    vpart_id id;
    std::string variant;
    int mount_level = 0;
    point_rel_ms mount;         // Vehicle-local subtile mount coordinate
    point eff_sub_size;         // Physically consistent effective footprint (subtile)
    double local_rot_deg = 0.0; // Part-local orientation offset inside vehicle frame
    render_layer layer = render_layer::body_wall;
    composite_bucket bucket = composite_bucket::hull_interior;
    int sub_priority = 0;       // Fine ordering within the same render_layer
    int subtile_state = 0;      // 0 = normal, open_, broken
    bool is_roof = false;
    bool is_open_door = false;
    bool is_emissive_active = false;
    bool is_point_accessory = false; // Small non-boundary accessory eligible for min-scale floor
    bool has_cargo = false;
    std::string carried_furn;
    std::optional<RGBColor> primary_tint;
    std::optional<RGBColor> secondary_tint;
    std::uint8_t roof_neighbor_mask = 0; // 8-bit neighbor mask for autotiled rounded roofs
};

struct render_mount_box {
    int mount_level = 0;
    point_rel_ms mount;
    point eff_sub_size;
};

struct vehicle_render_plan {
    std::uint64_t revision = 0;
    int grid_scale = 8;
    int min_mount_x = 0, max_mount_x = 0;
    int min_mount_y = 0, max_mount_y = 0;
    int min_deck = 0, max_deck = 0;
    // Sorted symmetrically by:
    // (mount_level, layer, sub_priority, area_desc, abs(mount.y)_asc, mount.x_desc, part_index)
    std::vector<render_part_item> items;
    // Per-deck floor and cabin interior boxes for floor backing & cutaway mask.
    std::vector<render_mount_box> floor_boxes;
    std::vector<render_mount_box> cabin_cutaway_boxes;
};

render_layer classify_part_layer( const vpart_info &info );
float physical_height_3d_for_layer( render_layer layer );
int compute_part_sub_priority( const vpart_info &info, render_layer layer );
bool is_point_accessory_part( const vpart_info &info );
bool is_roof_layer( render_layer layer );
bool should_include_part_in_visuals( const vpart_info &info );
composite_bucket classify_composite_bucket( const vehicle_part &vp, render_layer layer );
std::shared_ptr<const vehicle_render_plan> build_vehicle_render_plan( const vehicle &veh );

} // namespace ccb::domains::vehicles::render_plan

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_RENDER_PLAN_H
