#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/systems/sct_effect.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/screen_shake.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/shockwave.h"
#include "legacy_frontends/sdl/tileset_loader.h"

std::shared_ptr<tileset> tileset_cache::find_fresh_cached( const tileset_cache_key &key,
        const uint64_t current_renderer_instance_gen, const uint64_t current_gpu_textures_gen ) const
{
    for( auto it = live_.rbegin(); it != live_.rend(); ++it ) {
        if( it->superseded || !( it->key == key ) ) {
            continue;
        }
        std::shared_ptr<tileset> cached = it->bundle.lock();
        if( !cached ) {
            continue;
        }
        if( cached->get_renderer_instance_generation_at_upload() == current_renderer_instance_gen
            && cached->get_gpu_textures_generation_at_upload() == current_gpu_textures_gen ) {
            return cached;
        }
        return nullptr;
    }
    return nullptr;
}

void tileset_cache::track_bundle( const tileset_cache_key &key,
                                  const std::shared_ptr<tileset> &bundle )
{
    prune_expired();
    for( live_entry &entry : live_ ) {
        if( entry.key == key ) {
            entry.superseded = true;
        }
    }
    live_.push_back( live_entry{ key, bundle, false } );
}

void tileset_cache::prune_expired()
{
    live_.erase( std::remove_if( live_.begin(), live_.end(), []( const live_entry & e ) {
        return e.bundle.expired();
    } ), live_.end() );
}

std::shared_ptr<const tileset> tileset_cache::load_tileset( const std::string &tileset_id,
        const SDL_Renderer_Ptr &renderer, const bool precheck, const bool force,
        const bool pump_events, const bool terrain, const std::string &memory_map_mode,
        const uint64_t current_renderer_instance_gen, const uint64_t current_gpu_textures_gen,
        const atlas_upload_poll &poll, atlas_replay_quarantine *const quarantine,
        atlas_upload_interrupt *const out_interrupt )
{
    if( out_interrupt ) {
        *out_interrupt = atlas_upload_interrupt::none;
    }
    const tileset_cache_key key {
        tileset_id, memory_map_mode, compute_tileset_filter_fingerprint( memory_map_mode )
    };
    if( !force ) {
        if( std::shared_ptr<tileset> fresh = find_fresh_cached( key, current_renderer_instance_gen,
                                             current_gpu_textures_gen ) ) {
            if( precheck || !fresh->get_tileset_id().empty() ) {
                return fresh;
            }
        }
    }
    std::shared_ptr<tileset> candidate = std::make_shared<tileset>();
    loader loader( *candidate, renderer, memory_map_mode, key.filter_fingerprint );
    const atlas_upload_interrupt interrupt =
        loader.load( tileset_id, precheck, pump_events, terrain,
                     current_renderer_instance_gen, current_gpu_textures_gen, poll, quarantine );
    if( interrupt != atlas_upload_interrupt::none ) {
        if( out_interrupt ) {
            *out_interrupt = interrupt;
        }
        return nullptr;
    }
    track_bundle( key, candidate );
    return candidate;
}

void tileset_cache::release_live_atlases()
{
    prune_expired();
    for( const live_entry &entry : live_ ) {
        if( std::shared_ptr<tileset> ts = entry.bundle.lock() ) {
            ts->release_gpu_atlases();
        }
    }
}

atlas_upload_interrupt tileset_cache::replay_live_atlases( const SDL_Renderer_Ptr &renderer,
        const uint64_t renderer_instance_gen, const uint64_t gpu_textures_gen,
        const atlas_upload_poll &poll, atlas_replay_quarantine &quarantine )
{
    const tile_atlas_config &applied = applied_tile_atlas_config();
    prune_expired();
    for( live_entry &entry : live_ ) {
        if( poll ) {
            const atlas_upload_interrupt interrupt = poll();
            if( interrupt != atlas_upload_interrupt::none ) {
                return interrupt;
            }
        }
        std::shared_ptr<tileset> ts = entry.bundle.lock();
        if( !ts ) {
            continue;
        }
        const std::optional<atlas_bake_plan> plan = resolve_atlas_bake_plan( applied.mode );
        if( !plan ) {
            return atlas_upload_interrupt::shader_boundary_lost;
        }
        const atlas_upload_interrupt interrupt =
            loader::upload_atlases( *ts, renderer, applied.mode, applied.fingerprint,
                                    *plan, ts->get_atlas_descriptors(),
                                    renderer_instance_gen, gpu_textures_gen, false, poll,
                                    &quarantine );
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
        entry.key.memory_preset = applied.mode;
        entry.key.filter_fingerprint = applied.fingerprint;
    }
    return atlas_upload_interrupt::none;
}

