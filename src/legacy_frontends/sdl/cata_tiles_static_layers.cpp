#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <array>
#include <bitset>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/sprite_command_frame.h"
#include "legacy_frontends/sdl/sprite_geometry.h"
#include "legacy_frontends/sdl/sprite_submission.h"
#include "legacy_frontends/sdl/tile_layer_capture.h"
#include "legacy_frontends/sdl/tile_tint.h"

namespace
{

int pick_rotation_for_sprite( const std::vector<int> &spritelist, const bool rota_fg,
                              const int rota, const bool allow_subtile_angle,
                              bool &rotate_sprite )
{
    if( spritelist.size() == 1 ) {
        rotate_sprite = rota_fg || allow_subtile_angle;
        return 0;
    }
    rotate_sprite = allow_subtile_angle;
    return rota % spritelist.size();
}

void record_sprite_bounds_and_tint(
    const sprite_geometry_result &geometry, const SDL_Rect &destination,
    const int sprite_index, const CataFlipMode render_flip, const float opacity,
    sprite_screen_bounds *const cur_bounds,
    small_literal_vector<tint_sprite_record, 4> *const cur_tint_sprites )
{
    if( cur_bounds && geometry.opaque_bounds ) {
        const sprite_rectangle &bounds = *geometry.opaque_bounds;
        cur_bounds->expand( bounds.origin.x, bounds.origin.y, bounds.size.x, bounds.size.y );
    }
    if( cur_tint_sprites ) {
        cur_tint_sprites->push_back( { sprite_index,
            { destination.x, destination.y, destination.w, destination.h },
            geometry.angle, static_cast<int>( render_flip ), opacity } );
    }
}

const texture *apply_color_grading_with_guard( const SDL_Renderer_Ptr &renderer,
        const tileset &ts, const int sprite_index, const color_grading_mask &mask,
        const texture *sprite_tex, const std::string &filter = "" )
{
    if( const texture *graded = ts.get_color_graded_tile( renderer, sprite_index, mask, sprite_tex,
                                filter ) ) {
        return graded;
    }
    if( renderer_boundary_recovery_pending() || display_buffer_scope_recovery_pending() ) {
        display_buffer_scope_signal_recovery_required();
        throw std::runtime_error(
            "cata_tiles::draw_sprite_at: color grading lost render target boundary" );
    }
    return sprite_tex;
}

std::pair<const texture *, point> resolve_warped_sprite_with_guard(
    const SDL_Renderer_Ptr &renderer, const tileset &ts, const active_uv_warp *warp,
    const texture *sprite_tex, const tile_type &tile, const int retract, const point &offset )
{
    if( warp == nullptr || warp->surface == nullptr || !*warp->surface ) {
        return { sprite_tex, offset };
    }
    const point tile_offset = retract > 0 ? tile.offset_retracted : tile.offset;
    const warped_texture_result warped = ts.get_warped_tile( renderer, sprite_tex, *warp, tile_offset );
    if( warped.tex != nullptr ) {
        return { warped.tex, offset + warped.warp_offset };
    }
    if( renderer_boundary_recovery_pending() || display_buffer_scope_recovery_pending() ) {
        display_buffer_scope_signal_recovery_required();
        throw std::runtime_error(
            "cata_tiles::draw_sprite_at: UV warp lost render target boundary" );
    }
    return { sprite_tex, offset };
}

const texture *select_unshaded_classic_tile( const tileset &ts, const int sprite_index,
        const tile_render_params &rp )
{
    if( rp.ll == lit_level::MEMORIZED ) {
        return ts.get_memory_tile( sprite_index );
    }
    if( rp.use_night_vision_tiles ) {
        return rp.ll != lit_level::LOW ? ts.get_overexposed_tile( sprite_index ) :
               ts.get_night_tile( sprite_index );
    }
    if( rp.ll == lit_level::LOW ) {
        return ts.get_shadow_tile( sprite_index );
    }
    return nullptr;
}

sprite_geometry_input build_sprite_geometry_input(
    const point &p, const texture *sprite_tex, const tile_type &tile,
    const std::shared_ptr<const tileset> &tileset_ptr, const int tile_width,
    const int tile_height, const int width, const int height, const point &offset,
    const int height_3d, const int retract, const bool rotate_sprite, const int rota,
    const bool isometric, const bool allow_diagonal_rota, const bool track_bounds )
{
    sprite_geometry_input geometry_input;
    geometry_input.screen_position = p;
    geometry_input.sprite_size = point( width, height );
    geometry_input.screen_tile_size = point( tile_width, tile_height );
    geometry_input.tileset_tile_size = point( tileset_ptr->get_tile_width(),
                                       tileset_ptr->get_tile_height() );
    geometry_input.offset = tile.offset;
    geometry_input.offset_retracted = tile.offset_retracted;
    geometry_input.extra_offset = offset;
    geometry_input.stacked_height = height_3d;
    geometry_input.retract = retract;
    geometry_input.pixelscale = tile.pixelscale;
    geometry_input.rotate_sprite = rotate_sprite;
    geometry_input.rotation = rota;
    geometry_input.isometric = isometric;
    geometry_input.allow_diagonal_rotation = allow_diagonal_rota;
    geometry_input.calculate_opaque_bounds = track_bounds;
    if( sprite_tex ) {
        const SDL_Rect opaque = sprite_tex->get_opaque_rect();
        geometry_input.source_opaque_bounds = {
            point( opaque.x, opaque.y ), point( opaque.w, opaque.h )
        };
    }
    return geometry_input;
}

std::optional<size_t> resolve_tile_mask_fg( const tile_type &tile, const bool rota_fg )
{
    if( rota_fg && tile.mask_fg.has_value() && *tile.mask_fg >= 0 ) {
        return static_cast<size_t>( *tile.mask_fg );
    }
    return std::nullopt;
}

} // namespace

