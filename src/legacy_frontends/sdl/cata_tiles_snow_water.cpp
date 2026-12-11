#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_snow_water.h"
#include "legacy_frontends/sdl/cata_tiles_split_internal.h"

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
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

// Fast path keeps snow-free tiles away from map open/roof queries (5351d26f79e).
snow_cover ground_snow_cover( const map &here, const weather_manager &weather,
                              const tripoint_bub_ms &pos,
                              std::unordered_map<tripoint_abs_omt, snow_cover> &cache )
{
    if( !here.inbounds( pos ) || here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ||
        here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos ) ) {
        return snow_cover::none;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( here.get_abs( pos ) ) );
    auto [entry, inserted] = cache.try_emplace( cell, snow_cover::none );
    if( inserted ) {
        entry->second = classify_snow( weather.get_snow_depth_mm( cell ) );
    }
    if( entry->second == snow_cover::none || ccb::domains::maps::is_open_air( here, pos ) ||
        ccb::domains::maps::is_roofed( here, pos, false ) ) {
        return snow_cover::none;
    }
    return entry->second;
}

void flush_overlay_variant_pass()
{
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error( "Ground overlay failed to restore renderer state" );
        }
    }
}

bool apply_ground_relief_overlay( const SDL_Renderer_Ptr &renderer, const map &here,
                                  const tripoint_bub_ms &position, const point &screen,
                                  int tile_width, int tile_height, int base, bool iso,
                                  lit_level ll, bool &overlay_ready )
{
    if( !north_america::elevation_active( here.world() ) ) {
        return false;
    }
    const int shade = north_america::surface_relief_shade(
                          north_america::surface_slope( here, position ) );
    if( std::abs( shade ) < 7 ) {
        return false;
    }
    if( !overlay_ready ) {
        flush_overlay_variant_pass();
        overlay_ready = true;
    }
    const uint8_t gray = shade > 0 ? 255 : 0;
    const uint8_t alpha = std::abs( shade ) * ( ll == lit_level::LOW ? 1 : 2 );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    if( !iso ) {
        SetRenderDrawColor( renderer, gray, gray, gray, alpha );
        const SDL_Rect area{ screen.x, screen.y - base, tile_width, tile_height };
        RenderFillRect( renderer, &area );
    } else {
        const float x = screen.x;
        const float width = tile_width;
        const float height = width / 2.0f;
        const float y = screen.y - base + tile_height - height;
        const float tone = gray / 255.0f;
        const SDL_FColor color{ tone, tone, tone, alpha / 255.0f };
        const SDL_Vertex vertices[] = {
            { { x + width / 2, y }, color, { 0, 0 } },
            { { x + width, y + height / 2 }, color, { 0, 0 } },
            { { x + width / 2, y + height }, color, { 0, 0 } },
            { { x, y + height / 2 }, color, { 0, 0 } }
        };
        static constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
        SDL_RenderGeometry( renderer.get(), nullptr, vertices, 4, indices, 6 );
    }
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    return true;
}

void render_textured_snow_tile( const SDL_Renderer_Ptr &renderer, const SDL_Texture_Ptr &texture,
                              const SDL_Rect &source, const point &screen, const int base,
                              const int tile_width, const int tile_height, const bool iso,
                              const uint8_t light )
{
    if( !iso ) {
        const SDL_Rect area{ screen.x, screen.y - base, tile_width, tile_height };
        SetTextureColorMod( texture, light, light, light );
        RenderCopy( renderer, texture, &source, &area );
        return;
    }
    const float x = screen.x;
    const float width = tile_width;
    const float height = width / 2.0f;
    const float y = screen.y - base + tile_height - height;
    const float u0 = static_cast<float>( source.x ) / cata_tiles::snow_sheet_width;
    const float v0 = static_cast<float>( source.y ) / cata_tiles::snow_sheet_height;
    const float u1 = static_cast<float>( source.x + source.w ) / cata_tiles::snow_sheet_width;
    const float v1 = static_cast<float>( source.y + source.h ) / cata_tiles::snow_sheet_height;
    const float tone = light / 255.0f;
    const SDL_FColor color{ tone, tone, tone, 1.0f };
    const SDL_Vertex vertices[] = {
        { { x + width / 2, y }, color, { u0, v0 } },
        { { x + width, y + height / 2 }, color, { u1, v0 } },
        { { x + width / 2, y + height }, color, { u1, v1 } },
        { { x, y + height / 2 }, color, { u0, v1 } }
    };
    static constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry( renderer.get(), texture.get(), vertices, 4, indices, 6 );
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

void cata_tiles::draw_ground_snow_row( map &here, const int cur_zlevel, const int center_z,
                                       const bool iso,
                                       const std::vector<row_sprite_entry> &row_sprites,
                                       std::unordered_map<tripoint_abs_omt, snow_cover> &snow_cover_for_cell )
{
    bool drew_snow = false;
    bool overlay_ready = false;
    const int base = ( cur_zlevel - center_z ) * zlevel_height;
    const weather_manager &weather = get_weather_const();
    for( const row_sprite_entry &entry : row_sprites ) {
        const tile_render_info::sprite &var = std::get<tile_render_info::sprite>( entry.tile->var );
        if( var.invisible[0] ) {
            continue;
        }
        const tripoint_bub_ms &position = entry.tile->view.pos;
        const point screen = player_to_screen( position.xy() );
        if( cur_zlevel == 0 ) {
            apply_ground_relief_overlay( renderer, here, position, screen, tile_width, tile_height,
                                         base, iso, var.ll, overlay_ready );
        }
        const snow_cover cover = ground_snow_cover( here, weather, position, snow_cover_for_cell );
        if( cover == snow_cover::none ) {
            continue;
        }
        const SDL_Texture_Ptr &texture = get_snow_texture();
        if( !texture ) {
            continue;
        }
        if( !overlay_ready ) {
            flush_overlay_variant_pass();
            overlay_ready = true;
        }
        drew_snow = true;
        const SDL_Rect source = snow_sprite( cover, here.get_abs( position ).xy() );
        const uint8_t light = var.ll == lit_level::LOW ? 145 : 255;
        render_textured_snow_tile( renderer, texture, source, screen, base, tile_width,
                                   tile_height, iso, light );
    }
    if( drew_snow && !iso ) {
        SetTextureColorMod( get_snow_texture(), 255, 255, 255 );
    }
}

#endif // TILES
