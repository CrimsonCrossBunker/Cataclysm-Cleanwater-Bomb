#include "legacy_frontends/sdl/sdltiles_split_internal.h"

#if defined(TILES)

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "domains/character/character.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/systems/wcwidth.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/sdl/cata_tiles.h"

using namespace sdltiles_shared;

namespace
{

unsigned char map_box_drawing_unicode( const int codepoint, const unsigned char fallback,
                                       bool &use_draw_ascii_lines_routine )
{
    switch( codepoint ) {
        case LINE_XOXO_UNICODE:
            return LINE_XOXO_C;
        case LINE_OXOX_UNICODE:
            return LINE_OXOX_C;
        case LINE_XXOO_UNICODE:
            return LINE_XXOO_C;
        case LINE_OXXO_UNICODE:
            return LINE_OXXO_C;
        case LINE_OOXX_UNICODE:
            return LINE_OOXX_C;
        case LINE_XOOX_UNICODE:
            return LINE_XOOX_C;
        case LINE_XXXO_UNICODE:
            return LINE_XXXO_C;
        case LINE_XXOX_UNICODE:
            return LINE_XXOX_C;
        case LINE_XOXX_UNICODE:
            return LINE_XOXX_C;
        case LINE_OXXX_UNICODE:
            return LINE_OXXX_C;
        case LINE_XXXX_UNICODE:
            return LINE_XXXX_C;
        case UNKNOWN_UNICODE:
            use_draw_ascii_lines_routine = true;
            return fallback;
        default:
            use_draw_ascii_lines_routine = false;
            return fallback;
    }
}

void draw_window_row( Font_Ptr &font, cata_cursesport::WINDOW *const win, const point &offset,
                      const point &buffer_dims, const bool option_use_draw_ascii_lines_routine,
                      const int j )
{
    static const std::string space_string = " ";
    curses_text_batch.add_rect( SDL_Rect{ win->pos.x * font->width, ( win->pos.y + j ) * font->height,
                                          win->width * font->width, font->height },
                                color_as_sdl( catacurses::black ) );
    win->line[j].touched = false;
    int queued_span_end = 0;
    for( int i = 0; i < win->width; i++ ) {
        const cata_cursesport::cursecell &cell = win->line[j].chars[i];
        const point draw( offset + point( i * font->width, j * font->height ) );
        if( draw.x + font->width > buffer_dims.x || draw.y + font->height > buffer_dims.y ||
            cell.ch.empty() ) {
            continue;
        }
        if( i < queued_span_end ) {
            curses_text_batch.flush( renderer );
            queued_span_end = 0;
        }
        if( cell.ch == space_string ) {
            if( cell.BG != catacurses::black ) {
                curses_text_batch.add_rect( SDL_Rect{ draw.x, draw.y, font->width, font->height },
                                            color_as_sdl( cell.BG ) );
            }
            continue;
        }
        const int codepoint = UTF8_getch( cell.ch );
        const int cw = ( codepoint == UNKNOWN_UNICODE ) ? 1 : utf8_width( cell.ch );
        if( cw < 1 ) {
            continue;
        }
        bool use_ascii = option_use_draw_ascii_lines_routine;
        const unsigned char uc = map_box_drawing_unicode(
                                     codepoint, static_cast<unsigned char>( cell.ch[0] ), use_ascii );
        if( cell.BG != catacurses::black ) {
            curses_text_batch.add_rect( SDL_Rect{ draw.x, draw.y, font->width * cw, font->height },
                                        color_as_sdl( cell.BG ) );
        }
        if( use_ascii ) {
            font->queue_ascii_lines( curses_text_batch, uc, draw, cell.FG );
        } else {
            font->queue_char( curses_text_batch, renderer, cell.ch, draw, cell.FG );
        }
        queued_span_end = std::max( queued_span_end, i + cw );
    }
}

void draw_terrain_color_blocks( const color_block_overlay_container &color_blocks )
{
    if( color_blocks.second.empty() ) {
        return;
    }
    SDL_BlendMode blend_mode;
    GetRenderDrawBlendMode( renderer, blend_mode );
    SetRenderDrawBlendMode( renderer, color_blocks.first );
    for( const auto &e : color_blocks.second ) {
        geometry->rect( renderer, e.first, tilecontext->get_tile_width(),
                        tilecontext->get_tile_height(), e.second );
    }
    SetRenderDrawBlendMode( renderer, blend_mode );
}

int compute_overlay_alignment_offset( const std::multimap<point, formatted_text> &overlay_strings,
                                      const point &coord, const text_alignment alignment )
{
    int full_text_length = 0;
    const auto range = overlay_strings.equal_range( coord );
    for( auto ri = range.first; ri != range.second; ++ri ) {
        full_text_length += utf8_width( ri->second.text );
    }
    if( alignment == text_alignment::center ) {
        return full_text_length / 2;
    }
    if( alignment == text_alignment::right ) {
        return full_text_length - 1;
    }
    return 0;
}

void draw_terrain_overlay_strings( const cata_cursesport::WINDOW *const win,
                                   const std::multimap<point, formatted_text> &overlay_strings )
{
    point prev_coord;
    int x_offset = 0;
    int alignment_offset = 0;
    const point p0( win->pos.x * fontwidth, win->pos.y * fontheight );
    for( const auto &iter : overlay_strings ) {
        const point coord = iter.first;
        const formatted_text &ft = iter.second;
        if( coord != prev_coord ) {
            x_offset = 0;
        }
        if( x_offset == 0 ) {
            alignment_offset = compute_overlay_alignment_offset( overlay_strings, coord, ft.alignment );
        }
        int width = 0;
        curses_text_batch.begin_pass( renderer, !text_atlas_enabled( renderer ) );
        for( const char32_t ch : utf8_view( ft.text ) ) {
            const point p( coord + p0 + point( ( x_offset - alignment_offset + width ) * map_font->width, 0 ) );
            if( p.x < p0.x || p.x > p0.x + ( TERRAIN_WINDOW_TERM_WIDTH - 1 ) * font->width
                || p.y < p0.y || p.y > p0.y + ( TERRAIN_WINDOW_TERM_HEIGHT - 1 ) * font->height ) {
                continue;
            }
            map_font->queue_char( curses_text_batch, renderer, utf32_to_utf8( ch ), p, ft.color );
            width += mk_wcwidth( ch );
        }
        curses_text_batch.flush( renderer );
        prev_coord = coord;
        x_offset = width;
    }
}

void draw_terrain_tiled_window( const cata_cursesport::WINDOW *const win )
{
    color_block_overlay_container color_blocks;
    std::multimap<point, formatted_text> overlay_strings;

    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
        const SDL_FRect dest3d{
            static_cast<float>( win->pos.x * fontwidth ),
            static_cast<float>( win->pos.y * fontheight ),
            static_cast<float>( TERRAIN_WINDOW_TERM_WIDTH * font->width ),
            static_cast<float>( TERRAIN_WINDOW_TERM_HEIGHT * font->height )
        };
        if( !sdltiles_3d::draw_terrain_window( renderer.get(), dest3d, g->ter_view_p,
                                               tilecontext.get() ) ) {
            tilecontext->draw(
                point( win->pos.x * fontwidth, win->pos.y * fontheight ),
                g->ter_view_p,
                TERRAIN_WINDOW_TERM_WIDTH * font->width,
                TERRAIN_WINDOW_TERM_HEIGHT * font->height,
                overlay_strings,
                color_blocks );
        }
    } else {
        sdltiles_3d::disable_mouse_capture( renderer.get() );
        tilecontext->draw(
            point( win->pos.x * fontwidth, win->pos.y * fontheight ),
            g->ter_view_p,
            TERRAIN_WINDOW_TERM_WIDTH * font->width,
            TERRAIN_WINDOW_TERM_HEIGHT * font->height,
            overlay_strings,
            color_blocks );
    }

