#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "activities/activity_type.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/creature.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/gates.h"
#include "domains/items/inventory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_viewpoint.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/view_action.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_command_context.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_firearm.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

#include "domains/map/current_map.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static const efftype_id effect_sleep( "sleep" );

void send_remote_state_with_free_flag( const ccb::sim::WorldRuntime &rt,
                                       remote_player_session &recipient )
{
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        std::string state = serialize_remote_player_state( rt, recipient );
        if( recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
            !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
}

void handle_monster_name_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                                 npc *remote, JsonObject &jo )
{
    try {
        const int nid = jo.get_int( "subject" );
        monster *subject = nid > 0 ? rt.multiplayer_session()->replication.entity_ids.find_monster(
                               nid, *( ( remote != nullptr && remote->world() != nullptr ) ?
                                       remote->world()->creatures() : rt.creatures() ) ) : nullptr;
        if( !subject ) {
            return;
        }
        map &here = ( remote->world() != nullptr &&
                      remote->world()->active_map_context() != nullptr ) ? remote->world()->current_map() :
                    rt.current_map();
        view_action selected = select_view_action( view_action::kind::rename, *remote, here,
                               subject->pos_bub(), subject );
        jo.read( "origin", selected.origin, true );
        jo.read( "target", selected.target, true );
        jo.read( "name", selected.name, true );
        const int64_t request = jo.has_member( "peek_request" ) ? jo.get_int64( "peek_request" ) : 0;
        if( selected.name.size() > 1024 || request < 0 ) {
            return;
        }
        if( request > 0 ) {
            const auto *peek = active_peek( rt, recipient );
            if( !peek || peek->request != request ) {
                return;
            }
            selected.observation = map_viewpoint{ remote->getID(), peek->origin, peek->viewpoint,
                                                  peek->standing, peek->z_range };
        }
        if( selected.visible_to( *remote, here ) ) {
            subject->nickname = selected.name;
            if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
                server->post_send( recipient.admission, serialize_remote_player_state( rt, recipient ) + "\n" );
            }
        }
    } catch( const JsonError & ) {
        mp_log( "[ccb-mp] rejected malformed monster nickname" );
    }
}

void send_inventory_activity_response( const ccb::sim::WorldRuntime &rt,
                                       remote_player_session &recipient, npc *remote,
                                       const int original_z, const int64_t request_seq,
                                       const std::string &result )
{
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        const int current_z = remote->pos_abs().z();
        if( current_z != original_z ) {
            for( auto it = recipient.replication.map_sync_sent.begin();
                 it != recipient.replication.map_sync_sent.end(); ) {
                it = it->z() == current_z ? recipient.replication.map_sync_sent.erase( it ) :
                     std::next( it );
            }
            const std::string zmap = build_map_sync_z( rt, recipient, current_z );
            if( !zmap.empty() ) {
                server->post_send( recipient.admission, zmap + "\n" );
            }
        }
        if( const auto *peek = active_peek( rt, recipient ); peek && peek->request == request_seq ) {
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
                const std::string tiles = build_map_sync_z( rt, recipient, z, true );
                if( !tiles.empty() ) {
                    server->post_send( recipient.admission, tiles + "\n" );
                }
            }
        }
        if( !result.empty() ) {
            server->post_send( recipient.admission, result + "\n" );
        }
        std::string state = serialize_remote_player_state( rt, recipient,
                            recipient.inventory_activity.changed_tiles );
        if( recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
            !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
}

