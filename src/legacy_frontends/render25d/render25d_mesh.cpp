#include "legacy_frontends/render25d/render25d_mesh.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <exception>
#include <fstream>
#include <string>
#include <vector>

#include <SDL3_image/SDL_image.h>

#include "domains/systems/debug.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/render25d/render25d_gpu.h"

namespace render25d
{
namespace
{

constexpr std::uint32_t GLB_MAGIC = 0x46546C67u;
constexpr std::uint32_t GLB_CHUNK_JSON = 0x4E4F534Au;
constexpr std::uint32_t GLB_CHUNK_BIN = 0x004E4942u;

constexpr std::array<const char *, MESH_COUNT> MESH_FILENAMES = {{
        nullptr,
        "f_locker.glb",
        "f_bench.glb",
        "f_table.glb",
        "f_chair.glb",
        "f_trashcan.glb",
        "f_console.glb",
        "f_fridge.glb",
        "f_bookcase.glb",
        "f_bulletin.glb",
        "f_cupboard.glb",
        "f_rack.glb",
        "f_counter.glb",
        "f_crate.glb",
        "f_sink.glb",
        "f_cardboard_box.glb",
        "f_sofa.glb",
        "f_oven.glb",
        "f_bed.glb",
        "f_toilet.glb",
        "f_washer.glb",
        "f_dumpster.glb",
        "f_desk.glb",
    }
};

using mat4_f = std::array<float, 16>;

bool has_substr( const std::string_view s, const std::string_view n ) noexcept
{
    return s.find( n ) != std::string_view::npos;
}

mat4_f mat4_identity() noexcept
{
    mat4_f m{};
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    return m;
}

mat4_f mat4_mul( const mat4_f &a, const mat4_f &b ) noexcept
{
    mat4_f out{};
    for( int c = 0; c < 4; ++c ) {
        for( int r = 0; r < 4; ++r ) {
            float sum = 0.0f;
            for( int k = 0; k < 4; ++k ) {
                sum += a[k * 4 + r] * b[c * 4 + k];
            }
            out[c * 4 + r] = sum;
        }
    }
    return out;
}

std::array<float, 3> xform_pt( const mat4_f &m, const std::array<float, 3> &p ) noexcept
{
    return {
        m[0] *p[0] + m[4] *p[1] + m[8] *p[2] + m[12],
        m[1] *p[0] + m[5] *p[1] + m[9] *p[2] + m[13],
        m[2] *p[0] + m[6] *p[1] + m[10] *p[2] + m[14]
    };
}

std::array<float, 3> xform_dir( const mat4_f &m, const std::array<float, 3> &d ) noexcept
{
    const float rx = m[0] * d[0] + m[4] * d[1] + m[8] * d[2];
    const float ry = m[1] * d[0] + m[5] * d[1] + m[9] * d[2];
    const float rz = m[2] * d[0] + m[6] * d[1] + m[10] * d[2];
    const float len = std::sqrt( rx * rx + ry * ry + rz * rz );
    if( len < 1.0e-5f ) {
        return { 0.0f, 1.0f, 0.0f };
    }
    return { rx / len, ry / len, rz / len };
}

std::uint32_t read_u32_le( const std::uint8_t *p ) noexcept
{
    return static_cast<std::uint32_t>( p[0] ) |
           ( static_cast<std::uint32_t>( p[1] ) << 8 ) |
           ( static_cast<std::uint32_t>( p[2] ) << 16 ) |
           ( static_cast<std::uint32_t>( p[3] ) << 24 );
}

std::uint16_t read_u16_le( const std::uint8_t *p ) noexcept
{
    return static_cast<std::uint16_t>( p[0] ) |
           static_cast<std::uint16_t>( static_cast<std::uint16_t>( p[1] ) << 8 );
}

float read_f32_le( const std::uint8_t *p ) noexcept
{
    float v = 0.0f;
    std::memcpy( &v, p, sizeof( float ) );
    return v;
}

struct glb_view {
    const std::uint8_t *bin = nullptr;
    std::size_t bin_size = 0;
    JsonObject root;
};

struct accessor_view {
    const std::uint8_t *ptr = nullptr;
    std::size_t count = 0;
    std::size_t stride = 0;
    int component_type = 0;
    std::string type;
};

bool get_accessor( const glb_view &gv, const int acc_idx, accessor_view &out )
{
    if( acc_idx < 0 || !gv.root.has_array( "accessors" ) ||
        !gv.root.has_array( "bufferViews" ) ) {
        return false;
    }
    JsonArray accs = gv.root.get_array( "accessors" );
    JsonArray bvs = gv.root.get_array( "bufferViews" );
    if( static_cast<std::size_t>( acc_idx ) >= accs.size() ) {
        return false;
    }
    JsonObject acc = accs.get_object( acc_idx );
    acc.allow_omitted_members();
    const int bv_idx = acc.get_int( "bufferView", -1 );
    if( bv_idx < 0 || static_cast<std::size_t>( bv_idx ) >= bvs.size() ) {
        return false;
    }
    JsonObject bv = bvs.get_object( bv_idx );
    bv.allow_omitted_members();
    const std::size_t bv_off = static_cast<std::size_t>( bv.get_int( "byteOffset", 0 ) );
    const std::size_t acc_off = static_cast<std::size_t>( acc.get_int( "byteOffset", 0 ) );
    const std::size_t total_off = bv_off + acc_off;
    if( total_off >= gv.bin_size ) {
        return false;
    }
    out.ptr = gv.bin + total_off;
    out.count = static_cast<std::size_t>( acc.get_int( "count", 0 ) );
    out.component_type = acc.get_int( "componentType", 0 );
    out.type = acc.get_string( "type", "" );
    out.stride = static_cast<std::size_t>( bv.get_int( "byteStride", 0 ) );
    if( out.stride == 0 ) {
        const std::size_t comp_sz = ( out.component_type == 5126 || out.component_type == 5125 ) ? 4 : 2;
        const std::size_t num_comp = ( out.type == "VEC3" ) ? 3 : ( out.type == "VEC2" ? 2 : 1 );
        out.stride = comp_sz * num_comp;
    }
    return true;
}

mat4_f node_local_matrix( const JsonObject &node )
{
    if( node.has_array( "matrix" ) ) {
        JsonArray arr = node.get_array( "matrix" );
        mat4_f m = mat4_identity();
        for( std::size_t i = 0; i < std::min<std::size_t>( arr.size(), 16 ); ++i ) {
            m[i] = static_cast<float>( arr.get_float( i ) );
        }
        return m;
    }
    std::array<float, 3> t{ 0.0f, 0.0f, 0.0f };
    std::array<float, 4> q{ 0.0f, 0.0f, 0.0f, 1.0f };
    std::array<float, 3> s{ 1.0f, 1.0f, 1.0f };
    if( node.has_array( "translation" ) ) {
        JsonArray a = node.get_array( "translation" );
        for( int i = 0; i < 3 && i < static_cast<int>( a.size() ); ++i ) {
            t[i] = static_cast<float>( a.get_float( i ) );
        }
    }
    if( node.has_array( "rotation" ) ) {
        JsonArray a = node.get_array( "rotation" );
        for( int i = 0; i < 4 && i < static_cast<int>( a.size() ); ++i ) {
            q[i] = static_cast<float>( a.get_float( i ) );
        }
    }
    if( node.has_array( "scale" ) ) {
        JsonArray a = node.get_array( "scale" );
        for( int i = 0; i < 3 && i < static_cast<int>( a.size() ); ++i ) {
            s[i] = static_cast<float>( a.get_float( i ) );
        }
    }
    const float xx = q[0] * q[0], yy = q[1] * q[1], zz = q[2] * q[2];
    const float xy = q[0] * q[1], xz = q[0] * q[2], yz = q[1] * q[2];
    const float wx = q[3] * q[0], wy = q[3] * q[1], wz = q[3] * q[2];
    mat4_f m{};
    m[0] = ( 1.0f - 2.0f * ( yy + zz ) ) * s[0];
    m[1] = ( 2.0f * ( xy + wz ) ) * s[0];
    m[2] = ( 2.0f * ( xz - wy ) ) * s[0];
    m[4] = ( 2.0f * ( xy - wz ) ) * s[1];
    m[5] = ( 1.0f - 2.0f * ( xx + zz ) ) * s[1];
    m[6] = ( 2.0f * ( yz + wx ) ) * s[1];
    m[8] = ( 2.0f * ( xz + wy ) ) * s[2];
    m[9] = ( 2.0f * ( yz - wx ) ) * s[2];
    m[10] = ( 1.0f - 2.0f * ( xx + yy ) ) * s[2];
    m[12] = t[0];
    m[13] = t[1];
    m[14] = t[2];
    m[15] = 1.0f;
    return m;
}

void append_mesh_primitives( const glb_view &gv, const int mesh_idx, const mat4_f &world_m,
                             std::vector<mesh_vertex_3d> &verts,
                             std::vector<Uint32> &indices )
{
    if( mesh_idx < 0 || !gv.root.has_array( "meshes" ) ) {
        return;
    }
    JsonArray meshes = gv.root.get_array( "meshes" );
    if( static_cast<std::size_t>( mesh_idx ) >= meshes.size() ) {
        return;
    }
    JsonObject mesh = meshes.get_object( mesh_idx );
    mesh.allow_omitted_members();
    if( !mesh.has_array( "primitives" ) ) {
        return;
    }
    JsonArray prims = mesh.get_array( "primitives" );
    for( std::size_t pi = 0; pi < prims.size(); ++pi ) {
        JsonObject prim = prims.get_object( pi );
        prim.allow_omitted_members();
        if( !prim.has_object( "attributes" ) ) {
            continue;
        }
        JsonObject attrs = prim.get_object( "attributes" );
        attrs.allow_omitted_members();
        accessor_view pos_acc{};
        if( !get_accessor( gv, attrs.get_int( "POSITION", -1 ), pos_acc ) ||
            pos_acc.count == 0 ) {
            continue;
        }
        accessor_view norm_acc{};
        const bool has_norm = get_accessor( gv, attrs.get_int( "NORMAL", -1 ), norm_acc );
        accessor_view uv_acc{};
        const bool has_uv = get_accessor( gv, attrs.get_int( "TEXCOORD_0", -1 ), uv_acc );

        const Uint32 base_v = static_cast<Uint32>( verts.size() );
        verts.reserve( verts.size() + pos_acc.count );
        for( std::size_t i = 0; i < pos_acc.count; ++i ) {
            const std::uint8_t *pp = pos_acc.ptr + i * pos_acc.stride;
            const auto wp = xform_pt( world_m, {
                read_f32_le( pp ), read_f32_le( pp + 4 ), read_f32_le( pp + 8 )
            } );
            std::array<float, 3> wn{ 0.0f, 1.0f, 0.0f };
            if( has_norm && i < norm_acc.count ) {
                const std::uint8_t *np = norm_acc.ptr + i * norm_acc.stride;
                wn = xform_dir( world_m, {
                    read_f32_le( np ), read_f32_le( np + 4 ), read_f32_le( np + 8 )
                } );
            }
            float u = 0.0f, v = 0.0f;
            if( has_uv && i < uv_acc.count ) {
                const std::uint8_t *up = uv_acc.ptr + i * uv_acc.stride;
                u = read_f32_le( up );
                v = read_f32_le( up + 4 );
            }
            verts.push_back( { { wp[0], wp[1], wp[2] }, { wn[0], wn[1], wn[2] }, { u, v } } );
        }

        accessor_view idx_acc{};
        if( prim.has_member( "indices" ) && get_accessor( gv, prim.get_int( "indices", -1 ), idx_acc ) ) {
            indices.reserve( indices.size() + idx_acc.count );
            for( std::size_t i = 0; i < idx_acc.count; ++i ) {
                const std::uint8_t *ip = idx_acc.ptr + i * idx_acc.stride;
                const Uint32 idx = ( idx_acc.component_type == 5125 ) ? read_u32_le( ip )
                                   : static_cast<Uint32>( read_u16_le( ip ) );
                indices.push_back( base_v + idx );
            }
        } else {
            for( std::size_t i = 0; i < pos_acc.count; ++i ) {
                indices.push_back( base_v + static_cast<Uint32>( i ) );
            }
        }
    }
}

void walk_node( const glb_view &gv, const int node_idx, const mat4_f &parent_m,
                std::vector<mesh_vertex_3d> &verts, std::vector<Uint32> &indices )
{
    if( node_idx < 0 || !gv.root.has_array( "nodes" ) ) {
        return;
    }
    JsonArray nodes = gv.root.get_array( "nodes" );
    if( static_cast<std::size_t>( node_idx ) >= nodes.size() ) {
        return;
    }
    JsonObject node = nodes.get_object( node_idx );
    node.allow_omitted_members();
    const mat4_f world_m = mat4_mul( parent_m, node_local_matrix( node ) );
    if( node.has_member( "mesh" ) ) {
        append_mesh_primitives( gv, node.get_int( "mesh", -1 ), world_m, verts, indices );
    }
    if( node.has_array( "children" ) ) {
        JsonArray kids = node.get_array( "children" );
        for( std::size_t i = 0; i < kids.size(); ++i ) {
            walk_node( gv, kids.get_int( i ), world_m, verts, indices );
        }
    }
}

SDL_GPUTexture *upload_embedded_texture( SDL_GPUDevice *device, const glb_view &gv,
        const int tex_idx )
{
    if( !device || tex_idx < 0 || !gv.root.has_array( "textures" ) ||
        !gv.root.has_array( "images" ) || !gv.root.has_array( "bufferViews" ) ) {
        return nullptr;
    }
    JsonArray textures = gv.root.get_array( "textures" );
    JsonArray images = gv.root.get_array( "images" );
    JsonArray bvs = gv.root.get_array( "bufferViews" );
    if( static_cast<std::size_t>( tex_idx ) >= textures.size() ) {
        return nullptr;
    }
    JsonObject tex_obj = textures.get_object( tex_idx );
    tex_obj.allow_omitted_members();
    const int img_idx = tex_obj.get_int( "source", -1 );
    if( img_idx < 0 || static_cast<std::size_t>( img_idx ) >= images.size() ) {
        return nullptr;
    }
    JsonObject img_obj = images.get_object( img_idx );
    img_obj.allow_omitted_members();
    const int bv_idx = img_obj.get_int( "bufferView", -1 );
    if( bv_idx < 0 || static_cast<std::size_t>( bv_idx ) >= bvs.size() ) {
        return nullptr;
    }
    JsonObject bv = bvs.get_object( bv_idx );
    bv.allow_omitted_members();
    const std::size_t off = static_cast<std::size_t>( bv.get_int( "byteOffset", 0 ) );
    const std::size_t len = static_cast<std::size_t>( bv.get_int( "byteLength", 0 ) );
    if( len == 0 || off + len > gv.bin_size ) {
        return nullptr;
    }
    SDL_IOStream *io = SDL_IOFromConstMem( gv.bin + off, len );
    SDL_Surface *raw = io ? IMG_Load_IO( io, true ) : nullptr;
    if( !raw ) {
        return nullptr;
    }
    SDL_Surface *conv = SDL_ConvertSurface( raw, SDL_PIXELFORMAT_ABGR8888 );
    SDL_DestroySurface( raw );
    if( !conv || conv->w <= 0 || conv->h <= 0 ) {
        if( conv ) {
            SDL_DestroySurface( conv );
        }
        return nullptr;
    }

    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = static_cast<Uint32>( conv->w );
    ci.height = static_cast<Uint32>( conv->h );
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *tex = SDL_CreateGPUTexture( device, &ci );

    const Uint32 row_bytes = static_cast<Uint32>( conv->w * 4 );
    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = row_bytes * static_cast<Uint32>( conv->h );
    SDL_GPUTransferBuffer *tb = tex ? SDL_CreateGPUTransferBuffer( device, &tbi ) : nullptr;
    void *mapped = tb ? SDL_MapGPUTransferBuffer( device, tb, false ) : nullptr;
    if( !tex || !tb || !mapped ) {
        if( tb ) {
            SDL_ReleaseGPUTransferBuffer( device, tb );
        }
        if( tex ) {
            SDL_ReleaseGPUTexture( device, tex );
        }
        SDL_DestroySurface( conv );
        return nullptr;
    }
    auto *dst_b = static_cast<std::uint8_t *>( mapped );
    const auto *src_b = static_cast<const std::uint8_t *>( conv->pixels );
    for( int y = 0; y < conv->h; ++y ) {
        std::memcpy( dst_b + static_cast<std::size_t>( y ) * row_bytes,
                     src_b + static_cast<std::size_t>( y ) * conv->pitch,
                     row_bytes );
    }
    SDL_UnmapGPUTransferBuffer( device, tb );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    SDL_GPUCopyPass *copy = cmd ? SDL_BeginGPUCopyPass( cmd ) : nullptr;
    if( cmd && copy ) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = tb;
        src.pixels_per_row = static_cast<Uint32>( conv->w );
        src.rows_per_layer = static_cast<Uint32>( conv->h );
        SDL_GPUTextureRegion dst{};
        dst.texture = tex;
        dst.w = static_cast<Uint32>( conv->w );
        dst.h = static_cast<Uint32>( conv->h );
        dst.d = 1;
        SDL_UploadToGPUTexture( copy, &src, &dst, false );
        SDL_EndGPUCopyPass( copy );
        SDL_SubmitGPUCommandBuffer( cmd );
    } else {
        if( cmd ) {
            SDL_CancelGPUCommandBuffer( cmd );
        }
        SDL_ReleaseGPUTexture( device, tex );
        tex = nullptr;
    }
    SDL_ReleaseGPUTransferBuffer( device, tb );
    SDL_DestroySurface( conv );
    return tex;
}

bool upload_mesh_buffers( SDL_GPUDevice *device,
                          const std::vector<mesh_vertex_3d> &verts,
                          const std::vector<Uint32> &indices,
                          detail::gpu_mesh_asset &out )
{
    const Uint32 vb_bytes = static_cast<Uint32>( verts.size() * sizeof( mesh_vertex_3d ) );
    const Uint32 ib_bytes = static_cast<Uint32>( indices.size() * sizeof( Uint32 ) );

    SDL_GPUBufferCreateInfo vbi{};
    vbi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vbi.size = vb_bytes;
    SDL_GPUBufferCreateInfo ibi{};
    ibi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    ibi.size = ib_bytes;
    out.vb = SDL_CreateGPUBuffer( device, &vbi );
    out.ib = SDL_CreateGPUBuffer( device, &ibi );

    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = vb_bytes + ib_bytes;
    SDL_GPUTransferBuffer *tb = ( out.vb && out.ib )
                                ? SDL_CreateGPUTransferBuffer( device, &tbi ) : nullptr;
    void *mapped = tb ? SDL_MapGPUTransferBuffer( device, tb, false ) : nullptr;
    if( !out.vb || !out.ib || !tb || !mapped ) {
        if( tb ) {
            SDL_ReleaseGPUTransferBuffer( device, tb );
        }
        return false;
    }
    std::memcpy( mapped, verts.data(), vb_bytes );
    std::memcpy( static_cast<std::uint8_t *>( mapped ) + vb_bytes, indices.data(), ib_bytes );
    SDL_UnmapGPUTransferBuffer( device, tb );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    SDL_GPUCopyPass *copy = cmd ? SDL_BeginGPUCopyPass( cmd ) : nullptr;
    if( !cmd || !copy ) {
        if( cmd ) {
            SDL_CancelGPUCommandBuffer( cmd );
        }
        SDL_ReleaseGPUTransferBuffer( device, tb );
        return false;
    }
    SDL_GPUTransferBufferLocation vsrc{ tb, 0 };
    SDL_GPUBufferRegion vdst{ out.vb, 0, vb_bytes };
    SDL_UploadToGPUBuffer( copy, &vsrc, &vdst, false );
    SDL_GPUTransferBufferLocation isrc{ tb, vb_bytes };
    SDL_GPUBufferRegion idst{ out.ib, 0, ib_bytes };
    SDL_UploadToGPUBuffer( copy, &isrc, &idst, false );
    SDL_EndGPUCopyPass( copy );
    SDL_SubmitGPUCommandBuffer( cmd );
    SDL_ReleaseGPUTransferBuffer( device, tb );
    out.index_count = static_cast<Uint32>( indices.size() );
    return true;
}

SDL_GPUTexture *create_1x1_orm( SDL_GPUDevice *device )
{
    static constexpr std::array<std::uint8_t, 4> px{ 255, 160, 0, 255 };
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = 1;
    ci.height = 1;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *tex = SDL_CreateGPUTexture( device, &ci );
    SDL_GPUTransferBufferCreateInfo tbi{ SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, 4, 0 };
    SDL_GPUTransferBuffer *tb = tex ? SDL_CreateGPUTransferBuffer( device, &tbi ) : nullptr;
    void *mapped = tb ? SDL_MapGPUTransferBuffer( device, tb, false ) : nullptr;
    if( !tex || !tb || !mapped ) {
        if( tb ) {
            SDL_ReleaseGPUTransferBuffer( device, tb );
        }
        if( tex ) {
            SDL_ReleaseGPUTexture( device, tex );
        }
        return nullptr;
    }
    std::memcpy( mapped, px.data(), 4 );
    SDL_UnmapGPUTransferBuffer( device, tb );
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    SDL_GPUCopyPass *copy = cmd ? SDL_BeginGPUCopyPass( cmd ) : nullptr;
    if( cmd && copy ) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = tb;
        src.pixels_per_row = 1;
        src.rows_per_layer = 1;
        SDL_GPUTextureRegion dst{};
        dst.texture = tex;
        dst.w = 1;
        dst.h = 1;
        dst.d = 1;
        SDL_UploadToGPUTexture( copy, &src, &dst, false );
        SDL_EndGPUCopyPass( copy );
        SDL_SubmitGPUCommandBuffer( cmd );
    } else if( cmd ) {
        SDL_CancelGPUCommandBuffer( cmd );
    }
    SDL_ReleaseGPUTransferBuffer( device, tb );
    return tex;
}

