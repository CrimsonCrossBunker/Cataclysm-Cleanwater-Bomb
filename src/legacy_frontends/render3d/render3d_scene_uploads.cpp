#include "legacy_frontends/render3d/render3d_scene_uploads.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

#include <SDL3_ttf/SDL_ttf.h>

#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/systems/debug.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/sdl/font_loader.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/render3d/render3d_terrain_height.h"

namespace render3d::detail
{

int compass_index( const point_rel_ms &d )
{
    for( int i = 0; i < 8; ++i ) {
        if( d == compass8[i] ) {
            return i;
        }
    }
    return -1;
}

// Compass octant of the camera's ground-plane forward direction, i.e. the map
// direction the top of the screen points at. f = (cos yaw, sin yaw) is the
// horizontal part of the view direction (eye -> target); bearing is measured
// clockwise from north, as the compass table is.
int camera_forward_octant()
{
    const float bearing = std::atan2( std::cos( g_yaw ), -std::sin( g_yaw ) );
    int k = static_cast<int>( std::lround( bearing / ( 3.14159265f / 4.0f ) ) ) % 8;
    return k < 0 ? k + 8 : k;
}

// P0 scaffolding: Release builds filter out D_INFO, so probe results go to a
// status file in the config dir for headless diagnosis.
void write_status( const std::string &msg )
{
    // append: keep the whole probe/draw trail for headless diagnosis
    const cata_path path = PATH_INFO::config_dir_path() / "render3d_status.txt";
    std::ofstream out( std::filesystem::path( path ), std::ios::app );
    out << msg << "\n";
}

bool profiling_enabled()
{
    static const bool enabled = std::getenv( "CATA_RENDER3D_PROFILE" ) != nullptr;
    return enabled;
}

Uint64 profile_ticks( const bool enabled )
{
    return enabled ? SDL_GetPerformanceCounter() : 0;
}

double profile_ms( const Uint64 begin, const Uint64 end )
{
    return static_cast<double>( end - begin ) * 1000.0 /
           static_cast<double>( SDL_GetPerformanceFrequency() );
}


void publish_profile( const frame_profile &frame )
{
    if( !profiling_enabled() ) {
        return;
    }
    static frame_profile total;
    static int frames = 0;
    total.add( frame );
    ++frames;
    if( frames < 120 ) {
        return;
    }
    const int sample_count = frames;
    const auto avg = [sample_count]( const auto value ) {
        return static_cast<double>( value ) / sample_count;
    };
    std::ostringstream out;
    out.precision( 3 );
    out << std::fixed
        << "profile 120f: total=" << avg( total.total_ms )
        << "ms memory=" << avg( total.memory_ms )
        << " gather=" << avg( total.gather_ms )
        << " assembly=" << avg( total.assembly_ms )
        << " upload=" << avg( total.upload_ms )
        << " record=" << avg( total.record_ms )
        << " wait=" << avg( total.wait_ms )
        << " composite=" << avg( total.composite_ms )
        << " grid=" << avg( total.grid_ms )
        << " | tiles=" << avg( total.main_tiles )
        << " coarse_skip=" << avg( total.coarse_tiles )
        << " frustum_skip=" << avg( total.frustum_tiles )
        << " skipped_sm=" << avg( total.skipped_submaps )
        << " skipped_z=" << avg( total.skipped_levels )
        << " creatures=" << avg( total.creature_positions )
        << " skipped_submit=" << avg( total.skipped_submissions )
        << " sprite_hits=" << avg( total.sprite_cache_hits )
        << " orientation_hits=" << avg( total.orientation_cache_hits )
        << " instances=" << avg( total.instances )
        << " segments=" << avg( total.segments )
        << " upload_KiB=" << avg( total.upload_bytes ) / 1024.0
        << " | far=" << avg( total.far_ms )
        << "ms far_cols=" << avg( total.far_columns )
        << " far_sm=" << avg( total.far_submaps )
        << " far_tiles=" << avg( total.far_tiles )
        << " far_los=" << avg( total.far_los_calls )
        << " far_los_hits=" << avg( total.far_los_hits )
        << " far_instances=" << avg( total.far_instances )
        << " far_source=" << avg( total.far_source_ms )
        << "ms far_queue=" << avg( total.far_pending )
        << " far_cache=" << avg( total.far_cache_size )
        << " far_omt=" << total.far_omt << "/" << sample_count
        << " far_omt_ms=" << avg( total.far_omt_ms )
        << " far_omt_max=" << total.far_omt_max_ms
        << "ms far_disk=" << total.far_disk << "/" << sample_count
        << " far_block_gen=" << avg( total.far_block_gen )
        << " far_block_evict=" << total.far_block_evict << "/" << sample_count
        << " far_block_skip=" << avg( total.far_block_skip )
        << " far_sidecar=" << total.far_sidecar << "/" << sample_count
        << " far_sidecar_write=" << total.far_sidecar_write << "/" << sample_count
        << " far_idle=" << avg( total.far_idle_ms )
        << "ms far_max=" << total.far_max_ms
        << "ms total_max=" << total.total_max_ms
        << "ms"
        << " | height_build=" << avg( total.height_build_ms )
        << "ms height_rebuilds=" << avg( total.height_rebuilds )
        << " height_upload_KiB=" << avg( total.height_upload_bytes ) / 1024.0
        << " height_instances=" << avg( total.height_instances )
        << " grid_indices=" << avg( total.grid_indices )
        << " grid_upload_KiB=" << avg( total.grid_upload_bytes ) / 1024.0;
    write_status( out.str() );
    total = frame_profile{};
    frames = 0;
}

// The bilinear surface inside one overmap tile is a pure function of that


namespace
{

struct grid_run {
    Uint32 first;
    Uint32 count;
};

bool ensure_terrain_grid_buffers( frame_slot &slot, const std::vector<Uint32> &indices )
{
    const bool has_indices = !indices.empty();
    if( !slot.terrain_grid_material_tex ) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = TERRAIN_HEIGHT_SIZE * 5;
        ci.height = TERRAIN_HEIGHT_SIZE;
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        slot.terrain_grid_material_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
    }
    if( !slot.terrain_grid_material_tb ) {
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = TERRAIN_GRID_MATERIAL_BYTES;
        slot.terrain_grid_material_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &ti );
    }
    const size_t index_bytes = indices.size() * sizeof( Uint32 );
    if( index_bytes > slot.terrain_grid_ib_size ) {
        if( slot.terrain_grid_ib ) {
            SDL_ReleaseGPUBuffer( g_ctx.device, slot.terrain_grid_ib );
            slot.terrain_grid_ib = nullptr;
            slot.terrain_grid_ib_size = 0;
        }
        size_t new_size = 64 * 1024;
        while( new_size < index_bytes ) {
            new_size *= 2;
        }
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        bi.size = static_cast<Uint32>( new_size );
        slot.terrain_grid_ib = SDL_CreateGPUBuffer( g_ctx.device, &bi );
        slot.terrain_grid_ib_size = slot.terrain_grid_ib ? new_size : 0;
    }
    if( index_bytes > slot.terrain_grid_index_tb_size ) {
        if( slot.terrain_grid_index_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
            slot.terrain_grid_index_tb = nullptr;
            slot.terrain_grid_index_tb_size = 0;
        }
        size_t new_size = 64 * 1024;
        while( new_size < index_bytes ) {
            new_size *= 2;
        }
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = static_cast<Uint32>( new_size );
        slot.terrain_grid_index_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &ti );
        slot.terrain_grid_index_tb_size = slot.terrain_grid_index_tb ? new_size : 0;
    }
    return slot.terrain_grid_material_tex && slot.terrain_grid_material_tb &&
           ( !has_indices || ( slot.terrain_grid_ib && slot.terrain_grid_index_tb ) );
}

