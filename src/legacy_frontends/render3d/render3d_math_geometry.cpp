#include "legacy_frontends/render3d/render3d_math_geometry.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#include "domains/systems/debug.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/render3d/render3d_context.h"

namespace render3d::detail
{

mat4 mat4_mul( const mat4 &a, const mat4 &b )
{
    mat4 r{};
    for( int col = 0; col < 4; ++col ) {
        for( int row = 0; row < 4; ++row ) {
            float s = 0.0f;
            for( int k = 0; k < 4; ++k ) {
                s += a.c[k * 4 + row] * b.c[col * 4 + k];
            }
            r.c[col * 4 + row] = s;
        }
    }
    return r;
}

// D3D/Vulkan-style depth [0,1]; SDL GPU compositing already maps NDC +Y up
// to the texture's top-left origin, so do NOT negate the Y scale here.
mat4 mat4_perspective( const float fov_y, const float aspect, const float zn, const float zf )
{
    const float f = 1.0f / std::tan( fov_y * 0.5f );
    mat4 r{};
    r.c[0] = f / aspect;
    r.c[5] = f;
    r.c[10] = zf / ( zn - zf );
    r.c[11] = -1.0f;
    r.c[14] = zn * zf / ( zn - zf );
    return r;
}

mat4 mat4_ortho( const float left, const float right, const float bottom, const float top,
                 const float zn, const float zf )
{
    mat4 r{};
    r.c[0] = 2.0f / ( right - left );
    r.c[5] = 2.0f / ( top - bottom );
    r.c[10] = 1.0f / ( zn - zf );
    r.c[12] = -( right + left ) / ( right - left );
    r.c[13] = -( top + bottom ) / ( top - bottom );
    r.c[14] = zn / ( zn - zf );
    r.c[15] = 1.0f;
    return r;
}


vec3 vec3_sub( const vec3 &a, const vec3 &b )
{
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

vec3 vec3_cross( const vec3 &a, const vec3 &b )
{
    return { a.y *b.z - a.z * b.y, a.z *b.x - a.x * b.z, a.x *b.y - a.y * b.x };
}

vec3 vec3_normalize( const vec3 &v )
{
    const float len = std::sqrt( v.x * v.x + v.y * v.y + v.z * v.z );
    return len > 0.0f ? vec3{ v.x / len, v.y / len, v.z / len } :
           vec3{ 0, 0, 1 };
}

float vec3_dot( const vec3 &a, const vec3 &b )
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

std::array<float, 4> mat4_transform( const mat4 &m, const vec3 &v )
{
    std::array<float, 4> out{};
    for( int row = 0; row < 4; ++row ) {
        out[row] = m.c[row] * v.x + m.c[4 + row] * v.y + m.c[8 + row] * v.z + m.c[12 + row];
    }
    return out;
}

mat4 mat4_lookat( const vec3 &eye, const vec3 &target, const vec3 &up )
{
    const vec3 f = vec3_normalize( vec3_sub( target, eye ) );
    // The map frame (x east, y south, z up) is left-handed relative to
    // physical space, so the physical screen-right is up x forward, not the
    // right-handed f x up, which would render the world mirrored. The camera
    // up vector is f x r in either convention.
    const vec3 r = vec3_normalize( vec3_cross( up, f ) );
    const vec3 u = vec3_normalize( vec3_cross( f, r ) );
    mat4 m{};
    m.c[0] = r.x;
    m.c[1] = u.x;
    m.c[2] = -f.x;
    m.c[4] = r.y;
    m.c[5] = u.y;
    m.c[6] = -f.y;
    m.c[8] = r.z;
    m.c[9] = u.z;
    m.c[10] = -f.z;
    m.c[12] = -vec3_dot( r, eye );
    m.c[13] = -vec3_dot( u, eye );
    m.c[14] = vec3_dot( f, eye );
    m.c[15] = 1.0f;
    return m;
}


view_frustum make_view_frustum( const mat4 &m )
{
    view_frustum out;
    const auto row = [&m]( const int r ) {
        return std::array<float, 4> { m.c[r], m.c[4 + r], m.c[8 + r], m.c[12 + r] };
    };
    const auto add = []( const std::array<float, 4> &a, const std::array<float, 4> &b,
    const float sign ) {
        return std::array<float, 4> { a[0] + sign *b[0], a[1] + sign *b[1],
                                      a[2] + sign *b[2], a[3] + sign *b[3]
                                    };
    };
    const std::array<float, 4> x = row( 0 );
    const std::array<float, 4> y = row( 1 );
    const std::array<float, 4> z = row( 2 );
    const std::array<float, 4> w = row( 3 );
    out.planes = {{
            add( w, x, 1.0f ), add( w, x, -1.0f ),
            add( w, y, 1.0f ), add( w, y, -1.0f ),
            z, add( w, z, -1.0f )
        }
    };
    for( std::array<float, 4> &p : out.planes ) {
        const float len = std::sqrt( p[0] * p[0] + p[1] * p[1] + p[2] * p[2] );
        if( len > 1e-8f ) {
            for( float &v : p ) {
                v /= len;
            }
        }
    }
    return out;
}

bool aabb_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max )
{
    for( const std::array<float, 4> &p : f.planes ) {
        // The positive vertex gives an AABB its best chance to be inside this
        // plane. If even that vertex is outside, the whole box is outside.
        const vec3 v{ p[0] >= 0.0f ? max.x : min.x,
                      p[1] >= 0.0f ? max.y : min.y,
                      p[2] >= 0.0f ? max.z : min.z };
        if( p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.0f ) {
            return false;
        }
    }
    return true;
}

bool aabb_fully_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max )
{
    for( const std::array<float, 4> &p : f.planes ) {
        // The negative vertex is the worst case. If it is inside, every other
        // corner is inside this plane too.
        const vec3 v{ p[0] >= 0.0f ? min.x : max.x,
                      p[1] >= 0.0f ? min.y : max.y,
                      p[2] >= 0.0f ? min.z : max.z };
        if( p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.0f ) {
            return false;
        }
    }
    return true;
}