void handle_inventory_activity_action( ccb::sim::WorldRuntime &rt,
                                       remote_player_session &recipient, npc *remote,
                                       const std::string &action, const std::string &msg,
                                       JsonObject &jo )
{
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
        ccb::sim::CommandDispatcher &commands = rt.commands();
        ccb::sim::WorldMutationLog action_log;
        ccb::sim::WorldCommandExecContext ctx;
        ctx.actor_override = remote;
        ctx.inventory_activity_state = &recipient.inventory_activity;
        ctx.pickup_state = &recipient.pickup;
        ctx.authorized = cancel || ( step && recipient.firearm.weapon == 0 );
        const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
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
        commands.dispatch( rt, action_log, inv_cmd );
        publish_mutation_log( rt, action_log );
        result = std::move( ctx.raw_response );
    } catch( const JsonError &error ) {
        if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
            server->post_reject( recipient.admission,
                                 "Invalid inventory activity request; reconnect to synchronize." );
        }
        mp_log( std::string( "[ccb-mp] rejected inventory activity intent: " ) + error.what() );
        return;
    }
    for( const int64_t uid : recipient.inventory_activity.refresh_vehicle_snapshots ) {
        map &here = rt.current_map();
        if( vehicle *target = vehicle::find_vehicle_by_uid( here, uid ) ) {
            const uint32_t wire_id = rt.multiplayer_session()->replication.entity_ids.assign( *target );
            for( auto &entry : rt.multiplayer_session()->remote_players ) {
                if( entry.second ) {
                    entry.second->replication.client_known_veh_nids.erase( wire_id );
                }
            }
        }
    }
    remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        send_inventory_activity_observers( rt, recipient );
        return;
    }
    if( remote->has_effect( effect_sleep ) ) {
        remote->set_moves( std::min( 0, remote->get_moves() ) );
    }
    recipient.turn.remote_moves = remote->get_moves();
    recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
    recipient.observation.partner_activity = owns_inventory_activity( *remote ) ?
            remote->mind().activity.id().str() : "";
    send_inventory_activity_response( rt, recipient, remote, original_z, jo.get_int64( "request" ),
                                      result );
    send_inventory_activity_observers( rt, recipient );
    ccb::sim::session::invalidate_main_ui();
}

void handle_driving_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                            npc *remote, const std::string &action, JsonObject &jo )
{
    // Driving is an intent, not a character/vehicle upload. The grant above
    // and native control lookup select the operator and vehicle on the host.
    remote->set_moves( recipient.turn.remote_moves );
    try {
        if( action == "shift_gear" ) {
            if( recipient.firearm.weapon == 0 ) {
                shift_vehicle_transmission( *remote, rt.current_map(), jo.get_int( "direction", 0 ) );
            }
        } else if( recipient.firearm.weapon == 0 ) {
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
            ccb::sim::WorldMutationLog action_log;
            const ccb::protocol::WorldCommand drv_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                drv_payload
            };
            ccb::sim::WorldCommandExecContext ctx;
            ctx.actor_override = remote;
            const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
            const ccb::protocol::CommandResult drv_res =
                rt.commands().dispatch( rt, action_log, drv_cmd );
            publish_mutation_log( rt, action_log );
            if( action == "pldrive" && drv_res.status == ccb::protocol::CommandStatus::applied ) {
                remote = mp_remote_actor( rt, recipient );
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
    remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    recipient.turn.remote_moves = remote->get_moves();
    recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        std::string state = serialize_remote_player_state( rt, recipient );
        if( !recipient.turn.client_acted_this_turn && !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
    ccb::sim::session::invalidate_main_ui();
}

void handle_door_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                         npc *remote, const std::string &action, JsonObject &jo )
{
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
        ccb::sim::WorldCommandExecContext ctx;
        ctx.actor_override = remote;
        const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
        ccb::sim::WorldMutationLog action_log;
        rt.commands().dispatch( rt, action_log, door_cmd );
        publish_mutation_log( rt, action_log );
    } catch( const JsonError &e ) {
        mp_log( std::string( "[cdda-mp] door parse error: " ) + e.what() );
    }
    srv_emit_ack( rt, recipient, action.c_str() );
}

void notify_partner_action_result( ccb::sim::WorldRuntime &rt, const Character &remote,
                                   const Character &target, const std::string &action )
{
    auto *other = rt.multiplayer_session()->find_remote( target.getID() );
    if( action == "swap_with_partner" ) {
        if( other ) {
            other->turn.pending_partner_swap = true;
            other->turn.swap_from = remote.identity().name;
        } else {
            ccb::sim::messages::push( &rt, _( "%s swaps places with you." ), remote.identity().name );
        }
    } else if( action == "push_partner" ) {
        if( other ) {
            other->turn.pending_partner_push = true;
            other->turn.push_from = remote.identity().name;
        } else {
            ccb::sim::messages::push( &rt, _( "%s pushes you out of the way." ), remote.identity().name );
        }
    }
}

void handle_partner_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                            npc *remote, const std::string &action, JsonObject &jo )
{
    try {
        if( Character *target = resolve_partner_target( rt, recipient, jo ) ) {
            ccb::sim::WorldCommandExecContext ctx;
            ctx.actor_override = remote;
            ctx.partner_target = target;
            ctx.swap_partner = [&rt]( Character & a, Character & b ) {
                const auto *ops = rt.session_domain_ops();
                return ops != nullptr && ops->swap_critters( rt, a, b );
            };
            ctx.tap_partner = []( Character & a, Character & b ) {
                tap_waiting_partner( a, b );
            };
            const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
            ccb::protocol::PartnerActionCmd partner_payload;
            partner_payload.operation = action;
            const ccb::protocol::WorldCommand partner_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                std::move( partner_payload )
            };
            ccb::sim::WorldMutationLog action_log;
            const ccb::protocol::CommandResult res =
                rt.commands().dispatch( rt, action_log, partner_cmd );
            publish_mutation_log( rt, action_log );
            if( res.status == ccb::protocol::CommandStatus::applied && ctx.partner_moved ) {
                notify_partner_action_result( rt, *remote, *target, action );
            }
        }
    } catch( const std::exception & ) {
        mp_log( "[ccb-mp] rejected invalid partner target" );
    }
    srv_emit_ack( rt, recipient, action.c_str() );
}

