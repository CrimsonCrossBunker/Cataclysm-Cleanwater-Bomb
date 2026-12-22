#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "avatar.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/profiling.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/sprite_command_frame.h"
#include "legacy_frontends/sdl/tile_lookup.h"
#include "legacy_frontends/sdl/tile_preparation.h"

namespace
{

template<typename MapT>
bool has_tile_override( const MapT &m, const tripoint_bub_ms &pos )
{
    return !m.empty() && m.find( pos ) != m.end();
}

tile_preparation::input capture_tile_prep_input(
    const tile_render_info &p, const render_light_z_slice &slice, const bool colored,
    const std::map<tripoint_bub_ms, bool> &graffiti_ov,
    const std::map<tripoint_bub_ms, trap_id> &trap_ov,
    const std::map<tripoint_bub_ms, field_type_id> &field_ov,
    const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>> &item_ov,
    const std::map<tripoint_bub_ms, std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>>
    &vpart_ov,
    const std::map<tripoint_bub_ms, std::tuple<mtype_id, int, bool, Creature::Attitude>> &monster_ov,
    const std::unordered_set<tripoint_bub_ms> &creature_positions,
    const std::unordered_set<point_bub_ms> &creature_columns,
    const bool do_draw_shadow )
{
    tile_preparation::input values;
    const tile_render_info::sprite *var = std::get_if<tile_render_info::sprite>( &p.var );
    if( !var ) {
        return values;
    }
    values.sprite = true;
    values.invisible = var->invisible[0];
    values.graffiti = !var->graffiti_content.empty();
    values.graffiti_override = has_tile_override( graffiti_ov, p.view.pos );
    values.trap = static_cast<bool>( var->trap_content );
    values.trap_override_active = !trap_ov.empty();
    values.construction = var->part_con_content;
    values.field = static_cast<bool>( var->field_content );
    values.visible_items = var->sees_items && var->item_count > 0;
    values.field_override = has_tile_override( field_ov, p.view.pos );
    values.item_override = has_tile_override( item_ov, p.view.pos );
    values.vehicle = !var->vpart_content.is_null();
    values.vehicle_override = has_tile_override( vpart_ov, p.view.pos );
    values.creature = creature_positions.find( p.view.pos ) != creature_positions.end();
    values.shadow = do_draw_shadow &&
                    creature_columns.find( p.view.pos.xy() ) != creature_columns.end();
    values.creature_override = has_tile_override( monster_ov, p.view.pos );
    if( colored && slice.colored_cells && var->ll != lit_level::DARK &&
        var->ll != lit_level::BLANK && var->ll != lit_level::MEMORIZED ) {
        const auto it = slice.colored_cells->find( p.view.pos.xy() );
        if( it != slice.colored_cells->end() ) {
            values.tint_eligible = true;
            values.light = it->second.rgb;
            values.scalar_light = it->second.scalar_light;
        }
    }
    return values;
}

template<typename RowSprites, typename DrawFn>
void draw_visibility_grouped_entries( RowSprites &row_sprites, const unsigned required_layer,
                                      DrawFn &&draw_fn )
{
    bool has_invisible = false;
    for( auto &entry : row_sprites ) {
        if( required_layer && !( entry.sparse_layers & required_layer ) ) {
            continue;
        }
        const auto &var = std::get<tile_render_info::sprite>( entry.tile->var );
        if( var.invisible[0] ) {
            has_invisible = true;
            continue;
        }
        draw_fn( entry, var );
    }
    if( !has_invisible ) {
        return;
    }
    for( auto &entry : row_sprites ) {
        if( required_layer && !( entry.sparse_layers & required_layer ) ) {
            continue;
        }
        const auto &var = std::get<tile_render_info::sprite>( entry.tile->var );
        if( !var.invisible[0] ) {
            continue;
        }
        draw_fn( entry, var );
    }
}

} // namespace

unsigned cata_tiles::sparse_layer_for( decltype( &cata_tiles::draw_furniture ) f )
{
    using tile_preparation::layer_none;
    using tile_preparation::layer_graffiti;
    using tile_preparation::layer_trap;
    using tile_preparation::layer_part_con;
    using tile_preparation::layer_field_item;
    using tile_preparation::layer_vpart;
    using tile_preparation::layer_critter;
    using tile_preparation::layer_revival;
    if( f == &cata_tiles::draw_graffiti ) {
        return layer_graffiti;
    }
    if( f == &cata_tiles::draw_trap ) {
        return layer_trap;
    }
    if( f == &cata_tiles::draw_part_con ) {
        return layer_part_con;
    }
    if( f == &cata_tiles::draw_field_or_item ) {
        return layer_field_item;
    }
    if( f == &cata_tiles::draw_vpart_no_roof || f == &cata_tiles::draw_vpart_roof ) {
        return layer_vpart;
    }
    if( f == &cata_tiles::draw_critter_at ) {
        return layer_critter;
    }
    if( f == &cata_tiles::draw_zombie_revival_indicators ) {
        return layer_revival;
    }
    return layer_none;
}

