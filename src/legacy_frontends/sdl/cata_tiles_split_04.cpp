#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_split_internal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/sdl/tile_lookup.h"

point cata_tiles::get_window_base_tile_counts(
    const point &size, const point &tile_size, const bool iso )
{
    if( iso ) {
        const int columns = divide_round_up( size.x * 2, tile_size.x ) + 1;
        const int rows = divide_round_up( size.y * 4, tile_size.x ) + 1;
        return point( columns, rows );
    }
    const int columns = divide_round_up( size.x, tile_size.x );
    const int rows = divide_round_up( size.y, tile_size.y );
    return point( columns, rows );
}

point cata_tiles::get_window_base_tile_counts( const point &size ) const
{
    return get_window_base_tile_counts(
               size, point( tile_width, tile_height ), is_isometric() );
}

half_open_rectangle<point> cata_tiles::get_window_any_tile_range(
    const point &size, const int z ) const
{
    if( is_isometric() ) {
        const int z_height = zlevel_height * z;
        const int col_beg = divide_round_down( ( tile_width - max_tile_extent.p_max.x ) * 2,
                                               tile_width );
        const int col_end = divide_round_up( ( size.x - max_tile_extent.p_min.x ) * 2,
                                             tile_width ) + 1;
        const int row_beg = divide_round_down( ( z_height + tile_height
                                               - max_tile_extent.p_max.y ) * 4,
                                               tile_width );
        const int row_end = divide_round_up( ( size.y + z_height
                                               - max_tile_extent.p_min.y + tile_height ) * 4,
                                             tile_width ) - 1;
        return { { col_beg, row_beg }, { col_end, row_end } };
    }
    const int col_beg = divide_round_down( tile_width - max_tile_extent.p_max.x, tile_width );
    const int col_end = divide_round_up( size.x - max_tile_extent.p_min.x, tile_width );
    const int row_beg = divide_round_down( tile_height - max_tile_extent.p_max.y, tile_height );
    const int row_end = divide_round_up( size.y - max_tile_extent.p_min.y, tile_height );
    return { { col_beg, row_beg }, { col_end, row_end } };
}

half_open_rectangle<point> cata_tiles::get_window_full_base_tile_range( const point &size ) const
{
    if( is_isometric() ) {
        const int columns = divide_round_down( size.x * 2, tile_width ) - 1;
        const int rows = divide_round_down( size.y * 4, tile_width ) - 1;
        //NOLINTNEXTLINE(cata-use-named-point-constants): screen 'NSWE' are not map NSWE
        return { { 1, 1 }, { columns + 1, rows + 1 } };
    }
    const int columns = divide_round_down( size.x, tile_width );
    const int rows = divide_round_down( size.y, tile_height );
    return { point::zero, { columns, rows } };
}

std::optional<point_bub_ms> cata_tiles::tile_to_player(
    const point &colrow, const point_bub_ms &o, const point &base_tile_cnt,
    const bool iso )
{
    if( iso ) {
        if( modulo( colrow.y - base_tile_cnt.y / 2, 2 )
            != modulo( colrow.x - base_tile_cnt.x / 2, 2 ) ) {
            return std::nullopt;
        }
        return o + point_rel_ms {
            divide_round_down( colrow.x - colrow.y - base_tile_cnt.x / 2
            + base_tile_cnt.y / 2, 2 ),
            divide_round_down( colrow.y + colrow.x - base_tile_cnt.y / 2
            - base_tile_cnt.x / 2, 2 ),
        };
    }
    return point_rel_ms( colrow ) + o;
}

std::optional<point> cata_tiles::tile_to_player( const point &colrow ) const
{
    std::optional<point_bub_ms> ret = tile_to_player(
                                          colrow, point_bub_ms( o ),
                                          point( screentile_width, screentile_height ), is_isometric() );
    if( ret.has_value() ) {
        return ret.value().raw();
    }
    return std::nullopt;
}

point cata_tiles::player_to_tile( const point_bub_ms &pos ) const
{
    if( is_isometric() ) {
        const int col = pos.y() + pos.x() + screentile_width / 2 - o.y - o.x;
        const int row = pos.y() - pos.x() + screentile_height / 2 - o.y + o.x;
        return { col, row };
    }
    return pos.raw() - o;
}