// Generous bounds for every object a tile can emit: the largest current
// creature billboard is 9m wide, and vehicle/sheet art can spill across tiles.
// Conservative culling is preferable here to clipping an edge-case sprite.

bool bounds_in_frustum( const view_frustum &f, const float x0, const float y0,
                        const float x1, const float y1, const float wz )
{
    float zmin = wz - CULL_Z_BELOW;
    float zmax = wz + CULL_Z_ABOVE;
    if( terrain_height_enabled() &&
        g_terrain_height.center_z + std::lround( wz / LEVEL_HEIGHT ) >= 0 ) {
        zmin += g_terrain_height.min_z;
        zmax += g_terrain_height.max_z;
    }
    return aabb_in_frustum( f, { x0 - CULL_XY_MARGIN, y0 - CULL_XY_MARGIN, zmin },
    { x1 + CULL_XY_MARGIN, y1 + CULL_XY_MARGIN, zmax } );
}

bool bounds_fully_in_frustum( const view_frustum &f, const float x0, const float y0,
                              const float x1, const float y1, const float wz )
{
    float zmin = wz - CULL_Z_BELOW;
    float zmax = wz + CULL_Z_ABOVE;
    if( terrain_height_enabled() &&
        g_terrain_height.center_z + std::lround( wz / LEVEL_HEIGHT ) >= 0 ) {
        zmin += g_terrain_height.min_z;
        zmax += g_terrain_height.max_z;
    }
    return aabb_fully_in_frustum( f, { x0 - CULL_XY_MARGIN, y0 - CULL_XY_MARGIN, zmin },
    { x1 + CULL_XY_MARGIN, y1 + CULL_XY_MARGIN, zmax } );
}

bool bounds_in_frusta( const view_frustum &main, const view_frustum *casters,
                       const float x0, const float y0, const float x1, const float y1, const float wz )
{
    return bounds_in_frustum( main, x0, y0, x1, y1, wz ) ||
           ( casters && bounds_in_frustum( *casters, x0, y0, x1, y1, wz ) );
}

bool tile_in_frusta( const view_frustum &main, const view_frustum *casters, const point d,
                     const float wz )
{
    return bounds_in_frusta( main, casters, static_cast<float>( d.x ), static_cast<float>( d.y ),
                             static_cast<float>( d.x + 1 ), static_cast<float>( d.y + 1 ), wz );
}

// Unit cube, corner at origin, spanning [0,1]^3; 36 verts, pos(3f) + normal(3f).
const std::array<float, 36 * 6> &cube_vertices()
{
    static const std::array<float, 36 * 6> verts = [] {
        std::array<float, 36 * 6> v{};
        struct face_definition {
            vec3 origin;
            vec3 edge_1_end;
            vec3 edge_2_end;
            vec3 normal;
        };
        // face: origin corner, two edge endpoints, normal
        const std::array<face_definition, 6> faces = {{
                { {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, -1} }, // bottom (z-)
                { {0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {0, 0, 1} },  // top (z+)
                { {0, 0, 0}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0} }, // south (y-)
                { {0, 1, 0}, {1, 1, 0}, {0, 1, 1}, {0, 1, 0} },  // north (y+)
                { {0, 0, 0}, {0, 1, 0}, {0, 0, 1}, { -1, 0, 0} }, // west (x-)
                { {1, 0, 0}, {1, 1, 0}, {1, 0, 1}, {1, 0, 0} },  // east (x+)
            }
        };
        int i = 0;
        for( const face_definition &f : faces )
        {
            const vec3 o = f.origin;
            const vec3 e1{ f.edge_1_end.x - o.x, f.edge_1_end.y - o.y, f.edge_1_end.z - o.z };
            const vec3 e2{ f.edge_2_end.x - o.x, f.edge_2_end.y - o.y, f.edge_2_end.z - o.z };
            const vec3 n = f.normal;
            // two triangles: (o, o+e1, o+e1+e2) and (o, o+e1+e2, o+e2)
            const vec3 quad[6] = {
                o,
                { o.x + e1.x, o.y + e1.y, o.z + e1.z },
                { o.x + e1.x + e2.x, o.y + e1.y + e2.y, o.z + e1.z + e2.z },
                o,
                { o.x + e1.x + e2.x, o.y + e1.y + e2.y, o.z + e1.z + e2.z },
                { o.x + e2.x, o.y + e2.y, o.z + e2.z },
            };
            for( const vec3 &p : quad ) {
                v[i++] = p.x;
                v[i++] = p.y;
                v[i++] = p.z;
                v[i++] = n.x;
                v[i++] = n.y;
                v[i++] = n.z;
            }
        }
        return v;
    }();
    return verts;
}