size_t stage_terrain_grid_materials( frame_slot &slot, char *material, const bool resync,
                                     const int width, const int height,
                                     std::vector<grid_run> &runs )
{
    size_t material_bytes = 0;
    if( resync ) {
        for( int y = 0; y < height; ++y ) {
            const size_t floats = ( static_cast<size_t>( g_terrain_grid.min_y + y ) * TERRAIN_HEIGHT_SIZE +
                                    g_terrain_grid.min_x ) * TERRAIN_GRID_MATERIAL_FLOATS;
            const size_t bytes = static_cast<size_t>( width ) * TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
            std::memcpy( material + floats * sizeof( float ), g_terrain_grid.materials.data() + floats, bytes );
            material_bytes += bytes;
        }
        return material_bytes;
    }
    std::vector<Uint32> &pending = slot.terrain_grid_pending;
    std::sort( pending.begin(), pending.end() );
    pending.erase( std::unique( pending.begin(), pending.end() ), pending.end() );
    for( size_t i = 0; i < pending.size(); ) {
        size_t j = i + 1;
        while( j < pending.size() && pending[j] == pending[j - 1] + 1 ) {
            ++j;
        }
        const size_t floats = static_cast<size_t>( pending[i] ) * TERRAIN_GRID_MATERIAL_FLOATS;
        const size_t bytes = ( j - i ) * TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
        std::memcpy( material + floats * sizeof( float ), g_terrain_grid.materials.data() + floats, bytes );
        material_bytes += bytes;
        runs.push_back( { pending[i], static_cast<Uint32>( j - i ) } );
        i = j;
    }
    return material_bytes;
}

