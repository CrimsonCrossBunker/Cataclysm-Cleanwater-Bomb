#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_MESH_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_MESH_H

#if defined(TILES)

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/tile_category.h"

namespace render25d
{

enum mesh_asset_id : std::uint16_t {
    MESH_NONE = 0,
    MESH_LOCKER,
    MESH_BENCH,
    MESH_TABLE,
    MESH_CHAIR,
    MESH_TRASHCAN,
    MESH_CONSOLE,
    MESH_FRIDGE,
    MESH_BOOKCASE,
    MESH_BULLETIN,
    MESH_CUPBOARD,
    MESH_RACK,
    MESH_COUNTER,
    MESH_CRATE,
    MESH_SINK,
    MESH_CARDBOARD_BOX,
    MESH_SOFA,
    MESH_OVEN,
    MESH_BED,
    MESH_TOILET,
    MESH_WASHER,
    MESH_DUMPSTER,
    MESH_DESK,
    // Batch 3: common interior & utility furniture
    MESH_INDOOR_PLANT,
    MESH_STOOL,
    MESH_FILING_CABINET,
    MESH_SHOWER,
    MESH_RACK_COAT,
    MESH_ARMCHAIR,
    MESH_GLASS_FRIDGE,
    MESH_BATHTUB,
    MESH_SAFE,
    MESH_DISPLAYCASE,
    MESH_WARDROBE,
    MESH_WATER_HEATER,
    MESH_WORKBENCH,
    MESH_FIREPLACE,
    MESH_GENERATOR,
    MESH_VENDING,
    // Batch 4: outdoor trees, terrain & recreation props
    MESH_TREE,
    MESH_TREE_PINE,
    MESH_SHRUB,
    MESH_BOULDER,
    MESH_RUBBLE,
    MESH_PALLET,
    MESH_STANDING_TANK,
    MESH_HOME_FURNACE,
    MESH_WOODSTOVE,
    MESH_SANDBAG,
    MESH_STREET_LIGHT,
    MESH_MAILBOX,
    MESH_HYDRANT,
    MESH_CAMP_CHAIR,
    MESH_ARCADE_MACHINE,
    MESH_POOL_TABLE,
    // Batch 5: commercial, industrial, lab & medical props
    MESH_METAL_CRATE,
    MESH_MACHINERY_ELECTRONIC,
    MESH_MACHINERY_HEAVY,
    MESH_ATM,
    MESH_GAS_PUMP,
    MESH_AIR_CONDITIONER,
    MESH_FOOT_LOCKER,
    MESH_CLOTHING_RAIL,
    MESH_COFFEE_TABLE,
    MESH_FLOOR_LAMP,
    MESH_TREADMILL,
    MESH_HOSPITAL_BED,
    MESH_LAB_BENCH,
    MESH_PINBALL_MACHINE,
    MESH_STATUE,
    MESH_BARREL,
    // Batch 6: town, residential, camp & civic props
    MESH_PIANO,
    MESH_TV,
    MESH_BAR_SHELF,
    MESH_GRILL,
    MESH_HAY,
    MESH_TOMBSTONE,
    MESH_ROAD_BARRIER,
    MESH_JERSEY_BARRIER,
    MESH_PLANTER,
    MESH_MANNEQUIN,
    MESH_WHEELCHAIR,
    MESH_AUTODOC,
    MESH_ANVIL,
    MESH_WATER_PUMP,
    MESH_CAMP_TENT,
    MESH_SIGN_POST,
    MESH_COUNT
};

struct mesh_match_result {
    mesh_asset_id id = MESH_NONE;
    bool broken = false;
};

struct mesh_vertex_3d {
    float pos[3];
    float normal[3];
    float uv[2];
};

static_assert( sizeof( mesh_vertex_3d ) == 32, "mesh_vertex_3d must be 32 bytes" );

struct mesh_instance_3d {
    float pos_scale[4]; // xyz = world bottom-center, w = uniform scale
    float rot_meta[4];  // x = yaw_rad, y = material_flag, z = desat_amount, w = emissive_strength
    float color_mod[4]; // rgba
};

static_assert( sizeof( mesh_instance_3d ) == 48, "mesh_instance_3d must be 48 bytes" );

struct mesh_batch_3d {
    mesh_asset_id id = MESH_NONE;
    Uint32 first = 0;
    Uint32 count = 0;
    bool cast_shadow = true;
};

mesh_match_result resolve_mesh_id( TILE_CATEGORY category,
                                   std::string_view sprite_id,
                                   bool is_fg,
                                   bool is_memory ) noexcept;

namespace detail
{

struct gpu_mesh_asset {
    SDL_GPUBuffer *vb = nullptr;
    SDL_GPUBuffer *ib = nullptr;
    Uint32 index_count = 0;
    SDL_GPUTexture *albedo_tex = nullptr;
    SDL_GPUTexture *emissive_tex = nullptr;
    SDL_GPUTexture *orm_tex = nullptr;
    bool load_attempted = false;
    bool valid = false;
};

struct mesh_library {
    std::array<gpu_mesh_asset, MESH_COUNT> assets{};
    SDL_GPUGraphicsPipeline *mrt_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *shadow_pipeline = nullptr;
    SDL_GPUBuffer *inst_vb = nullptr;
    SDL_GPUTransferBuffer *inst_tb = nullptr;
    std::size_t inst_capacity = 0;
    SDL_GPUTexture *fallback_orm = nullptr;
};

struct context_25d;

bool ensure_mesh_pipelines( context_25d &ctx );
bool ensure_mesh_loaded( context_25d &ctx, std::uint16_t mesh_id );
bool prepare_mesh_instances( context_25d &ctx, std::size_t count );
bool upload_mesh_instances( context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                            const std::vector<mesh_instance_3d> &instances );
void draw_mesh_shadow_pass( SDL_GPURenderPass *pass, context_25d &ctx,
                            const std::vector<mesh_batch_3d> &batches );
void draw_mesh_mrt_pass( SDL_GPURenderPass *pass, context_25d &ctx,
                         const std::vector<mesh_batch_3d> &batches );
void release_mesh_library( context_25d &ctx );

} // namespace detail
} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_MESH_H
