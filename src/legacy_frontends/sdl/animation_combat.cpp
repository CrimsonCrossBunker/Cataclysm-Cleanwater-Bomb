#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "legacy_frontends/sdl/animation.h"
#include "legacy_frontends/sdl/animation_internal.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/render_world_snapshot.h"
#endif
#include "avatar.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/game/sim_world.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

#if defined(TILES)
    #include <memory>
    #include <utility>

    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{

using sdl_anim_detail::bullet_animation;
using sdl_anim_detail::is_point_visible;
using sdl_anim_detail::relative_view_pos;

void draw_bullet_curses( map &m, const tripoint_bub_ms &t, const char bullet,
                         const tripoint_bub_ms *const p )
{
    if( !is_point_visible( t ) ) {
        return;
    }

    avatar &player_character = get_avatar();
    const tripoint_bub_ms vp = player_character.pos_bub() + player_character.mind().view_offset;

    if( vp.z() != t.z() ) {
        return;
    }

    shared_ptr_fast<game::draw_callback_t> bullet_cb = make_shared_fast<game::draw_callback_t>( [&]() {
        const catacurses::window &w_ter = game_windows( *g ).w_terrain;
        if( p != nullptr && p->z() == vp.z() ) {
            map_draw_ui::drawsq( m, w_ter, *p, drawsq_params().center( vp ) );
        }
        mvwputch( w_ter, t.xy().raw() - vp.xy().raw() + point( POSX, POSY ), c_red, bullet );
    } );
    g->add_draw_callback( bullet_cb );
    bullet_animation().progress();
}

#if defined(TILES)
// Direction of travel at trajectory point i (uses the segment leading into i).
direction get_bullet_dir( const std::vector<tripoint_bub_ms> &trajectory, size_t i )
{
    return i == 0 && trajectory.size() > 1 ?
           direction_from( trajectory[i], trajectory[i + 1] ) :
           ( i >= 1 && i < trajectory.size() ) ?
           direction_from( trajectory[i - 1], trajectory[i] ) :
           direction::NORTH;
}

std::string bullet_sprite_id( const char bullet )
{
    switch( bullet ) {
        case '*':
            return "animation_bullet_normal";
        case '#':
            return "animation_bullet_flame";
        case '`':
            return "animation_bullet_shrapnel";
        default:
            return {};
    }
}

std::string tracer_sprite_id( const char bullet )
{
    std::string directional;
    switch( bullet ) {
        case '*':
            directional = "animation_bullet_normal_0deg";
            break;
        case '#':
            directional = "animation_bullet_flame_0deg";
            break;
        case '`':
            directional = "animation_bullet_shrapnel_0deg";
            break;
        default:
            return bullet_sprite_id( bullet );
    }
    if( const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe() ) {
        const std::string resolved =
            ctx->find_bullet_sprite_id( directional, TILE_CATEGORY::BULLET );
        if( !resolved.empty() ) {
            return resolved;
        }
    }
    return bullet_sprite_id( bullet );
}

int get_bullet_rotation( direction dir )
{
    switch( dir ) {
        case direction::NORTH:
            return 0;
        case direction::EAST:
            return 1; // +90
        case direction::SOUTH:
            return 2; // 180
        case direction::WEST:
            return 3; // -90
        case direction::NORTHEAST:
            return 5; // +45
        case direction::NORTHWEST:
            return 6; // -45
        case direction::SOUTHWEST:
            return 7; // -135
        case direction::SOUTHEAST:
            return 8; // +135
        default:
            return 0;
    }
}
#endif // TILES

// short visual animation (player, monster, ...) (hit, dodge, ...)
// cTile is a UTF-8 strings, and must be a single cell wide!
void hit_animation( const avatar &u, const tripoint_bub_ms &center, nc_color cColor,
                    const std::string &cTile )
{
    const tripoint_rel_ms init_pos = relative_view_pos( u, center );
    // Only show animation if initially visible
    if( init_pos.z() == 0 && is_valid_in_w_terrain( init_pos.xy() ) ) {
        shared_ptr_fast<game::draw_callback_t> hit_cb = make_shared_fast<game::draw_callback_t>( [&]() {
            const tripoint_rel_ms pos = relative_view_pos( u, center );
            if( pos.z() == 0 && is_valid_in_w_terrain( pos.xy() ) ) {
                mvwprintz( game_windows( *g ).w_terrain, pos.xy().raw(), cColor, cTile );
            }
        } );
        g->add_draw_callback( hit_cb );

        ui_manager::redraw();
        inp_mngr.set_timeout( get_option<int>( "ANIMATION_DELAY" ) );
        // Skip input (if any), because holding down a key with sleep_for can get yourself killed
        inp_mngr.get_input_event();
        inp_mngr.reset_timeout();
    }
}

void draw_hit_mon_curses( const tripoint_bub_ms &center, const monster &m, const avatar &u,
                          const bool dead )
{
    hit_animation( u, center, red_background( m.type->color ), dead ? "%" : m.symbol() );
}

void draw_hit_player_curses( const game &/* g */, const Character &p, const int dam )
{
    nc_color const col = !dam ? yellow_background( p.symbol_color() ) : red_background(
                             p.symbol_color() );
    hit_animation( get_avatar(), p.pos_bub(), col, p.symbol() );
}

} // namespace