bool ensure_mesh_inst_capacity( detail::context_25d &ctx, const std::size_t count )
{
    auto &ml = ctx.meshes;
    if( count == 0 || ( ml.inst_vb && ml.inst_tb && count <= ml.inst_capacity ) ) {
        return true;
    }
    const std::size_t next_cap = std::max<std::size_t>( count * 2, 128 );
    const Uint32 bytes = static_cast<Uint32>( next_cap * sizeof( mesh_instance_3d ) );
    if( ml.inst_vb ) {
        SDL_ReleaseGPUBuffer( ctx.device, ml.inst_vb );
        ml.inst_vb = nullptr;
    }
    if( ml.inst_tb ) {
        SDL_ReleaseGPUTransferBuffer( ctx.device, ml.inst_tb );
        ml.inst_tb = nullptr;
    }
    SDL_GPUBufferCreateInfo bi{};
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bi.size = bytes;
    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = bytes;
    ml.inst_vb = SDL_CreateGPUBuffer( ctx.device, &bi );
    ml.inst_tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    ml.inst_capacity = ( ml.inst_vb && ml.inst_tb ) ? next_cap : 0;
    return ml.inst_capacity > 0;
}

mesh_match_result resolve_shelter_mesh( const std::string_view sprite_id ) noexcept
{
    if( has_substr( sprite_id, "locker" ) ) {
        return { MESH_LOCKER, false };
    }
    if( has_substr( sprite_id, "bench" ) ) {
        return { MESH_BENCH, false };
    }
    if( has_substr( sprite_id, "table" ) &&
        !has_substr( sprite_id, "pool_table" ) &&
        !has_substr( sprite_id, "air_hockey" ) ) {
        return { MESH_TABLE, false };
    }
    if( has_substr( sprite_id, "chair" ) ) {
        return { MESH_CHAIR, false };
    }
    if( has_substr( sprite_id, "trashcan" ) || has_substr( sprite_id, "trash_can" ) ) {
        return { MESH_TRASHCAN, false };
    }
    if( has_substr( sprite_id, "console" ) || has_substr( sprite_id, "terminal" ) ||
        has_substr( sprite_id, "computer" ) ) {
        return { MESH_CONSOLE, has_substr( sprite_id, "broken" ) };
    }
    if( has_substr( sprite_id, "fridge" ) || has_substr( sprite_id, "freezer" ) ) {
        return { MESH_FRIDGE, false };
    }
    if( has_substr( sprite_id, "bookcase" ) || has_substr( sprite_id, "bookshelf" ) ) {
        return { MESH_BOOKCASE, false };
    }
    if( has_substr( sprite_id, "bulletin" ) ) {
        return { MESH_BULLETIN, false };
    }
    if( has_substr( sprite_id, "cupboard" ) || has_substr( sprite_id, "cabinet" ) ||
        has_substr( sprite_id, "dresser" ) ) {
        return { MESH_CUPBOARD, false };
    }
    return {};
}

