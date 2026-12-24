#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "legacy_frontends/sdl/animation.h"
#include "legacy_frontends/sdl/animation_internal.h"
#include "avatar.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/sim_world.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "domains/worldgen/weather_type.h"
    #include "session/render_snapshot_types.h"
#endif

namespace
{

using sdl_anim_detail::relative_view_pos;

void draw_line_curses( game &g, const tripoint_bub_ms &center,
                       const std::vector<tripoint_bub_ms> &ret,
                       bool noreveal )
{
    avatar &player_character = get_avatar();
    map &here = get_map();
    drawsq_params params = drawsq_params().highlight( true ).center( center );
    creature_tracker &creatures = get_creature_tracker();
    for( const tripoint_bub_ms &p : ret ) {
        const Creature *critter = creatures.creature_at( p, true );
        const catacurses::window &w = game_windows( g ).w_terrain;
        if( critter && player_character.sees( here, *critter ) ) {
            creature_ui::draw( *critter, w, center, true );
        } else if( noreveal && !player_character.sees( here, p ) ) {
            const char sym = '?';
            const nc_color col = c_dark_gray;
            const int k = p.x() + getmaxx( w ) / 2 - center.x();
            const int j = p.y() + getmaxy( w ) / 2 - center.y();
            mvwputch( w, point( k, j ), col, sym );
        } else {
            map_draw_ui::drawsq( here, w, p, params );
        }
    }
}

void draw_line_curses( game &g, const std::vector<tripoint_bub_ms> &points )
{
    avatar &player_character = get_avatar();
    map &here = get_map();
    const catacurses::window &w_ter = game_windows( g ).w_terrain;
    for( const tripoint_bub_ms &p : points ) {
        map_draw_ui::drawsq( here, w_ter, p, drawsq_params().highlight( true ) );
    }

    const tripoint_rel_ms p = points.empty() ? tripoint_rel_ms { POSX, POSY, 0 } :
                              relative_view_pos( player_character, points.back() );
    mvwputch( w_ter, p.xy().raw(), c_white, 'X' );
}

void draw_weather_curses( const catacurses::window &win, const weather_printable &w )
{
    wattron( win, w.colGlyph );
    const std::string symbol = w.get_symbol();
    for( const auto &drop : w.vdrops ) {
        mvwprintw( win, point( drop.first, drop.second ), symbol );
    }
    wattroff( win, w.colGlyph );
}

void draw_sct_curses( const game &g )
{
    avatar &player_character = get_avatar();
    const tripoint_rel_ms off = relative_view_pos( player_character,
                                tripoint_bub_ms::zero );
    const catacurses::window &w_ter = game_windows( g ).w_terrain;

    for( const scrollingcombattext::cSCT &text : SCT.vSCT ) {
        const int dy = off.y() + text.getPosY();
        const int dx = off.x() + text.getPosX();

        if( !is_valid_in_w_terrain( { dx, dy } ) ) {
            continue;
        }

        const bool is_old = text.getStep() >= scrollingcombattext::iMaxSteps / 2;

        nc_color const col1 = msgtype_to_color( text.getMsgType( "first" ), is_old );
        nc_color const col2 = msgtype_to_color( text.getMsgType( "second" ), is_old );

        mvwprintz( w_ter, point( dx, dy ), col1, text.getText( "first" ) );
        wprintz( w_ter, col2, text.getText( "second" ) );
    }
}

void draw_zones_curses( const catacurses::window &w, const tripoint_bub_ms &start,
                        const tripoint_bub_ms &end,
                        const tripoint_rel_ms &offset )
{
    if( end.x() < start.x() || end.y() < start.y() || end.z() < start.z() ) {
        return;
    }

    nc_color const col = invert_color( c_light_green );

    wattron( w, col );
    mvwrectf( w, ( start - offset ).xy().raw(), '~', end.x() - start.x() + 1,
              end.y() - start.y() + 1 );
    wattroff( w, col );
}

} // namespace

