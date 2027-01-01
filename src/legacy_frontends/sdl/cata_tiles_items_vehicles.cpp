#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "avatar.h"
#include "domains/items/itype.h"
#include "domains/map/field_type.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/dynamic_tile_capture.h"
#include "legacy_frontends/sdl/dynamic_tile_view.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/tile_tint.h"

namespace
{

std::string pick_weighted_layer_sprite( const layer_context_sprites &layer_var, int roll )
{
    for( const auto &sprite_list : layer_var.sprite ) {
        roll -= sprite_list.second;
        if( roll < 0 ) {
            return sprite_list.first;
        }
    }
    return std::string{};
}

void draw_vehicle_preview_selection( const SDL_Renderer_Ptr &renderer,
                                     const GeometryRenderer_Ptr &geometry,
                                     const point_rel_ms &first, const point_rel_ms &second,
                                     const point_rel_ms &cursor_vp_mount, const point &center_px,
                                     const int tile_width, const int tile_height )
{
    const SDL_Rect area = cata_tiles::vehicle_preview_selection_rect(
                              first, second, cursor_vp_mount, center_px,
                              point( tile_width, tile_height ) );
    SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, saved_blend );
    SDL_Color saved_color{ 0, 0, 0, 255 };
    SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                            &saved_color.a );
    on_out_of_scope restore_overlay_state( [&renderer, saved_blend, saved_color]() {
        SetRenderDrawBlendMode( renderer, saved_blend );
        SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b, saved_color.a );
    } );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    geometry->rect( renderer, area, SDL_Color{ 64, 160, 255, 72 } );
    SetRenderDrawColor( renderer, 96, 192, 255, 255 );
    RenderDrawRect( renderer, &area );
}

} // namespace

bool cata_tiles::draw_contextual_field_layer( const std::string &terfurn_key,
        const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
        const field_type_id &fld, const field_render_view &view )
{
    const auto itt = tileset_ptr->field_layer_data.find( terfurn_key );
    if( itt == tileset_ptr->field_layer_data.end() ) {
        return false;
    }
    for( const layer_context_sprites &layer_var : itt->second ) {
        if( fld.id().str() != layer_var.id ) {
            continue;
        }
        const int roll = simple_point_hash( p.xy().raw() ) % layer_var.total_weight;
        const std::string sprite_to_draw = pick_weighted_layer_sprite( layer_var, roll );
        draw_from_id_string( sprite_to_draw, TILE_CATEGORY::FIELD, empty_string, p,
                             view.context_subtile, view.context_rotation, ll, nv_goggles_activated,
                             height_3d, view.intensity, "", layer_var.offset );
        return true;
    }
    return true;
}

bool cata_tiles::draw_contextual_item_key( const std::string &terfurn_key,
        const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
        const std::vector<item_layer_view> &layer_items, bool &drawtop )
{
    const auto itt = tileset_ptr->item_layer_data.find( terfurn_key );
    if( itt == tileset_ptr->item_layer_data.end() ) {
        return false;
    }
    for( const layer_context_sprites &layer_var : itt->second ) {
        for( const item_layer_view &i : layer_items ) {
            if( i.id != layer_var.id ) {
                continue;
            }
            const std::string sprite_to_draw = pick_weighted_layer_sprite(
                                                   layer_var, i.seed % layer_var.total_weight );
            std::string layer_variant = i.variant + layer_var.append_suffix;
            if( !find_tile_looks_like( sprite_to_draw, TILE_CATEGORY::ITEM, layer_variant ) ) {
                continue;
            }
            restore_on_out_of_scope restore_mask( pending_color_grading_ );
            pending_color_grading_ = i.color_grading;
            draw_from_id_string( sprite_to_draw, TILE_CATEGORY::ITEM, i.category, p, 0, 0,
                                 ll, nv_goggles_activated, height_3d, 0, layer_variant,
                                 layer_var.offset );
            if( i.same_type_as_uppermost ) {
                drawtop = false;
            }
            break;
        }
    }
    return true;
}

