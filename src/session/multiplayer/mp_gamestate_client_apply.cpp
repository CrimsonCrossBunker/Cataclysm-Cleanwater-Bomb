#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <exception>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/character/bodypart.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/items/inventory.h"
#include "domains/combat/kill_statistics.h"
#include "domains/character/mutation.h"
#include "domains/systems/sounds.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_throw.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_player_view.h"
#include "domains/systems/type_id.h"
#include "domains/game/world_identity.h"
#include "sim/session/session_domain_ops.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace cata_mp
{
using namespace ccb::internal::mp_split;

namespace
{

bool try_apply_firearm_result( ccb::sim::WorldRuntime &rt, const std::string &msg, Character &you )
{
    if( msg.find( "firearm_result" ) == std::string::npos ) {
        return false;
    }
    world_session &session = *rt.multiplayer_session();
    try {
        JsonValue value = json_loader::from_string( msg );
        value.bind_world( &rt );
        JsonObject message = value.get_object();
        message.allow_omitted_members();
        if( message.get_string( "type", "" ) != "firearm_result" ) {
            return false;
        }
        const int64_t revision = message.get_int64( "inventory_revision" );
        if( revision <= session.client_pickup.revision ) {
            return true;
        }
        const int outcome = message.get_int( "outcome" );
        if( outcome < 0 || outcome > static_cast<int>( firearm_outcome::finished ) ) {
            message.throw_error_at( "outcome", "Invalid firearm outcome" );
        }
        if( message.has_object( "combat" ) ) {
            JsonObject combat = message.get_object( "combat" );
            combat.allow_omitted_members();
            if( !apply_combat_result( you, combat, session.client_pickup ) ) {
                return true;
            }
        } else {
            session.client_pickup.revision = revision;
        }
        you.body_state().recoil = message.get_float( "recoil" );
        you.mark_aim_cache_dirty();
        firearm_view_state &view = session.client_firearm;
        if( view.phase == firearm_view_phase::pending && view.weapon ==
            message.get_int64( "weapon" ) &&
            view.bionic == ( message.has_member( "bionic" ) ? message.get_int64( "bionic" ) : 0 ) &&
            view.pending_request == ( message.has_member( "request" ) ? message.get_int64( "request" ) : 0 ) ) {
            if( view.bionic && message.has_object( "bionic_preview" ) ) {
                const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
                view.bionic_preview = std::make_shared<item>();
                message.read( "bionic_preview", *view.bionic_preview, true );
            }
            view.phase = outcome == static_cast<int>( firearm_outcome::finished ) ?
                         firearm_view_phase::finished :
                         outcome == static_cast<int>( firearm_outcome::aiming ) ?
                         firearm_view_phase::aiming : firearm_view_phase::rejected;
        }
        return true;
    } catch( const std::exception &error ) {
        mp_log( std::string( "[ccb-mp] invalid firearm response: " ) + error.what() );
        leave_client_replica( rt,
                              _( "Invalid firearm response.  Reconnect to synchronize your character." ) );
        return true;
    }
}

bool try_apply_action_result_message( ccb::sim::WorldRuntime &rt, const std::string &msg,
                                      Character &you )
{
    world_session &session = *rt.multiplayer_session();
    if( msg.find( "player_resume" ) != std::string::npos ) {
        try {
            const JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            const JsonObject message = value.get_object();
            message.allow_omitted_members();
            if( message.get_string( "type", "" ) == "player_resume" ) {
                apply_player_resume_result( you, message, session.client_pickup );
                return true;
            }
        } catch( const std::exception &error ) {
            mp_log( std::string( "[ccb-mp] invalid player resume response: " ) + error.what() );
            leave_client_replica( rt,
                                  _( "Could not restore your saved character from the host.  Reconnect to retry." ) );
            return true;
        }
    }
    if( msg.find( "inventory_activity_result" ) != std::string::npos ) {
        try {
            JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            JsonObject response = value.get_object();
            response.allow_omitted_members();
            if( apply_inventory_activity_result( rt, response ) ) {
                return true;
            }
        } catch( const std::exception &error ) {
            mp_log( std::string( "[ccb-mp] invalid inventory activity response: " ) + error.what() );
            leave_client_replica( rt,
                                  _( "Invalid inventory activity response.  Reconnect to synchronize your character." ) );
            return true;
        }
    }
    if( try_apply_firearm_result( rt, msg, you ) ) {
        return true;
    }
    if( msg.find( "combat_result" ) != std::string::npos ) {
        try {
            JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            JsonObject message = value.get_object();
            message.allow_omitted_members();
            if( message.get_string( "type", "" ) == "combat_result" ) {
                apply_combat_result( you, message, session.client_pickup );
                return true;
            }
        } catch( const std::exception &error ) {
            mp_log( std::string( "[ccb-mp] invalid combat response: " ) + error.what() );
            leave_client_replica( rt,
                                  _( "Invalid combat response.  Reconnect to synchronize your character." ) );
            return true;
        }
    }
    if( msg.find( "pickup_result" ) != std::string::npos ||
        msg.find( "inventory_update" ) != std::string::npos ||
        msg.find( "inventory_delta" ) != std::string::npos ) {
        try {
            JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            JsonObject result = value.get_object();
            result.allow_omitted_members();
            if( result.get_string( "type", "" ) == "inventory_delta" ) {
                apply_inventory_turn_update( you, result, session.client_pickup );
                return true;
            }
            if( result.get_string( "type", "" ) == "inventory_update" ) {
                apply_inventory_update( you, result, session.client_pickup );
                return true;
            }
            if( result.get_string( "type", "" ) == "pickup_result" ) {
                const bool complete = result.get_bool( "complete" );
                if( apply_pickup_result( you, result, session.client_pickup ) && !complete ) {
                    ccb::sim::messages::push( you.world(),  m_info, _( "Some selected items could not be moved." ) );
                }
                return true;
            }
        } catch( const std::exception &error ) {
            mp_log( std::string( "[ccb-mp] invalid pickup response: " ) + error.what() );
            leave_client_replica( rt,
                                  _( "Invalid pickup response.  Reconnect to synchronize your inventory." ) );
            return true;
        }
    }
    return false;
}

std::optional<bool> try_apply_session_message( ccb::sim::WorldRuntime &rt, const std::string &msg,
        Character &you )
{
    world_session &session = *rt.multiplayer_session();
    if( msg.find( R"("type":"error")" ) != std::string::npos ) {
        std::string reason = _( "The co-op host rejected the connection." );
        try {
            const JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            const JsonObject error = value.get_object();
            error.allow_omitted_members();
            reason = error.get_string( "message", reason );
        } catch( const JsonError & ) {
            // Keep the generic reason if the host's error packet is malformed.
        }
        leave_client_replica( rt, reason );
        return true;
    }

    // Join accepted. Carries the host's worldgen seed — adopt it before we
    // generate the host-area overmap so our base terrain (forests/lakes/rivers/
    // coast) matches the host's. Without this the client rolls its own random
    // seed in start_game() and renders a different map outside the tile-synced
    // bubble (the "different map until I got close" report, 2026-06-02).
    if( msg.find( R"("type":"welcome")" ) != std::string::npos ) {
        try {
            JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            JsonObject welcome = value.get_object();
            welcome.allow_omitted_members();
            const world_id received( welcome.get_string( "world_id" ) );
            if( received != session.admission.host_world ) {
                return false;
            }
        } catch( const std::exception & ) {
            return false;
        }
        // Game-loop replay path (first do_turn): the engine seed is already
        // finalized, so adopt the host seed now. The connect-time path stashes
        // the same welcome earlier via mp_store_pending_welcome() so start_game
        // can act on it before worldgen.
        parse_welcome_fields( session, &rt, msg, /*apply_seed_now=*/true );
        return true;
    }

    if( msg.find( R"("type":"player_create_request")" ) != std::string::npos ) {
        // Only the host's first-admission request permits this upload. Future
        // actions carry intents; reconnects receive the host's saved snapshot.
        std::ostringstream text;
        JsonOut out( text );
        out.start_object();
        out.member( "action", "player_create" );
        out.member( "player_state" );
        if( const auto *ops = rt.session_domain_ops() ) {
            ops->store_player_state( you, out );
        }
        out.end_object();
        client_send( session, text.str() );
        return true;
    }

    // Per-tile vehicle motion packet (sent during host's vehmove between
    // game turns).  Slim payload — just position/face/turn_dir/vel.  Apply
    // through the same vehicle sync path the full state packet uses, then
    // force a render so the new tile shows immediately instead of waiting
    // for the next user keypress.
    if( msg.find( R"("type":"vehicle_step")" ) != std::string::npos ) {
        try {
            JsonValue jv = json_loader::from_string( msg );
            jv.bind_world( &rt );
            JsonObject jo = jv.get_object();
            jo.allow_omitted_members();
            apply_vehicle_sync( rt, jo );
            ccb::sim::session::invalidate_main_ui();
            ccb::sim::session::redraw_viewport();
            ccb::sim::session::refresh_display();
        } catch( const JsonError &e ) {
            mp_log( "[cdda-mp] vehicle_step parse error: " + std::string( e.what() ) );
        }
        return true;
    }

    // Overmap region streamed from the host — apply the host's actual omt grid
    // (cities/roads/biomes) over our own non-deterministic regen so the far-map
    // matches. Palette + row-major RLE; see build_overmap_sync().
    if( msg.find( R"("type":"overmap_sync")" ) != std::string::npos ) {
        apply_overmap_sync_msg( rt, msg );
        return true;
    }

    if( msg.find( R"("type":"map_sync")" ) != std::string::npos ) {
        apply_map_sync_msg( rt, msg );
        return true;
    }
    return std::nullopt;
}

std::optional<bool> try_apply_lifecycle_and_social_message( ccb::sim::WorldRuntime &rt,
        const std::string &msg, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    if( msg.find( R"("type":"host_died")" ) != std::string::npos ) {
        leave_client_replica( rt, _( "The co-op host has died.  Rejoin when their world is available." ) );
        return true;
    }

    // The host saved the authoritative world and guest characters. Leave the
    // replica through the normal menu cleanup, which saves its private memory.
    if( msg.find( R"("type":"session_ending")" ) != std::string::npos ) {
        mp_log( "[cdda-mp] SESSION-END RECV: host is leaving" );
        leave_client_replica( rt, _( "The host saved and closed the co-op session." ) );
        return true;
    }

    // Co-op save handshake: receipt alone is not proof of a successful save.
    if( msg.find( R"("type":"save_done")" ) != std::string::npos ) {
        const JsonValue value = json_loader::from_string( msg );
        value.bind_world( &rt );
        const JsonObject result = value.get_object();
        result.allow_omitted_members();
        const bool saved = result.get_bool( "saved", false );
        mp_log( saved ? "[cdda-mp] SAVE-DONE RECV: host saved the shared world" :
                "[cdda-mp] SAVE-DONE RECV: host did not confirm a successful save" );
        if( saved ) {
            ccb::sim::messages::push( you.world(),  m_good,
                                      _( "The host saved the shared world and your character." ) );
        } else {
            ccb::sim::messages::push( you.world(),  m_bad,
                                      _( "The host did not confirm a successful save.  Keep the session open and ask the host to retry saving." ) );
        }
        return true;
    }

    // Templates wire-sync handlers (symmetric — same shape on host and client).
    if( msg.find( R"("type":"templates_list")" ) != std::string::npos ) {
        mp_handle_templates_list( session, msg );
        return true;
    }
    if( msg.find( R"("type":"template_request")" ) != std::string::npos ) {
        mp_handle_template_request( session, msg );
        return true;
    }
    if( msg.find( R"("type":"template_data")" ) != std::string::npos ) {
        mp_handle_template_data( msg );
        return true;
    }

    // Our character died on the host (proxy NPC was killed by monsters there).
    // Mirror the SP death path locally: zero our HP and let the next do_turn
    // trigger the standard death-screen / game-over flow.  Without this the
    // client would just see a "Lost connection to server" 20 seconds later
    // when the silent host stops granting turns — confusing UX for what is
    // really "your character died".
    if( msg.find( R"("type":"you_died")" ) != std::string::npos ) {
        ccb::sim::messages::push( you.world(),  m_bad, "%s", _( "You died." ) );
        map &here = rt.current_map();
        you.die( &here, nullptr );
        return true;
    }

    if( msg.find( R"("type":"note_sync")" ) != std::string::npos ) {
        mp_handle_note_sync( rt, msg );
        return true;
    }

    if( msg.find( R"("type":"chat")" ) != std::string::npos ) {
        mp_handle_chat_msg( rt, msg );
        return true;
    }

    if( msg.find( R"("type":"high_five")" ) != std::string::npos ) {
        mp_handle_high_five_recv( rt, msg );
        return true;
    }

    const bool is_state = msg.find( R"("type":"state")" ) != std::string::npos ||
                          msg.find( R"("type": "state")" ) != std::string::npos;
    if( !is_state ) {
        std::cout << "[cdda-mp] " << msg << std::endl;
        return false;
    }
    if( msg.find( "\"connected\":false" ) != std::string::npos ) {
        leave_client_replica( rt,
                              _( "Lost connection to the co-op host.  Rejoin to resume your character." ) );
        return true;
    }
    return std::nullopt;
}

void apply_host_roster_and_metrics( ccb::sim::WorldRuntime &rt, JsonObject &jo, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    std::string host_name;
    jo.read( "host_name", host_name );
    if( !host_name.empty() ) {
        session.host_observation.partner_name_cached = host_name;
    }

    if( jo.has_object( "host_pos" ) ) {
        JsonObject hpos = jo.get_object( "host_pos" );
        hpos.allow_omitted_members();
        const tripoint_abs_ms host_pos{
            hpos.get_int( "x" ), hpos.get_int( "y" ), hpos.get_int( "z" )
        };
        const bool host_in_veh  = jo.has_bool( "host_in_vehicle" )
                                  ? jo.get_bool( "host_in_vehicle" ) : false;
        const bool host_ctrl_v  = jo.has_bool( "host_ctrl_veh" )
                                  ? jo.get_bool( "host_ctrl_veh" ) : false;
        update_client_host_npc( rt, host_pos, host_name, host_in_veh, host_ctrl_v );
    }

    if( jo.has_array( "players" ) ) {
        apply_player_roster( rt, jo );
        mp_cancel_help_if_partner_done( rt );
    }
    if( jo.has_object( "missions" ) ) {
        apply_mission_view( jo.get_object( "missions" ), you );
    }
    if( jo.has_array( "radio_contacts" ) ) {
        apply_radio_contacts( jo.get_array( "radio_contacts" ), session.client_radio_contacts );
    }
    if( jo.has_array( "npcs" ) ) {
        apply_npc_roster( rt, jo );
    }

    // Track the host's current activity for HUD + partner-notice display.
    if( jo.has_string( "host_activity" ) ) {
        session.host_observation.partner_activity = jo.get_string( "host_activity" );
        session.host_observation.partner_help_target = jo.get_string( "host_help_target", "" );
        mp_partner_activity_transition_check( rt );
    }
    if( jo.has_int( "host_activity_pct" ) ) {
        const int new_pct = jo.get_int( "host_activity_pct" );
        // ASSIST-DISPLAY diag: when does the client actually receive a fresh
        // host pct vs. when its screen redraws?  Change-gated.
        if( new_pct != session.host_observation.partner_activity_pct ) {
            mp_log( "[cdda-mp] ASSIST-PCT: client recv host_activity_pct=" +
                    std::to_string( new_pct ) );
        }
        session.host_observation.partner_activity_pct = new_pct;
    }
    if( jo.has_int( "host_activity_moves_total" ) ) {
        session.host_observation.partner_activity_moves_total =
            jo.get_int( "host_activity_moves_total" );
    }
    if( jo.has_int( "host_morale" ) ) {
        session.host_observation.partner_morale = jo.get_int( "host_morale" );
    }
    if( jo.has_int( "host_hp_cur" ) ) {
        session.host_observation.partner_hp_cur = jo.get_int( "host_hp_cur" );
    }
    if( jo.has_int( "host_hp_max" ) ) {
        session.host_observation.partner_hp_max = jo.get_int( "host_hp_max" );
    }
    // Ping (CLIENT ONLY — the host adopts the mirrored client_rtt instead,
    // since subtracting our stamp against the host's clock would be garbage).
    // Measure RTT only when the echo matches the stamp we're currently
    // awaiting, then clear it: a host re-echoing the same stamp during idle
    // must not keep growing the number against an ever-advancing clock.
    if( is_client_mode( session ) && jo.has_int( "host_ping_echo" ) ) {
        const int64_t stamp = jo.get_int( "host_ping_echo" );
        if( stamp >= 0 && stamp == session.client_turn.pending_ping_stamp ) {
            session.host_observation.partner_ping_ms = static_cast<int>( mp_mono_ms() - stamp );
            session.client_turn.pending_ping_stamp = -1; // consumed; hold this value until next send
        }
    }
    // Snapshot host's calendar BEFORE the local sync above overwrites it,
    // so the panel can show drift = local - last_received_partner.  Since
    // the client sets local = host on every state packet, drift here is
    // the gap between packets — useful sanity indicator.
    if( jo.has_int( "calendar_turn" ) ) {
        session.host_observation.partner_calendar_turn = jo.get_int( "calendar_turn" );
    }
}

void apply_host_proxy_visuals_and_actions( ccb::sim::WorldRuntime &rt, JsonObject &jo,
        Character &you )
{
    world_session &session = *rt.multiplayer_session();
    // Host→client swap/push: the host did the action locally and flagged it
    // here.  Render the observer message locally from the host proxy's real
    // name so it always reads "<host> swaps places with you." — no relayed
    // text, no POV rewriting, robust even when both players share a name.
    if( ( jo.has_bool( "partner_swapped" ) && jo.get_bool( "partner_swapped" ) ) ||
        ( jo.has_bool( "partner_pushed" ) && jo.get_bool( "partner_pushed" ) ) ) {
        std::string host_name = _( "Your partner" );
        if( session.client_host_actor.id().is_valid() ) {
            if( npc *hnpc = mp_host_view_actor( rt ) ) {
                host_name = hnpc->get_name();
            }
        }
        mp_log( "[cdda-mp] DIAG cli-render: proxy='" + host_name + "' own_av='" +
                you.identity().name + "'" );
        if( jo.has_bool( "partner_swapped" ) && jo.get_bool( "partner_swapped" ) ) {
            ccb::sim::messages::push( you.world(),  _( "%s swaps places with you." ),
                                      jo.get_string( "swap_from", host_name ) );
        }
        if( jo.has_bool( "partner_pushed" ) && jo.get_bool( "partner_pushed" ) ) {
            ccb::sim::messages::push( you.world(),  _( "%s pushes you out of the way." ),
                                      jo.get_string( "push_from", host_name ) );
        }
    }

    if( jo.has_float( "host_light" ) || jo.has_int( "host_light" ) ) {
        session.host_observation.mp_host_luminance = static_cast<float>
                ( jo.get_float( "host_light" ) );
    }

    // Dress the host NPC with the items the host player is wearing and apply
    // all appearance mutations. Signature-gated to avoid redoing every tick.
    apply_host_appearance_and_gear( rt, jo );

    // Apply host's move_mode to the host NPC proxy every tick (changes per-action).
    if( jo.has_string( "host_move_mode" ) && session.client_host_spawned ) {
        npc *host_npc = mp_host_view_actor( rt );
        if( host_npc ) {
            const move_mode_id mode_id( jo.get_string( "host_move_mode" ) );
            if( mode_id.is_valid() ) {
                host_npc->body_state().move_mode = mode_id;
            }
        }
    }

    // Sync host facing direction for correct sprite flip.
    if( jo.has_int( "host_facing" ) && session.client_host_spawned ) {
        npc *host_npc = mp_host_view_actor( rt );
        if( host_npc ) {
            host_npc->facing = jo.get_int( "host_facing" ) == 0
                               ? FacingDirection::LEFT : FacingDirection::RIGHT;
        }
    }

    // Apply the host's active effects to the proxy so its status + overhead
    // markers (bleeding, etc.) match the host. NOT signature-gated — effects
    // change every turn. Full-state: clear then re-add the host's current set
    // (empty array correctly clears, e.g. host stopped bleeding).
    apply_host_effects_and_hp( rt, jo );
}

void apply_world_and_turn_state( ccb::sim::WorldRuntime &rt, JsonObject &jo, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    {
        mp_apply_step _s( rt, "monster" );
        if( jo.has_member( "peek" ) ) {
            auto &pending_peek = session.client_inventory_activity.peek;
            if( pending_peek && ( !jo.has_object( "peek" ) ||
                                  jo.get_object( "peek" ).get_int64( "request" ) != pending_peek->request ) ) {
                pending_peek.reset();
            }
        }
        apply_monster_sync( rt, jo );
    }
    {
        mp_apply_step _s( rt, "tile" );
        apply_tile_changes( rt, jo );
    }
    {
        mp_apply_step _s( rt, "vehicle" );
        apply_vehicle_sync( rt, jo );
    }

    if( jo.has_object( "character_turn" ) ) {
        std::optional<kill_statistics> updated_kills;
        if( jo.has_object( "kill_tracker" ) ) {
            updated_kills.emplace();
            updated_kills->deserialize( jo.get_object( "kill_tracker" ) );
        }
        you.load_turn_state( jo.get_object( "character_turn" ) );
        client_sync_rest_activity( rt, jo );
        if( updated_kills ) {
            if( const auto *ops = rt.session_domain_ops() ) {
                ops->get_kill_statistics( you ).reset( updated_kills->monster_kills(),
                                                       updated_kills->character_kills() );
            }
        }
        session.client_turn.last_character_revision = jo.get_int64( "character_revision" );
    }

    // Apply per-bodypart HP to the client avatar so the sidebar stays accurate.
    // Also synthesise "you were hit" messages from HP deltas.
    apply_client_bodyparts_and_damage( rt, jo );

    // Packet reception only updates state. The main loop owns activity
    // execution; repeated/older grants cannot restore a spent move budget.
    if( jo.has_int( "moves" ) && jo.has_int( "grant_seq" ) ) {
        const int64_t sequence = jo.get_int64( "grant_seq" );
        if( sequence <= 0 || sequence > std::numeric_limits<uint32_t>::max() ) {
            jo.throw_error_at( "grant_seq", "Invalid turn grant" );
        }
        client_turn_state &turn = session.client_turn;
        const uint32_t grant_seq = static_cast<uint32_t>( sequence );
        const int moves = jo.get_int( "moves" );
        turn.last_grant_time = std::chrono::steady_clock::now();
        const bool fresh = grant_seq > turn.client_last_grant_seq;
        const bool response = grant_seq == turn.client_last_grant_seq &&
                              ( moves <= 0 || jo.get_bool( "free", false ) );
        if( fresh || response ) {
            turn.client_last_grant_seq = grant_seq;
            turn.client_waiting_for_ack = false;
            you.set_moves( moves );
        }
    }

    // Sync authoritative client stats from the server's NPC proxy.
    // The server is the source of truth for stamina, move_mode, and vehicle control —
    // it drains proxy stamina during movement and manages controlling_vehicle.
    session.client_turn.client_ctrl_veh = jo.get_bool( "client_ctrl_veh", false );
    if( jo.has_object( "client_veh_pos" ) ) {
        JsonObject cvp = jo.get_object( "client_veh_pos" );
        cvp.allow_omitted_members();
        session.client_turn.client_ctrl_veh_abs = tripoint_abs_ms{
            cvp.get_int( "x" ), cvp.get_int( "y" ), cvp.get_int( "z" )
        };
    } else {
        session.client_turn.client_ctrl_veh_abs = tripoint_abs_ms{ 0, 0, 0 };
    }
    if( jo.has_string( "client_move_mode" ) ) {
        const move_mode_id mode_id( jo.get_string( "client_move_mode" ) );
        you.body_state().move_mode = mode_id;
        // Do NOT cancel desired_move_mode here — that would nuke a pending run/crouch
        // toggle the player just pressed before this state packet arrived.
        // The commit in handle_action already calls cancel_desired when set_movement_mode
        // fails (e.g. on stamina exhaustion), so no-op cancellation is redundant.
    }

    // Display structured and private feedback messages from the host.
    apply_craft_notifications( rt, jo );
    apply_observer_messages( rt, jo );
    apply_player_feedback( rt, jo );

    // Play sfx events forwarded from the host's turn.
    if( jo.has_array( "sfx" ) ) {
        for( const JsonValue &sv : jo.get_array( "sfx" ) ) {
            JsonObject so = sv.get_object();
            so.allow_omitted_members();
            if( so.has_string( "id" ) && so.has_string( "v" ) && so.has_int( "vol" ) ) {
                sfx::play_variant_sound( &rt, so.get_string( "id" ), so.get_string( "v" ),
                                         so.get_int( "vol" ) );
            }
        }
    }
}

void apply_state_packet( ccb::sim::WorldRuntime &rt, const std::string &msg, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    try {
        mp_log( "[cdda-mp] STATE-APPLY: parse (" + std::to_string( msg.size() ) + " bytes) start" );
        JsonValue jv = json_loader::from_string( msg );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        mp_log( "[cdda-mp] STATE-APPLY: parse done" );
        if( jo.has_int( "grant_seq" ) &&
            jo.get_int64( "grant_seq" ) < session.client_turn.client_last_grant_seq ) {
            return;
        }
        if( jo.has_object( "character_turn" ) &&
            jo.get_int64( "character_revision" ) <= session.client_turn.last_character_revision ) {
            return;
        }
        // Sync host's calendar turn so the client sees the correct time, lighting, and weather.
        if( jo.has_int( "calendar_turn" ) ) {
            const time_point host_turn( jo.get_int( "calendar_turn" ) );
            if( host_turn < session.client_turn.observed_host_turn ) {
                return;
            }
            session.client_turn.observed_host_turn = host_turn;
            calendar::set_now( rt, host_turn );
        }
        session.client_turn.group_fast_forward = jo.get_bool( "group_fast_forward", false );

        if( jo.has_object( "pos" ) ) {
            mp_apply_step _s( rt, "teleport" );
            JsonObject pos = jo.get_object( "pos" );
            pos.allow_omitted_members();
            session.host_observation.mp_remote_pos = tripoint_abs_ms{
                pos.get_int( "x" ), pos.get_int( "y" ), pos.get_int( "z" )
            };
            client_teleport_avatar( rt, session.host_observation.mp_remote_pos );
        }

        apply_host_roster_and_metrics( rt, jo, you );
        apply_host_proxy_visuals_and_actions( rt, jo, you );
        apply_world_and_turn_state( rt, jo, you );

        std::cout << "[cdda-mp] state applied ok" << std::endl;
    } catch( const std::exception &e ) {
        std::cout << "[cdda-mp] exception in state processing: " << e.what() << std::endl;
    } catch( ... ) {
        std::cout << "[cdda-mp] unknown exception in state processing" << std::endl;
    }
}

} // namespace

bool client_apply_message( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    const auto *ops = rt.session_domain_ops();
    if( !is_client_mode( *rt.multiplayer_session() ) || ( ops != nullptr && ops->is_quitting( rt ) ) ) {
        return false;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    Character &you = rt.u();
    if( try_apply_action_result_message( rt, msg, you ) ) {
        return true;
    }
    // Log a preview of every received packet so we can confirm moves=90 packets arrive.
    {
        const size_t preview_len = std::min( msg.size(), static_cast<size_t>( 120 ) );
        mp_log( "[cdda-mp] recv-packet: " + msg.substr( 0, preview_len ) );
    }
    if( const std::optional<bool> handled = try_apply_session_message( rt, msg, you ) ) {
        return *handled;
    }
    if( const std::optional<bool> handled = try_apply_lifecycle_and_social_message( rt, msg, you ) ) {
        return *handled;
    }
    apply_state_packet( rt, msg, you );
    return true;
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
