#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/options.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

const vpart_location_id vpart_location_structure( "structure" );

struct preview_subtile_item {
    int part_idx = -1;
    int z_order = 0;
    bool at_cursor = false;
    tripoint_bub_ms screen_tile;
    vehicle_part_sprite entry;
};

struct preview_part_pick {
    int part_idx = -1;
    int z_order = INT_MIN;
    int dist_sq = INT_MAX;
    bool roof = false;
};

struct preview_selection_state {
    int visible_center_part = -1;
    bool visible_center_is_roof = false;
    int fallback_center_part = -1;
    int fallback_center_z = INT_MIN;
    bool fallback_center_is_roof = false;
    preview_part_pick visible_fp;
    preview_part_pick fallback_fp;
};

bool subtile_footprint_contains( const vehicle &veh, const vehicle_part &vp,
                                 const point_rel_ms &mount )
{
    const point esz = veh.effective_sub_size( vp );
    const int hx = std::max( 1, esz.x );
    const int hy = std::max( 1, esz.y );
    const int dx = mount.x() - vp.mount.x();
    const int dy = mount.y() - vp.mount.y();
    return std::abs( 2 * dx ) <= hx && std::abs( 2 * dy ) <= hy;
}

void update_footprint_pick( preview_part_pick &best, const int part_idx, const int z_order,
                            const bool roof, const int dist_sq, const bool prefer_under_roof )
{
    const bool better_roof = prefer_under_roof ? ( !roof && best.roof ) : ( roof && !best.roof );
    const bool better = best.part_idx < 0 || better_roof ||
                        ( roof == best.roof &&
                          ( z_order > best.z_order ||
                            ( z_order == best.z_order && dist_sq < best.dist_sq ) ) );
    if( better ) {
        best = { part_idx, z_order, dist_sq, roof };
    }
}

