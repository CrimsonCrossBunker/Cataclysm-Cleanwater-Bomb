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
#include "character.h"
#include "coordinates.h"
#include "game.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "npc.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "city.h"
#include "inventory.h"
#include "line.h"
#include "tileray.h"
#include "vehicle.h"
#include "mp_protocol.h"
#include "mp_pickup.h"
#include "mp_log.h"

#include "message_routing.h"
#include "mp_queue.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static void mp_rewrite_first_to_third( std::string &s, const std::string &subject )
{
    if( subject.empty() ) {
        return;
    }
    const std::string possessive = subject + "'s";

    auto replace_all = []( std::string & dst, const std::string & from, const std::string & to ) {
        if( from.empty() ) {
            return;
        }
        size_t p = 0;
        while( ( p = dst.find( from, p ) ) != std::string::npos ) {
            dst.replace( p, from.size(), to );
            p += to.size();
        }
    };

    // Possessives first — "your" before "you" so a later " you " sub doesn't
    // chew the start of "your".
    replace_all( s, " your ", " " + possessive + " " );
    replace_all( s, " Your ", " " + possessive + " " );
    replace_all( s, " yours ", " " + possessive + " " );
    replace_all( s, " yourself ", " themself " );
    if( s.size() >= 5 && s.compare( 0, 5, "Your " ) == 0 ) {
        s.replace( 0, 4, possessive );
    }

    // Mid-string "you" (lowercase, e.g., "the can hit you in the head") becomes
    // the subject name.
    replace_all( s, " you ", " " + subject + " " );

    // Leading "You " — handled last so the verb conjugation pass below can
    // assume the subject already sits at position 0.
    if( s.size() >= 4 && s.compare( 0, 4, "You " ) == 0 ) {
        s.replace( 0, 3, subject );
        // Now conjugate the verb that follows (e.g., "drop" → "drops").
        const size_t vs = subject.size() + 1; // skip "<name> "
        size_t ve = s.find( ' ', vs );
        if( ve == std::string::npos ) {
            ve = s.size();
        }
        if( ve > vs + 1 ) {
            const std::string v = s.substr( vs, ve - vs );
            std::string fixed;
            // Irregular verbs (second-person plural → third-person singular).
            // Must run before the generic "add s" rule below, otherwise
            // "have" → "haves", "do" → "dos", "are" → "ares".
            static const std::vector<std::pair<std::string, std::string>> irregulars = {
                { "have", "has" }, { "do", "does" }, { "are", "is" }, { "were", "was" },
                { "go", "goes" }, { "say", "says" }, { "Have", "has" }, { "Do", "does" },
                { "Are", "is" }, { "Were", "was" },
            };
            bool matched = false;
            for( const auto &p : irregulars ) {
                if( v == p.first ) {
                    fixed = p.second;
                    matched = true;
                    break;
                }
            }
            auto ends_with = [&]( const char *suf, size_t n ) {
                return v.size() >= n && v.compare( v.size() - n, n, suf ) == 0;
            };
            if( !matched ) {
                if( ends_with( "y", 1 ) && v.size() > 1 ) {
                    // try → tries (but not "stay" → "stays" — vowel before 'y' keeps it)
                    const char before_y = v[v.size() - 2];
                    const bool vowel_before_y = before_y == 'a' || before_y == 'e' ||
                                                before_y == 'i' || before_y == 'o' || before_y == 'u';
                    fixed = vowel_before_y ? v + "s" : v.substr( 0, v.size() - 1 ) + "ies";
                } else if( ends_with( "s", 1 ) || ends_with( "x", 1 ) || ends_with( "z", 1 ) ||
                           ends_with( "ch", 2 ) || ends_with( "sh", 2 ) ) {
                    fixed = v + "es";
                } else {
                    fixed = v + "s";
                }
            }
            s.replace( vs, ve - vs, fixed );
        }
    }
}

