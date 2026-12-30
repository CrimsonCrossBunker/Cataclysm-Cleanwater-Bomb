#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <cstdint>
#include <exception>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <variant>

#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "protocol/command.h"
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

bool validate_peer_choice_answer( const ccb::protocol::ChoiceSpec &spec,
                                  const ccb::protocol::ChoiceAnswer &answer )
{
    if( answer.choice_id != spec.choice_id ) {
        return false;
    }
    if( answer.cancelled ) {
        return spec.allow_cancel;
    }
    switch( spec.kind ) {
        case ccb::protocol::ChoiceKind::confirm:
            return true;
        case ccb::protocol::ChoiceKind::select_one:
            if( !answer.selected_index.has_value() || *answer.selected_index < 0 ||
                static_cast<size_t>( *answer.selected_index ) >= spec.options.size() ) {
                return false;
            }
            if( !spec.options[static_cast<size_t>( *answer.selected_index )].enabled ) {
                return false;
            }
            return answer.selected_id.empty() ||
                   answer.selected_id == spec.options[static_cast<size_t>( *answer.selected_index )].id;
        case ccb::protocol::ChoiceKind::select_many:
            for( const int idx : answer.selected_indices ) {
                if( idx < 0 || static_cast<size_t>( idx ) >= spec.options.size() ||
                    !spec.options[static_cast<size_t>( idx )].enabled ) {
                    return false;
                }
            }
            return true;
        case ccb::protocol::ChoiceKind::target_coord:
            return answer.target_coord.has_value();
        case ccb::protocol::ChoiceKind::integer_input:
            return answer.int_value.has_value();
        case ccb::protocol::ChoiceKind::text_input:
        case ccb::protocol::ChoiceKind::notice:
            return true;
    }
    return false;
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

void bind_partner_ctx_if_needed( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                                 const ccb::protocol::WorldCommand &cmd,
                                 ccb::sim::WorldCommandExecContext &ctx,
                                 Character *&out_target )
{
    const auto *partner = std::get_if<ccb::protocol::PartnerActionCmd>( &cmd.payload );
    if( partner == nullptr || partner->raw_request_json.empty() ) {
        return;
    }
    JsonValue jv = json_loader::from_string( partner->raw_request_json );
    jv.bind_world( &rt );
    JsonObject jo = jv.get_object();
    jo.allow_omitted_members();
    out_target = resolve_partner_target( rt, recipient, jo );
    ctx.partner_target = out_target;
    ctx.swap_partner = [&rt]( Character & a, Character & b ) {
        const auto *ops = rt.session_domain_ops();
        return ops != nullptr && ops->swap_critters( rt, a, b );
    };
    ctx.tap_partner = []( Character & a, Character & b ) {
        tap_waiting_partner( a, b );
    };
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void send_action_ack( const ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                      uint64_t action_seq, const std::string &status, const std::string &reason )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "action_ack" );
    out.member( "action_seq", action_seq );
    out.member( "status", status );
    if( !reason.empty() ) {
        out.member( "reason", reason );
    }
    out.end_object();
    const std::string encoded = text.str();
    if( action_seq > 0 && action_seq == recipient.last_action_seq ) {
        recipient.last_action_ack_json = encoded;
    }
    if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
        srv->post_send( recipient.admission, encoded + "\n" );
    }
}

void suspend_peer_for_choice( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                              uint64_t action_seq, ccb::protocol::ChoiceSpec spec,
                              std::string suspended_command_json,
                              std::string suspended_action_json,
                              bool is_inventory_activity )
{
    world_session &session = *rt.multiplayer_session();
    const uint64_t req_seq = ++session.choice_sequence;
    recipient.pending_choice = remote_player_session::pending_peer_choice{
        req_seq,
        action_seq,
        std::move( spec ),
        std::move( suspended_command_json ),
        std::move( suspended_action_json ),
        is_inventory_activity
    };
    if( const auto srv = get_active_server( session ) ) {
        srv->post_send( recipient.admission,
                        serialize_choice_request( req_seq, recipient.pending_choice->spec ) + "\n" );
    }
    send_action_ack( rt, recipient, action_seq, "need_choice",
                     recipient.pending_choice->spec.choice_id );
}