std::vector<decltype( &cata_tiles::draw_furniture )> cata_tiles::build_drawing_layers(
    const std::shared_ptr<const tileset> &tileset_ptr, const bool zones_manager_open )
{
    std::vector<decltype( &cata_tiles::draw_furniture )> layers = {
        &cata_tiles::draw_terrain,
        &cata_tiles::draw_furniture,
        &cata_tiles::draw_graffiti,
        &cata_tiles::draw_trap,
        &cata_tiles::draw_part_con,
        &cata_tiles::draw_field_or_item,
        &cata_tiles::draw_vpart_no_roof,
        &cata_tiles::draw_vpart_roof,
        &cata_tiles::draw_critter_at,
    };
    if( zones_manager_open ) {
        layers.push_back( &cata_tiles::draw_zone_mark );
    }
    if( tileset_ptr->find_tile_type( ZOMBIE_REVIVAL_INDICATOR ) ) {
        layers.push_back( &cata_tiles::draw_zombie_revival_indicators );
    }
    return layers;
}

namespace
{

template<typename BatchVec>
void render_tint_batch_silhouettes( const SDL_Renderer_Ptr &renderer,
                                    const std::shared_ptr<const tileset> &tileset_ptr,
                                    const BatchVec &batch_tiles, const SDL_Rect &batch_union,
                                    std::optional<int> &invalid_silhouette_sprite )
{
    for( const auto *bp : batch_tiles ) {
        for( const tint_sprite_record &rec : bp->sprites ) {
            const texture *sil = tileset_ptr->get_silhouette_tile( rec.sprite_index );
            if( !sil ) {
                if( !invalid_silhouette_sprite && classify_silhouette_miss(
                        tileset_ptr->get_bake_plan_at_upload(),
                        tileset_ptr->get_default_item_highlight_index(),
                        rec.sprite_index ) == silhouette_miss::invalid ) {
                    invalid_silhouette_sprite = rec.sprite_index;
                }
                continue;
            }
            SDL_Rect mask_dest = {
                rec.destination.x - batch_union.x,
                rec.destination.y - batch_union.y,
                rec.destination.w,
                rec.destination.h
            };
            const std::shared_ptr<SDL_Texture> &atlas = sil->get_texture_ptr();
            Uint8 saved_alpha = 255;
            SDL_BlendMode saved_blend = SDL_BLENDMODE_BLEND;
            SDL_GetTextureAlphaMod( atlas.get(), &saved_alpha );
            SDL_GetTextureBlendMode( atlas.get(), &saved_blend );
            SetTextureBlendMode( atlas, SDL_BLENDMODE_BLEND );
            SetTextureAlphaMod( atlas, static_cast<Uint8>( std::lround( saved_alpha * rec.opacity ) ) );
            sil->render_copy_ex( renderer, &mask_dest, rec.angle, nullptr,
                                 static_cast<CataFlipMode>( rec.flip ) );
            SetTextureAlphaMod( atlas, saved_alpha );
            SetTextureBlendMode( atlas, saved_blend );
        }
    }
}

template<typename BatchVec>
void build_ortho_tint_mask_phase( const SDL_Renderer_Ptr &renderer,
                                  const SDL_Texture_Ptr &tint_mask_tex,
                                  const std::shared_ptr<const tileset> &tileset_ptr,
                                  BatchVec &batch_tiles, const SDL_Rect &batch_union,
                                  int64_t &batch_sum_area,
                                  std::optional<int> &invalid_silhouette_sprite )
{
    scoped_render_target mask_scope( renderer, tint_mask_tex.get(), get_shared_variant_pass() );
    if( !mask_scope.is_valid() ) {
        batch_tiles.clear();
        batch_sum_area = 0;
        if( !mask_scope.boundary_intact() ) {
            display_buffer_scope_signal_recovery_required();
        }
        throw std::runtime_error( mask_scope.boundary_intact()
                                  ? "cata_tiles::flush_tint_batch: variant_pass refused boundary"
                                  : "cata_tiles::flush_tint_batch: scoped_render_target boundary lost" );
    }
    RenderSetClipRect( renderer, nullptr );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    SetRenderDrawColor( renderer, 255, 255, 255, 0 );
    const SDL_Rect clear_rect = { 0, 0, batch_union.w, batch_union.h };
    RenderFillRect( renderer, &clear_rect );

    render_tint_batch_silhouettes( renderer, tileset_ptr, batch_tiles, batch_union,
                                   invalid_silhouette_sprite );
    if( !mask_scope.restore() ) {
        batch_tiles.clear();
        batch_sum_area = 0;
        if( !mask_scope.boundary_intact() ) {
            display_buffer_scope_signal_recovery_required();
        }
        throw std::runtime_error( mask_scope.boundary_intact()
                                  ? "cata_tiles::flush_tint_batch: variant_pass refused boundary on restore"
                                  : "cata_tiles::flush_tint_batch: failed to restore display_buffer render target" );
    }
}

} // namespace