bool tileset_cache::any_live_bundle_needs_repair( const std::string &applied_mode,
        const uint64_t applied_fingerprint, const bool shader_variants_available ) const
{
    for( const live_entry &entry : live_ ) {
        const std::shared_ptr<tileset> ts = entry.bundle.lock();
        if( classify_bundle( ts.get() ) != bundle_state::uploaded ) {
            continue;
        }
        if( bundle_needs_repair( ts->get_bake_plan_at_upload(),
                                 ts->get_memory_map_mode_at_upload(),
                                 ts->get_filter_fingerprint_at_upload(), applied_mode,
                                 applied_fingerprint, shader_variants_available ) ) {
            return true;
        }
    }
    return false;
}

void cata_tiles_effects::init_explosion( const tripoint_bub_ms &p, int radius )
{
    do_draw_explosion = true;
    exp_pos = p;
    exp_rad = radius;
}

void cata_tiles_effects::init_custom_explosion_layer( const std::map<tripoint_bub_ms, explosion_tile> &layer )
{
    do_draw_custom_explosion = true;
    custom_explosion_layer = layer;
}

effect_handle cata_tiles_effects::init_explosion_light( const std::map<tripoint_bub_ms, float> &intensity,
        const explosion_light_str_id &effect, const tripoint_bub_ms &center, float radius_tiles,
        float per_ms, float end_progress, bool circular_shockwave,
        shockwave_state::sw_shape shock_shape, const tripoint_bub_ms &shock_target,
        float shock_half_angle )
{
    active_explosion_light a;
    a.radial = intensity;
    a.effect = effect;
    a.center = center;
    a.radius_tiles = radius_tiles;
    a.progress = 0.0f;
    a.per_ms = per_ms;
    a.end_progress = end_progress;
    a.circular_shockwave = circular_shockwave;
    a.shock_shape = shock_shape;
    a.shock_target = shock_target;
    a.shock_half_angle = shock_half_angle;
    m_explosion_lights.push_back( std::move( a ) );
    const effect_handle h = alloc_handle( effect_kind::explosion_light );
    m_explosion_lights.back().handle = h;
    return h;
}

int64_t cata_tiles_effects::capped_frame_dt_ms( std::optional<int64_t> &last_ms )
{
    const int64_t now_ms = ccb::frame_clock::now_ms();
    if( !last_ms ) {
        last_ms = now_ms;
        return 0;
    }
    const int64_t dt_raw = now_ms - *last_ms;
    last_ms = now_ms;
    if( dt_raw <= 0 ) {
        return 0;
    }
    constexpr int64_t max_step_ms = 1000 / 15;
    return std::min( dt_raw, max_step_ms );
}

void cata_tiles_effects::advance_explosion_lights()
{
    if( m_explosion_lights.empty() ) {
        m_explosion_light_last_ms.reset();
        clear_shockwaves();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_explosion_light_last_ms );
    if( dt <= 0 ) {
        return;
    }
    for( auto it = m_explosion_lights.begin(); it != m_explosion_lights.end(); ) {
        it->progress += it->per_ms * static_cast<float>( dt );
        bool erase_this = it->progress >= it->end_progress;
        if( !erase_this && ( it->center.x() < 0 || it->center.x() >= MAPSIZE_X ||
                             it->center.y() < 0 || it->center.y() >= MAPSIZE_Y ||
                             it->center.z() < -OVERMAP_DEPTH || it->center.z() > OVERMAP_HEIGHT ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->handle );
            it = m_explosion_lights.erase( it );
        } else {
            ++it;
        }
    }
    if( m_explosion_lights.empty() ) {
        clear_shockwaves();
    }
}

void cata_tiles_effects::advance_screen_shake_frame()
{
    if( !screen_shake_active() ) {
        m_screen_shake_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_screen_shake_last_ms );
    if( dt <= 0 ) {
        return;
    }
    advance_screen_shake( dt );
}

effect_handle cata_tiles_effects::init_bullet_anim( const std::vector<tripoint_bub_ms> &points,
        const std::vector<std::string> &sprites, const std::vector<int> &rotations,
        bool as_line, float per_ms )
{
    if( points.empty() ) {
        return 0;
    }
    active_bullet_anim anim;
    anim.points = points;
    anim.sprites = sprites;
    anim.rotations = rotations;
    anim.as_line = as_line;
    anim.per_ms = per_ms;
    constexpr float burst_gap_ms = 55.0f;
    constexpr float max_stagger_ms = 275.0f;
    const auto pending = std::count_if( m_bullet_anims.begin(), m_bullet_anims.end(),
    []( const active_bullet_anim & a ) {
        return a.head == 0.0f && a.life == 0.0f;
    } );
    anim.start_delay_ms = std::min( max_stagger_ms, burst_gap_ms * static_cast<float>( pending ) );
    m_bullet_anims.push_back( std::move( anim ) );
    const effect_handle h = alloc_handle( effect_kind::bullet );
    m_bullet_anims.back().handle = h;
    return h;
}