    draw_terrain_color_blocks( color_blocks );
    draw_terrain_overlay_strings( win, overlay_strings );
}

bool draw_terrain_ascii_window( const catacurses::window &w,
                                const cata_cursesport::WINDOW *const win, const bool force_full )
{
    const int partial_width = std::max( TERRAIN_WINDOW_TERM_WIDTH * fontwidth - TERRAIN_WINDOW_WIDTH *
                                        map_font->width, 0 );
    const int partial_height = std::max( TERRAIN_WINDOW_TERM_HEIGHT * fontheight - TERRAIN_WINDOW_HEIGHT *
                                         map_font->height, 0 );
    if( partial_height > 0 ) {
        geometry->rect( renderer, point( win->pos.x * map_font->width,
                                         ( win->pos.y + TERRAIN_WINDOW_HEIGHT ) * map_font->height ),
                        TERRAIN_WINDOW_WIDTH * map_font->width + partial_width, partial_height,
                        color_as_sdl( catacurses::black ) );
    }
    if( partial_width > 0 ) {
        geometry->rect( renderer, point( ( win->pos.x + TERRAIN_WINDOW_WIDTH ) * map_font->width,
                                         win->pos.y * map_font->height ),
                        partial_width,
                        TERRAIN_WINDOW_HEIGHT * map_font->height + partial_height,
                        color_as_sdl( catacurses::black ) );
    }
    return draw_window( map_font, w, force_full );
}

} // namespace

