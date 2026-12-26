#include "legacy_frontends/render25d/render25d_effects.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>

namespace render25d
{
namespace
{

constexpr std::size_t MAX_PARTICLES = 1024;
constexpr std::size_t MAX_SHOCKWAVES = 16;

float smoothstep_f( const float edge0, const float edge1, const float x ) noexcept
{
    const float t = std::clamp( ( x - edge0 ) / std::max( edge1 - edge0, 1.0e-5f ), 0.0f, 1.0f );
    return t * t * ( 3.0f - 2.0f * t );
}

} // namespace

void apply_z_parallax_and_roof_fade( frame_25d &frame ) noexcept
{
    const float vp_cx = static_cast<float>( frame.viewport_w ) * 0.5f;
    const float vp_cy = static_cast<float>( frame.viewport_h ) * 0.5f;
    const float tile_px = static_cast<float>( std::max( frame.tile_w, frame.tile_h ) );

    for( sprite_25d &s : frame.sprites ) {
        const int dz = s.z_delta - frame.view_z;
        if( dz == 0 ) {
            continue;
        }
        const float cx = s.dst_rect[0] + s.dst_rect[2] * 0.5f;
        const float cy = s.dst_rect[1] + s.dst_rect[3] * 0.5f;

        if( dz < 0 ) {
            // Lower Z-level: subtle depth parallax + cool air perspective fog.
            const float parallax = std::clamp( static_cast<float>( dz ) * 0.045f, -0.18f, 0.0f );
            s.dst_rect[0] += ( cx - vp_cx ) * parallax;
            s.dst_rect[1] += ( cy - vp_cy ) * parallax;
            const float fog = std::clamp( static_cast<float>( -dz ) * 0.14f, 0.0f, 0.58f );
            s.color_mod[0] = s.color_mod[0] * ( 1.0f - fog ) + 0.24f * fog;
            s.color_mod[1] = s.color_mod[1] * ( 1.0f - fog ) + 0.30f * fog;
            s.color_mod[2] = s.color_mod[2] * ( 1.0f - fog ) + 0.42f * fog;
        } else {
            // Upper Z-level / roof: smooth radial fade around the player.
            const float dx = cx - frame.player_px_x;
            const float dy = cy - frame.player_px_y;
            const float dist = std::sqrt( dx * dx + dy * dy );
            const float fade = smoothstep_f( tile_px * 1.4f, tile_px * 4.2f, dist );
            s.color_mod[3] *= ( 0.18f + 0.82f * fade );
        }
    }
}

float effects_simulator::rand_01() noexcept
{
    std::uint32_t x = rng_state_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state_ = x;
    return static_cast<float>( x & 0x00FFFFFFu ) / static_cast<float>( 0x01000000u );
}

bool effects_simulator::is_outdoor_px( const frame_25d &frame, const float px,
                                       const float py ) const noexcept
{
    if( frame.grid_rgba.empty() || frame.grid_w <= 0 || frame.grid_h <= 0 ) {
        return true;
    }
    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    const int gx = static_cast<int>( std::floor( ( px - frame.grid_origin_px_x ) / tw ) );
    const int gy = static_cast<int>( std::floor( ( py - frame.grid_origin_px_y ) / th ) );
    if( gx < 0 || gy < 0 || gx >= frame.grid_w || gy >= frame.grid_h ) {
        return false;
    }
    const std::size_t idx = static_cast<std::size_t>( gy * frame.grid_w + gx ) * 4;
    return frame.grid_rgba[idx + 1] > 127;
}

void effects_simulator::spawn_ambient_and_fire( const frame_25d &frame, const float dt )
{
    const float vp_w = static_cast<float>( std::max( frame.viewport_w, 1 ) );
    const float vp_h = static_cast<float>( std::max( frame.viewport_h, 1 ) );

    // Rising embers from flickering fire lights.
    spawn_accum_fire_ += dt * 16.0f;
    while( spawn_accum_fire_ >= 1.0f && particles_.size() < MAX_PARTICLES ) {
        spawn_accum_fire_ -= 1.0f;
        for( const light_25d &l : frame.lights ) {
            if( l.flicker < 0.5f || particles_.size() >= MAX_PARTICLES ) {
                continue;
            }
            if( rand_01() > 0.45f ) {
                continue;
            }
            active_particle p;
            p.x = l.x + ( rand_01() - 0.5f ) * static_cast<float>( frame.tile_w ) * 0.65f;
            p.y = l.y + ( rand_01() - 0.5f ) * static_cast<float>( frame.tile_h ) * 0.45f;
            p.vx = ( rand_01() - 0.5f ) * 22.0f;
            p.vy = -26.0f - rand_01() * 34.0f;
            p.size = 2.0f + rand_01() * 2.5f;
            p.life = 0.6f + rand_01() * 0.9f;
            p.kind = 0.0f;
            p.color = { 2.2f, 0.95f + rand_01() * 0.5f, 0.25f, 0.95f };
            particles_.push_back( p );
        }
    }

    // Subtle atmospheric dust motes (day) or fireflies (dusk/night).
    spawn_accum_ambient_ += dt * 10.0f;
    const bool is_night = frame.daylight < 0.35f;
    while( spawn_accum_ambient_ >= 1.0f && particles_.size() < MAX_PARTICLES ) {
        spawn_accum_ambient_ -= 1.0f;
        const float px = rand_01() * vp_w;
        const float py = rand_01() * vp_h;
        if( !is_outdoor_px( frame, px, py ) ) {
            continue;
        }
        active_particle p;
        p.x = px;
        p.y = py;
        p.vx = ( rand_01() - 0.5f ) * ( is_night ? 14.0f : 10.0f );
        p.vy = ( rand_01() - 0.5f ) * ( is_night ? 10.0f : 6.0f );
        p.size = is_night ? ( 2.6f + rand_01() * 2.2f ) : ( 1.8f + rand_01() * 1.8f );
        p.life = 2.2f + rand_01() * 2.4f;
        p.kind = 0.0f;
        if( is_night ) {
            p.color = { 0.85f, 1.35f, 0.55f, 0.72f };
        } else {
            p.color = { 1.15f, 1.08f, 0.85f, 0.28f };
        }
        particles_.push_back( p );
    }
}

void effects_simulator::spawn_weather( const frame_25d &frame, const float dt )
{
    const float vp_w = static_cast<float>( std::max( frame.viewport_w, 1 ) );
    const float vp_h = static_cast<float>( std::max( frame.viewport_h, 1 ) );
    if( frame.rain_intensity > 0.05f ) {
        spawn_accum_weather_ += dt * ( 80.0f + frame.rain_intensity * 260.0f );
        while( spawn_accum_weather_ >= 1.0f && particles_.size() < MAX_PARTICLES ) {
            spawn_accum_weather_ -= 1.0f;
            const float px = rand_01() * vp_w;
            const float py = rand_01() * vp_h;
            if( !is_outdoor_px( frame, px, py ) ) {
                continue;
            }
            active_particle p;
            p.x = px;
            p.y = py;
            p.vx = -165.0f;
            p.vy = 540.0f + rand_01() * 140.0f;
            p.size = 1.6f;
            p.aspect = 7.5f + rand_01() * 3.0f;
            p.angle_rad = 0.29f;
            p.life = 0.28f + rand_01() * 0.20f;
            p.kind = 1.0f;
            p.color = { 0.72f, 0.86f, 1.05f, 0.36f * frame.rain_intensity };
            particles_.push_back( p );
        }
    } else if( frame.snow_intensity > 0.05f ) {
        spawn_accum_weather_ += dt * ( 35.0f + frame.snow_intensity * 90.0f );
        while( spawn_accum_weather_ >= 1.0f && particles_.size() < MAX_PARTICLES ) {
            spawn_accum_weather_ -= 1.0f;
            const float px = rand_01() * vp_w;
            const float py = rand_01() * vp_h;
            if( !is_outdoor_px( frame, px, py ) ) {
                continue;
            }
            active_particle p;
            p.x = px;
            p.y = py;
            p.vx = -18.0f + ( rand_01() - 0.5f ) * 22.0f;
            p.vy = 42.0f + rand_01() * 30.0f;
            p.size = 2.0f + rand_01() * 2.4f;
            p.life = 1.8f + rand_01() * 1.6f;
            p.kind = 0.0f;
            p.color = { 0.95f, 0.98f, 1.05f, 0.65f * frame.snow_intensity };
            particles_.push_back( p );
        }
    }
}

void effects_simulator::update( const frame_25d &frame, const bool enabled,
                                std::vector<gpu_particle_instance> &out )
{
    out.clear();
    if( !enabled ) {
        last_time_sec_ = frame.time_sec;
        return;
    }

    const float dt = last_time_sec_ < 0.0f
                     ? 0.016f
                     : std::clamp( frame.time_sec - last_time_sec_, 0.0f, 0.1f );
    last_time_sec_ = frame.time_sec;

    for( const shockwave_25d &sw : frame.shockwaves ) {
        if( shockwaves_.size() >= MAX_SHOCKWAVES ) {
            break;
        }
        shockwaves_.push_back( { sw.x, sw.y, std::max( sw.radius, 24.0f ), 0.0f, 0.45f, sw.strength } );
    }

    spawn_ambient_and_fire( frame, dt );
    spawn_weather( frame, dt );

    std::size_t write_i = 0;
    for( std::size_t i = 0; i < particles_.size(); ++i ) {
        active_particle &p = particles_[i];
        p.age += dt;
        if( p.age >= p.life ) {
            continue;
        }
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        const float t = p.age / std::max( p.life, 1.0e-4f );
        const float env = std::sin( t * 3.14159265f );

        gpu_particle_instance inst{};
        inst.pos_size[0] = p.x;
        inst.pos_size[1] = p.y;
        inst.pos_size[2] = p.size;
        inst.pos_size[3] = p.size * p.aspect;
        inst.color[0] = p.color[0];
        inst.color[1] = p.color[1];
        inst.color[2] = p.color[2];
        inst.color[3] = p.color[3] * env;
        inst.params[0] = p.angle_rad;
        inst.params[1] = p.kind;
        inst.params[2] = 1.0f;
        inst.params[3] = t;
        out.push_back( inst );
        particles_[write_i++] = p;
    }
    particles_.resize( write_i );

    std::size_t write_sw = 0;
    for( std::size_t i = 0; i < shockwaves_.size(); ++i ) {
        active_shockwave &sw = shockwaves_[i];
        sw.age += dt;
        if( sw.age >= sw.life ) {
            continue;
        }
        const float t = sw.age / std::max( sw.life, 1.0e-4f );
        const float rad = sw.max_radius * ( 0.15f + 0.85f * std::sqrt( t ) );
        gpu_particle_instance inst{};
        inst.pos_size[0] = sw.x;
        inst.pos_size[1] = sw.y;
        inst.pos_size[2] = rad;
        inst.pos_size[3] = rad;
        inst.color[0] = 1.8f;
        inst.color[1] = 1.3f;
        inst.color[2] = 0.7f;
        inst.color[3] = ( 1.0f - t ) * std::clamp( sw.strength, 0.2f, 1.5f );
        inst.params[0] = 0.0f;
        inst.params[1] = 2.0f;
        inst.params[2] = 1.0f;
        inst.params[3] = t;
        out.push_back( inst );
        shockwaves_[write_sw++] = sw;
    }
    shockwaves_.resize( write_sw );
}

void effects_simulator::clear() noexcept
{
    particles_.clear();
    shockwaves_.clear();
    last_time_sec_ = -1.0f;
    spawn_accum_weather_ = 0.0f;
    spawn_accum_ambient_ = 0.0f;
    spawn_accum_fire_ = 0.0f;
}

} // namespace render25d

#endif // TILES
