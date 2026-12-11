#if defined(TILES)
#include "legacy_frontends/sdl/tileset_loader.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/rect_range.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdl_version_wrappers.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

template<typename PixelConverter>
SDL_Surface_Ptr apply_color_filter( const SDL_Surface_Ptr &original,
                                    PixelConverter pixel_converter )
{
    cata_assert( original );
    SDL_Surface_Ptr surf = create_surface_32( original->w, original->h );
    cata_assert( surf );
    throwErrorIf( BlitSurface( original, nullptr, surf, nullptr ) != 0,
                  "SDL_BlitSurface failed" );

    SDL_Color *pix = static_cast<SDL_Color *>( surf->pixels );

    for( int y = 0, ey = surf->h; y < ey; ++y ) {
        for( int x = 0, ex = surf->w; x < ex; ++x, ++pix ) {
            if( pix->a == 0x00 ) {
                // This check significantly improves the performance since
                // vast majority of pixels in the tilesets are completely transparent.
                continue;
            }
            *pix = pixel_converter( *pix );
        }
    }

    return surf;
}

// Compute opaque bounds and the 3D silhouette within a sprite rect. The
// surface must be 32-bit RGBA (e.g. from create_surface_32). All coordinates
// are relative to the sprite rect origin; empty rows/columns stay -1.
sprite_alpha_scan compute_alpha_scan( const SDL_Surface_Ptr &surf, const SDL_Rect &rect )
{
    int min_x = rect.w; // NOLINT(cata-combine-locals-into-point)
    int min_y = rect.h;
    int max_x = -1; // NOLINT(cata-combine-locals-into-point)
    int max_y = -1;
    auto profile = std::make_shared<sprite_alpha_profile>();
    profile->top.assign( rect.w, -1 );
    profile->bottom.assign( rect.w, -1 );
    profile->left.assign( rect.h, -1 );
    profile->right.assign( rect.h, -1 );
    const int pitch = surf->pitch / 4;
    const Uint32 *pixels = static_cast<const Uint32 *>( surf->pixels );
    for( int y = 0; y < rect.h; ++y ) {
        for( int x = 0; x < rect.w; ++x ) {
            const Uint32 pixel = pixels[( rect.y + y ) * pitch + ( rect.x + x )];
            Uint8 r;
            Uint8 g;
            Uint8 b;
            Uint8 a;
            GetRGBA( pixel, surf, r, g, b, a );
            if( a > 0 ) {
                min_x = std::min( min_x, x );
                min_y = std::min( min_y, y );
                max_x = std::max( max_x, x );
                max_y = std::max( max_y, y );
                if( profile->top[x] < 0 ) {
                    profile->top[x] = y;
                }
                profile->bottom[x] = y;
                if( profile->left[y] < 0 ) {
                    profile->left[y] = x;
                }
                profile->right[y] = x;
            }
        }
    }
    if( max_x < 0 ) {
        return {};
    }
    sprite_alpha_scan result;
    result.bounds = { min_x, min_y, max_x - min_x + 1, max_y - min_y + 1 };
    result.profile = std::move( profile );
    return result;
}

bool is_contained( const SDL_Rect &smaller, const SDL_Rect &larger )
{
    return smaller.x >= larger.x &&
           smaller.y >= larger.y &&
           smaller.x + smaller.w <= larger.x + larger.w &&
           smaller.y + smaller.h <= larger.y + larger.h;
}

void quarantine_atlas_candidates(
    atlas_replay_quarantine *const quarantine, gpu_handle_graveyard &candidate_graveyard,
    const uint64_t renderer_instance_generation, const std::vector<texture> &cand_normal,
    const std::vector<texture> &cand_shadow, const std::vector<texture> &cand_night,
    const std::vector<texture> &cand_overexposed, const std::vector<texture> &cand_memory,
    const std::vector<texture> &cand_silhouette )
{
    if( !quarantine ) {
        return;
    }
    for( const std::vector<texture> *v : {
             &cand_normal, &cand_shadow, &cand_night,
             &cand_overexposed, &cand_memory, &cand_silhouette
         } ) {
        for( const texture &t : *v ) {
            candidate_graveyard.adopt( t.get_texture_ptr() );
        }
    }
    atlas_replay_quarantine::batch b;
    b.handles = std::move( candidate_graveyard );
    b.renderer_instance_generation = renderer_instance_generation;
    quarantine->add( std::move( b ) );
}

