#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/combat/explosion_light.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/map/line.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/render25d/render25d_capture.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/shockwave.h"

effect_handle cata_tiles_effects::add_highlight( const tripoint_bub_ms &pos, float duration_ms )
{
    highlight_effect h;
    h.pos = pos;
    h.life_ms = duration_ms;
    m_highlights.push_back( h );
    const effect_handle hl = alloc_handle( effect_kind::highlight );
    m_highlights.back().handle = hl;
    return hl;
}

void cata_tiles_effects::advance_highlights()
{
    if( m_highlights.empty() ) {
        m_highlights_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_highlights_last_ms );
    if( dt <= 0 ) {
        return;
    }
    for( auto it = m_highlights.begin(); it != m_highlights.end(); ) {
        it->life_ms -= static_cast<float>( dt );
        bool erase_this = it->life_ms <= 0.0f;
        if( !erase_this && ( it->pos.x() < 0 || it->pos.x() >= MAPSIZE_X ||
                             it->pos.y() < 0 || it->pos.y() >= MAPSIZE_Y ||
                             it->pos.z() < -OVERMAP_DEPTH || it->pos.z() > OVERMAP_HEIGHT ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->handle );
            it = m_highlights.erase( it );
        } else {
            ++it;
        }
    }
}

void cata_tiles::draw_highlights( int view_z )
{
    for( const highlight_effect &h : m_highlights ) {
        if( h.pos.z() != view_z ) {
            continue;
        }
        draw_from_id_string( "highlight", h.pos, 0, 0, lit_level::LIT, false );
    }
}

void cata_tiles_effects::void_zones()
{
    do_draw_zones = false;
}
bool cata_tiles_effects::void_async_anim()
{
    if( !do_draw_async_anim ) {
        return false;
    }
    do_draw_async_anim = false;
    async_anim_layer.clear();
    return true;
}
void cata_tiles_effects::void_radiation_override()
{
    radiation_override.clear();
}
void cata_tiles_effects::void_terrain_override()
{
    terrain_override.clear();
}
void cata_tiles_effects::void_furniture_override()
{
    furniture_override.clear();
}
void cata_tiles_effects::void_graffiti_override()
{
    graffiti_override.clear();
}
void cata_tiles_effects::void_trap_override()
{
    trap_override.clear();
}
void cata_tiles_effects::void_field_override()
{
    field_override.clear();
}
void cata_tiles_effects::void_item_override()
{
    item_override.clear();
}
void cata_tiles_effects::void_vpart_override()
{
    vpart_override.clear();
}
void cata_tiles_effects::void_monster_override()
{
    monster_override.clear();
}

bool cata_tiles_effects::has_any_draw_override() const
{
    return !radiation_override.empty() || !terrain_override.empty() ||
           !furniture_override.empty() || !graffiti_override.empty() ||
           !trap_override.empty() || !field_override.empty() ||
           !item_override.empty() || !vpart_override.empty() ||
           !monster_override.empty();
}

bool cata_tiles_effects::has_draw_override( const tripoint_bub_ms &p ) const
{
    return ( !radiation_override.empty() &&
             radiation_override.find( p ) != radiation_override.end() ) ||
           ( !terrain_override.empty() && terrain_override.find( p ) != terrain_override.end() ) ||
           ( !furniture_override.empty() && furniture_override.find( p ) != furniture_override.end() ) ||
           ( !graffiti_override.empty() && graffiti_override.find( p ) != graffiti_override.end() ) ||
           ( !trap_override.empty() && trap_override.find( p ) != trap_override.end() ) ||
           ( !field_override.empty() && field_override.find( p ) != field_override.end() ) ||
           ( !item_override.empty() && item_override.find( p ) != item_override.end() ) ||
           ( !vpart_override.empty() && vpart_override.find( p ) != vpart_override.end() ) ||
           ( !monster_override.empty() && monster_override.find( p ) != monster_override.end() );
}