effect_handle cata_tiles::start_creature_move_anim( const tripoint_abs_ms &from_abs,
        const tripoint_abs_ms &to_abs, bool is_player )
{
    if( !get_option<bool>( "CREATURE_MOVE_ANIM" ) ) {
        return 0;
    }
    if( is_player && !get_option<bool>( "PLAYER_MOVE_ANIM" ) ) {
        return 0;
    }
    const tripoint_rel_ms d = from_abs - to_abs;
    if( d.x() == 0 && d.y() == 0 && d.z() == 0 ) {
        return 0;
    }
    if( d.z() != 0 || std::abs( d.x() ) > 1 || std::abs( d.y() ) > 1 ) {
        m_creature_anims.erase( to_abs );
        return 0;
    }

    const float total_ms = std::max( 1, get_option<int>( "CREATURE_MOVE_ANIM_TIME" ) );
    creature_move_anim anim;
    anim.delta_tiles = point( d.x(), d.y() );
    anim.progress = 0.0f;
    anim.per_ms = 1.0f / total_ms;
    const std::string curve_opt = get_option<std::string>( "CREATURE_MOVE_ANIM_CURVE" );
    if( curve_opt == "parabola" ) {
        anim.curve = move_anim_curve::parabola;
    } else if( curve_opt == "leap" ) {
        anim.curve = move_anim_curve::leap;
    } else {
        anim.curve = move_anim_curve::smooth;
    }
    if( auto old = m_creature_anims.find( to_abs ); old != m_creature_anims.end() ) {
        m_handle_index.erase( old->second.handle );
    }
    m_creature_anims[to_abs] = anim;
    const effect_handle h = alloc_handle( effect_kind::creature_move );
    m_creature_anims[to_abs].handle = h;
    return h;
}

void cata_tiles::advance_creature_move_anims()
{
    if( m_creature_anims.empty() && m_creature_hit_anims.empty() &&
        m_creature_attack_anims.empty() ) {
        m_creature_anim_last_ms.reset();
        return;
    }
    const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now().time_since_epoch() ).count();
    if( !m_creature_anim_last_ms ) {
        m_creature_anim_last_ms = now_ms;
        return;
    }
    const int64_t dt_raw = now_ms - *m_creature_anim_last_ms;
    m_creature_anim_last_ms = now_ms;
    if( dt_raw <= 0 ) {
        return;
    }
    constexpr int64_t max_step_ms = 1000 / 15;
    const int64_t dt = std::min( dt_raw, max_step_ms );
    map &here = get_map();
    auto advance_map = [&]( auto & anim_map ) {
        for( auto it = anim_map.begin(); it != anim_map.end(); ) {
            it->second.progress += it->second.per_ms * static_cast<float>( dt );
            bool erase_this = it->second.progress >= 1.0f;
            if( !erase_this && !here.inbounds( here.get_bub( it->first ) ) ) {
                erase_this = true;
            }
            if( erase_this ) {
                m_handle_index.erase( it->second.handle );
                it = anim_map.erase( it );
            } else {
                ++it;
            }
        }
    };
    advance_map( m_creature_anims );
    advance_map( m_creature_hit_anims );
    advance_map( m_creature_attack_anims );
}

effect_handle cata_tiles::start_creature_hit_anim( const tripoint_abs_ms &pos_abs,
        float damage_fraction, const point &dir_tiles, bool is_player )
{
    if( !get_option<bool>( "CREATURE_HIT_ANIM" ) ) {
        return 0;
    }
    if( is_player && !get_option<bool>( "PLAYER_HIT_ANIM" ) ) {
        return 0;
    }
    const float total_ms = std::max( 1, get_option<int>( "CREATURE_HIT_ANIM_TIME" ) );
    creature_hit_anim anim;
    anim.progress = 0.0f;
    anim.per_ms = 1.0f / total_ms;
    const float frac = std::clamp( damage_fraction, 0.0f, 1.0f );
    anim.magnitude_tiles = 0.1f + 0.4f * frac;
    const bool want_knockback = get_option<std::string>( "CREATURE_HIT_ANIM_CURVE" ) == "knockback";
    anim.dir_tiles = want_knockback ? dir_tiles : point::zero;
    if( auto old = m_creature_hit_anims.find( pos_abs ); old != m_creature_hit_anims.end() ) {
        m_handle_index.erase( old->second.handle );
    }
    m_creature_hit_anims[pos_abs] = anim;
    const effect_handle h = alloc_handle( effect_kind::creature_hit );
    m_creature_hit_anims[pos_abs].handle = h;
    return h;
}