bool cata_tiles::draw_contextual_item_layers( const tripoint_bub_ms &p, const lit_level ll,
        int &height_3d, const dynamic_tile_context &tile,
        const std::vector<item_layer_view> &layer_items, bool &drawtop )
{
    bool has_drawn_item = draw_contextual_item_key( tile.furniture, p, ll, height_3d,
                          layer_items, drawtop );
    if( has_drawn_item ) {
        return true;
    }
    for( const std::string &f : tile.furniture_flags ) {
        has_drawn_item |= draw_contextual_item_key( f, p, ll, height_3d, layer_items, drawtop );
    }
    if( has_drawn_item ) {
        return true;
    }
    if( draw_contextual_item_key( tile.terrain, p, ll, height_3d, layer_items, drawtop ) ) {
        return true;
    }
    for( const std::string &f : tile.terrain_flags ) {
        draw_contextual_item_key( f, p, ll, height_3d, layer_items, drawtop );
    }
    return false;
}

bool cata_tiles::draw_uppermost_item_at( const tripoint_bub_ms &p, const lit_level ll,
        int &height_3d, const std::array<bool, 5> &invisible, const bool it_overridden,
        const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>>::const_iterator &it_override,
        const bool drawtop )
{
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    if( !drawtop && !it_overridden ) {
        if( cap.item_count > 1 && cap.sees_items ) {
            draw_item_highlight( p, height_3d );
        }
        return false;
    }
    itype_id it_id;
    mtype_id mon_id;
    std::string variant;
    bool hilite = false;
    const itype *it_type = nullptr;
    if( it_overridden ) {
        it_id = std::get<0>( it_override->second );
        mon_id = std::get<1>( it_override->second );
        hilite = std::get<2>( it_override->second );
        it_type = item::find_type( it_id );
    } else if( !invisible[0] && cap.sees_items ) {
        it_id = cap.item_content;
        mon_id = cap.item_corpse_mtype;
        variant = cap.item_variant;
        hilite = cap.item_count > 1;
        it_type = item::find_type( it_id );
    }
    if( !it_type || it_id.is_null() ) {
        return false;
    }
    const std::string disp_id = it_id == itype_corpse && mon_id ?
                                "corpse_" + mon_id.str() : it_id.str();
    const lit_level lit = it_overridden ? lit_level::LIT : ll;
    const bool nv = it_overridden ? false : nv_goggles_activated;
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( it_overridden ) {
        m_draw_light = draw_light::fixed;
    }
    restore_on_out_of_scope restore_mask( pending_color_grading_ );
    pending_color_grading_ = it_overridden ? it_type->color_grading : cap.item_color_grading;
    const bool ret_draw_items = draw_from_id_string( disp_id, TILE_CATEGORY::ITEM,
                                it_type->get_item_type_string(), p, 0, 0, lit, nv, height_3d,
                                0, variant );
    if( ret_draw_items && hilite ) {
        draw_item_highlight( p, height_3d );
    }
    return ret_draw_items;
}

bool cata_tiles::draw_field_or_item( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible )
{
    const render_world_snapshot &snap = *active_snapshot_;
    const auto &fld_ov = snap.field_overrides();
    const auto &it_ov = snap.item_overrides();
    const auto fld_override = fld_ov.find( p );
    const bool fld_overridden = fld_override != fld_ov.end();
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    const field_type_id &cached_fld = cap.field_content;
    const field_type_id &fld = fld_overridden ? fld_override->second : cached_fld;
    const auto it_override = it_ov.find( p );
    const bool it_overridden = it_override != it_ov.end();

    if( !fld_overridden && !cached_fld && !it_overridden &&
        ( invisible[0] || !cap.sees_items || cap.item_count == 0 ) ) {
        return false;
    }

    const render_dynamic_tile_extras *const extras =
        active_snapshot_ != nullptr ? active_snapshot_->find_dynamic_extras( p ) : nullptr;
    bool ret_draw_field = false;
    if( extras != nullptr ) {
        for( const field_render_view &view : extras->fields ) {
            if( fld_overridden ) {
                ret_draw_field = draw_from_id_string( view.id, TILE_CATEGORY::FIELD, empty_string,
                                                      p, view.subtile, view.rotation, lit_level::LIT,
                                                      false, height_3d, view.intensity );
                continue;
            }
            bool has_drawn_field = false;
            if( extras->tile_ctx ) {
                has_drawn_field = draw_contextual_field_layer( extras->tile_ctx->furniture, p, ll,
                                  height_3d, fld, view );
                if( !has_drawn_field ) {
                    has_drawn_field = draw_contextual_field_layer( extras->tile_ctx->terrain, p, ll,
                                      height_3d, fld, view );
                }
            }
            if( !has_drawn_field ) {
                draw_from_id_string( view.id, TILE_CATEGORY::FIELD, empty_string,
                                     p, view.subtile, view.rotation, ll, nv_goggles_activated,
                                     height_3d, view.intensity );
            }
        }
    }

    bool ret_draw_items = false;
    if( fld.obj().display_items ) {
        bool drawtop = true;
        if( !invisible[0] && extras != nullptr && extras->tile_ctx && !extras->item_layers.empty() ) {
            draw_contextual_item_layers( p, ll, height_3d, *extras->tile_ctx, extras->item_layers,
                                         drawtop );
        }
        ret_draw_items = draw_uppermost_item_at( p, ll, height_3d, invisible, it_overridden,
                         it_override, drawtop );
    }
    return ret_draw_field && ret_draw_items;
}