void cata_tiles::draw_explosion_frame()
{
    const std::string exp_name = "explosion";
    for( int i = 1; i < exp_rad; ++i ) {
        int rotation = 0;
        draw_from_id_string( exp_name, exp_pos + point( -i, -i ), corner, rotation++,
                             lit_level::LIT, nv_goggles_activated );
        draw_from_id_string( exp_name, exp_pos + point( -i, i ), corner, rotation++,
                             lit_level::LIT, nv_goggles_activated );
        draw_from_id_string( exp_name, exp_pos + point( i, i ), corner, rotation++,
                             lit_level::LIT, nv_goggles_activated );
        draw_from_id_string( exp_name, exp_pos + point( i, -i ), corner, rotation,
                             lit_level::LIT, nv_goggles_activated );
        for( int j = 1 - i; j < i; j++ ) {
            draw_from_id_string( exp_name, exp_pos + point( j, -i ), edge, 0,
                                 lit_level::LIT, nv_goggles_activated );
            draw_from_id_string( exp_name, exp_pos + point( j, i ), edge, 0,
                                 lit_level::LIT, nv_goggles_activated );
            draw_from_id_string( exp_name, exp_pos + point( -i, j ), edge, 1,
                                 lit_level::LIT, nv_goggles_activated );
            draw_from_id_string( exp_name, exp_pos + point( i, j ), edge, 1,
                                 lit_level::LIT, nv_goggles_activated );
        }
    }
}

void cata_tiles::draw_custom_explosion_frame()
{
    static const std::string exp_strong = "explosion";
    static const std::string exp_medium = "explosion_medium";
    static const std::string exp_weak = "explosion_weak";

    for( const auto &pr : custom_explosion_layer ) {
        int subtile = edge;
        int rotation = 0;
        switch( pr.second.neighborhood ) {
            case N_NORTH:
            case N_SOUTH:
            case N_NORTH | N_SOUTH:
            case N_NORTH | N_SOUTH | N_WEST:
            case N_NORTH | N_SOUTH | N_EAST:
                subtile = edge;
                rotation = 1;
                break;
            case N_WEST:
            case N_EAST:
            case N_WEST | N_EAST:
            case N_WEST | N_EAST | N_NORTH:
            case N_WEST | N_EAST | N_SOUTH:
                subtile = edge;
                rotation = 0;
                break;
            case N_SOUTH | N_EAST:
                subtile = corner;
                rotation = 0;
                break;
            case N_NORTH | N_EAST:
                subtile = corner;
                rotation = 1;
                break;
            case N_NORTH | N_WEST:
                subtile = corner;
                rotation = 2;
                break;
            case N_SOUTH | N_WEST:
                subtile = corner;
                rotation = 3;
                break;
            case N_NO_NEIGHBORS:
            case N_WEST | N_EAST | N_NORTH | N_SOUTH:
                subtile = edge;
                break;
        }
        const nc_color col = pr.second.color;
        std::string explosion_tile_id;
        if( pr.second.tile_name &&
            find_tile_looks_like( *pr.second.tile_name, TILE_CATEGORY::NONE, "" ) ) {
            explosion_tile_id = *pr.second.tile_name;
        } else if( col == c_red ) {
            explosion_tile_id = exp_strong;
        } else if( col == c_yellow ) {
            explosion_tile_id = exp_medium;
        } else if( col == c_black ) {
            return;
        } else {
            explosion_tile_id = exp_weak;
        }
        draw_from_id_string( explosion_tile_id, pr.first, subtile, rotation, lit_level::LIT,
                             nv_goggles_activated );
    }
}