mesh_match_result resolve_house_mesh( const std::string_view sprite_id ) noexcept
{
    const bool is_other_rack = has_substr( sprite_id, "coat" ) || has_substr( sprite_id, "gun" ) ||
                               has_substr( sprite_id, "wine" ) || has_substr( sprite_id, "clothes" );
    if( ( has_substr( sprite_id, "rack" ) && !is_other_rack ) ||
        has_substr( sprite_id, "utility_shelf" ) ||
        ( has_substr( sprite_id, "shelf" ) && !has_substr( sprite_id, "bookshelf" ) ) ) {
        return { MESH_RACK, false };
    }
    if( has_substr( sprite_id, "counter" ) ) {
        return { MESH_COUNTER, false };
    }
    if( has_substr( sprite_id, "desk" ) ) {
        return { MESH_DESK, false };
    }
    if( has_substr( sprite_id, "crate" ) ) {
        return { MESH_CRATE, false };
    }
    if( has_substr( sprite_id, "cardboard_box" ) ) {
        return { MESH_CARDBOARD_BOX, false };
    }
    if( has_substr( sprite_id, "sink" ) ) {
        return { MESH_SINK, false };
    }
    if( has_substr( sprite_id, "sofa" ) || has_substr( sprite_id, "couch" ) ) {
        return { MESH_SOFA, false };
    }
    if( has_substr( sprite_id, "oven" ) || has_substr( sprite_id, "stove" ) ) {
        return { MESH_OVEN, false };
    }
    if( has_substr( sprite_id, "bed" ) &&
        !has_substr( sprite_id, "flowerbed" ) &&
        !has_substr( sprite_id, "garden" ) ) {
        return { MESH_BED, false };
    }
    if( has_substr( sprite_id, "toilet" ) ) {
        return { MESH_TOILET, false };
    }
    if( has_substr( sprite_id, "washer" ) || has_substr( sprite_id, "dryer" ) ) {
        return { MESH_WASHER, false };
    }
    if( has_substr( sprite_id, "dumpster" ) ) {
        return { MESH_DUMPSTER, false };
    }
    return {};
}

} // namespace

