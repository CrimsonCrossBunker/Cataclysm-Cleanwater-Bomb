#include "domains/multiplayer/mp_internal.h"
#include "mp_gamestate.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <exception>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "game.h"
#include "json.h"
#include "json_loader.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "player_control.h"
#include "point.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "translations.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "character_action_guard.h"
#include "construction.h"
#include "line.h"
#include "sleep.h"
#include "mp_log.h"
#include "domains/character/char_progression_social_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static npc *helped_partner( const ccb::sim::WorldRuntime &rt, const player_activity &activity )
{
    const std::string target = activity_help_target( activity );
    if( target.empty() ) {
        return nullptr;
    }
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        if( session.client_host_player_id.str() == target ) {
            return mp_host_view_actor( rt );
        }
        for( const auto &entry : session.client_player_views ) {
            if( entry.first.str() == target ) {
                return mp_loaded_actor( rt, entry.second->actor );
            }
        }
    } else {
        for( const auto &entry : session.remote_players ) {
            cata_mp::remote_player_session const &peer = *entry.second;
            if( peer.connected && !peer.detach_pending && peer.credentials.id.str() == target ) {
                return mp_remote_actor( rt, *entry.second );
            }
        }
    }
    return nullptr;
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

std::string activity_help_target( const player_activity &activity )
{
    return activity.id().str() == "ACT_HELP_PARTNER" && !activity.str_values.empty() ?
           activity.str_values.front() : std::string();
}

int mp_compute_activity_pct( const ccb::sim::WorldRuntime &rt, const player_activity &act )
{
    if( !act ) {
        return 0;
    }
    // Helper activity: mirror the partner's reported progress so both sides
    // display the same percent.  ACT_HELP_PARTNER uses a long fallback
    // duration on assign (since craft/vehicle leave moves_total=0), which
    // would otherwise read 1% throughout the entire help.  Check this BEFORE
    // the moves_total branch.
    static const activity_id ACT_HELP_PARTNER_ID( "ACT_HELP_PARTNER" );
    if( act.id() == ACT_HELP_PARTNER_ID ) {
        const npc *target = helped_partner( rt, act );
        return target ? mp_partner_observation( rt, target->getID() ).partner_activity_pct : 0;
    }
    // Standard path — works for ACT_WAIT and any other actor that sets
    // moves_total properly.
    if( act.moves_total > 0 ) {
        const int done = act.moves_total - act.moves_left;
        return std::clamp( done * 100 / act.moves_total, 0, 100 );
    }
    // Crafting: progress lives in the craft item's item_counter (scale of
    // 100,000 per percent, max 10,000,000).  Same calculation as SP's
    // tname display (`"%s (%d%%)"`).
    static const activity_id ACT_CRAFT_ID( "ACT_CRAFT" );
    static const activity_id ACT_LONG_CRAFT_ID( "ACT_LONG_CRAFT" );
    if( act.id() == ACT_CRAFT_ID || act.id() == ACT_LONG_CRAFT_ID ) {
        if( !act.targets.empty() && act.targets[0] ) {
            const item *it = act.targets[0].get_item();
            if( it && it->is_craft() ) {
                return std::clamp( it->item_counter / 100000, 0, 100 );
            }
        }
    }
    // Construction: progress lives in the partial_con counter at the build tile
    // (same 10,000,000 = 100% scale as crafting), held in the build actor, not in
    // moves_total — which the actor pins to 1, so the moves_total branch reads 0%.
    if( act.actor ) {
        if( const std::optional<int> counter = act.actor->explicit_progress_counter(
                rt.current_map() ) ) {
            return std::clamp( *counter / 100000, 0, 100 );
        }
    }
    return 0;
}

// STEP3-LEGACY-WRAPPER
int mp_compute_activity_pct( const player_activity &act )
{
    return g != nullptr ? mp_compute_activity_pct( g->runtime(), act ) : 0;
}

void mp_cancel_help_if_partner_done( ccb::sim::WorldRuntime &rt )
{
    avatar &av = rt.u();
    if( !av.mind().activity || av.mind().activity.id().str() != "ACT_HELP_PARTNER" ) {
        return;
    }
    const npc *target = helped_partner( rt, av.mind().activity );
    if( target && partner_activity_accepts_help( rt, target->getID() ) ) {
        return;
    }
    mp_log( "[cdda-mp] HELP-CANCEL: partner activity ended, dropping ACT_HELP_PARTNER" );
    ccb::sim::messages::push( &rt, m_info,
                              _( "Your partner finished — you stop helping." ) );
    av.cancel_activity();
}