void build_default_item_highlight(
    const tileset &ts, const SDL_Renderer_Ptr &renderer,
    const std::function<std::shared_ptr<SDL_Texture>( SDL_Texture_Ptr )> &gate_fn,
    const int idx, std::vector<texture> &cand_normal )
{
    const Uint8 highlight_alpha = 127;
    const SDL_Surface_Ptr surface = create_surface_32( ts.get_tile_width(), ts.get_tile_height() );
    cata_assert( surface );
    throwErrorIf( FillRect( surface, nullptr, MapRGBA( surface, 0, 0, 127,
            highlight_alpha ) ) != 0, "SDL_FillRect failed" );
    cata_assert( idx >= 0 && idx < static_cast<int>( cand_normal.size() ) );
    cand_normal[idx] = texture(
                           gate_fn( CreateTextureFromSurface( renderer, surface ) ),
                           SDL_Rect{ 0, 0, ts.get_tile_width(), ts.get_tile_height() } );
}

} // namespace

void atlas_replay_quarantine::add( batch &&b )
{
    batches_.push_back( std::move( b ) );
}

void atlas_replay_quarantine::drain_live_renderer()
{
    for( batch &b : batches_ ) {
        b.handles.drain_live_renderer();
    }
    batches_.clear();
}

void atlas_replay_quarantine::abandon_pre_lost_renderer()
{
    for( batch &b : batches_ ) {
        b.handles.abandon();
    }
    batches_.clear();
}

std::shared_ptr<SDL_Texture> tileset_cache::loader::make_gated_atlas_texture(
    SDL_Texture_Ptr tex, atlas_replay_quarantine::gate abandon_gate )
{
    // Allocation can fail on the renderer even for a valid atlas.  Reject the
    // candidate before publishing null handles, including in release builds.
    throwErrorIf( !tex, "Failed to create tileset atlas texture" );
    return make_gated_texture( tex.release(), std::move( abandon_gate ) );
}

void tileset_cache::loader::copy_surface_to_texture( const SDL_Surface_Ptr &surf,
        const point &offset, std::vector<texture> &target,
        const std::vector<sprite_alpha_scan> &opaque_scans,
        const atlas_replay_quarantine::gate &abandon_gate )
{
    cata_assert( surf );
    const rect_range<SDL_Rect> input_range( sprite_width, sprite_height,
                                            point( surf->w / sprite_width,
                                                    surf->h / sprite_height ) );

    const std::shared_ptr<SDL_Texture> texture_ptr =
        make_gated_atlas_texture( CreateTextureFromSurface( renderer, surf ), abandon_gate );
    cata_assert( texture_ptr );
    ++texture_count;
    atlas_payload_bytes += static_cast<uint64_t>( surf->w ) * static_cast<uint64_t>( surf->h ) * 4;

    for( const SDL_Rect rect : input_range ) {
        cata_assert( offset.x % sprite_width == 0 );
        cata_assert( offset.y % sprite_height == 0 );
        const point pos( offset + point( rect.x, rect.y ) );
        cata_assert( pos.x % sprite_width == 0 );
        cata_assert( pos.y % sprite_height == 0 );
        const size_t index = this->offset + ( pos.x / sprite_width ) + ( pos.y / sprite_height ) *
                             ( tile_atlas_width / sprite_width );
        cata_assert( index < target.size() );
        cata_assert( target[index].dimension() == std::make_pair( 0, 0 ) );
        const size_t in_chunk = ( rect.x / sprite_width ) + ( rect.y / sprite_height ) *
                                ( surf->w / sprite_width );
        const sprite_alpha_scan fallback{ { 0, 0, rect.w, rect.h }, nullptr };
        const sprite_alpha_scan &scan = in_chunk < opaque_scans.size()
                                        ? opaque_scans[in_chunk] : fallback;
        target[index] = texture( texture_ptr, rect, scan.bounds, scan.profile );
    }
}

