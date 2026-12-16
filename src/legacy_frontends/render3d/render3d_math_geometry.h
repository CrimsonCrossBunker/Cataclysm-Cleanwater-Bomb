#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_MATH_GEOMETRY_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_MATH_GEOMETRY_H

#if defined(TILES)

#include <array>
#include <string>
#include <vector>

#include "legacy_frontends/render3d/render3d_internal.h"

namespace render3d::detail
{

mat4 mat4_mul( const mat4 &a, const mat4 &b );
mat4 mat4_perspective( float fov_y, float aspect, float zn, float zf );
mat4 mat4_ortho( float left, float right, float bottom, float top, float zn, float zf );
vec3 vec3_sub( const vec3 &a, const vec3 &b );
vec3 vec3_cross( const vec3 &a, const vec3 &b );
vec3 vec3_normalize( const vec3 &v );
float vec3_dot( const vec3 &a, const vec3 &b );
std::array<float, 4> mat4_transform( const mat4 &m, const vec3 &v );
mat4 mat4_lookat( const vec3 &eye, const vec3 &target, const vec3 &up );
view_frustum make_view_frustum( const mat4 &m );
bool aabb_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max );
bool aabb_fully_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max );
bool bounds_in_frustum( const view_frustum &f, float x0, float y0, float x1, float y1,
                        float wz );
bool bounds_fully_in_frustum( const view_frustum &f, float x0, float y0, float x1, float y1,
                              float wz );
bool bounds_in_frusta( const view_frustum &primary, const view_frustum *secondary,
                       float x0, float y0, float x1, float y1, float wz );
bool tile_in_frusta( const view_frustum &main, const view_frustum *casters,
                     point d, float wz );
const std::array<float, 36 * 6> &cube_vertices();
const std::array<float, 12 * 6> &xquad_vertices();
const std::array<float, 6 * 6> &quad_vertices();
const std::array<float, 6 * 6> &flatquad_vertices();
std::vector<unsigned char> read_file_bytes( const std::string &path );
SDL_GPUShader *load_shader( SDL_GPUDevice *device, const std::string &basename,
                            SDL_GPUShaderStage stage, unsigned int num_uniform_buffers,
                            unsigned int num_samplers = 0 );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_MATH_GEOMETRY_H
