#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "legacy_frontends/sdl/animation.h"
#include "legacy_frontends/sdl/animation_internal.h"
#include "avatar.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h" // IWYU pragma: keep
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/options.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/sdl/screen_shake.h" // IWYU pragma: keep
#include "legacy_frontends/sdl/shockwave.h" // IWYU pragma: keep

#if defined(TILES)
    #include <memory>

    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "session/render_snapshot_types.h"
#endif

namespace
{

using sdl_anim_detail::explosion_animation;
using sdl_anim_detail::is_layer_visible;
using sdl_anim_detail::is_radius_visible;
using sdl_anim_detail::relative_view_pos;

void draw_explosion_curses( game &g, const tripoint_bub_ms &center, const int r,
                            const nc_color &col )
{
    if( !is_radius_visible( center, r ) ) {
        return;
    }
    const tripoint_rel_ms p = relative_view_pos( get_avatar(), center );

    explosion_animation anim;

    int frame = 0;
    shared_ptr_fast<game::draw_callback_t> explosion_cb =
    make_shared_fast<game::draw_callback_t>( [&]() {
        const catacurses::window &w_ter = game_windows( g ).w_terrain;
        wattron( w_ter, col );
        if( r == 0 ) {
            mvwaddch( w_ter, point( p.y(), p.x() ), '*' );
        }

        for( int i = 1; i <= frame; ++i ) {
            // corner: top left
            mvwaddch( w_ter, p.xy().raw() + point( -i, -i ), '/' );
            // corner: top right
            mvwaddch( w_ter, p.xy().raw() + point( i, -i ), '\\' );
            // corner: bottom left
            mvwaddch( w_ter, p.xy().raw() + point( -i, i ), '\\' );
            // corner: bottom right
            mvwaddch( w_ter, p.xy().raw() + point( i, i ), '/' );
            for( int j = 1 - i; j < 0 + i; j++ ) {
                // edge: top
                mvwaddch( w_ter, p.xy().raw() + point( j, -i ), '-' );
                // edge: bottom
                mvwaddch( w_ter, p.xy().raw() + point( j, i ), '-' );
                // edge: left
                mvwaddch( w_ter, p.xy().raw() + point( -i, j ), '|' );
                // edge: right
                mvwaddch( w_ter, p.xy().raw() + point( i, j ), '|' );
            }
        }
        wattroff( w_ter, col );
    } );
    g.add_draw_callback( explosion_cb );

    for( frame = 1; frame <= r; ++frame ) {
        anim.progress();
    }
}

constexpr explosion_neighbors operator | ( explosion_neighbors lhs, explosion_neighbors rhs )
{
    return static_cast<explosion_neighbors>( static_cast< int >( lhs ) | static_cast< int >( rhs ) );
}

constexpr explosion_neighbors operator ^ ( explosion_neighbors lhs, explosion_neighbors rhs )
{
    return static_cast<explosion_neighbors>( static_cast< int >( lhs ) ^ static_cast< int >( rhs ) );
}

void draw_custom_explosion_curses_cell( const catacurses::window &w_draw, const tripoint &p,
                                        const explosion_neighbors ngh, const nc_color &col )
{
    switch( ngh ) {
        case N_NORTH:
            mvwputch( w_draw, p.xy(), col, '^' );
            break;
        case N_SOUTH:
            mvwputch( w_draw, p.xy(), col, 'v' );
            break;
        case N_WEST:
            mvwputch( w_draw, p.xy(), col, '<' );
            break;
        case N_EAST:
            mvwputch( w_draw, p.xy(), col, '>' );
            break;
        case N_NORTH | N_SOUTH:
        case N_NORTH | N_SOUTH | N_WEST:
        case N_NORTH | N_SOUTH | N_EAST:
            mvwputch( w_draw, p.xy(), col, '|' );
            break;
        case N_WEST | N_EAST:
        case N_WEST | N_EAST | N_NORTH:
        case N_WEST | N_EAST | N_SOUTH:
            mvwputch( w_draw, p.xy(), col, '-' );
            break;
        case N_NORTH | N_WEST:
        case N_SOUTH | N_EAST:
            mvwputch( w_draw, p.xy(), col, '/' );
            break;
        case N_SOUTH | N_WEST:
        case N_NORTH | N_EAST:
            mvwputch( w_draw, p.xy(), col, '\\' );
            break;
        case N_NO_NEIGHBORS:
            mvwputch( w_draw, p.xy(), col, '*' );
            break;
        case N_WEST | N_EAST | N_NORTH | N_SOUTH:
            break;
    }
}

void draw_custom_explosion_curses( game &g,
                                   const std::list< std::map<tripoint_bub_ms, explosion_tile> > &layers )
{
    avatar &player_character = get_avatar();
    // calculate screen offset relative to player + view offset position
    const tripoint_bub_ms center = player_character.pos_bub() + player_character.mind().view_offset;
    const catacurses::window &w_ter = game_windows( g ).w_terrain;
    const tripoint topleft( center.x() - getmaxx( w_ter ) / 2,
                            center.y() - getmaxy( w_ter ) / 2, 0 );

    explosion_animation anim;

    auto last_layer_it = layers.begin();
    shared_ptr_fast<game::draw_callback_t> explosion_cb =
    make_shared_fast<game::draw_callback_t>( [&]() {
        const catacurses::window &w_draw = game_windows( g ).w_terrain;
        for( auto it = layers.begin(); it != std::next( last_layer_it ); ++it ) {
            for( const auto &pr : *it ) {
                const tripoint p = pr.first.raw() - topleft;
                draw_custom_explosion_curses_cell( w_draw, p, pr.second.neighborhood, pr.second.color );
            }
        }
    } );
    g.add_draw_callback( explosion_cb );

    for( last_layer_it = layers.begin(); last_layer_it != layers.end(); ++last_layer_it ) {
        if( is_layer_visible( *last_layer_it ) ) {
            anim.progress();
        }
    }
}

std::map<tripoint_bub_ms, explosion_tile> collect_explosion_neighbors(
    const std::map<tripoint_bub_ms, nc_color> &all_area, const std::optional<std::string> &tile_id )
{
    std::map<tripoint_bub_ms, explosion_tile> neighbors;
    avatar &player_character = get_avatar();
#if defined(TILES)
    const tripoint_rel_ms view_center = use_tiles
                                        ? relative_view_pos( player_character, player_character.pos_bub() )
                                        : tripoint_rel_ms::zero;
    const int target_z = use_tiles ? view_center.z() : 0;
#else
    const int target_z = 0;
#endif
    for( const auto &pr : all_area ) {
        const tripoint_rel_ms relative_point = relative_view_pos( player_character, pr.first );
        if( relative_point.z() == target_z ) {
            neighbors[pr.first] = explosion_tile{ N_NO_NEIGHBORS, pr.second, tile_id };
        }
    }
    const auto set_neighbor = [&]( const tripoint_bub_ms & pos, explosion_neighbors & ngh,
    explosion_neighbors here, explosion_neighbors there ) {
        if( ( ngh & here ) == N_NO_NEIGHBORS ) {
            auto other = neighbors.find( pos );
            if( other != neighbors.end() ) {
                ngh = ngh | here;
                other->second.neighborhood = other->second.neighborhood | there;
            }
        }
    };
    for( auto &pr : neighbors ) {
        const tripoint_bub_ms &pt = pr.first;
        explosion_neighbors &ngh = pr.second.neighborhood;
        set_neighbor( pt + point::west, ngh, N_WEST, N_EAST );
        set_neighbor( pt + point::east, ngh, N_EAST, N_WEST );
        set_neighbor( pt + point::north, ngh, N_NORTH, N_SOUTH );
        set_neighbor( pt + point::south, ngh, N_SOUTH, N_NORTH );
    }
    return neighbors;
}

bool build_custom_explosion_layers(
    std::map<tripoint_bub_ms, explosion_tile> &neighbors,
    std::list<std::map<tripoint_bub_ms, explosion_tile>> &layers )
{
    constexpr explosion_neighbors all_neighbors = N_NORTH | N_SOUTH | N_WEST | N_EAST;
    const auto unset_neighbor = [&]( const tripoint_bub_ms & pos, const explosion_neighbors ngh,
    explosion_neighbors here, explosion_neighbors there ) {
        if( ( ngh & here ) != N_NO_NEIGHBORS ) {
            auto other = neighbors.find( pos );
            if( other != neighbors.end() ) {
                other->second.neighborhood = ( other->second.neighborhood | there ) ^ there;
            }
        }
    };
    while( !neighbors.empty() ) {
        std::map<tripoint_bub_ms, explosion_tile> layer;
        bool changed = false;
        for( const auto &pr : neighbors ) {
            if( pr.second.neighborhood != all_neighbors ) {
                changed = true;
                layer.insert( pr );
            }
        }
        if( !changed ) {
            return false;
        }
        for( const auto &pr : layer ) {
            const tripoint_bub_ms &pt = pr.first;
            const explosion_neighbors ngh = pr.second.neighborhood;
            unset_neighbor( pt + point::west, ngh, N_WEST, N_EAST );
            unset_neighbor( pt + point::east, ngh, N_EAST, N_WEST );
            unset_neighbor( pt + point::north, ngh, N_NORTH, N_SOUTH );
            unset_neighbor( pt + point::south, ngh, N_SOUTH, N_NORTH );
            neighbors.erase( pr.first );
        }
        layers.push_front( std::move( layer ) );
    }
    return true;
}

} // namespace