effect_handle cata_tiles::start_creature_attack_anim( const tripoint_abs_ms &pos_abs,
        const point &dir_tiles, bool is_player )
{
    if( !get_option<bool>( "CREATURE_ATTACK_ANIM" ) ) {
        return 0;
    }
    if( is_player && !get_option<bool>( "PLAYER_ATTACK_ANIM" ) ) {
        return 0;
    }
    if( dir_tiles.x == 0 && dir_tiles.y == 0 ) {
        return 0;
    }
    const float total_ms = std::max( 1, get_option<int>( "CREATURE_ATTACK_ANIM_TIME" ) );
    creature_attack_anim anim;
    anim.progress = 0.0f;
    anim.per_ms = 1.0f / total_ms;
    anim.dist_tiles = 0.5f;
    anim.dir_tiles = dir_tiles;
    if( auto old = m_creature_attack_anims.find( pos_abs ); old != m_creature_attack_anims.end() ) {
        m_handle_index.erase( old->second.handle );
    }
    m_creature_attack_anims[pos_abs] = anim;
    const effect_handle h = alloc_handle( effect_kind::creature_attack );
    m_creature_attack_anims[pos_abs].handle = h;
    return h;
}

point cata_tiles::player_to_screen( const point_bub_ms &pos ) const
{
    const point colrow = player_to_tile( pos );
    if( is_isometric() ) {
        return m_entity_draw_offset + op + point{
            divide_round_down( ( colrow.x - 1 ) * tile_width, 2 ),
            divide_round_down( ( colrow.y + 1 ) * tile_width, 4 ) - tile_height,
        };
    }
    return m_entity_draw_offset + op + point{ colrow.x * tile_width, colrow.y * tile_height };
}

void cata_tiles::ensure_tint_mask_texture( const int w, const int h )
{
    if( tint_mask_tex && tint_mask_w >= w && tint_mask_h >= h ) {
        return;
    }
    const int alloc_w = std::max( w, tint_mask_w );
    const int alloc_h = std::max( h, tint_mask_h );
    DebugLog( D_INFO, DC_ALL ) << "tint mask reallocation: " << tint_mask_w << "x" << tint_mask_h
                               << " -> " << alloc_w << "x" << alloc_h;
    tint_mask_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_TARGET, alloc_w, alloc_h );
    SetTextureBlendMode( tint_mask_tex, SDL_BLENDMODE_BLEND );
    tint_mask_w = alloc_w;
    tint_mask_h = alloc_h;
}

point_bub_ms cata_tiles::screen_to_player(
    const point &scr_pos, const point &tile_size,
    const point &win_size, const point_bub_ms &center,
    const bool iso )
{
    if( tile_size.x == 0 || tile_size.y == 0 ) {
        debugmsg( "tile_size is 0 in screen_to_player" );
        return center;
    }
    const point base_tile = get_window_base_tile_counts( win_size, tile_size, iso );
    if( !iso ) {
        return tile_to_player( point( divide_round_down( scr_pos.x, tile_size.x ),
                                      divide_round_down( scr_pos.y, tile_size.y ) ),
                               center - point_rel_ms( win_size.x / tile_size.x / 2,
                                       win_size.y / tile_size.y / 2 ),
                               base_tile, iso ).value();
    }
    const point colrow( divide_round_down( scr_pos.x * 2, tile_size.x ) + 1,
                        divide_round_down( scr_pos.y * 4, tile_size.x ) + 1 );
    const std::optional<point_bub_ms> player_1 = tile_to_player( colrow, center, base_tile, iso );
    //NOLINTNEXTLINE(cata-use-named-point-constants): screen 'NSWE' are not map NSWE
    const std::optional<point_bub_ms> player_2 = tile_to_player( colrow + point( 1, 0 ), center,
            base_tile, iso );
    if( player_1.has_value() ) {
        const point pos_in_cell = scr_pos - point(
                                      divide_round_down( colrow.x * tile_size.x, 2 ),
                                      divide_round_down( ( colrow.y - 1 ) * tile_size.x, 4 ) );
        return pos_in_cell.y * 2 <= -pos_in_cell.x
               ? player_1.value() + point_rel_ms( 0, -1 ) : player_1.value();
    }
    const point pos_in_cell = scr_pos - point(
                                  divide_round_down( ( colrow.x - 1 ) * tile_size.x, 2 ),
                                  divide_round_down( ( colrow.y - 1 ) * tile_size.x, 4 ) );
    return pos_in_cell.y * 2 <= pos_in_cell.x
           ? player_2.value() + point_rel_ms( 0, -1 ) : player_2.value() + point_rel_ms( -1, -1 );
}