const texture *cata_tiles::resolve_lit_and_graded_sprite(
    const int sprite_index, const tile_render_params &rp,
    const cata_shader::variant_kind variant, const bool shader_bound,
    const std::optional<size_t> mask_fg )
{
    const texture *sprite_tex = tileset_ptr->get_tile( sprite_index );
    if( rp.tint ) {
        const texture *tinted =
            mask_fg.has_value()
            ? tileset_ptr->get_masked_tinted_tile(
                renderer, static_cast<size_t>( sprite_index ), mask_fg,
                rp.tint, std::nullopt, false )
            : tileset_ptr->get_tinted_tile(
                renderer, sprite_index, *rp.tint, sprite_tex );
        if( tinted != nullptr ) {
            sprite_tex = tinted;
        } else if( renderer_boundary_recovery_pending() ||
                   display_buffer_scope_recovery_pending() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_sprite_at: tint lost render target boundary" );
        }
    }
    if( rp.color_grading && rp.color_grading->active() ) {
        sprite_tex = apply_color_grading_with_guard( renderer, *tileset_ptr, sprite_index,
                     *rp.color_grading, sprite_tex );
    }
    if( rp.frozen_fallback ) {
        sprite_tex = apply_color_grading_with_guard( renderer, *tileset_ptr, sprite_index,
                     frozen_color_grading_mask(), sprite_tex );
    }
    if( shader_bound ) {
        return sprite_tex;
    }
    const bool recolored = rp.tint || rp.frozen_fallback ||
                           ( rp.color_grading && rp.color_grading->active() );
    if( recolored ) {
        std::string filter;
        if( variant == cata_shader::variant_kind::MEMORY ) {
            filter = tileset_ptr->get_memory_map_mode_at_upload();
        } else if( variant == cata_shader::variant_kind::SHADOW ) {
            filter = "color_pixel_grayscale";
        } else if( variant == cata_shader::variant_kind::NIGHT ) {
            filter = "color_pixel_nightvision";
        } else if( variant == cata_shader::variant_kind::OVEREXPOSED ) {
            filter = "color_pixel_overexposed";
        }
        if( !filter.empty() ) {
            sprite_tex = apply_color_grading_with_guard( renderer, *tileset_ptr, sprite_index,
                         color_grading_mask{}, sprite_tex, filter );
        }
        return sprite_tex;
    }
    if( const texture *ptr = select_unshaded_classic_tile( *tileset_ptr, sprite_index, rp ) ) {
        return ptr;
    }
    return sprite_tex;
}

