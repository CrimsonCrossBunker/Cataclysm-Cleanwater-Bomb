#include "domains/character/char_progression_social_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#if defined(TILES)

#include "legacy_frontends/sdl/pixel_minimap.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

#include "avatar.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/game/viewer.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/pixel_minimap_projectors.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

const point total_tiles_count = { MAX_VIEW_DISTANCE * 2 + 1, MAX_VIEW_DISTANCE * 2 + 1 };

point get_pixel_size( const point &tile_size, pixel_minimap_mode mode )
{
    switch( mode ) {
        case pixel_minimap_mode::solid:
            return tile_size;

        case pixel_minimap_mode::squares:
            return { std::max( tile_size.x - 1, 1 ), std::max( tile_size.y - 1, 1 ) };

        case pixel_minimap_mode::dots:
            return { point::south_east };
    }

    return {};
}

/// Returns a number in range [0..1]. The range lasts for @param phase_length_ms (milliseconds).
float get_animation_phase( int phase_length_ms )
{
    if( phase_length_ms == 0 ) {
        return 0.0f;
    }

    return std::fmod<float>( GetTicks(), phase_length_ms ) / phase_length_ms;
}

SDL_Color get_map_color_at( const map &here, const tripoint_bub_ms &p )
{
    if( const optional_vpart_position vp = here.veh_at( p ) ) {
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile(
                                     vp->vehicle(), vp->mount_pos3() );
        return curses_color_to_SDL( vd.color );
    }

    if( const furn_id &fid = here.furn( p ) ) {
        return curses_color_to_SDL( fid->color( calendar::turn ) );
    }

    return curses_color_to_SDL( here.ter( p )->color( calendar::turn ) );
}

SDL_Color lit_minimap_color( const map &here, const tripoint_bub_ms &p,
                             const lit_level lighting, const bool nv_goggle,
                             const int brightness )
{
    SDL_Color color = get_map_color_at( here, p );
    if( nv_goggle ) {
        color = lighting == lit_level::LOW ? color_pixel_nightvision( color )
                : color_pixel_overexposed( color );
    } else if( lighting == lit_level::LOW ) {
        color = color_pixel_grayscale( color );
    }
    return adjust_color_brightness( color, brightness );
}

ccb::session::Rgba8 sdl_to_rgba8( const SDL_Color &c ) noexcept
{
    return ccb::session::Rgba8{ c.r, c.g, c.b, c.a };
}

SDL_Color rgba8_to_sdl( const ccb::session::Rgba8 &c ) noexcept
{
    return SDL_Color{ c.r, c.g, c.b, c.a };
}

bool is_hostile_beacon_critter( const Creature &critter, const avatar &you )
{
    if( const monster *const m = dynamic_cast<const monster *>( &critter ) ) {
        const monster_attitude matt = m->attitude( &you );
        return ( MATT_ATTACK == matt || MATT_FOLLOW == matt ) &&
               !m->has_flag( mon_flag_APPEARS_NEUTRAL );
    }
    return false;
}

std::uint64_t hash_combine_u64( std::uint64_t h, const std::uint64_t v ) noexcept
{
    h ^= v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 );
    return h;
}

void compute_beacon_pulse( const int indicator_length, int &flicker, int &mixture )
{
    flicker = 100;
    mixture = 0;

    if( indicator_length <= 0 ) {
        return;
    }
    const float t = get_animation_phase( indicator_length );
    const float s = std::sin( 2 * M_PI * t );

    // Determine the size of the final output indicator based on brightness and phase.
    flicker = lerp_clamped( 25, 100, ( s + 1.0f ) / 2 );
    mixture = lerp_clamped( 0, 100, std::max( s, 0.0f ) );
}

} // namespace

