#if defined(TILES)

#include "legacy_frontends/sdl/vehicle_compositor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "domains/map/lightmap.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/cata_tiles_tileset.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_entities.h"

namespace
{

namespace rp = ccb::domains::vehicles::render_plan;

constexpr double pi_val = 3.14159265358979323846;

double deg_to_rad( const double deg ) noexcept
{
    return deg * ( pi_val / 180.0 );
}

// Sutherland-Hodgman clip vertex in world tile continuous coordinates + offscreen UV.
struct clip_vert {
    float wx = 0.0f;
    float wy = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
};

struct clip_poly {
    std::array<clip_vert, 8> verts{};
    int count = 0;
};

template<typename DistFn>
clip_poly clip_poly_halfplane( const clip_poly &in, DistFn dist_fn )
{
    clip_poly out;
    if( in.count < 3 ) {
        return out;
    }
    clip_vert prev = in.verts[static_cast<std::size_t>( in.count - 1 )];
    float prev_d = dist_fn( prev );
    for( int i = 0; i < in.count; ++i ) {
        const clip_vert &cur = in.verts[static_cast<std::size_t>( i )];
        const float cur_d = dist_fn( cur );
        const bool prev_in = prev_d >= 0.0f;
        const bool cur_in = cur_d >= 0.0f;
        if( prev_in != cur_in ) {
            const float denom = prev_d - cur_d;
            const float t = std::abs( denom ) > 1e-7f
                            ? std::clamp( prev_d / denom, 0.0f, 1.0f ) : 0.0f;
            if( out.count < static_cast<int>( out.verts.size() ) ) {
                out.verts[static_cast<std::size_t>( out.count++ )] = clip_vert{
                    prev.wx + ( cur.wx - prev.wx ) * t,
                    prev.wy + ( cur.wy - prev.wy ) * t,
                    prev.u + ( cur.u - prev.u ) * t,
                    prev.v + ( cur.v - prev.v ) * t
                };
            }
        }
        if( cur_in && out.count < static_cast<int>( out.verts.size() ) ) {
            out.verts[static_cast<std::size_t>( out.count++ )] = cur;
        }
        prev = cur;
        prev_d = cur_d;
    }
    return out;
}

clip_poly clip_tile_to_uv_unit_square( const clip_poly &tile_quad )
{
    clip_poly p = clip_poly_halfplane( tile_quad, []( const clip_vert & v ) {
        return v.u;
    } );
    if( p.count < 3 ) {
        return p;
    }
    p = clip_poly_halfplane( p, []( const clip_vert & v ) {
        return 1.0f - v.u;
    } );
    if( p.count < 3 ) {
        return p;
    }
    p = clip_poly_halfplane( p, []( const clip_vert & v ) {
        return v.v;
    } );
    if( p.count < 3 ) {
        return p;
    }
    return clip_poly_halfplane( p, []( const clip_vert & v ) {
        return 1.0f - v.v;
    } );
}

SDL_FPoint world_to_screen_point(
    const float wx, const float wy, const int tx, const int ty,
    const vehicle_compositor_view_params &view, const point &veh_smooth_off )
{
    if( !view.isometric ) {
        const float sx = static_cast<float>( view.op.x + veh_smooth_off.x ) +
                         ( wx - static_cast<float>( view.o.x ) + 0.5f ) *
                         static_cast<float>( view.tile_width );
        const float sy = static_cast<float>( view.op.y + veh_smooth_off.y - view.z_shift_px ) +
                         ( wy - static_cast<float>( view.o.y ) + 0.5f ) *
                         static_cast<float>( view.tile_height );
        return SDL_FPoint{ sx, sy };
    }

    // Isometric affine ground projection matching cata_tiles::player_to_screen & smooth_lighting.cpp:
    // left corner of diamond is (ground_x, ground_y) at (mx=0, my=0).
    const int col = ty + tx + view.screentile_width / 2 - view.o.y - view.o.x;
    const int row = ty - tx + view.screentile_height / 2 - view.o.y + view.o.x;
    const float tile_scr_x = static_cast<float>( view.op.x +
                             divide_round_down( ( col - 1 ) * view.tile_width, 2 ) );
    const float tile_scr_y = static_cast<float>( view.op.y +
                             divide_round_down( ( row + 1 ) * view.tile_width, 4 ) -
                             view.tile_height );
    const float ground_x = tile_scr_x;
    const float ground_y = tile_scr_y + static_cast<float>( view.tile_height ) -
                           static_cast<float>( view.tile_width ) * 0.25f;
    const float mx = wx - ( static_cast<float>( tx ) - 0.5f );
    const float my = wy - ( static_cast<float>( ty ) - 0.5f );
    const float half_w = static_cast<float>( view.tile_width ) * 0.5f;
    const float qtr_w = static_cast<float>( view.tile_width ) * 0.25f;
    return SDL_FPoint{
        ground_x + ( mx + my ) * half_w + static_cast<float>( veh_smooth_off.x ),
        ground_y + ( my - mx ) * qtr_w + static_cast<float>( veh_smooth_off.y - view.z_shift_px )
    };
}

struct geometry_batch {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    bool empty() const noexcept {
        return indices.empty();
    }