mesh_match_result resolve_mesh_id( const TILE_CATEGORY category,
                                   const std::string_view sprite_id,
                                   const bool is_fg,
                                   const bool /*is_memory*/ ) noexcept
{
    if( category != TILE_CATEGORY::FURNITURE || !is_fg ) {
        return {};
    }
    const mesh_match_result shelter = resolve_shelter_mesh( sprite_id );
    if( shelter.id != MESH_NONE ) {
        return shelter;
    }
    return resolve_house_mesh( sprite_id );
}

namespace detail
{

bool ensure_mesh_pipelines( context_25d &ctx )
{
    auto &ml = ctx.meshes;
    if( ml.mrt_pipeline && ml.shadow_pipeline && ml.fallback_orm ) {
        return true;
    }
    if( !ml.fallback_orm ) {
        ml.fallback_orm = create_1x1_orm( ctx.device );
    }
    SDL_GPUShader *mvs = load_shader( ctx.device, "r25d_mesh.vert",
                                      SDL_GPU_SHADERSTAGE_VERTEX, 1, 0 );
    SDL_GPUShader *mfs = load_shader( ctx.device, "r25d_mesh.frag",
                                      SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 3 );
    SDL_GPUShader *svs = load_shader( ctx.device, "r25d_mesh_shadow.vert",
                                      SDL_GPU_SHADERSTAGE_VERTEX, 1, 0 );
    SDL_GPUShader *sfs = load_shader( ctx.device, "r25d_shadow.frag",
                                      SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1 );
    if( !mvs || !mfs || !svs || !sfs || !ml.fallback_orm ) {
        if( mvs ) {
            SDL_ReleaseGPUShader( ctx.device, mvs );
        }
        if( mfs ) {
            SDL_ReleaseGPUShader( ctx.device, mfs );
        }
        if( svs ) {
            SDL_ReleaseGPUShader( ctx.device, svs );
        }
        if( sfs ) {
            SDL_ReleaseGPUShader( ctx.device, sfs );
        }
        return false;
    }

    SDL_GPUVertexBufferDescription vbs[2]{};
    vbs[0] = { 0, sizeof( mesh_vertex_3d ), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0 };
    vbs[1] = { 1, sizeof( mesh_instance_3d ), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0 };

    SDL_GPUVertexAttribute attrs[6]{};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0 };
    attrs[1] = { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12 };
    attrs[2] = { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 24 };
    attrs[3] = { 3, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 };
    attrs[4] = { 4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 };
    attrs[5] = { 5, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32 };