// Two quads crossing the tile diagonally (X shape), for cutout sprites (trees,
// furniture). 12 verts, pos(3f) + uv(2f in a_aux.xy, third unused).
const std::array<float, 12 * 6> &xquad_vertices()
{
    static const std::array<float, 12 * 6> verts = {
        // quad A: diagonal (0,0)-(1,1); z=1 top has v=0 (sprite top)
        0, 0, 1,  0, 0, 0,
        1, 1, 1,  1, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 0, 1,  0, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 0, 0,  0, 1, 0,
        // quad B: diagonal (0,1)-(1,0)
        0, 1, 1,  0, 0, 0,
        1, 0, 1,  1, 0, 0,
        1, 0, 0,  1, 1, 0,
        0, 1, 1,  0, 0, 0,
        1, 0, 0,  1, 1, 0,
        0, 1, 0,  0, 1, 0,
    };
    return verts;
}

// Bottom-centered unit quad for yaw billboards (creatures, items):
// x in [-0.5, 0.5], y (up along cam_up) in [0, 1]. 6 verts, pos(3f) + uv(2f).
const std::array<float, 6 * 6> &quad_vertices()
{
    static const std::array<float, 6 * 6> verts = {
        -0.5f, 1, 0,  0, 0, 0,
            0.5f, 1, 0,  1, 0, 0,
            0.5f, 0, 0,  1, 1, 0,
            -0.5f, 1, 0,  0, 0, 0,
            0.5f, 0, 0,  1, 1, 0,
            -0.5f, 0, 0,  0, 1, 0,
        };
    return verts;
}

// Flat horizontal quad covering one tile (floor overlays and cutout floor
// tiles): x/y in [0,1] at z=0, uv = xy so sprite v+ runs south like 2D.
// No thickness and no side faces — a box overlay's sides sample the sprite's
// transparent rows and leave dark seams along every tile edge.
const std::array<float, 6 * 6> &flatquad_vertices()
{
    static const std::array<float, 6 * 6> verts = {
        0, 0, 0,  0, 0, 0,
        1, 0, 0,  1, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 0, 0,  0, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 1, 0,  0, 1, 0,
    };
    return verts;
}



std::vector<unsigned char> read_file_bytes( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    if( !in.is_open() ) {
        return {};
    }
    return { std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() };
}

SDL_GPUShader *load_shader( SDL_GPUDevice *device, const std::string &basename,
                            const SDL_GPUShaderStage stage, const unsigned int num_uniform_buffers,
                            const unsigned int num_samplers )
{
    const SDL_GPUShaderFormat available = SDL_GetGPUShaderFormats( device );
    if( available == SDL_GPU_SHADERFORMAT_INVALID ) {
        DebugLog( D_INFO, DC_ALL ) << "render3d: GPU device reports no shader formats";
        return nullptr;
    }
    for( const shader_format_artifact &candidate : SUPPORTED_FORMATS ) {
        if( ( available & candidate.sdl_flag ) == 0 ) {
            continue;
        }
        const std::string path = ( PATH_INFO::datadir() + "shaders/" + basename ) + candidate.suffix;
        const std::vector<unsigned char> bytes = read_file_bytes( path );
        if( bytes.empty() ) {
            continue;
        }
        SDL_GPUShaderCreateInfo info{};
        info.code_size = bytes.size();
        info.code = bytes.data();
        info.entrypoint = nullptr;
        info.format = candidate.sdl_flag;
        info.stage = stage;
        info.num_samplers = num_samplers;
        info.num_storage_textures = 0;
        info.num_storage_buffers = 0;
        info.num_uniform_buffers = num_uniform_buffers;
        SDL_GPUShader *raw = SDL_CreateGPUShader( device, &info );
        if( !raw ) {
            DebugLog( D_ERROR, DC_ALL ) << "render3d: SDL_CreateGPUShader failed for " << path <<
                                        ": " << SDL_GetError();
        }
        return raw;
    }
    DebugLog( D_INFO, DC_ALL ) << "render3d: no shipped artifact for " << basename <<
                               " matches device formats";
    return nullptr;
}



} // namespace render3d::detail

#endif // TILES