void tileset_cache::loader::create_textures_from_tile_atlas( const SDL_Surface_Ptr &tile_atlas,
        const point &offset, const tile_value_targets &targets,
        const atlas_replay_quarantine::gate &abandon_gate )
{
    cata_assert( tile_atlas );
    cata_assert( targets.normal && targets.shadow && targets.night && targets.overexposed
                 && targets.memory && targets.silhouette );

    SDL_Surface_Ptr scan_surf = create_surface_32( tile_atlas->w, tile_atlas->h );
    throwErrorIf( BlitSurface( tile_atlas, nullptr, scan_surf, nullptr ) != 0,
                  "SDL_BlitSurface failed" );

    const rect_range<SDL_Rect> scan_range( sprite_width, sprite_height,
                                           point( tile_atlas->w / sprite_width,
                                                   tile_atlas->h / sprite_height ) );
    const int chunk_cols = tile_atlas->w / sprite_width;
    std::vector<sprite_alpha_scan> opaque_scans( static_cast<size_t>( chunk_cols ) *
            ( tile_atlas->h / sprite_height ) );
    for( const SDL_Rect rect : scan_range ) {
        opaque_scans[( rect.x / sprite_width ) + ( rect.y / sprite_height ) * chunk_cols] =
            compute_alpha_scan( scan_surf, rect );
    }

    using tiles_pixel_color_entry = std::tuple<std::vector<texture>*, std::string, bool>;
    std::array<tiles_pixel_color_entry, 6> tile_values_data = {{
            { std::make_tuple( targets.normal, "color_pixel_none", bake_plan.normal ) },
            { std::make_tuple( targets.shadow, "color_pixel_grayscale", bake_plan.shadow ) },
            { std::make_tuple( targets.night, "color_pixel_nightvision", bake_plan.night ) },
            { std::make_tuple( targets.overexposed, "color_pixel_overexposed", bake_plan.overexposed ) },
            { std::make_tuple( targets.memory, memory_map_mode, bake_plan.memory ) },
            { std::make_tuple( targets.silhouette, "color_pixel_silhouette", bake_plan.silhouette ) }
        }
    };
    for( tiles_pixel_color_entry &entry : tile_values_data ) {
        if( !std::get<2>( entry ) ) {
            continue;
        }
        std::vector<texture> *tile_values = std::get<0>( entry );
        color_pixel_function_pointer color_pixel_function =
            get_color_pixel_function( std::get<1>( entry ) );
        if( !color_pixel_function ) {
            copy_surface_to_texture( scan_surf, offset, *tile_values, opaque_scans, abandon_gate );
        } else {
            copy_surface_to_texture( apply_color_filter( tile_atlas, color_pixel_function ), offset,
                                     *tile_values, opaque_scans, abandon_gate );
        }
    }
}

void tileset_cache::loader::read_image_dimensions( const cata_path &img_path,
        const int kr, const int kg, const int kb )
{
    cata_assert( sprite_width > 0 );
    cata_assert( sprite_height > 0 );
    const SDL_Surface_Ptr tile_atlas = load_image( img_path.get_unrelative_path().u8string().c_str() );
    cata_assert( tile_atlas );
    tile_atlas_width = tile_atlas->w;

    const int expected_tilecount = ( tile_atlas->w / sprite_width ) *
                                   ( tile_atlas->h / sprite_height );

    atlas_replay_descriptor desc;
    desc.image_path_u8 = img_path.get_unrelative_path().u8string();
    desc.color_key_r = kr;
    desc.color_key_g = kg;
    desc.color_key_b = kb;
    desc.sprite_width = sprite_width;
    desc.sprite_height = sprite_height;
    desc.atlas_offset = offset;
    desc.expected_tilecount = expected_tilecount;
    ts.append_atlas_descriptor( std::move( desc ) );

    size = expected_tilecount;
}