void collect_preview_fallback_pick(
    const vehicle &veh, const int deck, const point_rel_ms &cursor_vp_mount,
    const point_rel_ms &cursor_mount, const bool fine, preview_selection_state &pick )
{
    namespace rp = ccb::domains::vehicles::render_plan;
    for( int part_idx = 0; part_idx < veh.part_count(); ++part_idx ) {
        const vehicle_part &vp = veh.part( part_idx );
        if( vp.removed || vp.is_fake || vp.hidden || vp.mount_level != deck ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        const rp::render_layer layer = rp::classify_part_layer( vpi );
        const int semantic_z = static_cast<int>( layer ) * 10 +
                               rp::compute_part_sub_priority( vpi, layer );
        const bool is_roof = rp::is_roof_layer( layer );
        const point_rel_ms q_sub = ( vp.mount + cursor_vp_mount ).rotate( 3 );
        if( q_sub == point_rel_ms::zero ) {
            const bool better_center = pick.fallback_center_part < 0 ||
                                       ( fine && !is_roof && pick.fallback_center_is_roof ) ||
                                       ( ( !fine || is_roof == pick.fallback_center_is_roof ) &&
                                         semantic_z >= pick.fallback_center_z );
            if( better_center ) {
                pick.fallback_center_z = semantic_z;
                pick.fallback_center_part = part_idx;
                pick.fallback_center_is_roof = is_roof;
            }
        } else if( fine && subtile_footprint_contains( veh, vp, cursor_mount ) ) {
            const int dist_sq = q_sub.x() * q_sub.x() + q_sub.y() * q_sub.y();
            update_footprint_pick( pick.fallback_fp, part_idx, semantic_z,
                                   is_roof, dist_sq, /*prefer_under_roof=*/ true );
        }
    }
}

int choose_preview_part( const preview_selection_state &pick, const bool coarse )
{
    if( pick.visible_center_part >= 0 ) {
        return pick.visible_center_part;
    }
    if( pick.fallback_center_part >= 0 ) {
        return pick.fallback_center_part;
    }
    if( !coarse && pick.visible_fp.part_idx >= 0 ) {
        return pick.visible_fp.part_idx;
    }
    if( !coarse && pick.fallback_fp.part_idx >= 0 ) {
        return pick.fallback_fp.part_idx;
    }
    return -1;
}

void draw_anchor_marker( const SDL_Renderer_Ptr &renderer, const GeometryRenderer_Ptr &geometry,
                         const point &pt, const int cell_w, const int cell_h,
                         const bool selected )
{
    const int dot_w = std::max( 3, cell_w / 3 );
    const int dot_h = std::max( 3, cell_h / 3 );
    const SDL_Rect dot_rect{ pt.x - dot_w / 2, pt.y - dot_h / 2, dot_w, dot_h };
    if( !selected ) {
        geometry->rect( renderer, dot_rect, SDL_Color{ 70, 255, 145, 185 } );
        return;
    }
    const SDL_Rect anchor_rect{ pt.x - cell_w / 2, pt.y - cell_h / 2, cell_w, cell_h };
    geometry->rect( renderer, anchor_rect, SDL_Color{ 70, 255, 145, 64 } );
    SetRenderDrawColor( renderer, 70, 255, 145, 255 );
    RenderDrawRect( renderer, &anchor_rect );
    geometry->rect( renderer, dot_rect, SDL_Color{ 110, 255, 175, 245 } );
    const int arm_x = std::max( 4, cell_w / 2 + 2 );
    const int arm_y = std::max( 4, cell_h / 2 + 2 );
    const SDL_Rect h_bar{ pt.x - arm_x, pt.y - 1, arm_x * 2 + 1, 2 };
    const SDL_Rect v_bar{ pt.x - 1, pt.y - arm_y, 2, arm_y * 2 + 1 };
    geometry->rect( renderer, h_bar, SDL_Color{ 70, 255, 145, 235 } );
    geometry->rect( renderer, v_bar, SDL_Color{ 70, 255, 145, 235 } );
}

void draw_subtile_preview_overlays(
    const SDL_Renderer_Ptr &renderer, const GeometryRenderer_Ptr &geometry,
    const vehicle &veh, const point_rel_ms &cursor_vp_mount, const int cpart,
    const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection,
    const int deck, const point &center_px, const int tile_width, const int tile_height,
    const int mounts_per_tile, bool coarse, bool show_anchors )
{
    if( selection ) {
        const point sel_cell( std::max( 1, tile_width / mounts_per_tile ),
                              std::max( 1, tile_height / mounts_per_tile ) );
        const point sel_origin = center_px + point( tile_width / 2, tile_height / 2 ) - sel_cell / 2;
        const SDL_Rect area = cata_tiles::vehicle_preview_selection_rect(
                                  selection->first, selection->second, cursor_vp_mount,
                                  sel_origin, sel_cell );
        SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
        GetRenderDrawBlendMode( renderer, saved_blend );
        SDL_Color saved_color{ 0, 0, 0, 255 };
        SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                                &saved_color.a );
        on_out_of_scope restore_overlay( [&renderer, saved_blend, saved_color]() {
            SetRenderDrawBlendMode( renderer, saved_blend );
            SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b,
                                saved_color.a );
        } );
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        geometry->rect( renderer, area, SDL_Color{ 64, 160, 255, 72 } );
        SetRenderDrawColor( renderer, 96, 192, 255, 255 );
        RenderDrawRect( renderer, &area );
    }

    const int cell_w = coarse ? tile_width : std::max( 4, tile_width / mounts_per_tile );
    const int cell_h = coarse ? tile_height : std::max( 4, tile_height / mounts_per_tile );
    const point ctr = center_px + point( tile_width / 2, tile_height / 2 );
    const SDL_Rect cell_rect{ ctr.x - cell_w / 2, ctr.y - cell_h / 2, cell_w, cell_h };
    SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, saved_blend );
    SDL_Color saved_color{ 0, 0, 0, 255 };
    SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                            &saved_color.a );
    on_out_of_scope restore_cursor( [&renderer, saved_blend, saved_color]() {
        SetRenderDrawBlendMode( renderer, saved_blend );
        SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b, saved_color.a );
    } );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    const double step_w = static_cast<double>( tile_width ) / mounts_per_tile;
    const double step_h = static_cast<double>( tile_height ) / mounts_per_tile;
    if( !coarse && show_anchors ) {
        for( int idx = 0; idx < veh.part_count(); ++idx ) {
            const vehicle_part &vp = veh.part( idx );
            if( vp.removed || vp.is_fake || vp.hidden || vp.mount_level != deck ||
                vp.info().location != vpart_location_structure ) {
                continue;
            }
            const point_rel_ms q_sub = ( vp.mount + cursor_vp_mount ).rotate( 3 );
            const point anchor_pt(
                ctr.x + static_cast<int>( std::lround( q_sub.x() * step_w ) ),
                ctr.y + static_cast<int>( std::lround( q_sub.y() * step_h ) ) );
            draw_anchor_marker( renderer, geometry, anchor_pt, cell_w, cell_h, false );
        }
    }
    if( !coarse && cpart >= 0 && cpart < veh.part_count() ) {
        const vehicle_part &vp = veh.part( cpart );
        const point esz = veh.effective_sub_size( vp );
        const point_rel_ms q_sub = ( vp.mount + cursor_vp_mount ).rotate( 3 );
        const point part_ctr(
            ctr.x + static_cast<int>( std::lround( q_sub.x() * step_w ) ),
            ctr.y + static_cast<int>( std::lround( q_sub.y() * step_h ) ) );
        const int fp_w = std::max( cell_w, static_cast<int>( std::lround( std::max( 1,
                                   esz.y ) * step_w ) ) );
        const int fp_h = std::max( cell_h, static_cast<int>( std::lround( std::max( 1,
                                   esz.x ) * step_h ) ) );
        const SDL_Rect fp_rect{ part_ctr.x - fp_w / 2, part_ctr.y - fp_h / 2, fp_w, fp_h };
        SetRenderDrawColor( renderer, 80, 210, 255, 210 );
        RenderDrawRect( renderer, &fp_rect );
        if( show_anchors ) {
            draw_anchor_marker( renderer, geometry, part_ctr, cell_w, cell_h, true );
        }
    }
    geometry->rect( renderer, cell_rect, SDL_Color{ 255, 225, 40, 72 } );
    SetRenderDrawColor( renderer, 255, 235, 60, 255 );
    RenderDrawRect( renderer, &cell_rect );
}