std::shared_ptr<const ccb::session::RenderMinimapSnapshot> capture_minimap_snapshot(
    const map &here, const avatar &you, const creature_tracker &creatures,
    const tripoint_bub_ms &center, const int brightness,
    std::uint64_t &cached_tile_key,
    std::shared_ptr<const ccb::session::RenderMinimapSnapshot> &cached_snap )
{
    const level_cache &access_cache = here.access_cache( center.z() );
    const bool nv_goggle = ccb::domains::character::get_vision_modes( you )[NV_GOGGLES];
    const tripoint_abs_ms abs_origin = here.get_abs( tripoint_bub_ms::zero );
    std::uint64_t tile_key = 0x517cc1b727220a95ULL;
    tile_key = hash_combine_u64( tile_key, static_cast<std::uint64_t>( center.x() ) );
    tile_key = hash_combine_u64( tile_key, static_cast<std::uint64_t>( center.y() ) );
    tile_key = hash_combine_u64( tile_key, static_cast<std::uint64_t>( center.z() ) );
    tile_key = hash_combine_u64( tile_key, static_cast<std::uint64_t>( abs_origin.x() ) );
    tile_key = hash_combine_u64( tile_key, static_cast<std::uint64_t>( abs_origin.y() ) );
    tile_key = hash_combine_u64( tile_key,
                                 static_cast<std::uint64_t>( to_turn<int>( calendar::turn ) ) );
    tile_key = hash_combine_u64( tile_key, access_cache.lightmap_generation );
    tile_key = hash_combine_u64( tile_key, access_cache.visibility_generation );
    tile_key = hash_combine_u64( tile_key, here.seen_generation() );
    tile_key = hash_combine_u64( tile_key, static_cast<std::uint64_t>( brightness ) );
    tile_key = hash_combine_u64( tile_key, nv_goggle ? 1ULL : 0ULL );
    tile_key = hash_combine_u64( tile_key,
                                 static_cast<std::uint64_t>( season_of_year( calendar::turn ) ) );

    const point_rel_ms start( center.x() - total_tiles_count.x / 2,
                              center.y() - total_tiles_count.y / 2 );
    const int x_lo = std::max( 0, -start.x() );
    const int x_hi = std::min( total_tiles_count.x, MAPSIZE_X - start.x() );
    const int y_lo = std::max( 0, -start.y() );
    const int y_hi = std::min( total_tiles_count.y, MAPSIZE_Y - start.y() );
    std::vector<ccb::session::RenderMinimapBeacon> beacons;
    auto consider_beacon = [&]( const Creature &critter ) {
        if( critter.is_dead_state() ) {
            return;
        }
        const tripoint_bub_ms p = critter.pos_bub( here );
        if( p.z() != center.z() || !here.inbounds( p ) ) {
            return;
        }
        const int gx = p.x() - start.x();
        const int gy = p.y() - start.y();
        if( gx < x_lo || gx >= x_hi || gy < y_lo || gy >= y_hi ) {
            return;
        }
        const lit_level lighting = access_cache.visibility_cache[p.x()][p.y()];
        if( lighting == lit_level::DARK || lighting == lit_level::BLANK ) {
            return;
        }
        if( !you.sees( here, critter ) ) {
            return;
        }
        ccb::session::RenderMinimapBeacon b;
        b.grid_x = static_cast<std::uint16_t>( gx );
        b.grid_y = static_cast<std::uint16_t>( gy );
        b.base_color = sdl_to_rgba8( curses_color_to_SDL( critter.symbol_color() ) );
        b.hostile_pulse = is_hostile_beacon_critter( critter, you );
        beacons.push_back( b );
    };
    consider_beacon( you );
    for( const npc &guy : creatures.all_npcs() ) {
        consider_beacon( guy );
    }
    for( const monster &mon : creatures.all_monsters() ) {
        consider_beacon( mon );
    }
    std::sort( beacons.begin(), beacons.end(),
               []( const ccb::session::RenderMinimapBeacon &a,
                   const ccb::session::RenderMinimapBeacon &b ) {
        return a.grid_y != b.grid_y ? a.grid_y < b.grid_y : a.grid_x < b.grid_x;
    } );

    const bool tiles_fresh = cached_snap && cached_tile_key == tile_key;
    if( tiles_fresh && cached_snap->beacons.size() == beacons.size() ) {
        bool same_beacons = true;
        for( std::size_t i = 0; i < beacons.size(); ++i ) {
            const auto &a = cached_snap->beacons[i];
            const auto &b = beacons[i];
            if( a.grid_x != b.grid_x || a.grid_y != b.grid_y ||
                a.base_color != b.base_color || a.hostile_pulse != b.hostile_pulse ) {
                same_beacons = false;
                break;
            }
        }
        if( same_beacons ) {
            return cached_snap;
        }
    }

    auto snap = std::make_shared<ccb::session::RenderMinimapSnapshot>();
    snap->center = center;
    snap->grid_width = total_tiles_count.x;
    snap->grid_height = total_tiles_count.y;
    snap->cache_key = tile_key;
    if( tiles_fresh ) {
        snap->tiles = cached_snap->tiles;
    } else {
        snap->tiles.reserve( 2048 );
        for( int y = y_lo; y < y_hi; ++y ) {
            const int py = start.y() + y;
            for( int x = x_lo; x < x_hi; ++x ) {
                const int px = start.x() + x;
                const lit_level lighting = access_cache.visibility_cache[px][py];
                if( lighting == lit_level::DARK || lighting == lit_level::BLANK ) {
                    continue;
                }
                const tripoint_bub_ms p( px, py, center.z() );
                const SDL_Color color = lit_minimap_color(
                                            here, p, lighting, nv_goggle, brightness );
                snap->tiles.push_back( ccb::session::RenderMinimapTile{
                    static_cast<std::uint16_t>( x ),
                    static_cast<std::uint16_t>( y ),
                    sdl_to_rgba8( color )
                } );
            }
        }
    }
    snap->beacons = std::move( beacons );
    cached_tile_key = tile_key;
    cached_snap = snap;
    return snap;
}