bool cata_tiles::draw_from_id_string( const std::string &id, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles )
{
    int nullint = 0;
    return cata_tiles::draw_from_id_string( id, TILE_CATEGORY::NONE, empty_string, pos, subtile,
                                            rota, ll, apply_night_vision_goggles, nullint, 0 );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles )
{
    int nullint = 0;
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, nullint, 0 );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d,
                                      int intensity )
{
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, height_3d, intensity,
                                            "", point() );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d )
{
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, height_3d, 0, "",
                                            point() );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d,
                                      int intensity_level, const std::string &variant )
{
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, height_3d,
                                            intensity_level, variant, point() );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d,
                                      int intensity_level, const std::string &variant,
                                      const point &offset )
{
    restore_on_out_of_scope<std::optional<color_grading_mask>> restore_mask( pending_color_grading_ );
    restore_on_out_of_scope<bool> restore_frozen( pending_frozen_fallback_ );
    if( category == TILE_CATEGORY::TERRAIN ) {
        const ter_str_id type( id );
        pending_color_grading_ = type.is_valid() ? type->color_grading : std::nullopt;
        pending_frozen_fallback_ = false;
    } else if( category == TILE_CATEGORY::FURNITURE ) {
        const furn_str_id type( id );
        pending_color_grading_ = type.is_valid() ? type->color_grading : std::nullopt;
        pending_frozen_fallback_ = false;
    }
    return cata_tiles::draw_from_id_string_internal( id, category, subcategory, pos, subtile, rota,
            ll, -1, apply_night_vision_goggles, height_3d, intensity_level, variant, offset );
}

bool cata_tiles::draw_from_id_string_internal( const std::string &id, const tripoint_bub_ms &pos,
        int subtile, int rota, lit_level ll, int retract, bool apply_night_vision_goggles,
        int &height_3d )
{
    return cata_tiles::draw_from_id_string_internal( id, TILE_CATEGORY::NONE, empty_string, pos,
            subtile, rota, ll, retract, apply_night_vision_goggles, height_3d, 0, "", point() );
}

std::optional<tile_lookup_res>
cata_tiles::find_tile_with_season( const std::string &id ) const
{
    const season_type season = season_of_year( calendar::turn );
    return tileset_ptr->find_tile_type_by_season( id, season );
}

std::string cata_tiles::find_bullet_sprite_id( const std::string &id, TILE_CATEGORY category )
{
    std::optional<tile_lookup_res> res = find_tile_looks_like( id, category, "" );
    return res ? res->id() : std::string{};
}

std::optional<tile_lookup_res>
cata_tiles::find_tile_looks_like( const std::string &id, TILE_CATEGORY category,
                                  const std::string &variant,
                                  const int looks_like_jumps_limit ) const
{
    if( lookup_frame_ ) {
        return lookup_frame_->find( id, category, variant, looks_like_jumps_limit );
    }
    tile_lookup_frame query( tileset_ptr, season_of_year( calendar::turn ), false,
                             foliage_season_of_year( calendar::turn ) );
    return query.find( id, category, variant, looks_like_jumps_limit );
}

bool cata_tiles::find_overlay_looks_like( const bool male, const std::string &overlay,
        const std::string &variant, std::string &draw_id )
{
    std::string looks_like;
    std::string over_type;
    if( string_starts_with( overlay, "worn_" ) ) {
        looks_like = overlay.substr( 5 );
        over_type = "worn_";
    } else if( string_starts_with( overlay, "wielded_" ) ) {
        looks_like = overlay.substr( 8 );
        over_type = "wielded_";
    } else {
        looks_like = overlay;
    }

    for( int i = 0; i < 2; ++i ) {
        draw_id.clear();
        str_append( draw_id,
                    ( male ? "overlay_male_" : "overlay_female_" ), over_type, looks_like, "_var_",
                    variant );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            return true;
        }
        draw_id.clear();
        str_append( draw_id, "overlay_", over_type, looks_like, "_var_", variant );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            return true;
        }
        if( string_starts_with( looks_like, "mutation_active_" ) ) {
            looks_like = "mutation_" + looks_like.substr( 16 );
            continue;
        }
        break;
    }
    for( int cnt = 0; cnt < 10 && !looks_like.empty(); cnt++ ) {
        draw_id.clear();
        str_append( draw_id,
                    ( male ? "overlay_male_" : "overlay_female_" ), over_type, looks_like );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            return true;
        }
        draw_id.clear();
        str_append( draw_id, "overlay_", over_type, looks_like );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            return true;
        }
        if( string_starts_with( looks_like, "mutation_active_" ) ) {
            looks_like = "mutation_" + looks_like.substr( 16 );
            continue;
        }
        if( !item::type_is_defined( itype_id( looks_like ) ) ) {
            break;
        }
        const itype *new_it = item::find_type( itype_id( looks_like ) );
        looks_like = new_it->looks_like.str();
    }
    return false;
}

void cata_tiles::set_disable_occlusion( const bool val )
{
    disable_occlusion = val;
}

#endif // TILES