// STEP3-LEGACY-WRAPPER
void mp_cancel_help_if_partner_done()
{
    if( g != nullptr ) {
        mp_cancel_help_if_partner_done( g->runtime() );
    }
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

player_id partner_identity( const ccb::sim::WorldRuntime &rt, character_id actor )
{
    const avatar &u = rt.u();
    if( actor == u.getID() ) {
        return u.get_player_id();
    }
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        if( actor == session.client_host_actor.id() ) {
            return session.client_host_player_id;
        }
        for( const auto &entry : session.client_player_views ) {
            if( entry.second->actor.id() == actor ) {
                return entry.first;
            }
        }
    } else if( const auto *recipient = session.find_remote( actor ) ) {
        return recipient->credentials.id;
    }
    return {};
}

// WAVE2-CROSS-SHARD
player_id partner_identity( character_id actor )
{
    return g != nullptr ? partner_identity( g->runtime(), actor ) : player_id();
}

std::string client_partner_action( ccb::sim::WorldRuntime &rt,
                                   const std::string &action, character_id target )
{
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", action );
    out.member( "target_player", partner_identity( rt, target ).str() );
    out.end_object();
    return client_enrich_action( rt, encoded.str() );
}

// WAVE2-CROSS-SHARD
std::string client_partner_action( const std::string &action, character_id target )
{
    return g != nullptr ? client_partner_action( g->runtime(), action, target ) : std::string();
}

bool is_host_waiting_for_client( const world_session &session )
{
    return session.host_waiting_for_clients;
}

// STEP3-LEGACY-WRAPPER
bool is_host_waiting_for_client()
{
    return is_host_waiting_for_client( mp_session() );
}

bool client_acted_this_turn( const world_session &session )
{
    return !remote_turns_pending( session );
}

// STEP3-LEGACY-WRAPPER
bool client_acted_this_turn()
{
    return client_acted_this_turn( mp_session() );
}

bool partner_in_interactive_activity( const ccb::sim::WorldRuntime &rt )
{
    const peer_observation &obs = mp_partner_observation( rt );
    return !obs.partner_activity.empty() && !is_passive_activity( obs.partner_activity );
}

// STEP3-LEGACY-WRAPPER
bool partner_in_interactive_activity()
{
    return g != nullptr && partner_in_interactive_activity( g->runtime() );
}

bool is_partner_in_wait_activity( const ccb::sim::WorldRuntime &rt, character_id target )
{
    if( is_client_mode( *rt.multiplayer_session() ) ) {
        return is_wait_activity( mp_partner_observation( rt, target ).partner_activity );
    }
    if( !target.is_valid() ) {
        if( const npc *partner = get_partner_npc( rt ) ) {
            target = partner->getID();
        }
    }
    auto *peer = rt.multiplayer_session()->find_remote( target );
    const npc *actor = peer ? mp_remote_actor( rt, *peer ) : nullptr;
    return actor && is_wait_activity( actor->mind().activity.id().str() );
}

// STEP3-LEGACY-WRAPPER
bool is_partner_in_wait_activity( character_id target )
{
    return g != nullptr && is_partner_in_wait_activity( g->runtime(), target );
}

bool is_partner_helping( const ccb::sim::WorldRuntime &rt, character_id helper,
                         character_id worker )
{
    const player_id target = partner_identity( rt, worker );
    if( !target.valid() || helper == worker ) {
        return false;
    }
    if( helper == rt.u().getID() ) {
        return activity_help_target( rt.u().mind().activity ) == target.str();
    }
    const peer_observation &observation = mp_partner_observation( rt, helper );
    return observation.partner_activity == "ACT_HELP_PARTNER" &&
           observation.partner_help_target == target.str();
}

// WAVE2-CROSS-SHARD
bool is_partner_helping( character_id helper, character_id worker )
{
    return g != nullptr && is_partner_helping( g->runtime(), helper, worker );
}

bool start_helping_partner( ccb::sim::WorldRuntime &rt, character_id target )
{
    const npc *partner = get_partner_npc( rt, target );
    const player_id identity = partner_identity( rt, target );
    avatar &helper = rt.u();
    if( !partner || !identity.valid() || !partner_activity_accepts_help( rt, target ) ||
        partner->posz() != helper.posz() || rl_dist( partner->pos_abs(), helper.pos_abs() ) > 1 ) {
        return false;
    }
    const int total = partner_activity_moves_total( rt, target );
    player_activity help( activity_id( "ACT_HELP_PARTNER" ), total > 0 ? total : 1'000'000 );
    help.str_values.push_back( identity.str() );
    helper.assign_activity( help );
    return true;
}

// STEP3-LEGACY-WRAPPER
bool start_helping_partner( character_id target )
{
    return g != nullptr && start_helping_partner( g->runtime(), target );
}