void sort_preview_items( std::vector<preview_subtile_item> &items )
{
    std::stable_sort( items.begin(), items.end(),
    []( const preview_subtile_item & a, const preview_subtile_item & b ) {
        if( a.z_order != b.z_order ) {
            return a.z_order < b.z_order;
        }
        if( std::abs( a.entry.sort_y - b.entry.sort_y ) > 1e-4f ) {
            return a.entry.sort_y < b.entry.sort_y;
        }
        const int abs_ay = std::abs( a.entry.local_mount_y );
        const int abs_by = std::abs( b.entry.local_mount_y );
        if( abs_ay != abs_by ) {
            return abs_ay < abs_by;
        }
        return a.entry.local_mount_x > b.entry.local_mount_x;
    } );
}

preview_subtile_item make_preview_item(
    const vehicle &veh,
    const ccb::domains::vehicles::render_plan::render_part_item &plan_item,
    const point_rel_ms &q_sub, const bool use_tint, const int mounts_per_tile )
{
    const vehicle_part &vp = veh.part( plan_item.part_index );
    const vpart_info &vpi = vp.info();
    const point cell( divide_round_down( q_sub.x(), mounts_per_tile ),
                      divide_round_down( q_sub.y(), mounts_per_tile ) );
    const point remainder = q_sub.raw() - cell * mounts_per_tile;
    const units::angle orientation = vp.direction;
    const bool rotated_90 = std::abs( units::sin( orientation ) ) > 0.5;
    const point size = rotated_90 ? vpi.sub_size : plan_item.eff_sub_size;

    vehicle_part_sprite entry;
    entry.id = plan_item.id;
    entry.subtile = plan_item.subtile_state;
    entry.rotation = angle_to_dir4( orientation );
    entry.render_layer_z = static_cast<int>( plan_item.layer ) * 10 + plan_item.sub_priority;
    entry.z_order = static_cast<int>( plan_item.layer );
    entry.exact_angle_deg = plan_item.local_rot_deg;
    const float mount_width = 1.0f / static_cast<float>( mounts_per_tile );
    entry.offset_x = remainder.x * mount_width;
    entry.offset_y = remainder.y * mount_width;
    entry.sort_y = static_cast<float>( q_sub.y() );
    entry.local_mount_x = plan_item.mount.x();
    entry.local_mount_y = plan_item.mount.y();
    entry.is_point_accessory = plan_item.is_point_accessory;
    entry.is_emissive = plan_item.is_emissive_active;
    entry.roof_neighbor_mask = plan_item.roof_neighbor_mask;
    float sx = std::max( 1, size.y ) * mount_width;
    float sy = std::max( 1, size.x ) * mount_width;
    if( entry.is_point_accessory ) {
        const float grid_f = static_cast<float>(
                                 veh.is_subtile() ? std::max( 1, veh.grid_scale ) : 8 );
        const float min_readable = 0.375f * ( grid_f / static_cast<float>( mounts_per_tile ) );
        const float min_dim = std::min( sx, sy );
        if( min_dim > 0.0f && min_dim < min_readable ) {
            const float factor = min_readable / min_dim;
            sx *= factor;
            sy *= factor;
        }
    }
    entry.scale_x = sx;
    entry.scale_y = sy;
    entry.is_roof = plan_item.is_roof;
    entry.has_cargo = plan_item.has_cargo;
    entry.variant = plan_item.variant;
    entry.carried_furn = plan_item.carried_furn;
    if( use_tint ) {
        entry.tint = plan_item.primary_tint;
    }
    return {
        plan_item.part_index,
        entry.render_layer_z,
        q_sub == point_rel_ms::zero,
        tripoint_bub_ms( tripoint( cell, 0 ) ),
        std::move( entry )
    };
}