    void append_poly( const clip_poly &poly, const int tx, const int ty,
                      const vehicle_compositor_view_params &view, const point &veh_smooth_off,
                      const bool write_lit_coords, const SDL_FColor &flat_color ) {
        if( poly.count < 3 ) {
            return;
        }
        const int base_idx = static_cast<int>( vertices.size() );
        const float cell_col = static_cast<float>( tx );
        const float cell_row = static_cast<float>(
                                   ( view.cur_zlevel + OVERMAP_DEPTH ) * MAPSIZE_Y + ty );
        for( int i = 0; i < poly.count; ++i ) {
            const clip_vert &cv = poly.verts[static_cast<std::size_t>( i )];
            const SDL_FPoint scr =
                world_to_screen_point( cv.wx, cv.wy, tx, ty, view, veh_smooth_off );
            SDL_FColor col = flat_color;
            if( write_lit_coords ) {
                const float mx = std::clamp( cv.wx - ( static_cast<float>( tx ) - 0.5f ),
                                             0.0f, 1.0f );
                const float my = std::clamp( cv.wy - ( static_cast<float>( ty ) - 0.5f ),
                                             0.0f, 1.0f );
                col = SDL_FColor{
                    static_cast<float>( tx ) + mx,
                    cell_row + my,
                    cell_col,
                    cell_row
                };
            }
            vertices.push_back( SDL_Vertex{ scr, col, SDL_FPoint{ cv.u, cv.v } } );
        }
        for( int i = 1; i + 1 < poly.count; ++i ) {
            indices.push_back( base_idx );
            indices.push_back( base_idx + i );
            indices.push_back( base_idx + i + 1 );
        }
    }
};

void submit_batch_with_variant(
    const SDL_Renderer_Ptr &renderer, SDL_Texture *const tex, const geometry_batch &batch,
    const cata_shader::variant_kind variant, const bool suspend_lit,
    const bool allow_shader_variant )
{
    if( batch.empty() || tex == nullptr ) {
        return;
    }
    cata_shader::variant_pass *const vp = get_shared_variant_pass();
    const bool did_suspend = suspend_lit && vp != nullptr && vp->lit_active();
    if( did_suspend ) {
        vp->set_lit_suspended( true );
    }
    on_out_of_scope restore_lit( [vp, did_suspend]() {
        if( did_suspend ) {
            vp->set_lit_suspended( false );
        }
    } );

    if( allow_shader_variant && vp != nullptr ) {
        const cata_shader::variant_pass::begin_result res = vp->try_begin( variant, false );
        if( res == cata_shader::variant_pass::begin_result::abort_frame ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "vehicle_compositor: variant_pass bind failed; renderer in undefined state" );
        }
    }

    RenderGeometry( renderer, tex, batch.vertices.data(),
                    static_cast<int>( batch.vertices.size() ),
                    batch.indices.data(), static_cast<int>( batch.indices.size() ) );
}