void cata_tiles::apply_sprite_lighting_command( const tile_type &tile, const tile_render_params &rp,
        const texture *sprite_tex, const point &p, const SDL_Rect &destination,
        const smooth_lighting::quarter_turn render_turn, const CataFlipMode render_flip,
        const int width, const int height, const int retract, const int height_3d,
        const point &offset, const cata_shader::variant_kind variant, const bool shader_bound,
        sprite_draw_command &command )
{
    const cata_shader::variant_pass *const lit_vp = get_shared_variant_pass();
    const bool lit_sprite = shader_bound && smooth_lighting_active && lit_vp &&
                            lit_vp->lit_takes( variant );
    const bool apply_tint = m_cur_tint != nullptr && shader_bound && !lit_sprite &&
                            cata_shader::variant_takes_tint( variant );
    if( apply_tint ) {
        const tint_texture_mod mod = tint_texture_mod_for( *m_cur_tint );
        command.texture_mod = std::array<std::uint8_t, 4> { mod.r, mod.g, mod.b, mod.a };
    }
    if( !lit_sprite ) {
        return;
    }
    bool standing = false;
    if( !lit_per_tile ) {
        const std::optional<smooth_lighting::light_anchor> anchor =
            smooth_lighting::chosen_light_anchor( tile.light_anchor, rp.anchor );
        const SDL_Rect &opq = sprite_tex->get_opaque_rect();
        smooth_lighting::sprite_footprint footprint;
        footprint.size = point( width, height );
        footprint.opaque = half_open_rectangle<point>( point( opq.x, opq.y ),
                           point( opq.x + opq.w, opq.y + opq.h ) );
        footprint.flip_horizontal = ( render_flip & SDL_FLIP_HORIZONTAL ) != 0;
        footprint.flip_vertical = ( render_flip & SDL_FLIP_VERTICAL ) != 0;
        footprint.turn = render_turn;
        footprint.pixelscale = tile.pixelscale;
        footprint.top = ( retract > 0 ? tile.offset_retracted.y : tile.offset.y ) + offset.y -
                        ( height_3d - lit_level_height_3d );
        const smooth_lighting::tile_geometry tile_geom{ tileset_ptr->get_tile_width(),
                tileset_ptr->get_tile_height(), is_isometric() };
        standing = anchor ? *anchor == smooth_lighting::light_anchor::base :
                   smooth_lighting::sprite_stands( footprint, tile_geom );
    }
    command.lighting = prepare_lit_sprite( *sprite_tex, destination, render_turn, render_flip,
                                           rp.pos, p, standing );
}