void record_preview_visible_pick(
    const vehicle &veh, const preview_subtile_item &item, const point_rel_ms &cursor_mount,
    const bool fine, const bool roof, preview_selection_state &pick )
{
    if( item.at_cursor ) {
        if( pick.visible_center_part < 0 || !fine || !roof || pick.visible_center_is_roof ) {
            pick.visible_center_part = item.part_idx;
            pick.visible_center_is_roof = roof;
        }
    } else if( fine ) {
        const vehicle_part &vp = veh.part( item.part_idx );
        if( subtile_footprint_contains( veh, vp, cursor_mount ) ) {
            const point d = cursor_mount.raw() - vp.mount.raw();
            update_footprint_pick( pick.visible_fp, item.part_idx, item.z_order,
                                   roof, d.x * d.x + d.y * d.y, /*prefer_under_roof=*/ true );
        }
    }
}

} // namespace

std::optional<point_rel_ms> cata_tiles::vehicle_preview_click_delta(
    const catacurses::window &w_disp, const vehicle &veh, const point &coord_px, bool coarse )
{
    if( is_isometric() ) {
        return std::nullopt;
    }
    const window_dimensions dim = get_window_dimensions( w_disp );
    const point win_px_beg = dim.window_pos_pixel;
    const point win_px_size = dim.window_size_pixel / get_scaling_factor();
    const half_open_rectangle<point> bounds( win_px_beg, win_px_beg + win_px_size );
    if( !bounds.contains( coord_px ) ) {
        return std::nullopt;
    }
    const int saved_zoom = current_draw_scale_;
    on_out_of_scope restore_scale( [this, saved_zoom]() {
        set_draw_scale( saved_zoom );
    } );
    const bool fine = veh.is_subtile() && !coarse;
    set_draw_scale( fine ? 24 : 16 );
    const point step_px = fine
                          ? point( std::max( 1, tile_width / 4 ), std::max( 1, tile_height / 4 ) )
                          : point( std::max( 1, tile_width ), std::max( 1, tile_height ) );
    const point win_center = win_px_beg + win_px_size / 2;
    const point diff = coord_px - win_center;
    return point_rel_ms(
               divide_round_down( diff.x + step_px.x / 2, step_px.x ),
               divide_round_down( diff.y + step_px.y / 2, step_px.y ) ) *
           ( coarse && veh.is_subtile() ? veh.grid_scale : 1 );
}