void handle_high_five_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                              npc *remote, JsonObject &jo )
{
    try {
        if( Character *target = resolve_partner_target( rt, recipient, jo ) ) {
            mp_apply_high_five( *remote );
            mp_apply_high_five( *target );
            if( const auto *other = rt.multiplayer_session()->find_remote( target->getID() ) ) {
                if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
                    std::ostringstream encoded;
                    JsonOut out( encoded );
                    out.start_object();
                    out.member( "type", "high_five" );
                    out.member( "name", remote->identity().name );
                    out.end_object();
                    server->post_send( other->admission, encoded.str() + "\n" );
                }
            } else {
                ccb::sim::messages::push( &rt,  m_good,
                                          _( "%s high-fives you!" ), remote->identity().name );
            }
        }
    } catch( const std::exception & ) {
        mp_log( "[ccb-mp] rejected invalid high-five target" );
    }
}

void apply_client_telemetry( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                             JsonObject &jo )
{
    // Track the client's current activity for HUD + partner-notice display
    // AND for the lockstep bypass in wait_for_client_action.
    if( jo.has_string( "client_activity" ) ) {
        recipient.observation.partner_activity = jo.get_string( "client_activity" );
        const std::string target = jo.get_string( "client_help_target", "" );
        recipient.observation.partner_help_target = target.empty() ? "" : player_id( target ).str();
        mp_partner_activity_transition_check( rt );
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
    if( jo.has_int( "client_ping" ) ) {
        recipient.turn.last_client_ping_stamp = jo.get_int( "client_ping" );
    }
    if( is_hosting( *rt.multiplayer_session() ) && jo.has_int( "client_rtt" ) ) {
        recipient.observation.partner_ping_ms = jo.get_int( "client_rtt" );
    }
    if( jo.has_int( "client_calendar_turn" ) ) {
        recipient.observation.partner_calendar_turn = jo.get_int( "client_calendar_turn" );
    }
}

bool handle_lifecycle_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                              npc *remote, const std::string &action, JsonObject &jo )
{
    if( action == "activity_start" ) {
        const std::string id = jo.get_string( "activity_id", "" );
        const std::string prev = recipient.observation.partner_activity;
        if( !id.empty() ) {
            recipient.observation.partner_activity = id;
            mp_partner_activity_transition_check( rt );
        }
        mp_log( "[cdda-mp] ACT-START RECV: id=" + id
                + " g_partner_activity prev=" + prev + " now=" + recipient.observation.partner_activity );
        return true;
    }
    if( action == "activity_end" ) {
        const std::string id = jo.get_string( "activity_id", "" );
        if( ( id.empty() || id == "ACT_AIM" ) && recipient.firearm.weapon != 0 ) {
            finish_firearm_activity( *remote, recipient.firearm, true );
            if( npc *actor = mp_remote_actor( rt, recipient ) ) {
                const std::string result = make_combat_result( *actor, recipient.pickup );
                if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
                    server->post_send( recipient.admission, result + "\n" );
                }
            }
        }
        const std::string prev = recipient.observation.partner_activity;
        recipient.observation.partner_activity.clear();
        recipient.observation.partner_help_target.clear();
        mp_partner_activity_transition_check( rt );
        mp_log( "[cdda-mp] ACT-END RECV: id=" + id
                + " g_partner_activity prev=" + prev + " now=" + recipient.observation.partner_activity );
        return true;
    }
    if( action == "session_ending" ) {
        mp_log( "[cdda-mp] SESSION-END RECV: client is leaving — auto-saving host" );
        const auto *ops = rt.session_domain_ops();
        if( ops != nullptr && ops->save_world( rt ) ) {
            ccb::sim::messages::push( &rt,  m_info,
                                      _( "Your partner is leaving.  The shared world has been saved." ) );
        } else {
            ccb::sim::messages::push( &rt,  m_bad,
                                      _( "Your partner is leaving, but saving the shared world failed.  Keep the world open and retry saving." ) );
        }
        return true;
    }
    if( action == "save_request" ) {
        mp_log( "[cdda-mp] SAVE-REQ RECV: partner asked host to save the shared world" );
        const auto *ops = rt.session_domain_ops();
        const bool saved = ops != nullptr && ops->save_world( rt );
        if( saved ) {
            ccb::sim::messages::push( &rt,  m_info,
                                      _( "Your partner saved — the shared world was saved too." ) );
        } else {
            ccb::sim::messages::push( &rt,  m_bad,
                                      _( "Your partner requested a save, but saving the shared world failed.  Keep the world open and retry saving." ) );
        }
        if( auto srv = get_active_server( *rt.multiplayer_session() ) ) {
            srv->post_send( recipient.admission, saved ?
                            "{\"type\":\"save_done\",\"saved\":true}\n" :
                            "{\"type\":\"save_done\",\"saved\":false}\n" );
        }
        return true;
    }
    return false;
}

