#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/character/effect.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/game/view_action.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_viewpoint.h"
#include "domains/npc/npc.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "protocol/command.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_command_context.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
const efftype_id effect_sleep( "sleep" );

void reject_action_while_choice_pending( const ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient, const JsonObject &jo )
{
    uint64_t rejected_seq = 0;
    if( jo.has_member( "action_seq" ) ) {
        jo.read( "action_seq", rejected_seq );
    }
    send_action_ack( rt, recipient, rejected_seq, "rejected", "choice_pending" );
    if( recipient.pending_choice ) {
        if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
            srv->post_send( recipient.admission,
                            serialize_choice_request( recipient.pending_choice->request_seq,
                                    recipient.pending_choice->spec ) + "\n" );
        }
    }
    send_remote_state_with_free_flag( rt, recipient );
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

void handle_driving_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                            npc *remote, const std::string &action, JsonObject &jo,
                            uint64_t action_seq )
{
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
            const ccb::protocol::WorldCommand drv_cmd{
                action_seq,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                drv_payload
            };
            ccb::sim::WorldCommandExecContext ctx;
            ctx.actor_override = remote;
            const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
            ccb::sim::WorldMutationLog action_log;
            const ccb::protocol::CommandResult drv_res =
                rt.commands().dispatch( rt, action_log, drv_cmd );
            publish_mutation_log( rt, action_log );
            if( action == "pldrive" && drv_res.status == ccb::protocol::CommandStatus::applied ) {
                remote = mp_remote_actor( rt, recipient );
                if( !remote ) {
                    return;
                }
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
    if( action_seq > 0 ) {
        send_action_ack( rt, recipient, action_seq, "applied" );
    }
    send_remote_state_with_free_flag( rt, recipient );
    ccb::sim::session::invalidate_main_ui();
}

void apply_client_telemetry( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                             JsonObject &jo )
{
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
        if( !id.empty() ) {
            recipient.observation.partner_activity = id;
            mp_partner_activity_transition_check( rt );
        }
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
        recipient.observation.partner_activity.clear();
        recipient.observation.partner_help_target.clear();
        mp_partner_activity_transition_check( rt );
        return true;
    }
    if( action == "session_ending" ) {
        const auto *ops = rt.session_domain_ops();
        if( ops != nullptr && ops->save_world( rt ) ) {
            ccb::sim::messages::push( &rt, m_info,
                                      _( "Your partner is leaving.  The shared world has been saved." ) );
        } else {
            ccb::sim::messages::push( &rt, m_bad,
                                      _( "Your partner is leaving, but saving the shared world failed.  Keep the world open and retry saving." ) );
        }
        return true;
    }
    if( action == "save_request" ) {
        const auto *ops = rt.session_domain_ops();
        const bool saved = ops != nullptr && ops->save_world( rt );
        ccb::sim::messages::push( &rt, saved ? m_info : m_bad,
                                  saved ? _( "Your partner saved — the shared world was saved too." )
                                  : _( "Your partner requested a save, but saving the shared world failed.  Keep the world open and retry saving." ) );
        if( auto srv = get_active_server( *rt.multiplayer_session() ) ) {
            srv->post_send( recipient.admission, saved ?
                            "{\"type\":\"save_done\",\"saved\":true}\n" :
                            "{\"type\":\"save_done\",\"saved\":false}\n" );
        }
        return true;
    }
    return false;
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
                ccb::sim::messages::push( &rt, m_good,
                                          _( "%s high-fives you!" ), remote->identity().name );
            }
        }
    } catch( const std::exception & ) {
        mp_log( "[ccb-mp] rejected invalid high-five target" );
    }
}

bool try_dispatch_social_or_template_msg( ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient, npc *remote, const std::string &type,
        const std::string &msg, JsonObject &jo )
{
    if( type == "note_sync" ) {
        mp_handle_note_sync( rt, msg );
    } else if( type == "chat" ) {
        mp_handle_chat_msg( rt, msg );
    } else if( type == "high_five" ) {
        handle_high_five_action( rt, recipient, remote, jo );
    } else if( type == "shout" ) {
        mp_handle_shout_recv( rt, recipient, msg );
    } else if( type == "templates_list" ) {
        mp_handle_templates_list( *rt.multiplayer_session(), msg, recipient.admission );
    } else if( type == "template_request" ) {
        mp_handle_template_request( *rt.multiplayer_session(), msg, recipient.admission );
    } else if( type == "template_data" ) {
        mp_handle_template_data( msg );
    } else {
        return false;
    }
    return true;
}

void dispatch_world_command_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                                    npc *remote, const std::string &msg, JsonObject &jo,
                                    uint64_t action_seq )
{
    std::string cmd_err;
    JsonObject cmd_obj = jo.get_object( "command" );
    cmd_obj.allow_omitted_members();
    if( auto parsed = ccb::protocol::world_command_from_json( cmd_obj.str(), &cmd_err ) ) {
        parsed->choices.clear();
        parsed->actor = ccb::protocol::ActorRef::from_character( remote->getID().get_value() );
        parsed->authority = ccb::protocol::command_authority::player;
        if( dispatch_world_command_for_peer( rt, recipient, remote, action_seq, *parsed, msg ) ) {
            recipient.turn.remote_moves = remote->get_moves();
            recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
            finish_remote_world_command_sync( rt, recipient );
        }
        return;
    }
    if( action_seq > 0 ) {
        send_action_ack( rt, recipient, action_seq, "rejected", "unknown_action" );
    }
    send_remote_state_with_free_flag( rt, recipient );
}

