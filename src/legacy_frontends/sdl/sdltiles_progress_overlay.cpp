#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/wcwidth.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/sdl_font.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace sdltiles_shared
{
namespace
{

std::string truncate_utf8_to_cols( const std::string &src, const int max_cols )
{
    if( max_cols <= 0 ) {
        return {};
    }
    if( utf8_width( src ) <= max_cols ) {
        return src;
    }
    const int ellipsis_cols = max_cols >= 3 ? 3 : 0;
    const int budget = std::max( 0, max_cols - ellipsis_cols );
    const char *cursor = src.c_str();
    int remaining = static_cast<int>( src.size() );
    int used_cols = 0;
    std::string out;
    while( remaining > 0 ) {
        const char *const prev = cursor;
        const uint32_t ch32 = UTF8_getch( &cursor, &remaining );
        const int w = std::max( 0, mk_wcwidth( ch32 ) );
        if( used_cols + w > budget ) {
            break;
        }
        out.append( prev, static_cast<std::size_t>( cursor - prev ) );
        used_cols += w;
    }
    if( ellipsis_cols == 3 ) {
        out += "...";
    }
    return out;
}

std::string format_speed_badge( const float speed_x )
{
    if( speed_x < 1.5f ) {
        return {};
    }
    if( speed_x >= 1000.0f ) {
        return string_format( ">> %.1fkx", speed_x / 1000.0f );
    }
    if( speed_x >= 10.0f ) {
        return string_format( ">> %.0fx", speed_x );
    }
    return string_format( ">> %.1fx", speed_x );
}

std::string format_right_status( const ccb::sim::session::ActivityProgressSnapshot &prog )
{
    const std::string speed = format_speed_badge( prog.speed_multiplier );
    if( !prog.clock_text.empty() && !speed.empty() ) {
        return prog.clock_text + "  " + speed;
    }
    if( !prog.clock_text.empty() ) {
        return prog.clock_text;
    }
    return speed;
}

std::string format_left_caption( const ccb::sim::session::ActivityProgressSnapshot &prog )
{
    std::string out = prog.caption;
    if( prog.has_progress_ratio && out.find( '%' ) == std::string::npos ) {
        const float scaled = prog.progress_ratio * 100.0f;
        const int pct = std::clamp( static_cast<int>( std::lround( scaled ) ), 0, 100 );
        out += string_format( " (%d%%)", pct );
    }
    return out;
}

std::string animated_badge_prefix( const bool sleeping, const int64_t now_ms )
{
    const int phase = static_cast<int>( ( now_ms / 160 ) % 4 );
    if( sleeping ) {
        static constexpr const char *kSleepFrames[4] = { "z  ", "zZ ", "zZz", " zZ" };
        return kSleepFrames[phase];
    }
    static constexpr const char *kFastFrames[4] = { ">  ", ">> ", ">>>", " >>" };
    return kFastFrames[phase];
}

void resolve_terrain_overlay_span( const int rw, int &out_center_x, int &out_avail_w )
{
    out_center_x = rw / 2;
    out_avail_w = rw;
    if( !tilecontext ) {
        return;
    }
    const ccb::session::RenderViewportGeometry vp = tilecontext->latest_viewport_geometry();
    if( vp.width <= 0 ) {
        return;
    }
    int buf_w = 0;
    int buf_h = 0;
    get_display_buffer_dims( &buf_w, &buf_h );
    if( buf_w <= 0 ) {
        return;
    }
#if defined(__ANDROID__)
    const int term_w = TERMINAL_WIDTH * fontwidth;
    const int term_h = TERMINAL_HEIGHT * fontheight;
    const SDL_Rect dst = get_android_render_rect( term_w, term_h );
#else
    const SDL_Rect dst = get_display_buffer_render_rect();
#endif
    const int dst_x = dst.w > 0 ? dst.x : 0;
    const int dst_w = dst.w > 0 ? dst.w : rw;
    const double scale = static_cast<double>( dst_w ) / static_cast<double>( buf_w );
    const int vp_left = dst_x + static_cast<int>( std::lround( vp.dest_x * scale ) );
    const int vp_w = static_cast<int>( std::lround( vp.width * scale ) );
    if( vp_w >= 260 ) {
        out_center_x = vp_left + vp_w / 2;
        out_avail_w = vp_w;
    }
}

float resolve_overlay_scale( const int rw, const int rh )
{
#if defined(__ANDROID__)
    float scale = std::min( static_cast<float>( rw ) / 960.0f,
                            static_cast<float>( rh ) / 540.0f );
    int buf_w = 0;
    int buf_h = 0;
    get_display_buffer_dims( &buf_w, &buf_h );
    if( buf_w > 0 && fontwidth > 0 && fontheight > 0 && TERMINAL_WIDTH > 0 && TERMINAL_HEIGHT > 0 ) {
        const SDL_Rect dst = get_android_render_rect( TERMINAL_WIDTH * fontwidth,
                             TERMINAL_HEIGHT * fontheight );
        if( dst.w > 0 ) {
            scale = std::max( scale, static_cast<float>( dst.w ) / static_cast<float>( buf_w ) );
        }
    }
    return std::clamp( scale, 1.5f, 3.0f );
#else
    ( void )rw;
    ( void )rh;
    return 1.0f;
#endif
}

void draw_loading_progress_overlay()
{
    const ccb::sim::session::LoadingProgressSnapshot prog =
        ccb::sim::session::read_loading_progress();
    if( !prog.active || !renderer || !font || !geometry ) {
        return;
    }
    int raw_rw = 0;
    int raw_rh = 0;
    GetRenderCoordinateSpaceSize( renderer, &raw_rw, &raw_rh );
    if( raw_rw <= 0 || raw_rh <= 0 ) {
        return;
    }
    const float overlay_scale = resolve_overlay_scale( raw_rw, raw_rh );
    const int rw = std::max( 1, static_cast<int>( std::lround( raw_rw / overlay_scale ) ) );
    const int rh = std::max( 1, static_cast<int>( std::lround( raw_rh / overlay_scale ) ) );
    const int box_w = std::min( 420, std::max( 220, rw / 2 ) );
    const int box_h = std::max( 52, font->height * 2 + 24 );
    const int x0 = ( rw - box_w ) / 2;
    const int y0 = std::max( 16, rh - box_h - 48 );
    SDL_BlendMode prev_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, prev_blend );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    if( overlay_scale != 1.0f ) {
        RenderSetScale( renderer, overlay_scale, overlay_scale );
    }
    geometry->rect( renderer, SDL_Rect{ x0, y0, box_w, box_h }, SDL_Color{ 14, 18, 28, 225 } );
    SetRenderDrawColor( renderer, 110, 150, 200, 210 );
    const SDL_Rect border{ x0, y0, box_w, box_h };
    RenderDrawRect( renderer, &border );
    const std::string caption = prog.label.empty() ? std::string( "Loading..." ) : prog.label;
    const unsigned char fg = static_cast<unsigned char>( c_white.to_color_pair_index() );
    draw_string( *font, renderer, caption, point( x0 + 12, y0 + 8 ), fg );
    if( prog.total > 0 ) {
        const int bar_x = x0 + 12;
        const int bar_y = y0 + font->height + 16;
        const int bar_w = std::max( 40, box_w - 24 );
        const int bar_h = 10;
        geometry->rect( renderer, SDL_Rect{ bar_x, bar_y, bar_w, bar_h },
                        SDL_Color{ 40, 48, 66, 220 } );
        const float raw_ratio = static_cast<float>( prog.completed ) /
                                static_cast<float>( prog.total );
        const float ratio = std::clamp( raw_ratio, 0.0f, 1.0f );
        const int fill_w = std::max( 1, static_cast<int>( bar_w * ratio ) );
        geometry->rect( renderer, SDL_Rect{ bar_x, bar_y, fill_w, bar_h },
                        SDL_Color{ 90, 180, 255, 240 } );
    }
    if( overlay_scale != 1.0f ) {
        RenderSetScale( renderer, 1.0f, 1.0f );
    }
    SetRenderDrawBlendMode( renderer, prev_blend );
}

void draw_fast_forward_bar( const ccb::sim::session::ActivityProgressSnapshot &prog,
                            const int bar_x, const int bar_y, const int bar_w, const int bar_h,
                            const int64_t now_ms )
{
    geometry->rect( renderer, SDL_Rect{ bar_x, bar_y, bar_w, bar_h },
                    SDL_Color{ 34, 42, 62, 225 } );
    const SDL_Color fill_col = prog.sleeping
                               ? SDL_Color{ 120, 140, 235, 235 }
                               :
                               SDL_Color{ 82, 192, 255, 240 };
    const SDL_Color edge_col = prog.sleeping
                               ? SDL_Color{ 195, 210, 255, 250 }
                               :
                               SDL_Color{ 195, 242, 255, 255 };
    if( prog.has_progress_ratio ) {
        const float ratio = std::clamp( prog.progress_ratio, 0.0f, 1.0f );
        const int fill_w = static_cast<int>( std::lround( bar_w * ratio ) );
        if( fill_w > 0 ) {
            geometry->rect( renderer, SDL_Rect{ bar_x, bar_y, fill_w, bar_h }, fill_col );
            const int cap_w = std::min( 3, fill_w );
            geometry->rect( renderer,
                            SDL_Rect{ bar_x + fill_w - cap_w, bar_y, cap_w, bar_h }, edge_col );
        }
        return;
    }
    const int pill_w = std::clamp( bar_w / 4, 28, std::max( 28, bar_w - 8 ) );
    const int travel = std::max( 1, bar_w - pill_w );
    const double cycle = static_cast<double>( now_ms % 1600 ) / 800.0;
    const double ping_pong = cycle <= 1.0 ? cycle : ( 2.0 - cycle );
    const double eased = 0.5 - 0.5 * std::cos( ping_pong * 3.14159265358979323846 );
    const int pill_x = bar_x + static_cast<int>( std::lround( travel * eased ) );
    geometry->rect( renderer, SDL_Rect{ pill_x, bar_y, pill_w, bar_h }, fill_col );
}

void draw_activity_fast_forward_overlay()
{
    if( ccb::sim::session::is_in_sim_ui_sync_call() ||
        ccb::sim::session::is_modal_ui_session_active() ||
        ui_adaptor::ui_stack_size() > 1 ||
        ccb::sim::prompts::is_gameplay_wait_popup_active() ) {
        return;
    }
    const ccb::sim::session::ActivityProgressSnapshot prog =
        ccb::sim::session::read_activity_progress();
    if( !prog.active || !renderer || !font || !geometry ) {
        return;
    }
    int raw_rw = 0;
    int raw_rh = 0;
    GetRenderCoordinateSpaceSize( renderer, &raw_rw, &raw_rh );
    if( raw_rw <= 0 || raw_rh <= 0 || font->width <= 0 || font->height <= 0 ) {
        return;
    }

    int raw_center_x = raw_rw / 2;
    int raw_avail_w = raw_rw;
    resolve_terrain_overlay_span( raw_rw, raw_center_x, raw_avail_w );

    const float overlay_scale = resolve_overlay_scale( raw_rw, raw_rh );
    const int rw = std::max( 1, static_cast<int>( std::lround( raw_rw / overlay_scale ) ) );
    const int rh = std::max( 1, static_cast<int>( std::lround( raw_rh / overlay_scale ) ) );
    const int center_x = static_cast<int>( std::lround( raw_center_x / overlay_scale ) );
    const int avail_w = std::max( 1, static_cast<int>( std::lround( raw_avail_w / overlay_scale ) ) );

    const int64_t now_ms = ccb::frame_clock::monotonic_now_ms();
    const std::string badge = animated_badge_prefix( prog.sleeping, now_ms );
    const std::string right_text = format_right_status( prog );
    const std::string raw_caption = format_left_caption( prog );
    const int pad_x = 14;
    const int pad_y = 8;
    const int bar_h = 8;
    const int gap_px = font->width * 2;
    const int badge_px = utf8_width( badge ) * font->width;
    const int right_px = utf8_width( right_text ) * font->width;
    const int right_reserved_px = right_px > 0 ? ( gap_px + right_px ) : 0;
    const int raw_left_px = badge_px + font->width + utf8_width( raw_caption ) * font->width;
    const int max_box_w = std::min( 640, std::max( 240, avail_w - 24 ) );
    const int min_box_w = std::min( 360, max_box_w );
    const int desired_w = pad_x * 2 + raw_left_px + right_reserved_px;
    const int box_w = std::clamp( desired_w, min_box_w, max_box_w );

    const bool has_hint = !prog.hint_text.empty();
    const int row1_y_off = pad_y + 2;
    const int bar_y_off = row1_y_off + font->height + 7;
    const int hint_y_off = bar_y_off + bar_h + 6;
    const int box_h = has_hint ? ( hint_y_off + font->height + pad_y )
                      : ( bar_y_off + bar_h + pad_y );

    const int x0 = std::clamp( center_x - box_w / 2, 12, std::max( 12, rw - box_w - 12 ) );
    const int y0 = std::min( 14, std::max( 4, rh - box_h - 4 ) );

    const int avail_left_px = box_w - pad_x * 2 - badge_px - font->width - right_reserved_px;
    const int left_budget_px = std::max( font->width * 4, avail_left_px );
    const std::string caption = truncate_utf8_to_cols( raw_caption, left_budget_px / font->width );

    SDL_BlendMode prev_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, prev_blend );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    if( overlay_scale != 1.0f ) {
        RenderSetScale( renderer, overlay_scale, overlay_scale );
    }

    const SDL_Color bg_col = prog.sleeping
                             ? SDL_Color{ 14, 15, 30, 214 }
                             :
                             SDL_Color{ 12, 16, 26, 210 };
    const SDL_Color border_col = prog.sleeping
                                 ? SDL_Color{ 118, 134, 218, 200 }
                                 :
                                 SDL_Color{ 84, 174, 238, 205 };
    const SDL_Color accent_col = prog.sleeping
                                 ? SDL_Color{ 132, 148, 240, 225 }
                                 :
                                 SDL_Color{ 92, 204, 255, 230 };

    geometry->rect( renderer, SDL_Rect{ x0, y0, box_w, box_h }, bg_col );
    geometry->rect( renderer, SDL_Rect{ x0, y0, box_w, 2 }, accent_col );
    SetRenderDrawColor( renderer, border_col.r, border_col.g, border_col.b, border_col.a );
    const SDL_Rect border{ x0, y0, box_w, box_h };
    RenderDrawRect( renderer, &border );

    const nc_color badge_nc = prog.sleeping ? c_light_blue : c_light_cyan;
    const nc_color right_nc = prog.sleeping ? c_light_blue : c_yellow;
    const unsigned char badge_color = static_cast<unsigned char>( badge_nc.to_color_pair_index() );
    const unsigned char text_color = static_cast<unsigned char>( c_white.to_color_pair_index() );
    const unsigned char right_color = static_cast<unsigned char>( right_nc.to_color_pair_index() );
    const unsigned char hint_color =
        static_cast<unsigned char>( c_light_gray.to_color_pair_index() );

    const int text_y = y0 + row1_y_off;
    draw_string( *font, renderer, badge, point( x0 + pad_x, text_y ), badge_color );
    const int cap_x = x0 + pad_x + badge_px + font->width;
    draw_string( *font, renderer, caption, point( cap_x, text_y ), text_color );
    if( !right_text.empty() ) {
        const int right_x = x0 + box_w - pad_x - right_px;
        draw_string( *font, renderer, right_text, point( right_x, text_y ), right_color );
    }

    const int bar_w = std::max( 40, box_w - pad_x * 2 );
    draw_fast_forward_bar( prog, x0 + pad_x, y0 + bar_y_off, bar_w, bar_h, now_ms );

    if( has_hint ) {
        const int hint_cols = std::max( 4, ( box_w - pad_x * 2 ) / font->width );
        const std::string hint = truncate_utf8_to_cols( prog.hint_text, hint_cols );
        draw_string( *font, renderer, hint, point( x0 + pad_x, y0 + hint_y_off ), hint_color );
    }

    if( overlay_scale != 1.0f ) {
        RenderSetScale( renderer, 1.0f, 1.0f );
    }
    SetRenderDrawBlendMode( renderer, prev_blend );
}

} // namespace