tile_preparation::frame::lease cata_tiles::acquire_and_run_tile_preparation(
    const render_world_snapshot &snap, const tripoint_bub_ms &center, const int cur_zlevel,
    const half_open_rectangle<point> &top_any_tile_range,
    const std::vector<half_open_rectangle<point>> &z_any_tile_range,
    const bool tint_overlay )
{
    if( !preparation_ ) {
        preparation_ = std::make_unique<tile_preparation::frame>(
                           static_cast<unsigned>( get_option<int>( "RENDER_PREPARATION_WORKERS" ) ) );
    }
    std::size_t preparation_tiles = 0;
    if( preparation_->worker_count() != 0 ) {
        CATA_PROFILE_SCOPE_NAMED( "tiles.preparation_preflight" );
        for( int z = cur_zlevel; z <= center.z(); ++z ) {
            if( !snap.draw_points_cache.is_z_populated( z ) ) {
                continue;
            }
            const auto &range = is_isometric() ? z_any_tile_range[center.z() - z] : top_any_tile_range;
            for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
                if( const auto *points = snap.draw_points_cache.tiles[z].find( row ) ) {
                    preparation_tiles += points->size();
                }
            }
        }
    }
    tile_preparation::frame::lease lease = preparation_->try_acquire( preparation_tiles );
    if( !lease ) {
        return lease;
    }
    const bool do_draw_shadow = find_tile_looks_like( "shadow", TILE_CATEGORY::NONE, "" ).has_value();
    auto &inputs = preparation_->capture();
    {
        CATA_PROFILE_SCOPE_NAMED( "tiles.capture_preparation" );
        for( int z = cur_zlevel; z <= center.z(); ++z ) {
            if( !snap.draw_points_cache.is_z_populated( z ) ) {
                continue;
            }
            const auto &range = is_isometric() ? z_any_tile_range[center.z() - z] : top_any_tile_range;
            const render_light_z_slice &slice = snap.light_layer( z );
            const bool colored = slice.has_colored_lights && tint_overlay;
            for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
                const auto *points = snap.draw_points_cache.tiles[z].find( row );
                if( !points ) {
                    continue;
                }
                for( const tile_render_info &tile : *points ) {
                    inputs.push_back( capture_tile_prep_input(
                                          tile, slice, colored, snap.graffiti_overrides(),
                                          snap.trap_overrides(), snap.field_overrides(),
                                          snap.item_overrides(), snap.vpart_overrides(),
                                          snap.monster_overrides(), snap.creature_positions,
                                          snap.creature_columns, do_draw_shadow ) );
                }
            }
        }
    }
    preparation_->prepare();
    CATA_PROFILE_PLOT( "tiles.preparation_inputs", static_cast<int64_t>( inputs.size() ) );
    CATA_PROFILE_PLOT( "tiles.preparation_workers_used",
                       static_cast<int64_t>( preparation_->used_workers() ) );
    return lease;
}

