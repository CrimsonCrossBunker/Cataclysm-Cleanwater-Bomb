#if defined( TILES )
#include "legacy_frontends/sdl/sdl_font.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/systems/glyph_shelf_packer.h"
#include "domains/systems/output_text.h"
#include "legacy_frontends/sdl/sdl_utils.h"

void Font::prewarm_ascii( const SDL_Renderer_Ptr &renderer )
{
    static constexpr std::array<uint32_t, 11> box_chars = {
        LINE_XOXO_UNICODE, LINE_OXOX_UNICODE, LINE_XXOO_UNICODE, LINE_OXXO_UNICODE,
        LINE_OOXX_UNICODE, LINE_XOOX_UNICODE, LINE_XXXO_UNICODE, LINE_XXOX_UNICODE,
        LINE_XOXX_UNICODE, LINE_OXXX_UNICODE, LINE_XXXX_UNICODE
    };
    static constexpr std::array<uint32_t, 65> hud_symbols = {
        0x2500, 0x2501, 0x2502, 0x2503, 0x250C, 0x2510, 0x2514, 0x2518,
        0x251C, 0x2524, 0x252C, 0x2534, 0x253C,
        0x2550, 0x2551, 0x2554, 0x2557, 0x255A, 0x255D, 0x2560, 0x2563,
        0x2566, 0x2569, 0x256C,
        0x2580, 0x2584, 0x2588, 0x2591, 0x2592, 0x2593, 0x25A0, 0x25A1,
        0x25B2, 0x25B6, 0x25BA, 0x25BC, 0x25C0, 0x25C4, 0x25C6, 0x25C7,
        0x25CB, 0x25CF,
        0x2190, 0x2191, 0x2192, 0x2193, 0x2194, 0x2195, 0x2196, 0x2197,
        0x2198, 0x2199,
        0x00B0, 0x00B1, 0x00B7, 0x00D7, 0x00F7, 0x2013, 0x2014,
        0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026
    };
    std::vector<std::string> chars;
    chars.reserve( 94 + box_chars.size() + hud_symbols.size() );
    for( int c = 0x21; c <= 0x7E; ++c ) {
        chars.emplace_back( 1, static_cast<char>( c ) );
    }
    for( const uint32_t cp : box_chars ) {
        chars.push_back( utf32_to_utf8( cp ) );
    }
    for( const uint32_t cp : hud_symbols ) {
        chars.push_back( utf32_to_utf8( cp ) );
    }
    prewarm_glyphs( renderer, chars );
}

void CachedTTFFont::prewarm_glyphs( const SDL_Renderer_Ptr &renderer,
                                    const std::vector<std::string> &chars )
{
    if( !renderer || !text_atlas_enabled( renderer ) || chars.empty() ) {
        return;
    }
    std::size_t next_idx = 0;
    if( pages.empty() ) {
        glyph_shelf_packer staging_packer = packer;
        SDL_Surface_Ptr page_surf;
        int page_w = 0;
        int page_h = 0;
        std::vector<std::pair<std::string, SDL_Rect>> staged;
        std::vector<std::string> empty_staged;
        std::unordered_set<std::string> seen;
        seen.reserve( chars.size() );
        constexpr SDL_Color white = { 255, 255, 255, 255 };
        bool page_full = false;
        bool batch_failed = false;
        for( ; next_idx < chars.size(); ++next_idx ) {
            const std::string &ch = chars[next_idx];
            if( ch.empty() || glyphs.count( ch ) != 0 || !seen.insert( ch ).second ||
                !isGlyphProvided( ch ) ) {
                continue;
            }
            int cell_width = 0;
            const SDL_Surface_Ptr cell = render_glyph_cell( ch, cell_width, white );
            const std::optional<glyph_shelf_packer::placement> placed =
                cell ? staging_packer.plan( cell_width ) : std::nullopt;
            if( !placed ) {
                empty_staged.push_back( ch );
                continue;
            }
            if( placed->at.page != 0 ) {
                page_full = true;
                break;
            }
            if( !page_surf ) {
                page_w = placed->page_w;
                page_h = placed->page_h;
                page_surf = create_surface_32( page_w, page_h );
                if( !page_surf ) {
                    batch_failed = true;
                    break;
                }
            }
            SetSurfaceBlendMode( cell, SDL_BLENDMODE_NONE );
            SDL_Rect dst = { placed->at.pos.x, placed->at.pos.y, cell_width, height };
            if( printErrorIf( BlitSurface( cell, nullptr, page_surf, &dst ) != 0,
                              "SDL_BlitSurface failed" ) ) {
                batch_failed = true;
                break;
            }
            staging_packer.commit( *placed );
            staged.emplace_back( ch, dst );
        }
        bool batch_uploaded = false;
        if( !batch_failed && page_surf && !staged.empty() &&
            upload_new_page( renderer, page_w, page_h, page_surf ) ) {
            batch_uploaded = true;
            packer = std::move( staging_packer );
            for( const std::pair<std::string, SDL_Rect> &entry : staged ) {
                glyph_entry ge;
                ge.page = 0;
                ge.cell = entry.second;
                glyphs.emplace( entry.first, ge );
            }
            for( const std::string &empty_ch : empty_staged ) {
                glyphs.emplace( empty_ch, glyph_entry() );
            }
        }
        if( batch_uploaded ) {
            if( !page_full ) {
                return;
            }
        } else if( staged.empty() && !batch_failed && !page_full ) {
            for( const std::string &empty_ch : empty_staged ) {
                glyphs.emplace( empty_ch, glyph_entry() );
            }
            return;
        } else {
            next_idx = 0;
        }
    }
    for( ; next_idx < chars.size(); ++next_idx ) {
        const std::string &ch = chars[next_idx];
        if( !ch.empty() && glyphs.count( ch ) == 0 && isGlyphProvided( ch ) ) {
            glyph_for( renderer, ch );
        }
    }
}

void FontFallbackList::prewarm_glyphs( const SDL_Renderer_Ptr &renderer,
                                       const std::vector<std::string> &chars )
{
    if( !renderer || !text_atlas_enabled( renderer ) || chars.empty() || fonts.empty() ) {
        return;
    }
    std::vector<std::vector<std::string>> buckets( fonts.size() );
    for( const std::string &ch : chars ) {
        if( ch.empty() ) {
            continue;
        }
        auto cached = glyph_font.find( ch );
        if( cached == glyph_font.end() ) {
            for( auto it = fonts.begin(); it != fonts.end(); ++it ) {
                if( std::next( it ) == fonts.end() || ( *it )->isGlyphProvided( ch ) ) {
                    cached = glyph_font.emplace( ch, it ).first;
                    break;
                }
            }
        }
        const std::size_t idx = static_cast<std::size_t>(
                                    std::distance( fonts.begin(), cached->second ) );
        buckets[idx].push_back( ch );
    }
    for( std::size_t idx = 0; idx < fonts.size(); ++idx ) {
        if( !buckets[idx].empty() ) {
            fonts[idx]->prewarm_glyphs( renderer, buckets[idx] );
        }
    }
}

#endif // TILES
