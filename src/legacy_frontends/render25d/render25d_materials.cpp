#include "legacy_frontends/render25d/render25d_materials.h"

#if defined(TILES)

#include <algorithm>
#include <cstring>
#include <filesystem>

#include <SDL3_image/SDL_image.h>

#include "domains/map/mapdata.h"
#include "legacy_frontends/sdl/cata_tiles_tileset.h"

namespace render25d
{
namespace
{

bool contains_any( std::string_view text, const std::initializer_list<std::string_view> needles )
{
    for( const std::string_view needle : needles ) {
        if( text.find( needle ) != std::string_view::npos ) {
            return true;
        }
    }
    return false;
}

float flag_for_kind( const material_kind kind ) noexcept
{
    switch( kind ) {
        case material_kind::ground:
            return 0.0f;
        case material_kind::wall:
            return 0.25f;
        case material_kind::water:
            return 0.50f;
        case material_kind::foliage:
        case material_kind::entity:
        case material_kind::emissive_prop:
        case material_kind::roof:
            return 0.75f;
        case material_kind::overlay:
            return 1.0f;
    }
    return 0.0f;
}

std::string make_sidecar_path( const std::string &atlas_path, const char *suffix )
{
    const std::filesystem::path p( atlas_path );
    const std::filesystem::path stem = p.parent_path() / p.stem();
    return stem.string() + suffix;
}

SDL_GPUTexture *upload_png_texture( SDL_GPUDevice *device, const std::string &path )
{
    if( !device || path.empty() || !std::filesystem::exists( path ) ) {
        return nullptr;
    }
    SDL_Surface *raw = IMG_Load( path.c_str() );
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
    const Uint32 total_bytes = row_bytes * static_cast<Uint32>( conv->h );
    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = total_bytes;
    SDL_GPUTransferBuffer *tb = tex ? SDL_CreateGPUTransferBuffer( device, &tbi ) : nullptr;
    if( !tex || !tb ) {
        if( tb ) {
            SDL_ReleaseGPUTransferBuffer( device, tb );
        }
        if( tex ) {
            SDL_ReleaseGPUTexture( device, tex );
        }
        SDL_DestroySurface( conv );
        return nullptr;
    }

    void *mapped = SDL_MapGPUTransferBuffer( device, tb, false );
    if( !mapped ) {
        SDL_ReleaseGPUTransferBuffer( device, tb );
        SDL_ReleaseGPUTexture( device, tex );
        SDL_DestroySurface( conv );
        return nullptr;
    }
    auto *dst_bytes = static_cast<std::uint8_t *>( mapped );
    const auto *src_bytes = static_cast<const std::uint8_t *>( conv->pixels );
    for( int y = 0; y < conv->h; ++y ) {
        std::memcpy( dst_bytes + static_cast<std::size_t>( y ) * row_bytes,
                     src_bytes + static_cast<std::size_t>( y ) * conv->pitch,
                     row_bytes );
    }
    SDL_UnmapGPUTransferBuffer( device, tb );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    SDL_GPUCopyPass *copy = cmd ? SDL_BeginGPUCopyPass( cmd ) : nullptr;
    if( !cmd || !copy ) {
        if( cmd ) {
            SDL_CancelGPUCommandBuffer( cmd );
        }
        SDL_ReleaseGPUTransferBuffer( device, tb );
        SDL_ReleaseGPUTexture( device, tex );
        SDL_DestroySurface( conv );
        return nullptr;
    }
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
    SDL_ReleaseGPUTransferBuffer( device, tb );
    SDL_DestroySurface( conv );
    return tex;
}

void classify_entity_profile( const std::string_view sprite_id, material_profile &prof ) noexcept
{
    prof.kind = material_kind::entity;
    prof.geom = geom_hint::billboard;
    if( contains_any( sprite_id, { "power_armor", "rm13_armor" } ) &&
        contains_any( sprite_id, { "_on", "pack_on" } ) ) {
        prof.kind = material_kind::emissive_prop;
        prof.emissive = { 0.32f, 0.86f, 1.0f, 2.35f };
    } else if( contains_any( sprite_id, { "flashlight_on", "lantern_on" } ) ) {
        prof.kind = material_kind::emissive_prop;
        prof.emissive = { 1.0f, 0.88f, 0.62f, 1.95f };
    } else if( contains_any( sprite_id, { "electric", "shocker", "plasma", "robot", "turret" } ) ) {
        prof.emissive = { 0.38f, 0.84f, 1.0f, 1.35f };
    }
}

void classify_vehicle_profile( const std::string_view sprite_id, const bool is_fg,
                               material_profile &prof ) noexcept
{
    prof.kind = material_kind::entity;
    if( contains_any( sprite_id, { "roof", "curtain", "canvas" } ) ) {
        prof.geom = geom_hint::veh_roof;
    } else if( !is_fg || contains_any( sprite_id, {
        "seat", "aisle", "floor", "frame", "wheel", "controls",
        "dashboard", "pedal", "harness", "saddle", "turret",
        "engine", "motor", "alternator", "battery", "tank",
        "muffler", "axle", "caster", "reactor", "solar"
    } ) ) {
        prof.geom = geom_hint::veh_cabin;
    } else {
        prof.geom = geom_hint::veh_body;
    }
    if( contains_any( sprite_id, { "headlight", "floodlight", "flashlight_on",
                                   "lantern_on", "lamp" } ) ) {
        prof.kind = material_kind::emissive_prop;
        prof.emissive = { 1.0f, 0.88f, 0.62f, 1.95f };
    }
}

} // namespace

material_profile classify_sprite_material( const TILE_CATEGORY category,
        const std::string_view sprite_id,
        const int height_3d,
        const bool is_fg,
        const bool is_fixed_light,
        const bool is_entity ) noexcept
{
    material_profile prof;
    prof.height_25d = std::clamp( static_cast<float>( height_3d ) / 64.0f, 0.0f, 1.0f );

    if( is_fixed_light || category == TILE_CATEGORY::LIGHTING ||
        category == TILE_CATEGORY::WEATHER ) {
        prof.kind = material_kind::overlay;
        prof.geom = geom_hint::overlay;
        if( category != TILE_CATEGORY::LIGHTING && category != TILE_CATEGORY::WEATHER ) {
            prof.emissive = { 0.85f, 0.85f, 0.85f, 0.75f };
        }
        prof.material_flag = flag_for_kind( prof.kind );
        return prof;
    }

    if( is_entity ) {
        classify_entity_profile( sprite_id, prof );
        prof.material_flag = flag_for_kind( prof.kind );
        return prof;
    }

    if( category == TILE_CATEGORY::TERRAIN ) {
        if( contains_any( sprite_id, { "water", "river", "pond", "pool", "sewage" } ) ) {
            prof.kind = material_kind::water;
            prof.geom = geom_hint::flat;
            prof.height_25d = 0.0f;
        } else if( contains_any( sprite_id, { "lava", "magma" } ) ) {
            prof.kind = material_kind::emissive_prop;
            prof.geom = geom_hint::flat;
            prof.emissive = { 1.0f, 0.42f, 0.12f, 2.2f };
        } else if( !is_fg ) {
            // Background sprites under trees/shrubs/open doors are always flat ground.
            prof.kind = material_kind::ground;
            prof.geom = geom_hint::flat;
            prof.height_25d = 0.0f;
        } else if( contains_any( sprite_id, { "door_o", "door_open" } ) ) {
            prof.kind = material_kind::wall;
            prof.geom = geom_hint::wall_thin;
            prof.height_25d = 0.80f;
        } else if( contains_any( sprite_id, { "door", "gate", "window", "curtain",
                                              "shutter", "glass", "fence", "bars" } ) ) {
            prof.kind = material_kind::wall;
            prof.geom = geom_hint::wall_thin;
            prof.height_25d = contains_any( sprite_id, { "fence", "bars" } ) ? 0.55f : 0.92f;
        } else if( contains_any( sprite_id, { "wall", "palisade", "pillar", "column" } ) ) {
            prof.kind = material_kind::wall;
            prof.geom = geom_hint::wall_tall;
            prof.height_25d = std::max( prof.height_25d, 0.72f );
        } else if( contains_any( sprite_id, { "tree", "shrub", "bush", "hedge" } ) ) {
            prof.kind = material_kind::foliage;
            prof.geom = geom_hint::billboard;
            prof.height_25d = std::max( prof.height_25d, 0.48f );
        }
    } else if( category == TILE_CATEGORY::FURNITURE ) {
        if( !is_fg ) {
            prof.kind = material_kind::ground;
            prof.geom = geom_hint::flat;
            prof.height_25d = 0.0f;
        } else if( contains_any( sprite_id, { "rug", "carpet", "mat", "blanket", "tarp",
                                             "stairs", "ramp", "grate", "drain", "manhole",
                                             "pool", "pit", "track", "rail" } ) ) {
            prof.kind = material_kind::ground;
            prof.geom = geom_hint::flat;
        } else if( contains_any( sprite_id, { "bench", "table", "counter", "desk",
                                             "bed", "sofa", "couch" } ) ) {
            prof.kind = material_kind::wall;
            prof.geom = geom_hint::slab_low;
        } else if( contains_any( sprite_id, { "locker", "fridge", "freezer", "cabinet",
                                             "dresser", "bookcase", "shelf", "rack", "safe",
                                             "vending", "console", "terminal", "computer",
                                             "stove", "oven", "washer", "dryer", "crate",
                                             "cupboard", "wardrobe", "arcade" } ) ) {
            prof.kind = material_kind::wall;
            prof.geom = geom_hint::cabinet_3d;
            if( contains_any( sprite_id, { "console", "terminal", "computer", "control" } ) ) {
                prof.kind = material_kind::emissive_prop;
                prof.emissive = { 0.30f, 0.88f, 1.0f, 1.55f };
            }
        } else {
            // Remaining upright/organic furniture uses standing billboards to preserve art.
            prof.kind = material_kind::entity;
            prof.geom = geom_hint::billboard;
            if( contains_any( sprite_id, { "brazier", "fireplace", "forge", "kiln" } ) ) {
                prof.kind = material_kind::emissive_prop;
                prof.emissive = { 1.0f, 0.56f, 0.20f, 1.85f };
            }
        }
    } else if( category == TILE_CATEGORY::FIELD ) {
        const bool is_volumetric = contains_any( sprite_id, {
            "fire", "flame", "smoke", "gas", "fog", "vapor", "steam",
            "cloud", "mist", "haze", "dust", "toxic", "tear", "relax",
            "electricity", "plasma", "laser", "spark", "dazzling",
            "nuke", "radiation", "portal", "vortex", "shadow", "incendiary"
        } );
        prof.geom = is_volumetric ? geom_hint::billboard : geom_hint::decal;
        prof.kind = material_kind::ground;
        if( contains_any( sprite_id, { "fire", "flame" } ) ) {
            prof.kind = material_kind::emissive_prop;
            prof.emissive = { 1.0f, 0.52f, 0.16f, 2.4f };
        } else if( contains_any( sprite_id, { "electricity", "plasma", "laser" } ) ) {
            prof.kind = material_kind::emissive_prop;
            prof.emissive = { 0.45f, 0.82f, 1.0f, 2.2f };
        } else if( contains_any( sprite_id, { "acid", "nuke", "radiation" } ) ) {
            prof.kind = material_kind::emissive_prop;
            prof.emissive = { 0.42f, 1.0f, 0.32f, 1.25f };
        }
    } else if( category == TILE_CATEGORY::MONSTER ) {
        prof.kind = material_kind::entity;
        prof.geom = geom_hint::billboard;
        if( contains_any( sprite_id, { "electric", "shocker", "plasma", "robot", "turret" } ) ) {
            prof.emissive = { 0.38f, 0.84f, 1.0f, 1.35f };
        }
    } else if( category == TILE_CATEGORY::ITEM ) {
        prof.kind = material_kind::entity;
        prof.geom = geom_hint::billboard;
        if( contains_any( sprite_id, { "power_armor", "rm13_armor" } ) &&
            contains_any( sprite_id, { "_on", "pack_on" } ) ) {
            prof.kind = material_kind::emissive_prop;
            prof.emissive = { 0.32f, 0.86f, 1.0f, 2.35f };
        } else if( contains_any( sprite_id, { "headlight", "floodlight", "flashlight_on",
                                              "lantern_on", "lamp" } ) ) {
            prof.kind = material_kind::emissive_prop;
            prof.emissive = { 1.0f, 0.88f, 0.62f, 1.95f };
        }
    } else if( category == TILE_CATEGORY::VEHICLE_PART ) {
        classify_vehicle_profile( sprite_id, is_fg, prof );
    } else if( category == TILE_CATEGORY::NONE &&
               contains_any( sprite_id, {
                   "player_", "npc_", "overlay_male_", "overlay_female_",
                   "overlay_worn_", "overlay_wielded_", "overlay_mutation_"
               } ) ) {
        prof.kind = material_kind::entity;
        prof.geom = geom_hint::billboard;
    }

    prof.material_flag = flag_for_kind( prof.kind );
    return prof;
}

void sidecar_cache::sync_tileset( const tileset *ts, const uint64_t generation )
{
    if( ts == tileset_ && generation == generation_ ) {
        return;
    }
    tileset_ = ts;
    generation_ = generation;
    ranges_.clear();
    if( !ts ) {
        return;
    }
    const auto &descs = ts->get_atlas_descriptors();
    ranges_.reserve( descs.size() );
    for( const atlas_replay_descriptor &d : descs ) {
        if( d.image_path_u8.empty() || d.expected_tilecount <= 0 ) {
            continue;
        }
        ranges_.push_back( {
            d.atlas_offset,
            d.atlas_offset + d.expected_tilecount,
            d.image_path_u8
        } );
    }
    std::sort( ranges_.begin(), ranges_.end(),
    []( const atlas_range_entry & a, const atlas_range_entry & b ) {
        return a.offset < b.offset;
    } );
}

const atlas_range_entry *sidecar_cache::find_range( const int sprite_index ) const noexcept
{
    if( sprite_index < 0 || ranges_.empty() ) {
        return nullptr;
    }
    const auto it = std::upper_bound(
                        ranges_.begin(), ranges_.end(), sprite_index,
    []( const int idx, const atlas_range_entry & entry ) {
        return idx < entry.offset;
    } );
    if( it == ranges_.begin() ) {
        return nullptr;
    }
    const atlas_range_entry &cand = *( it - 1 );
    return sprite_index < cand.end ? &cand : nullptr;
}

sidecar_cache::entry sidecar_cache::load_pair( SDL_GPUDevice *device,
        const std::string &atlas_path )
{
    entry result;
    result.emissive = upload_png_texture( device, make_sidecar_path( atlas_path, "_emissive.png" ) );
    result.normal = upload_png_texture( device, make_sidecar_path( atlas_path, "_normal.png" ) );
    return result;
}

sidecar_textures sidecar_cache::lookup( SDL_GPUDevice *device,
                                        const int sprite_index,
                                        SDL_GPUTexture *fallback_emissive,
                                        SDL_GPUTexture *fallback_normal )
{
    const atlas_range_entry *range = find_range( sprite_index );
    if( !range || !device ) {
        return { fallback_emissive, fallback_normal };
    }
    auto it = cache_.find( range->image_path );
    if( it == cache_.end() ) {
        it = cache_.emplace( range->image_path, load_pair( device, range->image_path ) ).first;
    }
    return {
        it->second.emissive ? it->second.emissive : fallback_emissive,
        it->second.normal ? it->second.normal : fallback_normal
    };
}

void sidecar_cache::clear( SDL_GPUDevice *device )
{
    if( device ) {
        for( auto &kv : cache_ ) {
            if( kv.second.emissive ) {
                SDL_ReleaseGPUTexture( device, kv.second.emissive );
            }
            if( kv.second.normal ) {
                SDL_ReleaseGPUTexture( device, kv.second.normal );
            }
        }
    }
    cache_.clear();
    ranges_.clear();
    tileset_ = nullptr;
    generation_ = 0;
}

} // namespace render25d

#endif // TILES