bool cata_tiles::draw_sprite_at(
    const tile_type &tile, const weighted_int_list<std::vector<int>> &svlist,
    const point &p, unsigned int loc_rand, bool rota_fg, int rota,
    const tile_render_params &rp, int retract, int &height_3d, const point &offset,
    bool allow_diagonal_rota )
{
    const std::vector<int> *picked = svlist.pick( loc_rand );
    if( !picked || picked->empty() ) {
        return true;
    }
    const float opacity = rp.color_grading ? rp.color_grading->opacity : 1.0f;
    if( std::lround( 255.0f * opacity ) == 0 ) {
        height_3d += tile.height_3d;
        return true;
    }

    const bool allow_subtile_angle = !is_isometric() && pending_part_exact_angle_deg_.has_value() &&
                                     rp.tint.has_value() == pending_part_tint_.has_value() &&
                                     ( tile.rotates || tile.spec_version >= 2 );
    bool rotate_sprite = false;
    const int sprite_num = pick_rotation_for_sprite( *picked, rota_fg, rota,
                           allow_subtile_angle, rotate_sprite );
    const int sprite_index = ( *picked )[sprite_num];

    std::optional<sprite_command_frame> direct_frame;
    if( !command_frame_ ) {
        direct_frame.emplace( tileset_ptr );
    }
    sprite_command_frame &frame = command_frame_ ? *command_frame_ : *direct_frame;
    const auto ticket = frame.issue( tileset_ptr );
    if( !ticket ) {
        return false;
    }
    sprite_command_frame::submission_guard cancel_unsubmitted( frame );

    const cata_shader::variant_kind variant = compute_variant_kind( rp.ll,
            rp.use_night_vision_tiles );
    const bool scene_lit = smooth_lighting::lit_path_for( smooth_lighting_active,
                           rp.light == draw_light::scene, lit_extent.covers( rp.pos ) ) &&
                           !allow_diagonal_rota;
    const bool shown_unlit = smooth_lighting_active && !scene_lit;
    if( test_draw_light_log && test_draw_id ) {
        test_draw_light_log->push_back( { *test_draw_id, rp.light,
                                          smooth_lighting::chosen_light_anchor( tile.light_anchor, rp.anchor ) } );
    }
    on_out_of_scope end_unlit( [shown_unlit]() {
        if( shown_unlit ) {
            if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                vp->set_lit_suspended( false );
            }
        }
    } );
    bool shader_bound = false;
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        vp->set_lit_suspended( shown_unlit );
        const cata_shader::variant_pass::begin_result br =
            vp->try_begin( variant, m_zlev_tint_bound );
        if( br == cata_shader::variant_pass::begin_result::abort_frame ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_sprite_at: variant_pass left renderer in undefined shader-state bind" );
        }
        shader_bound = ( br == cata_shader::variant_pass::begin_result::bound );
    }

    const auto [sprite_tex, effective_offset] = resolve_warped_sprite_with_guard(
                renderer, *tileset_ptr, active_uv_warp_,
                resolve_lit_and_graded_sprite( sprite_index, rp, variant, shader_bound,
                        resolve_tile_mask_fg( tile, rota_fg ) ),
                tile, retract, offset );
    int width = 0;
    int height = 0;
    std::tie( width, height ) = sprite_tex->dimension();

    sprite_geometry_input geometry_input = build_sprite_geometry_input(
            p, sprite_tex, tile, tileset_ptr, tile_width, tile_height, width, height,
            effective_offset, height_3d, retract, rotate_sprite, rota, is_isometric(),
            allow_diagonal_rota, m_cur_bounds != nullptr );
    apply_subtile_sprite_geometry( tile, static_cast<int>( picked->size() ), sprite_num,
                                   rotate_sprite, geometry_input );
    sprite_draw_command command{ *ticket, sprite_index,
                                 prepare_sprite_geometry( geometry_input ), tile.height_3d, std::nullopt };
    const sprite_geometry_result &geometry = command.geometry;
    const SDL_Rect destination = { geometry.destination.origin.x, geometry.destination.origin.y,
                                   geometry.destination.size.x, geometry.destination.size.y
                                 };
    const CataFlipMode render_flip = static_cast<CataFlipMode>(
                                         ( geometry.flip_horizontal ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE ) |
                                         ( geometry.flip_vertical ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE ) );
    const smooth_lighting::quarter_turn render_turn = geometry.angle == 90.0
            ? smooth_lighting::quarter_turn::clockwise
            : geometry.angle == -90.0 ? smooth_lighting::quarter_turn::counterclockwise
            : smooth_lighting::quarter_turn::none;
    record_sprite_bounds_and_tint( geometry, destination, sprite_index, render_flip, opacity,
                                   m_cur_bounds, m_cur_tint_sprites );

    apply_sprite_lighting_command( tile, rp, sprite_tex, p, destination, render_turn, render_flip,
                                   width, height, retract, height_3d, effective_offset, variant,
                                   shader_bound, command );
    if( command.lighting && render_turn == smooth_lighting::quarter_turn::none &&
        std::abs( geometry.angle ) > 1e-4 ) {
        command.lighting->angle_deg = geometry.angle;
    }
    if( pending_gray_overlay_ ) {
        const SDL_Color &color = *pending_gray_overlay_;
        command.gray_overlay = std::array<std::uint8_t, 4> { color.r, color.g, color.b,
                static_cast<std::uint8_t>( std::lround( color.a * opacity ) )
                                                           };
    }
    bool d3d_adjustment = false;
#if defined(_WIN32) && defined(CROSS_LINUX)
    d3d_adjustment = direct3d_mode;
#endif
    const sprite_asset_binding binding { renderer, sprite_tex,
                                         command.gray_overlay ? tileset_ptr->get_silhouette_tile( sprite_index ) : nullptr,
                                         d3d_adjustment
                                       };
    if( !frame.submit( command, binding, tileset_ptr, height_3d ) ) {
        return false;
    }
    cancel_unsubmitted.accepted();
    return true;
}