bool partner_activity_accepts_help( const ccb::sim::WorldRuntime &rt, character_id target )
{
    // SP's helper system (get_crafting_helpers + skill/proficiency math)
    // engages for these activities.  ACT_READ is intentionally excluded:
    // its "learn alongside" semantics need a separate design pass.
    static const std::set<std::string> eligible = {
        "ACT_CRAFT",
        "ACT_LONG_CRAFT",
        "ACT_BUILD",
        "ACT_VEHICLE",
        "ACT_VEHICLE_REPAIR",
        "ACT_BUTCHER",
        "ACT_BUTCHER_FULL",
        "ACT_FIELD_DRESS",
        "ACT_QUARTER",
        "ACT_DISMEMBER",
        "ACT_SKIN",
        "ACT_DISASSEMBLE",
        "ACT_DISASSEMBLE_RECURSIVELY",
    };
    return eligible.count( mp_partner_observation( rt, target ).partner_activity ) > 0;
}

// STEP3-LEGACY-WRAPPER
bool partner_activity_accepts_help( character_id target )
{
    return g != nullptr && partner_activity_accepts_help( g->runtime(), target );
}

int partner_activity_moves_total( const ccb::sim::WorldRuntime &rt, character_id target )
{
    return mp_partner_observation( rt, target ).partner_activity_moves_total;
}

// STEP3-LEGACY-WRAPPER
int partner_activity_moves_total( character_id target )
{
    return g != nullptr ? partner_activity_moves_total( g->runtime(), target ) : 0;
}

int partner_activity_pct( const ccb::sim::WorldRuntime &rt )
{
    const avatar &u = rt.u();
    if( u.mind().activity.id().str() == "ACT_HELP_PARTNER" ) {
        const npc *target = helped_partner( rt, u.mind().activity );
        return target ? mp_partner_observation( rt, target->getID() ).partner_activity_pct : 0;
    }
    return mp_partner_observation( rt ).partner_activity_pct;
}

// STEP3-LEGACY-WRAPPER
int partner_activity_pct()
{
    return g != nullptr ? partner_activity_pct( g->runtime() ) : 0;
}

bool mp_in_burst_mode( const ccb::sim::WorldRuntime &rt )
{
    // Both sides committed to non-interactive activities (neither needs
    // user input this turn).  Skip the lockstep throttle so the calendar
    // doesn't crawl at 1 turn/sec when nobody is actually playing.
    const world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) && !is_client_mode( session ) ) {
        return false;
    }
    if( !rt.u().mind().activity ) {
        return false;
    }
    if( mp_partner_observation( rt ).partner_activity.empty() ) {
        return false;
    }
    return true;
}

// STEP3-LEGACY-WRAPPER
bool mp_in_burst_mode()
{
    return g != nullptr && mp_in_burst_mode( g->runtime() );
}

bool tap_waiting_partner( const Character &who, Character &target )
{
    const character_action_guard lifetime( target );
    if( !lifetime || &who == &target || who.posz() != target.posz() ||
        rl_dist( who.pos_abs(), target.pos_abs() ) > 1 ||
        !is_wait_activity( target.mind().activity.id().str() ) ) {
        return false;
    }
    const std::string name = who.get_name();
    const character_id id = target.getID();
    target.cancel_activity();
    if( lifetime ) {
        target.add_msg_if_player( _( "%s taps you on the shoulder, snapping you out of your wait." ),
                                  name );
        ccb::sim::WorldRuntime *const rt = target.world() != nullptr ? target.world() : who.world();
        if( rt != nullptr ) {
            world_session &session = *rt->multiplayer_session();
            if( auto *peer = session.find_remote( id ) ) {
                peer->observation.partner_activity = target.mind().activity ?
                                                     target.mind().activity.id().str() : "";
                if( const auto server = get_active_server( session ) ) {
                    server->post_send( peer->admission, serialize_remote_player_state( *rt, *peer ) + "\n" );
                }
            }
        }
    }
    return true;
}

void mark_partner_swap_pending( ccb::sim::WorldRuntime &rt, character_id target )
{
    if( auto *recipient = rt.multiplayer_session()->find_remote( target ) ) {
        recipient->turn.pending_partner_swap = true;
        recipient->turn.swap_from = rt.u().identity().name;
    }
}

// STEP3-LEGACY-WRAPPER
void mark_partner_swap_pending( character_id target )
{
    if( g != nullptr ) {
        mark_partner_swap_pending( g->runtime(), target );
    }
}