#if defined(TILES)
void game::draw_line( const tripoint_bub_ms &p, const tripoint_bub_ms &center,
                      const std::vector<tripoint_bub_ms> &points, bool noreveal )
{
    const map &here = get_map();

    if( !sim_world().u.sees( here, p ) ) {
        return;
    }

    if( !use_tiles ) {
        draw_line_curses( *this, center, points, noreveal );
        return;
    }

    tilecontext->init_draw_line( p, points, "line_target", true );
}

void game::draw_line( const tripoint_bub_ms &p, const std::vector<tripoint_bub_ms> &points )
{
    draw_line_curses( *this, points );
    tilecontext->init_draw_line( p, points, "line_trail", false );
}

void game::draw_cursor( const tripoint_bub_ms &p, const std::optional<point> subtile ) const
{
    const tripoint_rel_ms rp = relative_view_pos( sim_world().u, p );
    mvwputch_inv( game_windows( *this ).w_terrain, rp.xy().raw(), c_light_green, 'X' );
    tilecontext->init_draw_cursor( p, subtile );
}
#else
void game::draw_line( const tripoint_bub_ms &p, const tripoint_bub_ms &center,
                      const std::vector<tripoint_bub_ms> &points, bool noreveal )
{
    const map &here = get_map();

    if( !sim_world().u.sees( here, p ) ) {
        return;
    }

    draw_line_curses( *this, center, points, noreveal );
}

void game::draw_line( const tripoint_bub_ms &/*p*/, const std::vector<tripoint_bub_ms> &points )
{
    draw_line_curses( *this, points );
}

void game::draw_cursor( const tripoint_bub_ms &p, const std::optional<point> ) const
{
    const tripoint_rel_ms rp = relative_view_pos( sim_world().u, p );
    mvwputch_inv( game_windows( *this ).w_terrain, rp.xy().raw(), c_light_green, 'X' );
}
#endif

void game::draw_cursor_unobscuring( const tripoint_bub_ms &p ) const
{
    const tripoint_rel_ms rp = relative_view_pos( sim_world().u, p );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;
    mvwputch_inv( w_ter, ( rp.xy() + point::north_east ).raw(), c_cyan, "↙" );
    mvwputch_inv( w_ter, ( rp.xy() + point::south_east ).raw(), c_cyan, "↖" );
    mvwputch_inv( w_ter, ( rp.xy() + point::north_west ).raw(), c_cyan, "↘" );
    mvwputch_inv( w_ter, ( rp.xy() + point::south_west ).raw(), c_cyan, "↗" );
#if defined(TILES)
    tilecontext->init_draw_cursor( p );
#endif
}

#if defined(TILES)
void game::draw_highlight( const tripoint_bub_ms &p )
{
    tilecontext->init_draw_highlight( p );
}

void game::draw_weather( const weather_printable &w ) const
{
    if( !use_tiles ) {
        draw_weather_curses( game_windows( *this ).w_terrain, w );
        return;
    }

    tilecontext->init_draw_weather( w, w.wtype->tiles_animation );
}

void game::draw_sct() const
{
    if( use_tiles ) {
        tilecontext->init_draw_sct();
    } else {
        draw_sct_curses( *this );
    }
}

void game::draw_zones( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                       const tripoint_rel_ms &offset ) const
{
    if( use_tiles ) {
        tilecontext->init_draw_zones( start, end, offset );
    } else {
        draw_zones_curses( game_windows( *this ).w_terrain, start, end, offset );
    }
}

void game::draw_async_anim( const tripoint_bub_ms &p, std::string_view tile_id,
                            const std::string &ncstr,
                            const nc_color &nccol )
{
    const map &here = get_map();

    if( test_mode || !get_option<bool>( "ANIMATIONS" ) || !sim_world().u.sees( here, p ) ) {
        return;
    }

    if( !use_tiles ) {
        if( !ncstr.empty() && !ccb::sim::session::on_sim_thread() ) {
            g->init_draw_async_anim_curses( p, ncstr, nccol );
        }
        return;
    }

    ccb::session::RenderVfxEvent ev;
    ev.kind = ccb::session::RenderVfxKind::async_anim_tile;
    ev.bub_pos = p;
    ev.text = std::string( tile_id );
    tilecontext->enqueue_vfx_event( std::move( ev ) );
    if( ccb::sim::session::on_sim_thread() ) {
        ccb::sim::session::request_viewport_invalidation_from_sim();
    } else {
        g->invalidate_main_ui_adaptor();
    }
}

