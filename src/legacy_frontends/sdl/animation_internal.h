#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_ANIMATION_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_ANIMATION_INTERNAL_H

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <thread>

#include "activities/player_activity.h"
#include "avatar.h"
#include "legacy_frontends/sdl/animation.h"
#include "domains/combat/explosion.h"
#include "domains/game/viewer.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "core/map_fwd.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace sdl_anim_detail
{

inline const activity_id ACT_TARGET_PRACTICE( "ACT_TARGET_PRACTICE" );

class basic_animation
{
    public:
        explicit basic_animation( const int scale ) :
            delay( get_option<int>( "ANIMATION_DELAY" ) * scale * 1000000L ) {
        }

        void draw() const {
            if( ccb::sim::session::on_sim_thread() ) {
                ccb::sim::session::request_viewport_invalidation_from_sim();
                return;
            }
            static_popup popup;
            popup
            .wait_message( "%s", _( "Hang on a bit…" ) )
            .on_top( true );

            g->invalidate_main_ui_adaptor();
            ui_manager::redraw_invalidated();
            refresh_display();
        }

        void progress() const {
            if( ccb::sim::session::on_sim_thread() ) {
                ccb::sim::session::request_viewport_invalidation_from_sim();
                return;
            }
            draw();

            const auto sleep_till = std::chrono::steady_clock::now() + std::chrono::nanoseconds( delay );
            do {
                const auto sleep_for = std::min( sleep_till - std::chrono::steady_clock::now(),
                                                 // Pump events every 100 ms
                                                 std::chrono::nanoseconds( 100000000 ) );
                if( sleep_for > std::chrono::nanoseconds( 0 ) ) {
                    std::this_thread::sleep_for( sleep_for );
                    inp_mngr.pump_events();
                } else {
                    break;
                }
            } while( true );
        }

    private:
        int_least64_t delay;
};

class explosion_animation : public basic_animation
{
    public:
        explosion_animation() :
            basic_animation( EXPLOSION_MULTIPLIER ) {
        }
};

inline bool skip_bullet_animation_delay()
{
    return get_avatar().mind().activity.id() == ACT_TARGET_PRACTICE;
}

class bullet_animation : public basic_animation
{
    public:
        bullet_animation() : basic_animation( 1 ) {
        }

        void progress() const {
            if( ccb::sim::session::on_sim_thread() ) {
                ccb::sim::session::request_viewport_invalidation_from_sim();
                return;
            }
            draw();

            // Skip artificial animation delay to greatly reduce the realtime
            // delay between shots during player target practice activity
            if( !skip_bullet_animation_delay() ) {
                basic_animation::progress();
            }
        }
};

inline bool is_point_visible( const tripoint_bub_ms &p, int margin = 0 )
{
    const map &here = get_map();

    return g->is_in_viewport( p, margin ) && get_player_view().sees( here, p );
}

inline bool is_radius_visible( const tripoint_bub_ms &center, int radius )
{
    return is_point_visible( center, -radius );
}

inline bool is_layer_visible( const std::map<tripoint_bub_ms, explosion_tile> &layer )
{
    return std::any_of( layer.begin(), layer.end(),
    []( const std::pair<tripoint_bub_ms, explosion_tile> &element ) {
        return is_point_visible( element.first );
    } );
}

//! Get p relative to u's current position and view
inline tripoint_rel_ms relative_view_pos( const avatar &u, const tripoint_bub_ms &p ) noexcept
{
    return p - u.pos_bub() - u.mind().view_offset + point_rel_ms( POSX, POSY );
}

} // namespace sdl_anim_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_ANIMATION_INTERNAL_H