    SDL_GPUColorTargetDescription rt[4]{};
    rt[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[1].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[2].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    rt[3].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = mvs;
    pi.fragment_shader = mfs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.vertex_input_state = { vbs, 2, attrs, 6 };
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    pi.target_info.color_target_descriptions = rt;
    pi.target_info.num_color_targets = 4;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;
    ml.mrt_pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &pi );

    SDL_GPUGraphicsPipelineCreateInfo spi{};
    spi.vertex_shader = svs;
    spi.fragment_shader = sfs;
    spi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    spi.vertex_input_state = { vbs, 2, attrs, 6 };
    spi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    spi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    spi.depth_stencil_state.enable_depth_test = true;
    spi.depth_stencil_state.enable_depth_write = true;
    spi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    spi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    spi.target_info.has_depth_stencil_target = true;
    ml.shadow_pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &spi );

    SDL_ReleaseGPUShader( ctx.device, mvs );
    SDL_ReleaseGPUShader( ctx.device, mfs );
    SDL_ReleaseGPUShader( ctx.device, svs );
    SDL_ReleaseGPUShader( ctx.device, sfs );
    if( !ml.mrt_pipeline || !ml.shadow_pipeline ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: mesh pipeline failed: " << SDL_GetError();
        return false;
    }
    return true;
}