void cata_tiles::draw_z_levels_and_overlays( render_world_snapshot &snap,
        const tripoint_bub_ms &center, const int width, const int height,
        const half_open_rectangle<point> &top_any_tile_range,
        const std::vector<half_open_rectangle<point>> &z_any_tile_range,
        sprite_command_frame &command_frame, bool &draw_aborted,
        std::optional<int> &invalid_silhouette_sprite )
{
    CATA_PROFILE_SCOPE_NAMED( "tiles.layer_loop" );
    ccb::frame_profiler::scoped_phase prof_terrain( ccb::frame_profiler::frame_phase::draw_terrain );
    const bool do_draw_shadow = find_tile_looks_like( "shadow", TILE_CATEGORY::NONE, "" ).has_value();
    m_deferred_glide_critters.clear();
    m_deferred_glide_vparts_no_roof.clear();
    m_deferred_glide_vparts_roof.clear();
    m_collecting_glide_critters = !m_creature_anims.empty() || !m_creature_hit_anims.empty() ||
                                  !m_creature_attack_anims.empty() || smooth_entities_enabled();
    m_deferred_subtile_tiles.clear();
    m_deferred_subtile_critters.clear();
    m_deferring_subtile_pass = true;
    int cur_zlevel = std::max( center.z() - snap.header.observer_z_range, snap.header.min_z );
    const cata_shader::variant_pass *const tint_vp = get_shared_variant_pass();
    const bool diag_on = cata_tiles_frame_diag::enabled();
    const std::chrono::steady_clock::time_point diag_t0 =
        diag_on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    const uint64_t diag_sw_start = ( diag_on && tint_vp ) ? tint_vp->state_switch_count() : 0;
    if( diag_on ) {
        cata_tiles_frame_diag::relief_quads = 0;
        cata_tiles_frame_diag::snow_quads = 0;
    }
    int diag_zlevels = 0;
    const bool shader_tint = tint_vp && tint_vp->tint_available();
    const bool tint_overlay = !tint_overlay_disabled() && !smooth_lighting_active &&
                              ( shader_tint || !is_isometric() );
    on_out_of_scope clear_tint_state( [this]() {
        m_cur_tint = nullptr;
        m_zlev_tint_bound = false;
    } );

    tile_preparation::frame::lease preparation_lease = acquire_and_run_tile_preparation(
                snap, center, cur_zlevel, top_any_tile_range, z_any_tile_range, tint_overlay );
    const bool captured_frame = static_cast<bool>( preparation_lease );
    std::size_t preparation_index = 0;
    std::vector<row_sprite_entry> row_sprites;
    std::vector<tinted_tile_scratch> row_tinted;
    const auto drawing_layers = build_drawing_layers( tileset_ptr, snap.header.zones_manager_open );
    const bool iso = is_isometric();

    while( cur_zlevel <= center.z() && !draw_aborted ) {
        if( !snap.draw_points_cache.is_z_populated( cur_zlevel ) ) {
            cur_zlevel += 1;
            continue;
        }
        ++diag_zlevels;
        const half_open_rectangle<point> &cur_any_tile_range = iso
                ? z_any_tile_range[center.z() - cur_zlevel] : top_any_tile_range;
        const bool zlev_has_color = snap.light_layer( cur_zlevel ).has_colored_lights && tint_overlay;
        m_zlev_tint_bound = shader_tint && zlev_has_color;
        lit_ground_dy = divide_round_down( -( cur_zlevel - center.z() ) * zlevel_height * tile_width,
                                           tileset_ptr->get_tile_width() );
        lit_level_height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
        draw_zlevel_rows( snap, center, cur_zlevel, cur_any_tile_range, zlev_has_color,
                          iso, shader_tint, captured_frame, do_draw_shadow, drawing_layers,
                          preparation_index, row_sprites, row_tinted,
                          command_frame, draw_aborted, invalid_silhouette_sprite );
        flush_subtile_pass_for_z();
        draw_deferred_glide_vparts_for_z( false );
        draw_deferred_glide_critters_for_z();
        draw_deferred_glide_vparts_for_z( true );
        m_deferring_subtile_pass = true;
        cur_zlevel += 1;
    }
    draw_upper_wall_points_pass( snap, cur_zlevel, center, width, height, top_any_tile_range,
                                 command_frame, draw_aborted );
    if( diag_on ) {
        const double terrain_ms = std::chrono::duration<double, std::milli>(
                                      std::chrono::steady_clock::now() - diag_t0 ).count();
        if( terrain_ms > 12.0 ) {
            const uint64_t diag_sw_end = tint_vp ? tint_vp->state_switch_count() : diag_sw_start;
            DebugLog( D_INFO, DC_ALL )
                    << "slow draw_terrain_detail: total_ms=" << terrain_ms
                    << " zlevels=" << diag_zlevels
                    << " shader_switches=" << ( diag_sw_end - diag_sw_start )
                    << " relief_quads=" << cata_tiles_frame_diag::relief_quads
                    << " snow_quads=" << cata_tiles_frame_diag::snow_quads;
        }
    }
    m_collecting_glide_critters = false;
    m_deferred_glide_critters.clear();
    m_deferred_glide_vparts_no_roof.clear();
    m_deferred_glide_vparts_roof.clear();
    m_deferring_subtile_pass = false;
    m_deferred_subtile_tiles.clear();
    m_deferred_subtile_critters.clear();
    m_zlev_tint_bound = false;
    if( invalid_silhouette_sprite ) {
        debugmsg( "tileset %s has no silhouette for sprite %d", tileset_ptr->get_tileset_id(),
                  *invalid_silhouette_sprite );
    }
    if( smooth_lighting_active ) {
        smooth_lighting_active = false;
        if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
            vp->end_lit();
        }
    }
}