void submit_terrain_grid_copies( SDL_GPUCopyPass *copy, frame_slot &slot, const bool resync,
                                 const int width, const int height,
                                 const std::vector<grid_run> &runs,
                                 const bool upload_indices, const size_t index_bytes )
{
    if( resync ) {
        const size_t material_offset = ( static_cast<size_t>( g_terrain_grid.min_y ) * TERRAIN_HEIGHT_SIZE +
                                         g_terrain_grid.min_x ) * TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
        SDL_GPUTextureTransferInfo material_src{};
        material_src.transfer_buffer = slot.terrain_grid_material_tb;
        material_src.offset = static_cast<Uint32>( material_offset );
        material_src.pixels_per_row = TERRAIN_HEIGHT_SIZE * 5;
        material_src.rows_per_layer = TERRAIN_HEIGHT_SIZE;
        SDL_GPUTextureRegion material_dst{};
        material_dst.texture = slot.terrain_grid_material_tex;
        material_dst.x = g_terrain_grid.min_x * 5;
        material_dst.y = g_terrain_grid.min_y;
        material_dst.w = width * 5;
        material_dst.h = height;
        material_dst.d = 1;
        SDL_UploadToGPUTexture( copy, &material_src, &material_dst, false );
    } else {
        for( const grid_run &run : runs ) {
            SDL_GPUTextureTransferInfo run_src{};
            run_src.transfer_buffer = slot.terrain_grid_material_tb;
            run_src.offset = static_cast<Uint32>( static_cast<size_t>( run.first ) *
                                                  TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float ) );
            run_src.pixels_per_row = run.count * 5;
            run_src.rows_per_layer = 1;
            SDL_GPUTextureRegion run_dst{};
            run_dst.texture = slot.terrain_grid_material_tex;
            run_dst.x = run.first % static_cast<Uint32>( TERRAIN_HEIGHT_SIZE ) * 5;
            run_dst.y = run.first / static_cast<Uint32>( TERRAIN_HEIGHT_SIZE );
            run_dst.w = run.count * 5;
            run_dst.h = 1;
            run_dst.d = 1;
            SDL_UploadToGPUTexture( copy, &run_src, &run_dst, false );
        }
    }
    if( upload_indices ) {
        SDL_GPUTransferBufferLocation index_src{};
        index_src.transfer_buffer = slot.terrain_grid_index_tb;
        SDL_GPUBufferRegion index_dst{};
        index_dst.buffer = slot.terrain_grid_ib;
        index_dst.size = static_cast<Uint32>( index_bytes );
        SDL_UploadToGPUBuffer( copy, &index_src, &index_dst, false );
    }
}

} // namespace