bool ensure_mesh_loaded( context_25d &ctx, const std::uint16_t mesh_id )
{
    if( mesh_id == MESH_NONE || mesh_id >= MESH_COUNT || !ctx.meshes.mrt_pipeline ) {
        return false;
    }
    gpu_mesh_asset &asset = ctx.meshes.assets[mesh_id];
    if( asset.load_attempted ) {
        return asset.valid;
    }
    asset.load_attempted = true;

    const char *fname = MESH_FILENAMES[mesh_id];
    std::string path = PATH_INFO::datadir() + "models_3d/" + fname;
    std::ifstream in( path, std::ios::binary | std::ios::ate );
    if( !in ) {
        path = std::string( "data/models_3d/" ) + fname;
        in.open( path, std::ios::binary | std::ios::ate );
    }
    if( !in ) {
        return false;
    }
    const std::streamsize fsize = in.tellg();
    if( fsize < 20 ) {
        return false;
    }
    std::vector<std::uint8_t> bytes( static_cast<std::size_t>( fsize ) );
    in.seekg( 0 );
    in.read( reinterpret_cast<char *>( bytes.data() ), fsize );

    if( read_u32_le( bytes.data() ) != GLB_MAGIC || read_u32_le( bytes.data() + 4 ) != 2u ) {
        return false;
    }
    std::string json_str;
    const std::uint8_t *bin_ptr = nullptr;
    std::size_t bin_len = 0;
    std::size_t off = 12;
    while( off + 8 <= bytes.size() ) {
        const std::uint32_t clen = read_u32_le( bytes.data() + off );
        const std::uint32_t ctype = read_u32_le( bytes.data() + off + 4 );
        off += 8;
        if( off + clen > bytes.size() ) {
            break;
        }
        if( ctype == GLB_CHUNK_JSON ) {
            json_str.assign( reinterpret_cast<const char *>( bytes.data() + off ), clen );
        } else if( ctype == GLB_CHUNK_BIN ) {
            bin_ptr = bytes.data() + off;
            bin_len = clen;
        }
        off += clen;
    }
    if( json_str.empty() || !bin_ptr ) {
        return false;
    }

    try {
        JsonValue parsed = json_loader::from_string( json_str );
        glb_view gv{ bin_ptr, bin_len, parsed.get_object() };
        gv.root.allow_omitted_members();

        std::vector<mesh_vertex_3d> verts;
        std::vector<Uint32> indices;
        const int scene_idx = gv.root.get_int( "scene", 0 );
        if( gv.root.has_array( "scenes" ) ) {
            JsonArray scenes = gv.root.get_array( "scenes" );
            if( static_cast<std::size_t>( scene_idx ) < scenes.size() ) {
                JsonObject sc = scenes.get_object( scene_idx );
                sc.allow_omitted_members();
                if( sc.has_array( "nodes" ) ) {
                    JsonArray root_nodes = sc.get_array( "nodes" );
                    for( std::size_t i = 0; i < root_nodes.size(); ++i ) {
                        walk_node( gv, root_nodes.get_int( i ), mat4_identity(), verts, indices );
                    }
                }
            }
        }
        if( verts.empty() || indices.empty() ||
            !upload_mesh_buffers( ctx.device, verts, indices, asset ) ) {
            return false;
        }

        if( gv.root.has_array( "materials" ) && gv.root.get_array( "materials" ).size() > 0 ) {
            JsonObject mat = gv.root.get_array( "materials" ).get_object( 0 );
            mat.allow_omitted_members();
            if( mat.has_object( "pbrMetallicRoughness" ) ) {
                JsonObject pbr = mat.get_object( "pbrMetallicRoughness" );
                pbr.allow_omitted_members();
                if( pbr.has_object( "baseColorTexture" ) ) {
                    JsonObject bct = pbr.get_object( "baseColorTexture" );
                    bct.allow_omitted_members();
                    asset.albedo_tex = upload_embedded_texture(
                                           ctx.device, gv, bct.get_int( "index", -1 ) );
                }
                if( pbr.has_object( "metallicRoughnessTexture" ) ) {
                    JsonObject mrt = pbr.get_object( "metallicRoughnessTexture" );
                    mrt.allow_omitted_members();
                    asset.orm_tex = upload_embedded_texture(
                                        ctx.device, gv, mrt.get_int( "index", -1 ) );
                }
            }
            if( mat.has_object( "emissiveTexture" ) ) {
                JsonObject emt = mat.get_object( "emissiveTexture" );
                emt.allow_omitted_members();
                asset.emissive_tex = upload_embedded_texture(
                                         ctx.device, gv, emt.get_int( "index", -1 ) );
            }
        }
    } catch( const std::exception &e ) {
        DebugLog( D_WARNING, DC_ALL ) << "render25d: GLB JSON error in " << path << ": "
                                      << e.what();
        return false;
    }
    asset.valid = ( asset.albedo_tex != nullptr );
    if( !asset.valid ) {
        DebugLog( D_WARNING, DC_ALL ) << "render25d: GLB missing albedo texture: " << path;
    }
    return asset.valid;
}