vehicle_compositor_cell_vis lookup_cell_visibility(
    const render_world_snapshot &snap, const vehicle_compositor_view_params &view,
    const int tx, const int ty )
{
    if( view.cell_vis_map != nullptr ) {
        const auto it = view.cell_vis_map->find( point_bub_ms( tx, ty ) );
        return it != view.cell_vis_map->end() ? it->second : vehicle_compositor_cell_vis{};
    }
    const point colrow = view.isometric
                         ? point( ty + tx + view.screentile_width / 2 - view.o.y - view.o.x,
                                  ty - tx + view.screentile_height / 2 - view.o.y + view.o.x )
                         : point( tx - view.o.x, ty - view.o.y );
    const draw_points_cache_t::row_vec *row =
        snap.draw_points_cache.tiles[view.cur_zlevel].find( colrow.y );
    if( row == nullptr ) {
        return {};
    }
    for( const std::size_t idx : row->sprite_indices() ) {
        const tile_render_info &tri = ( *row )[idx];
        if( tri.view.pos.x() == tx && tri.view.pos.y() == ty ) {
            const tile_render_info::sprite &sp = std::get<tile_render_info::sprite>( tri.var );
            vehicle_compositor_cell_vis vis;
            vis.ll = sp.ll;
            vis.memorized = ( sp.ll == lit_level::MEMORIZED );
            vis.visible = !sp.invisible[0] && sp.ll != lit_level::BLANK &&
                          sp.ll != lit_level::MEMORIZED;
            return vis;
        }
    }
    return {};
}

SDL_Texture *select_bucket_texture(
    const vehicle_composite_slot &slot, const ccb::session::RenderVehicleEntry &veh_entry,
    const rp::composite_bucket bucket, const bool emissive_pass )
{
    if( emissive_pass ) {
        return slot.tex_emissive.get();
    }
    switch( bucket ) {
        case rp::composite_bucket::floor_pass:
            return slot.tex_floor.get();
        case rp::composite_bucket::hull_interior:
            return slot.tex_hull_interior.get();
        case rp::composite_bucket::canopy:
            return ( veh_entry.player_inside && slot.tex_canopy_cutaway )
                   ? slot.tex_canopy_cutaway.get() : slot.tex_canopy.get();
        case rp::composite_bucket::dynamic_overlay:
            return nullptr;
    }
    return nullptr;
}

struct canvas_world_projection {
    double veh_bub_x = 0.0;
    double veh_bub_y = 0.0;
    double cos_t = 1.0;
    double sin_t = 0.0;
    double mx0 = 0.0;
    double my0 = 0.0;
    double inv_span_mx = 1.0;
    double inv_span_my = 1.0;
    double grid_d = 8.0;
    int tx_min = 0;
    int tx_max = 0;
    int ty_min = 0;
    int ty_max = 0;

    clip_vert make_clip_vert( const float wx, const float wy ) const {
        const double dx = static_cast<double>( wx ) - veh_bub_x;
        const double dy = static_cast<double>( wy ) - veh_bub_y;
        const double lmx = ( dx * cos_t + dy * sin_t ) * grid_d;
        const double lmy = ( -dx * sin_t + dy * cos_t ) * grid_d;
        return clip_vert{
            wx, wy,
            static_cast<float>( ( lmx - mx0 ) * inv_span_mx ),
            static_cast<float>( ( lmy - my0 ) * inv_span_my )
        };
    }
};