void mark_partner_push_pending( ccb::sim::WorldRuntime &rt, character_id target )
{
    if( auto *recipient = rt.multiplayer_session()->find_remote( target ) ) {
        recipient->turn.pending_partner_push = true;
        recipient->turn.push_from = rt.u().identity().name;
    }
}

// STEP3-LEGACY-WRAPPER
void mark_partner_push_pending( character_id target )
{
    if( g != nullptr ) {
        mark_partner_push_pending( g->runtime(), target );
    }
}
npc *get_partner_npc( const ccb::sim::WorldRuntime &rt, character_id target )
{
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        npc *nearest = mp_host_view_actor( rt );
        if( target.is_valid() && nearest && nearest->getID() == target ) {
            return nearest;
        }
        for( const auto &entry : session.client_player_views ) {
            npc *actor = mp_loaded_actor( rt, entry.second->actor );
            if( target.is_valid() && actor && actor->getID() == target ) {
                return actor;
            }
            if( actor && ( !nearest || rl_dist( actor->pos_abs(), rt.u().pos_abs() ) <
                           rl_dist( nearest->pos_abs(), rt.u().pos_abs() ) ) ) {
                nearest = actor;
            }
        }
        return target.is_valid() ? nullptr : nearest;
    }
    if( target.is_valid() ) {
        auto *recipient = session.find_remote( target );
        return recipient ? mp_remote_actor( rt, *recipient ) : nullptr;
    }
    npc *nearest = nullptr;
    for( const auto &entry : session.remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        if( !recipient.connected || recipient.detach_pending ) {
            continue;
        }
        npc *actor = mp_remote_actor( rt, recipient );
        if( actor && ( !nearest || rl_dist( actor->pos_abs(), rt.u().pos_abs() ) <
                       rl_dist( nearest->pos_abs(), rt.u().pos_abs() ) ) ) {
            nearest = actor;
        }
    }
    return nearest;
}

// STEP3-LEGACY-WRAPPER
npc *get_partner_npc( character_id target )
{
    return g != nullptr ? get_partner_npc( g->runtime(), target ) : nullptr;
}

bool is_partner_npc( const ccb::sim::WorldRuntime &rt, character_id id )
{
    if( !id.is_valid() || rt.creatures() == nullptr ) {
        return false;
    }
    const npc *actor = rt.creatures()->critter_by_id<npc>( id );
    if( !actor ) {
        return false;
    }
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        if( id == session.client_host_actor.id() &&
            session.client_host_actor.owns_instance( actor, *rt.npc_lifetimes() ) ) {
            return true;
        }
        for( const auto &entry : session.client_player_views ) {
            const actor_binding &binding = entry.second->actor;
            if( binding.id() == id &&
                binding.owns_instance( actor, *rt.npc_lifetimes() ) ) {
                return true;
            }
        }
        return false;
    }
    const auto *recipient = session.find_remote( id );
    const bool controlled = actor->world() != nullptr && actor->world()->controls() != nullptr ?
                            actor->world()->controls()->controlled( *actor ) : actor->has_native_player_control();
    return recipient && controlled &&
           recipient->actor.owns_instance( actor, *rt.npc_lifetimes() );
}

// WAVE2-CROSS-SHARD
bool is_partner_npc( character_id id )
{
    return g != nullptr && is_partner_npc( g->runtime(), id );
}

bool is_client_host_at( const ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &abs )
{
    const world_session &session = *rt.multiplayer_session();
    if( !session.client_host_spawned || !session.client_host_actor.id().is_valid() ) {
        return false;
    }
    npc *hnpc = mp_host_view_actor( rt );
    if( !hnpc ) {
        return false;
    }
    const map &here = ( hnpc->world() != nullptr &&
                        hnpc->world()->active_map_context() != nullptr ) ? hnpc->world()->current_map() :
                      rt.current_map();
    return here.get_abs( hnpc->pos_bub() ) == abs;
}

// WAVE2-CROSS-SHARD
bool is_client_host_at( const tripoint_abs_ms &abs )
{
    return g != nullptr && is_client_host_at( g->runtime(), abs );
}

bool client_suppress_self_gravity( const Character &who )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    if( rt == nullptr || !is_client_mode( *rt->multiplayer_session() ) ||
        &who != &rt->u() ) {
        return false;
    }
    // The host already validated this z-transition on the proxy NPC (e.g. proxy
    // landed on a passable t_ramp_down_low) and dictated our new position via
    // teleport.  Our local map at the destination z is a lagging shadow that may
    // still read t_open_air, so trusting our own gravity check here means falling
    // through a bridge deck the host knows is solid.  Defer entirely to the host.
    mp_log( "[cdda-mp] gravity: suppressed client avatar self-fall at z=" +
            std::to_string( who.pos_abs().z() ) );
    return true;
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