void cata_tiles_effects::advance_bullet_anims()
{
    if( m_bullet_anims.empty() ) {
        m_bullet_anim_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_bullet_anim_last_ms );
    if( dt <= 0 ) {
        return;
    }
    for( auto it = m_bullet_anims.begin(); it != m_bullet_anims.end(); ) {
        float step_ms = static_cast<float>( dt );
        if( it->start_delay_ms > 0.0f ) {
            it->start_delay_ms -= step_ms;
            if( it->start_delay_ms > 0.0f ) {
                ++it;
                continue;
            }
            step_ms = -it->start_delay_ms;
            it->start_delay_ms = 0.0f;
        }
        bool done = false;
        if( it->as_line ) {
            it->life += it->per_ms * step_ms;
            done = it->life >= 1.0f;
        } else {
            it->head += it->per_ms * step_ms;
            done = it->head >= static_cast<float>( it->points.size() );
        }
        if( done || ( !it->points.empty() && !any_tile_in_bubble( it->points ) ) ) {
            m_handle_index.erase( it->handle );
            it = m_bullet_anims.erase( it );
        } else {
            ++it;
        }
    }
}

void cata_tiles_effects::init_draw_bullet( const tripoint_bub_ms &p, std::string name, int rotation )
{
    do_draw_bullet = true;
    bul_pos.push_back( p );
    bul_id.push_back( std::move( name ) );
    bul_rotation.push_back( rotation );
}

void cata_tiles_effects::init_draw_bullets( const std::vector<tripoint_bub_ms> &ps,
                                    const std::vector<std::string> &names,
                                    const std::vector<int> &rotations )
{
    do_draw_bullet = true;
    bul_pos.insert( bul_pos.end(), ps.begin(), ps.end() );
    bul_id.insert( bul_id.end(), names.begin(), names.end() );
    bul_rotation.insert( bul_rotation.end(), rotations.begin(), rotations.end() );
}

void cata_tiles_effects::init_draw_hit( const std::uint64_t creature_stable_id,
                                        const tripoint_abs_ms &abs_pos, const float damage_fraction,
                                        const point &dir_tiles, const bool dead,
                                        const bool is_avatar )
{
    hit_animation hit;
    hit.timestamp_ms = ccb::frame_clock::now_ms();
    hit.creature_stable_id = creature_stable_id;
    hit.fallback_abs_pos = abs_pos;
    do_draw_hit = true;
    hit_animations.push_front( hit );
    if( !dead ) {
        start_creature_hit_anim( abs_pos, damage_fraction, dir_tiles, is_avatar );
    }
}

void cata_tiles_effects::init_draw_line( const tripoint_bub_ms &p, std::vector<tripoint_bub_ms> trajectory,
                                 std::string name, bool target_line )
{
    do_draw_line = true;
    is_target_line = target_line;
    line_pos = p;
    line_endpoint_id = std::move( name );
    line_trajectory = std::move( trajectory );
}

void cata_tiles_effects::init_draw_weather( weather_printable weather, std::string name )
{
    do_draw_weather = true;
    weather_name = std::move( name );
    anim_weather = std::move( weather );
}

void cata_tiles_effects::init_draw_sct()
{
    do_draw_sct = true;
}

void cata_tiles_effects::init_draw_zones( const tripoint_bub_ms &_start, const tripoint_bub_ms &_end,
                                  const tripoint_rel_ms &_offset )
{
    do_draw_zones = true;
    zone_start = _start;
    zone_end = _end;
    zone_offset = _offset;
}

void cata_tiles_effects::init_draw_async_anim( const tripoint_bub_ms &p, const std::string &tile_id )
{
    do_draw_async_anim = true;
    async_anim_layer[ p ] = tile_id;
}