bool cata_tiles::draw_vpart_no_roof( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible )
{
    return draw_vpart( p, ll, height_3d, invisible, false );
}

bool cata_tiles::draw_vpart_roof( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                  const std::array<bool, 5> &invisible )
{
    return draw_vpart( p, ll, height_3d, invisible, true );
}

bool cata_tiles::draw_vpart( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                             const std::array<bool, 5> &invisible, bool roof )
{
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    if( cap.vpart_content.is_null() && cap.subtile_vparts.empty() ) {
        return false;
    }
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    const auto &vp_ov = active_snapshot_->vpart_overrides();
    const bool vp_is_overridden = !vp_ov.empty() && vp_ov.find( p ) != vp_ov.end();
    if( vp_is_overridden ) {
        m_draw_light = draw_light::fixed;
    }
    lit_level effective_ll = invisible[0] ? lit_level::MEMORIZED : ll;
    if( !cap.subtile_vparts.empty() ) {
        return draw_subtile_vparts_in_tile( cap, p, effective_ll, height_3d, invisible, roof );
    }
    point smooth_veh_off;
    if( !invisible[0] && cap.vpart_vehicle_id != 0 &&
        !vp_is_overridden &&
        smooth_entities_enabled() && active_snapshot_ != nullptr ) {
        if( const render_vehicle_entry *const veh =
                active_snapshot_->find_vehicle( cap.vpart_vehicle_id ) ) {
            smooth_veh_off = smooth_vehicle_offset_px_exact(
                                 veh->stable_id, veh->prev_exact_x, veh->prev_exact_y,
                                 veh->exact_x, veh->exact_y, veh->abs_pos.z(),
                                 veh->is_player_vehicle );
            if( m_collecting_glide_critters && smooth_veh_off.y > 0 ) {
                ( roof ? m_deferred_glide_vparts_roof : m_deferred_glide_vparts_no_roof )
                .push_back( { m_cur_tile, p, ll, height_3d, invisible, roof } );
                return false;
            }
        }
    }
    restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
    m_entity_draw_offset += smooth_veh_off;
    if( !invisible[0] ) {
        int height_3d_temp = height_3d;
        pending_part_tint_ = cap.vpart_tint;
        const bool ret = draw_from_id_string(
                             "vp_" + cap.vpart_content.str(), TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                             cap.vpart_subtile, cap.vpart_rotation, ll, nv_goggles_activated,
                             height_3d_temp, 0, cap.vpart_variant );
        pending_part_tint_ = std::nullopt;
        if( ret && cap.vpart_has_cargo ) {
            draw_item_highlight( p, height_3d_temp );
        }
        if( !roof ) {
            height_3d = height_3d_temp;
        }
        if( ret && !cap.vpart_carried_furn.empty() ) {
            draw_from_id_string( cap.vpart_carried_furn, TILE_CATEGORY::FURNITURE, empty_string, p, 0,
                                 angle_to_dir4( 0_degrees ), ll, nv_goggles_activated, height_3d );
        }
        return ret;
    }
    if( !roof ) {
        int height_3d_mem = height_3d;
        return draw_from_id_string( cap.vpart_content.str(), TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                                    cap.vpart_subtile, cap.vpart_rotation, lit_level::MEMORIZED,
                                    nv_goggles_activated, height_3d_mem, 0, cap.vpart_variant );
    }
    return false;
}

