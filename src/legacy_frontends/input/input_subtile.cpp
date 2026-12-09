#include "legacy_frontends/input/input_context.h"

#include <optional>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"

#if defined(TILES)
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map.h"
#include "domains/systems/cached_options.h"
#include "game.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/sdltiles_split_internal.h"

std::optional<std::pair<tripoint_bub_ms, point>> input_context::get_subtile_coordinates(
            const catacurses::window &capture_win_, const point &offset, const bool center_cursor ) const
{
    ( void ) center_cursor;

    if( !coordinate_input_received ) {
        return std::nullopt;
    }

    const catacurses::window &capture_win =
        capture_win_ ? capture_win_ : game_windows( *g ).w_terrain;
    const window_dimensions dim = get_window_dimensions_for_input( capture_win );

    const point &win_min = dim.window_pos_pixel;
    const point &win_size = dim.window_size_pixel;
    const point win_max = win_min + win_size;

    const half_open_rectangle<point> win_bounds( win_min, win_max );
    if( !win_bounds.contains( coordinate ) ) {
        return std::nullopt;
    }

    const point screen_pos = coordinate - win_min;

    if( use_tiles && g && capture_win == game_windows( *g ).w_terrain ) {
        if( const std::optional<std::pair<tripoint_bub_ms, point>> sub_3d =
                sdltiles_3d::try_screen_to_subtile( coordinate ) ) {
            return sub_3d;
        }
    }

    const bool use_isometric = game_windows( *g ).w_overmap &&
                               capture_win == game_windows( *g ).w_overmap ? false : g->is_tileset_isometric();

    const std::pair<point_bub_ms, point> sub = cata_tiles::screen_to_player_subtile(
                screen_pos, dim.scaled_font_size, win_size,
                point_bub_ms( offset ), use_isometric );

    return std::make_pair( tripoint_bub_ms( sub.first, get_map().get_abs_sub().z() ), sub.second );
}
#else
std::optional<std::pair<tripoint_bub_ms, point>> input_context::get_subtile_coordinates(
            const catacurses::window &capture_win, const point &offset, const bool center_cursor ) const
{
    if( const std::optional<tripoint_bub_ms> p = get_coordinates( capture_win, offset,
            center_cursor ) ) {
        return std::make_pair( *p, point( 3, 3 ) );
    }
    return std::nullopt;
}
#endif