atlas_upload_interrupt tileset_cache::loader::upload_atlases( tileset &ts,
        const SDL_Renderer_Ptr &renderer,
        const std::string &memory_map_mode,
        const uint64_t filter_fingerprint,
        const atlas_bake_plan &plan,
        const std::vector<atlas_replay_descriptor> &descriptors,
        const uint64_t renderer_instance_generation,
        const uint64_t gpu_textures_generation,
        const bool pump_events,
        const atlas_upload_poll &poll,
        atlas_replay_quarantine *const quarantine )
{
    const std::chrono::steady_clock::time_point upload_started = std::chrono::steady_clock::now();
    int total = 0;
    for( const atlas_replay_descriptor &d : descriptors ) {
        total += d.expected_tilecount;
    }
    const std::optional<int> highlight_idx = ts.get_default_item_highlight_index();
    const int highlight_extra = highlight_idx ? 1 : 0;

    std::vector<texture> cand_normal( total + highlight_extra );
    std::vector<texture> cand_shadow( plan.shadow ? total : 0 );
    std::vector<texture> cand_night( plan.night ? total : 0 );
    std::vector<texture> cand_overexposed( plan.overexposed ? total : 0 );
    std::vector<texture> cand_memory( plan.memory ? total : 0 );
    std::vector<texture> cand_silhouette( plan.silhouette ? total : 0 );

    gpu_handle_graveyard candidate_graveyard;
    const atlas_replay_quarantine::gate abandon_gate = candidate_graveyard.current_gate();
    bool committed = false;
    on_out_of_scope capture_guard( [&]() {
        if( !committed ) {
            quarantine_atlas_candidates( quarantine, candidate_graveyard,
                                         renderer_instance_generation, cand_normal, cand_shadow,
                                         cand_night, cand_overexposed, cand_memory,
                                         cand_silhouette );
        }
    } );

    loader uploader( ts, renderer, memory_map_mode, filter_fingerprint );
    uploader.bake_plan = plan;
    tile_value_targets targets;
    targets.normal = &cand_normal;
    targets.shadow = &cand_shadow;
    targets.night = &cand_night;
    targets.overexposed = &cand_overexposed;
    targets.memory = &cand_memory;
    targets.silhouette = &cand_silhouette;

    for( const atlas_replay_descriptor &desc : descriptors ) {
        if( poll ) {
            const atlas_upload_interrupt interrupt = poll();
            if( interrupt != atlas_upload_interrupt::none ) {
                return interrupt;
            }
        }
        const atlas_upload_interrupt interrupt =
            uploader.upload_one_atlas( desc, targets, pump_events, abandon_gate, poll );
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
    }

    if( poll ) {
        const atlas_upload_interrupt interrupt = poll();
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
    }
    if( highlight_idx ) {
        build_default_item_highlight( ts, renderer, [&abandon_gate]( SDL_Texture_Ptr tex ) {
            return make_gated_atlas_texture( std::move( tex ), abandon_gate );
        }, *highlight_idx, cand_normal );
    }
    if( poll ) {
        const atlas_upload_interrupt interrupt = poll();
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
    }

    ts.tile_values = std::move( cand_normal );
    ts.shadow_tile_values = std::move( cand_shadow );
    ts.night_tile_values = std::move( cand_night );
    ts.overexposed_tile_values = std::move( cand_overexposed );
    ts.memory_tile_values = std::move( cand_memory );
    ts.silhouette_tile_values = std::move( cand_silhouette );
    ts.clear_tinted_tiles();

    ts.set_upload_generations( renderer_instance_generation, gpu_textures_generation );
    ts.set_memory_map_mode_at_upload( memory_map_mode );
    ts.set_bake_plan_at_upload( plan );
    ts.set_filter_fingerprint_at_upload( filter_fingerprint );
    const int64_t elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - upload_started ).count();
    const SDLVersionInfo sdl_version = GetLinkedSDLVersion();
    DebugLog( D_INFO, DC_ALL ) << "atlas upload: tileset=" << ts.get_tileset_id()
                               << " renderer=" << GetRendererName( renderer )
                               << " gpu_backend=" << GetGPUBackendName( renderer )
                               << " sdl=" << sdl_version.major << "." << sdl_version.minor
                               << "." << sdl_version.patch
                               << " textures=" << uploader.texture_count
                               << " atlas_payload_bytes=" << uploader.atlas_payload_bytes
                               << " baked=" << bake_plan_summary( plan )
                               << " mode=" << memory_map_mode
                               << " gen=" << renderer_instance_generation << "/"
                               << gpu_textures_generation
                               << " ms=" << elapsed_ms;
    committed = true;
    return atlas_upload_interrupt::none;
}