bool compute_canvas_world_projection(
    const render_world_snapshot &snap, const ccb::session::RenderVehicleEntry &veh_entry,
    const vehicle_composite_slot &slot, const vehicle_compositor_view_params &view,
    canvas_world_projection &out )
{
    const double smooth_face_deg = smooth_vehicle_angle_deg_exact(
                                       veh_entry.stable_id, veh_entry.prev_face_deg,
                                       veh_entry.face_deg, veh_entry.is_player_vehicle );
    const double theta = deg_to_rad( smooth_face_deg );
    out.cos_t = std::cos( theta );
    out.sin_t = std::sin( theta );
    out.grid_d = static_cast<double>( std::max( 1, slot.grid_scale ) );
    const double inv_grid = 1.0 / out.grid_d;
    out.veh_bub_x = veh_entry.exact_x - static_cast<double>( snap.header.abs_ms_origin.x() );
    out.veh_bub_y = veh_entry.exact_y - static_cast<double>( snap.header.abs_ms_origin.y() );

    const double span_mx = static_cast<double>( slot.canvas_w ) / slot.px_per_subtile;
    const double span_my = static_cast<double>( slot.canvas_h ) / slot.px_per_subtile;
    out.mx0 = static_cast<double>( slot.origin_mount_x );
    out.my0 = static_cast<double>( slot.origin_mount_y );
    out.inv_span_mx = 1.0 / span_mx;
    out.inv_span_my = 1.0 / span_my;

    const double mx1 = out.mx0 + span_mx;
    const double my1 = out.my0 + span_my;
    const std::array<std::pair<double, double>, 4> local_corners = {{
            { out.mx0, out.my0 }, { mx1, out.my0 }, { mx1, my1 }, { out.mx0, my1 }
        }
    };
    double min_wx = std::numeric_limits<double>::max();
    double max_wx = std::numeric_limits<double>::lowest();
    double min_wy = std::numeric_limits<double>::max();
    double max_wy = std::numeric_limits<double>::lowest();
    for( const auto &[lmx, lmy] : local_corners ) {
        const double wx = out.veh_bub_x + ( lmx * out.cos_t - lmy * out.sin_t ) * inv_grid;
        const double wy = out.veh_bub_y + ( lmx * out.sin_t + lmy * out.cos_t ) * inv_grid;
        min_wx = std::min( min_wx, wx );
        max_wx = std::max( max_wx, wx );
        min_wy = std::min( min_wy, wy );
        max_wy = std::max( max_wy, wy );
    }

    out.tx_min = std::max( 0, static_cast<int>( std::floor( min_wx + 0.5 ) ) );
    out.ty_min = std::max( 0, static_cast<int>( std::floor( min_wy + 0.5 ) ) );
    out.tx_max = std::min( snap.header.map_tile_width,
                           static_cast<int>( std::ceil( max_wx + 0.5 ) ) );
    out.ty_max = std::min( snap.header.map_tile_height,
                           static_cast<int>( std::ceil( max_wy + 0.5 ) ) );
    if( view.view_world_bounds.has_value() ) {
        out.tx_min = std::max( out.tx_min, view.view_world_bounds->p_min.x );
        out.ty_min = std::max( out.ty_min, view.view_world_bounds->p_min.y );
        out.tx_max = std::min( out.tx_max, view.view_world_bounds->p_max.x );
        out.ty_max = std::min( out.ty_max, view.view_world_bounds->p_max.y );
    }
    return out.tx_min < out.tx_max && out.ty_min < out.ty_max;
}

struct vehicle_bucket_batches {
    geometry_batch lit;
    geometry_batch lit_nv;
    geometry_batch normal;
    geometry_batch shadow;
    geometry_batch night;
    geometry_batch overexposed;
    geometry_batch emissive;

    void append_classic_variant(
        const clip_poly &clipped, const int tx, const int ty,
        const vehicle_compositor_view_params &view, const point &veh_smooth_off,
        const lit_level ll, const bool shader_avail ) {
        const SDL_FColor white{ 1.0f, 1.0f, 1.0f, 1.0f };
        const cata_shader::variant_kind vk =
            compute_variant_kind( ll, view.nv_goggles_activated );
        geometry_batch *dst = &normal;
        SDL_FColor fallback_col = white;
        if( vk == cata_shader::variant_kind::SHADOW ) {
            dst = &shadow;
            fallback_col = SDL_FColor{ 0.625f, 0.625f, 0.625f, 1.0f };
        } else if( vk == cata_shader::variant_kind::NIGHT ) {
            dst = &night;
            fallback_col = SDL_FColor{ 0.45f, 0.85f, 0.45f, 1.0f };
        } else if( vk == cata_shader::variant_kind::OVEREXPOSED ) {
            dst = &overexposed;
            fallback_col = SDL_FColor{ 0.85f, 1.0f, 0.85f, 1.0f };
        }
        dst->append_poly( clipped, tx, ty, view, veh_smooth_off, false,
                          shader_avail ? white : fallback_col );
    }

