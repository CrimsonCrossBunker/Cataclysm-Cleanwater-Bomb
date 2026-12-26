#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_MATERIALS_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_MATERIALS_H

#if defined(TILES)

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "legacy_frontends/render25d/render25d_frame.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/tile_category.h"

class tileset;

namespace render25d
{

struct material_profile {
    material_kind kind = material_kind::ground;
    geom_hint geom = geom_hint::flat;
    float height_25d = 0.0f;
    float material_flag = 0.0f;
    std::array<float, 4> emissive{ 0.0f, 0.0f, 0.0f, 0.0f };
};

material_profile classify_sprite_material( TILE_CATEGORY category,
        std::string_view sprite_id,
        int height_3d,
        bool is_fg,
        bool is_fixed_light,
        bool is_entity = false ) noexcept;

struct sidecar_textures {
    SDL_GPUTexture *emissive = nullptr;
    SDL_GPUTexture *normal = nullptr;
};

struct atlas_range_entry {
    int offset = 0;
    int end = 0;
    std::string image_path;
};

class sidecar_cache
{
    public:
        void sync_tileset( const tileset *ts, uint64_t generation );
        sidecar_textures lookup( SDL_GPUDevice *device,
                                 int sprite_index,
                                 SDL_GPUTexture *fallback_emissive,
                                 SDL_GPUTexture *fallback_normal );
        void clear( SDL_GPUDevice *device );

    private:
        struct entry {
            SDL_GPUTexture *emissive = nullptr;
            SDL_GPUTexture *normal = nullptr;
        };

        const atlas_range_entry *find_range( int sprite_index ) const noexcept;
        entry load_pair( SDL_GPUDevice *device, const std::string &atlas_path );

        uint64_t generation_ = 0;
        const tileset *tileset_ = nullptr;
        std::vector<atlas_range_entry> ranges_;
        std::unordered_map<std::string, entry> cache_;
};

} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_MATERIALS_H
