#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_STATE_MODIFIERS_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_STATE_MODIFIERS_H

// Ported from Cataclysm-BN PR #7929 by AzmodiusX (Jarreth Weiler).
// Commit range: 9fbc54523b6318cf485cee9123a7f319cae4801c..3fb764cee73080a1ddde054400d3eaa69856532c
// Adapted for CCB's SDL3 renderer and decoupled character_state_snapshot.
// License: CC-BY-SA-3.0

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "domains/map/point.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"

class texture;
struct character_state_snapshot;

constexpr size_t TILESET_NO_WARP = 0;

/** A single state within a modifier group (e.g., "crouch" within "movement_mode"). */
struct state_modifier_tile {
    std::string state_id;
    std::optional<int> fg_sprite; // nullopt = identity (no modification)
    point offset;
};

/** A modifier group (e.g., "movement_mode" containing walk/run/crouch). */
struct state_modifier_group {
    std::string group_id;
    bool override_lower = false; // Skip lower priority groups when active
    bool use_offset_mode = true; // true = offset mode, false = normalized UV
    std::unordered_map<std::string, state_modifier_tile> tiles;
    // Prefix filters matched against overlay ids (e.g., "wielded_", "worn_").
    std::vector<std::string> whitelist;
    std::vector<std::string> blacklist;
};

/** Cached composite UV modifier surface owned by tileset. */
struct warp_surface_entry {
    SDL_Surface_Ptr surface;
    point offset;
    bool offset_mode = true;
    size_t hash = TILESET_NO_WARP;
};

/** Non-owning handle to an active UV warp for the current draw call. */
struct active_uv_warp {
    const SDL_Surface_Ptr *surface = nullptr;
    point offset;
    bool offset_mode = true;
    size_t hash = TILESET_NO_WARP;
};

/** Result of warping a texture, including any bounds expansion offset. */
struct warped_texture_result {
    const texture *tex = nullptr;
    point warp_offset;
};

/** Cache key for GPU-uploaded warped textures. */
struct warped_tile_key {
    uintptr_t source = 0;
    size_t warp_hash = TILESET_NO_WARP;
    int sprite_offset_x = 0;
    int sprite_offset_y = 0;

    bool operator==( const warped_tile_key &other ) const noexcept {
        return source == other.source
               && warp_hash == other.warp_hash
               && sprite_offset_x == other.sprite_offset_x
               && sprite_offset_y == other.sprite_offset_y;
    }
};

struct warped_tile_key_hash {
    size_t operator()( const warped_tile_key &k ) const noexcept;
};

std::optional<std::string> get_character_state_for_group(
    const character_state_snapshot &snap,
    const std::string &group_id );

std::vector<std::string> get_supported_modifier_groups();

bool group_applies_to_overlay( const state_modifier_group &group,
                               const std::string &overlay_id,
                               const std::vector<std::string> &global_whitelist,
                               const std::vector<std::string> &global_blacklist );

std::string build_modifier_state_cache_key(
    const character_state_snapshot &snap,
    const std::vector<state_modifier_group> &groups,
    const std::vector<bool> &signature );

SDL_Surface_Ptr create_identity_uv_surface( int width, int height, bool offset_mode );

void chain_uv_modifier_at( const SDL_Surface_Ptr &composite,
                           const SDL_Surface_Ptr &modifier,
                           bool offset_mode,
                           int dst_x,
                           int dst_y );

void compute_uv_output_bounds( int spr_w, int spr_h,
                               const active_uv_warp &warp,
                               const point &sprite_offset,
                               int &out_w, int &out_h,
                               point &warp_output_offset );

void apply_uv_remap( const SDL_Surface_Ptr &dst,
                     const SDL_Surface_Ptr &src,
                     const active_uv_warp &warp,
                     const point &sprite_offset,
                     const point &output_offset );

size_t compute_warp_surface_hash( const SDL_Surface_Ptr &surface,
                                  const point &offset,
                                  bool offset_mode );

warp_surface_entry build_composite_uv_modifier(
    const character_state_snapshot &snap,
    const std::vector<state_modifier_group> &groups,
    const std::unordered_map<int, SDL_Surface_Ptr> &modifier_surfaces,
    int width, int height,
    const std::vector<bool> &group_filter );

SDL_Surface_Ptr extract_modifier_sprite_surface(
    const SDL_Surface_Ptr &sheet,
    int sprite_index,
    int sprite_width,
    int sprite_height );

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_STATE_MODIFIERS_H
