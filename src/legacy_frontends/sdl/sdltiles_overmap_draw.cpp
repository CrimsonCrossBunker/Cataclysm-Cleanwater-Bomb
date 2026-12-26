#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <optional>
#include <stack>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/wcwidth.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/overmap_render_snapshot.h"
#include "legacy_frontends/sdl/smooth_camera.h"

using namespace sdltiles_shared;

namespace
{

double om_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

class DrawOmProfiler
{
    public:
        DrawOmProfiler()
            : threshold_ms( om_slow_threshold_ms() ),
              started( threshold_ms > 0.0 ? std::chrono::steady_clock::now() :
                       std::chrono::steady_clock::time_point{} ) {}

        ~DrawOmProfiler() {
            if( threshold_ms <= 0.0 ) {
                return;
            }
            const double elapsed_ms =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - started ).count();
            if( elapsed_ms >= threshold_ms ) {
                DebugLog( D_WARNING, D_MAIN )
                        << "slow draw_om: total_ms=" << elapsed_ms
                        << " tiles=" << tile_count;
            }
        }

        void count_tile() noexcept {
            ++tile_count;
        }

    private:
        double threshold_ms;
        std::chrono::steady_clock::time_point started;
        int tile_count = 0;
};

tripoint_abs_omt global_omt_to_draw_position( const tripoint_abs_omt &omp )
{
    return tripoint_abs_omt( omp.xy(), 0 );
}

void draw_om_notes_panel( cata_tiles &tiles, const tripoint_abs_omt &center_pos,
                          const std::vector<std::pair<nc_color, std::string>> &notes_window_text )
{
    if( notes_window_text.empty() ) {
        return;
    }
    constexpr int padding = 2;
    const auto draw_note_text = [&]( const point & draw_pos, const std::string & name,
    const nc_color & color ) {
        const char note_fg_color = color == c_yellow ? 11 :
                                   cata_cursesport::colorpairs[color.to_color_pair_index()].FG;
        return draw_string( *font, renderer, name, draw_pos, note_fg_color );
    };

    const auto center_sm = project_to<coords::sm>( tripoint_abs_omt( center_pos.x() + 1,
                           center_pos.y(), center_pos.z() ) );
    const point_abs_omt omt_pos = global_omt_to_draw_position(
                                      project_to<coords::omt>( center_sm ) ).xy();
    point draw_point = tiles.player_to_screen( omt_pos ) + point( padding, padding );

    const std::string header_string = _( "-- Notes: --" );
    SDL_Rect header_bg = {
        draw_point.x - padding, draw_point.y - padding,
        fontwidth * utf8_width( header_string ) + padding * 2, fontheight + padding * 2
    };
    geometry->rect( renderer, header_bg, SDL_Color{ 0, 0, 0, 175 } );
    draw_note_text( draw_point, header_string, c_white );
    draw_point.y += fontheight + padding * 2;
    const int starting_x = draw_point.x;

    for( const auto &line : notes_window_text ) {
        const auto color_segments = split_by_color( line.second );
        std::stack<nc_color> color_stack;
        const nc_color default_color = line.first;
        color_stack.push( default_color );
        std::vector<std::tuple<nc_color, std::string>> colored_lines;
        draw_point.x = starting_x;
        int line_length = 0;
        for( std::string seg : color_segments ) {
            if( seg.empty() ) {
                continue;
            }
            if( seg[0] == '<' && update_color_stack( color_stack, seg, report_color_error::no ) !=
                color_tag_parse_result::non_color_tag ) {
                seg = rm_prefix( seg );
            }
            const nc_color color = color_stack.empty() ? default_color : color_stack.top();
            colored_lines.emplace_back( color, seg );
            line_length += utf8_width( seg );
        }
        SDL_Rect background_rect = {
            draw_point.x - padding, draw_point.y - padding,
            fontwidth *line_length + padding * 2, fontheight + padding * 2
        };
        geometry->rect( renderer, background_rect, SDL_Color{ 0, 0, 0, 175 } );
        for( const auto &colored_line : colored_lines ) {
            draw_point.x = draw_note_text( draw_point, std::get<1>( colored_line ),
                                           std::get<0>( colored_line ) ).x;
        }
        draw_point.y += fontheight + padding;
    }
}