void cata_tiles_effects::init_draw_radiation_override( const tripoint_bub_ms &p, const int rad )
{
    radiation_override.emplace( p, rad );
}
void cata_tiles_effects::init_draw_terrain_override( const tripoint_bub_ms &p, const ter_id &id )
{
    terrain_override.emplace( p, id );
}
void cata_tiles_effects::init_draw_furniture_override( const tripoint_bub_ms &p, const furn_id &id )
{
    furniture_override.emplace( p, id );
}
void cata_tiles_effects::init_draw_graffiti_override( const tripoint_bub_ms &p, const bool has )
{
    graffiti_override.emplace( p, has );
}
void cata_tiles_effects::init_draw_trap_override( const tripoint_bub_ms &p, const trap_id &id )
{
    trap_override.emplace( p, id );
}
void cata_tiles_effects::init_draw_field_override( const tripoint_bub_ms &p, const field_type_id &id )
{
    field_override.emplace( p, id );
}
void cata_tiles_effects::init_draw_item_override( const tripoint_bub_ms &p, const itype_id &id,
        const mtype_id &mid, const bool hilite )
{
    item_override.emplace( p, std::make_tuple( id, mid, hilite ) );
}
void cata_tiles_effects::init_draw_vpart_override( const tripoint_bub_ms &p, const vpart_id &id,
        const int part_mod, const units::angle &veh_dir, const bool hilite,
        const point_rel_ms &mount )
{
    vpart_override.emplace( p, std::make_tuple( id, part_mod, veh_dir, hilite, mount ) );
}
void cata_tiles_effects::init_draw_monster_override( const tripoint_bub_ms &p, const mtype_id &id,
        const int count, const bool more, const Creature::Attitude att )
{
    monster_override.emplace( p, std::make_tuple( id, count, more, att ) );
}

void cata_tiles_effects::void_explosion()
{
    do_draw_explosion = false;
    exp_pos = { -1, -1, -1 };
    exp_rad = -1;
}
void cata_tiles_effects::void_custom_explosion()
{
    do_draw_custom_explosion = false;
    custom_explosion_layer.clear();
}
void cata_tiles_effects::void_explosion_light()
{
    for( const active_explosion_light &a : m_explosion_lights ) {
        m_handle_index.erase( a.handle );
    }
    m_explosion_lights.clear();
    m_explosion_light_last_ms.reset();
    clear_shockwaves();
}
void cata_tiles_effects::void_bullet()
{
    do_draw_bullet = false;
    bul_pos.clear();
    bul_id.clear();
    bul_rotation.clear();
}
void cata_tiles_effects::void_hit()
{
    constexpr int64_t max_age_ms = 50;
    const int64_t now_ms = ccb::frame_clock::now_ms();
    while( !hit_animations.empty() && now_ms - hit_animations.back().timestamp_ms > max_age_ms ) {
        hit_animations.pop_back();
    }
    if( hit_animations.empty() ) {
        do_draw_hit = false;
    }
}
bool cata_tiles_effects::expire_hit_animations()
{
    if( !do_draw_hit ) {
        return false;
    }
    const size_t before = hit_animations.size();
    void_hit();
    return hit_animations.size() != before;
}
void cata_tiles_effects::void_line()
{
    do_draw_line = false;
    is_target_line = false;
    line_pos = { -1, -1, -1 };
    line_endpoint_id.clear();
    line_trajectory.clear();
}
void cata_tiles_effects::void_cursor()
{
    do_draw_cursor = false;
    cursors.clear();
    cursor_subtiles.clear();
}
void cata_tiles_effects::void_highlight()
{
    do_draw_highlight = false;
    highlights.clear();
}
void cata_tiles_effects::void_weather()
{
    do_draw_weather = false;
    weather_name.clear();
    anim_weather.vdrops.clear();
}
void cata_tiles_effects::void_sct()
{
    do_draw_sct = false;
}

effect_handle cata_tiles_effects::init_sct( const tripoint_bub_ms &pos, const std::string &text,
                                    nc_color color, float duration_ms )
{
    sct_effect eff;
    eff.pos = pos;
    eff.text = text;
    eff.color = color;
    eff.duration_ms = duration_ms;
    eff.elapsed_ms = 0.0f;
    eff.screen_y_offset = 0.0f;
    m_sct_effects.push_back( std::move( eff ) );
    const effect_handle h = alloc_handle( effect_kind::sct );
    m_sct_effects.back().handle = h;
    return h;
}

void cata_tiles_effects::advance_sct()
{
    if( m_sct_effects.empty() ) {
        m_sct_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_sct_last_ms );
    if( dt <= 0 ) {
        return;
    }
    const float dt_s = static_cast<float>( dt ) / 1000.0f;
    for( auto it = m_sct_effects.begin(); it != m_sct_effects.end(); ) {
        it->elapsed_ms += static_cast<float>( dt );
        it->screen_y_offset -= it->rise_speed_px_per_s * dt_s;
        bool erase_this = it->elapsed_ms >= it->duration_ms;
        if( !erase_this && ( it->pos.x() < 0 || it->pos.x() >= MAPSIZE_X ||
                             it->pos.y() < 0 || it->pos.y() >= MAPSIZE_Y ||
                             it->pos.z() < -OVERMAP_DEPTH || it->pos.z() > OVERMAP_HEIGHT ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->handle );
            it = m_sct_effects.erase( it );
        } else {
            ++it;
        }
    }
}