bool cata_tiles::draw_tile_at(
    const tile_type &tile, const point &p, unsigned int loc_rand, int rota,
    const tile_render_params &rp, int retract, int &height_3d,
    const point &offset, bool allow_diagonal_rota )
{
    int fake_int = height_3d;
    if( pending_subtile_vpart_pass_ != subtile_vpart_pass::foreground &&
        !tile.suppress_parasitic_bg ) {
        draw_sprite_at( tile, tile.bg, p, loc_rand, /*fg:*/ false, rota, rp,
                        retract, fake_int, offset, allow_diagonal_rota );
    }
    if( pending_subtile_vpart_pass_ != subtile_vpart_pass::background ) {
        draw_sprite_at( tile, tile.fg, p, loc_rand, /*fg:*/ true, rota, rp,
                        retract, height_3d, offset, allow_diagonal_rota );
    }
    return true;
}

bool cata_tiles::would_apply_vision_effects( const visibility_type visibility ) const
{
    return visibility != visibility_type::CLEAR;
}

bool cata_tiles::apply_vision_effects( const tripoint_bub_ms &pos,
                                       const visibility_type visibility,
                                       int &height_3d )
{
    if( !would_apply_vision_effects( visibility ) ) {
        return false;
    }
    static const std::array<std::string, 5> light_names = {{
            "lighting_hidden", "lighting_lowlight_light", "lighting_boomered_light",
            "lighting_boomered_dark", "lighting_lowlight_dark"
        }
    };
    const std::string *light_name = &empty_string;
    switch( visibility ) {
        case visibility_type::HIDDEN:
            light_name = &light_names[0];
            break;
        case visibility_type::LIT:
            light_name = &light_names[1];
            break;
        case visibility_type::BOOMER:
            light_name = &light_names[2];
            break;
        case visibility_type::BOOMER_DARK:
            light_name = &light_names[3];
            break;
        case visibility_type::DARK:
            light_name = &light_names[4];
            break;
        case visibility_type::CLEAR:
            break;
    }
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    m_draw_light = draw_light::fixed;
    draw_from_id_string( *light_name, TILE_CATEGORY::LIGHTING, empty_string, pos, 0, 0,
                         lit_level::LIT, false, height_3d );
    return true;
}

const memorized_tile &cata_tiles::get_terrain_memory_at( const tripoint_abs_ms &p ) const
{
    if( active_snapshot_ != nullptr ) {
        const tripoint_bub_ms bp( p.x() - active_snapshot_->header.abs_ms_origin.x(),
                                  p.y() - active_snapshot_->header.abs_ms_origin.y(), p.z() );
        if( const memorized_tile *const mt = active_snapshot_->find_memory_tile( bp ) ) {
            return !mt->get_ter_id().empty() ? *mt : mm_submap::default_tile;
        }
    }
    return mm_submap::default_tile;
}

const memorized_tile &cata_tiles::get_furniture_memory_at( const tripoint_abs_ms &p ) const
{
    if( active_snapshot_ != nullptr ) {
        const tripoint_bub_ms bp( p.x() - active_snapshot_->header.abs_ms_origin.x(),
                                  p.y() - active_snapshot_->header.abs_ms_origin.y(), p.z() );
        if( const memorized_tile *const mt = active_snapshot_->find_memory_tile( bp ) ) {
            return string_starts_with( mt->get_dec_id(), "f_" ) ? *mt : mm_submap::default_tile;
        }
    }
    return mm_submap::default_tile;
}

const memorized_tile &cata_tiles::get_trap_memory_at( const tripoint_abs_ms &p ) const
{
    if( active_snapshot_ != nullptr ) {
        const tripoint_bub_ms bp( p.x() - active_snapshot_->header.abs_ms_origin.x(),
                                  p.y() - active_snapshot_->header.abs_ms_origin.y(), p.z() );
        if( const memorized_tile *const mt = active_snapshot_->find_memory_tile( bp ) ) {
            return string_starts_with( mt->get_dec_id(), "tr_" ) ? *mt : mm_submap::default_tile;
        }
    }
    return mm_submap::default_tile;
}

const memorized_tile &cata_tiles::get_vpart_memory_at( const tripoint_abs_ms &p ) const
{
    if( active_snapshot_ != nullptr ) {
        const tripoint_bub_ms bp( p.x() - active_snapshot_->header.abs_ms_origin.x(),
                                  p.y() - active_snapshot_->header.abs_ms_origin.y(), p.z() );
        if( const memorized_tile *const mt = active_snapshot_->find_memory_tile( bp ) ) {
            return string_starts_with( mt->get_dec_id(), "vp_" ) ? *mt : mm_submap::default_tile;
        }
    }
    return mm_submap::default_tile;
}

