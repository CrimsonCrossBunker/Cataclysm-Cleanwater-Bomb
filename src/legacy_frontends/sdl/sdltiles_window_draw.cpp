#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/android_ui_mode.h"
#include "domains/character/character.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/systems/wcwidth.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/render25d/render25d_entry.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/tileset_bridge.h"
#include "session/render_snapshot_types.h"

using namespace sdltiles_shared;

namespace
{

thread_local ccb::session::RenderSidebarSnapshot *tls_sidebar_capture_target = nullptr;
point last_terrain_win_pos = point::zero;
std::shared_ptr<const ccb::session::RenderSidebarSnapshot> last_rendered_sidebar_snap;
std::weak_ptr<const ccb::session::RenderMinimapSnapshot> last_rendered_minimap_snap;
unsigned last_rendered_sidebar_epoch = 0;
std::uint64_t last_presented_snap_count = 0;
unsigned last_presented_curses_epoch = 0;
struct PresentedViewportGeom {
    int dest_x = 0;
    int dest_y = 0;
    int width = 0;
    int height = 0;
    int tile_w = 0;
    int tile_h = 0;
    bool operator==( const PresentedViewportGeom &o ) const noexcept {
        return dest_x == o.dest_x && dest_y == o.dest_y && width == o.width &&
               height == o.height && tile_w == o.tile_w && tile_h == o.tile_h;
    }
    bool operator!=( const PresentedViewportGeom &o ) const noexcept {
        return !( *this == o );
    }
};
PresentedViewportGeom last_presented_geom{};

unsigned char map_box_drawing_unicode( int codepoint, unsigned char fallback,
                                       bool &use_draw_ascii_lines_routine );

void capture_window_into_sidebar_snapshot( const catacurses::window &w,
        ccb::session::RenderSidebarSnapshot &target )
{
    const cata_cursesport::WINDOW *const win = w.get<cata_cursesport::WINDOW>();
    if( win == nullptr ) {
        return;
    }
    ccb::session::RenderSidebarWindowSnapshot snap_win;
    snap_win.pos_x = win->pos.x;
    snap_win.pos_y = win->pos.y;
    snap_win.width = win->width;
    snap_win.height = win->height;
    snap_win.is_pixel_minimap = g != nullptr && w == game_windows( *g ).w_pixel_minimap &&
                                pixel_minimap_option;
    if( !snap_win.is_pixel_minimap ) {
        snap_win.lines.resize( static_cast<std::size_t>( std::max( 0, win->height ) ) );
        for( int j = 0; j < win->height && j < static_cast<int>( win->line.size() ); ++j ) {
            const auto &src_chars = win->line[j].chars;
            auto &dst_cells = snap_win.lines[j].cells;
            dst_cells.resize( static_cast<std::size_t>( std::max( 0, win->width ) ) );
            for( int i = 0; i < win->width && i < static_cast<int>( src_chars.size() ); ++i ) {
                dst_cells[i].ch = src_chars[i].ch;
                dst_cells[i].fg = static_cast<std::uint8_t>( src_chars[i].FG );
                dst_cells[i].bg = static_cast<std::uint8_t>( src_chars[i].BG );
            }
        }
    }
    target.windows.push_back( std::move( snap_win ) );
}

void draw_sidebar_snapshot_window_row( Font_Ptr &font_ptr,
                                       const ccb::session::RenderSidebarWindowSnapshot &win,
                                       const point &offset, const point &buffer_dims,
                                       const bool option_use_draw_ascii_lines_routine,
                                       const int j )
{
    static const std::string space_string = " ";
    curses_text_batch.add_rect( SDL_Rect{ win.pos_x * font_ptr->width,
                                          ( win.pos_y + j ) * font_ptr->height,
                                          win.width * font_ptr->width, font_ptr->height },
                                color_as_sdl( catacurses::black ) );
    if( j < 0 || j >= static_cast<int>( win.lines.size() ) ) {
        return;
    }
    const auto &cells = win.lines[j].cells;
    int queued_span_end = 0;
    for( int i = 0; i < win.width && i < static_cast<int>( cells.size() ); ++i ) {
        const ccb::session::RenderSidebarCell &cell = cells[i];
        const point draw( offset + point( i * font_ptr->width, j * font_ptr->height ) );
        if( draw.x + font_ptr->width > buffer_dims.x ||
            draw.y + font_ptr->height > buffer_dims.y || cell.ch.empty() ) {
            continue;
        }
        if( i < queued_span_end ) {
            curses_text_batch.flush( renderer );
            queued_span_end = 0;
        }
        if( cell.ch == space_string ) {
            if( cell.bg != catacurses::black ) {
                curses_text_batch.add_rect( SDL_Rect{ draw.x, draw.y,
                                                      font_ptr->width, font_ptr->height },
                                            color_as_sdl( cell.bg ) );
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
        if( cell.bg != catacurses::black ) {
            curses_text_batch.add_rect( SDL_Rect{ draw.x, draw.y,
                                                  font_ptr->width * cw, font_ptr->height },
                                        color_as_sdl( cell.bg ) );
        }
        if( use_ascii ) {
            font_ptr->queue_ascii_lines( curses_text_batch, uc, draw, cell.fg );
        } else {
            font_ptr->queue_char( curses_text_batch, renderer, cell.ch, draw, cell.fg );
        }
        queued_span_end = std::max( queued_span_end, i + cw );
    }
}

void draw_sidebar_snapshot_windows( const ccb::session::RenderSidebarSnapshot &sidebar,
                                    const ccb::session::RenderSidebarSnapshot *prev_sidebar,
                                    const display_buffer_draw_scope &draw_scope,
                                    const bool draw_text, const bool draw_minimap )
{
    ccb::frame_profiler::scoped_phase prof_ui( ccb::frame_profiler::frame_phase::draw_sidebar_ui );
    static const bool frame_profile = std::getenv( "CCB_FRAME_PROFILE" ) != nullptr;
    using clock = std::chrono::steady_clock;
    const clock::time_point t0 = frame_profile ? clock::now() : clock::time_point{};
    if( !unbind_sprite_shader() ) {
        return;
    }
    const clock::time_point t_after_unbind = frame_profile ? clock::now() : clock::time_point{};
    const point buffer_dims = compute_display_buffer_dims();
    if( scaling_factor > 1 ) {
        RenderSetLogicalSize( renderer, buffer_dims.x, buffer_dims.y );
    }
    if( draw_minimap && draw_scope.should_draw() && tilecontext ) {
        for( const ccb::session::RenderSidebarWindowSnapshot &win : sidebar.windows ) {
            if( win.width <= 0 || win.height <= 0 || !win.is_pixel_minimap || !pixel_minimap_option ) {
                continue;
            }
            const SDL_Rect bg_rect{
                win.pos_x * fontwidth, win.pos_y * fontheight,
                win.width *font->width, win.height *font->height
            };
            geometry->rect( renderer, bg_rect, color_as_sdl( catacurses::black ) );
            tilecontext->draw_minimap_from_latest_snapshot(
                point( win.pos_x * fontwidth, win.pos_y * fontheight ),
                win.width * font->width, win.height * font->height );
        }
    }
    const clock::time_point t_after_minimap = frame_profile ? clock::now() : clock::time_point{};
    int dirty_rows = 0;
    if( draw_text ) {
        const bool can_diff = prev_sidebar != nullptr &&
                              prev_sidebar->windows.size() == sidebar.windows.size();
        const bool option_use_ascii = get_option<bool>( "USE_DRAW_ASCII_LINES_ROUTINE" );
        const bool immediate_text = !text_atlas_enabled( renderer );
        bool pass_begun = false;
        std::vector<SDL_Rect> batched_rects;
        std::vector<SDL_Rect> dirty_rects;
        const auto rects_overlap = []( const SDL_Rect & a, const SDL_Rect & b ) noexcept {
            return a.x < b.x + b.w && b.x < a.x + a.w &&
                   a.y < b.y + b.h && b.y < a.y + a.h;
        };
        const auto overlaps_any = [&]( const SDL_Rect & r, const std::vector<SDL_Rect> &list ) {
            return std::any_of( list.begin(), list.end(), [&]( const SDL_Rect & other ) {
                return rects_overlap( r, other );
            } );
        };
        for( std::size_t wi = 0; wi < sidebar.windows.size(); ++wi ) {
            const ccb::session::RenderSidebarWindowSnapshot &win = sidebar.windows[wi];
            if( win.width <= 0 || win.height <= 0 || ( win.is_pixel_minimap && pixel_minimap_option ) ) {
                continue;
            }
            const point offset( win.pos_x * fontwidth, win.pos_y * fontheight );
            const SDL_Rect win_rect = {
                offset.x, offset.y, win.width *font->width, win.height *font->height
            };
            const ccb::session::RenderSidebarWindowSnapshot *prev_win = nullptr;
            if( can_diff && !overlaps_any( win_rect, dirty_rects ) ) {
                const ccb::session::RenderSidebarWindowSnapshot &cand = prev_sidebar->windows[wi];
                if( !cand.is_pixel_minimap && cand.pos_x == win.pos_x && cand.pos_y == win.pos_y &&
                    cand.width == win.width && cand.height == win.height ) {
                    prev_win = &cand;
                }
            }
            const bool rows_aligned = win.pos_y * font->height == offset.y;
            if( ( !rows_aligned || offset.y < 0 || overlaps_any( win_rect, batched_rects ) ) &&
                !curses_text_batch.empty() ) {
                curses_text_batch.flush( renderer );
                batched_rects.clear();
            }
            bool win_drew = false;
            for( int j = 0; j < win.height; ++j ) {
                if( prev_win != nullptr &&
                    j < static_cast<int>( win.lines.size() ) &&
                    j < static_cast<int>( prev_win->lines.size() ) &&
                    win.lines[j] == prev_win->lines[j] ) {
                    continue;
                }
                if( !pass_begun ) {
                    curses_text_batch.begin_pass( renderer, immediate_text );
                    pass_begun = true;
                }
                ++dirty_rows;
                win_drew = true;
                draw_sidebar_snapshot_window_row( font, win, offset, buffer_dims, option_use_ascii, j );
                if( !rows_aligned ) {
                    curses_text_batch.flush( renderer );
                    batched_rects.clear();
                }
            }
            if( win_drew ) {
                dirty_rects.push_back( win_rect );
                if( rows_aligned ) {
                    batched_rects.push_back( win_rect );
                }
            }
        }
        if( pass_begun && !curses_text_batch.empty() ) {
            curses_text_batch.flush( renderer );
        }
    }
    if( frame_profile ) {
        const clock::time_point t_end = clock::now();
        const auto ms_between = []( const clock::time_point & a, const clock::time_point & b ) {
            return std::chrono::duration<double, std::milli>( b - a ).count();
        };
        const double total_ms = ms_between( t0, t_end );
        if( total_ms > 4.0 ) {
            DebugLog( D_INFO, DC_ALL )
                    << "slow sidebar_ui: total_ms=" << total_ms
                    << " unbind_ms=" << ms_between( t0, t_after_unbind )
                    << " minimap_ms=" << ms_between( t_after_unbind, t_after_minimap )
                    << " text_ms=" << ms_between( t_after_minimap, t_end )
                    << " dirty_rows=" << dirty_rows
                    << " draw_text=" << draw_text
                    << " draw_minimap=" << draw_minimap;
        }
    }
}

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

void draw_terrain_overlay_strings_at( const point &win_pos,
                                      const std::multimap<point, formatted_text> &overlay_strings )
{
    point prev_coord;
    int x_offset = 0;
    int alignment_offset = 0;
    const point p0( win_pos.x * fontwidth, win_pos.y * fontheight );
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

void draw_terrain_overlay_strings( const cata_cursesport::WINDOW *const win,
                                   const std::multimap<point, formatted_text> &overlay_strings )
{
    draw_terrain_overlay_strings_at( win->pos, overlay_strings );
}

void draw_terrain_tiled_window( const cata_cursesport::WINDOW *const win )
{
    last_terrain_win_pos = win->pos;
    color_block_overlay_container color_blocks;
    std::multimap<point, formatted_text> overlay_strings;
    const point dest( win->pos.x * fontwidth, win->pos.y * fontheight );
    const int width = TERRAIN_WINDOW_TERM_WIDTH * font->width;
    const int height = TERRAIN_WINDOW_TERM_HEIGHT * font->height;
    // draw_terrain_tiled_window runs synchronously right after game::draw_ter()
    // updates g->ter_view_p; reading the previous published snapshot header here
    // lags camera shifts (e.g. first-aim SNAP_TO_TARGET) by one frame.
    const tripoint_bub_ms view_p = g->ter_view_p;

    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
        const SDL_FRect dest3d{
            static_cast<float>( dest.x ),
            static_cast<float>( dest.y ),
            static_cast<float>( width ),
            static_cast<float>( height )
        };
        if( !sdltiles_3d::draw_terrain_window( renderer.get(), dest3d, view_p,
                                               tilecontext.get() ) ) {
            tilecontext->draw( dest, view_p, width, height, overlay_strings, color_blocks );
        }
    } else if( get_option<bool>( "RENDER25D_MODERN" ) ) {
        sdltiles_3d::disable_mouse_capture( renderer.get() );
        const SDL_FRect dest25d{
            static_cast<float>( dest.x ),
            static_cast<float>( dest.y ),
            static_cast<float>( width ),
            static_cast<float>( height )
        };
        if( !render25d::draw_terrain_window( renderer.get(), dest25d, view_p, tilecontext.get(),
                                             overlay_strings, color_blocks ) ) {
            tilecontext->draw( dest, view_p, width, height, overlay_strings, color_blocks );
        }
    } else {
        sdltiles_3d::disable_mouse_capture( renderer.get() );
        tilecontext->draw( dest, view_p, width, height, overlay_strings, color_blocks );
    }

    draw_terrain_color_blocks( color_blocks );
    draw_terrain_overlay_strings( win, overlay_strings );
}

bool draw_terrain_ascii_window( const catacurses::window &w,
                                const cata_cursesport::WINDOW *const win, const bool force_full )
{
    const int partial_width = std::max( TERRAIN_WINDOW_TERM_WIDTH * fontwidth - TERRAIN_WINDOW_WIDTH *
                                        map_font->width, 0 );
    const int partial_height = std::max( TERRAIN_WINDOW_TERM_HEIGHT * fontheight - TERRAIN_WINDOW_HEIGHT
                                         *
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

ScopedSidebarCapture::ScopedSidebarCapture(
    ccb::session::RenderSidebarSnapshot &target ) noexcept
    : prev_target_( tls_sidebar_capture_target ),
      prev_flag_( cata_cursesport::is_capturing_sidebar_snapshot() )
{
    tls_sidebar_capture_target = &target;
    cata_cursesport::set_capturing_sidebar_snapshot( true );
}

ScopedSidebarCapture::~ScopedSidebarCapture() noexcept
{
    tls_sidebar_capture_target = prev_target_;
    cata_cursesport::set_capturing_sidebar_snapshot( prev_flag_ );
}

void init_gameplay_viewport_geometry_for_sim_thread()
{
    if( !use_tiles || !tilecontext || !font || !g ) {
        return;
    }
    const cata_cursesport::WINDOW *const win =
        game_windows( *g ).w_terrain.get<cata_cursesport::WINDOW>();
    if( win != nullptr ) {
        last_terrain_win_pos = win->pos;
    }
    const point dest( last_terrain_win_pos.x * fontwidth, last_terrain_win_pos.y * fontheight );
    const int width = TERRAIN_WINDOW_TERM_WIDTH * font->width;
    const int height = TERRAIN_WINDOW_TERM_HEIGHT * font->height;
    tilecontext->publish_viewport_geometry( dest, width, height );
    last_rendered_sidebar_snap.reset();
    last_rendered_minimap_snap.reset();
    last_presented_snap_count = 0;
}

bool render_published_gameplay_frame( const bool force_present )
{
    if( !use_tiles || !tilecontext || !font || !tilecontext->has_published_snapshot() ) {
        return false;
    }
    const point dest( last_terrain_win_pos.x * fontwidth, last_terrain_win_pos.y * fontheight );
    const int width = TERRAIN_WINDOW_TERM_WIDTH * font->width;
    const int height = TERRAIN_WINDOW_TERM_HEIGHT * font->height;
    const std::uint64_t snap_count = tilecontext->published_snapshot_count();
    const unsigned cur_curses_epoch =
        cata_cursesport::curses_render_epoch.load( std::memory_order_acquire );
    const PresentedViewportGeom cur_geom{
        dest.x, dest.y, width, height,
        tilecontext->get_tile_width(), tilecontext->get_tile_height()
    };
    const bool must_present =
        force_present ||
        last_presented_snap_count == 0 ||
        snap_count != last_presented_snap_count ||
        needupdate ||
        renderer_recovery_redraw_pending() ||
        cur_curses_epoch != last_presented_curses_epoch ||
        cur_geom != last_presented_geom ||
        tilecontext->is_external_draw_cache_dirty() ||
        tilecontext->has_pending_vfx_events() ||
        ccb::legacy_frontends::has_gliding_or_shake_anim_bridge() ||
        ccb::legacy_frontends::has_tileset_pending_hit_or_async_anim_bridge() ||
        tilecontext->has_animated_tiles() ||
        tilecontext->has_blinking_minimap();
    if( !must_present ) {
        return false;
    }
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return false;
    }
    if( scaling_factor > 1 ) {
        const point buffer_dims = compute_display_buffer_dims();
        RenderSetLogicalSize( renderer, buffer_dims.x, buffer_dims.y );
    }
    tilecontext->publish_viewport_geometry( dest, width, height );
    color_block_overlay_container color_blocks;
    std::multimap<point, formatted_text> overlay_strings;
    bool drew = false;
    if( !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && get_option<bool>( "RENDER25D_MODERN" ) ) {
        const SDL_FRect dest25d{ static_cast<float>( dest.x ), static_cast<float>( dest.y ),
                                 static_cast<float>( width ), static_cast<float>( height ) };
        drew = render25d::draw_published_terrain_window( renderer.get(), dest25d, tilecontext.get(),
                                                         overlay_strings, color_blocks );
    }
    if( !drew && !tilecontext->draw_from_published_snapshot( dest, width, height, overlay_strings,
            color_blocks ) ) {
        return false;
    }
    draw_terrain_color_blocks( color_blocks );
    draw_terrain_overlay_strings_at( last_terrain_win_pos, overlay_strings );
#if defined(__ANDROID__)
    const bool draw_curses_sidebar = !android_ui_mode::is_new_ui_build();
#else
    constexpr bool draw_curses_sidebar = true;
#endif
    if( draw_curses_sidebar ) {
        if( const std::shared_ptr<const ccb::session::RenderSidebarSnapshot> sidebar =
                tilecontext->latest_sidebar_snapshot() ) {
            const std::shared_ptr<const ccb::session::RenderMinimapSnapshot> minimap =
                tilecontext->latest_minimap_snapshot();
            const unsigned cur_epoch =
                cata_cursesport::curses_render_epoch.load( std::memory_order_acquire );
            const bool epoch_match = ( last_rendered_sidebar_epoch == cur_epoch );
            const bool draw_text = !epoch_match || last_rendered_sidebar_snap != sidebar;
            const bool draw_minimap = !epoch_match || last_rendered_minimap_snap.lock() != minimap ||
                                      tilecontext->has_blinking_minimap();
            if( draw_text || draw_minimap ) {
                const ccb::session::RenderSidebarSnapshot *const prev_sidebar =
                    ( epoch_match && last_rendered_sidebar_snap )
                    ? last_rendered_sidebar_snap.get()
                    : nullptr;
                draw_sidebar_snapshot_windows( *sidebar, prev_sidebar, draw_scope,
                                               draw_text, draw_minimap );
                last_rendered_sidebar_snap = sidebar;
                last_rendered_minimap_snap = minimap;
                last_rendered_sidebar_epoch = cur_epoch;
            }
        }
    }
    last_presented_snap_count = snap_count;
    last_presented_curses_epoch = cur_curses_epoch;
    last_presented_geom = cur_geom;
    needupdate = true;
    return true;
}

void cata_cursesport::curses_drawwindow( const catacurses::window &w )
{
    if( tls_sidebar_capture_target != nullptr ) {
        capture_window_into_sidebar_snapshot( w, *tls_sidebar_capture_target );
        return;
    }
    last_rendered_sidebar_snap.reset();
    last_rendered_minimap_snap.reset();
    last_presented_snap_count = 0;
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return;
    }
    if( scaling_factor > 1 ) {
        const point buffer_dims = compute_display_buffer_dims();
        RenderSetLogicalSize( renderer, buffer_dims.x, buffer_dims.y );
    }
    WINDOW *const win = w.get<WINDOW>();
    const unsigned cur_epoch = curses_render_epoch.load( std::memory_order_acquire );
    const bool force_full = win->last_render_epoch != cur_epoch;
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
            const point mm_dest( win->pos.x * fontwidth, win->pos.y * fontheight );
            const int mm_w = win->width * font->width;
            const int mm_h = win->height * font->height;
            if( !tilecontext->draw_minimap_from_latest_snapshot( mm_dest, mm_w, mm_h ) ) {
                const auto hdr = tilecontext->latest_snapshot_header();
                const tripoint_bub_ms mm_center = hdr.has_value()
                                                  ? tripoint_bub_ms( hdr->observer_pos.xy(),
                                                          hdr->ter_view_p.z() )
                                                  : tripoint_bub_ms::zero;
                tilecontext->draw_minimap( mm_dest, mm_center, mm_w, mm_h );
            }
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
    win->last_render_epoch = cur_epoch;
}

#endif // TILES