std::optional<shockwave_state> cata_tiles::build_explosion_shockwave(
    const active_explosion_light &blast, const explosion_light &eff, const float tile_px ) const
{
    if( !eff.shockwave || eff.shockwave_strength <= 0.0f || blast.radius_tiles <= 0.0f ) {
        return std::nullopt;
    }
    const point c_scr = player_to_screen( blast.center.xy() );
    shockwave_state sw;
    sw.active = true;
    sw.center_x = static_cast<float>( c_scr.x ) + tile_width * 0.5f;
    sw.center_y = static_cast<float>( c_scr.y ) + tile_height * 0.5f;
    const float radius_px = blast.radius_tiles * tile_px;
    sw.radius = blast.progress * eff.shockwave_speed * radius_px;
    sw.thickness = eff.shockwave_thickness * tile_px;
    if( blast.circular_shockwave ) {
        sw.shape = shockwave_state::sw_shape::disc;
    } else {
        sw.shape = blast.shock_shape;
        const point t_scr = player_to_screen( blast.shock_target.xy() );
        const float ax = static_cast<float>( t_scr.x ) - static_cast<float>( c_scr.x );
        const float ay = static_cast<float>( t_scr.y ) - static_cast<float>( c_scr.y );
        const float alen = std::sqrt( ax * ax + ay * ay );
        if( alen > 1e-3f ) {
            sw.axis_x = ax / alen;
            sw.axis_y = ay / alen;
        }
        sw.half_angle = blast.shock_half_angle;
        if( sw.shape == shockwave_state::sw_shape::line ) {
            sw.half_width = std::max( sw.thickness, tile_px * 1.5f );
        }
    }
    const float t = blast.end_progress > 0.0f ?
                    std::clamp( blast.progress / blast.end_progress, 0.0f, 1.0f ) : 1.0f;
    constexpr float attack = 0.12f;
    constexpr float release = 0.45f;
    const float rise = std::clamp( t / attack, 0.0f, 1.0f );
    float fall = std::clamp( ( 1.0f - t ) / release, 0.0f, 1.0f );
    fall *= fall;
    sw.strength = eff.shockwave_strength * tile_px * rise * fall;
    return sw.strength > 0.0f ? std::optional<shockwave_state>( sw ) : std::nullopt;
}

void cata_tiles::draw_explosion_radial_tiles( const active_explosion_light &blast,
        const explosion_light &eff )
{
    for( const auto &pr : blast.radial ) {
        const uint32_t tile_seed =
            static_cast<uint32_t>( pr.first.x() ) * 73856093U ^
            static_cast<uint32_t>( pr.first.y() ) * 19349663U;
        const uint32_t frame_q = static_cast<uint32_t>( blast.progress * 32.0f );
        const uint32_t frame_seed = tile_seed ^ ( frame_q * 83492791U );
        const explosion_light_sample s =
            eff.sample( pr.second, blast.progress, tile_seed, frame_seed, blast.radius_tiles );
        if( s.a == 0 ) {
            continue;
        }
        const point scr = player_to_screen( pr.first.xy() );
        const SDL_Rect draw_rect{ scr.x, scr.y, tile_width, tile_height };
        if( render25d::capture_is_active() ) {
            render25d::capture_overlay_rect( draw_rect, SDL_Color{ s.r, s.g, s.b, s.a } );
        } else {
            geometry->rect( renderer, draw_rect, SDL_Color{ s.r, s.g, s.b, s.a } );
        }
    }
}

void cata_tiles::draw_explosion_light_frame( int view_z )
{
    if( m_explosion_lights.empty() ) {
        clear_shockwaves();
        return;
    }
    std::vector<shockwave_state> shockwaves;
    const float tile_px = ( tile_width + tile_height ) * 0.5f;

    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    for( const active_explosion_light &blast : m_explosion_lights ) {
        if( blast.center.z() != view_z ) {
            continue;
        }
        const explosion_light_str_id &eff_id =
            blast.effect.is_empty() ? explosion_lights::default_blast : blast.effect;
        if( !eff_id.is_valid() ) {
            continue;
        }
        const explosion_light &eff = *eff_id;
        if( std::optional<shockwave_state> sw = build_explosion_shockwave( blast, eff, tile_px ) ) {
            shockwaves.push_back( *sw );
        }
        draw_explosion_radial_tiles( blast, eff );
    }
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );

    constexpr size_t max_shockwaves = 6;
    if( shockwaves.size() > max_shockwaves ) {
        std::partial_sort( shockwaves.begin(), shockwaves.begin() + max_shockwaves,
        shockwaves.end(), []( const shockwave_state & a, const shockwave_state & b ) {
            return a.strength > b.strength;
        } );
        shockwaves.resize( max_shockwaves );
    }
    set_shockwaves( std::move( shockwaves ) );
}