SDL_Rect cata_tiles::vehicle_preview_selection_rect( const point_rel_ms &first,
        const point_rel_ms &second, const point_rel_ms &cursor_vp_mount,
        const point &center_px, const point &tile_size )
{
    const point_rel_ms first_tile = ( first + cursor_vp_mount ).rotate( 3 );
    const point_rel_ms second_tile = ( second + cursor_vp_mount ).rotate( 3 );
    const int left = std::min( first_tile.x(), second_tile.x() );
    const int top = std::min( first_tile.y(), second_tile.y() );
    const int right = std::max( first_tile.x(), second_tile.x() );
    const int bottom = std::max( first_tile.y(), second_tile.y() );
    return SDL_Rect{ center_px.x + left * tile_size.x, center_px.y + top * tile_size.y,
                     ( right - left + 1 ) *tile_size.x, ( bottom - top + 1 ) *tile_size.y };
}

bool cata_tiles::draw_vehicle_preview( const catacurses::window &w_disp, const vehicle &veh,
                                       const point_rel_ms &cursor_vp_mount, int &cpart,
                                       const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection,
                                       int deck, bool coarse, bool show_anchors )
{
    if( is_isometric() ) {
        return false;
    }
    restore_on_out_of_scope restore_origin( o );
    restore_on_out_of_scope restore_pixel_origin( op );
    restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
    const int saved_zoom = current_draw_scale_;
    on_out_of_scope restore_scale( [this, saved_zoom]() {
        set_draw_scale( saved_zoom );
    } );
    constexpr int preview_scale = 16;
    set_draw_scale( preview_scale );

    const window_dimensions dim = get_window_dimensions( w_disp );
    const point win_px_beg = dim.window_pos_pixel;
    const point win_px_size = dim.window_size_pixel / get_scaling_factor();
    const point center_px = win_px_beg + ( win_px_size - point( tile_width, tile_height ) ) / 2;
    o = point::zero;
    op = center_px;
    m_entity_draw_offset = point::zero;

    const bool had_clip = RenderIsClipEnabled( renderer );
    SDL_Rect saved_clip;
    RenderGetClipRect( renderer, &saved_clip );
    on_out_of_scope restore_clip( [this, had_clip, saved_clip]() {
        RenderSetClipRect( renderer, had_clip ? &saved_clip : nullptr );
    } );
    const SDL_Rect clip{ win_px_beg.x, win_px_beg.y, win_px_size.x, win_px_size.y };
    RenderSetClipRect( renderer, &clip );

    if( veh.is_subtile() ) {
        return draw_subtile_vehicle_preview( w_disp, veh, cursor_vp_mount, cpart, selection,
                                             deck, win_px_beg, win_px_size, coarse, show_anchors );
    }

    int center_part = -1;
    for( const int part_idx : veh.all_parts_at_location( vpart_location_structure ) ) {
        const vehicle_part &vp = veh.part( part_idx );
        if( vp.mount_level != deck ) {
            continue;
        }
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile(
                                     veh, vp.mount_pos3(), false, false );
        if( vd.id.is_null() ) {
            continue;
        }
        const point_rel_ms q = ( vp.mount + cursor_vp_mount ).rotate( 3 );
        const tripoint_bub_ms screen_tile( tripoint( q.x(), q.y(), 0 ) );
        const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
        int height_3d = 0;
        pending_part_tint_ = get_vpart_tint( veh, vp.mount_pos3() );
        draw_from_id_string( "vp_" + vd.id.str(), TILE_CATEGORY::VEHICLE_PART, empty_string,
                             screen_tile, subtile, 0, lit_level::LIT, false, height_3d, 0,
                             vd.variant.id );
        pending_part_tint_ = std::nullopt;
        if( vd.has_cargo ) {
            draw_item_highlight( screen_tile, height_3d );
        }
        if( q == point_rel_ms::zero ) {
            center_part = part_idx;
        }
    }
    cpart = center_part;

    if( selection ) {
        flush_sprite_shader_for_untextured_draw();
        draw_vehicle_preview_selection( renderer, geometry, selection->first, selection->second,
                                        cursor_vp_mount, center_px, tile_width, tile_height );
    }
    draw_from_id_string( "cursor", tripoint_bub_ms( tripoint::zero ), 0, 0, lit_level::LIT,
                         false );
    return true;
}