pixel_minimap::pixel_minimap( const SDL_Renderer_Ptr &renderer,
                              const GeometryRenderer_Ptr &/* geometry */ ) :
    renderer( renderer ),
    type( pixel_minimap_type::ortho ),
    screen_rect{ 0, 0, 0, 0 }
{
}

pixel_minimap::~pixel_minimap() = default;

void pixel_minimap::set_type( pixel_minimap_type type )
{
    if( this->type != type ) {
        this->type = type;
        reset();
    }
}

void pixel_minimap::set_settings( const pixel_minimap_settings &settings )
{
    this->settings = settings;
    reset();
}

void pixel_minimap::set_screen_rect( const SDL_Rect &screen_rect,
                                     const bool force_scale_to_fit )
{
    if( this->screen_rect == screen_rect &&
        forced_scale_to_fit == force_scale_to_fit &&
        projector ) {
        return;
    }

    this->screen_rect = screen_rect;
    forced_scale_to_fit = force_scale_to_fit;

    projector = create_projector( screen_rect );
    pixel_size = get_pixel_size( projector->get_tile_size(), settings.mode );

    const point size_on_screen = projector->get_tiles_size( total_tiles_count );

    if( forced_scale_to_fit ) {
        // HUD frames fill screen_rect directly across both axes.
        transform_.dest_rect = screen_rect;
        transform_.origin_x = static_cast<float>( screen_rect.x );
        transform_.origin_y = static_cast<float>( screen_rect.y );
        transform_.scale_x = static_cast<float>( screen_rect.w ) / size_on_screen.x;
        transform_.scale_y = static_cast<float>( screen_rect.h ) / size_on_screen.y;
    } else {
        transform_ = compute_minimap_transform(
                         size_on_screen, screen_rect, settings.scale_to_fit );
    }
}

void pixel_minimap::reset()
{
    projector.reset();
    geometry_batch_.clear();
    beacons_.clear();
}