bool upload_terrain_grid( SDL_GPUCommandBuffer *cmd, frame_slot &slot,
                          const std::vector<Uint32> &indices )
{
    if( g_terrain_grid.cells.empty() ) {
        return true;
    }
    if( !ensure_terrain_grid_buffers( slot, indices ) ) {
        return false;
    }
    const size_t index_bytes = indices.size() * sizeof( Uint32 );
    const bool resync = slot.terrain_grid_resync;
    const bool materials_changed = resync || !slot.terrain_grid_pending.empty();
    const bool upload_indices = !indices.empty() && slot.terrain_grid_set_hash != g_terrain_grid.hash;
    if( !materials_changed && !upload_indices ) {
        return true;
    }
    auto *material = materials_changed ? static_cast<char *>( SDL_MapGPUTransferBuffer( g_ctx.device,
                     slot.terrain_grid_material_tb, false ) ) : nullptr;
    auto *index_data = upload_indices ? static_cast<char *>( SDL_MapGPUTransferBuffer( g_ctx.device,
                       slot.terrain_grid_index_tb, false ) ) : nullptr;
    if( ( materials_changed && !material ) || ( upload_indices && !index_data ) ) {
        if( material ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
        }
        if( index_data ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
        }
        return false;
    }
    static std::vector<grid_run> runs;
    runs.clear();
    const int width = g_terrain_grid.max_x - g_terrain_grid.min_x + 1;
    const int height = g_terrain_grid.max_y - g_terrain_grid.min_y + 1;
    const size_t material_bytes = materials_changed ?
                                  stage_terrain_grid_materials( slot, material, resync, width, height, runs ) : 0;
    if( upload_indices ) {
        std::memcpy( index_data, indices.data(), index_bytes );
    }
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        if( material ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
        }
        if( index_data ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
        }
        return false;
    }
    submit_terrain_grid_copies( copy, slot, resync, width, height, runs, upload_indices, index_bytes );
    SDL_EndGPUCopyPass( copy );
    if( material ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
    }
    if( index_data ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
    }
    const std::vector<Uint32> &validated = resync ? g_terrain_grid.cells : slot.terrain_grid_pending;
    for( const Uint32 cell : validated ) {
        slot.terrain_grid_valid[cell] = 1;
    }
    slot.terrain_grid_pending.clear();
    slot.terrain_grid_resync = false;
    slot.terrain_grid_set_hash = g_terrain_grid.hash;
    g_profile.grid_upload_bytes += material_bytes + ( upload_indices ? index_bytes : 0 );
    return true;
}

void reset_frame_tracking()
{
    for( frame_slot &slot : g_ctx.slots ) {
        slot.state = frame_slot_state::empty;
        slot.serial = 0;
    }
    g_ctx.latest_ready = -1;
    g_ctx.latest_ready_serial = 0;
    // Keep serials monotonic across target reallocations: cached sprite lookups
    // use them to retain texture owners once per recording frame.
}

void poll_frame_slots()
{
    for( int i = 0; i < static_cast<int>( g_ctx.slots.size() ); ++i ) {
        frame_slot &slot = g_ctx.slots[i];
        if( slot.state != frame_slot_state::in_flight || !slot.fence ) {
            continue;
        }
        if( !SDL_QueryGPUFence( g_ctx.device, slot.fence ) ) {
            continue;
        }
        SDL_ReleaseGPUFence( g_ctx.device, slot.fence );
        slot.fence = nullptr;
        slot.texture_owners.clear();
        slot.state = frame_slot_state::ready;
        if( slot.serial >= g_ctx.latest_ready_serial ) {
            g_ctx.latest_ready = i;
            g_ctx.latest_ready_serial = slot.serial;
        }
    }
}

int begin_frame_slot()
{
    // Prefer a never-used/already-discarded slot, then an older completed one.
    // The newest completed slot stays intact for this frame's composite.
    for( int pass = 0; pass < 2; ++pass ) {
        for( int i = 0; i < static_cast<int>( g_ctx.slots.size() ); ++i ) {
            if( i == g_ctx.latest_ready ) {
                continue;
            }
            frame_slot &slot = g_ctx.slots[i];
            const bool available = pass == 0 ? slot.state == frame_slot_state::empty
                                   : slot.state == frame_slot_state::ready;
            if( available ) {
                slot.state = frame_slot_state::recording;
                slot.serial = g_ctx.next_serial++;
                return i;
            }
        }
    }
    return -1;
}

