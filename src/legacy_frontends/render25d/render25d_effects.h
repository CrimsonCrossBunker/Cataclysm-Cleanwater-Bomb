#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_EFFECTS_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_EFFECTS_H

#if defined(TILES)

#include <cstdint>
#include <vector>

#include "legacy_frontends/render25d/render25d_frame.h"

namespace render25d
{

// Tightly packed instance matching data/shaders/r25d_particles.vert locations 1..3.
struct gpu_particle_instance {
    float pos_size[4];
    float color[4];
    float params[4];
};

static_assert( sizeof( gpu_particle_instance ) == 48,
               "gpu_particle_instance must stay tightly packed at 48 bytes" );

void apply_z_parallax_and_roof_fade( frame_25d &frame ) noexcept;

class effects_simulator
{
    public:
        void update( const frame_25d &frame, bool enabled,
                     std::vector<gpu_particle_instance> &out );
        void clear() noexcept;

    private:
        struct active_particle {
            float x = 0.0f;
            float y = 0.0f;
            float vx = 0.0f;
            float vy = 0.0f;
            float size = 2.0f;
            float age = 0.0f;
            float life = 1.0f;
            float angle_rad = 0.0f;
            float kind = 0.0f;
            float aspect = 1.0f;
            std::array<float, 4> color{ 1.0f, 1.0f, 1.0f, 1.0f };
        };

        struct active_shockwave {
            float x = 0.0f;
            float y = 0.0f;
            float max_radius = 64.0f;
            float age = 0.0f;
            float life = 0.45f;
            float strength = 1.0f;
        };

        float rand_01() noexcept;
        void spawn_ambient_and_fire( const frame_25d &frame, float dt );
        void spawn_weather( const frame_25d &frame, float dt );
        bool is_outdoor_px( const frame_25d &frame, float px, float py ) const noexcept;

        std::uint32_t rng_state_ = 0x9E3779B9u;
        float last_time_sec_ = -1.0f;
        float spawn_accum_weather_ = 0.0f;
        float spawn_accum_ambient_ = 0.0f;
        float spawn_accum_fire_ = 0.0f;
        std::vector<active_particle> particles_;
        std::vector<active_shockwave> shockwaves_;
};

} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_EFFECTS_H
