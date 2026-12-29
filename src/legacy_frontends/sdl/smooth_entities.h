#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_SMOOTH_ENTITIES_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_SMOOTH_ENTITIES_H

#include <cstdint>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/sdl/smooth_camera.h"

bool smooth_entities_enabled();
void smooth_entities_begin_frame(
    const smooth_camera_frame_info &cam_frame, int tile_w, int tile_h, bool iso );
point smooth_subtile_offset_px(
    double dx, double dy, int tile_w, int tile_h, bool iso );
point smooth_subtile_offset_px( double dx, double dy );
point smooth_creature_offset_px(
    std::uintptr_t key, const tripoint_abs_ms &target_abs, bool is_camera_target );
point smooth_creature_offset_px_snapshot(
    std::uint64_t stable_id, const tripoint_abs_ms &prev_abs,
    const tripoint_abs_ms &target_abs, bool is_camera_target );
point smooth_creature_offset_px_exact(
    std::uint64_t stable_id, const tripoint_abs_ms &prev_abs,
    double prev_subtile_dx, double prev_subtile_dy,
    const tripoint_abs_ms &target_abs,
    double subtile_dx, double subtile_dy, bool is_camera_target );
void smooth_creature_snap_to( std::uintptr_t key, const tripoint_abs_ms &target_abs );
void smooth_creature_snap_to_exact( std::uintptr_t key, double x, double y, int z );
point smooth_vehicle_offset_px(
    std::uintptr_t key, const tripoint_abs_ms &target_abs, bool is_player_vehicle );
point smooth_vehicle_offset_px_snapshot(
    std::uint64_t stable_id, const tripoint_abs_ms &prev_abs,
    const tripoint_abs_ms &target_abs, bool is_player_vehicle );
point smooth_vehicle_offset_px_exact(
    std::uint64_t stable_id, double prev_x, double prev_y,
    double target_x, double target_y, int target_z, bool is_player_vehicle );
double smooth_vehicle_angle_deg_exact(
    std::uint64_t stable_id, double prev_face_deg, double face_deg, bool is_player_vehicle );
bool smooth_entities_active();
void smooth_entities_snap_all();
void reset_smooth_entities();

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_SMOOTH_ENTITIES_H