bool dispatch_world_command_for_peer( ccb::sim::WorldRuntime &rt,
                                      remote_player_session &recipient, npc *remote,
                                      uint64_t action_seq, const ccb::protocol::WorldCommand &cmd,
                                      const std::string &action_json )
{
    ccb::sim::WorldCommandExecContext ctx;
    ctx.actor_override = remote;
    ctx.inventory_activity_state = &recipient.inventory_activity;
    ctx.pickup_state = &recipient.pickup;
    ctx.authorized = true;
    Character *partner_target = nullptr;
    bind_partner_ctx_if_needed( rt, recipient, cmd, ctx, partner_target );
    const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
    ccb::sim::WorldMutationLog action_log;
    const ccb::protocol::CommandResult res = rt.commands().dispatch( rt, action_log, cmd );
    if( res.status == ccb::protocol::CommandStatus::need_choice && res.choice ) {
        suspend_peer_for_choice( rt, recipient, action_seq, *res.choice,
                                 ccb::protocol::to_json( cmd ), action_json, false );
        return false;
    }
    if( res.status == ccb::protocol::CommandStatus::rejected ) {
        send_action_ack( rt, recipient, action_seq, "rejected",
                         res.detail.empty() ? res.reason_code : res.detail );
        send_remote_state_with_free_flag( rt, recipient );
        return false;
    }
    publish_mutation_log( rt, action_log );
    if( const auto *partner = std::get_if<ccb::protocol::PartnerActionCmd>( &cmd.payload );
        partner != nullptr && partner_target != nullptr && ctx.partner_moved ) {
        notify_partner_action_result( rt, *remote, *partner_target, partner->operation );
    }
    if( action_seq > 0 ) {
        send_action_ack( rt, recipient, action_seq, "applied" );
    }
    return true;
}

} // namespace ccb::internal::mp_split

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

void replay_pending_inventory_choice( ccb::sim::WorldRuntime &rt,
                                      remote_player_session &recipient, npc *remote,
                                      const remote_player_session::pending_peer_choice &pending,
                                      const ccb::protocol::WorldCommand &cmd )
{
    remote->set_moves( recipient.turn.remote_moves );
    const int original_z = remote->pos_abs().z();
    ccb::sim::WorldCommandExecContext ctx;
    ctx.actor_override = remote;
    ctx.inventory_activity_state = &recipient.inventory_activity;
    ctx.pickup_state = &recipient.pickup;
    ctx.authorized = true;
    const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
    ccb::sim::WorldMutationLog action_log;
    const ccb::protocol::CommandResult res = rt.commands().dispatch( rt, action_log, cmd );
    if( res.status == ccb::protocol::CommandStatus::need_choice && res.choice ) {
        suspend_peer_for_choice( rt, recipient, pending.action_seq, *res.choice,
                                 ccb::protocol::to_json( cmd ), pending.suspended_action_json, true );
        return;
    }
    if( res.status == ccb::protocol::CommandStatus::rejected ) {
        send_action_ack( rt, recipient, pending.action_seq, "rejected",
                         res.detail.empty() ? res.reason_code : res.detail );
        send_remote_state_with_free_flag( rt, recipient );
        return;
    }
    publish_mutation_log( rt, action_log );
    if( pending.action_seq > 0 ) {
        send_action_ack( rt, recipient, pending.action_seq, "applied" );
    }
    const auto *inv_cmd = std::get_if<ccb::protocol::InventoryActivityCmd>( &cmd.payload );
    const int64_t req_seq = inv_cmd != nullptr ? inv_cmd->request_seq
                            : recipient.inventory_activity.last_request;
    finish_inventory_activity_dispatch( rt, recipient, original_z, req_seq, ctx.raw_response );
}

void resend_active_choice_request( const ccb::sim::WorldRuntime &rt,
                                   const remote_player_session &recipient )
{
    if( !recipient.pending_choice ) {
        return;
    }
    if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
        srv->post_send( recipient.admission,
                        serialize_choice_request( recipient.pending_choice->request_seq,
                                recipient.pending_choice->spec ) + "\n" );
    }
}

} // namespace