void cata_tiles::draw_sct_ascii_effect( const sct_effect &eff, const point &screen_p, const int fg )
{
    int cx = 0;
    for( const char ch : eff.text ) {
        const std::string generic_id = get_ascii_tile_id(
                                           static_cast<uint32_t>( static_cast<unsigned char>( ch ) ), fg, -1 );
        if( tileset_ptr->find_tile_type( generic_id ) ) {
            const point char_p = screen_p + point( cx * tile_width, 0 );
            if( const std::optional<point> tile_p = tile_to_player( char_p ) ) {
                draw_from_id_string( generic_id, TILE_CATEGORY::NONE, empty_string,
                                     tripoint_bub_ms( point_bub_ms( *tile_p ), eff.pos.z() ),
                                     0, 0, lit_level::LIT, false );
            }
        }
        ++cx;
    }
}

void cata_tiles::draw_sct_frame( int view_z,
                                 std::multimap<point, formatted_text> &overlay_strings )
{
    const bool use_font = get_option<bool>( "ANIMATION_SCT_USE_FONT" );
    for( const sct_effect &eff : m_sct_effects ) {
        if( eff.pos.z() != view_z ) {
            continue;
        }
        const float alpha = 1.0f - ( eff.elapsed_ms / eff.duration_ms );
        if( alpha <= 0.0f ) {
            continue;
        }
        const point screen_p = player_to_screen( eff.pos.xy() ) +
                               point( 0, static_cast<int>( eff.screen_y_offset ) );
        const int fg = eff.color.to_color_pair_index();
        if( use_font ) {
            overlay_strings.emplace( screen_p, formatted_text( eff.text, fg, text_alignment::center ) );
        } else {
            draw_sct_ascii_effect( eff, screen_p, fg );
        }
    }
}

effect_handle cata_tiles_effects::alloc_handle( effect_kind kind )
{
    const effect_handle h = m_next_handle++;
    m_handle_index[h] = { kind };
    return h;
}

void cata_tiles_effects::cancel_effect( effect_handle h )
{
    auto it = m_handle_index.find( h );
    if( it == m_handle_index.end() ) {
        return;
    }
    const effect_kind kind = it->second.kind;
    m_handle_index.erase( it );

    auto erase_vec = [h]( auto & vec ) {
        for( auto e = vec.begin(); e != vec.end(); ++e ) {
            if( e->handle == h ) {
                vec.erase( e );
                return;
            }
        }
    };
    auto erase_map = [h]( auto & mp ) {
        for( auto e = mp.begin(); e != mp.end(); ++e ) {
            if( e->second.handle == h ) {
                mp.erase( e );
                return;
            }
        }
    };
    switch( kind ) {
        case effect_kind::explosion_light:
            erase_vec( m_explosion_lights );
            break;
        case effect_kind::bullet:
            erase_vec( m_bullet_anims );
            break;
        case effect_kind::creature_move:
            erase_map( m_creature_anims );
            break;
        case effect_kind::creature_hit:
            erase_map( m_creature_hit_anims );
            break;
        case effect_kind::creature_attack:
            erase_map( m_creature_attack_anims );
            break;
        case effect_kind::sct:
            erase_vec( m_sct_effects );
            break;
        case effect_kind::highlight:
            erase_vec( m_highlights );
            break;
    }
}

bool cata_tiles_effects::any_tile_in_bubble( const std::vector<tripoint_bub_ms> &tiles ) const
{
    for( const tripoint_bub_ms &t : tiles ) {
        if( t.x() >= 0 && t.x() < MAPSIZE_X && t.y() >= 0 && t.y() < MAPSIZE_Y &&
            t.z() >= -OVERMAP_DEPTH && t.z() <= OVERMAP_HEIGHT ) {
            return true;
        }
    }
    return false;
}

void cata_tiles_effects::advance_all_transient_effects(
    const ccb::session::RenderFrameHeader *const hdr )
{
    advance_creature_move_anims( hdr );
    advance_explosion_lights();
    advance_bullet_anims();
    advance_sct();
    advance_highlights();
    advance_screen_shake_frame();
}

#endif // TILES
