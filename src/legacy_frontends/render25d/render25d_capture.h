#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_CAPTURE_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_CAPTURE_H

#if defined(TILES)

#include <cstdint>
#include <string_view>

#include "legacy_frontends/render25d/render25d_frame.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/tile_category.h"

struct sprite_asset_binding;
struct sprite_draw_command;

namespace render25d
{

struct sprite_semantic_hint {
    int tile_x = 0;
    int tile_y = 0;
    int z_delta = 0;
    int height_3d = 0;
    bool is_memory = false;
    bool is_low_light = false;
    bool is_night_vision = false;
    bool is_fixed_light = false;
    bool is_fg = false;
};

bool capture_is_active() noexcept;
void set_capture_hint( const sprite_semantic_hint &hint ) noexcept;
bool capture_submit_sprite( const sprite_draw_command &command,
                            const sprite_asset_binding &binding,
                            int &height_3d );
void capture_overlay_rect( const SDL_Rect &rect, const SDL_Color &color );

class scoped_sprite_identity
{
    public:
        scoped_sprite_identity( std::string_view id, TILE_CATEGORY category,
                                int z_delta ) noexcept;
        ~scoped_sprite_identity() noexcept;

        scoped_sprite_identity( const scoped_sprite_identity & ) = delete;
        scoped_sprite_identity &operator=( const scoped_sprite_identity & ) = delete;

    private:
        bool active_ = false;
        std::string_view prev_id_;
        TILE_CATEGORY prev_category_ = TILE_CATEGORY::NONE;
        int prev_z_ = 0;
};

class scoped_entity_context
{
    public:
        scoped_entity_context() noexcept;
        ~scoped_entity_context() noexcept;

        scoped_entity_context( const scoped_entity_context & ) = delete;
        scoped_entity_context &operator=( const scoped_entity_context & ) = delete;

    private:
        bool active_ = false;
        bool prev_entity_ = false;
};

class scoped_capture
{
    public:
        explicit scoped_capture( frame_25d &target ) noexcept;
        ~scoped_capture() noexcept;

        scoped_capture( const scoped_capture & ) = delete;
        scoped_capture &operator=( const scoped_capture & ) = delete;

    private:
        frame_25d *prev_frame_ = nullptr;
        sprite_semantic_hint prev_hint_{};
};

} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_CAPTURE_H
