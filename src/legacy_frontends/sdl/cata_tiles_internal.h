#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_INTERNAL_H

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/submap.h"
#include "domains/systems/units_utility.h"
#include "domains/worldgen/mod_tileset.h"
#include "domains/worldgen/overmap_structures.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/pixel_minimap.h"
#include "legacy_frontends/sdl/screen_shake.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/tile_layer_view.h"
#include "legacy_frontends/sdl/tile_tint.h"
#include "legacy_frontends/sdl/view_snapshot.h"

struct cata_tiles::tinted_tile_scratch {
    tripoint_bub_ms position;
    sprite_screen_bounds bounds;
    small_literal_vector<tint_sprite_record, 4> sprites;
    tile_tint color;
};

struct cata_tiles::row_sprite_entry {
    tile_render_info *tile = nullptr;
    tinted_tile_scratch *tint = nullptr;
    unsigned sparse_layers = 0;
};

struct cata_tiles::sim_viewport_proj {
    point o;
    point op;
    int tile_width = 0;
    int tile_height = 0;
    int screentile_width = 0;
    int screentile_height = 0;
    int zlevel_height = 0;
    bool iso = false;
    half_open_rectangle<point> max_tile_extent;

    half_open_rectangle<point> any_tile_range( const point &size, const int z ) const {
        if( iso ) {
            const int z_height = zlevel_height * z;
            const int col_beg = divide_round_down( ( tile_width - max_tile_extent.p_max.x ) * 2,
                                                   tile_width );
            const int col_end = divide_round_up( ( size.x - max_tile_extent.p_min.x ) * 2,
                                                 tile_width ) + 1;
            const int row_beg = divide_round_down( ( z_height + tile_height
                                                   - max_tile_extent.p_max.y ) * 4, tile_width );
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

    std::optional<point> tile_to_player( const point &colrow ) const {
        const std::optional<point_bub_ms> ret = cata_tiles::tile_to_player(
                colrow, point_bub_ms( o ), point( screentile_width, screentile_height ), iso );
        return ret.has_value() ? std::optional<point>( ret->raw() ) : std::nullopt;
    }

    point player_to_screen( const point_bub_ms &pos ) const {
        const point colrow = iso
                             ? point( pos.y() + pos.x() + screentile_width / 2 - o.y - o.x,
                                      pos.y() - pos.x() + screentile_height / 2 - o.y + o.x )
                             : pos.raw() - o;
        if( iso ) {
            return op + point{
                divide_round_down( ( colrow.x - 1 ) * tile_width, 2 ),
                divide_round_down( ( colrow.y + 1 ) * tile_width, 4 ) - tile_height,
            };
        }
        return op + point{ colrow.x * tile_width, colrow.y * tile_height };
    }
};

inline const itype_id itype_corpse( "corpse" );
inline const trap_str_id tr_unfinished_construction( "tr_unfinished_construction" );
inline const vpart_location_id vpart_location_structure( "structure" );

inline const std::string ITEM_HIGHLIGHT( "highlight_item" );
inline const std::string ZOMBIE_REVIVAL_INDICATOR( "zombie_revival_indicator" );
inline const std::string empty_string;

inline const std::array<std::string, 17> TILE_CATEGORY_IDS = {{
        "",
        "vehicle_part",
        "terrain",
        "item",
        "furniture",
        "trap",
        "field",
        "lighting",
        "monster",
        "bullet",
        "hit_entity",
        "weather",
        "overmap_terrain",
        "overmap_vision_level",
        "overmap_weather",
        "map_extra",
        "overmap_note",
    }
};

static_assert( TILE_CATEGORY_IDS.size() == static_cast<size_t>( TILE_CATEGORY::last ),
               "TILE_CATEGORY_IDS must match list of TILE_CATEGORY values" );

inline std::string get_ascii_tile_id( const uint32_t sym, const int FG, const int BG )
{
    return std::string( { 'A', 'S', 'C', 'I', 'I', '_', static_cast<char>( sym ),
                          static_cast<char>( FG ), static_cast<char>( BG )
                        } );
}

inline pixel_minimap_mode pixel_minimap_mode_from_string( const std::string &mode )
{
    if( mode == "solid" ) {
        return pixel_minimap_mode::solid;
    } else if( mode == "squares" ) {
        return pixel_minimap_mode::squares;
    } else if( mode == "dots" ) {
        return pixel_minimap_mode::dots;
    }
    debugmsg( "Unsupported pixel minimap mode \"" + mode + "\"." );
    return pixel_minimap_mode::solid;
}

inline int simple_point_hash( const point &p )
{
    return p.x + p.y * 65536;
}

inline int msgtype_to_tilecolor( const game_message_type type, const bool bOldMsg )
{
    const int iBold = bOldMsg ? 0 : 8;
    switch( type ) {
        case m_good:
            return iBold + catacurses::green;
        case m_bad:
            return iBold + catacurses::red;
        case m_mixed:
        case m_headshot:
            return iBold + catacurses::magenta;
        case m_neutral:
            return iBold + catacurses::white;
        case m_warning:
        case m_critical:
            return iBold + catacurses::yellow;
        case m_info:
        case m_grazing:
            return iBold + catacurses::blue;
        default:
            break;
    }
    return -1;
}

inline bool tint_overlay_disabled()
{
    static const bool disabled = std::getenv( "CATA_DISABLE_TINT_OVERLAY" ) != nullptr;
    return disabled || !get_option<bool>( "COLORED_LIGHTING" );
}

[[noreturn]] inline void abort_lit_frame()
{
    display_buffer_scope_signal_recovery_required();
    throw std::runtime_error(
        "cata_tiles::begin_smooth_lighting: variant_pass left renderer in undefined shader-state bind" );
}

inline float move_anim_eased( cata_tiles::move_anim_curve curve, float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    switch( curve ) {
        case cata_tiles::move_anim_curve::smooth:
        case cata_tiles::move_anim_curve::parabola:
            return t * t * ( 3.0f - 2.0f * t );
        case cata_tiles::move_anim_curve::leap: {
            constexpr float s = 0.6f;
            return t * t * ( ( s + 1.0f ) * t - s );
        }
    }
    return t;
}

inline float move_anim_hop( cata_tiles::move_anim_curve curve, float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    switch( curve ) {
        case cata_tiles::move_anim_curve::smooth:
            return 0.0f;
        case cata_tiles::move_anim_curve::parabola:
            return 4.0f * t * ( 1.0f - t );
        case cata_tiles::move_anim_curve::leap: {
            constexpr float rise_end = 0.22f;
            constexpr float fall_start = 0.78f;
            if( t < rise_end ) {
                const float s = t / rise_end;
                return s * ( 2.0f - s );
            }
            if( t < fall_start ) {
                return 1.0f;
            }
            const float s = ( t - fall_start ) / ( 1.0f - fall_start );
            return 1.0f - s * s;
        }
    }
    return 0.0f;
}

inline float hit_anim_bounce( float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    constexpr float rise_end = 0.35f;
    if( t < rise_end ) {
        const float s = t / rise_end;
        return s * ( 2.0f - s );
    }
    const float s = ( t - rise_end ) / ( 1.0f - rise_end );
    return 1.0f - s * s;
}

inline float lunge_out_and_back( float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    constexpr float out_end = 0.3f;
    if( t < out_end ) {
        const float s = t / out_end;
        return s * ( 2.0f - s );
    }
    const float s = ( t - out_end ) / ( 1.0f - out_end );
    return 1.0f - s * s * ( 3.0f - 2.0f * s );
}

std::map<tripoint_bub_ms, int> display_npc_attack_potential();

namespace cata_tiles_frame_diag
{
inline bool enabled()
{
    static const bool on = std::getenv( "CCB_FRAME_PROFILE" ) != nullptr;
    return on;
}
inline thread_local uint64_t relief_quads = 0;
inline thread_local uint64_t snow_quads = 0;
} // namespace cata_tiles_frame_diag

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_INTERNAL_H
