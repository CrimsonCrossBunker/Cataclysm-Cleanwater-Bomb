#include "domains/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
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
#include "game.h"
#include "json.h"
#include "json_loader.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "creature_tracker.h"
#include "creature.h"
#include "effect.h"
#include "do_turn.h"
#include "inventory.h"
#include "line.h"
#include "map_scale_constants.h"
#include "map_simulation_regions.h"
#include "monster.h"
#include "sleep.h"
#include "sim/world/world_runtime.h"
#include "worldfactory.h"
#include "mp_pickup.h"
#include "mp_log.h"
#include "type_id.h"

#include "current_map.h"
#include "mp_queue.h"
#include "mtype.h"
#include "domains/game/sim_world.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static const efftype_id effect_sleep( "sleep" );

static void activate_resident_region( map &terrain )
{
    map &primary = terrain.world() != nullptr ? terrain.bubble_map() : g->sim_world().m;
    const map_simulation_regions loaded = mp_session().simulation_regions( primary );
    const swap_map context( terrain );
    g->load_npcs( &terrain );
    terrain.spawn_monsters( true, true, &loaded );
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void grant_remote_turn( remote_player_session &recipient )
{
    if( !recipient.connected || recipient.detach_pending ) {
        return;
    }
    npc *remote = mp_remote_actor( recipient );
    if( !remote ) {
        recipient.turn.granted_this_turn = false;
        const npc *retained = recipient.actor.retained( g->npc_lifetimes() );
        if( retained && !retained->is_dead_state() ) {
            // Temporary unload or removal from the tracker is not death. Do
            // not grant actions until native loading restores this same actor.
            return;
        }

        // If we previously had a live proxy and it's now gone, treat it as a
        // death (monsters on the host's side killed the NPC representing the
        // client).  Notify the client cleanly so they get a "You died." flow
        // instead of a silent "Lost connection to server" 20 seconds later
        // when something else times out.  Then tear down the host-side state.
        if( recipient.turn.proxy_was_alive ) {
            mp_log( "[cdda-mp] PROXY-DIED: notifying client and disconnecting" );
            if( auto srv = get_active_server() ) {
                srv->post_send( recipient.admission, "{\"type\":\"you_died\"}\n" );
                // Brief flush window so the packet leaves before the socket
                // is torn down — same pattern as notify_client_host_died.
                std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
            }
            recipient.turn.proxy_was_alive = false;
            remove_remote_player( recipient );
        }
        return;
    }
    recipient.turn.proxy_was_alive = true;
    const bool sleeping = remote->has_effect( effect_sleep );
    if( !sleeping && recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn ) {
        return; // An outstanding grant must be consumed before another is issued.
    }
    if( sleeping ) {
        recipient.turn.remote_moves = std::min( 0, recipient.turn.remote_moves );
        remote->set_moves( recipient.turn.remote_moves );
    }
    recipient.turn.client_acted_this_turn = false;
    // The native character phase already replenished AP and applied effect
    // penalties. Grant that resulting budget, including carried action debt.
    recipient.turn.granted_this_turn = ( recipient.turn.remote_moves > 0 );
    if( recipient.turn.granted_this_turn ) {
        recipient.turn.grant_seq = ++mp_session().grant_sequence;
    }
    const ccb::sim::WorldRuntime &rt = g->runtime();
    const player_activity &ha = rt.u().mind().activity;
    // turn= is the shared game clock (the client logs calendar_turn in its state
    // packets) — use it to align the host and client logs by game turn, immune to
    // wall-clock skew.  Safe to read here: grant_client_turn runs on the game
    // thread.
    mp_log( "[cdda-mp] grant_client_turn: remote_moves=" + std::to_string(
                recipient.turn.remote_moves ) +
            " seq=" + std::to_string( recipient.turn.grant_seq ) +
            " turn=" + std::to_string( to_turn<int>( calendar::now( rt ) ) ) +
            " host_act=" + ( ha ? ha.id().str() : "none" ) );
    // The owned-character world phase regenerates stamina once, independently
    // of grant delivery or AP debt; do not regenerate it again here.
    auto srv = get_active_server();
    if( srv ) {
        // NOTE: do NOT throttle this broadcast during fast-forward. The grant
        // itself (g_remote_moves / g_grant_seq) is delivered to the client INSIDE
        // serialize_remote_player_state — skipping the broadcast skips the grant,
        // which starved the client of grants and deadlocked both sides (client
        // waits for a grant that never comes; host waits for its ack). The FF
        // wire-flood/drift needs a fix that throttles only the heavy map/state
        // delta while still delivering every grant — reverted 2026-06-21.
        // Send map terrain BEFORE the position update so the client's
        // MAPBUFFER already has correct tiles (e.g. bridge deck at z=1)
        // by the time client_teleport_avatar fires update_map.  If map_sync
        // arrives after remote_player_state the client loads stale disk tiles
        // (t_open_air) first, gravity_check fires, and the client falls.
        const std::string mapm = build_map_sync( recipient );
        if( !mapm.empty() ) {
            srv->post_send( recipient.admission, mapm + "\n" );
        }
        srv->post_send( recipient.admission, serialize_remote_player_state( recipient ) + "\n" );
        // Stream the host's overmap region so the client's far-map (cities/
        // roads/biomes) matches instead of its own non-deterministic regen.
        // Returns "" unless this is the first sync or the host moved a step,
        // so it's cheap on the steady-state path.
        const std::string om = build_overmap_sync( recipient );
        if( !om.empty() ) {
            srv->post_send( recipient.admission, om + "\n" );
        }
    }
}

bool remote_turns_pending()
{
    for( const auto &entry : mp_session().remote_players ) {
        remote_player_session &recipient = *entry.second;
        if( recipient.connected && !recipient.detach_pending &&
            recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn ) {
            const npc *actor = mp_remote_actor( recipient );
            if( actor && !actor->has_effect( effect_sleep ) ) {
                return true;
            }
        }
    }
    return false;
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void refresh_resident_regions( bool before_primary_relocation )
{
    map &primary = g->runtime().current_map();
    if( !is_hosting() || !primary.is_reality_bubble() ) {
        return;
    }
    world_session &session = mp_session();
    if( session.refreshing_regions || ( session.remote_players.empty() && !session.has_regions() ) ) {
        return;
    }
    const restore_on_out_of_scope restore_refresh( session.refreshing_regions );
    session.refreshing_regions = true;
    const point_abs_sm primary_center =
        primary.get_abs_sub().xy() + point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
    std::set<player_id> keep;
    bool coverage_changed = false;
    for( const auto &entry : session.remote_players ) {
        remote_player_session &peer = *entry.second;
        const npc *const actor = mp_remote_actor( peer );
        if( !actor ) {
            continue;
        }
        const tripoint_abs_sm center = actor->pos_abs_sm();
        const int distance = square_dist( center.xy(), primary_center );
        resident_region *region = session.find_region( peer.credentials.id );
        if( !before_primary_relocation && distance < HALF_MAPSIZE - ( region ? 3 : 2 ) &&
            primary.has_loaded_submap( center ) ) {
            continue;
        }
        keep.insert( peer.credentials.id );
        if( !region ) {
            try {
                region = &session.load_region( *g, primary, peer.credentials.id, center );
            } catch( const std::exception &error ) {
                mp_log_host( std::string( "[ccb-mp] could not open guest region: " ) + error.what() );
                continue;
            }
            activate_resident_region( *region->terrain );
            coverage_changed = true;
            continue;
        }
        const tripoint_abs_sm current = region->terrain->get_abs_sub() +
                                        point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
        if( current != center ) {
            session.recenter_region( primary, *region, center );
            activate_resident_region( *region->terrain );
            coverage_changed = true;
        }
    }
    for( const auto &entry : session.active_regions() ) {
        const player_id player = entry.get().player;
        if( keep.count( player ) == 0 ) {
            session.retire_region( primary, player );
            coverage_changed = true;
        }
    }
    if( coverage_changed ) {
        g->unload_creatures_outside_resident_maps();
    }
}

bool prepare_remote_character_turn( npc &actor )
{
    if( is_client_mode() ) {
        return false;
    }
    auto *peer = mp_session().find_remote( actor.getID() );
    if( !peer || mp_remote_actor( *peer ) != &actor ) {
        return false;
    }
    actor.set_moves( peer->turn.remote_moves );
    if( peer->player_state_initialized ) {
        peer->inventory_before_turn = capture_inventory_turn( actor );
    }
    return true;
}

void finish_remote_character_turn( npc &actor )
{
    if( auto *peer = mp_session().find_remote( actor.getID() ) ) {
        if( peer->actor.owns_instance( &actor, g->npc_lifetimes() ) ) {
            peer->turn.remote_moves = actor.get_moves();
            if( peer->inventory_before_turn ) {
                const auto update = make_inventory_turn_update( actor, *peer->inventory_before_turn,
                    peer->pickup );
                peer->inventory_before_turn.reset();
                if( update ) {
                    if( const auto server = get_active_server() ) {
                        server->post_send( peer->admission, *update + "\n" );
                    }
                }
            }
        }
    }
}

void grant_client_turn()
{
    // Capture the world seed each host turn (game-thread read of g->get_seed())
    // so the network thread can put it in the join 'welcome' without touching
    // game state. Runs before the connected-check so it's current the moment a
    // client joins. Seed is constant for a session; the store is idempotent.
    mp_session().host_info.seed = g->get_seed();
    mp_session().host_info.north_america_world = g->sim_world().north_america_world;
    // Capture the host avatar's OMT for the join 'welcome' so a client spawns into
    // the host's area, not its own scenario start_location.
    mp_capture_host_omt( g->runtime().u().pos_abs_omt() );
    if( WORLD *cur = g != nullptr ? g->runtime().current_world() : nullptr ) {
        mp_set_host_world_name( cur->world_name );
        mp_session().host_info.world = cur->identity();
    }
    // Cache the host's character name for the join 'welcome' so the client's
    // join dialog can show whose game it is. Runs before the connected-check so
    // it's current the moment a client probes.
    mp_set_host_player_name( g->runtime().u().identity().name );
    mp_session().hosting.update_welcome( mp_session().host_info );
    for( auto it = mp_session().remote_players.begin(); it != mp_session().remote_players.end(); ) {
        cata_mp::remote_player_session &recipient = *it++->second;
        grant_remote_turn( recipient );
    }
}

void wait_for_client_action()
{
    // Every admitted player with a positive action budget must finish this
    // turn. A reply, disconnect or AP debt affects only its own participant.
    process_mp_events();
    if( !remote_turns_pending() ) {
        return;
    }
    mp_session().host_waiting_for_clients = true;
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::string previous_activity = g->runtime().u().mind().activity ?
                                    g->runtime().u().mind().activity.id().str() : "";
    while( g->sim_world().uquit == QUIT_NO && remote_turns_pending() ) {
        get_mp_queue().wait_for_event( std::chrono::milliseconds( 16 ) );
        process_mp_events();
        if( !remote_turns_pending() ) {
            break;
        }
        const std::string activity = g->runtime().u().mind().activity ?
                                     g->runtime().u().mind().activity.id().str() : "";
        if( activity != previous_activity ) {
            host_broadcast_post_action();
            previous_activity = activity;
        }
        // Keep zoom, activity cancellation and window events responsive without
        // introducing a blocking gameplay input poll into the network wait.
        ccb::sim::session::pump_input_events();
        handle_key_blocking_activity( 16 );
        ccb::sim::session::ensure_mp_hud();
        ccb::sim::session::pump_input_events();
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if( std::chrono::duration_cast<std::chrono::milliseconds>(
                now - mp_session().presentation.last_redraw ).count() > 100 ) {
            ccb::sim::session::redraw_viewport();
            mp_session().presentation.last_redraw = now;
        }
    }
    mp_session().host_waiting_for_clients = false;
    mp_session().host_wait_elapsed_ms = static_cast<int>(
                                            std::chrono::duration_cast<std::chrono::milliseconds>(
                                                    std::chrono::steady_clock::now() - start ).count() );
    ccb::sim::session::invalidate_main_ui();
    ccb::sim::session::redraw_viewport();
}
bool host_is_in_wait_activity()
{
    if( !is_hosting() ) {
        return false;
    }
    return is_wait_activity( g->runtime().u().mind().activity.id().str() );
}

bool should_advance_calendar()
{
    return !is_client_mode();
}

bool client_begin_simulation_turn()
{
    client_turn_state &turn = mp_session().client_turn;
    if( !is_client_mode() || turn.observed_host_turn <= turn.processed_host_turn ) {
        return false;
    }
    turn.processed_host_turn = turn.observed_host_turn;
    return true;
}

bool is_passive_activity( const std::string &activity_id_str )
{
    // Activities where the avatar is committed turn-after-turn without
    // per-turn user input.  Once entered, SP's activity_actor::do_turn ticks
    // the activity on every game turn at machine speed.  Excludes:
    //  - ACT_AIM, ACT_AUTOATTACK, ACT_AUTODRIVE — interactive
    //  - ACT_NULL / empty — not in an activity
    static const std::set<std::string> passive = {
        "ACT_CRAFT", "ACT_LONG_CRAFT", "ACT_DISASSEMBLE", "ACT_DISMEMBER",
        "ACT_READ",
        "ACT_EAT", "ACT_DRINK", "ACT_CONSUME", "ACT_CONSUME_DRINK_MENU",
        "ACT_CONSUME_FOOD_MENU", "ACT_CONSUME_MEDS_MENU",
        "ACT_BUTCHER", "ACT_BUTCHER_FULL", "ACT_FIELD_DRESS",
        "ACT_SKIN", "ACT_DISSECT", "ACT_QUARTER",
        "ACT_CONSTRUCTION", "ACT_BUILD",
        "ACT_VEHICLE", "ACT_VEHICLE_REPAIR",
        "ACT_WORKOUT_LIGHT", "ACT_WORKOUT_MODERATE", "ACT_WORKOUT_ACTIVE",
        "ACT_WORKOUT_HARD", "ACT_WORKOUT",
        "ACT_FORAGE", "ACT_FISH",
        "ACT_FILL_LIQUID", "ACT_PICKUP", "ACT_MOVE_ITEMS",
        "ACT_WAIT", "ACT_WAIT_STAMINA", "ACT_WAIT_WEATHER", "ACT_WAIT_FOLLOWERS", "ACT_WAIT_NPC",
        "ACT_SLEEP", "ACT_TRY_SLEEP", "ACT_FIRSTAID",
        "ACT_HELP_PARTNER",
    };
    return passive.count( activity_id_str ) > 0;
}

bool should_fast_forward()
{
    if( !is_hosting() && !is_client_mode() ) {
        return false;
    }
    const avatar &u = g->runtime().u();
    const player_activity &activity = u.mind().activity;
    if( !u.has_effect( effect_sleep ) &&
        ( !activity || !is_passive_activity( activity.id().str() ) ) ) {
        return false;
    }
    if( is_client_mode() ) {
        // The client cannot infer group readiness from the host alone.
        return mp_session().client_turn.group_fast_forward;
    }
    bool participants = false;
    for( const auto &entry : mp_session().remote_players ) {
        remote_player_session &recipient = *entry.second;
        if( !recipient.connected || recipient.detach_pending ) {
            continue;
        }
        participants = true;
        const npc *actor = mp_remote_actor( recipient );
        if( !actor ) {
            return false;
        }
        if( actor->has_effect( effect_sleep ) ) {
            continue;
        }
        const bool passive = actor->mind().activity ? is_passive_activity( actor->mind().activity.id().str() ) :
                             recipient.observation.partner_activity == "ACT_HELP_PARTNER";
        if( !passive ) {
            return false;
        }
    }
    return participants;
}
void mp_log_safemode_check( int newseen, int mostseen, int safe_mode )
{
    if( !is_client_mode() && !is_hosting() ) {
        return;
    }
    avatar &u = g->runtime().u();
    const tripoint_abs_ms apos = u.pos_abs();
    int nearest = 9999;
    bool nearest_synced = false;
    std::string nearest_id;
    for( const auto &ptr : ( u.world() != nullptr ? u.world() :
                             &g->runtime() )->creatures()->get_monsters_list() ) {
        monster *mon = ptr.get();
        if( !mon || mon->is_dead() ) {
            continue;
        }
        if( u.attitude_to( *mon ) != Creature::Attitude::HOSTILE ) {
            continue;
        }
        const tripoint_abs_ms mp = mon->pos_abs();
        const int d = std::max( std::abs( mp.x() - apos.x() ), std::abs( mp.y() - apos.y() ) );
        if( d < nearest ) {
            nearest = d;
            nearest_synced = ( is_client_mode() ?
                               mp_session().replication.client.monsters.known_id( *mon ) :
                               mp_session().replication.entity_ids.known_id( *mon ) ) != 0;
            nearest_id = mon->type->id.str();
        }
    }
    // Throttle: only emit when something meaningful changed, else FF (200 turns/sec)
    // floods the 10MB log.
    if( newseen == mp_session().presentation.last_newseen &&
        nearest == mp_session().presentation.last_nearest &&
        safe_mode == mp_session().presentation.last_safe ) {
        return;
    }
    mp_session().presentation.last_newseen = newseen;
    mp_session().presentation.last_nearest = nearest;
    mp_session().presentation.last_safe = safe_mode;
    mp_log( "[cdda-mp] SAFEMODE-CHK side=" + std::string( is_client_mode() ? "client" : "host" ) +
            " act=" + ( u.mind().activity ? u.mind().activity.id().str() : std::string( "none" ) ) +
            " newseen=" + std::to_string( newseen ) +
            " mostseen=" + std::to_string( mostseen ) +
            " safe_mode=" + std::to_string( safe_mode ) +
            " nearest_hostile=" + ( nearest == 9999 ? std::string( "none" ) :
                                    ( nearest_id + "@d" + std::to_string( nearest ) +
                                      ( nearest_synced ? "(synced)" : "(PHANTOM)" ) ) ) );
}

void set_last_monmove_ms( int ms )
{
    mp_session().last_monmove_ms = ms;
}

void set_last_host_action_label( const std::string &label )
{
    // Normalize directional action_ident() output ("RIGHT", "LEFTUP", etc.)
    // into the client's "move:DIR" format so the HUD's "Queued" row reads
    // identically on both ends.  Non-movement labels pass through unchanged.
    static const std::unordered_map<std::string, std::string> dir_map = {
        { "UP", "move:n" },  { "DOWN", "move:s" },
        { "LEFT", "move:w" }, { "RIGHT", "move:e" },
        { "LEFTUP", "move:nw" }, { "RIGHTUP", "move:ne" },
        { "LEFTDOWN", "move:sw" }, { "RIGHTDOWN", "move:se" },
        { "LEVEL_UP", "move:up" }, { "LEVEL_DOWN", "move:down" },
    };
    const auto it = dir_map.find( label );
    mp_session().presentation.last_host_action_label = ( it != dir_map.end() ) ? it->second : label;
}

void notify_client_host_died()
{
    auto srv = get_active_server();
    if( !srv ) {
        return;
    }
    srv->post_broadcast( "{\"type\":\"host_died\"}\n" );
    // Brief pause so the packet flushes before the death screen takes focus.
    std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
}

// A guest's quicksave only stores their local exploration memory. The host
// handles the separate request to persist authoritative character and world state.
void mp_after_quicksave()
{
    if( is_host_mode() && is_hosting() ) {
        ccb::sim::messages::push( mp_session().world(), m_good,
                                  _( "The shared world and guest characters have been saved." ) );
    } else if( is_client_mode() ) {
        ccb::sim::messages::push( mp_session().world(), m_info,
                                  _( "Asking the host to save the shared world and your character…" ) );
        client_send( R"({"type":"action","action":"save_request"})" );
    }
}

void mp_notify_session_ending()
{
    if( is_host_mode() ) {
        auto srv = get_active_server();
        if( srv ) {
            srv->post_broadcast( "{\"type\":\"session_ending\",\"from\":\"host\"}\n" );
            mp_log( "[cdda-mp] SESSION-END: host notified client" );
        }
    } else if( is_client_mode() ) {
        // Wrapped as an action so handle_remote_action()'s dispatcher sees it.
        client_send( R"({"type":"action","action":"session_ending","from":"client"})" );
        mp_log( "[cdda-mp] SESSION-END: client notified host" );
    } else {
        return;
    }
    // Retain the existing grace interval for the session-ending notification.
    std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );

    // The owner does not return until the server worker and its transport
    // have stopped. No detached thread or timed polling may outlive the world.
    mp_session().hosting.stop();

    // Drop the co-op HUD so the next session re-creates it fresh.  g_mp_hud /
    // edge adaptors register against the current
    // screen; carrying them across a return-to-main-menu leaves stale adaptors
    // that never draw — no co-op panel / turn-stripes on a second session.
    ccb::sim::session::reset_mp_hud();
    mp_log( "[cdda-mp] SESSION-END: co-op HUD reset" );
}

void mp_tick_proxy_activity( npc &guy )
{
    // No activity → nothing to do.  Most turns this is the no-op path.
    if( !guy.mind().activity || owns_inventory_activity( guy ) ) {
        return;
    }
    // Give the activity a single step's worth of move budget so per-item
    // costs in move_items_activity_actor::do_turn (and similar) can charge
    // and exit at moves<=0.  Save+restore around the call so subsequent
    // move-handler logic isn't surprised by an unexpected proxy moves value.
    const int saved = guy.get_moves();
    guy.set_moves( 100 );
    const std::string before = guy.mind().activity ? guy.mind().activity.id().str() : std::string( "none" );
    guy.mind().activity.do_turn( guy );
    const std::string after = guy.mind().activity ? guy.mind().activity.id().str() : std::string( "none" );
    guy.set_moves( saved );
    mp_log( "[cdda-mp] PROXY-ACT-TICK: proxy '" + guy.identity().name +
            "' before=" + before + " after=" + after +
            " hauling=" + std::to_string( guy.is_hauling() ) +
            " haul_list_size=" + std::to_string( guy.inventory_state().haul_list.size() ) );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