void game::draw_radiation_override( const tripoint_bub_ms &p, const int rad )
{
    if( use_tiles ) {
        tilecontext->init_draw_radiation_override( p, rad );
    }
}

void game::draw_terrain_override( const tripoint_bub_ms &p, const ter_id &id )
{
    if( use_tiles ) {
        tilecontext->init_draw_terrain_override( p, id );
    }
}

void game::draw_furniture_override( const tripoint_bub_ms &p, const furn_id &id )
{
    if( use_tiles ) {
        tilecontext->init_draw_furniture_override( p, id );
    }
}

void game::draw_graffiti_override( const tripoint_bub_ms &p, const bool has )
{
    if( use_tiles ) {
        tilecontext->init_draw_graffiti_override( p, has );
    }
}

void game::draw_trap_override( const tripoint_bub_ms &p, const trap_id &id )
{
    if( use_tiles ) {
        tilecontext->init_draw_trap_override( p, id );
    }
}

void game::draw_field_override( const tripoint_bub_ms &p, const field_type_id &id )
{
    if( use_tiles ) {
        tilecontext->init_draw_field_override( p, id );
    }
}

void game::draw_item_override( const tripoint_bub_ms &p, const itype_id &id, const mtype_id &mid,
                               const bool hilite )
{
    if( use_tiles ) {
        tilecontext->init_draw_item_override( p, id, mid, hilite );
    }
}

void game::draw_vpart_override(
    const tripoint_bub_ms &p, const vpart_id &id, const int part_mod, const units::angle &veh_dir,
    const bool hilite, const point_rel_ms &mount )
{
    if( use_tiles ) {
        tilecontext->init_draw_vpart_override( p, id, part_mod, veh_dir, hilite, mount );
    }
}

void game::draw_monster_override( const tripoint_bub_ms &p, const mtype_id &id, const int count,
                                  const bool more, const Creature::Attitude att )
{
    if( use_tiles ) {
        tilecontext->init_draw_monster_override( p, id, count, more, att );
    }
}
#else
void game::draw_highlight( const tripoint_bub_ms & )
{
}

void game::draw_weather( const weather_printable &w ) const
{
    draw_weather_curses( game_windows( *this ).w_terrain, w );
}

void game::draw_sct() const
{
    draw_sct_curses( *this );
}

void game::draw_zones( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                       const tripoint_rel_ms &offset ) const
{
    draw_zones_curses( game_windows( *this ).w_terrain, start, end, offset );
}

void game::draw_async_anim( const tripoint_bub_ms &p, std::string_view,
                            const std::string &ncstr,
                            const nc_color &nccol )
{
    if( !ncstr.empty() ) {
        g->init_draw_async_anim_curses( p, ncstr, nccol );
    }
}

void game::draw_radiation_override( const tripoint_bub_ms &, const int )
{
}

void game::draw_terrain_override( const tripoint_bub_ms &, const ter_id & )
{
}

void game::draw_furniture_override( const tripoint_bub_ms &, const furn_id & )
{
}

void game::draw_graffiti_override( const tripoint_bub_ms &, const bool )
{
}

void game::draw_trap_override( const tripoint_bub_ms &, const trap_id & )
{
}

void game::draw_field_override( const tripoint_bub_ms &, const field_type_id & )
{
}

void game::draw_item_override( const tripoint_bub_ms &, const itype_id &, const mtype_id &,
                               const bool )
{
}

void game::draw_vpart_override( const tripoint_bub_ms &, const vpart_id &, const int,
                                const units::angle &, const bool, const point_rel_ms & )
{
}

void game::draw_monster_override( const tripoint_bub_ms &, const mtype_id &, const int,
                                  const bool, const Creature::Attitude )
{
}
#endif
