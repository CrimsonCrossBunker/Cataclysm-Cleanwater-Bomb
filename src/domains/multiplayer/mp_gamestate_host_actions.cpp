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

#include "calendar.h"
#include "cata_scope_helpers.h"
#include "coordinates.h"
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
#include "enums.h"
#include "gates.h"
#include "inventory.h"
#include "line.h"
#include "map_scale_constants.h"
#include "map_viewpoint.h"
#include "monster.h"
#include "mutation.h"
#include "vehicle_control.h"
#include "view_action.h"
#include "domains/game/world_command_handlers.h"
#include "mp_protocol.h"
#include "mp_combat_result.h"
#include "mp_firearm.h"
#include "mp_log.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "type_id.h"

#include "current_map.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static const efftype_id effect_sleep( "sleep" );
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void handle_remote_action( remote_player_session &recipient,  const std::string_view/*name*/,
                           const std::string &msg )
{
    if( !recipient.connected ) {
        return;
    }

    JsonValue jv_top = json_loader::from_string( msg );
    JsonObject jo = jv_top.get_object();
    jo.allow_omitted_members();
    const std::string action = jo.get_string( "action", "" );
    const std::string type = jo.get_string( "type", "" );
    if( !action.empty() && !type.empty() && type != "action" ) {
        return;
    }
    if( recipient.awaiting_character ) {
        if( action != "player_create" ) {
            return;
        }
        const peer_admission admission = recipient.admission;
        const player_credentials credentials = recipient.credentials;
        const std::string name = recipient.observation.partner_name_cached;
        // Complete admission creates and persists a fresh actor atomically.
        // Nothing from this upload can replace an already saved character.
        mp_session().remote_players.erase( admission.peer_id() );
        try {
            const JsonObject initial = jo.get_object( "player_state" );
            spawn_remote_player( name, admission, credentials, &initial );
        } catch( const std::exception & ) {
            if( const auto server = get_active_server() ) {
                server->post_reject( admission, "Could not initialize player character; reconnect to retry" );
            }
        }
        return;
    }
    if( action == "player_create" || action == "worn_sync" ) {
        return; // An admitted character is owned by the host.
    }
    npc *remote = mp_remote_actor( recipient );
    if( !remote ) {
        return;
    }
    const swap_map context( remote_actor_map( recipient, *remote ) );
    const bool inventory_request = action == "inventory_activity" ||
                                   action == "inventory_activity_cancel";
    if( remote->has_effect( effect_sleep ) && !inventory_request && !is_state_sync_message( msg ) ) {
        return;
    }

    if( action == "monster_name" ) {
        try {
            const int nid = jo.get_int( "subject" );
            monster *subject = nid > 0 ? mp_session().replication.entity_ids.find_monster(
                                   nid, get_creature_tracker() ) : nullptr;
            if( !subject ) {
                return;
            }
            view_action selected = select_view_action( view_action::kind::rename, *remote, get_map(),
                subject->pos_bub(), subject );
            jo.read( "origin", selected.origin, true );
            jo.read( "target", selected.target, true );
            jo.read( "name", selected.name, true );
            const int64_t request = jo.has_member( "peek_request" ) ? jo.get_int64( "peek_request" ) : 0;
            if( selected.name.size() > 1024 || request < 0 ) {
                return;
            }
            if( request > 0 ) {
                const auto *peek = active_peek( recipient );
                if( !peek || peek->request != request ) {
                    return;
                }
                selected.observation = map_viewpoint{ remote->getID(), peek->origin, peek->viewpoint,
                                                      peek->standing, peek->z_range };
            }
            if( selected.visible_to( *remote, get_map() ) ) {
                subject->nickname = selected.name;
                if( const auto server = get_active_server() ) {
                    server->post_send( recipient.admission, serialize_remote_player_state( recipient ) + "\n" );
                }
            }
        } catch( const JsonError & ) {
            mp_log( "[ccb-mp] rejected malformed monster nickname" );
        }
        return; // Cosmetic command: no action grant or inventory mutation.
    }

    if( action == "peek_close" ) {
        auto &peek = recipient.inventory_activity.peek;
        if( peek && ( jo.has_member( "request" ) ? jo.get_int64( "request" ) : 0 ) == peek->request ) {
            peek.reset();
        }
        return; // Presentation release neither consumes a grant nor cancels an activity.
    }

    if( inventory_request ) {
        const bool granted = !remote->has_effect( effect_sleep ) && jo.has_int( "grant_seq" ) &&
                             jo.get_int64( "grant_seq" ) == recipient.turn.grant_seq &&
                             recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
                             recipient.turn.remote_moves > 0;
        remote->set_moves( recipient.turn.remote_moves );
        const int original_z = remote->pos_abs().z();
        std::string result;
        try {
            const bool cancel = action == "inventory_activity_cancel" &&
                                jo.get_string( "operation" ) == "cancel";
            const bool step = action == "inventory_activity" && jo.get_string( "operation" ) != "cancel" &&
                              granted;
            ccb::sim::WorldRuntime &rt = g->runtime();
            ccb::sim::CommandDispatcher &dispatcher = rt.commands();
            ccb::sim::WorldMutationLog action_log;
            ccb::domains::game::WorldCommandExecContext exec_ctx;
            exec_ctx.actor_override = remote;
            exec_ctx.inventory_activity_state = &recipient.inventory_activity;
            exec_ctx.pickup_state = &recipient.pickup;
            exec_ctx.authorized = cancel || ( step && recipient.firearm.weapon == 0 );
            const ccb::domains::game::ScopedWorldCommandExecContext bind_ctx( &exec_ctx );
            ccb::protocol::InventoryActivityCmd inv_payload;
            inv_payload.operation = jo.get_string( "operation" );
            inv_payload.request_seq = jo.get_int64( "request" );
            inv_payload.activity_id = jo.get_string( "activity", "" );
            inv_payload.raw_request_json = msg;
            const ccb::protocol::WorldCommand inv_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                std::move( inv_payload )
            };
            dispatcher.dispatch( rt, action_log, inv_cmd );
            publish_mutation_log( action_log );
            result = std::move( exec_ctx.raw_response );
        } catch( const JsonError &error ) {
            if( const auto server = get_active_server() ) {
                server->post_reject( recipient.admission,
                                     "Invalid inventory activity request; reconnect to synchronize." );
            }
            mp_log( std::string( "[ccb-mp] rejected inventory activity intent: " ) + error.what() );
            return;
        }
        for( const int64_t uid : recipient.inventory_activity.refresh_vehicle_snapshots ) {
            if( vehicle *target = vehicle::find_vehicle_by_uid( get_map(), uid ) ) {
                const uint32_t wire_id = mp_session().replication.entity_ids.assign( *target );
                for( auto &entry : mp_session().remote_players ) {
                    if( entry.second ) {
                        entry.second->replication.client_known_veh_nids.erase( wire_id );
                    }
                }
            }
        }
        remote = mp_remote_actor( recipient );
        if( !remote ) {
            send_inventory_activity_observers( recipient );
            return;
        }
        if( remote->has_effect( effect_sleep ) ) {
            remote->set_moves( std::min( 0, remote->get_moves() ) );
        }
        recipient.turn.remote_moves = remote->get_moves();
        recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
        recipient.observation.partner_activity = owns_inventory_activity( *remote ) ?
            remote->mind().activity.id().str() : "";
        if( const auto server = get_active_server() ) {
            const int current_z = remote->pos_abs().z();
            if( current_z != original_z ) {
                for( auto it = recipient.replication.map_sync_sent.begin();
                     it != recipient.replication.map_sync_sent.end(); ) {
                    it = it->z() == current_z ? recipient.replication.map_sync_sent.erase( it ) :
                         std::next( it );
                }
                const std::string zmap = build_map_sync_z( recipient, current_z );
                if( !zmap.empty() ) {
                    server->post_send( recipient.admission, zmap + "\n" );
                }
            }
            if( const auto *peek = active_peek( recipient ); peek &&
                peek->request == jo.get_int64( "request" ) ) {
                const int bottom = std::max( -OVERMAP_DEPTH, peek->viewpoint.z() - peek->z_range );
                const int top = std::min( OVERMAP_HEIGHT, peek->viewpoint.z() + peek->z_range );
                for( auto it = recipient.replication.map_sync_sent.begin();
                     it != recipient.replication.map_sync_sent.end(); ) {
                    it = it->z() >= bottom && it->z() <= top ?
                         recipient.replication.map_sync_sent.erase( it ) : std::next( it );
                }
                // Map, result and state share reliable_ordered. Complete this view
                // before the result can open its UI; the ordinary join cap is insufficient.
                for( int z = bottom; z <= top; ++z ) {
                    const std::string tiles = build_map_sync_z( recipient, z, true );
                    if( !tiles.empty() ) {
                        server->post_send( recipient.admission, tiles + "\n" );
                    }
                }
            }
            if( !result.empty() ) {
                server->post_send( recipient.admission, result + "\n" );
            }
            std::string state = serialize_remote_player_state( recipient,
                recipient.inventory_activity.changed_tiles );
            if( recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
                !state.empty() && state.back() == '}' ) {
                state.insert( state.size() - 1, ",\"free\":true" );
            }
            server->post_send( recipient.admission, state + "\n" );
        }
        send_inventory_activity_observers( recipient );
        ccb::sim::session::invalidate_main_ui();
        return;
    }
    if( action == "move" || action == "grab" || action == "toggle_haul" ||
        action == "drop" || action == "position_sync" || action == "smash" || action == "eat" ||
        action == "vehicle_construct" ) {
        // Reject before legacy stats/inventory uploads below can mutate this actor.
        if( const auto server = get_active_server() ) {
            std::string state = serialize_remote_player_state( recipient );
            if( recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
                !state.empty() && state.back() == '}' ) {
                state.insert( state.size() - 1, ",\"free\":true" );
            }
            server->post_send( recipient.admission, state + "\n" );
        }
        return;
    }
    if( owns_inventory_activity( *remote ) ||
        recipient.inventory_activity.dialogue_session != nullptr ) {
        // The owned activity and its inventory cannot be overwritten by a
        // legacy action/state upload while the player is reloading or choosing
        // placement. Cancellation has its own identity-checked operation above.
        if( const auto server = get_active_server() ) {
            server->post_send( recipient.admission, serialize_remote_player_state( recipient ) );
        }
        return;
    }
    if( !action.empty() && action != "firearm_cancel" && !is_state_sync_message( msg ) &&
        ( !jo.has_int( "grant_seq" ) || jo.get_int64( "grant_seq" ) != recipient.turn.grant_seq ||
          !recipient.turn.granted_this_turn || recipient.turn.client_acted_this_turn ||
          recipient.turn.remote_moves <= 0 ) ) {
        // A retry must not become a second action or an action in the next
        // world turn. Never apply its attached inventory/terrain mutations.
        if( const auto server = get_active_server() ) {
            server->post_send( recipient.admission, serialize_remote_player_state( recipient ) );
        }
        return;
    }
    if( !action.empty() && action != "throw" && !is_state_sync_message( msg ) ) {
        recipient.inventory_activity.peek.reset();
    }
    if( action == "control_vehicle" || action == "stop_engine" || action == "toggle_engine" ) {
        // Current clients use identity-checked vehicle_control requests. Legacy
        // toggles must not apply attached character, inventory or vehicle data.
        srv_emit_ack( recipient, action.c_str() );
        return;
    }
    if( action == "pldrive" || action == "cruise" || action == "handbrake" ) {
        // Driving is an intent, not a character/vehicle upload. The grant above
        // and native control lookup select the operator and vehicle on the host.
        remote->set_moves( recipient.turn.remote_moves );
        try {
            if( recipient.firearm.weapon == 0 ) {
                ccb::protocol::DriveVehicleCmd drv_payload;
                drv_payload.operation = action;
                if( action == "pldrive" ) {
                    drv_payload.dx = jo.get_int( "dx", 0 );
                    drv_payload.dy = jo.get_int( "dy", 0 );
                    drv_payload.dz = jo.get_int( "dz", 0 );
                } else if( action == "cruise" ) {
                    drv_payload.dy = jo.get_int( "dy", 0 );
                }
                const int excess = std::max( 0, recipient.turn.remote_moves - remote->get_speed() );
                ccb::sim::WorldRuntime &rt = g->runtime();
                ccb::sim::WorldMutationLog action_log;
                const ccb::protocol::WorldCommand drv_cmd{
                    0,
                    ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                    ccb::protocol::command_authority::player,
                    drv_payload
                };
                ccb::domains::game::WorldCommandExecContext exec_ctx;
                exec_ctx.actor_override = remote;
                const ccb::domains::game::ScopedWorldCommandExecContext bind_ctx( &exec_ctx );
                const ccb::protocol::CommandResult drv_res =
                    rt.commands().dispatch( rt, action_log, drv_cmd );
                publish_mutation_log( action_log );
                if( action == "pldrive" && drv_res.status == ccb::protocol::CommandStatus::applied ) {
                    remote = mp_remote_actor( recipient );
                    if( !remote ) {
                        return;
                    }
                    // Steering caps moves to one speed unit; acceleration alone
                    // does not. Never count the excess budget twice.
                    if( drv_payload.dx != 0 && drv_payload.dz == 0 &&
                        remote->get_moves() != recipient.turn.remote_moves ) {
                        remote->mod_moves( excess );
                    }
                }
            }
        } catch( const JsonError &error ) {
            mp_log( std::string( "[ccb-mp] rejected driving intent: " ) + error.what() );
        }
        remote = mp_remote_actor( recipient );
        if( !remote ) {
            return;
        }
        recipient.turn.remote_moves = remote->get_moves();
        recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
        if( const auto server = get_active_server() ) {
            std::string state = serialize_remote_player_state( recipient );
            if( !recipient.turn.client_acted_this_turn && !state.empty() && state.back() == '}' ) {
                state.insert( state.size() - 1, ",\"free\":true" );
            }
            server->post_send( recipient.admission, state + "\n" );
        }
        ccb::sim::session::invalidate_main_ui();
        return;
    }
    if( handle_remote_combat_action( recipient, remote, action, jo ) ) {
        return;
    }
    if( action == "open" || action == "close" ) {
        // Door messages are intents. Do not first trust attached client terrain,
        // inventory, position or character changes, even for a rejected target.
        try {
            const tripoint_abs_ms target{ jo.get_int( "x" ), jo.get_int( "y" ), jo.get_int( "z" ) };
            remote->set_moves( recipient.turn.remote_moves );
            ccb::protocol::InteractTileCmd door_payload{
                ccb::protocol::world_coord{ target.x(), target.y(), target.z() }, action
            };
            const ccb::protocol::WorldCommand door_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                std::move( door_payload )
            };
            ccb::domains::game::WorldCommandExecContext exec_ctx;
            exec_ctx.actor_override = remote;
            const ccb::domains::game::ScopedWorldCommandExecContext bind_ctx( &exec_ctx );
            ccb::sim::WorldRuntime &rt = g->runtime();
            ccb::sim::WorldMutationLog action_log;
            rt.commands().dispatch( rt, action_log, door_cmd );
            publish_mutation_log( action_log );
        } catch( const JsonError &e ) {
            mp_log( std::string( "[cdda-mp] door parse error: " ) + e.what() );
        }
        srv_emit_ack( recipient, action.c_str() );
        return;
    }
    if( action == "swap_with_partner" || action == "push_partner" || action == "tap_partner" ) {
        try {
            if( Character *target = resolve_partner_target( recipient, jo ) ) {
                auto *other = mp_session().find_remote( target->getID() );
                ccb::domains::game::WorldCommandExecContext exec_ctx;
                exec_ctx.actor_override = remote;
                exec_ctx.partner_target = target;
                exec_ctx.swap_partner = []( Character & a, Character & b ) {
                    return g->swap_critters( a, b );
                };
                exec_ctx.tap_partner = []( Character & a, Character & b ) {
                    tap_waiting_partner( a, b );
                };
                const ccb::domains::game::ScopedWorldCommandExecContext bind_ctx( &exec_ctx );
                ccb::protocol::PartnerActionCmd partner_payload;
                partner_payload.operation = action;
                const ccb::protocol::WorldCommand partner_cmd{
                    0,
                    ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                    ccb::protocol::command_authority::player,
                    std::move( partner_payload )
                };
                ccb::sim::WorldRuntime &rt = g->runtime();
                ccb::sim::WorldMutationLog action_log;
                const ccb::protocol::CommandResult res =
                    rt.commands().dispatch( rt, action_log, partner_cmd );
                publish_mutation_log( action_log );
                if( res.status == ccb::protocol::CommandStatus::applied && exec_ctx.partner_moved ) {
                    if( action == "swap_with_partner" ) {
                        if( other ) {
                            other->turn.pending_partner_swap = true;
                            other->turn.swap_from = remote->identity().name;
                        } else {
                            add_msg( _( "%s swaps places with you." ), remote->identity().name );
                        }
                    } else if( action == "push_partner" ) {
                        if( other ) {
                            other->turn.pending_partner_push = true;
                            other->turn.push_from = remote->identity().name;
                        } else {
                            add_msg( _( "%s pushes you out of the way." ), remote->identity().name );
                        }
                    }
                }
            }
        } catch( const std::exception & ) {
            mp_log( "[ccb-mp] rejected invalid partner target" );
        }
        srv_emit_ack( recipient, action.c_str() );
        return;
    }
    if( type == "note_sync" ) {
        mp_handle_note_sync( msg );
        return;
    }

    if( type == "chat" ) {
        mp_handle_chat_msg( msg );
        return;
    }

    if( type == "high_five" ) {
        try {
            if( Character *target = resolve_partner_target( recipient, jo ) ) {
                mp_apply_high_five( *remote );
                mp_apply_high_five( *target );
                if( const auto *other = mp_session().find_remote( target->getID() ) ) {
                    if( const auto server = get_active_server() ) {
                        std::ostringstream encoded;
                        JsonOut out( encoded );
                        out.start_object();
                        out.member( "type", "high_five" );
                        out.member( "name", remote->identity().name );
                        out.end_object();
                        server->post_send( other->admission, encoded.str() + "\n" );
                    }
                } else {
                    add_msg( m_good, _( "%s high-fives you!" ), remote->identity().name );
                }
            }
        } catch( const std::exception & ) {
            mp_log( "[ccb-mp] rejected invalid high-five target" );
        }
        return;
    }

    if( type == "shout" ) {
        mp_handle_shout_recv( recipient, msg );
        return;
    }

    // Give the NPC its current move budget before executing any action.
    // (monmove skips remote player NPCs, so we manage AP ourselves.)
    remote->set_moves( recipient.turn.remote_moves );

    // Track the client's current activity for HUD + partner-notice display
    // AND for the lockstep bypass in wait_for_client_action.  Field is empty
    // when the client is idle.  The heartbeat is belt-and-suspenders: the
    // primary signal is the explicit activity_start / activity_end actions
    // handled below, but every action carries this snapshot too so a missed
    // start/end can still be reconciled on the next packet.
    if( jo.has_string( "client_activity" ) ) {
        recipient.observation.partner_activity = jo.get_string( "client_activity" );
        const std::string target = jo.get_string( "client_help_target", "" );
        recipient.observation.partner_help_target = target.empty() ? "" : player_id( target ).str();
        mp_partner_activity_transition_check();
    }
    if( jo.has_int( "client_activity_pct" ) ) {
        recipient.observation.partner_activity_pct = jo.get_int( "client_activity_pct" );
    }
    if( jo.has_int( "client_activity_moves_total" ) ) {
        recipient.observation.partner_activity_moves_total = jo.get_int( "client_activity_moves_total" );
    }
    if( jo.has_int( "client_morale" ) ) {
        recipient.observation.partner_morale = jo.get_int( "client_morale" );
    }
    if( jo.has_int( "client_hp_cur" ) ) {
        recipient.observation.partner_hp_cur = jo.get_int( "client_hp_cur" );
    }
    if( jo.has_int( "client_hp_max" ) ) {
        recipient.observation.partner_hp_max = jo.get_int( "client_hp_max" );
    }
    // Ping: remember the client's stamp to echo back; adopt the client-measured
    // RTT so the host panel shows the same latency the client computed.
    if( jo.has_int( "client_ping" ) ) {
        recipient.turn.last_client_ping_stamp = jo.get_int( "client_ping" );
    }
    if( is_hosting() && jo.has_int( "client_rtt" ) ) {
        recipient.observation.partner_ping_ms = jo.get_int( "client_rtt" );
    }
    if( jo.has_int( "client_calendar_turn" ) ) {
        recipient.observation.partner_calendar_turn = jo.get_int( "client_calendar_turn" );
    }

    // Explicit lifecycle markers for the client's passive activities.  These
    // are signal-only — they don't consume host moves and don't drive any
    // simulation on the host side.  Their sole job is to open and close the
    // lockstep bypass cleanly, so variable-duration activities like ACT_DROP
    // don't race the heartbeat.
    if( action == "activity_start" ) {
        const std::string id = jo.get_string( "activity_id", "" );
        const std::string prev = recipient.observation.partner_activity;
        if( !id.empty() ) {
            recipient.observation.partner_activity = id;
            mp_partner_activity_transition_check();
        }
        mp_log( "[cdda-mp] ACT-START RECV: id=" + id
                + " g_partner_activity prev=" + prev + " now=" + recipient.observation.partner_activity );
        return;
    }
    if( action == "activity_end" ) {
        const std::string id = jo.get_string( "activity_id", "" );
        if( ( id.empty() || id == "ACT_AIM" ) && recipient.firearm.weapon != 0 ) {
            finish_firearm_activity( *remote, recipient.firearm, true );
            if( npc *actor = mp_remote_actor( recipient ) ) {
                const std::string result = make_combat_result( *actor, recipient.pickup );
                if( const auto server = get_active_server() ) {
                    server->post_send( recipient.admission, result + "\n" );
                }
            }
        }
        const std::string prev = recipient.observation.partner_activity;
        recipient.observation.partner_activity.clear();
        recipient.observation.partner_help_target.clear();
        mp_partner_activity_transition_check();
        mp_log( "[cdda-mp] ACT-END RECV: id=" + id
                + " g_partner_activity prev=" + prev + " now=" + recipient.observation.partner_activity );
        return;
    }

    // A remote player can change the authoritative world without the host
    // taking an action. Bypass quicksave's local-avatar dirty counter and
    // report success only after the world and remote characters are written.
    if( action == "session_ending" ) {
        mp_log( "[cdda-mp] SESSION-END RECV: client is leaving — auto-saving host" );
        if( g->save() ) {
            add_msg( m_info, _( "Your partner is leaving.  The shared world has been saved." ) );
        } else {
            add_msg( m_bad,
                     _( "Your partner is leaving, but saving the shared world failed.  Keep the world open and retry saving." ) );
        }
        return;
    }

    // Co-op save handshake: the client saved on their side and asked us to save
    // the shared world too, so the host's authoritative save and the client's
    // local save stay at the same game-time. Reply with the actual outcome.
    if( action == "save_request" ) {
        mp_log( "[cdda-mp] SAVE-REQ RECV: partner asked host to save the shared world" );
        const bool saved = g->save();
        if( saved ) {
            add_msg( m_info, _( "Your partner saved — the shared world was saved too." ) );
        } else {
            add_msg( m_bad,
                     _( "Your partner requested a save, but saving the shared world failed.  Keep the world open and retry saving." ) );
        }
        if( auto srv = get_active_server() ) {
            srv->post_send( recipient.admission, saved ?
                            "{\"type\":\"save_done\",\"saved\":true}\n" :
                            "{\"type\":\"save_done\",\"saved\":false}\n" );
        }
        return;
    }

    // Templates wire-sync handlers (symmetric — same shape on host and client).
    if( type == "templates_list" ) {
        mp_handle_templates_list( msg, recipient.admission );
        return;
    }
    if( type == "template_request" ) {
        mp_handle_template_request( msg, recipient.admission );
        return;
    }
    if( type == "template_data" ) {
        mp_handle_template_data( msg );
        return;
    }

    if( !action.empty() ) {
        mp_session().presentation.last_client_action_label = action;
    }

    // Sync client facing direction so the remote NPC proxy flips correctly.
    if( jo.has_int( "client_facing" ) ) {
        remote->facing = jo.get_int( "client_facing" ) == 0
                         ? FacingDirection::LEFT : FacingDirection::RIGHT;
    }

    if( action == "wait" ) {
        mp_log( "[cdda-mp] wait recv: ctrl_veh=" + std::to_string( remote->body_state().controlling_vehicle ) +
                " g_remote_moves=" + std::to_string( recipient.turn.remote_moves ) );
        ccb::domains::game::WorldCommandExecContext exec_ctx;
        exec_ctx.actor_override = remote;
        const ccb::domains::game::ScopedWorldCommandExecContext bind_ctx( &exec_ctx );
        ccb::sim::WorldRuntime &rt = g->runtime();
        ccb::sim::WorldMutationLog action_log;
        const ccb::protocol::WorldCommand wait_cmd{
            0,
            ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
            ccb::protocol::command_authority::player,
            ccb::protocol::WaitCmd{ 0 }
        };
        rt.commands().dispatch( rt, action_log, wait_cmd );
        publish_mutation_log( action_log );
        finish_remote_grant( recipient, "wait" );
        // Wait updates the sender's observation and ends its grant. Other
        // players receive the observation in their next normal snapshot.
        if( const auto srv = get_active_server() ) {
            send_post_action_state( *srv, recipient );
        }
        return;
    }

    // Unrecognized legacy actions have no implicit movement fallback.
    mp_log( "[ccb-mp] rejected obsolete or unknown action: " + action );
    if( const auto server = get_active_server() ) {
        std::string state = serialize_remote_player_state( recipient );
        if( recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
            !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
