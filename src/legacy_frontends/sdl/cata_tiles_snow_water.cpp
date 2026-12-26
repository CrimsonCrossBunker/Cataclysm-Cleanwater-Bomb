#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_snow_water.h"
#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/path_info.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_quad_batch.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

void flush_overlay_variant_pass()
{
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error( "Ground overlay failed to restore renderer state" );
        }
    }
}

} // namespace

bool is_opaque_deep_water( const map &here, const tripoint_bub_ms &pos,
                           const bool underwater_view )
{
    const ter_t &surface = here.ter( pos ).obj();
    return !underwater_view &&
           surface.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) &&
           surface.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
           !surface.has_flag( ter_furn_flag::TFLAG_WATER_CUBE );
}

void cata_tiles::reset_snow_texture()
{
    snow_texture.reset();
    tried_snow_texture = false;
}

const SDL_Texture_Ptr &cata_tiles::get_snow_texture()
{
    if( !tried_snow_texture ) {
        tried_snow_texture = true;
        const std::filesystem::path file = ( PATH_INFO::gfxdir() / "weather" /
                                             "snow_cover.png" ).get_unrelative_path();
        try {
            const SDL_Surface_Ptr surface = load_image( file.u8string().c_str() );
            if( surface && surface->w == snow_sheet_width && surface->h == snow_sheet_height ) {
                snow_texture = CreateTextureFromSurface( renderer, surface );
                if( snow_texture ) {
                    SetTextureBlendMode( snow_texture, SDL_BLENDMODE_BLEND );
                    SDL_SetTextureScaleMode( snow_texture.get(), SDL_SCALEMODE_NEAREST );
                }
            } else {
                DebugLog( D_WARNING, D_GAME ) << "Invalid snow texture dimensions in " << file.u8string();
            }
        } catch( const std::exception &err ) {
            DebugLog( D_WARNING, D_GAME ) << err.what();
        }
    }
    return snow_texture;
}

SDL_Rect cata_tiles::snow_sprite( snow_cover depth, const point_abs_ms &pos )
{
    const int row = depth == snow_cover::deep ? 2 : depth == snow_cover::medium ? 1 : 0;
    const uint32_t x = pos.x();
    const uint32_t y = pos.y();
    const auto noise = []( uint32_t column, uint32_t line, uint32_t salt ) {
        uint32_t value = column * 0x9e3779b9u ^ line * 0x85ebca6bu ^ salt;
        value = ( value ^ ( value >> 16 ) ) * 0x7feb352du;
        value = ( value ^ ( value >> 15 ) ) * 0x846ca68bu;
        return value ^ ( value >> 16 );
    };
    // Neighboring tiles hash their shared edge to the same profile.
    constexpr uint32_t horizontal = 0x93282494u;
    constexpr uint32_t vertical = 0x51d7348du;
    const int edges = ( noise( x, y, horizontal ) & 1u ) |
                      ( ( noise( x + 1, y, vertical ) & 1u ) << 1 ) |
                      ( ( noise( x, y + 1, horizontal ) & 1u ) << 2 ) |
                      ( ( noise( x, y, vertical ) & 1u ) << 3 );
    const int rotation = noise( x, y, 0xa08f9e5du ) & 3u;
    return { edges * snow_tile_pixels, ( row * 4 + rotation ) *snow_tile_pixels,
             snow_tile_pixels, snow_tile_pixels };
}

void cata_tiles::draw_ground_snow_row( const render_world_snapshot &snap, const int cur_zlevel,
                                       const int center_z, const bool iso,
                                       const std::vector<row_sprite_entry> &row_sprites )
{
    thread_local quad_batch relief_batch;
    thread_local quad_batch snow_batch;
    relief_batch.clear();
    snow_batch.clear();
    const SDL_Texture_Ptr *snow_tex = nullptr;
    const int base = ( cur_zlevel - center_z ) * zlevel_height;
    const float fwidth = static_cast<float>( tile_width );
    const float fheight = fwidth / 2.0f;
    for( const row_sprite_entry &entry : row_sprites ) {
        const tile_render_info::sprite &var = std::get<tile_render_info::sprite>( entry.tile->var );
        if( var.invisible[0] ) {
            continue;
        }
        const tripoint_bub_ms &position = entry.tile->view.pos;
        const point screen = player_to_screen( position.xy() );
        if( cur_zlevel == 0 && std::abs( var.relief_shade ) >= 7 ) {
            const float tone = var.relief_shade > 0 ? 1.0f : 0.0f;
            const uint8_t alpha = std::abs( var.relief_shade ) * ( var.ll == lit_level::LOW ? 1 : 2 );
            const SDL_FColor color{ tone, tone, tone, alpha / 255.0f };
            if( !iso ) {
                relief_batch.append_quad( static_cast<float>( screen.x ),
                                          static_cast<float>( screen.y - base ),
                                          static_cast<float>( tile_width ),
                                          static_cast<float>( tile_height ), color );
            } else {
                const float dy = static_cast<float>( screen.y - base + tile_height ) - fheight;
                relief_batch.append_diamond( static_cast<float>( screen.x ), dy,
                                             fwidth, fheight, color );
            }
        }
        const snow_cover cover = static_cast<snow_cover>( var.ground_snow );
        if( cover == snow_cover::none ) {
            continue;
        }
        if( snow_tex == nullptr ) {
            const SDL_Texture_Ptr &loaded = get_snow_texture();
            if( !loaded ) {
                continue;
            }
            snow_tex = &loaded;
        }
        const SDL_Rect source = snow_sprite( cover, snap.header.abs_pos( position ).xy() );
        const float tone = var.ll == lit_level::LOW ? 145.0f / 255.0f : 1.0f;
        const SDL_FColor color{ tone, tone, tone, 1.0f };
        if( !iso ) {
            const SDL_Rect area{ screen.x, screen.y - base, tile_width, tile_height };
            snow_batch.append_textured_quad( area, source, snow_sheet_width,
                                             snow_sheet_height, color );
        } else {
            const float dy = static_cast<float>( screen.y - base + tile_height ) - fheight;
            snow_batch.append_textured_diamond( static_cast<float>( screen.x ), dy,
                                                fwidth, fheight, source,
                                                snow_sheet_width, snow_sheet_height, color );
        }
    }
    if( relief_batch.empty() && snow_batch.empty() ) {
        return;
    }
    flush_overlay_variant_pass();
    if( !relief_batch.empty() ) {
        if( cata_tiles_frame_diag::enabled() ) {
            cata_tiles_frame_diag::relief_quads += static_cast<uint64_t>( relief_batch.index_count() / 6 );
        }
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        render_quad_batch( renderer, relief_batch );
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    }
    if( !snow_batch.empty() && snow_tex != nullptr && *snow_tex ) {
        if( cata_tiles_frame_diag::enabled() ) {
            cata_tiles_frame_diag::snow_quads += static_cast<uint64_t>( snow_batch.index_count() / 6 );
        }
        render_quad_batch( renderer, snow_batch, snow_tex->get() );
    }
}

#endif // TILES