bool cata_tiles::draw_subtile_vehicle_preview(
    const catacurses::window &w_disp, const vehicle &veh,
    const point_rel_ms &cursor_vp_mount, int &cpart,
    const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection, const int deck,
    const point &win_px_beg, const point &win_px_size, bool coarse, bool show_anchors )
{
    ( void )w_disp;
    // Magnify the fine preview so individual 0.125 m parts are clear.
    const int mounts_per_tile = coarse ? veh.grid_scale : 4;
    set_draw_scale( coarse ? 16 : 24 );
    const point center_px = win_px_beg + ( win_px_size - point( tile_width, tile_height ) ) / 2;
    op = center_px;

    const bool use_tint = get_option<bool>( "VEHICLE_PART_COLOR" );
    const point_rel_ms cursor_mount = -cursor_vp_mount;
    const bool fine = !coarse;
    std::vector<preview_subtile_item> non_roof_items;
    std::vector<preview_subtile_item> roof_items;
    preview_selection_state pick;
    collect_preview_fallback_pick( veh, deck, cursor_vp_mount, cursor_mount, fine, pick );

    namespace rp = ccb::domains::vehicles::render_plan;
    if( const auto plan = veh.get_render_plan() ) {
        for( const rp::render_part_item &plan_item : plan->items ) {
            if( plan_item.mount_level != deck ) {
                continue;
            }
            const point_rel_ms q_sub = ( plan_item.mount + cursor_vp_mount ).rotate( 3 );
            preview_subtile_item item = make_preview_item( veh, plan_item, q_sub, use_tint,
                                        mounts_per_tile );
            item.z_order = subtile_vpart_z_order( item.entry );
            ( item.entry.is_roof ? roof_items : non_roof_items ).push_back( std::move( item ) );
        }
    }

    sort_preview_items( non_roof_items );
    sort_preview_items( roof_items );

    std::map<tripoint_bub_ms, int> preview_heights;
    const auto draw_layers = [this, &veh, &cursor_mount, fine, &preview_heights, &pick](
    const std::vector<preview_subtile_item> &items, const bool roof ) {
        restore_on_out_of_scope restore_grading( pending_color_grading_ );
        if( roof && fine ) {
            color_grading_mask xray_mask;
            xray_mask.opacity = 0.28f;
            pending_color_grading_ = xray_mask;
        }
        for( size_t first = 0; first < items.size(); ) {
            size_t last = first + 1;
            while( last < items.size() && items[last].z_order == items[first].z_order ) {
                ++last;
            }
            for( const subtile_vpart_pass pass : {
                     subtile_vpart_pass::background, subtile_vpart_pass::foreground
                 } ) {
                for( size_t i = first; i < last; ++i ) {
                    const preview_subtile_item &item = items[i];
                    const auto hit = preview_heights.find( item.screen_tile );
                    int h3d = ( roof && hit != preview_heights.end() )
                              ? std::max( 0, hit->second ) : 0;
                    if( !draw_subtile_vpart_entry( item.entry, item.screen_tile, lit_level::LIT,
                                                   h3d, pass ) ) {
                        continue;
                    }
                    record_preview_visible_pick( veh, item, cursor_mount, fine, roof, pick );
                    if( !roof && pass == subtile_vpart_pass::foreground ) {
                        auto [iter, inserted] = preview_heights.emplace( item.screen_tile, h3d );
                        if( !inserted ) {
                            iter->second = std::max( iter->second, h3d );
                        }
                    }
                }
            }
            first = last;
        }
    };

    draw_layers( non_roof_items, false );
    draw_layers( roof_items, true );
    cpart = choose_preview_part( pick, coarse );

    flush_sprite_shader_for_untextured_draw();
    draw_subtile_preview_overlays( renderer, geometry, veh, cursor_vp_mount, cpart, selection,
                                   deck, center_px, tile_width, tile_height, mounts_per_tile, coarse,
                                   show_anchors );
    return true;
}

#endif // TILES