#if defined(TILES)
/* Bullet Animation -- Maybe change this to animate the ammo itself flying through the air?*/
void game::draw_bullet( const tripoint_bub_ms &t, const int /*i*/,
                        const std::vector<tripoint_bub_ms> &/*trajectory*/, const char bullet,
                        std::string_view custom_sprite )
{
    if( test_mode ) {
        return;
    }
    if( !use_tiles ) {
        draw_bullet_curses( get_map(), t, bullet, nullptr );
        return;
    }

    if( !is_point_visible( t ) ) {
        return;
    }

    static const std::string bullet_unknown {};
    static const std::string bullet_normal { "animation_bullet_normal" };
    static const std::string bullet_flame { "animation_bullet_flame" };
    static const std::string bullet_shrapnel { "animation_bullet_shrapnel" };

    const std::string bullet_type =
        !custom_sprite.empty() ? std::string( custom_sprite )
        : bullet == '*' ? bullet_normal
        : bullet == '#' ? bullet_flame
        : bullet == '`' ? bullet_shrapnel
        : bullet_unknown;

    if( ccb::sim::session::on_sim_thread() ) {
        if( const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe() ) {
            ccb::session::RenderVfxEvent ev;
            ev.kind = ccb::session::RenderVfxKind::bullet_anim;
            ev.points = { t };
            ev.sprites = { bullet_type };
            ev.rotations = { 0 };
            ev.flag0 = true;
            ev.fparam0 = 1.0f / static_cast<float>( std::max( 1, get_option<int>( "ANIMATION_DELAY" ) ) );
            ctx->enqueue_vfx_event( std::move( ev ) );
            ccb::sim::session::request_viewport_invalidation_from_sim();
        }
        return;
    }

    shared_ptr_fast<draw_callback_t> bullet_cb = make_shared_fast<draw_callback_t>( [&]() {
        tilecontext->init_draw_bullet( t, bullet_type );
    } );
    add_draw_callback( bullet_cb );

    bullet_animation().progress();
    tilecontext->void_bullet();
}