void draw_om_labels_from_snapshot( cata_tiles &tiles, const std::vector<om_snapshot_label> &labels,
                                   const int tile_w, const int tile_h )
{
    for( const om_snapshot_label &lbl : labels ) {
        const int name_length = utf8_width( lbl.name );
        const point_abs_omt omt_pos = global_omt_to_draw_position(
                                          project_to<coords::omt>( lbl.abs_sm_pos ) ).xy();
        const point draw_pos = tiles.player_to_screen( omt_pos ) +
                               point( ( tile_w - name_length * fontwidth ) / 2,
                                      ( tile_h - fontheight ) / 2 );
        SDL_Rect clipRect = { draw_pos.x, draw_pos.y, name_length * fontwidth, fontheight };
        geometry->rect( renderer, clipRect, SDL_Color() );
        draw_string( *font, renderer, lbl.name, draw_pos, 11 );
    }
}

} // namespace

struct cata_tiles_om_drawer {
    static void prepare_smooth_view( cata_tiles &tiles, const point &base_op,
                                     const int width, const int height,
                                     const tripoint_abs_omt &center_pos, point &s,
                                     half_open_rectangle<point> &any_tile_range ) {
        tiles.op = base_op;
        bool zoom_animating = false;
        if( tiles.tileset_ptr ) {
            const int base_tw = tiles.tileset_ptr->get_tile_width();
            const int base_th = tiles.tileset_ptr->get_tile_height();
            const int pixelscale = tiles.tileset_ptr->get_tile_pixelscale();
            const smooth_zoom_step zoom_step = advance_smooth_overmap_zoom(
                                                   base_tw, base_th, pixelscale );
            zoom_animating = zoom_step.animating;
            if( zoom_step.just_finished ) {
                tiles.set_draw_scale( zoom_step.target_scale );
            } else if( zoom_step.animating ) {
                tiles.set_draw_scale_exact( zoom_step.scale );
            }
            s = tiles.get_window_base_tile_counts( { width, height } );
            any_tile_range = tiles.get_window_any_tile_range( { width, height }, 0 );
            if( zoom_step.animating ) {
                const int final_tw = std::max( 1, base_tw * pixelscale * zoom_step.target_scale / 16 );
                const int final_th = std::max( 1, base_th * pixelscale * zoom_step.target_scale / 16 );
                const point final_s = cata_tiles::get_window_base_tile_counts(
                { width, height }, { final_tw, final_th }, false );
                const point cur_c( ( s.x / 2 ) * tiles.tile_width + tiles.tile_width / 2,
                                   ( s.y / 2 ) * tiles.tile_height + tiles.tile_height / 2 );
                const point final_c( ( final_s.x / 2 ) * final_tw + final_tw / 2,
                                     ( final_s.y / 2 ) * final_th + final_th / 2 );
                tiles.op += compute_smooth_overmap_zoom_center_offset( zoom_step, cur_c, final_c );
            }
            tiles.op += advance_smooth_overmap_pan( center_pos, tiles.tile_width, tiles.tile_height );
        } else {
            s = tiles.get_window_base_tile_counts( { width, height } );
            any_tile_range = tiles.get_window_any_tile_range( { width, height }, 0 );
        }
        point min_pad;
        point max_pad;
        compute_camera_overscan_pad( tiles.op - base_op, tiles.tile_width, tiles.tile_height,
                                     false, zoom_animating, 24, min_pad, max_pad );
        any_tile_range.p_min -= min_pad;
        any_tile_range.p_max += max_pad;
    }

    static void draw_om_horde_badge( cata_tiles &tiles, const tripoint_abs_omt &omp,
                                     const int horde_size ) {
        if( horde_size < HORDE_VISIBILITY_SIZE ) {
            return;
        }
        static constexpr std::array<int, 9> thresholds = { 5, 13, 27, 47, 73, 106, 147, 195, 251 };
        int sprite_size = 1;
        for( const int threshold : thresholds ) {
            if( horde_size < threshold ) {
                break;
            }
            ++sprite_size;
        }
        // NOLINTNEXTLINE(cata-translate-string-literal)
        const std::string horde_id = string_format( "overmap_horde_%d", sprite_size );
        if( tiles.find_tile_with_season( horde_id ) ) {
            tiles.draw_from_id_string( horde_id, omp, 0, 0, lit_level::LIT, false );
            return;
        }
        static constexpr std::array<const char *, 10> fallbacks = {
            "mon_zombie", "mon_zombie_tough", "mon_zombie_brute", "mon_zombie_hulk",
            "mon_zombie_necro", "mon_zombie_master", "mon_zombie_master", "mon_zombie_master",
            "mon_zombie_master", "mon_zombie_master"
        };
        tiles.draw_from_id_string( fallbacks[sprite_size - 1], omp, 0, 0, lit_level::LIT, false );
    }

