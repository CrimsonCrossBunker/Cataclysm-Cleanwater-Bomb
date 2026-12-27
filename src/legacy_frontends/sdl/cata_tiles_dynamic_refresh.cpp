#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <string>

#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "sim/session/sim_ui_marshal_port.h"

void cata_tiles::apply_smooth_terrain_camera(
    const tripoint_bub_ms &center, const tripoint_abs_ms &center_abs,
    const int width, const int height, const point &dest,
    const double subtile_dx, const double subtile_dy )
{
    if( !tileset_ptr ) {
        return;
    }
    const int base_tw = tileset_ptr->get_tile_width();
    const int base_th = tileset_ptr->get_tile_height();
    const int pixelscale = tileset_ptr->get_tile_pixelscale();
    const smooth_zoom_step zoom_step = advance_smooth_terrain_zoom( base_tw, base_th, pixelscale );
    if( zoom_step.just_finished ) {
        set_draw_scale( zoom_step.target_scale );
        if( width > 0 && height > 0 && tile_width > 0 && tile_height > 0 ) {
            TERRAIN_WINDOW_WIDTH = width / tile_width;
            TERRAIN_WINDOW_HEIGHT = height / tile_height;
            POSX = TERRAIN_WINDOW_WIDTH / 2;
            POSY = TERRAIN_WINDOW_HEIGHT / 2;
        }
        publish_viewport_geometry( dest, width, height );
        if( g ) {
            g->mark_main_ui_adaptor_resize();
            g->invalidate_main_ui_adaptor();
        }
        ccb::sim::session::request_snapshot_refresh_from_ui();
    } else if( zoom_step.animating ) {
        set_draw_scale_exact( zoom_step.scale );
    }

    if( width > 0 && height > 0 && tile_width > 0 && tile_height > 0 ) {
        const bool iso = is_isometric();
        const bool zoom_changing = zoom_step.animating || zoom_step.just_finished;
        const int final_tw = zoom_changing
                             ? std::max( 1, base_tw * pixelscale * zoom_step.target_scale / 16 )
                             : std::max( 1, tile_width );
        const int final_th = zoom_changing
                             ? std::max( 1, base_th * pixelscale * zoom_step.target_scale / 16 )
                             : std::max( 1, tile_height );
        const point cur_s = iso ? get_window_base_tile_counts( point( width, height ) ) : point::zero;
        const point final_s = iso ? get_window_base_tile_counts(
                                  point( width, height ), point( final_tw, final_th ), true ) : point::zero;
        const point center_colrow = center.xy().raw() - o;
        const point cur_c = iso
                            ? point( divide_round_down( ( cur_s.x / 2 - 1 ) * tile_width, 2 ) + tile_width / 2,
                                     divide_round_down( ( cur_s.y / 2 + 1 ) * tile_width, 4 ) - tile_height / 2 )
                            : point( center_colrow.x * tile_width + tile_width / 2,
                                     center_colrow.y * tile_height + tile_height / 2 );
        const int final_posx = ( width / final_tw ) / 2;
        const int final_posy = ( height / final_th ) / 2;
        const point final_c = iso
                              ? point( divide_round_down( ( final_s.x / 2 - 1 ) * final_tw, 2 ) + final_tw / 2,
                                       divide_round_down( ( final_s.y / 2 + 1 ) * final_tw, 4 ) - final_th / 2 )
                              : point( final_posx * final_tw + final_tw / 2,
                                       final_posy * final_th + final_th / 2 );
        if( zoom_step.animating ) {
            const double start_mult = static_cast<double>( pixelscale ) * zoom_step.start_scale / 16.0;
            const int start_tw = std::max( 1, static_cast<int>( std::lround( base_tw * start_mult ) ) );
            const int start_th = std::max( 1, static_cast<int>( std::lround( base_th * start_mult ) ) );
            const point start_s = iso ? get_window_base_tile_counts(
                                      point( width, height ), point( start_tw, start_th ), true ) : point::zero;
            const point start_c = iso
                                  ? point( divide_round_down( ( start_s.x / 2 - 1 ) * start_tw, 2 ) + start_tw / 2,
                                           divide_round_down( ( start_s.y / 2 + 1 ) * start_tw, 4 ) - start_th / 2 )
                                  : point( center_colrow.x * start_tw + start_tw / 2,
                                           center_colrow.y * start_th + start_th / 2 );
            op += compute_smooth_terrain_zoom_center_offset( zoom_step, cur_c, final_c, &start_c );
        } else if( cur_c != final_c ) {
            op += final_c - cur_c;
        }
    }
    op += advance_smooth_terrain_pan_exact(
              center_abs, subtile_dx, subtile_dy, tile_width, tile_height, is_isometric() );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(),
                                 tile_width, tile_height, is_isometric() );
}