bool upload_mesh_instances( context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                            const std::vector<mesh_instance_3d> &instances )
{
    if( instances.empty() ) {
        return true;
    }
    if( !ensure_mesh_inst_capacity( ctx, instances.size() ) ) {
        return false;
    }
    const Uint32 bytes = static_cast<Uint32>( instances.size() * sizeof( mesh_instance_3d ) );
    void *mapped = SDL_MapGPUTransferBuffer( ctx.device, ctx.meshes.inst_tb, true );
    if( !mapped ) {
        return false;
    }
    std::memcpy( mapped, instances.data(), bytes );
    SDL_UnmapGPUTransferBuffer( ctx.device, ctx.meshes.inst_tb );

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        return false;
    }
    SDL_GPUTransferBufferLocation src{ ctx.meshes.inst_tb, 0 };
    SDL_GPUBufferRegion dst{ ctx.meshes.inst_vb, 0, bytes };
    SDL_UploadToGPUBuffer( copy, &src, &dst, true );
    SDL_EndGPUCopyPass( copy );
    return true;
}

void draw_mesh_shadow_pass( SDL_GPURenderPass *pass, context_25d &ctx,
                            const std::vector<mesh_batch_3d> &batches )
{
    if( batches.empty() || !ctx.meshes.shadow_pipeline || !ctx.meshes.inst_vb ) {
        return;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.meshes.shadow_pipeline );
    for( const mesh_batch_3d &b : batches ) {
        const gpu_mesh_asset &a = ctx.meshes.assets[b.id];
        if( !a.valid ) {
            continue;
        }
        SDL_GPUBufferBinding vbs[2]{ { a.vb, 0 }, { ctx.meshes.inst_vb, 0 } };
        SDL_GPUBufferBinding ib{ a.ib, 0 };
        SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );
        SDL_BindGPUIndexBuffer( pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT );
        SDL_GPUTextureSamplerBinding bind{ a.albedo_tex, ctx.linear_sampler };
        SDL_BindGPUFragmentSamplers( pass, 0, &bind, 1 );
        SDL_DrawGPUIndexedPrimitives( pass, a.index_count, b.count, 0, 0, b.first );
    }
}

