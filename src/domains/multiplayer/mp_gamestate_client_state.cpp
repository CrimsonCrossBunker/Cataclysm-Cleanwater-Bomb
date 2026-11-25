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
#include "bodypart.h"
#include "effect.h"
#include "enums.h"
#include "field.h"
#include "inventory.h"
#include "item.h"
#include "itype.h"
#include "mutation.h"
#include "path_info.h"
#include "ui_manager.h"
#include "output.h"
#include "mp_protocol.h"
#include "mp_player_identity.h"
#include "mp_log.h"
#include "type_id.h"
#include "world_identity.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static void add_third_person_s( std::string &s )
{
    size_t end = s.find( ' ' );
    if( end == std::string::npos ) {
        end = s.size();
    }
    if( end == 0 || end > 40 ) {
        return;
    }
    const char last = s[end - 1];
    if( last == 's' ) {
        return;  // already conjugated
    }
    if( last == 'x' || last == 'z' ) {
        s.insert( end, "es" );
        return;
    }
    if( end >= 2 ) {
        const std::string two = s.substr( end - 2, 2 );
        if( two == "ch" || two == "sh" ) {
            s.insert( end, "es" );
            return;
        }
    }
    s.insert( end, "s" );
}

// Snapshot any new "You ..." messages the client's avatar produced since the
// last send.  Substitute "You" with the client's character name so the host
// reads them in third person ("Roy finishes waiting", "Roy is now reading X").
// Drains into the enriched action payload below.
static void client_capture_avatar_msgs()
{
    const unsigned long long cur = Messages::size();
    if( cur <= mp_session().client_turn.client_msg_watermark ) {
        mp_session().client_turn.client_msg_watermark = cur;
        return;
    }
    const auto new_msgs = Messages::recent_messages( static_cast<size_t>( cur -
        mp_session().client_turn.client_msg_watermark ) );
    mp_session().client_turn.client_msg_watermark = cur;
    const std::string client_name = get_avatar().name;
    for( const auto &[time_str, text] : new_msgs ) {
        ( void )time_str;
        if( text.rfind( "You ", 0 ) != 0 && text.rfind( "Now ", 0 ) != 0 ) {
            continue;  // skip ambient/UI/inventory chatter
        }
        // Swap and push are already shown on the host by their dedicated
        // handlers ("<client> swaps places with you" / "pushes you out of the
        // way"); relaying the client's own "You swap/push <host>" too would
        // duplicate them on the host.
        if( text.find( "swap places" ) != std::string::npos ||
            text.find( "You push " ) != std::string::npos ) {
            continue;
        }
        std::string out = text;
        if( out.rfind( "You ", 0 ) == 0 ) {
            // "You finish waiting" → "finish waiting" → "finishes waiting" → "Roy finishes waiting"
            std::string rest = out.substr( 4 );
            add_third_person_s( rest );
            out = client_name;
            out += ' ';
            out += rest;
        } else {
            // "Now reading X" → "Roy is now reading X"
            out.insert( 0, client_name + " is " );
        }
        mp_addressee_to_you( out, client_name,
                             mp_session().host_observation.partner_name_cached );
        mp_session().client_turn.client_msgs_pending.push_back( out );
    }
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void apply_host_appearance_and_gear( const JsonObject &jo )
{
    if( jo.has_array( "host_worn" ) ) {
        // Fingerprint: worn list + appearance array raw string + wielded.
        std::string sig;
        for( const JsonValue &wv : jo.get_array( "host_worn" ) ) {
            JsonObject wo = wv.get_object();
            wo.allow_omitted_members();
            sig += wo.get_string( "typeid", wo.get_string( "t", "" ) ) + ',';
        }
        std::string incoming_wielded;
        jo.read( "host_wielded", incoming_wielded );
        // Include the full appearance JSON in sig so any sub-field change triggers redress.
        if( jo.has_array( "host_appearance" ) ) {
            for( const JsonValue &av : jo.get_array( "host_appearance" ) ) {
                JsonObject ao = av.get_object();
                ao.allow_omitted_members();
                sig += ao.get_string( "type", "" ) + ':' + ao.get_string( "id", "" )
                       + '/' + ao.get_string( "var", "" ) + '|';
            }
        }
        sig += '|' + incoming_wielded;
        if( jo.has_int( "host_weight" ) ) {
            sig += "|w" + std::to_string( jo.get_int( "host_weight" ) );
        }

        if( sig != mp_session().replication.client.client_host_worn_sig &&
            mp_session().client_host_spawned ) {
            mp_apply_step _dress( "dress-host-npc" );
            mp_session().replication.client.client_host_worn_sig = sig;
            npc *host_npc = mp_host_view_actor();
            if( host_npc ) {
                if( jo.has_bool( "host_male" ) ) {
                    host_npc->male = jo.get_bool( "host_male" );
                }
                host_npc->clear_worn();
                std::string applied_log;
                for( const JsonValue &wv : jo.get_array( "host_worn" ) ) {
                    JsonObject wo = wv.get_object();
                    wo.allow_omitted_members();
                    item worn_item;
                    try {
                        worn_item.deserialize( wo );
                    } catch( const JsonError &e ) {
                        const itype_id tid( wo.get_string( "t", "" ) );
                        if( tid.is_valid() ) {
                            worn_item = item( tid );
                            const std::string var = wo.get_string( "v", "" );
                            if( !var.empty() ) {
                                worn_item.set_itype_variant( var );
                            }
                        }
                        mp_log( std::string( "[cdda-mp] host_worn: parse fallback: " )
                                + e.what() );
                    }
                    if( !worn_item.typeId().is_empty() && worn_item.typeId().is_valid() ) {
                        applied_log += worn_item.typeId().str() + ' ';
                        host_npc->worn.wear_item( *host_npc, worn_item,
                                                  false, false, true, true );
                    }
                }
                mp_log( "[cdda-mp] host_worn applied: [" + applied_log + "]" );
                // Apply all mutations from the host_appearance array.  Full
                // state sync: clear every mutation on the proxy first, then
                // apply the host's list.  Earlier per-type clearing missed
                // physical mutations (Fangs, Sleek Fur, Spines, etc.) since
                // they have different type tags than the chargen cosmetics.
                if( jo.has_array( "host_appearance" ) ) {
                    // Snapshot then clear — modifying the set while iterating crashes.
                    std::vector<trait_id> to_unset;
                    for( const trait_id &existing : host_npc->get_mutations() ) {
                        to_unset.push_back( existing );
                    }
                    for( const trait_id &old : to_unset ) {
                        host_npc->unset_mutation( old );
                    }
                    int applied = 0;
                    for( const JsonValue &av : jo.get_array( "host_appearance" ) ) {
                        JsonObject ao = av.get_object();
                        ao.allow_omitted_members();
                        const std::string mid = ao.get_string( "id", "" );
                        if( mid.empty() ) {
                            continue;
                        }
                        const trait_id tid( mid );
                        if( !tid.is_valid() ) {
                            continue;
                        }
                        const std::string var_str = ao.get_string( "var", "" );
                        const mutation_variant *var = var_str.empty()
                                                      ? nullptr
                                                      : tid.obj().variant( var_str );
                        host_npc->set_mutation( tid, var );
                        ++applied;
                    }
                    mp_log( "[cdda-mp] host_appearance: cleared "
                            + std::to_string( to_unset.size() )
                            + " applied " + std::to_string( applied ) );
                    std::string ov_log;
                    for( const auto &ov : host_npc->get_overlay_ids() ) {
                        ov_log += ov.first + ' ';
                    }
                    mp_log( "[cdda-mp] host_npc overlays after appearance: [" + ov_log + "]" );
                }
                // Apply or clear the host's wielded weapon (full object preferred).
                bool applied_wielded_full = false;
                if( jo.has_object( "host_wielded_obj" ) ) {
                    try {
                        JsonObject wo = jo.get_object( "host_wielded_obj" );
                        wo.allow_omitted_members();
                        item tmp;
                        tmp.deserialize( wo );
                        host_npc->set_wielded_item( tmp );
                        applied_wielded_full = true;
                        mp_log( "[cdda-mp] host_wielded applied(full): " + tmp.typeId().str()
                                + " charges=" + std::to_string( tmp.charges )
                                + " ammo=" + std::to_string( tmp.ammo_remaining() ) );
                    } catch( const JsonError &e ) {
                        mp_log( std::string( "[cdda-mp] host_wielded_obj parse error: " )
                                + e.what() );
                    }
                }
                if( !applied_wielded_full ) {
                    if( incoming_wielded.empty() ) {
                        host_npc->remove_weapon();
                    } else {
                        const itype_id wid( incoming_wielded );
                        if( wid.is_valid() ) {
                            host_npc->set_wielded_item( item( wid ) );
                            mp_log( "[cdda-mp] host_wielded applied: " + incoming_wielded );
                        }
                    }
                }
                // Rebuild the host NPC's main inventory from the serialized blob.
                if( jo.has_array( "host_inv" ) ) {
                    try {
                        host_npc->inv->clear();
                        JsonArray inv_ja = jo.get_array( "host_inv" );
                        host_npc->inv->json_load_items( inv_ja );
                        mp_log( "[cdda-mp] host_inv applied: items=" +
                                std::to_string( host_npc->inv->size() ) );
                    } catch( const JsonError &e ) {
                        mp_log( std::string( "[cdda-mp] host_inv rebuild error: " )
                                + e.what() );
                    }
                }
            }
        }
    }
}

void apply_host_effects_and_hp( const JsonObject &jo )
{
    if( jo.has_array( "host_effects" ) && mp_session().client_host_spawned ) {
        npc *host_npc = mp_host_view_actor();
        if( host_npc ) {
            host_npc->clear_effects();
            for( const JsonValue &ev : jo.get_array( "host_effects" ) ) {
                JsonObject eo = ev.get_object();
                eo.allow_omitted_members();
                const std::string eid = eo.get_string( "id", "" );
                if( eid.empty() ) {
                    continue;
                }
                const efftype_id et( eid );
                if( !et.is_valid() ) {
                    continue;
                }
                const int intensity = eo.get_int( "intensity", 1 );
                const time_duration dur =
                    time_duration::from_turns( std::max( 1, eo.get_int( "dur", 1 ) ) );
                const std::string bp_str = eo.get_string( "bp", "" );
                const bodypart_str_id bpsid( bp_str );
                if( bp_str.empty() || !bpsid.is_valid() ) {
                    host_npc->add_effect( et, dur, false, intensity );
                } else {
                    host_npc->add_effect( et, dur, bpsid.id(), intensity );
                }
            }
        }
    }

    // Apply the host's per-bodypart HP so the co-op partner-HP HUD reflects
    // the host's real health (the bar reads partner->get_hp() off the proxy).
    if( jo.has_array( "host_hp" ) && mp_session().client_host_spawned ) {
        npc *host_npc = mp_host_view_actor();
        if( host_npc ) {
            for( const JsonValue &hv : jo.get_array( "host_hp" ) ) {
                JsonObject ho = hv.get_object();
                ho.allow_omitted_members();
                const std::string bp_str = ho.get_string( "id", "" );
                const int hp = ho.get_int( "hp", -1 );
                if( bp_str.empty() || hp < 0 ) {
                    continue;
                }
                const bodypart_str_id bpsid( bp_str );
                // has_part guard: the host proxy can lag the host's real body
                // when a mutation that grants a bodypart hasn't been applied to
                // the proxy yet (or the two bodies differ). set_part_hp_cur on a
                // part this body lacks debugmsgs in get_part and can SIGSEGV.
                if( bpsid.is_valid() && host_npc->has_part( bpsid.id() ) ) {
                    host_npc->set_part_hp_cur( bpsid.id(), hp );
                }
            }
        }
    }
}

void apply_client_bodyparts_and_damage( const JsonObject &jo )
{
    if( jo.has_array( "bodyparts" ) ) {
        avatar &av = get_avatar();
        int total_damage = 0;
        int n_parts = 0;          // parts in this sync
        int n_dropped = 0;        // parts whose HP fell vs. baseline
        int first_delta = 0;      // delta of the first dropped part
        bool uniform_drop = true; // every dropped part fell by first_delta
        for( const JsonValue &bpv : jo.get_array( "bodyparts" ) ) {
            JsonObject bpo = bpv.get_object();
            bpo.allow_omitted_members();
            const std::string bp_str = bpo.get_string( "id" );
            const bodypart_id bp = bodypart_str_id( bp_str ).id();
            const int new_hp = bpo.get_int( "hp" );
            // Skip bodyparts this avatar doesn't have. The host serializes its
            // proxy's parts; if a mutation that grants a part (e.g. tail_fluffy)
            // is on one body but not yet the other, get_part_hp_max/set_part_hp_cur
            // below would debugmsg and can SIGSEGV. A later sync after mutations
            // sync carries the part. (host-chargen crash, 2026-06-21.)
            if( !bp.is_valid() || !av.has_part( bp ) ) {
                continue;
            }
            const auto prev_it = mp_session().replication.client.last_bodypart_hp.find( bp_str );
            ++n_parts;
            // Synthesise a "you were hit" message from HP deltas — but only
            // when the previous baseline was a *valid* HP (<= this part's
            // current max).  A baseline above max predates a max-HP
            // recompute: the proxy NPC spawns at NPC-default HP, then
            // recomputes to this character's real max and clamps current
            // down.  That clamp is not combat damage; counting it made the
            // client cry "You are hit for 204 damage!" on join with no
            // attacker (confirmed 2026-06-02: all parts 105->88/max95).
            if( prev_it != mp_session().replication.client.last_bodypart_hp.end() && new_hp < prev_it->second
                && prev_it->second <= av.get_part_hp_max( bp ) ) {
                const int delta = prev_it->second - new_hp;
                mp_log( "[cdda-mp] BP-DELTA: " + bp_str
                        + " prev=" + std::to_string( prev_it->second )
                        + " new=" + std::to_string( new_hp )
                        + " max=" + std::to_string( av.get_part_hp_max( bp ) )
                        + " delta=" + std::to_string( delta ) );
                total_damage += delta;
                if( n_dropped == 0 ) {
                    first_delta = delta;
                } else if( delta != first_delta ) {
                    uniform_drop = false;
                }
                ++n_dropped;
            }
            mp_session().replication.client.last_bodypart_hp[bp_str] = new_hp;
            av.set_part_hp_cur( bp, new_hp );
        }
        // Suppress the message for the recompute signature: EVERY part in the
        // sync fell by the IDENTICAL amount.  Real combat damages specific
        // parts by varied amounts (armor, hit location) — it never knocks all
        // ~12 parts down by the same value at once.  That uniform pattern is a
        // host-side HP recompute (e.g. a stat re-apply on the proxy) that
        // oscillates 84<->75/96 and self-corrects, not an attack.  Was firing
        // a phantom "hit for 108 damage!" after innocuous gestures like a
        // high-five (confirmed 2026-06-15: all 12 parts 84->75 delta=9 twice).
        const bool recompute_sig = n_dropped == n_parts && n_dropped >= 6 && uniform_drop;
        if( total_damage > 0 && !recompute_sig ) {
            mp_log( "[cdda-mp] BP-DAMAGE-SYNTH: total=" + std::to_string( total_damage ) );
            add_msg( m_bad, _( "You are hit for %d damage!" ), total_damage );
        } else if( recompute_sig ) {
            mp_log( "[cdda-mp] BP-DAMAGE-SYNTH: suppressed uniform recompute (all "
                    + std::to_string( n_parts ) + " parts -" + std::to_string( first_delta )
                    + ")" );
        }
    }
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void client_process_incoming()
{
    if( g->uquit != QUIT_NO ) {
        return;
    }

    // Send the join message on the first tick — the save is loaded by now.
    const bool was_joined = client_join_is_sent();
    if( !was_joined ) {
        try {
            if( !mp_session().local_player ) {
                mp_session().local_player = load_server_player_credentials(
                                                PATH_INFO::config_dir_path(), client_identity_scope() );
            }
            const world_id &host = mp_session().admission.host_world;
            if( host.valid() ) {
                get_avatar().use_guest_map_memory( PATH_INFO::config_dir_path() /
                                                   "mp_map_memory" / host.str() /
                                                   mp_session().local_player->id.str() );
            }
            client_send_join( *mp_session().local_player );
        } catch( const std::exception & ) {
            leave_client_replica(
                _( "Could not load or save your multiplayer identity.  Restore its configuration backup before reconnecting." ) );
            return;
        }
    }
    if( !was_joined && client_join_is_sent() ) {
        // A loaded character can still have local AP. Wait for the first
        // authoritative grant before allowing an action in the new session.
        get_avatar().set_moves( 0 );
        mp_session().client_turn.client_waiting_for_ack = false;
        mp_session().client_turn.client_last_grant_seq = 0;
        mp_session().client_turn.last_character_revision = 0;
        mp_session().client_turn.observed_host_turn = calendar::before_time_starts;
        mp_session().client_turn.processed_host_turn = calendar::before_time_starts;
        mp_session().client_pickup = {};
        // Templates wire-sync: send local template list so the host can request
        // anything it's missing.  Host sends its own list independently.
        mp_templates_sync_on_join();
    }
    // A successful host snapshot creates its proxy. Before that admission,
    // retain local NPCs: a missing profile or rejected join must not erase them.
    if( mp_session().client_host_spawned ) {
        mp_cull_local_npcs();
    }
    std::string msg;
    int recv_count = 0;
    while( client_recv_pop( msg ) ) {
        ++recv_count;
        const std::string::size_type m_pos = msg.find( "\"moves\":" );
        const std::string moves_str = ( m_pos != std::string::npos )
                                      ? msg.substr( m_pos, 16 ) : "no-moves";
        const int pre_apply_moves = get_avatar().get_moves();
        mp_log( "[cdda-mp] CLI-RECV#" + std::to_string( recv_count ) + ": " + moves_str +
                " pre_apply_moves=" + std::to_string( pre_apply_moves ) );
        client_apply_message( msg );
        if( g->uquit != QUIT_NO ) {
            return;
        }
        const int post_apply_moves = get_avatar().get_moves();
        if( post_apply_moves != pre_apply_moves ) {
            mp_log( "[cdda-mp] CLI-RECV#" + std::to_string( recv_count ) +
                    ": moves changed " + std::to_string( pre_apply_moves ) + "->" +
                    std::to_string( post_apply_moves ) );
        }
    }
    // Snapshot drain-end state. Deduped so idle/locked do_turn (~60Hz) doesn't flood log.
    {
        const std::string msg = "[cdda-mp] CLI-DRAIN-END: moves=" +
                                std::to_string( get_avatar().get_moves() ) +
                                " ack=" + std::to_string( mp_session().client_turn.client_waiting_for_ack ) +
                                " last_seq=" + std::to_string( mp_session().client_turn.client_last_grant_seq );
        if( msg != mp_session().presentation.client_drain_last ) {
            mp_log( msg );
            mp_session().presentation.client_drain_last = msg;
        }
    }
    // Repaint when we processed incoming messages so calendar/time/messages/
    // tiles reach the screen during long activities (the client stays in tight
    // do_turn iterations otherwise).
    if( recv_count > 0 ) {
        const std::chrono::steady_clock::time_point r0 = std::chrono::steady_clock::now();
        g->invalidate_main_ui_adaptor();
        const std::chrono::steady_clock::time_point r1 = std::chrono::steady_clock::now();
        ui_manager::redraw();
        const std::chrono::steady_clock::time_point r2 = std::chrono::steady_clock::now();
        refresh_display();
        const std::chrono::steady_clock::time_point r3 = std::chrono::steady_clock::now();
        auto ms = []( auto a, auto b ) {
            return static_cast<long>(
                       std::chrono::duration_cast<std::chrono::milliseconds>( b - a ).count() );
        };
        const long rdur = ms( r0, r3 );
        if( rdur > 25 ) {
            mp_log( "[cdda-mp] CLI-RENDER: " + std::to_string( rdur ) + "ms (inval=" +
                    std::to_string( ms( r0, r1 ) ) + " redraw=" + std::to_string( ms( r1, r2 ) ) +
                    " present=" + std::to_string( ms( r2, r3 ) ) + ")" );
        }
    }
}

std::string client_enrich_action( const std::string &json )
{
    const avatar &av = get_avatar();
    client_capture_avatar_msgs();

    std::string enriched = json;
    if( !enriched.empty() && enriched.back() == '}' ) {
        enriched.pop_back();
        enriched += ",\"client_facing\":" + std::to_string(
                        av.facing == FacingDirection::LEFT ? 0 : 1 );
        // Sync current activity id for HUD/messaging and group pacing.  Primary signals are the explicit
        // activity_start / activity_end actions emitted in assign_activity /
        // do_turn — this field is belt-and-suspenders so a missed lifecycle
        // packet still gets reconciled on the next normal action.  Refresh
        // from live av.activity when present so an activity assigned mid-turn
        // is reflected here too.
        mp_session().client_turn.client_turn_activity = av.activity ? av.activity.id().str() : "";
        enriched += ",\"grant_seq\":" + std::to_string( mp_session().client_turn.client_last_grant_seq );
        const std::string client_act_id = mp_session().client_turn.client_turn_activity;
        enriched += R"(,"client_activity":")" + client_act_id + "\"";
        enriched += ",\"client_help_target\":" + wire_quote( activity_help_target( av.activity ) );
        // Progress percentage of the live activity, for the host's Co-op panel.
        // mp_compute_activity_pct handles crafting (item_counter-based) as
        // well as standard moves_total-based activities.
        enriched += ",\"client_activity_pct\":" + std::to_string(
                        mp_compute_activity_pct( av.activity ) );
        // Total moves of the live activity, so the host's bump menu can gate
        // the "Help with task" option on "long enough to warrant it".
        enriched += ",\"client_activity_moves_total\":" + std::to_string(
                        av.activity ? av.activity.moves_total : 0 );
        // Local calendar turn so the host can show a sync-drift indicator.
        enriched += ",\"client_calendar_turn\":" + std::to_string(
                        to_turn<int>( calendar::turn ) );
        // Morale level for the host's Co-op panel mood indicator.
        enriched += ",\"client_morale\":" + std::to_string( av.get_morale_level() );
        // Worst-limb real cur/max HP so the host's panel bar matches our sidebar.
        {
            const std::pair<int, int> wl = mp_worst_limb_hp( av );
            enriched += ",\"client_hp_cur\":" + std::to_string( wl.first );
            enriched += ",\"client_hp_max\":" + std::to_string( wl.second );
        }
        // Ping: stamp now (client clock) for the host to echo, and remember it
        // as the outstanding round-trip we're timing. Mirror the last RTT we
        // measured so the host's panel shows the same latency number.
        {
            const int64_t stamp = mp_mono_ms();
            mp_session().client_turn.pending_ping_stamp = stamp;
            enriched += ",\"client_ping\":" + std::to_string( stamp );
            enriched += ",\"client_rtt\":" + std::to_string( mp_session().host_observation.partner_ping_ms );
        }
        if( !mp_session().client_turn.client_msgs_pending.empty() ) {
            std::string msgs = "[";
            bool first_m = true;
            for( const std::string &m : mp_session().client_turn.client_msgs_pending ) {
                if( !first_m ) {
                    msgs += ',';
                }
                first_m = false;
                msgs += "\"" + json_escape_str( m ) + "\"";
            }
            msgs += "]";
            enriched += ",\"client_msgs\":" + msgs;
            mp_session().client_turn.client_msgs_pending.clear();
        }
        enriched += '}';
    }
    return enriched;
}

void client_wait_for_initial_position()
{
    using namespace std::chrono_literals;
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while( !mp_session().replication.client.position_received ) {
        if( std::chrono::steady_clock::now() >= deadline ) {
            std::cout << "[cdda-mp] Timed out waiting for initial position from server." << std::endl;
            break;
        }
        client_process_incoming();
        std::this_thread::sleep_for( 50ms );
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