void handle_wait_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient, npc *remote )
{
    mp_log( "[cdda-mp] wait recv: ctrl_veh=" + std::to_string(
                remote->body_state().controlling_vehicle ) +
            " g_remote_moves=" + std::to_string( recipient.turn.remote_moves ) );
    ccb::sim::WorldCommandExecContext ctx;
    ctx.actor_override = remote;
    const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
    ccb::sim::WorldMutationLog action_log;
    const ccb::protocol::WorldCommand wait_cmd{
        0,
        ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
        ccb::protocol::command_authority::player,
        ccb::protocol::WaitCmd{ 0 }
    };
    rt.commands().dispatch( rt, action_log, wait_cmd );
    publish_mutation_log( rt, action_log );
    finish_remote_grant( recipient, "wait" );
    if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
        send_post_action_state( rt, *srv, recipient );
    }
}
void dispatch_granted_remote_action( ccb::sim::WorldRuntime &rt,
                                     remote_player_session &recipient, npc *remote,
                                     const std::string &action, const std::string &type,
                                     const std::string &msg, JsonObject &jo )
{
    if( action == "control_vehicle" || action == "stop_engine" || action == "toggle_engine" ) {
        srv_emit_ack( rt, recipient, action.c_str() );
        return;
    }
    if( action == "pldrive" || action == "cruise" || action == "handbrake" || action == "shift_gear" ) {
        handle_driving_action( rt, recipient, remote, action, jo );
        return;
    }
    if( handle_remote_combat_action( rt, recipient, remote, action, jo ) ) {
        return;
    }
    if( action == "open" || action == "close" ) {
        handle_door_action( rt, recipient, remote, action, jo );
        return;
    }
    if( action == "swap_with_partner" || action == "push_partner" || action == "tap_partner" ) {
        handle_partner_action( rt, recipient, remote, action, jo );
        return;
    }
    if( type == "note_sync" ) {
        mp_handle_note_sync( rt, msg );
        return;
    }
    if( type == "chat" ) {
        mp_handle_chat_msg( rt, msg );
        return;
    }
    if( type == "high_five" ) {
        handle_high_five_action( rt, recipient, remote, jo );
        return;
    }
    if( type == "shout" ) {
        mp_handle_shout_recv( rt, recipient, msg );
        return;
    }

    remote->set_moves( recipient.turn.remote_moves );
    apply_client_telemetry( rt, recipient, jo );
    if( handle_lifecycle_action( rt, recipient, remote, action, jo ) ) {
        return;
    }
    if( type == "templates_list" ) {
        mp_handle_templates_list( *rt.multiplayer_session(), msg, recipient.admission );
        return;
    }
    if( type == "template_request" ) {
        mp_handle_template_request( *rt.multiplayer_session(), msg, recipient.admission );
        return;
    }
    if( type == "template_data" ) {
        mp_handle_template_data( msg );
        return;
    }

    if( !action.empty() ) {
        rt.multiplayer_session()->presentation.last_client_action_label = action;
    }
    if( jo.has_int( "client_facing" ) ) {
        remote->facing = jo.get_int( "client_facing" ) == 0
                         ? FacingDirection::LEFT : FacingDirection::RIGHT;
    }
    if( action == "wait" ) {
        handle_wait_action( rt, recipient, remote );
        return;
    }

    mp_log( "[ccb-mp] rejected obsolete or unknown action: " + action );
    send_remote_state_with_free_flag( rt, recipient );
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void handle_remote_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                           const std::string_view /*name*/, const std::string &msg )
{
    if( !recipient.connected ) {
        return;
    }

    JsonValue jv_top = json_loader::from_string( msg );
    jv_top.bind_world( &rt );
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
        rt.multiplayer_session()->remote_players.erase( admission.peer_id() );
        try {
            const JsonObject initial = jo.get_object( "player_state" );
            spawn_remote_player( rt, name, admission, credentials, &initial );
        } catch( const std::exception & ) {
            if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
                server->post_reject( admission, "Could not initialize player character; reconnect to retry" );
            }
        }
        return;
    }
    if( action == "player_create" || action == "worn_sync" ) {
        return;
    }
    npc *remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    const swap_map context( remote_actor_map( rt, recipient, *remote ) );
    const bool inventory_request = action == "inventory_activity" ||
                                   action == "inventory_activity_cancel";
    if( remote->has_effect( effect_sleep ) && !inventory_request && !is_state_sync_message( msg ) ) {
        return;
    }

    if( action == "monster_name" ) {
        handle_monster_name_action( rt, recipient, remote, jo );
        return;
    }
    if( action == "peek_close" ) {
        auto &peek = recipient.inventory_activity.peek;
        if( peek && ( jo.has_member( "request" ) ? jo.get_int64( "request" ) : 0 ) == peek->request ) {
            peek.reset();
        }
        return;
    }
    if( inventory_request ) {
        handle_inventory_activity_action( rt, recipient, remote, action, msg, jo );
        return;
    }
    if( action == "move" || action == "grab" || action == "toggle_haul" ||
        action == "drop" || action == "position_sync" || action == "smash" || action == "eat" ||
        action == "vehicle_construct" ) {
        send_remote_state_with_free_flag( rt, recipient );
        return;
    }
    if( owns_inventory_activity( *remote ) ||
        recipient.inventory_activity.dialogue_session != nullptr ) {
        if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
            server->post_send( recipient.admission, serialize_remote_player_state( rt, recipient ) );
        }
        return;
    }
    if( !action.empty() && action != "firearm_cancel" && !is_state_sync_message( msg ) &&
        ( !jo.has_int( "grant_seq" ) || jo.get_int64( "grant_seq" ) != recipient.turn.grant_seq ||
          !recipient.turn.granted_this_turn || recipient.turn.client_acted_this_turn ||
          recipient.turn.remote_moves <= 0 ) ) {
        if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
            server->post_send( recipient.admission, serialize_remote_player_state( rt, recipient ) );
        }
        return;
    }
    if( !action.empty() && action != "throw" && !is_state_sync_message( msg ) ) {
        recipient.inventory_activity.peek.reset();
    }
    dispatch_granted_remote_action( rt, recipient, remote, action, type, msg, jo );
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
