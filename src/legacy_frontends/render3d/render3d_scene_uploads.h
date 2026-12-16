#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SCENE_UPLOADS_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SCENE_UPLOADS_H

#if defined(TILES)

#include <string>
#include <vector>

#include "legacy_frontends/render3d/render3d_context.h"

class map;

namespace render3d::detail
{

int compass_index( const point_rel_ms &d );
int camera_forward_octant();
void write_status( const std::string &msg );
bool profiling_enabled();
Uint64 profile_ticks( bool enabled );
double profile_ms( Uint64 begin, Uint64 end );
void publish_profile( const frame_profile &frame );
bool upload_terrain_grid( SDL_GPUCommandBuffer *cmd, frame_slot &slot,
                          const std::vector<Uint32> &indices );
void reset_frame_tracking();
void poll_frame_slots();
int begin_frame_slot();
bool wait_for_frame_slot( int index );
void drain_frame_slots();
bool composite_latest_frame( SDL_Renderer *renderer, const SDL_FRect &dest );
bool upload_scene_light( SDL_GPUCommandBuffer *cmd, frame_slot &slot, map &here );
void refresh_weather_mask( map &here, int center_z, Uint64 now_ticks );
bool upload_weather_mask( SDL_GPUCommandBuffer *cmd, frame_slot &slot, map &here,
                          int center_z, Uint64 now_ticks );
bool build_glyph_atlas( SDL_Renderer *renderer );
bool build_compass_atlas( SDL_Renderer *renderer );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SCENE_UPLOADS_H