bool wait_for_frame_slot( const int index )
{
    if( index < 0 ) {
        return false;
    }
    frame_slot &slot = g_ctx.slots[index];
    if( slot.state != frame_slot_state::in_flight || !slot.fence ) {
        return slot.state == frame_slot_state::ready;
    }
    if( !SDL_WaitForGPUFences( g_ctx.device, true, &slot.fence, 1 ) ) {
        return false;
    }
    poll_frame_slots();
    return slot.state == frame_slot_state::ready;
}

void drain_frame_slots()
{
    if( g_ctx.device && !SDL_WaitForGPUIdle( g_ctx.device ) ) {
        write_status( "GPU idle wait failed during frame-slot drain: " +
                      std::string( SDL_GetError() ) );
    }
    for( frame_slot &slot : g_ctx.slots ) {
        slot.texture_owners.clear();
        if( slot.fence ) {
            SDL_ReleaseGPUFence( g_ctx.device, slot.fence );
            slot.fence = nullptr;
        }
    }
    g_recording_slot = nullptr;
    reset_frame_tracking();
}

bool composite_latest_frame( SDL_Renderer *renderer, const SDL_FRect &dest )
{
    if( g_ctx.latest_ready < 0 ) {
        return false;
    }
    frame_slot &slot = g_ctx.slots[g_ctx.latest_ready];
    if( slot.state != frame_slot_state::ready || !slot.color_tex_sdl ) {
        return false;
    }
    if( g_ctx.tilt_shift_state.is_valid() ) {
        if( !unbind_sprite_shader() ) {
            return false;
        }
        const std::array<float, 4> effect_params = {
            visual_effect_enabled( "RENDER3D_TILT_SHIFT" ) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f
        };
        if( !SDL_SetGPURenderStateFragmentUniforms( g_ctx.tilt_shift_state.get(), 0,
                effect_params.data(), effect_params.size() * sizeof( float ) ) ) {
            display_buffer_scope_signal_recovery_required();
            return false;
        }
        if( !SDL_SetGPURenderState( renderer, g_ctx.tilt_shift_state.get() ) ) {
            display_buffer_scope_signal_recovery_required();
            return false;
        }
        const bool rendered = SDL_RenderTexture( renderer, slot.color_tex_sdl, nullptr, &dest );
        if( !SDL_SetGPURenderState( renderer, nullptr ) ) {
            display_buffer_scope_signal_recovery_required();
            return false;
        }
        return rendered;
    }
    return SDL_RenderTexture( renderer, slot.color_tex_sdl, nullptr, &dest );
}