static void fix_you_verb( std::string &s )
{
    for( size_t p = 0; ( p = s.find( "You's ", p ) ) != std::string::npos; ) {
        s.replace( p, 6, "your " );
    }

    if( s.rfind( "You ", 0 ) != 0 ) {
        return;
    }

    const size_t vs = 4;
    size_t ve = s.find( ' ', vs );
    if( ve == std::string::npos ) {
        ve = s.size();
    }
    if( ve <= vs + 1 ) {
        return;
    }

    const std::string v = s.substr( vs, ve - vs );
    std::string fixed;

    // Irregular verbs (third-person singular → second-person plural).  These
    // must be handled before the generic "trim trailing s" rule, otherwise
    // "has" → "ha", "does" → "doe", "is" → "i".
    static const std::vector<std::pair<std::string, std::string>> irregulars = {
        { "has", "have" }, { "does", "do" }, { "is", "are" }, { "was", "were" },
        { "goes", "go" }, { "says", "say" }, { "Has", "have" }, { "Does", "do" },
        { "Is", "are" }, { "Was", "were" },
    };
    bool matched = false;
    for( const auto &p : irregulars ) {
        if( v == p.first ) {
            fixed = p.second;
            matched = true;
            break;
        }
    }
    auto ends_with = [&]( const char *suffix, size_t n ) {
        return v.size() >= n && v.compare( v.size() - n, n, suffix ) == 0;
    };
    if( !matched ) {
        if( ends_with( "ies", 3 ) ) {
            fixed = v.substr( 0, v.size() - 3 ) + "y";
        } else if( ends_with( "sses", 4 ) || ends_with( "xes", 3 ) || ends_with( "zes", 3 ) ||
                   ends_with( "ches", 4 ) || ends_with( "shes", 4 ) ) {
            fixed = v.substr( 0, v.size() - 2 );
        } else if( v.size() > 1 && v.back() == 's' ) {
            fixed = v.substr( 0, v.size() - 1 );
        } else {
            return;
        }
    }

    s.replace( vs, ve - vs, fixed );
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void flush_action_msgs( remote_player_session &recipient,  unsigned long long pre_msg,
                        const std::string &npc_name )
{
    const unsigned long long cur = Messages::size();
    if( cur <= pre_msg ) {
        return;
    }
    const size_t count = static_cast<size_t>( cur - pre_msg );
    recipient.turn.last_forwarded_msg_count = cur;  // advance watermark to avoid double-forward
    const auto new_msgs = Messages::recent_messages_for_player( count, recipient.credentials.id );
    for( const auto &[time_str, text] : new_msgs ) {
        ( void )time_str;
        // Partner swap/push/tap/join messages are host-POV (either the host's
        // own actor line "You swap places with <proxy>", or the handler's
        // observer line "<proxy> pushes you out of the way", or the join
        // announcement).  Forwarding them through the proxy-name→"You"
        // substitution below produces garbage ("You swap places with You",
        // "You pushes you out of the way").  The client renders all of these
        // locally — its own actor line for client-initiated actions, or a
        // semantic flag (partner_swapped / partner_pushed) for host-initiated
        // ones — so none of them may be forwarded here.
        if( text.find( "places with" ) != std::string::npos ||   // "swap/swaps places with"
            text.find( "pushes you out of the way" ) != std::string::npos ||
            text.rfind( "You push ", 0 ) == 0 ||
            text.find( "tries to push you" ) != std::string::npos ||
            text.find( "moves out of the way" ) != std::string::npos ||
            text.find( "has nowhere to go" ) != std::string::npos ||
            text.find( "taps you on the shoulder" ) != std::string::npos ||
            text.rfind( "You tap ", 0 ) == 0 ||
            text.find( "has connected and joined" ) != std::string::npos ) {
            continue;
        }
        // Substitute NPC name → "You" so client sees first-person messages.
        // Do NOT filter "You ..." messages here — bash/smash/interact success
        // messages are generated by map code without NPC name and must reach
        // the client.  Between-action messages (in serialize_remote_player_state)
        // are NPC-name-filtered separately.
        std::string out = text;
        if( !npc_name.empty() ) {
            // Resolve <npcname> placeholder used by melee/combat message generators
            // (e.g. player_hit_message stores "<npcname> hits X" not the real name).
            // Expand it to the real name first so the name→"You" pass below catches it.
            size_t q = 0;
            while( ( q = out.find( "<npcname>", q ) ) != std::string::npos ) {
                out.replace( q, 9, npc_name );
                q += npc_name.size();
            }
            bool did_sub = false;
            size_t p = 0;
            while( ( p = out.find( npc_name, p ) ) != std::string::npos ) {
                out.replace( p, npc_name.size(), "You" );
                p += 3;
                did_sub = true;
            }
            if( did_sub ) {
                fix_you_verb( out );
            }
        }
        mp_log( "[cdda-mp] flush_action_msgs queued: " + out );
        recipient.turn.action_msgs_pending.push_back( out );
    }
}

void mp_addressee_to_you( std::string &s, const std::string &own_name,
                          const std::string &name )
{
    if( name.empty() || name == own_name ) {
        return;
    }
    size_t p = 0;
    while( ( p = s.find( name, p ) ) != std::string::npos ) {
        const std::string repl = ( p == 0 ) ? "You" : "you";
        s.replace( p, name.size(), repl );
        p += repl.size();
    }
}

void send_post_action_state( server &host, remote_player_session &recipient )
{
    if( !recipient.connected || recipient.detach_pending ) {
        return;
    }
    if( mp_session().has_regions() ) {
        const std::string terrain = build_map_sync( recipient );
        if( !terrain.empty() ) {
            host.post_send( recipient.admission, terrain + "\n" );
        }
    }
    host.post_send( recipient.admission, serialize_remote_player_state( recipient ) + "\n" );
}

void send_inventory_activity_observers( const remote_player_session &initiator )
{
    if( const auto server = get_active_server() ) {
        const auto *patient = mp_session().find_remote( initiator.inventory_activity.healing_patient );
        for( const auto &entry : mp_session().remote_players ) {
            cata_mp::remote_player_session &observer = *entry.second;
            if( &observer != &initiator && observer.connected && !observer.detach_pending &&
                ( initiator.inventory_activity.refresh_observers || &observer == patient ) ) {
                server->post_send( observer.admission, serialize_remote_player_state( observer,
                        initiator.inventory_activity.changed_tiles ) + "\n" );
            }
        }
    }
}

// End the grant before taking a snapshot, so its owner receives moves=0
// for the current sequence and clears the acknowledgement guard.
void finish_remote_grant( remote_player_session &recipient, const char *action_name )
{
    recipient.turn.client_acted_this_turn = true;
    recipient.turn.remote_moves = 0;
    mp_log( std::string( "[cdda-mp] SRV-ACK: moves=0 (" ) + action_name
            + ") grant_seq=" + std::to_string( recipient.turn.grant_seq ) );
    // The host can still be polling other grants, so update its world view
    // and co-op HUD without waiting for the next simulation turn.
    g->invalidate_main_ui_adaptor();
}

void srv_emit_ack( remote_player_session &recipient, const char *action_name )
{
    finish_remote_grant( recipient, action_name );
    host_broadcast_post_action();
}

void publish_inventory_update( remote_player_session &recipient )
{
    if( npc *actor = mp_remote_actor( recipient ) ) {
        const std::string message = make_inventory_update( *actor, recipient.pickup );
        if( const auto server = get_active_server() ) {
            server->post_send( recipient.admission, message + "\n" );
        }
    }
}

Character *resolve_partner_target( remote_player_session &sender, const JsonObject &message )
{
    const player_id requested( message.get_string( "target_player", "" ) );
    npc *actor = mp_remote_actor( sender );
    if( !actor || !requested.valid() || requested == sender.credentials.id ) {
        return nullptr;
    }
    Character *target = nullptr;
    if( requested == get_avatar().get_player_id() ) {
        target = &get_avatar();
    } else {
        for( const auto &entry : mp_session().remote_players ) {
            cata_mp::remote_player_session &other = *entry.second;
            if( other.connected && !other.detach_pending && requested == other.credentials.id ) {
                target = mp_remote_actor( other );
                break;
            }
        }
    }
    if( !target || target->is_dead_state() || target->posz() != actor->posz() ||
        rl_dist( actor->pos_abs(), target->pos_abs() ) > 1 ) {
        return nullptr;
    }
    return target;
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void host_capture_vehmove_msgs( unsigned long long pre_msg )
{
    if( !is_hosting() || mp_session().remote_players.empty() ) {
        return;
    }
    const unsigned long long cur = Messages::size();
    mp_log( "[veh-move] host_capture_vehmove_msgs: pre=" + std::to_string( pre_msg ) +
            " cur=" + std::to_string( cur ) +
            " delta=" + std::to_string( cur > pre_msg ? cur - pre_msg : 0 ) );
    if( cur <= pre_msg ) {
        return;
    }
    for( const auto &entry : mp_session().remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        const npc *actor = mp_remote_actor( recipient );
        if( actor && actor->controlling_vehicle ) {
            for( const auto &message : Messages::recent_messages_for_player(
                     static_cast<size_t>( cur - pre_msg ), recipient.credentials.id ) ) {
                recipient.turn.action_msgs_pending.push_back( message.second );
            }
        }
    }
}

void host_broadcast_vehicle_step()
{
    if( !is_hosting() || mp_session().remote_players.empty() ) {
        return;
    }
    auto srv = get_active_server();
    if( !srv ) {
        return;
    }
    map &vmap = get_map();
    std::string vehicles_json = "[";
    bool vfirst = true;
    for( const wrapped_vehicle &wv : vmap.get_vehicles() ) {
        vehicle *v = wv.v;
        if( !v ) {
            continue;
        }
        v->ensure_uid();
        const uint32_t nid = mp_session().replication.entity_ids.assign( *v );
        const tripoint_abs_ms vabs = v->pos_abs();
        const int face_deg     = static_cast<int>( std::lround( to_degrees( v->face.dir() ) ) );
        const int turn_dir_deg = static_cast<int>( std::lround( to_degrees( v->turn_dir ) ) );
        if( !vfirst ) {
            vehicles_json += ',';
        }
        vfirst = false;
        vehicles_json += "{\"nid\":" + std::to_string( nid )
                         + ",\"uid\":" + std::to_string( v->uid().get_value() )
                         + ",\"x\":" + std::to_string( vabs.x() )
                         + ",\"y\":" + std::to_string( vabs.y() )
                         + ",\"z\":" + std::to_string( vabs.z() )
                         + ",\"face\":" + std::to_string( face_deg )
                         + ",\"turn_dir\":" + std::to_string( turn_dir_deg )
                         + ",\"vel\":" + std::to_string( v->velocity )
                         + ",\"cruise\":" + std::to_string( v->cruise_velocity ) + "}";
    }
    vehicles_json += "]";
    // Suppress identical back-to-back broadcasts.  vehproceed() fires this hook
    // once per call even for stationary vehicles whose of_turn is being touched
    // by act_on_map(), which floods the client with dozens of duplicate packets
    // per host turn and stretches the grant→ack cycle to ~500ms.  Same
    // baseline-diff pattern as the cargo broadcast.
    for( const auto &entry : mp_session().remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        if( !recipient.connected || recipient.detach_pending ||
            ( mp_session().has_regions() && &recipient_map( recipient ) != &vmap ) ||
            vehicles_json == recipient.replication.last_vehicle_step_payload ) {
            continue;
        }
        recipient.replication.last_vehicle_step_payload = vehicles_json;
        srv->post_send( recipient.admission,
                        R"({"type":"vehicle_step","vehicles":)" + vehicles_json + "}\n" );
    }
}

void host_capture_avatar_msgs( unsigned long long pre_msg )
{
    if( !is_hosting() || mp_session().remote_players.empty() ) {
        return;
    }
    const unsigned long long cur = Messages::size();
    if( cur <= pre_msg ) {
        return;
    }
    const std::string host_name = get_avatar().name;
    for( const auto &entry : mp_session().remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        const auto new_msgs = Messages::recent_messages_for_player(
                                  static_cast<size_t>( cur - pre_msg ), recipient.credentials.id );
        for( const auto &[time_str, text] : new_msgs ) {
            ( void )time_str;
            // Only forward messages that look like avatar combat ("You " prefix).
            // Inventory, UI, and ambient messages are excluded.
            if( text.rfind( "You ", 0 ) != 0 ) {
                continue;
            }
            // Swap/push are delivered to the client as semantic flags
            // (partner_swapped / partner_pushed) and rendered there locally; never
            // relay their rendered text (that path produced "you pushes you").
            if( text.find( "swap places" ) != std::string::npos ||
                text.rfind( "You push ", 0 ) == 0 ) {
                continue;
            }
            std::string out = text;
            // Convert first-person to third-person properly: subject substitution,
            // verb conjugation ("drop" → "drops"), AND possessive substitution
            // ("your X" → "<name>'s X").  Without the possessive pass the client
            // sees "<host> drops your X" and reads "your" as referring to itself
            // — wrong subject.
            mp_rewrite_first_to_third( out, host_name );
            std::string addressed = out;
            mp_addressee_to_you( addressed, host_name, recipient.observation.partner_name_cached );
            recipient.turn.host_action_msgs_pending.push_back( std::move( addressed ) );
        }
    }
}

void host_broadcast_post_action()
{
    if( const auto srv = get_active_server() ) {
        for( const auto &entry : mp_session().remote_players ) {
            send_post_action_state( *srv, *entry.second );
        }
    }
}

void process_mp_events()
{
    if( mp_session().refreshing_regions || ( is_hosting() && &get_map() != &reality_bubble() ) ) {
        return;
    }
    // Menu and CLI hosting both start on the first world turn, after the
    // avatar exists and an incoming client can be spawned into the world.
    mp_start_pending_host();

    // Client: drain a budget of queued overmap-sync cells this turn (no-op when
    // nothing is pending). Keeps the ~32k-cell apply off the single-frame hot path.
    mp_drain_pending_omsync();

    // Stamp this world as MP-touched so the world pickers can badge it.
    mp_world_marker_update();
    refresh_resident_regions();

    // Queue depth is intentionally capped at 1 game-turn action per call.
    // Draining the whole queue in a loop caused unexpected back-to-back move
    // execution when network timing let two packets arrive before
    // process_mp_events() ran.
    // Bookkeeping can drain after an action, but cannot overtake the next
    // queued action. Attached tile deltas never exempt a gameplay action from
    // this budget. Keep a deferred action queued instead of dropping it.
    // TODO(roadmap): real multi-depth queue for lockstep relaxation / input
    // buffering — see ROADMAP.md "Action queue depth"
    mp_event event;
    std::set<uint64_t> acted_peers;
    bool state_sync = false;
    size_t drained_events = 0;
    size_t drained_bytes = 0;
    constexpr size_t max_drain_events = 64;
    constexpr size_t max_drain_bytes = 1024 * 1024;
    const auto can_drain = [&]( const mp_event & queued ) {
        // Let one large packet make progress, then yield. Count stale and
        // bookkeeping events too; neither may monopolize the owner thread.
        if( drained_events >= max_drain_events ||
            ( drained_events > 0 &&
              queued.data.size() > max_drain_bytes - std::min( drained_bytes, max_drain_bytes ) ) ) {
            return false;
        }
        state_sync = false;
        if( queued.evt_type != mp_event::type::action ||
            !mp_session().accepts_remote_event( queued.admission ) ) {
            return true;
        }
        state_sync = is_state_sync_message( queued.data );
        return acted_peers.count( queued.admission.peer_id() ) == 0 || state_sync;
    };
    while( get_mp_queue().pop_if( event, can_drain ) ) {
        ++drained_events;
        drained_bytes += event.data.size();
        // A late disconnect/action from a former transport peer must not act on
        // the currently bound character. Display names are not connection IDs.
        remote_player_session *recipient = mp_session().find_remote( event.admission );
        if( event.evt_type != mp_event::type::connect && !recipient ) {
            continue;
        }
        if( event.evt_type == mp_event::type::action ) {
            // Already admitted actions precede the disconnect in this queue.
            // Preserve that order even after transport retirement; exact
            // admission matching rejects them after detach or replacement.
            mp_log( "[cdda-mp] process_mp_events: " + event.data.substr( 0, 60 ) );
        }
        switch( event.evt_type ) {
            case mp_event::type::connect:
                if( event.admission.active() ) {
                    try {
                        spawn_remote_player( event.display_name, event.admission, event.player );
                    } catch( const std::exception & ) {
                        if( const auto server = get_active_server() ) {
                            server->post_reject( event.admission,
                                                 "Could not restore player identity; host must check the saved character" );
                        }
                        add_msg( m_bad,
                                 _( "Multiplayer join rejected: identity, saved character, or legacy association failed.  No saved character was replaced." ) );
                    }
                }
                break;
            case mp_event::type::disconnect:
                remove_remote_player( *recipient );
                break;
            case mp_event::type::action:
                handle_remote_action( *recipient, event.display_name, event.data );
                if( !state_sync ) {
                    acted_peers.insert( event.admission.peer_id() );
                }
                break;
        }
        refresh_resident_regions();
    }
}

void process_session_turn()
{
    process_mp_events();

    if( is_client_mode() ) {
        client_process_incoming();
    }

    if( is_hosting() ) {
        grant_client_turn();
    }

    if( is_client_mode() || is_host_mode() ) {
        ensure_mp_hud();
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