void cata_tiles::draw_bullet_frame()
{
    for( size_t i = 0; i < bul_pos.size(); ++i ) {
        draw_from_id_string( bul_id[i], TILE_CATEGORY::BULLET, empty_string, bul_pos[i], 0,
                             bul_rotation[i], lit_level::LIT, false );
    }
}

void cata_tiles::draw_bullet_anim_frame( int view_z )
{
    for( const active_bullet_anim &anim : m_bullet_anims ) {
        if( anim.start_delay_ms > 0.0f ) {
            continue;
        }
        if( anim.as_line ) {
            for( size_t i = 0; i < anim.points.size(); ++i ) {
                if( anim.points[i].z() != view_z ) {
                    continue;
                }
                draw_from_id_string( anim.sprites[i], TILE_CATEGORY::BULLET, empty_string,
                                     anim.points[i], 0, anim.rotations[i], lit_level::LIT, false );
            }
        } else {
            const size_t idx = std::min( static_cast<size_t>( anim.head ),
                                         anim.points.size() - 1 );
            if( anim.points[idx].z() != view_z ) {
                continue;
            }
            draw_from_id_string( anim.sprites[idx], TILE_CATEGORY::BULLET, empty_string,
                                 anim.points[idx], 0, anim.rotations[idx], lit_level::LIT, false );
        }
    }
}

void cata_tiles_effects::void_bullet_anim()
{
    for( const active_bullet_anim &a : m_bullet_anims ) {
        m_handle_index.erase( a.handle );
    }
    m_bullet_anims.clear();
    m_bullet_anim_last_ms.reset();
}

void cata_tiles::draw_hit_frame()
{
    if( active_snapshot_ == nullptr ) {
        return;
    }
    const std::string hit_overlay = "animation_hit";
    for( const hit_animation &hit : hit_animations ) {
        const std::optional<tripoint_bub_ms> live_pos =
            active_snapshot_->find_creature_pos_by_id( hit.creature_stable_id );
        const tripoint_bub_ms draw_pos =
            live_pos ? *live_pos : active_snapshot_->header.bub_pos( hit.fallback_abs_pos );
        if( !active_snapshot_->header.in_bubble( draw_pos ) ) {
            continue;
        }
        draw_from_id_string( hit_overlay, draw_pos, 0, 0, lit_level::LIT, false );
    }
}

void cata_tiles::draw_line()
{
    if( line_trajectory.empty() ) {
        return;
    }
    static std::string line_overlay = "animation_line";
    const bool line_visible = !is_target_line ||
                              ( active_snapshot_ != nullptr && active_snapshot_->header.line_pos_seen );
    if( line_visible ) {
        for( auto it = line_trajectory.begin(); it != line_trajectory.end() - 1; ++it ) {
            draw_from_id_string( line_overlay, *it, 0, 0, lit_level::LIT, false );
        }
    }
    draw_from_id_string( line_endpoint_id, line_trajectory.back(), 0, 0, lit_level::LIT, false );
}

void cata_tiles::draw_cursor()
{
    for( const tripoint_bub_ms &p : cursors ) {
        draw_from_id_string( "cursor", p, 0, 0, lit_level::LIT, false );
        draw_subtile_cursor_marker( p );
    }
}

void cata_tiles::draw_highlight()
{
    for( const tripoint_bub_ms &p : highlights ) {
        draw_from_id_string( "highlight", p, 0, 0, lit_level::LIT, false );
    }
}

void cata_tiles::draw_weather_frame()
{
    for( auto &vdrop : anim_weather.vdrops ) {
        point p( vdrop.first, vdrop.second );
        if( !is_isometric() ) {
            const std::optional<point> temp = tile_to_player( p );
            if( !temp.has_value() ) {
                continue;
            }
            p = temp.value();
        }
        const tripoint_bub_ms pos( point_bub_ms( p ), 0 );
        draw_from_id_string( weather_name, TILE_CATEGORY::WEATHER, empty_string, pos, 0, 0,
                             lit_level::LIT, nv_goggles_activated );
    }
}