bool upload_scene_light( SDL_GPUCommandBuffer *cmd, frame_slot &slot, map &here )
{
    if( !slot.light_tex || !slot.light_tb ) {
        return false;
    }
    const bool tint = get_option<bool>( "COLORED_LIGHTING" );
    const float vision_threshold = here.get_visibility_variables_cache().vision_threshold;
    const int z_origin = here.z_origin();
    if( slot.light_tint != tint || slot.light_vision_threshold != vision_threshold ||
        slot.light_z_origin != z_origin ) {
        slot.light_generations.fill( std::numeric_limits<uint64_t>::max() );
        slot.light_tint = tint;
        slot.light_vision_threshold = vision_threshold;
        slot.light_z_origin = z_origin;
    }
    constexpr size_t layer_texels = static_cast<size_t>( MAPSIZE_X ) * MAPSIZE_Y;
    const size_t texture_texels = layer_texels * OVERMAP_LAYERS;
    if( g_light_pixels.size() != texture_texels ) {
        g_light_pixels.resize( texture_texels );
        g_light_generations.fill( std::numeric_limits<uint64_t>::max() );
    }
    static int g_light_z_origin = 0;
    if( g_light_tint != tint || g_light_vision_threshold != vision_threshold ||
        g_light_z_origin != z_origin ) {
        g_light_generations.fill( std::numeric_limits<uint64_t>::max() );
        g_light_tint = tint;
        g_light_vision_threshold = vision_threshold;
        g_light_z_origin = z_origin;
    }
    bool any_update = false;
    for( int z = here.min_z(); z <= here.max_z(); ++z ) {
        const level_cache &cache = here.get_cache_ref( z );
        any_update = any_update ||
                     slot.light_generations[here.layer_for_z( z )] != cache.lightmap_generation;
    }
    if( !any_update ) {
        return true;
    }
    auto *mapped = static_cast<std::byte *>( SDL_MapGPUTransferBuffer( g_ctx.device, slot.light_tb,
                   false ) );
    if( !mapped ) {
        return false;
    }
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.light_tb );
        return false;
    }
    const std::array<float, 3> white{ 1.0f, 1.0f, 1.0f };
    for( int z = here.min_z(); z <= here.max_z(); ++z ) {
        const int layer = here.layer_for_z( z );
        const level_cache &cache = here.get_cache_ref( z );
        if( slot.light_generations[layer] == cache.lightmap_generation ) {
            continue;
        }
        smooth_lighting::lightmap_texel *pixels = g_light_pixels.data() + layer * layer_texels;
        if( g_light_generations[layer] != cache.lightmap_generation ) {
            for( int y = 0; y < MAPSIZE_Y; ++y ) {
                for( int x = 0; x < MAPSIZE_X; ++x ) {
                    std::array<float, 3> hue = tint && cache.has_colored_lights
                                               ? smooth_lighting::illumination_hue( cache.light_color_cache[x][y],
                                                       cache.lm[x][y].max() )
                                               : white;
                    const float scalar_light = cache.lm[x][y].max();
                    // The light map already contains smooth source falloff.  Upload
                    // that energy instead of forcing every texel to full brightness;
                    // visibility and map memory remain independent display gates.
                    const float light = smooth_lighting::light_above_threshold(
                                            scalar_light, vision_threshold );
                    if( tint && hue == white && cache.natural_light_level_cache < LIGHT_AMBIENT_LIT ) {
                        // Uncolored artificial sources get a restrained tungsten
                        // warmth.  Natural night fill stays cool, and explicitly
                        // colored lights keep their authored hue.
                        const float natural = cache.outside_cache[x][y]
                                              ? cache.natural_light_level_cache : LIGHT_AMBIENT_LOW;
                        const float artificial = std::max( 0.0f, scalar_light - natural );
                        const float warmth = std::clamp( 1.6f * artificial / LIGHT_AMBIENT_LIT,
                                                         0.0f, 1.0f );
                        hue[1] = 1.0f - 0.20f * warmth;
                        hue[2] = 1.0f - 0.38f * warmth;
                    }
                    const bool barrier = cache.transparency_cache[x][y] <= LIGHT_TRANSPARENCY_SOLID;
                    pixels[x + y * MAPSIZE_X] = smooth_lighting::encode_light_texel( { light, true }, hue,
                                                barrier );
                }
            }
            g_light_generations[layer] = cache.lightmap_generation;
        }
        const size_t offset = static_cast<size_t>( layer ) * LIGHT_LAYER_BYTES;
        std::memcpy( mapped + offset, pixels, LIGHT_LAYER_BYTES );
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = slot.light_tb;
        src.offset = static_cast<Uint32>( offset );
        src.pixels_per_row = MAPSIZE_X;
        src.rows_per_layer = MAPSIZE_Y;
        SDL_GPUTextureRegion dst{};
        dst.texture = slot.light_tex;
        dst.y = layer * MAPSIZE_Y;
        dst.w = MAPSIZE_X;
        dst.h = MAPSIZE_Y;
        dst.d = 1;
        SDL_UploadToGPUTexture( copy, &src, &dst, false );
        slot.light_generations[layer] = cache.lightmap_generation;
    }
    SDL_EndGPUCopyPass( copy );
    SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.light_tb );
    return true;
}