bool cata_tiles::render_character_preview_work_pass( const Character &ch, const int work_w,
        const int work_h, sprite_screen_bounds &bounds )
{
    op = point( tile_width, work_h - tile_height * 2 );
    o = point::zero;
    m_entity_draw_offset = point::zero;
    sprite_screen_bounds *const previous_bounds = m_cur_bounds;
    m_cur_bounds = &bounds;
    on_out_of_scope restore_bounds( [this, previous_bounds]() {
        m_cur_bounds = previous_bounds;
    } );
    scoped_render_target preview_scope( renderer, char_preview_work_tex.get(),
                                        get_shared_variant_pass() );
    if( !preview_scope.is_valid() ) {
        return false;
    }
    const SDL_Rect clip{ 0, 0, work_w, work_h };
    RenderSetClipRect( renderer, &clip );
    SetRenderDrawColor( renderer, 0, 0, 0, 0 );
    RenderClear( renderer );
    int height_3d = 0;
    draw_entity_with_overlays( ch, tripoint_bub_ms( tripoint::zero ), lit_level::BRIGHT,
                               height_3d, FacingDirection::RIGHT );
    const bool drawn = bounds.valid;
    RenderSetClipRect( renderer, nullptr );
    return drawn;
}

SDL_Texture *cata_tiles::render_character_preview( const Character &ch, const int scale,
        int &out_w, int &out_h )
{
    out_w = 0;
    out_h = 0;
    if( is_isometric() || scale <= 0 ) {
        return nullptr;
    }
    const int saved_zoom = current_draw_scale_;
    on_out_of_scope restore_scale( [this, saved_zoom]() {
        set_draw_scale( saved_zoom );
    } );
    set_draw_scale( scale );

    const int work_w = tile_width * 3;
    const int work_h = tile_height * 3;
    if( work_w <= 0 || work_h <= 0 ) {
        return nullptr;
    }
    if( !char_preview_work_tex || char_preview_work_w != work_w || char_preview_work_h != work_h ) {
        char_preview_work_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                               SDL_TEXTUREACCESS_TARGET, work_w, work_h );
        if( !char_preview_work_tex ) {
            return nullptr;
        }
        SetTextureBlendMode( char_preview_work_tex, SDL_BLENDMODE_BLEND );
        char_preview_work_w = work_w;
        char_preview_work_h = work_h;
    }

    sprite_screen_bounds bounds;
    if( !render_character_preview_work_pass( ch, work_w, work_h, bounds ) ) {
        return nullptr;
    }

    const point min( std::max( 0, bounds.x ), std::max( 0, bounds.y ) );
    const point max( std::min( work_w, bounds.x + bounds.w ) - 1,
                     std::min( work_h, bounds.y + bounds.h ) - 1 );
    if( max.x < min.x || max.y < min.y ) {
        return nullptr;
    }
    const int crop_w = max.x - min.x + 1;
    const int crop_h = max.y - min.y + 1;
    if( !char_preview_tex || char_preview_w != crop_w || char_preview_h != crop_h ) {
        char_preview_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_TARGET, crop_w, crop_h );
        if( !char_preview_tex ) {
            return nullptr;
        }
        SetTextureBlendMode( char_preview_tex, SDL_BLENDMODE_BLEND );
        char_preview_w = crop_w;
        char_preview_h = crop_h;
    }

    SDL_Texture *result = nullptr;
    scoped_render_target crop_scope( renderer, char_preview_tex.get(), get_shared_variant_pass() );
    if( crop_scope.is_valid() ) {
        SetRenderDrawColor( renderer, 0, 0, 0, 0 );
        RenderClear( renderer );
        const SDL_Rect src{ min.x, min.y, crop_w, crop_h };
        const SDL_Rect dst{ 0, 0, crop_w, crop_h };
        RenderCopy( renderer, char_preview_work_tex, &src, &dst );
        result = char_preview_tex.get();
        out_w = crop_w;
        out_h = crop_h;
    }
    return result;
}

#endif // TILES