void cata_tiles::draw_sct_frame( std::multimap<point, formatted_text> &overlay_strings )
{
    if( active_snapshot_ == nullptr ) {
        return;
    }
    const bool use_font = get_option<bool>( "ANIMATION_SCT_USE_FONT" );
    const tripoint_bub_ms player_pos = active_snapshot_->header.observer_pos;

    for( const scrollingcombattext::cSCT &sct : SCT.vSCT ) {
        const point iD( sct.getPosX(), sct.getPosY() );
        const int full_text_length = utf8_width( sct.getText() );
        point iOffset;
        for( int j = 0; j < 2; ++j ) {
            std::string sText = sct.getText( ( j == 0 ) ? "first" : "second" );
            const int FG = msgtype_to_tilecolor( sct.getMsgType( ( j == 0 ) ? "first" : "second" ),
                                                 sct.getStep() >= scrollingcombattext::iMaxSteps / 2 );
            if( use_font ) {
                const direction dir = sct.getDirection();
                const int direction_offset = ( -displace_XY( dir ).x + 1 ) * full_text_length / 2;
                overlay_strings.emplace( player_to_screen( iD + point_bub_ms( direction_offset, 0 ) ),
                                         formatted_text( sText, FG, dir ) );
                continue;
            }
            for( char &it : sText ) {
                const std::string generic_id = get_ascii_tile_id( it, FG, -1 );
                if( tileset_ptr->find_tile_type( generic_id ) ) {
                    draw_from_id_string( generic_id, TILE_CATEGORY::NONE, empty_string,
                                         iD + tripoint_bub_ms( point_bub_ms( iOffset ), player_pos.z() ),
                                         0, 0, lit_level::LIT, false );
                }
                if( is_isometric() ) {
                    iOffset.y++;
                }
                iOffset.x++;
            }
        }
    }
}

void cata_tiles::draw_zones_frame()
{
    if( active_snapshot_ == nullptr ) {
        return;
    }
    const tripoint_bub_ms player_pos = active_snapshot_->header.observer_pos;
    for( int iY = zone_start.y(); iY <= zone_end.y(); ++iY ) {
        for( int iX = zone_start.x(); iX <= zone_end.x(); ++iX ) {
            draw_from_id_string( "highlight", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( iX, iY, player_pos.z() ) + zone_offset.xy(),
                                 0, 0, lit_level::LIT, false );
        }
    }
}

void cata_tiles::draw_async_anim()
{
    for( const auto &anim : async_anim_layer ) {
        if( find_tile_looks_like( anim.second, TILE_CATEGORY::NONE, "" ) ) {
            draw_from_id_string( anim.second, anim.first, 0, 0, lit_level::LIT, nv_goggles_activated );
        }
    }
}

void cata_tiles::draw_footsteps_frame( const tripoint_bub_ms &center )
{
    static const std::string id_footstep = "footstep";
    static const std::string id_footstep_above = "footstep_above";
    static const std::string id_footstep_below = "footstep_below";
    if( active_snapshot_ == nullptr || active_snapshot_->footstep_markers.empty() ) {
        return;
    }
    const tile_type *tl_above = tileset_ptr->find_tile_type( id_footstep_above );
    const tile_type *tl_below = tileset_ptr->find_tile_type( id_footstep_below );
    for( const tripoint_bub_ms &pos : active_snapshot_->footstep_markers ) {
        if( pos.z() > center.z() && tl_above ) {
            draw_from_id_string( id_footstep_above, pos, 0, 0, lit_level::LIT, false );
        } else if( pos.z() < center.z() && tl_below ) {
            draw_from_id_string( id_footstep_below, pos, 0, 0, lit_level::LIT, false );
        } else {
            draw_from_id_string( id_footstep, pos, 0, 0, lit_level::LIT, false );
        }
    }
}

#endif // TILES