void pixel_minimap::collect_minimap_geometry_from_snapshot(
    const ccb::session::RenderMinimapSnapshot &snap,
    const SDL_Rect &effective_clip, const SDL_Color &bg_color )
{
    const int clip_left = effective_clip.x;
    const int clip_top = effective_clip.y;
    const int clip_right = effective_clip.x + effective_clip.w;
    const int clip_bottom = effective_clip.y + effective_clip.h;

    const int indicator_length = settings.beacon_blink_interval * 200;
    int flicker = 100;
    int mixture = 0;
    compute_beacon_pulse( indicator_length, flicker, mixture );

    const point tile_size = projector->get_tile_size();
    const int native_beacon_w = std::max( tile_size.x * settings.beacon_size / 2, 2 );
    const int native_beacon_h = std::max( tile_size.y * settings.beacon_size / 2, 2 );
    const point scaled_beacon_size(
        std::max( static_cast<int>( std::lround( native_beacon_w * transform_.scale_x ) ), 1 ),
        std::max( static_cast<int>( std::lround( native_beacon_h * transform_.scale_y ) ), 1 ) );

    bool has_run = false;
    int run_x = 0;
    int run_y = 0;
    int run_end_x = 0;
    int run_h = 0;
    SDL_Color run_color{};
    const auto flush_run = [&]() {
        if( !has_run ) {
            return;
        }
        geometry_batch_.append_quad( static_cast<float>( run_x ),
                                     static_cast<float>( run_y ),
                                     static_cast<float>( run_end_x - run_x ),
                                     static_cast<float>( run_h ),
                                     to_fcolor( run_color ) );
        has_run = false;
    };

    for( const ccb::session::RenderMinimapTile &tile : snap.tiles ) {
        const point native_pos = projector->get_tile_pos(
        { static_cast<int>( tile.grid_x ), static_cast<int>( tile.grid_y ) },
        total_tiles_count );
        const point screen_pos(
            snap_to_pixel( transform_.origin_x, transform_.scale_x, native_pos.x ),
            snap_to_pixel( transform_.origin_y, transform_.scale_y, native_pos.y ) );
        const point screen_end(
            snap_to_pixel( transform_.origin_x, transform_.scale_x,
                           native_pos.x + pixel_size.x ),
            snap_to_pixel( transform_.origin_y, transform_.scale_y,
                           native_pos.y + pixel_size.y ) );
        const point quad_size( std::max( screen_end.x - screen_pos.x, 1 ),
                               std::max( screen_end.y - screen_pos.y, 1 ) );
        if( screen_pos.x + quad_size.x > clip_left && screen_pos.x < clip_right &&
            screen_pos.y + quad_size.y > clip_top && screen_pos.y < clip_bottom ) {
            const SDL_Color color = rgba8_to_sdl( tile.color );
            if( color != bg_color ) {
                if( has_run && color == run_color && screen_pos.y == run_y &&
                    quad_size.y == run_h && screen_pos.x == run_end_x ) {
                    run_end_x = screen_pos.x + quad_size.x;
                } else {
                    flush_run();
                    has_run = true;
                    run_x = screen_pos.x;
                    run_y = screen_pos.y;
                    run_end_x = screen_pos.x + quad_size.x;
                    run_h = quad_size.y;
                    run_color = color;
                }
            }
        }
    }
    flush_run();

    for( const ccb::session::RenderMinimapBeacon &b : snap.beacons ) {
        if( indicator_length > 0 ) {
            has_blinking_beacons_ = true;
        }
        const point native_pos = projector->get_tile_pos(
        { static_cast<int>( b.grid_x ), static_cast<int>( b.grid_y ) },
        total_tiles_count );
        const point screen_pos(
            snap_to_pixel( transform_.origin_x, transform_.scale_x, native_pos.x ),
            snap_to_pixel( transform_.origin_y, transform_.scale_y, native_pos.y ) );
        if( screen_pos.x + scaled_beacon_size.x >= clip_left &&
            screen_pos.x - scaled_beacon_size.x < clip_right &&
            screen_pos.y + scaled_beacon_size.y >= clip_top &&
            screen_pos.y - scaled_beacon_size.y < clip_bottom ) {
            const SDL_Rect critter_rect{
                screen_pos.x, screen_pos.y, scaled_beacon_size.x, scaled_beacon_size.y
            };
            SDL_Color critter_color = rgba8_to_sdl( b.base_color );
            if( b.hostile_pulse ) {
                const SDL_Color red_pixel = SDL_Color{ 0xFF, 0x0, 0x0, 0xFF };
                critter_color = adjust_color_brightness(
                                    mix_colors( critter_color, red_pixel, mixture ), flicker );
            }
            beacons_.push_back( beacon{ critter_rect, critter_color } );
        }
    }
}