static void rebuild_weather_mask_layer( map &here, const int center_z, const int layer )
{
    const int z = center_z + layer - WEATHER_MASK_LAYERS / 2;
    uint8_t *out = g_weather_mask.pixels.data() + layer * MAPSIZE_X * MAPSIZE_Y;
    for( int y = 0; y < MAPSIZE_Y; ++y ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            const tripoint_bub_ms p( x, y, z );
            const bool exposed = here.inbounds( p ) && !ccb::domains::maps::is_roofed( here, p );
            out[y * MAPSIZE_X + x] = exposed ? 255 : 0;
        }
    }
}

void refresh_weather_mask( map &here, const int center_z, const Uint64 now_ticks )
{
    const bool rebuild_all = g_weather_mask.pixels.empty() ||
                             g_weather_mask.center_z != center_z;
    if( rebuild_all ) {
        g_weather_mask.pixels.resize( WEATHER_MASK_BYTES );
        for( int layer = 0; layer < WEATHER_MASK_LAYERS; ++layer ) {
            rebuild_weather_mask_layer( here, center_z, layer );
        }
        g_weather_mask.center_z = center_z;
        g_weather_mask.refreshed.fill( now_ticks );
        g_weather_mask.next_layer = 0;
        ++g_weather_mask.revision;
        return;
    }

    const int layer = g_weather_mask.next_layer;
    g_weather_mask.next_layer = ( layer + 1 ) % WEATHER_MASK_LAYERS;
    if( now_ticks - g_weather_mask.refreshed[layer] < 250 ) {
        return;
    }
    rebuild_weather_mask_layer( here, center_z, layer );
    g_weather_mask.refreshed[layer] = now_ticks;
    ++g_weather_mask.revision;
}

bool upload_weather_mask( SDL_GPUCommandBuffer *cmd, frame_slot &slot, map &here,
                          const int center_z, const Uint64 now_ticks )
{
    if( !slot.weather_mask_tex || !slot.weather_mask_tb ) {
        return false;
    }
    refresh_weather_mask( here, center_z, now_ticks );
    if( slot.weather_mask_revision == g_weather_mask.revision ) {
        return true;
    }
    auto *mapped = static_cast<uint8_t *>( SDL_MapGPUTransferBuffer( g_ctx.device,
                                           slot.weather_mask_tb, false ) );
    if( !mapped ) {
        return false;
    }
    std::memcpy( mapped, g_weather_mask.pixels.data(), WEATHER_MASK_BYTES );

    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = slot.weather_mask_tb;
    src.pixels_per_row = MAPSIZE_X;
    src.rows_per_layer = WEATHER_MASK_HEIGHT;
    SDL_GPUTextureRegion region{};
    region.texture = slot.weather_mask_tex;
    region.w = MAPSIZE_X;
    region.h = WEATHER_MASK_HEIGHT;
    region.d = 1;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.weather_mask_tb );
        return false;
    }
    SDL_UploadToGPUTexture( copy, &src, &region, false );
    SDL_EndGPUCopyPass( copy );
    SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.weather_mask_tb );
    slot.weather_mask_revision = g_weather_mask.revision;
    return true;
}