void cata_tiles::draw_active_map_animations( const render_world_snapshot &snap,
        const tripoint_bub_ms &center,
        std::multimap<point, formatted_text> &overlay_strings )
{
    if( !in_animation ) {
        if( snap.header.view_offset != tripoint_rel_ms::zero && !snap.header.in_vehicle ) {
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( snap.header.ter_view_p.xy(), center.z() ), 0, 0,
                                 lit_level::LIT, false );
        }
        return;
    }
    if( do_draw_explosion ) {
        draw_explosion_frame();
    }
    if( do_draw_custom_explosion ) {
        draw_custom_explosion_frame();
    }
    if( has_explosion_light_anim() ) {
        draw_explosion_light_frame( center.z() );
    }
    if( do_draw_bullet ) {
        draw_bullet_frame();
    }
    if( has_bullet_anim() ) {
        draw_bullet_anim_frame( center.z() );
    }
    if( do_draw_hit ) {
        void_hit();
        if( do_draw_hit ) {
            draw_hit_frame();
        }
    }
    if( do_draw_line ) {
        draw_line();
        void_line();
    }
    if( do_draw_weather ) {
        draw_weather_frame();
        void_weather();
    } else if( snap.weather_overlay && !snap.weather_overlay->vdrops.empty() ) {
        for( const auto &vdrop : snap.weather_overlay->vdrops ) {
            point p( vdrop.first, vdrop.second );
            if( !is_isometric() ) {
                const std::optional<point> temp = tile_to_player( p );
                if( !temp.has_value() ) {
                    continue;
                }
                p = temp.value();
            }
            draw_from_id_string( snap.weather_overlay->anim_name, TILE_CATEGORY::WEATHER,
                                 empty_string, tripoint_bub_ms( point_bub_ms( p ), 0 ),
                                 0, 0, lit_level::LIT, nv_goggles_activated );
        }
    }
    if( do_draw_sct ) {
        draw_sct_frame( overlay_strings );
        void_sct();
    }
    if( has_sct() ) {
        draw_sct_frame( center.z(), overlay_strings );
    }
    if( do_draw_zones ) {
        draw_zones_frame();
        void_zones();
    }
    if( do_draw_cursor ) {
        draw_cursor();
        void_cursor();
    }
    if( do_draw_highlight ) {
        draw_highlight();
        void_highlight();
    }
    if( has_highlight() ) {
        draw_highlights( center.z() );
    }
    if( do_draw_async_anim ) {
        draw_async_anim();
    }
}

void cata_tiles::draw_post_layer_animations( const render_world_snapshot &snap,
        const tripoint_bub_ms &center,
        const half_open_rectangle<point> &top_any_tile_range,
        std::multimap<point, formatted_text> &overlay_strings )
{
    const point half_tile( tile_width / 2, 0 );
    const auto &mon_ov = snap.monster_overrides();
    if( !mon_ov.empty() ) {
        for( int row = top_any_tile_range.p_min.y; row < top_any_tile_range.p_max.y; ++row ) {
            const draw_points_cache_t::row_vec *points =
                snap.draw_points_cache.tiles[center.z()].find( row );
            if( !points ) {
                continue;
            }
            for( const std::size_t index : points->sprite_indices() ) {
                const tile_render_info &p = ( *points )[index];
                const auto mon_override = mon_ov.find( p.view.pos );
                if( mon_override == mon_ov.end() ) {
                    continue;
                }
                const int count = std::get<1>( mon_override->second );
                const bool more = std::get<2>( mon_override->second );
                if( count > 1 || more ) {
                    std::string text = "x" + std::to_string( count );
                    if( more ) {
                        text += "+";
                    }
                    overlay_strings.emplace( player_to_screen( p.view.pos.xy() ) + half_tile,
                                             formatted_text( text, catacurses::red, direction::NORTH ) );
                }
            }
        }
    }

    in_animation = do_draw_explosion || do_draw_custom_explosion || has_explosion_light_anim() ||
                   has_bullet_anim() || do_draw_bullet || do_draw_hit || do_draw_line ||
                   do_draw_cursor || do_draw_highlight || do_draw_weather || do_draw_sct ||
                   do_draw_zones || do_draw_async_anim || has_sct() || has_highlight();
    draw_footsteps_frame( center );
    draw_active_map_animations( snap, center, overlay_strings );

    if( snap.header.controlling_vehicle && snap.header.veh_dir_indicator ) {
        draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                             tripoint_bub_ms( snap.header.observer_pos.xy(), center.z() ) +
                             snap.header.veh_dir_indicator->xy(),
                             0, 0, lit_level::LIT, false );
    }
    if( snap.header.controlling_vehicle && !snap.vehicle_guidance_points.empty() ) {
        for( const tripoint_bub_ms &p : snap.vehicle_guidance_points ) {
            if( p.z() == center.z() ) {
                draw_from_id_string( "highlight", p, 0, 0, lit_level::LIT, false );
            }
        }
    }
    if( gamepad::is_active() ) {
        const gamepad::direction dir = gamepad::get_left_stick_direction();
        if( dir != gamepad::direction::NONE ) {
            const tripoint offset = gamepad::direction_to_offset( dir );
            const tripoint_bub_ms indicator_pos =
                snap.header.observer_pos + tripoint_rel_ms( offset.x, offset.y, 0 );
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( indicator_pos.xy(), center.z() ),
                                 0, 0, lit_level::LIT, false );
        }
    }
}

#endif // TILES
