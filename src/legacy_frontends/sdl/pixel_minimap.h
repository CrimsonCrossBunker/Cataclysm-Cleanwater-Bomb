#pragma once
#ifndef CATA_SRC_PIXEL_MINIMAP_H
#define CATA_SRC_PIXEL_MINIMAP_H

#include <cstdint>
#include <memory>
#include <vector>

#include "domains/map/coords_fwd.h"
#include "domains/map/point.h"
#include "legacy_frontends/sdl/pixel_minimap_geometry.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_quad_batch.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "session/render_snapshot_types.h"

class Character;
using avatar = Character;
class creature_tracker;
class map;
class pixel_minimap_projector;

std::shared_ptr<const ccb::session::RenderMinimapSnapshot> capture_minimap_snapshot(
    const map &here, const avatar &you, const creature_tracker &creatures,
    const tripoint_bub_ms &center, int brightness,
    std::uint64_t &cached_tile_key,
    std::shared_ptr<const ccb::session::RenderMinimapSnapshot> &cached_snap );

enum class pixel_minimap_type : int {
    ortho,
    iso
};

enum class pixel_minimap_mode : int {
    solid,
    squares,
    dots
};

struct pixel_minimap_settings {
    pixel_minimap_mode mode = pixel_minimap_mode::solid;
    int brightness = 100;
    int beacon_size = 2;
    int beacon_blink_interval = 0;
    bool square_pixels = true;
    bool scale_to_fit = false;
};

class pixel_minimap
{
    public:
        pixel_minimap( const SDL_Renderer_Ptr &renderer, const GeometryRenderer_Ptr &geometry );
        ~pixel_minimap();

        void set_type( pixel_minimap_type type );
        void set_settings( const pixel_minimap_settings &settings );

        void draw( const SDL_Rect &screen_rect, const tripoint_bub_ms &center,
                   bool force_scale_to_fit = false );
        void draw_from_snapshot( const SDL_Rect &screen_rect,
                                 const ccb::session::RenderMinimapSnapshot &snap,
                                 bool force_scale_to_fit = false );

        int brightness() const noexcept {
            return settings.brightness;
        }

        // Drop the projector and cached geometry/beacon buffers so they rebuild
        // lazily on the next draw().
        void reset();

        // True if the last draw() rendered any critters with blinking beacons.
        bool has_blinking_beacons() const {
            return has_blinking_beacons_;
        }

    private:
        struct beacon {
            SDL_Rect rect;
            SDL_Color color;
        };

        void set_screen_rect( const SDL_Rect &screen_rect, bool force_scale_to_fit );
        void collect_minimap_geometry_from_snapshot(
            const ccb::session::RenderMinimapSnapshot &snap,
            const SDL_Rect &effective_clip,
            const SDL_Color &bg_color );

        std::unique_ptr<pixel_minimap_projector> create_projector( const SDL_Rect &max_screen_rect ) const;

        const SDL_Renderer_Ptr &renderer;

        pixel_minimap_type type;
        pixel_minimap_settings settings;

        point pixel_size;

        SDL_Rect screen_rect;
        bool forced_scale_to_fit = false;

        minimap_transform transform_;

        std::unique_ptr<pixel_minimap_projector> projector;

        quad_batch geometry_batch_;
        std::vector<beacon> beacons_;
        bool has_blinking_beacons_ = false;
};

#endif // CATA_SRC_PIXEL_MINIMAP_H