void game::draw_bullet_line( const std::vector<tripoint_bub_ms> &trajectory, const char bullet,
                             std::string_view custom_sprite )
{
    if( test_mode || trajectory.size() < 2 ) {
        return;
    }

    if( !use_tiles ) {
        if( ccb::sim::session::on_sim_thread() ) {
            return;
        }
        avatar &player_character = get_avatar();
        const tripoint_bub_ms vp = player_character.pos_bub() + player_character.mind().view_offset;
        map &here = get_map();
        shared_ptr_fast<draw_callback_t> line_cb = make_shared_fast<draw_callback_t>( [&]() {
            const catacurses::window &w_ter = game_windows( *g ).w_terrain;
            for( const tripoint_bub_ms &p : trajectory ) {
                if( is_point_visible( p ) && p.z() == vp.z() ) {
                    map_draw_ui::drawsq( here, w_ter, p, drawsq_params().highlight( true ) );
                }
            }
        } );
        add_draw_callback( line_cb );
        bullet_animation().progress();
        return;
    }

    const std::string sprite = !custom_sprite.empty() ? std::string( custom_sprite ) :
                               tracer_sprite_id( bullet );

    std::vector<tripoint_bub_ms> points;
    std::vector<std::string> sprites;
    std::vector<int> rotations;
    points.reserve( trajectory.size() );
    sprites.reserve( trajectory.size() );
    rotations.reserve( trajectory.size() );
    for( size_t i = 0; i < trajectory.size(); ++i ) {
        if( !is_point_visible( trajectory[i] ) ) {
            continue;
        }
        points.push_back( trajectory[i] );
        sprites.push_back( sprite );
        rotations.push_back( get_bullet_rotation( get_bullet_dir( trajectory, i ) ) );
    }
    if( points.empty() ) {
        return;
    }

    if( ccb::sim::session::on_sim_thread() ) {
        if( const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe() ) {
            const int delay_ms = std::max( 1, get_option<int>( "ANIMATION_DELAY" ) );
            const float line_life_ms = std::min( 400.0f,
                                                 static_cast<float>( delay_ms ) * static_cast<float>( points.size() ) );
            ccb::session::RenderVfxEvent ev;
            ev.kind = ccb::session::RenderVfxKind::bullet_anim;
            ev.points = std::move( points );
            ev.sprites = std::move( sprites );
            ev.rotations = std::move( rotations );
            ev.flag0 = true;
            ev.fparam0 = 1.0f / std::max( 1.0f, line_life_ms );
            ctx->enqueue_vfx_event( std::move( ev ) );
            ccb::sim::session::request_viewport_invalidation_from_sim();
        }
        return;
    }

    shared_ptr_fast<draw_callback_t> line_cb = make_shared_fast<draw_callback_t>( [&]() {
        tilecontext->init_draw_bullets( points, sprites, rotations );
    } );
    add_draw_callback( line_cb );
    bullet_animation().progress();
    tilecontext->void_bullet();
}

void game::draw_bullet_async( const std::vector<tripoint_bub_ms> &trajectory, const char bullet,
                              const bool as_line, std::string_view custom_sprite )
{
    if( test_mode || !use_tiles || trajectory.size() < 2 ) {
        return;
    }

    const std::string sprite = !custom_sprite.empty() ? std::string( custom_sprite ) :
                               tracer_sprite_id( bullet );
    std::vector<tripoint_bub_ms> points;
    std::vector<std::string> sprites;
    std::vector<int> rotations;
    points.reserve( trajectory.size() );
    sprites.reserve( trajectory.size() );
    rotations.reserve( trajectory.size() );
    for( size_t i = 0; i < trajectory.size(); ++i ) {
        if( !is_point_visible( trajectory[i] ) ) {
            continue;
        }
        points.push_back( trajectory[i] );
        sprites.push_back( sprite );
        rotations.push_back( get_bullet_rotation( get_bullet_dir( trajectory, i ) ) );
    }
    if( points.empty() ) {
        return;
    }

    const int delay_ms = std::max( 1, get_option<int>( "ANIMATION_DELAY" ) );
    const float dot_per_ms = 1.0f / static_cast<float>( delay_ms );
    const float line_life_ms = std::min( 400.0f,
                                         static_cast<float>( delay_ms ) * static_cast<float>( points.size() ) );
    const float line_per_ms = 1.0f / std::max( 1.0f, line_life_ms );

    const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe();
    if( !ctx ) {
        return;
    }
    ccb::session::RenderVfxEvent ev;
    ev.kind = ccb::session::RenderVfxKind::bullet_anim;
    ev.points = std::move( points );
    ev.sprites = std::move( sprites );
    ev.rotations = std::move( rotations );
    ev.flag0 = as_line;
    ev.fparam0 = as_line ? line_per_ms : dot_per_ms;
    ctx->enqueue_vfx_event( std::move( ev ) );
    if( ccb::sim::session::on_sim_thread() ) {
        ccb::sim::session::request_viewport_invalidation_from_sim();
    } else {
        g->invalidate_main_ui_adaptor();
    }
}
#else
void game::draw_bullet( const tripoint_bub_ms &t, const int i,
                        const std::vector<tripoint_bub_ms> &trajectory,
                        const char bullet, std::string_view /*custom_sprite*/ )
{
    draw_bullet_curses( sim_world().m, t, bullet, &trajectory[i] );
}

