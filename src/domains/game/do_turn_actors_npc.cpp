#include "domains/game/do_turn_internal.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "activities/activity_type.h"
#include "activities/player_activity.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_control.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/npc/npc.h"

static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const efftype_id effect_npc_suspend( "npc_suspend" );

namespace do_turn_detail
{

void process_single_npc_turn( ccb::sim::WorldRuntime &wr, map &m, npc &guy, bool regional,
                              bool has_creature_do_turn, bool has_npc_do_turn )
{
    if( regional ) {
        guy.update_ai_map_origin( m );
    }
    // Network input replaces AI, not physical character turns. The same
    // owned-character path below advances effects/body without NPC actions.
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool remote_controlled = hooks != nullptr && hooks->prepare_remote_character_turn( guy );
    if( remote_controlled ) {
        hooks->mp_tick_proxy_activity( guy );
    }
    if( has_creature_do_turn || has_npc_do_turn ) {
        const safe_reference<Creature> guy_ref = guy.get_safe_reference();
        ccb::sim::scripting::IDomainScriptPort &script_port =
            ccb::sim::scripting::active_domain_script_port( &wr );
        ccb::sim::scripting::DomainCallbackArgs payload = {
            {
                "creature",
                static_cast<const Creature *>( &guy )
            }
        };
        if( has_creature_do_turn ) {
            script_port.dispatch_native_hook(
                "on_creature_do_turn", payload );
            if( !guy_ref || guy.is_dead() ) {
                return;
            }
        }
        if( has_npc_do_turn ) {
            payload.front().name = "npc";
            script_port.dispatch_native_hook(
                "on_npc_do_turn", payload );
            if( !guy_ref || guy.is_dead() ) {
                return;
            }
        }
    }
    const std::chrono::steady_clock::time_point npc_t0 = std::chrono::steady_clock::now();
    // Ownership, not transport membership, decides who supplies actions.
    // Keep physical phases in the existing NPC order; a local controller
    // must not also have its move budget consumed by autonomous NPC AI.
    player_control_registry &controls = *wr.controls();
    const bool player_controlled = controls.is_claimed( guy );
    int turns = 0;
    int real_count = 0;
    const int count_limit = std::max( 10, guy.get_moves() / 64 );
    if( guy.is_mounted() ) {
        ccb::domains::character::check_mount_is_spooked( guy );
    }
    ccb::domains::maps::creature_in_field( m, guy );
    if( player_controlled ) {
        if( !controls.process_turn( guy ) ) {
            return;
        }
    } else if( !guy.has_effect( effect_npc_suspend ) && !guy.process_turn() ) {
        return;
    }
    while( !player_controlled && !guy.is_dead() && ( !guy.in_sleep_state() ||
            guy.mind().activity.id() == ACT_OPERATION ||
            guy.mind().activity.id() == ACT_MIGRATION_CANCEL ) &&
           guy.get_moves() > 0 && turns < 10 ) {
        const int moves = guy.get_moves();
        const bool has_destination = ccb::domains::character::has_destination_activity( guy );
        guy.move();
        if( moves == guy.get_moves() ) {
            // Count every time we exit npc::move() without spending any moves.
            real_count++;
            if( has_destination == ccb::domains::character::has_destination_activity( guy ) ||
                real_count > count_limit ) {
                turns++;
            }
        }
        // Turn on debug mode when in infinite loop
        // It has to be done before the last turn, otherwise
        // there will be no meaningful debug output.
        if( turns == 9 ) {
            debugmsg( "NPC '%s' entered infinite loop, npc activity id: '%s'",
                      guy.get_name(), guy.mind().activity.id().str() );
        }
    }

    // If we spun too long trying to decide what to do (without spending moves),
    // Invoke cognitive suspension to prevent an infinite loop.
    if( turns == 10 ) {
        ccb::sim::messages::push( guy.world(), _( "%s faints!" ), guy.get_name() );
        guy.reboot();
    }

    if( !guy.is_dead() ) {
        if( player_controlled ) {
            if( controls.update_body( guy ) ) {
                // Updates last_updated as well, so release/unload cannot
                // replay this interval through NPC catch-up. AI schedules
                // must not wake or redirect a player-controlled character.
                if( !update_character_environment( guy, wr ) ) {
                    return;
                }
                ccb::domains::game::finish_character_turn( guy );
            }
        } else if( !guy.npc_update_body() ) {
            return;
        }
    }

    if( remote_controlled && hooks != nullptr ) {
        hooks->finish_remote_character_turn( guy );
    }

    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        const int npc_ms = static_cast<int>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - npc_t0 ).count() );
        if( npc_ms >= 10 ) {
            hooks->mp_log( "[cdda-mp] monmove slow NPC: " + guy.get_name() +
                           " activity=" + guy.mind().activity.id().str() +
                           " " + std::to_string( npc_ms ) + "ms" );
        }
    }
}

void overmap_npc_move( ccb::sim::WorldRuntime &wr, const Character &u )
{
    std::vector<npc *> travelling_npcs;
    static constexpr int move_search_radius = 600;
    overmapbuffer &omb = ( u.world() && u.world()->overmaps() ) ? *u.world()->overmaps() :
                         *wr.overmaps();
    for( auto &elem : omb.get_npcs_near_player( move_search_radius ) ) {
        if( !elem ) {
            continue;
        }
        npc *npc_to_add = elem.get();
        // A native player supplies travel decisions even outside the local
        // action radius. Preserve the legacy network proxy path until migrated.
        if( npc_to_add->has_native_player_control() ) {
            continue;
        }
        if( ( !npc_to_add->is_active() || rl_dist( u.pos_bub(), npc_to_add->pos_bub() ) > SEEX * 2 ) &&
            npc_to_add->mission == NPC_MISSION_TRAVELLING ) {
            travelling_npcs.push_back( npc_to_add );
        }
    }
    bool npcs_need_reload = false;
    for( npc *&elem : travelling_npcs ) {
        if( elem->has_omt_destination() ) {
            if( !elem->mind().omt_path.empty() ) {
                if( rl_dist( elem->mind().omt_path.back(), elem->pos_abs_omt() ) > 2 ) {
                    // recalculate path, we got distracted doing something else probably
                    elem->mind().omt_path.clear();
                } else if( elem->mind().omt_path.back() == elem->pos_abs_omt() ) {
                    elem->mind().omt_path.pop_back();
                }
            }
            if( elem->mind().omt_path.empty() ) {
                elem->mind().omt_path = omb.get_travel_path( elem->pos_abs_omt(), elem->goal,
                                        overmap_path_params::for_npc() ).points;
                if( elem->mind().omt_path.empty() ) { // goal is unreachable, or already reached goal, reset it
                    elem->goal = npc::no_goal_point;
                }
            } else {
                elem->travel_overmap( elem->mind().omt_path.back() );
                npcs_need_reload = true;
            }
        }
        if( !elem->has_omt_destination() && calendar::once_every( &wr, 1_hours ) &&
            ccb::sim::random::chance( u.world(), 3 ) ) {
            // travelling destination is reached/not set, try different one
            elem->set_omt_destination();
        }
    }
    if( npcs_need_reload ) {
        ccb::domains::game::reload_npcs( wr );
    }
}

} // namespace do_turn_detail