#if defined(TILES)
void map_draw_ui::draw_explosion_ui( const tripoint_bub_ms &p, const int r, const nc_color &col )
{
    if( test_mode ) {
        // avoid segfault from null tilecontext in tests
        return;
    }

    if( !use_tiles ) {
        draw_explosion_curses( *g, p, r, col );
        return;
    }

    if( !is_radius_visible( p, r ) ) {
        return;
    }

    if( ccb::sim::session::on_sim_thread() ) {
        ccb::sim::session::request_viewport_invalidation_from_sim();
        return;
    }

    explosion_animation anim;

    int i = 1;
    shared_ptr_fast<game::draw_callback_t> explosion_cb =
    make_shared_fast<game::draw_callback_t>( [&]() {
        tilecontext->init_explosion( p, i );
    } );
    g->add_draw_callback( explosion_cb );

    const bool visible = is_radius_visible( p, r );
    for( i = 1; i <= r; i++ ) {
        if( visible ) {
            anim.progress();
        }
    }

    if( r > 0 ) {
        tilecontext->void_explosion();
    }
}

#else
void map_draw_ui::draw_explosion_ui( const tripoint_bub_ms &p, const int r, const nc_color &col )
{
    draw_explosion_curses( *g, p, r, col );
}
#endif

#if defined(TILES)
// Modern explosion light overlay (phase one). Computes a per-tile intensity
// (1 at the epicentre, falling to 0 at the rim) from the blast area, then runs
// the animation as a smooth 0..1 progress sweep so the light can bloom outward
// and fade. Rendering is a blended colour cover per tile — no sprites.
static void draw_explosion_light( const std::map<tripoint_bub_ms, nc_color> &all_area,
                                  const explosion_light_str_id &light_effect,
                                  const std::optional<tripoint_bub_ms> &epicenter = std::nullopt,
                                  bool circular_shockwave = true,
                                  const std::optional<tripoint_bub_ms> &shock_target = std::nullopt,
                                  double arc_degrees = 0.0 )
{
    if( all_area.empty() ) {
        return;
    }

    avatar &player_character = get_avatar();
    const tripoint_rel_ms view_center = relative_view_pos( player_character,
                                        player_character.pos_bub() );

    std::map<tripoint_bub_ms, float> radial;
    double sx = 0.0;
    double sy = 0.0;
    int n = 0;
    for( const auto &pr : all_area ) {
        const tripoint_rel_ms rel = relative_view_pos( player_character, pr.first );
        if( rel.z() != view_center.z() ) {
            continue;
        }
        radial[pr.first] = 0.0f;
        sx += pr.first.x();
        sy += pr.first.y();
        n++;
    }
    if( n == 0 ) {
        return;
    }
    double cx = sx / n;
    double cy = sy / n;
    if( epicenter && epicenter->z() == radial.begin()->first.z() ) {
        cx = epicenter->x();
        cy = epicenter->y();
    }

    float max_d = 0.0001f;
    for( auto &pr : radial ) {
        const double dx = pr.first.x() - cx;
        const double dy = pr.first.y() - cy;
        const float d = static_cast<float>( std::sqrt( dx * dx + dy * dy ) );
        pr.second = d;
        max_d = std::max( max_d, d );
    }
    for( auto &pr : radial ) {
        pr.second = std::clamp( pr.second / max_d, 0.0f, 1.0f );
    }

    if( !light_effect.is_empty() && !light_effect.is_valid() ) {
        static std::set<explosion_light_str_id> warned;
        if( warned.insert( light_effect ).second ) {
            debugmsg( "explosion light_effect '%s' is not a defined explosion_light; "
                      "using default_blast", light_effect.str() );
        }
    }
    const explosion_light_str_id &effect =
        light_effect.is_empty() ? explosion_lights::default_blast : light_effect;
    const explosion_light &eff = effect.is_valid() ? *effect : *explosion_lights::default_blast;

    const int num_stops = std::max<int>( 1, static_cast<int>( eff.stops.size() ) );
    const float end_progress = eff.wave_travel + static_cast<float>( num_stops ) * eff.wave_gap +
                               eff.fade + eff.spread_jitter + 0.05f;
    const float duration_ms = eff.duration_ms( max_d );
    const float per_ms = end_progress / duration_ms;

    int center_z = 0;
    if( !radial.empty() ) {
        center_z = radial.begin()->first.z();
    }
    const tripoint_bub_ms center( static_cast<int>( std::lround( cx ) ),
                                  static_cast<int>( std::lround( cy ) ), center_z );

    const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe();
    if( !ctx ) {
        return;
    }

    if( eff.screen_shake_magnitude > 0.0f && eff.screen_shake_duration_ms > 0.0f ) {
        const uint32_t seed = ( static_cast<uint32_t>( center.x() ) * 73856093U ) ^
                              ( static_cast<uint32_t>( center.y() ) * 19349663U );
        ccb::session::RenderVfxEvent shake_ev;
        shake_ev.kind = ccb::session::RenderVfxKind::screen_shake;
        shake_ev.fparam0 = eff.screen_shake_magnitude;
        shake_ev.fparam1 = eff.screen_shake_duration_ms;
        shake_ev.iparam0 = static_cast<int>( seed );
        ctx->enqueue_vfx_event( std::move( shake_ev ) );
    }

    shockwave_state::sw_shape shock_shape = shockwave_state::sw_shape::disc;
    float shock_half_angle = 0.0f;
    if( !circular_shockwave ) {
        if( arc_degrees > 0.0 ) {
            shock_shape = shockwave_state::sw_shape::cone;
            constexpr double deg_to_rad = 3.14159265358979323846 / 180.0;
            shock_half_angle = static_cast<float>( arc_degrees * 0.5 * deg_to_rad );
        } else {
            shock_shape = shockwave_state::sw_shape::line;
        }
    }
    const tripoint_bub_ms shock_tgt = shock_target.value_or( center );

    ccb::session::RenderVfxEvent blast_ev;
    blast_ev.kind = ccb::session::RenderVfxKind::explosion_light;
    blast_ev.text = effect.str();
    blast_ev.bub_pos = center;
    blast_ev.target_pos = shock_tgt;
    blast_ev.fparam0 = max_d;
    blast_ev.fparam1 = per_ms;
    blast_ev.fparam2 = end_progress;
    blast_ev.fparam3 = shock_half_angle;
    blast_ev.flag0 = circular_shockwave;
    blast_ev.iparam0 = static_cast<int>( shock_shape );
    blast_ev.radial_tiles.reserve( radial.size() );
    for( const auto &kv : radial ) {
        blast_ev.radial_tiles.emplace_back( kv.first, kv.second );
    }
    ctx->enqueue_vfx_event( std::move( blast_ev ) );
    if( ccb::sim::session::on_sim_thread() ) {
        ccb::sim::session::request_viewport_invalidation_from_sim();
    }
}
#endif