    void append_tile(
        const render_world_snapshot &snap, const canvas_world_projection &proj,
        const vehicle_compositor_view_params &view, const point &veh_smooth_off,
        const int tx, const int ty, const bool emissive_pass, const bool shader_avail,
        const bool lit_active ) {
        if( tx < proj.tx_min || tx >= proj.tx_max || ty < proj.ty_min || ty >= proj.ty_max ) {
            return;
        }
        // Only draw currently visible cells; MEMORIZED cells are rendered by Stage 1
        // from frozen memorized_tile snapshots to avoid double-drawing and FoW leaks.
        const vehicle_compositor_cell_vis vis = lookup_cell_visibility( snap, view, tx, ty );
        if( !vis.visible ) {
            return;
        }

        const float x0 = static_cast<float>( tx ) - 0.5f;
        const float x1 = static_cast<float>( tx ) + 0.5f;
        const float y0 = static_cast<float>( ty ) - 0.5f;
        const float y1 = static_cast<float>( ty ) + 0.5f;
        clip_poly tile_quad;
        tile_quad.count = 4;
        tile_quad.verts[0] = proj.make_clip_vert( x0, y0 );
        tile_quad.verts[1] = proj.make_clip_vert( x1, y0 );
        tile_quad.verts[2] = proj.make_clip_vert( x1, y1 );
        tile_quad.verts[3] = proj.make_clip_vert( x0, y1 );

        const clip_poly clipped = clip_tile_to_uv_unit_square( tile_quad );
        if( clipped.count < 3 ) {
            return;
        }

        const SDL_FColor white{ 1.0f, 1.0f, 1.0f, 1.0f };
        if( emissive_pass ) {
            emissive.append_poly( clipped, tx, ty, view, veh_smooth_off, false, white );
            return;
        }

        const bool cell_in_lit =
            lit_active && view.lit_extent.covers( tripoint_bub_ms( tx, ty, view.cur_zlevel ) );
        if( cell_in_lit ) {
            geometry_batch &dst = view.nv_goggles_activated ? lit_nv : lit;
            dst.append_poly( clipped, tx, ty, view, veh_smooth_off, true, white );
            return;
        }
        append_classic_variant( clipped, tx, ty, view, veh_smooth_off, vis.ll, shader_avail );
    }

    void submit_all( const SDL_Renderer_Ptr &renderer, SDL_Texture *const tex,
                     const bool emissive_pass, const bool shader_avail ) const {
        if( emissive_pass ) {
            submit_batch_with_variant( renderer, tex, emissive,
                                       cata_shader::variant_kind::NORMAL, true, shader_avail );
            return;
        }
        submit_batch_with_variant( renderer, tex, lit,
                                   cata_shader::variant_kind::NORMAL, false, true );
        submit_batch_with_variant( renderer, tex, lit_nv,
                                   cata_shader::variant_kind::OVEREXPOSED, false, true );
        submit_batch_with_variant( renderer, tex, normal,
                                   cata_shader::variant_kind::NORMAL, true, shader_avail );
        submit_batch_with_variant( renderer, tex, shadow,
                                   cata_shader::variant_kind::SHADOW, true, shader_avail );
        submit_batch_with_variant( renderer, tex, night,
                                   cata_shader::variant_kind::NIGHT, true, shader_avail );
        submit_batch_with_variant( renderer, tex, overexposed,
                                   cata_shader::variant_kind::OVEREXPOSED, true, shader_avail );
    }
};

void quarantine_slot_textures( vehicle_composite_slot &slot, gpu_handle_graveyard &graveyard )
{
    if( slot.tex_floor ) {
        graveyard.add( slot.tex_floor.release() );
    }
    if( slot.tex_hull_interior ) {
        graveyard.add( slot.tex_hull_interior.release() );
    }
    if( slot.tex_canopy ) {
        graveyard.add( slot.tex_canopy.release() );
    }
    if( slot.tex_canopy_cutaway ) {
        graveyard.add( slot.tex_canopy_cutaway.release() );
    }
    if( slot.tex_emissive ) {
        graveyard.add( slot.tex_emissive.release() );
    }
}

} // namespace

vehicle_compositor::~vehicle_compositor()
{
    if( renderer_boundary_recovery_pending() ) {
        abandon_all();
    } else {
        const renderer_texture_generations gens = renderer_coordinator.texture_generations();
        if( bound_gens_valid_ && gens.instance != bound_renderer_instance_gen_ ) {
            abandon_all();
        } else {
            release_all( nullptr );
        }
    }
}

void vehicle_compositor::release_all( gpu_handle_graveyard *const quarantine )
{
    if( quarantine != nullptr ) {
        for( auto &[k, slot] : slots_ ) {
            ( void )k;
            quarantine_slot_textures( slot, *quarantine );
        }
    }
    slots_.clear();
    active_keys_.clear();
    quarantine_.drain_live_renderer();
}