    static void draw_om_tile_from_snapshot( cata_tiles &tiles, const om_snapshot_tile &tile,
                                            int &height_3d ) {
        if( tile.ground_z_offset > 0 ) {
            const Uint8 blend_alpha = static_cast<Uint8>( std::min( 192, 20 * ( tile.ground_z_offset + 1 ) ) );
            tiles.pending_gray_overlay_ = SDL_Color{ 255, 255, 255, blend_alpha };
        }
        tiles.draw_from_id_string( tile.id, tile.category,
                                   tile.category == TILE_CATEGORY::OVERMAP_TERRAIN ? "overmap_terrain" : "",
                                   tile.omp, tile.subtile, tile.rotation, tile.ll, false, height_3d );
        tiles.pending_gray_overlay_ = std::nullopt;
        if( !tile.map_extra_id.empty() ) {
            tiles.draw_from_id_string( tile.map_extra_id, TILE_CATEGORY::MAP_EXTRA, "map_extra",
                                       tile.omp, 0, 0, tile.ll, false );
        }
        if( tile.highlight ) {
            tiles.draw_from_id_string( "highlight", tile.omp, 0, 0, lit_level::LIT, false );
        }
        if( tile.debug_zombie_badge ) {
            tiles.draw_from_id_string( "mon_zombie", tile.omp, 0, 0, lit_level::LIT, false );
        }
        if( tile.horde_size > 0 ) {
            draw_om_horde_badge( tiles, tile.omp, tile.horde_size );
        }
        if( tile.place_highlight ) {
            tiles.draw_from_id_string( "highlight", tile.omp, 0, 0, lit_level::LIT, false );
        }
        if( tile.has_vehicle ) {
            if( tiles.find_tile_looks_like( tile.vehicle_tile_id, TILE_CATEGORY::OVERMAP_NOTE, "" ) ) {
                tiles.draw_from_id_string( tile.vehicle_tile_id, TILE_CATEGORY::OVERMAP_NOTE,
                                           "overmap_note", tile.omp, 0, 0, lit_level::LIT, false );
            } else {
                tiles.draw_from_id_string( "note_" + tile.vehicle_ter_sym + "_cyan",
                                           TILE_CATEGORY::OVERMAP_NOTE, "overmap_note",
                                           tile.omp, 0, 0, lit_level::LIT, false );
            }
        }
        if( tile.has_tracked_pet ) {
            tiles.draw_from_id_string( "note_h_light_green", TILE_CATEGORY::OVERMAP_NOTE,
                                       "overmap_note", tile.omp, 0, 0, lit_level::LIT, false );
        }
        if( !tile.note_tile_id.empty() ) {
            tiles.draw_from_id_string( tile.note_tile_id, TILE_CATEGORY::OVERMAP_NOTE,
                                       "overmap_note", tile.omp, 0, 0, lit_level::LIT, false );
        }
    }