namespace sdltiles_shared
{

bool draw_window( Font_Ptr &font, const catacurses::window &w, const point &offset,
                  const bool force_full )
{
    if( !unbind_sprite_shader() ) {
        return false;
    }
    const point buffer_dims = compute_display_buffer_dims();
    if( scaling_factor > 1 ) {
        RenderSetLogicalSize( renderer, buffer_dims.x, buffer_dims.y );
    }

    cata_cursesport::WINDOW *const win = w.get<cata_cursesport::WINDOW>();
    const bool option_use_draw_ascii_lines_routine = get_option<bool>( "USE_DRAW_ASCII_LINES_ROUTINE" );
    const bool rows_aligned = win->pos.y * font->height == offset.y;
    curses_text_batch.begin_pass( renderer, !text_atlas_enabled( renderer ) );
    bool update = false;
    for( int j = 0; j < win->height; j++ ) {
        if( !force_full && !win->line[j].touched ) {
            continue;
        }
        update = true;
        draw_window_row( font, win, offset, buffer_dims, option_use_draw_ascii_lines_routine, j );
        if( !rows_aligned ) {
            curses_text_batch.flush( renderer );
        }
    }
    curses_text_batch.flush( renderer );
    win->draw = false;
    return update;
}

bool draw_window( Font_Ptr &font, const catacurses::window &w, const bool force_full )
{
    cata_cursesport::WINDOW *const win = w.get<cata_cursesport::WINDOW>();
    return draw_window( font, w, point( win->pos.x * ::fontwidth, win->pos.y * ::fontheight ),
                        force_full );
}

bool draw_minimap_window( Font_Ptr &font, const catacurses::window &w, const bool force_full,
                          const display_buffer_draw_scope &draw_scope,
                          const std::function<void()> &paint )
{
    draw_window( font, w, force_full );
    if( !draw_scope.should_draw() ) {
        return false;
    }
    clear_window_area( w );
    paint();
    return true;
}

} // namespace sdltiles_shared

bool renderer_recovery_test_support::install_test_font( const std::string &typeface,
        const int w, const int h, const int size, const bool blending,
        const Uint32 font_pixel_format )
{
    if( !renderer ) {
        return false;
    }
    if( TTF_WasInit() == 0 ) {
        if( !TTF_Init() ) {
            return false;
        }
        test_fixture_acquired_ttf = true;
    }
    fontwidth = w;
    fontheight = h;
    const Uint32 format = font_pixel_format == SDL_PIXELFORMAT_UNKNOWN ? pixel_format :
                          font_pixel_format;
    fixture_font = Font::load_font( renderer, format, typeface, size, w, h, windowsPalette,
                                    blending );
    return static_cast<bool>( fixture_font );
}

bool renderer_recovery_test_support::draw_test_window( const catacurses::window &w )
{
    if( !fixture_font ) {
        return false;
    }
    draw_window( fixture_font, w, true );
    return true;
}

Font *renderer_recovery_test_support::test_font()
{
    return fixture_font.get();
}

bool renderer_recovery_test_support::draw_test_minimap_window( const catacurses::window &w,
        const bool fail_unbind, int &paints )
{
    display_buffer_draw_scope draw_scope;
    if( !fixture_font || !draw_scope.should_draw() ) {
        return false;
    }
    if( fail_unbind ) {
        cata_shader::test_arm_flush_failure();
    }
    return draw_minimap_window( fixture_font, w, true, draw_scope, [&paints]() {
        ++paints;
    } );
}

void cata_cursesport::curses_drawwindow( const catacurses::window &w )
{
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return;
    }
    if( scaling_factor > 1 ) {
        const point buffer_dims = compute_display_buffer_dims();
        RenderSetLogicalSize( renderer, buffer_dims.x, buffer_dims.y );
    }
    WINDOW *const win = w.get<WINDOW>();
    const bool force_full = win->last_render_epoch != curses_render_epoch;
    bool update = false;
    if( g && w == game_windows( *g ).w_terrain && use_tiles ) {
        draw_terrain_tiled_window( win );
        update = true;
    } else if( g && w == game_windows( *g ).w_terrain && map_font ) {
        update = draw_terrain_ascii_window( w, win, force_full );
    } else if( g && w == game_windows( *g ).w_overmap && use_tiles && use_tiles_overmap ) {
        overmap_tilecontext->draw_om( win->pos, overmap_ui::redraw_info.center,
                                      overmap_ui::redraw_info.blink );
        update = true;
    } else if( g && w == game_windows( *g ).w_overmap && overmap_font ) {
        update = draw_window( overmap_font, w, force_full );
    } else if( g && w == game_windows( *g ).w_pixel_minimap && pixel_minimap_option ) {
#if !(defined(__ANDROID__) && defined(CCB_ANDROID_NEW_UI) && CCB_ANDROID_NEW_UI)
        update = draw_minimap_window( font, w, force_full, draw_scope, [&]() {
            tilecontext->draw_minimap(
                point( win->pos.x * fontwidth, win->pos.y * fontheight ),
            { get_player_character().pos_bub().xy(), g->ter_view_p.z() },
            win->width * font->width, win->height * font->height );
        } );
#endif
    } else {
        update = draw_window( font, w, force_full );
    }
    if( update ) {
        needupdate = true;
    }
    if( renderer_coordinator.should_abort_frame() ) {
        return;
    }
    win->last_render_epoch = curses_render_epoch;
}

#endif // TILES