void vehicle_compositor::abandon_all()
{
    for( auto &[k, slot] : slots_ ) {
        ( void )k;
        quarantine_slot_textures( slot, quarantine_ );
    }
    slots_.clear();
    active_keys_.clear();
    quarantine_.abandon();
}

void vehicle_compositor::sync_device_generations( const tileset &ts )
{
    const renderer_texture_generations gens = renderer_coordinator.texture_generations();
    const std::uint64_t resource_gen = renderer_coordinator.resource_generation();
    if( bound_gens_valid_ ) {
        if( gens.instance != bound_renderer_instance_gen_ ) {
            abandon_all();
        } else if( gens.textures != bound_gpu_textures_gen_ ||
                   resource_gen != bound_resource_gen_ ||
                   bound_tileset_ptr_ != &ts ) {
            release_all( nullptr );
        }
    }
    bound_gens_valid_ = true;
    bound_renderer_instance_gen_ = gens.instance;
    bound_gpu_textures_gen_ = gens.textures;
    bound_resource_gen_ = resource_gen;
    bound_tileset_ptr_ = &ts;
}

void vehicle_compositor::quarantine_slot( vehicle_composite_slot &slot )
{
    quarantine_slot_textures( slot, quarantine_ );
}

void vehicle_compositor::erase_stale_deck_slots(
    const std::uint64_t stable_id, const int deck, const std::uint64_t active_revision )
{
    for( auto it = slots_.begin(); it != slots_.end(); ) {
        if( it->first.stable_id == stable_id && it->first.deck == deck &&
            it->first.render_revision != active_revision ) {
            it = slots_.erase( it );
        } else {
            ++it;
        }
    }
}

void vehicle_compositor::evict_lru_if_needed()
{
    while( slots_.size() >= max_cache_entries ) {
        auto oldest = slots_.begin();
        for( auto it = slots_.begin(); it != slots_.end(); ++it ) {
            if( it->second.last_used_frame < oldest->second.last_used_frame ) {
                oldest = it;
            }
        }
        if( oldest == slots_.end() ) {
            break;
        }
        const veh_deck_id vd{ oldest->first.stable_id, oldest->first.deck };
        const auto act_it = active_keys_.find( vd );
        if( act_it != active_keys_.end() && act_it->second == oldest->first ) {
            active_keys_.erase( act_it );
        }
        slots_.erase( oldest );
    }
}

const vehicle_composite_slot *vehicle_compositor::find_active_slot(
    const std::uint64_t stable_id, const int deck ) const
{
    const auto act_it = active_keys_.find( veh_deck_id{ stable_id, deck } );
    if( act_it == active_keys_.end() ) {
        return nullptr;
    }
    const auto slot_it = slots_.find( act_it->second );
    return slot_it != slots_.end() ? &slot_it->second : nullptr;
}

bool vehicle_compositor::has_cached_vehicle( const std::uint64_t stable_id, const int deck ) const
{
    return find_active_slot( stable_id, deck ) != nullptr;
}

bool vehicle_compositor::is_dynamic_part( const std::uint64_t stable_id, const int deck,
        const int part_index ) const
{
    const vehicle_composite_slot *slot = find_active_slot( stable_id, deck );
    if( slot == nullptr ) {
        return true;
    }
    return slot->dynamic_part_set.find( part_index ) != slot->dynamic_part_set.end();
}

bool vehicle_compositor::has_any_cached_for_z( const render_world_snapshot &snap,
        const int zlevel ) const
{
    if( active_keys_.empty() ) {
        return false;
    }
    for( const auto &[vid, entry] : snap.vehicles ) {
        if( !entry.is_subtile || !entry.render_plan ) {
            continue;
        }
        const int deck = zlevel - entry.abs_pos.z();
        if( deck >= entry.render_plan->min_deck && deck <= entry.render_plan->max_deck &&
            has_cached_vehicle( vid, deck ) ) {
            return true;
        }
    }
    return false;
}