void dispatch_granted_remote_action( ccb::sim::WorldRuntime &rt,
                                     remote_player_session &recipient, npc *remote,
                                     const std::string &action, const std::string &type,
                                     const std::string &msg, JsonObject &jo,
                                     uint64_t action_seq )
{
    if( action == "control_vehicle" || action == "stop_engine" || action == "toggle_engine" ) {
        if( action_seq > 0 ) {
            send_action_ack( rt, recipient, action_seq, "applied" );
        }
        srv_emit_ack( rt, recipient, action.c_str() );
        return;
    }
    if( action == "pldrive" || action == "cruise" || action == "handbrake" || action == "shift_gear" ) {
        handle_driving_action( rt, recipient, remote, action, jo, action_seq );
        return;
    }
    if( handle_remote_combat_action( rt, recipient, remote, action, jo ) ) {
        if( action_seq > 0 ) {
            send_action_ack( rt, recipient, action_seq, "applied" );
        }
        return;
    }
    if( action == "open" || action == "close" ) {
        handle_door_action( rt, recipient, remote, action, jo, action_seq );
        return;
    }
    if( action == "swap_with_partner" || action == "push_partner" || action == "tap_partner" ) {
        handle_partner_action( rt, recipient, remote, action, jo, action_seq );
        return;
    }
    if( try_dispatch_social_or_template_msg( rt, recipient, remote, type, msg, jo ) ) {
        return;
    }
    remote->set_moves( recipient.turn.remote_moves );
    apply_client_telemetry( rt, recipient, jo );
    if( handle_lifecycle_action( rt, recipient, remote, action, jo ) ) {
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
        handle_wait_action( rt, recipient, remote, action_seq );
        return;
    }
    if( action == "world_command" && jo.has_object( "command" ) ) {
        dispatch_world_command_action( rt, recipient, remote, msg, jo, action_seq );
        return;
    }
    if( action_seq > 0 ) {
        send_action_ack( rt, recipient, action_seq, "rejected", "unknown_action" );
    }
    mp_log( "[ccb-mp] rejected obsolete or unknown action: " + action );
    send_remote_state_with_free_flag( rt, recipient );
}

bool handle_awaiting_character_action( ccb::sim::WorldRuntime &rt,
                                       remote_player_session &recipient,
                                       const std::string &action, JsonObject &jo )
{
    if( !recipient.awaiting_character ) {
        return false;
    }
    if( action != "player_create" ) {
        return true;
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
    return true;
}

bool check_and_record_action_seq( const ccb::sim::WorldRuntime &rt,
                                  remote_player_session &recipient,
                                  const JsonObject &jo, uint64_t &out_seq )
{
    out_seq = 0;
    if( jo.has_member( "action_seq" ) ) {
        jo.read( "action_seq", out_seq );
    }
    if( out_seq == 0 ) {
        return true;
    }
    if( out_seq == recipient.last_action_seq ) {
        if( !recipient.last_action_ack_json.empty() ) {
            if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
                srv->post_send( recipient.admission, recipient.last_action_ack_json + "\n" );
            }
        } else {
            send_action_ack( rt, recipient, out_seq, "rejected", "duplicate_action_seq" );
        }
        return false;
    }
    if( out_seq < recipient.last_action_seq ) {
        send_action_ack( rt, recipient, out_seq, "rejected", "stale_action_seq" );
        return false;
    }
    recipient.last_action_seq = out_seq;
    return true;
}

bool try_handle_pre_grant_remote_action( ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient, npc *remote, const std::string &action,
        const std::string &msg, JsonObject &jo, uint64_t action_seq )
{
    const bool inventory_request = action == "inventory_activity" ||
                                   action == "inventory_activity_cancel";
    if( remote->has_effect( effect_sleep ) && !inventory_request && !is_state_sync_message( msg ) ) {
        return true;
    }
    if( action == "monster_name" ) {
        handle_monster_name_action( rt, recipient, remote, jo );
        return true;
    }
    if( action == "peek_close" ) {
        auto &peek = recipient.inventory_activity.peek;
        if( peek && ( jo.has_member( "request" ) ? jo.get_int64( "request" ) : 0 ) == peek->request ) {
            peek.reset();
        }
        return true;
    }
    if( inventory_request ) {
        handle_inventory_activity_action( rt, recipient, remote, action, msg, jo, action_seq );
        return true;
    }
    if( action == "move" || action == "grab" || action == "toggle_haul" ||
        action == "drop" || action == "position_sync" || action == "smash" || action == "eat" ||
        action == "vehicle_construct" ) {
        send_remote_state_with_free_flag( rt, recipient );
        return true;
    }
    return false;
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
    if( handle_awaiting_character_action( rt, recipient, action, jo ) ||
        action == "player_create" || action == "worn_sync" ) {
        return;
    }
    npc *remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    const swap_map context( remote_actor_map( rt, recipient, *remote ) );
    if( type == "choice_response" ) {
        handle_choice_response_action( rt, recipient, remote, msg );
        return;
    }
    if( recipient.pending_choice.has_value() && !is_state_sync_message( msg ) &&
        action != "firearm_cancel" && action != "activity_end" ) {
        reject_action_while_choice_pending( rt, recipient, jo );
        return;
    }
    uint64_t action_seq = 0;
    if( !check_and_record_action_seq( rt, recipient, jo, action_seq ) ||
        try_handle_pre_grant_remote_action( rt, recipient, remote, action, msg, jo, action_seq ) ) {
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
    dispatch_granted_remote_action( rt, recipient, remote, action, type, msg, jo, action_seq );
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