void game::draw_bullet_line( const std::vector<tripoint_bub_ms> &trajectory, const char /*bullet*/,
                             std::string_view /*custom_sprite*/ )
{
    if( trajectory.size() < 2 || ccb::sim::session::on_sim_thread() ) {
        return;
    }
    avatar &player_character = get_avatar();
    const tripoint_bub_ms vp = player_character.pos_bub() + player_character.mind().view_offset;
    map &here = get_map();
    shared_ptr_fast<draw_callback_t> line_cb = make_shared_fast<draw_callback_t>( [&]() {
        const catacurses::window &w_ter = game_windows( *g ).w_terrain;
        for( const tripoint_bub_ms &p : trajectory ) {
            if( is_point_visible( p ) && p.z() == vp.z() ) {
                map_draw_ui::drawsq( here, w_ter, p, drawsq_params().highlight( true ) );
            }
        }
    } );
    add_draw_callback( line_cb );
    bullet_animation().progress();
}

void game::draw_bullet_async( const std::vector<tripoint_bub_ms> &/*trajectory*/,
                              const char /*bullet*/,
                              const bool /*as_line*/, std::string_view /*custom_sprite*/ )
{
}
#endif

#if defined(TILES)
void game::draw_hit_mon( const tripoint_bub_ms &p, const monster &m, const bool dead, const int dam,
                         const Creature *source )
{
    if( test_mode ) {
        return;
    }

    if( !use_tiles ) {
        draw_hit_mon_curses( p, m, sim_world().u, dead );
        return;
    }

    const int max_hp = m.get_hp_max();
    const float frac = ( dam >= 0 && max_hp > 0 )
                       ? static_cast<float>( dam ) / max_hp : 1.0f;
    point dir;
    if( source ) {
        const tripoint_rel_ms d = m.pos_abs() - source->pos_abs();
        dir = point( std::clamp( d.x(), -1, 1 ), std::clamp( d.y(), -1, 1 ) );
    }
    const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe();
    if( !ctx ) {
        return;
    }
    ccb::session::RenderVfxEvent ev;
    ev.kind = ccb::session::RenderVfxKind::creature_hit;
    ev.creature_stable_id = render_creature_stable_id( m );
    ev.abs_pos = m.pos_abs();
    ev.fparam0 = frac;
    ev.delta = dir;
    ev.flag0 = dead;
    ev.flag1 = false;
    ctx->enqueue_vfx_event( std::move( ev ) );
}

void game::draw_hit_player( const Character &p, const int dam, const float damage_fraction,
                            const Creature *source ) const
{
    if( test_mode ) {
        return;
    }
    if( !use_tiles ) {
        if( !ccb::sim::session::on_sim_thread() ) {
            draw_hit_player_curses( *this, p, dam );
        }
        return;
    }
    const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe();
    if( !ctx ) {
        return;
    }
    point dir;
    if( source ) {
        const tripoint_rel_ms d = p.pos_abs() - source->pos_abs();
        dir = point( std::clamp( d.x(), -1, 1 ), std::clamp( d.y(), -1, 1 ) );
    }
    ccb::session::RenderVfxEvent ev;
    ev.kind = ccb::session::RenderVfxKind::creature_hit;
    ev.creature_stable_id = render_creature_stable_id( p );
    ev.abs_pos = p.pos_abs();
    ev.fparam0 = damage_fraction;
    ev.delta = dir;
    ev.flag0 = false;
    ev.flag1 = &p == &sim_world().u;
    ctx->enqueue_vfx_event( std::move( ev ) );
    bullet_animation().progress();
}

void game::draw_creature_attack( const Creature &attacker, const Creature &target )
{
    if( test_mode || !use_tiles ) {
        return;
    }
    const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe();
    if( !ctx ) {
        return;
    }
    const tripoint_rel_ms d = target.pos_abs() - attacker.pos_abs();
    const point dir( std::clamp( d.x(), -1, 1 ), std::clamp( d.y(), -1, 1 ) );
    ccb::session::RenderVfxEvent ev;
    ev.kind = ccb::session::RenderVfxKind::creature_attack;
    ev.abs_pos = attacker.pos_abs();
    ev.delta = dir;
    ev.flag0 = &attacker == &get_avatar();
    ctx->enqueue_vfx_event( std::move( ev ) );
}
#else
void game::draw_hit_mon( const tripoint_bub_ms &p, const monster &m, const bool dead, const int,
                         const Creature * )
{
    draw_hit_mon_curses( p, m, sim_world().u, dead );
}

void game::draw_hit_player( const Character &p, const int dam, const float, const Creature * ) const
{
    draw_hit_player_curses( *this, p, dam );
}

void game::draw_creature_attack( const Creature &, const Creature & )
{
}
#endif