void cata_tiles::draw_zlevel_rows( render_world_snapshot &snap, const tripoint_bub_ms &center,
                                   const int cur_zlevel,
                                   const half_open_rectangle<point> &cur_any_tile_range,
                                   const bool zlev_has_color, const bool iso, const bool shader_tint,
                                   const bool captured_frame, const bool do_draw_shadow,
                                   const std::vector<decltype( &cata_tiles::draw_furniture )> &drawing_layers,
                                   std::size_t &preparation_index,
                                   std::vector<row_sprite_entry> &row_sprites, std::vector<tinted_tile_scratch> &row_tinted,
                                   sprite_command_frame &command_frame, bool &draw_aborted,
                                   std::optional<int> &invalid_silhouette_sprite )
{
    for( int row = cur_any_tile_range.p_min.y; row < cur_any_tile_range.p_max.y; ++row ) {
        if( renderer_should_abort_frame() || command_frame.order().cancelled() ) {
            draw_aborted = true;
            return;
        }
        draw_points_cache_t::row_vec *points = snap.draw_points_cache.tiles[cur_zlevel].find( row );
        if( !points ) {
            continue;
        }
        prepare_row_sprites_and_tints( *points, snap, cur_zlevel, center.z(),
                                       zlev_has_color, captured_frame, preparation_index,
                                       row_sprites, row_tinted );
        draw_single_row_layers( snap, center, cur_zlevel, iso, shader_tint, do_draw_shadow,
                                drawing_layers, *points, row_sprites );
        m_cur_bounds = nullptr;
        m_cur_tint_sprites = nullptr;
        m_cur_tile = nullptr;
        m_cur_tint = nullptr;
        if( !shader_tint && !row_tinted.empty() ) {
            draw_row_tint_overlay( cur_zlevel, center.z(), iso, row_tinted, command_frame,
                                   draw_aborted, invalid_silhouette_sprite );
            if( draw_aborted ) {
                return;
            }
        }
    }
}