void map_draw_ui::draw_custom_explosion_ui(
    const std::map<tripoint_bub_ms, nc_color> &all_area, const std::optional<std::string> &tile_id,
    const explosion_light_str_id &light_effect, const std::optional<tripoint_bub_ms> &epicenter,
    bool circular_shockwave, const std::optional<tripoint_bub_ms> &shock_target,
    double arc_degrees )
{
    if( test_mode ) {
        // avoid segfault from null tilecontext in tests
        return;
    }

#if defined(TILES)
    const bool legacy_opt_out = light_effect.str() == explosion_lights::legacy_sprite_id;
    if( use_tiles && !tile_id && !legacy_opt_out ) {
        draw_explosion_light( all_area, light_effect, epicenter, circular_shockwave,
                              shock_target, arc_degrees );
        return;
    }
#else
    ( void )light_effect;
    ( void )epicenter;
    ( void )circular_shockwave;
    ( void )shock_target;
    ( void )arc_degrees;
#endif

    std::map<tripoint_bub_ms, explosion_tile> neighbors =
        collect_explosion_neighbors( all_area, tile_id );
    std::list<std::map<tripoint_bub_ms, explosion_tile>> layers;
    if( !build_custom_explosion_layers( neighbors, layers ) ) {
        return;
    }

#if defined(TILES)
    if( !use_tiles ) {
        if( !ccb::sim::session::on_sim_thread() ) {
            draw_custom_explosion_curses( *g, layers );
        }
        return;
    }
    if( ccb::sim::session::on_sim_thread() ) {
        ccb::sim::session::request_viewport_invalidation_from_sim();
        return;
    }

    explosion_animation anim;
    std::map<tripoint_bub_ms, explosion_tile> combined_layer;

    shared_ptr_fast<game::draw_callback_t> explosion_cb =
    make_shared_fast<game::draw_callback_t>( [&]() {
        tilecontext->init_custom_explosion_layer( combined_layer );
    } );
    g->add_draw_callback( explosion_cb );

    for( const auto &layer : layers ) {
        combined_layer.insert( layer.begin(), layer.end() );
        if( is_layer_visible( layer ) ) {
            anim.progress();
        }
    }

    tilecontext->void_custom_explosion();
#else
    draw_custom_explosion_curses( *g, layers );
#endif
}