void draw_mesh_mrt_pass( SDL_GPURenderPass *pass, context_25d &ctx,
                         const std::vector<mesh_batch_3d> &batches )
{
    if( batches.empty() || !ctx.meshes.mrt_pipeline || !ctx.meshes.inst_vb ) {
        return;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.meshes.mrt_pipeline );
    for( const mesh_batch_3d &b : batches ) {
        const gpu_mesh_asset &a = ctx.meshes.assets[b.id];
        if( !a.valid ) {
            continue;
        }
        SDL_GPUBufferBinding vbs[2]{ { a.vb, 0 }, { ctx.meshes.inst_vb, 0 } };
        SDL_GPUBufferBinding ib{ a.ib, 0 };
        SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );
        SDL_BindGPUIndexBuffer( pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT );
        const SDL_GPUTextureSamplerBinding binds[3] = {
            { a.albedo_tex, ctx.linear_sampler },
            { a.emissive_tex ? a.emissive_tex : ctx.fallback_emissive, ctx.linear_sampler },
            { a.orm_tex ? a.orm_tex : ctx.meshes.fallback_orm, ctx.linear_sampler }
        };
        SDL_BindGPUFragmentSamplers( pass, 0, binds, 3 );
        SDL_DrawGPUIndexedPrimitives( pass, a.index_count, b.count, 0, 0, b.first );
    }
}

void release_mesh_library( context_25d &ctx )
{
    mesh_library &ml = ctx.meshes;
    for( gpu_mesh_asset &a : ml.assets ) {
        if( a.vb ) {
            SDL_ReleaseGPUBuffer( ctx.device, a.vb );
        }
        if( a.ib ) {
            SDL_ReleaseGPUBuffer( ctx.device, a.ib );
        }
        if( a.albedo_tex ) {
            SDL_ReleaseGPUTexture( ctx.device, a.albedo_tex );
        }
        if( a.emissive_tex ) {
            SDL_ReleaseGPUTexture( ctx.device, a.emissive_tex );
        }
        if( a.orm_tex ) {
            SDL_ReleaseGPUTexture( ctx.device, a.orm_tex );
        }
        a = gpu_mesh_asset{};
    }
    if( ml.mrt_pipeline ) {
        SDL_ReleaseGPUGraphicsPipeline( ctx.device, ml.mrt_pipeline );
    }
    if( ml.shadow_pipeline ) {
        SDL_ReleaseGPUGraphicsPipeline( ctx.device, ml.shadow_pipeline );
    }
    if( ml.inst_vb ) {
        SDL_ReleaseGPUBuffer( ctx.device, ml.inst_vb );
    }
    if( ml.inst_tb ) {
        SDL_ReleaseGPUTransferBuffer( ctx.device, ml.inst_tb );
    }
    if( ml.fallback_orm ) {
        SDL_ReleaseGPUTexture( ctx.device, ml.fallback_orm );
    }
    ml = mesh_library{};
}

} // namespace detail
} // namespace render25d

#endif // TILES