void cata_tiles::draw_single_row_layers( const render_world_snapshot &snap,
        const tripoint_bub_ms &center, const int cur_zlevel, const bool iso,
        const bool shader_tint, const bool do_draw_shadow,
        const std::vector<decltype( &cata_tiles::draw_furniture )> &drawing_layers,
        draw_points_cache_t::row_vec &points, std::vector<row_sprite_entry> &row_sprites )
{
    auto draw_one_sprite = [&]( row_sprite_entry & entry, const tile_render_info::sprite & var,
    auto f, const bool track_bounds ) {
        tile_render_info &p = *entry.tile;
        const bool ortho_tint = track_bounds && entry.tint && !shader_tint && !iso;
        m_cur_tint = track_bounds && entry.tint && shader_tint ? &entry.tint->color : nullptr;
        m_cur_bounds = ortho_tint ? &entry.tint->bounds : nullptr;
        m_cur_tint_sprites = ortho_tint ? &entry.tint->sprites : nullptr;
        m_cur_tile = &p;
        if( f == &cata_tiles::draw_vpart_no_roof || f == &cata_tiles::draw_vpart_roof ) {
            const int temp_h = p.scratch.height_3d;
            p.scratch.height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
            if( !( this->*f )( p.view.pos, var.ll, p.scratch.height_3d, var.invisible ) ) {
                p.scratch.height_3d = temp_h;
            }
        } else if( f == &cata_tiles::draw_critter_at ) {
            if( !( this->*f )( p.view.pos, var.ll, p.scratch.height_3d, var.invisible ) &&
                do_draw_shadow && var.dont_draw_lower_floor ) {
                draw_critter_above( p.view.pos, var.ll, p.scratch.height_3d, var.invisible );
            }
        } else {
            ( this->*f )( p.view.pos, var.ll, p.scratch.height_3d, var.invisible );
        }
    };

    for( const auto f : drawing_layers ) {
        const unsigned required_layer = sparse_layer_for( f );
        if( f == &cata_tiles::draw_furniture && cur_zlevel >= 0 ) {
            draw_ground_snow_row( snap, cur_zlevel, center.z(), iso, row_sprites );
        }
        const bool track_bounds = !iso && f != &cata_tiles::draw_zone_mark &&
                                  f != &cata_tiles::draw_zombie_revival_indicators;
        if( f == &cata_tiles::draw_terrain && !iso ) {
            draw_visibility_grouped_entries( row_sprites, required_layer,
            [&]( row_sprite_entry & entry, const tile_render_info::sprite & var ) {
                draw_one_sprite( entry, var, f, track_bounds );
            } );
            m_cur_bounds = nullptr;
            m_cur_tint_sprites = nullptr;
            m_cur_tint = nullptr;
            for( tile_render_info &p : points ) {
                if( const auto *ve = std::get_if<tile_render_info::vision_effect>( &p.var ) ) {
                    p.scratch.height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
                    apply_vision_effects( p.view.pos, ve->vis, p.scratch.height_3d );
                }
            }
            continue;
        }
        if( f == &cata_tiles::draw_terrain ) {
            std::size_t sprite_idx = 0;
            for( tile_render_info &p : points ) {
                if( const auto *ve = std::get_if<tile_render_info::vision_effect>( &p.var ) ) {
                    m_cur_bounds = nullptr;
                    m_cur_tint_sprites = nullptr;
                    p.scratch.height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
                    apply_vision_effects( p.view.pos, ve->vis, p.scratch.height_3d );
                } else {
                    row_sprite_entry &entry = row_sprites[sprite_idx++];
                    draw_one_sprite( entry, std::get<tile_render_info::sprite>( p.var ), f, track_bounds );
                }
            }
            continue;
        }
        std::optional<ccb::frame_profiler::scoped_phase> prof_ent;
        if( f == &cata_tiles::draw_vpart_no_roof || f == &cata_tiles::draw_vpart_roof ||
            f == &cata_tiles::draw_critter_at ) {
            prof_ent.emplace( ccb::frame_profiler::frame_phase::draw_entities );
        }
        const bool coalesce_layer = !iso && ( f == &cata_tiles::draw_furniture ||
                                              f == &cata_tiles::draw_trap ||
                                              f == &cata_tiles::draw_vpart_no_roof ||
                                              f == &cata_tiles::draw_vpart_roof );
        if( coalesce_layer ) {
            draw_visibility_grouped_entries( row_sprites, required_layer,
            [&]( row_sprite_entry & entry, const tile_render_info::sprite & var ) {
                draw_one_sprite( entry, var, f, track_bounds );
            } );
            continue;
        }
        for( row_sprite_entry &entry : row_sprites ) {
            if( required_layer && !( entry.sparse_layers & required_layer ) ) {
                continue;
            }
            draw_one_sprite( entry, std::get<tile_render_info::sprite>( entry.tile->var ), f, track_bounds );
        }
    }
}

void cata_tiles::prepare_row_sprites_and_tints( draw_points_cache_t::row_vec &row_points,
        const render_world_snapshot &snap, const int cur_zlevel, const int center_z,
        const bool zlev_has_color, const bool captured_frame, std::size_t &preparation_index,
        std::vector<row_sprite_entry> &row_sprites,
        std::vector<tinted_tile_scratch> &row_tinted )
{
    row_sprites.clear();
    row_tinted.clear();
    if( row_sprites.capacity() < row_points.size() ) {
        row_sprites.reserve( row_points.size() );
    }
    if( row_tinted.capacity() < row_points.size() ) {
        row_tinted.reserve( row_points.size() );
    }
    const bool shadow_available = find_tile_looks_like( "shadow", TILE_CATEGORY::NONE, "" ).has_value();
    const render_light_z_slice &slice = snap.light_layer( cur_zlevel );
    for( const std::size_t index : row_points.sprite_indices() ) {
        tile_render_info &p = row_points[index];
        p.scratch.height_3d = ( cur_zlevel - center_z ) * zlevel_height;
        const tile_preparation::result prepared = captured_frame ?
                preparation_->results()[preparation_index + index] :
                tile_preparation::prepare( capture_tile_prep_input(
                                               p, slice, zlev_has_color, snap.graffiti_overrides(),
                                               snap.trap_overrides(), snap.field_overrides(),
                                               snap.item_overrides(), snap.vpart_overrides(),
                                               snap.monster_overrides(),
                                               snap.creature_positions, snap.creature_columns,
                                               shadow_available ) );
        row_sprites.push_back( { &p, nullptr, prepared.layers } );
        if( prepared.tint[3] == 0 ) {
            continue;
        }
        row_tinted.emplace_back();
        tinted_tile_scratch &tint = row_tinted.back();
        tint.position = p.view.pos;
        tint.color = { prepared.tint[0], prepared.tint[1], prepared.tint[2], prepared.tint[3] };
        row_sprites.back().tint = &tint;
    }
    preparation_index += row_points.size();
}