// build the ASCII glyph atlas used for sprite-less items: printable 32..126 in
// a 16-column grid, white glyphs on transparent so the instance color tints them
bool build_glyph_atlas( SDL_Renderer *renderer )
{
    font_loader fl;
    try {
        fl.load();
    } catch( const std::exception &e ) {
        write_status( "glyph atlas: font config load failed: " + std::string( e.what() ) );
        return false;
    }
    if( fl.typeface.empty() ) {
        write_status( "glyph atlas: no typeface configured" );
        return false;
    }
    const float ptsize = static_cast<float>( std::max( 16, fl.fontsize * 3 ) );
    TTF_Font *font = TTF_OpenFont( fl.typeface.front().path.c_str(), ptsize );
    if( !font ) {
        write_status( "glyph atlas: TTF_OpenFont failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    const int cell_h = TTF_GetFontHeight( font );
    const int cell_w = std::max( 1, cell_h * fl.fontwidth / std::max( 1, fl.fontheight ) );
    constexpr int cols = 16;
    constexpr int rows = 6;
    const int atlas_w = cols * cell_w;
    const int atlas_h = rows * cell_h;
    SDL_Surface *atlas = SDL_CreateSurface( atlas_w, atlas_h, SDL_PIXELFORMAT_RGBA32 );
    if( !atlas ) {
        write_status( "glyph atlas: surface creation failed" );
        TTF_CloseFont( font );
        return false;
    }
    SDL_FillSurfaceRect( atlas, nullptr, 0 );
    const SDL_Color white{ 255, 255, 255, 255 };
    const int ascent = TTF_GetFontAscent( font );
    for( int c = 32; c <= 126; ++c ) {
        int minx = 0;
        int maxx = 0;
        int miny = 0;
        int maxy = 0;
        int advance = 0;
        TTF_GetGlyphMetrics( font, c, &minx, &maxx, &miny, &maxy, &advance );
        SDL_Surface *g = TTF_RenderGlyph_Blended( font, c, white );
        if( !g ) {
            continue;
        }
        SDL_Rect dst{ ( c - 32 ) % cols *cell_w + ( cell_w - advance ) / 2 + minx,
                      ( c - 32 ) / cols *cell_h + ascent - maxy, g->w, g->h };
        SDL_BlitSurface( g, nullptr, atlas, &dst );
        SDL_DestroySurface( g );
    }
    TTF_CloseFont( font );
    g_ctx.glyph_tex = SDL_CreateTextureFromSurface( renderer, atlas );
    SDL_DestroySurface( atlas );
    if( !g_ctx.glyph_tex ) {
        write_status( "glyph atlas: texture creation failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    g_ctx.glyph_cell_w = cell_w;
    g_ctx.glyph_cell_h = cell_h;
    g_ctx.glyph_atlas_w = atlas_w;
    g_ctx.glyph_atlas_h = atlas_h;
    write_status( "glyph atlas: built " + std::to_string( atlas_w ) + "x" +
                  std::to_string( atlas_h ) );
    return true;
}

// A northern semicircle in texture space (negative world y). The arc ends and
// radial edge fade through the existing soft-alpha dither in the fragment shader.
bool build_compass_atlas( SDL_Renderer *renderer )
{
    constexpr int size = COMPASS_ATLAS_SIZE;
    constexpr float half = size * 0.5f;
    std::vector<Uint8> pixels( static_cast<size_t>( size ) * size * 4, 0 );
    const auto smooth01 = []( float value ) {
        const float t = std::clamp( value, 0.0f, 1.0f );
        return t * t * ( 3.0f - 2.0f * t );
    };
    for( int y = 0; y < size; ++y ) {
        for( int x = 0; x < size; ++x ) {
            const float nx = ( x + 0.5f - half ) / half;
            const float ny = ( y + 0.5f - half ) / half;
            const float radius = std::hypot( nx, ny );
            const float radial = 1.0f - smooth01(
                                     ( std::abs( radius - COMPASS_ARC_RADIUS_UV ) - 0.015f ) / 0.045f );
            if( ny >= 0.0f || radial <= 0.0f ) {
                continue;
            }
            const float end_fade = smooth01( -ny / ( COMPASS_ARC_RADIUS_UV * 0.65f ) );
            const size_t i = ( static_cast<size_t>( y ) * size + x ) * 4;
            pixels[i] = 110;
            pixels[i + 1] = 215;
            pixels[i + 2] = 255;
            pixels[i + 3] = static_cast<Uint8>( radial * end_fade * 0.9f * 255.0f );
        }
    }
    g_ctx.compass_tex = SDL_CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32,
                                           SDL_TEXTUREACCESS_STATIC, size, size );
    if( !g_ctx.compass_tex ) {
        write_status( "compass atlas: texture creation failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    if( !SDL_UpdateTexture( g_ctx.compass_tex, nullptr, pixels.data(), size * 4 ) ) {
        write_status( "compass atlas: texture upload failed: " + std::string( SDL_GetError() ) );
        SDL_DestroyTexture( g_ctx.compass_tex );
        g_ctx.compass_tex = nullptr;
        return false;
    }
    write_status( "compass atlas: built " + std::to_string( size ) + "x" + std::to_string( size ) );
    return true;
}



} // namespace render3d::detail

#endif // TILES