void cata_tiles::draw_square_below( const point_bub_ms &p, const nc_color &col,
                                    const int sizefactor )
{
    flush_sprite_shader_for_untextured_draw();
    const SDL_Color sdlcol = curses_color_to_SDL( col );
    SDL_Rect sdlrect;
    const point screen = player_to_screen( p );
    if( is_isometric() ) {
        sdlrect.w = ( tile_width * 3 ) / ( sizefactor * 4 );
        if( tile_width % 2 != sdlrect.w % 2 ) {
            sdlrect.w++;
        }
        sdlrect.h = ( tile_width * 3 ) / ( sizefactor * 8 );
        if( tile_width / 2 % 2 != sdlrect.h % 2 ) {
            sdlrect.h++;
        }
        sdlrect.x = screen.x + divide_round_down( tile_width - sdlrect.w, 2 );
        sdlrect.y = screen.y + tile_height + divide_round_down( -tile_width - sdlrect.h * 2, 4 );
    } else {
        sdlrect.w = tile_width / sizefactor;
        if( tile_width % 2 != sdlrect.w % 2 ) {
            sdlrect.w++;
        }
        sdlrect.h = tile_height / sizefactor;
        if( tile_height % 2 != sdlrect.h % 2 ) {
            sdlrect.h++;
        }
        sdlrect.x = screen.x + divide_round_down( tile_width - sdlrect.w, 2 );
        sdlrect.y = screen.y + divide_round_down( tile_height - sdlrect.h, 2 );
    }
    geometry->rect( renderer, sdlrect, sdlcol );
}

bool cata_tiles::draw_layer_view( const tile_layer_view &view, int &height_3d )
{
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( view.fixed_light ) {
        m_draw_light = draw_light::fixed;
    }
    return draw_from_id_string( view.id, view.category, view.subcategory, view.position,
                                view.subtile, view.rotation, view.light, view.night_vision, height_3d );
}

bool cata_tiles::draw_terrain( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                               const std::array<bool, 5> &invisible )
{
    const render_world_snapshot &snap = *active_snapshot_;
    if( const render_tile_override_views *const ov = snap.find_override_views( p );
        ov != nullptr && ov->terrain.has_value() ) {
        return draw_layer_view( *ov->terrain, height_3d );
    }
    if( !invisible[0] ) {
        const tile_render_info::sprite &cap = std::get<tile_render_info::sprite>( m_cur_tile->var );
        if( !cap.ter_content ) {
            return false;
        }
        const std::string &tname = cap.ter_content.id().str();
        if( snap.header.observer_z_range == 0 && tname == "t_open_air" ) {
            return false;
        }
        layer_capture_->assign( tname, TILE_CATEGORY::TERRAIN, std::string{}, p,
                                cap.ter_content_subtile, cap.ter_content_rotation, ll,
                                nv_goggles_activated, snap.header.abs_pos( p ) );
        return draw_layer_view( *layer_capture_, height_3d );
    }
    if( const memorized_tile *const mt = snap.find_memory_tile( p );
        mt != nullptr && !mt->get_ter_id().empty() ) {
        if( snap.header.observer_z_range == 0 && mt->get_ter_id() == "t_open_air" ) {
            return false;
        }
        layer_capture_->assign( mt->get_ter_id(), TILE_CATEGORY::TERRAIN, std::string{}, p,
                                mt->get_ter_subtile(), mt->get_ter_rotation(),
                                lit_level::MEMORIZED, nv_goggles_activated,
                                snap.header.abs_pos( p ) );
        return draw_layer_view( *layer_capture_, height_3d );
    }
    return false;
}