void cata_tiles::draw_row_tint_overlay( const int cur_zlevel, const int center_z, const bool iso,
                                        const std::vector<tinted_tile_scratch> &row_tinted,
                                        sprite_command_frame &command_frame, bool &draw_aborted,
                                        std::optional<int> &invalid_silhouette_sprite )
{
    if( !command_frame.valid( tileset_ptr ) ) {
        draw_aborted = true;
        return;
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw: variant_pass flush failed before tint overlay; renderer in undefined state" );
        }
    }
    if( iso ) {
        const int zlev_base = ( cur_zlevel - center_z ) * zlevel_height;
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        for( const tinted_tile_scratch &tint : row_tinted ) {
            if( !command_frame.valid( tileset_ptr ) ) {
                draw_aborted = true;
                break;
            }
            const point screen = player_to_screen( tint.position.xy() );
            const SDL_Rect draw_rect = { screen.x, screen.y - zlev_base, tile_width, tile_height };
            geometry->rect( renderer, draw_rect,
                            SDL_Color{ tint.color.r, tint.color.g, tint.color.b, tint.color.a } );
        }
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
        return;
    }
    draw_ortho_tint_row( cur_zlevel, center_z, row_tinted, command_frame, draw_aborted,
                         invalid_silhouette_sprite );
}