void draw_progress_overlays()
{
    draw_activity_fast_forward_overlay();
    draw_loading_progress_overlay();
}

void peek_async_fast_forward_interrupt_events()
{
    if( ccb::sim::session::is_top_level_input_ready() ) {
        return;
    }
    SDL_PumpEvents();
    SDL_Event peeked[8];
    const int n_keys = SDL_PeepEvents(
                           peeked, 8, SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN );
    if( n_keys > 0 ) {
        ccb::sim::session::signal_key_interrupt_from_ui();
        for( int i = 0; i < n_keys; ++i ) {
            if( peeked[i].key.key == SDLK_ESCAPE ) {
                ccb::sim::session::signal_cancel_from_ui();
                break;
            }
        }
    }
#if defined(__ANDROID__)
    SDL_Event touch_peek[1];
    if( SDL_PeepEvents( touch_peek, 1, SDL_PEEKEVENT,
                        SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_DOWN ) > 0 ||
        SDL_PeepEvents( touch_peek, 1, SDL_PEEKEVENT,
                        SDL_EVENT_FINGER_UP, SDL_EVENT_FINGER_UP ) > 0 ) {
        ccb::sim::session::signal_key_interrupt_from_ui();
    }
#endif
    SDL_Event pad_peek[1];
    if( SDL_PeepEvents( pad_peek, 1, SDL_PEEKEVENT,
                        SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_DOWN ) > 0 ) {
        ccb::sim::session::signal_key_interrupt_from_ui();
    }
    SDL_Event quit_ev;
    if( SDL_PeepEvents( &quit_ev, 1, SDL_PEEKEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT ) > 0 ) {
        ccb::sim::session::signal_cancel_from_ui();
        ccb::sim::session::signal_key_interrupt_from_ui();
    }
}

} // namespace sdltiles_shared

#endif // TILES