    static void draw_from_snapshot( cata_tiles &tiles, const OvermapRenderSnapshot &snap,
                                    DrawOmProfiler &draw_prof ) {
        int height_3d = 0;
        tiles.o = snap.origin.xy().raw();
        for( const om_snapshot_tile &tile : snap.tiles ) {
            if( renderer_should_abort_frame() ) {
                break;
            }
            draw_prof.count_tile();
            draw_om_tile_from_snapshot( tiles, tile, height_3d );
        }
        for( const om_snapshot_preview_tile &prev : snap.previews ) {
            if( prev.category == TILE_CATEGORY::NONE ) {
                tiles.draw_from_id_string( prev.id, prev.omp, prev.subtile, prev.rotation,
                                           lit_level::LOW, true );
            } else {
                tiles.draw_from_id_string( prev.id, prev.category, prev.subcategory,
                                           prev.omp, prev.subtile, prev.rotation,
                                           lit_level::LOW, true );
            }
        }
        for( const om_snapshot_actor &actor : snap.actors ) {
            tiles.draw_entity_view( actor.view, tripoint_bub_ms( actor.draw_pos.raw() ),
                                    lit_level::LIT, height_3d );
        }
        if( !snap.overmap_only_auto_travel ) {
            tiles.draw_from_id_string( "cursor", global_omt_to_draw_position( snap.center_pos ),
                                       0, 0, lit_level::LIT, false );
        }
        for( const tripoint_abs_omt &pos : snap.path_highlights ) {
            tiles.draw_from_id_string( "highlight", pos, 0, 0, lit_level::LIT, false );
        }
        if( snap.mission_arrow ) {
            tiles.draw_from_id_string( snap.mission_arrow->second,
                                       global_omt_to_draw_position( snap.mission_arrow->first ),
                                       0, 0, lit_level::LIT, false );
        }
        draw_om_labels_from_snapshot( tiles, snap.labels, tiles.tile_width, tiles.tile_height );
        if( !snap.banner_message.empty() ) {
            constexpr int padding = 2;
            SDL_Rect msg_bg = { 0, 0, fontwidth * utf8_width( snap.banner_message ) + padding * 2,
                                fontheight + padding * 2
                              };
            geometry->rect( renderer, msg_bg, SDL_Color{ 0, 0, 0, 175 } );
            draw_string( *font, renderer, snap.banner_message, point( padding, padding ),
                         cata_cursesport::colorpairs[c_white.to_color_pair_index()].FG );
        }
        draw_om_notes_panel( tiles, snap.center_pos, snap.notes_window_text );
    }
};

namespace sdltiles_shared
{

point draw_string( Font &font_ref, const SDL_Renderer_Ptr &renderer_ref, const std::string &str,
                   point p, const unsigned char color )
{
    const char *cstr = str.c_str();
    int len = str.length();
    curses_text_batch.begin_pass( renderer_ref, !text_atlas_enabled( renderer_ref ) );
    while( len > 0 ) {
        const uint32_t ch32 = UTF8_getch( &cstr, &len );
        const std::string ch = utf32_to_utf8( ch32 );
        font_ref.queue_char( curses_text_batch, renderer_ref, ch, p, color );
        p.x += mk_wcwidth( ch32 ) * font_ref.width;
    }
    curses_text_batch.flush( renderer_ref );
    return p;
}

} // namespace sdltiles_shared

void cata_tiles::draw_om( const point &dest, const tripoint_abs_omt &center_abs_omt,
                          const bool blink )
{
    display_buffer_draw_scope draw_scope;
    DrawOmProfiler draw_prof;
    if( display_buffer_scope_is_invalid() ) {
        return;
    }
    has_animated_tiles_ = false;
#if defined(__ANDROID__)
    if( tile_width == 0 || tile_height == 0 ) {
        return;
    }
#endif
    const int width = OVERMAP_WINDOW_TERM_WIDTH * font->width;
    const int height = OVERMAP_WINDOW_TERM_HEIGHT * font->height;
    {
        SDL_Rect clipRect = { dest.x, dest.y, width, height };
        RenderSetClipRect( renderer, &clipRect );
        geometry->rect( renderer, clipRect, SDL_Color() );
    }

    const tripoint_abs_omt center_pos = resolve_overmap_view_center( center_abs_omt );
    const point base_op( dest.x * fontwidth, dest.y * fontheight );
    point s;
    half_open_rectangle<point> any_tile_range;
    cata_tiles_om_drawer::prepare_smooth_view( *this, base_op, width, height, center_pos,
            s, any_tile_range );
    const half_open_rectangle<point> full_base_range = get_window_full_base_tile_range( { width, height } );
    screentile_width = s.x;
    screentile_height = s.y;

    const OvermapRenderSnapshot snap = capture_overmap_render_snapshot(
                                           *this, center_pos, s, any_tile_range,
                                           full_base_range, blink );
    cata_tiles_om_drawer::draw_from_snapshot( *this, snap, draw_prof );

    RenderSetClipRect( renderer, nullptr );
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            draw_scope.abort_unbind();
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_om: variant_pass flush failed at end of frame; renderer in undefined state" );
        }
    }
}

#endif // TILES