bool cata_tiles::draw_furniture( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible )
{
    const render_world_snapshot &snap = *active_snapshot_;
    if( const render_tile_override_views *const ov = snap.find_override_views( p );
        ov != nullptr && ov->furniture.has_value() ) {
        return draw_layer_view( *ov->furniture, height_3d );
    }
    if( !invisible[0] ) {
        const tile_render_info::sprite &cap = std::get<tile_render_info::sprite>( m_cur_tile->var );
        if( !cap.furn_content ) {
            return false;
        }
        layer_capture_->assign( cap.furn_content.id().str(), TILE_CATEGORY::FURNITURE, std::string{},
                                p, cap.furn_content_subtile, cap.furn_content_rotation, ll,
                                nv_goggles_activated, snap.header.abs_pos( p ) );
        return draw_layer_view( *layer_capture_, height_3d );
    }
    if( const memorized_tile *const mt = snap.find_memory_tile( p );
        mt != nullptr && string_starts_with( mt->get_dec_id(), "f_" ) ) {
        layer_capture_->assign( mt->get_dec_id(), TILE_CATEGORY::FURNITURE, std::string{}, p,
                                mt->get_dec_subtile(), mt->get_dec_rotation(),
                                lit_level::MEMORIZED, nv_goggles_activated,
                                snap.header.abs_pos( p ) );
        return draw_layer_view( *layer_capture_, height_3d );
    }
    return false;
}

bool cata_tiles::draw_trap( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                            const std::array<bool, 5> &invisible )
{
    const render_world_snapshot &snap = *active_snapshot_;
    if( const render_tile_override_views *const ov = snap.find_override_views( p );
        ov != nullptr && ov->trap.has_value() ) {
        return draw_layer_view( *ov->trap, height_3d );
    }
    if( !invisible[0] ) {
        const tile_render_info::sprite &cap = std::get<tile_render_info::sprite>( m_cur_tile->var );
        if( !cap.trap_content ) {
            return false;
        }
        layer_capture_->assign( cap.trap_content.id().str(), TILE_CATEGORY::TRAP, std::string{}, p,
                                cap.trap_content_subtile, cap.trap_content_rotation, ll,
                                nv_goggles_activated, snap.header.abs_pos( p ) );
        return draw_layer_view( *layer_capture_, height_3d );
    }
    if( const memorized_tile *const mt = snap.find_memory_tile( p );
        mt != nullptr && string_starts_with( mt->get_dec_id(), "tr_" ) ) {
        layer_capture_->assign( mt->get_dec_id(), TILE_CATEGORY::TRAP, std::string{}, p,
                                mt->get_dec_subtile(), mt->get_dec_rotation(),
                                lit_level::MEMORIZED, nv_goggles_activated,
                                snap.header.abs_pos( p ) );
        return draw_layer_view( *layer_capture_, height_3d );
    }
    return false;
}

bool cata_tiles::draw_part_con( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                const std::array<bool, 5> &invisible )
{
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    if( cap.part_con_content && !invisible[0] ) {
        const std::string &trname = tr_unfinished_construction.str();
        return draw_from_id_string( trname, TILE_CATEGORY::TRAP, empty_string, p, 0,
                                    0, ll, nv_goggles_activated, height_3d );
    }
    return false;
}

bool cata_tiles::draw_graffiti( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                const std::array<bool, 5> &invisible )
{
    const render_world_snapshot &snap = *active_snapshot_;
    const auto &graf_ov = snap.graffiti_overrides();
    const auto override = graf_ov.find( p );
    const bool overridden = override != graf_ov.end();
    std::string graffiti_text;
    int rotation = 0;
    lit_level lit = ll;
    if( overridden ) {
        const render_tile_override_views *const ov = snap.find_override_views( p );
        if( ov == nullptr || !ov->has_graffiti_override ) {
            return false;
        }
        graffiti_text = ov->graffiti_text;
        rotation = ov->graffiti_rotation;
        lit = lit_level::LIT;
    } else {
        const tile_render_info::sprite &cap =
            std::get<tile_render_info::sprite>( m_cur_tile->var );
        if( invisible[0] || cap.graffiti_content.empty() ) {
            return false;
        }
        graffiti_text = cap.graffiti_content;
        rotation = cap.graffiti_content_rotation;
    }
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( overridden ) {
        m_draw_light = draw_light::fixed;
    }
    const std::string tile = "graffiti_" +
                             to_upper_case( string_replace( remove_punctuations( graffiti_text ), " ",
                                            "_" ) ).substr( 0, 32 );
    return draw_from_id_string( tileset_ptr->find_tile_type( tile ) ? tile : "graffiti",
                                TILE_CATEGORY::NONE, empty_string, p, 0, rotation, lit, false, height_3d );
}

#endif // TILES