bool vehicle_compositor::prepare_frame_vehicles(
    const SDL_Renderer_Ptr &renderer,
    const tileset &ts,
    const render_world_snapshot &snap,
    const int zoom_tile_px,
    const bool force_v1_dir4 )
{
    if( !renderer || renderer_boundary_recovery_pending() ||
        display_buffer_scope_recovery_pending() ) {
        return false;
    }
    // Never bake while smooth lighting shader state is active (strict Pre-Pass invariant).
    if( cata_shader::variant_pass *const vp = get_shared_variant_pass() ) {
        if( vp->lit_active() ) {
            return false;
        }
    }

    sync_device_generations( ts );
    ++frame_counter_;
    active_keys_.clear();

    const int base_px = std::max( zoom_tile_px, ts.get_tile_width() );
    const int bake_px_per_tile = std::clamp( base_px, 32, 128 );

    for( const auto &[vid, veh_entry] : snap.vehicles ) {
        if( !veh_entry.is_subtile || !veh_entry.render_plan ) {
            continue;
        }
        const rp::vehicle_render_plan &plan = *veh_entry.render_plan;
        if( plan.items.empty() ) {
            continue;
        }
        for( int deck = plan.min_deck; deck <= plan.max_deck; ++deck ) {
            const int deck_z = veh_entry.abs_pos.z() + deck;
            if( deck_z < snap.header.draw_min_z || deck_z > snap.header.center.z() ||
                !snap.draw_points_cache.is_z_populated( deck_z ) ) {
                continue;
            }
            if( !bake_vehicle_deck( renderer, ts, veh_entry, plan, deck, bake_px_per_tile,
                                    force_v1_dir4 ) ) {
                if( renderer_boundary_recovery_pending() ) {
                    return false;
                }
                active_keys_.erase( veh_deck_id{ vid, deck } );
            }
        }
    }
    return true;
}

bool vehicle_compositor::draw_vehicle_bucket(
    const SDL_Renderer_Ptr &renderer,
    const render_world_snapshot &snap,
    const ccb::session::RenderVehicleEntry &veh_entry,
    const int deck,
    const rp::composite_bucket bucket,
    const bool emissive_pass,
    const vehicle_compositor_view_params &view ) const
{
    if( !renderer || view.tile_width <= 0 || view.tile_height <= 0 ||
        renderer_boundary_recovery_pending() ) {
        return false;
    }
    const vehicle_composite_slot *const slot = find_active_slot( veh_entry.stable_id, deck );
    if( slot == nullptr || slot->canvas_w <= 0 || slot->canvas_h <= 0 ) {
        return false;
    }
    if( !emissive_pass && bucket == rp::composite_bucket::dynamic_overlay ) {
        return false;
    }

    SDL_Texture *const tex = select_bucket_texture( *slot, veh_entry, bucket, emissive_pass );
    if( tex == nullptr ) {
        return true; // Cached slot exists, this bucket simply has no geometry.
    }

    canvas_world_projection proj;
    if( !compute_canvas_world_projection( snap, veh_entry, *slot, view, proj ) ) {
        return true;
    }

    const point veh_smooth_off = smooth_entities_enabled()
                                 ? smooth_vehicle_offset_px_exact(
                                     veh_entry.stable_id, veh_entry.prev_exact_x,
                                     veh_entry.prev_exact_y, veh_entry.exact_x,
                                     veh_entry.exact_y, veh_entry.abs_pos.z(),
                                     veh_entry.is_player_vehicle )
                                 : point::zero;

    const cata_shader::variant_pass *const vp = get_shared_variant_pass();
    const bool shader_avail = vp != nullptr && vp->available();
    const bool lit_active = view.smooth_lighting_active && vp != nullptr && vp->lit_active();

    vehicle_bucket_batches batches;
    if( view.row_tile_filter != nullptr ) {
        for( const tripoint_bub_ms &tp : *view.row_tile_filter ) {
            if( tp.z() == view.cur_zlevel ) {
                batches.append_tile( snap, proj, view, veh_smooth_off, tp.x(), tp.y(),
                                     emissive_pass, shader_avail, lit_active );
            }
        }
    } else {
        for( int ty = proj.ty_min; ty < proj.ty_max; ++ty ) {
            for( int tx = proj.tx_min; tx < proj.tx_max; ++tx ) {
                batches.append_tile( snap, proj, view, veh_smooth_off, tx, ty,
                                     emissive_pass, shader_avail, lit_active );
            }
        }
    }

    batches.submit_all( renderer, tex, emissive_pass, shader_avail );
    return true;
}

#endif // TILES