void pixel_minimap::draw_from_snapshot( const SDL_Rect &screen_rect,
                                        const ccb::session::RenderMinimapSnapshot &snap,
                                        const bool force_scale_to_fit )
{
    if( !renderer || screen_rect.w <= 0 || screen_rect.h <= 0 ) {
        return;
    }

    set_screen_rect( screen_rect, force_scale_to_fit );
    if( transform_.dest_rect.w <= 0 || transform_.dest_rect.h <= 0 ) {
        has_blinking_beacons_ = false;
        return;
    }

    if( renderer_boundary_recovery_pending() ) {
        display_buffer_scope_signal_recovery_required();
        throw std::runtime_error(
            "pixel_minimap::draw: renderer boundary recovery pending" );
    }

    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "pixel_minimap::draw: variant_pass refused boundary" );
        }
    }

    const bool had_caller_clip = RenderIsClipEnabled( renderer );
    SDL_Rect caller_clip{ 0, 0, 0, 0 };
    SDL_Rect effective_clip = transform_.dest_rect;
    if( had_caller_clip ) {
        RenderGetClipRect( renderer, &caller_clip );
        if( !GetRectIntersection( caller_clip, transform_.dest_rect, effective_clip ) ) {
            has_blinking_beacons_ = false;
            return;
        }
    }

    const SDL_Color bg_color{
        static_cast<Uint8>( pixel_minimap_r ),
        static_cast<Uint8>( pixel_minimap_g ),
        static_cast<Uint8>( pixel_minimap_b ),
        static_cast<Uint8>( pixel_minimap_a )
    };

    geometry_batch_.clear();
    beacons_.clear();
    has_blinking_beacons_ = false;

    geometry_batch_.append_quad( static_cast<float>( transform_.dest_rect.x ),
                                 static_cast<float>( transform_.dest_rect.y ),
                                 static_cast<float>( transform_.dest_rect.w ),
                                 static_cast<float>( transform_.dest_rect.h ),
                                 to_fcolor( bg_color ) );

    collect_minimap_geometry_from_snapshot( snap, effective_clip, bg_color );

    for( const beacon &b : beacons_ ) {
        append_beacon( geometry_batch_, b.rect, b.color, 3 );
    }

    SDL_BlendMode prior_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, prior_blend );
    const SDL_BlendMode desired_blend =
        bg_color.a < 0xFF ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE;
    const bool change_blend = prior_blend != desired_blend;

    const SDL_Rect *const restore_clip = had_caller_clip ? &caller_clip : nullptr;
    on_out_of_scope restore_render_state( [this, restore_clip, change_blend, prior_blend]() {
        RenderSetClipRect( renderer, restore_clip );
        if( change_blend ) {
            SetRenderDrawBlendMode( renderer, prior_blend );
        }
    } );

    RenderSetClipRect( renderer, &effective_clip );
    if( change_blend ) {
        SetRenderDrawBlendMode( renderer, desired_blend );
    }
    render_quad_batch( renderer, geometry_batch_ );
}

// Legacy single-threaded fallback (captures snapshot then renders from it)
void pixel_minimap::draw( const SDL_Rect &screen_rect, const tripoint_bub_ms &center,
                          const bool force_scale_to_fit )
{
    if( !g || !renderer || screen_rect.w <= 0 || screen_rect.h <= 0 ) {
        return;
    }
    std::uint64_t tmp_key = 0;
    std::shared_ptr<const ccb::session::RenderMinimapSnapshot> tmp_snap;
    const auto snap = capture_minimap_snapshot(
                          get_map(), get_avatar(), get_creature_tracker(),
                          center, settings.brightness, tmp_key, tmp_snap );
    if( snap ) {
        draw_from_snapshot( screen_rect, *snap, force_scale_to_fit );
    }
}

std::unique_ptr<pixel_minimap_projector> pixel_minimap::create_projector(
    const SDL_Rect &max_screen_rect )
const
{
    switch( type ) {
        case pixel_minimap_type::ortho:
            return std::make_unique<pixel_minimap_ortho_projector>(
                       total_tiles_count, max_screen_rect, settings.square_pixels );

        case pixel_minimap_type::iso:
            return std::make_unique<pixel_minimap_iso_projector>( total_tiles_count, max_screen_rect,
                    settings.square_pixels );
    }

    return nullptr;
}

#endif // TILES
