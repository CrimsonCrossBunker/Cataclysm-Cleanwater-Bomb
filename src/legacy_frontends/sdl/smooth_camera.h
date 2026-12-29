#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_SMOOTH_CAMERA_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_SMOOTH_CAMERA_H

#include <cstdint>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"

struct smooth_camera_frame_info {
    int64_t now_ms = 0;
    int64_t dt_ms = 0;
    bool pan_active = false;
    double cam_dx = 0.0;
    double cam_dy = 0.0;
    double total_cam_dx = 0.0;
    double total_cam_dy = 0.0;
    point pan_px;
    point motion_pan_px;
};

struct smooth_zoom_step {
    double scale = 16.0;
    double start_scale = 16.0;
    int target_scale = 16;
    bool animating = false;
    bool just_finished = false;
    double progress = 1.0;
};

int next_smooth_zoom_in( int current );
int next_smooth_zoom_out( int current );

void smooth_terrain_zoom_set_target( int target_scale, bool snap );
bool smooth_terrain_zoom_initialized();
double smooth_terrain_zoom_current();
smooth_zoom_step advance_smooth_terrain_zoom( int base_tile_w, int base_tile_h, int pixelscale );
point compute_smooth_terrain_zoom_center_offset(
    const smooth_zoom_step &step, const point &cur_center_px, const point &final_center_px,
    const point *anchor_init_px = nullptr );
point advance_smooth_terrain_pan(
    const tripoint_abs_ms &target_abs, int tile_w, int tile_h, bool iso );
point advance_smooth_terrain_pan_exact(
    const tripoint_abs_ms &center_abs, double subtile_dx, double subtile_dy,
    int tile_w, int tile_h, bool iso );

void smooth_overmap_zoom_set_target( int target_scale, bool snap );
bool smooth_overmap_zoom_initialized();
double smooth_overmap_zoom_current();
smooth_zoom_step advance_smooth_overmap_zoom( int base_tile_w, int base_tile_h, int pixelscale );
point compute_smooth_overmap_zoom_center_offset(
    const smooth_zoom_step &step, const point &cur_center_px, const point &final_center_px );
point advance_smooth_overmap_pan(
    const tripoint_abs_omt &target_omt, int tile_w, int tile_h );

bool smooth_terrain_camera_active();
bool smooth_overmap_camera_active();
smooth_camera_frame_info smooth_terrain_last_frame_info();
void snap_smooth_terrain_camera();
void reset_smooth_terrain_camera();
void reset_smooth_overmap_camera( bool reset_zoom = false );
void compute_camera_overscan_pad(
    const point &op_shift, int tile_w, int tile_h, bool iso,
    bool smooth_enabled, int max_pad, point &out_min_pad, point &out_max_pad );

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_SMOOTH_CAMERA_H
