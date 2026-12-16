#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SUBTILE_PICKING_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SUBTILE_PICKING_H

#if defined(TILES)

#include <optional>
#include <utility>

#include "domains/vehicles/vpart_position.h"
#include "legacy_frontends/render3d/render3d_context.h"

class cata_tiles;
class vehicle;

namespace render3d::detail
{

float creature_size_scale( creature_size size );
std::optional<std::pair<float, float>> raycast_map_pos( const point &logical_pixel );
std::optional<tripoint_bub_ms> tile_at_pixel( const point &logical_pixel );
std::optional<std::pair<tripoint_bub_ms, point>> subtile_at_pixel( const point &logical_pixel );
std::optional<sprite_info> gather_subtile_vehicle_skin(
    cata_tiles *tiles, const vehicle &veh, const optional_vpart_position &ovp,
    const tripoint_bub_ms &p, int dx, int dy, float wz, bool ghost,
    float shade, float saturation, int &count );
void note_mouse_look_impl( float dx, float dy );
void note_mouse_wheel_impl( float ticks );
void toggle_same_level_only_impl();
void toggle_cursor_dither_impl();
void note_mouse_position_impl( const point &logical_pixel );
bool mouse_captured_impl();
std::optional<tripoint_bub_ms> screen_to_tile_impl( const point &logical_pixel );
std::optional<std::pair<tripoint_bub_ms, point>> screen_to_subtile_impl(
            const point &logical_pixel );
void push_cursor_impl( const tripoint_bub_ms &p, bool highlight, std::optional<point> subtile );
bool camera_screen_to_map_delta_impl( int &dx, int &dy );
bool camera_map_to_screen_delta_impl( int &dx, int &dy );
void sync_mouse_capture_impl( SDL_Renderer *renderer, bool want );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SUBTILE_PICKING_H