void cata_tiles::draw_ortho_tint_row( const int cur_zlevel, const int center_z,
                                      const std::vector<tinted_tile_scratch> &row_tinted,
                                      sprite_command_frame &command_frame, bool &draw_aborted,
                                      std::optional<int> &invalid_silhouette_sprite )
{
    const int zlev_base = ( cur_zlevel - center_z ) * zlevel_height;
    std::vector<const tinted_tile_scratch *> batch_tiles;
    SDL_Color batch_color = { 0, 0, 0, 0 };
    SDL_Rect batch_union = { 0, 0, 0, 0 };
    int64_t batch_sum_area = 0;
    SDL_Rect saved_clip{};
    bool clip_saved = false;

    auto flush_tint_batch = [&]() {
        if( batch_tiles.empty() ) {
            return;
        }
        ensure_tint_mask_texture( batch_union.w, batch_union.h );
        if( !tint_mask_tex ) {
            batch_tiles.clear();
            batch_sum_area = 0;
            return;
        }
        if( !clip_saved ) {
            RenderGetClipRect( renderer, &saved_clip );
            clip_saved = true;
        }
        build_ortho_tint_mask_phase( renderer, tint_mask_tex, tileset_ptr, batch_tiles,
                                     batch_union, batch_sum_area, invalid_silhouette_sprite );
        RenderSetClipRect( renderer, &saved_clip );
        const SDL_Rect comp_src = { 0, 0, batch_union.w, batch_union.h };
        SetTextureColorMod( tint_mask_tex, batch_color.r, batch_color.g, batch_color.b );
        SetTextureAlphaMod( tint_mask_tex, batch_color.a );
        RenderCopy( renderer, tint_mask_tex, &comp_src, &batch_union );
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        batch_tiles.clear();
        batch_sum_area = 0;
    };

    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    for( const tinted_tile_scratch &tint : row_tinted ) {
        if( !command_frame.valid( tileset_ptr ) ) {
            draw_aborted = true;
            break;
        }
        const point screen = player_to_screen( tint.position.xy() );
        const SDL_Rect tile_rect = { screen.x, screen.y - zlev_base, tile_width, tile_height };
        const bool simple = !tint.bounds.valid || tint.sprites.empty() ||
                            ( tint.bounds.x >= tile_rect.x && tint.bounds.y >= tile_rect.y &&
                              tint.bounds.x + tint.bounds.w <= tile_rect.x + tile_rect.w &&
                              tint.bounds.y + tint.bounds.h <= tile_rect.y + tile_rect.h );
        if( simple ) {
            flush_tint_batch();
            const Uint8 a = tint.color.a;
            SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND_PREMULTIPLIED );
            SetRenderDrawColor( renderer, static_cast<Uint8>( tint.color.r * a / 255 ),
                                static_cast<Uint8>( tint.color.g * a / 255 ),
                                static_cast<Uint8>( tint.color.b * a / 255 ), a );
            RenderFillRect( renderer, &tile_rect );
            continue;
        }
        const SDL_Color tile_tc = { tint.color.r, tint.color.g, tint.color.b, tint.color.a };
        if( batch_tiles.empty() || std::memcmp( &batch_color, &tile_tc, sizeof( SDL_Color ) ) != 0 ) {
            flush_tint_batch();
            batch_color = tile_tc;
        } else {
            const int nx = std::min( batch_union.x, tint.bounds.x );
            const int ny = std::min( batch_union.y, tint.bounds.y );
            const int nr = std::max( batch_union.x + batch_union.w, tint.bounds.x + tint.bounds.w );
            const int nb = std::max( batch_union.y + batch_union.h, tint.bounds.y + tint.bounds.h );
            const int64_t union_area = static_cast<int64_t>( nr - nx ) * ( nb - ny );
            const int64_t sum_area = batch_sum_area +
                                     static_cast<int64_t>( tint.bounds.w ) * tint.bounds.h;
            if( union_area > sum_area * 2 ) {
                flush_tint_batch();
                batch_color = tile_tc;
            }
        }
        if( batch_tiles.empty() ) {
            batch_union = { tint.bounds.x, tint.bounds.y, tint.bounds.w, tint.bounds.h };
            batch_sum_area = static_cast<int64_t>( tint.bounds.w ) * tint.bounds.h;
        } else {
            const int nx = std::min( batch_union.x, tint.bounds.x );
            const int ny = std::min( batch_union.y, tint.bounds.y );
            const int nr = std::max( batch_union.x + batch_union.w, tint.bounds.x + tint.bounds.w );
            const int nb = std::max( batch_union.y + batch_union.h, tint.bounds.y + tint.bounds.h );
            batch_union = { nx, ny, nr - nx, nb - ny };
            batch_sum_area += static_cast<int64_t>( tint.bounds.w ) * tint.bounds.h;
        }
        batch_tiles.push_back( &tint );
    }
    flush_tint_batch();
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
}

void cata_tiles::draw_deferred_glide_critters_for_z()
{
    if( !m_collecting_glide_critters || m_deferred_glide_critters.empty() ) {
        return;
    }
    ccb::frame_profiler::scoped_phase prof_ent( ccb::frame_profiler::frame_phase::draw_entities );
    m_collecting_glide_critters = false;
    for( deferred_glide_critter &c : m_deferred_glide_critters ) {
        draw_critter_at( c.pos, c.ll, c.height_3d, c.invisible );
    }
    m_deferred_glide_critters.clear();
    m_collecting_glide_critters = true;
}

void cata_tiles::draw_deferred_glide_vparts_for_z( const bool roof )
{
    std::vector<deferred_glide_vpart> &deferred =
        roof ? m_deferred_glide_vparts_roof : m_deferred_glide_vparts_no_roof;
    if( !m_collecting_glide_critters || deferred.empty() ) {
        return;
    }
    ccb::frame_profiler::scoped_phase prof_ent( ccb::frame_profiler::frame_phase::draw_entities );
    const tile_render_info *const saved_tile = m_cur_tile;
    sprite_screen_bounds *const saved_bounds = m_cur_bounds;
    auto *const saved_tints = m_cur_tint_sprites;
    const tile_tint *const saved_tint = m_cur_tint;
    m_collecting_glide_critters = false;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    m_cur_tint = nullptr;
    for( deferred_glide_vpart &v : deferred ) {
        m_cur_tile = v.tile;
        draw_vpart( v.pos, v.ll, v.height_3d, v.invisible, v.roof );
    }
    deferred.clear();
    m_cur_tile = saved_tile;
    m_cur_bounds = saved_bounds;
    m_cur_tint_sprites = saved_tints;
    m_cur_tint = saved_tint;
    m_collecting_glide_critters = true;
}

#endif // TILES
