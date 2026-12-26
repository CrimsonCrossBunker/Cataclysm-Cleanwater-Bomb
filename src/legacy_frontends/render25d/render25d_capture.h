#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_CAPTURE_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_CAPTURE_H

#if defined(TILES)

#include <cstdint>

#include "legacy_frontends/render25d/render25d_frame.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"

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
