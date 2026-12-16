#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_TERRAIN_HEIGHT_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_TERRAIN_HEIGHT_H

#if defined(TILES)

#include "legacy_frontends/render3d/render3d_context.h"

class map;

namespace render3d::detail
{

bool terrain_grid_material_differs( const float *content, const float *mirror );
void terrain_grid_begin_frame( const point_abs_ms &origin );
float sample_terrain_height( float x, float y );
float terrain_flat_height_at_grid( int x, int y );
float terrain_grade_height_offset( const graded_surface &grade );
float terrain_display_height( const point_abs_ms &position );
const float *terrain_grid_material( int tx, int ty );
float terrain_grid_center_height( int tx, int ty );
float sample_terrain_transport_height( float x, float y );
float terrain_grid_surface_height( int tx, int ty, float world_x, float world_y );
float terrain_picking_flat_height( int tx, int ty );
float sample_terrain_picking_height( int tx, int ty, float local_x, float local_y,
                                     bool first_triangle );
float terrain_height_offset( const tripoint_abs_ms &position, const graded_surface *grade );
float terrain_height_offset( map &here, const tripoint_bub_ms &position );
const graded_surface *terrain_grade_at( map &here, const tripoint_bub_ms &position );
void prepare_terrain_height( map &here, const tripoint_bub_ms &center );
bool upload_terrain_height( SDL_GPUCommandBuffer *cmd, frame_slot &slot );
void bind_terrain_height_vertex( SDL_GPURenderPass *pass, frame_slot &slot );
std::vector<Uint32> &terrain_grid_bucket_for( SDL_Texture *atlas );
void commit_grid_cell( Uint32 cell, SDL_Texture *atlas, bool first_push );
void register_grid_ground_height( int dx, int dy, const graded_surface *grade,
                                  bool transport = false, float water_depth = 0.0f );
void push_grid_ground( int dx, int dy, const sprite_info &spr,
                       float r, float g, float b, int rota4 = 0,
                       bool ghost = false, float saturation = 1.0f,
                       bool memory = false, bool lod = false,
                       const std::array<float, 4> &emission = {}, bool water = false,
                       const graded_surface *grade = nullptr, bool transport = false,
                       float water_depth = 0.0f );
float terrain_grid_water_depth( int x, int y );
float sample_terrain_water_depth( float x, float y );
float terrain_grid_corner_height( int x, int y, int corner_x, int corner_y );
void build_terrain_cliffs();

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_TERRAIN_HEIGHT_H