namespace ccb::internal::mp_split
{

bool handle_choice_response_action( ccb::sim::WorldRuntime &rt,
                                    remote_player_session &recipient, npc *remote,
                                    const std::string &msg )
{
    uint64_t request_seq = 0;
    ccb::protocol::ChoiceAnswer answer;
    if( !deserialize_choice_response( msg, request_seq, answer ) ) {
        send_action_ack( rt, recipient,
                         recipient.pending_choice ? recipient.pending_choice->action_seq : 0,
                         "rejected", "invalid_choice_response" );
        resend_active_choice_request( rt, recipient );
        return true;
    }
    if( !recipient.pending_choice ) {
        send_action_ack( rt, recipient, 0, "rejected", "no_pending_choice" );
        send_remote_state_with_free_flag( rt, recipient );
        return true;
    }
    if( request_seq != recipient.pending_choice->request_seq ||
        answer.choice_id != recipient.pending_choice->spec.choice_id ) {
        send_action_ack( rt, recipient, recipient.pending_choice->action_seq,
                         "rejected", "choice_mismatch" );
        resend_active_choice_request( rt, recipient );
        return true;
    }
    if( !validate_peer_choice_answer( recipient.pending_choice->spec, answer ) ) {
        send_action_ack( rt, recipient, recipient.pending_choice->action_seq,
                         "rejected", "invalid_choice_option" );
        resend_active_choice_request( rt, recipient );
        return true;
    }
    auto pending = std::move( *recipient.pending_choice );
    recipient.pending_choice.reset();

    std::string parse_err;
    std::optional<ccb::protocol::WorldCommand> cmd =
        ccb::protocol::world_command_from_json( pending.suspended_command_json, &parse_err );
    if( !cmd ) {
        send_action_ack( rt, recipient, pending.action_seq, "rejected", "invalid_suspended_cmd" );
        send_remote_state_with_free_flag( rt, recipient );
        return true;
    }
    cmd->choices.push_back( std::move( answer ) );
    if( pending.is_inventory_activity ) {
        replay_pending_inventory_choice( rt, recipient, remote, pending, *cmd );
        return true;
    }
    remote->set_moves( recipient.turn.remote_moves );
    if( dispatch_world_command_for_peer( rt, recipient, remote, pending.action_seq,
                                         *cmd, pending.suspended_action_json ) ) {
        if( npc *actor = mp_remote_actor( rt, recipient ) ) {
            recipient.turn.remote_moves = actor->get_moves();
            recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
        }
        finish_remote_world_command_sync( rt, recipient );
    }
    return true;
}

void handle_door_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                         npc *remote, const std::string &action, JsonObject &jo,
                         uint64_t action_seq )
{
    try {
        const tripoint_abs_ms target{ jo.get_int( "x" ), jo.get_int( "y" ), jo.get_int( "z" ) };
        remote->set_moves( recipient.turn.remote_moves );
        const ccb::protocol::WorldCommand door_cmd{
            action_seq,
            ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
            ccb::protocol::command_authority::player,
            ccb::protocol::InteractTileCmd{
                ccb::protocol::world_coord{ target.x(), target.y(), target.z() }, action
            }
        };
        if( !dispatch_world_command_for_peer( rt, recipient, remote, action_seq, door_cmd, {} ) ) {
            return;
        }
    } catch( const JsonError &e ) {
        mp_log( std::string( "[cdda-mp] door parse error: " ) + e.what() );
    }
    srv_emit_ack( rt, recipient, action.c_str() );
}

void handle_partner_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                            npc *remote, const std::string &action, JsonObject &jo,
                            uint64_t action_seq )
{
    try {
        if( Character *target = resolve_partner_target( rt, recipient, jo ) ) {
            ccb::protocol::PartnerActionCmd partner_payload;
            partner_payload.operation = action;
            partner_payload.target_player = jo.get_string( "target_player", "" );
            const ccb::protocol::WorldCommand partner_cmd{
                action_seq,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                std::move( partner_payload )
            };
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
            ccb::sim::WorldMutationLog action_log;
            const ccb::protocol::CommandResult res =
                rt.commands().dispatch( rt, action_log, partner_cmd );
            publish_mutation_log( rt, action_log );
            if( res.status == ccb::protocol::CommandStatus::applied && ctx.partner_moved ) {
                notify_partner_action_result( rt, *remote, *target, action );
            }
            if( action_seq > 0 ) {
                send_action_ack( rt, recipient, action_seq, "applied" );
            }
        }
    } catch( const std::exception & ) {
        mp_log( "[ccb-mp] rejected invalid partner target" );
    }
    srv_emit_ack( rt, recipient, action.c_str() );
}

void handle_wait_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                         npc *remote, uint64_t action_seq )
{
    const ccb::protocol::WorldCommand wait_cmd{
        action_seq,
        ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
        ccb::protocol::command_authority::player,
        ccb::protocol::WaitCmd{ 0 }
    };
    if( !dispatch_world_command_for_peer( rt, recipient, remote, action_seq, wait_cmd, {} ) ) {
        return;
    }
    finish_remote_grant( recipient, "wait" );
    if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
        send_post_action_state( rt, *srv, recipient );
    }
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