atlas_upload_interrupt tileset_cache::loader::upload_one_atlas( const atlas_replay_descriptor &desc,
        const tile_value_targets &targets, const bool pump_events,
        const atlas_replay_quarantine::gate &abandon_gate, const atlas_upload_poll &poll )
{
    cata_assert( desc.sprite_width > 0 );
    cata_assert( desc.sprite_height > 0 );

    SDL_Surface_Ptr tile_atlas = load_image( desc.image_path_u8.c_str() );
    cata_assert( tile_atlas );

    if( desc.color_key_r >= 0 && desc.color_key_r <= 255
        && desc.color_key_g >= 0 && desc.color_key_g <= 255
        && desc.color_key_b >= 0 && desc.color_key_b <= 255 ) {
        const Uint32 key = MapRGB( tile_atlas, 0, 0, 0 );
        throwErrorIf( SetColorKey( tile_atlas, 1, key ) != 0,
                      "SDL_SetColorKey failed" );
        throwErrorIf( SetSurfaceRLE( tile_atlas, 1 ), "SDL_SetSurfaceRLE failed" );
    }

    int max_tex_w = 0;
    int max_tex_h = 0;
    throwErrorIf( !GetRendererMaxTextureSize( renderer, &max_tex_w, &max_tex_h ),
                  "GetRendererMaxTextureSize failed" );
    if( IsRendererSoftware( renderer ) ) {
        max_tex_w = desc.sprite_width;
        max_tex_h = desc.sprite_height;
    }

    const int min_tile_xcount = 128;
    const int min_tile_ycount = min_tile_xcount * 2;
    if( max_tex_w == 0 ) {
        max_tex_w = desc.sprite_width * min_tile_xcount;
        DebugLog( D_INFO, DC_ALL ) << "Renderer max_texture_width was 0. Changed to " << max_tex_w;
    } else {
        throwErrorIf( max_tex_w < desc.sprite_width,
                      "Maximal texture width is smaller than tile width" );
    }
    if( max_tex_h == 0 ) {
        max_tex_h = desc.sprite_height * min_tile_ycount;
        DebugLog( D_INFO, DC_ALL ) << "Renderer max_texture_height was 0. Changed to " << max_tex_h;
    } else {
        throwErrorIf( max_tex_h < desc.sprite_height,
                      "Maximal texture height is smaller than tile height" );
    }

    const int max_tile_xcount = max_tex_w / desc.sprite_width;
    const int max_tile_ycount = max_tex_h / desc.sprite_height;
    const rect_range<SDL_Rect> output_range(
        max_tile_xcount * desc.sprite_width,
        max_tile_ycount * desc.sprite_height,
        point( divide_round_up( tile_atlas->w, max_tex_w ),
               divide_round_up( tile_atlas->h, max_tex_h ) ) );

    sprite_width = desc.sprite_width;
    sprite_height = desc.sprite_height;
    offset = desc.atlas_offset;
    tile_atlas_width = tile_atlas->w;

    for( const SDL_Rect sub_rect : output_range ) {
        if( poll ) {
            const atlas_upload_interrupt interrupt = poll();
            if( interrupt != atlas_upload_interrupt::none ) {
                return interrupt;
            }
        }
        cata_assert( sub_rect.x % desc.sprite_width == 0 );
        cata_assert( sub_rect.y % desc.sprite_height == 0 );
        cata_assert( sub_rect.w % desc.sprite_width == 0 );
        cata_assert( sub_rect.h % desc.sprite_height == 0 );
        SDL_Surface_Ptr smaller_surf;

        if( !is_contained( SDL_Rect{ 0, 0, tile_atlas->w, tile_atlas->h }, sub_rect ) ) {
            const int w = std::min( tile_atlas->w - sub_rect.x, sub_rect.w );
            const int h = std::min( tile_atlas->h - sub_rect.y, sub_rect.h );
            smaller_surf = ::create_surface_32( w, h );
            cata_assert( smaller_surf );
            const SDL_Rect inp{ sub_rect.x, sub_rect.y, w, h };
            throwErrorIf( BlitSurface( tile_atlas, &inp, smaller_surf,
                                       nullptr ) != 0, "SDL_BlitSurface failed" );
        }
        const SDL_Surface_Ptr &surf_to_use = smaller_surf ? smaller_surf : tile_atlas;
        cata_assert( surf_to_use );

        create_textures_from_tile_atlas( surf_to_use, point( sub_rect.x, sub_rect.y ), targets,
                                         abandon_gate );
        if( pump_events ) {
            inp_mngr.pump_events();
        }
    }
    return atlas_upload_interrupt::none;
}

#endif // defined(TILES)
