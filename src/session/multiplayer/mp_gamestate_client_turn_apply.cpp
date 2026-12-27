#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/combat/kill_statistics.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "protocol/command.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

void apply_host_roster_and_metrics( ccb::sim::WorldRuntime &rt, JsonObject &jo, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    const bool host_has_avatar = jo.get_bool( "host_has_avatar", true );
    session.client_host_has_avatar = host_has_avatar;

    std::string host_name;
    jo.read( "host_name", host_name );
    if( host_has_avatar && !host_name.empty() ) {
        session.host_observation.partner_name_cached = host_name;
    } else if( !host_has_avatar ) {
        session.host_observation.partner_name_cached.clear();
    }

    if( host_has_avatar && jo.has_object( "host_pos" ) ) {
        JsonObject hpos = jo.get_object( "host_pos" );
        hpos.allow_omitted_members();
        const tripoint_abs_ms host_pos{
            hpos.get_int( "x" ), hpos.get_int( "y" ), hpos.get_int( "z" )
        };
        const bool host_in_veh = jo.has_bool( "host_in_vehicle" )
                                 ? jo.get_bool( "host_in_vehicle" ) : false;
        const bool host_ctrl_v = jo.has_bool( "host_ctrl_veh" )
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
}

void apply_host_status_metrics( world_session &session, ccb::sim::WorldRuntime &rt,
                                const JsonObject &jo )
{
    if( !session.client_host_has_avatar ) {
        return;
    }
    if( jo.has_string( "host_activity" ) ) {
        session.host_observation.partner_activity = jo.get_string( "host_activity" );
        session.host_observation.partner_help_target = jo.get_string( "host_help_target", "" );
        mp_partner_activity_transition_check( rt );
    }
    if( jo.has_int( "host_activity_pct" ) ) {
        session.host_observation.partner_activity_pct = jo.get_int( "host_activity_pct" );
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
    if( is_client_mode( session ) && jo.has_int( "host_ping_echo" ) ) {
        const int64_t stamp = jo.get_int( "host_ping_echo" );
        if( stamp >= 0 && stamp == session.client_turn.pending_ping_stamp ) {
            session.host_observation.partner_ping_ms = static_cast<int>( mp_mono_ms() - stamp );
            session.client_turn.pending_ping_stamp = -1;
        }
    }
    if( jo.has_int( "calendar_turn" ) ) {
        session.host_observation.partner_calendar_turn = jo.get_int( "calendar_turn" );
    }
}
void apply_host_proxy_visuals_and_actions( ccb::sim::WorldRuntime &rt, JsonObject &jo,
        Character &you )
{
    world_session &session = *rt.multiplayer_session();
    if( !session.client_host_has_avatar ) {
        return;
    }
    const std::string host_name_fallback = _( "Your partner" );
    if( ( jo.has_bool( "partner_swapped" ) && jo.get_bool( "partner_swapped" ) ) ||
        ( jo.has_bool( "partner_pushed" ) && jo.get_bool( "partner_pushed" ) ) ) {
        std::string host_name = host_name_fallback;
        if( session.client_host_actor.id().is_valid() ) {
            if( npc *hnpc = mp_host_view_actor( rt ) ) {
                host_name = hnpc->get_name();
            }
        }
        if( jo.has_bool( "partner_swapped" ) && jo.get_bool( "partner_swapped" ) ) {
            ccb::sim::messages::push( you.world(), _( "%s swaps places with you." ),
                                      jo.get_string( "swap_from", host_name ) );
        }
        if( jo.has_bool( "partner_pushed" ) && jo.get_bool( "partner_pushed" ) ) {
            ccb::sim::messages::push( you.world(), _( "%s pushes you out of the way." ),
                                      jo.get_string( "push_from", host_name ) );
        }
    }
    if( jo.has_float( "host_light" ) || jo.has_int( "host_light" ) ) {
        session.host_observation.mp_host_luminance =
            static_cast<float>( jo.get_float( "host_light" ) );
    }
    apply_host_appearance_and_gear( rt, jo );
    if( jo.has_string( "host_move_mode" ) && session.client_host_spawned ) {
        if( npc *host_npc = mp_host_view_actor( rt ) ) {
            const move_mode_id mode_id( jo.get_string( "host_move_mode" ) );
            if( mode_id.is_valid() ) {
                host_npc->body_state().move_mode = mode_id;
            }
        }
    }
    if( jo.has_int( "host_facing" ) && session.client_host_spawned ) {
        if( npc *host_npc = mp_host_view_actor( rt ) ) {
            host_npc->facing = jo.get_int( "host_facing" ) == 0
                               ? FacingDirection::LEFT : FacingDirection::RIGHT;
        }
    }
    apply_host_effects_and_hp( rt, jo );
}
void apply_client_turn_grants( ccb::sim::WorldRuntime &rt, const JsonObject &jo, Character &you )
{
    world_session &session = *rt.multiplayer_session();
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
    apply_client_bodyparts_and_damage( rt, jo );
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
}

void apply_client_vehicle_and_sfx( ccb::sim::WorldRuntime &rt, const JsonObject &jo,
                                   Character &you )
{
    world_session &session = *rt.multiplayer_session();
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
        you.body_state().move_mode = move_mode_id( jo.get_string( "client_move_mode" ) );
    }
    apply_craft_notifications( rt, jo );
    apply_observer_messages( rt, jo );
    apply_player_feedback( rt, jo );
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

void apply_world_and_turn_state( ccb::sim::WorldRuntime &rt, JsonObject &jo, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    {
        mp_apply_step _s( rt, "monster" );
        if( jo.has_member( "peek" ) && session.client_inventory_activity.peek ) {
            auto &pending_peek = session.client_inventory_activity.peek;
            bool keep_peek = false;
            if( jo.has_object( "peek" ) ) {
                JsonObject peek_obj = jo.get_object( "peek" );
                peek_obj.allow_omitted_members();
                keep_peek = peek_obj.get_int64( "request" ) == pending_peek->request;
            }
            if( !keep_peek ) {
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
    apply_client_turn_grants( rt, jo, you );
    apply_client_vehicle_and_sfx( rt, jo, you );
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;
bool try_apply_reject_or_shutdown_msg( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    world_session &session = *rt.multiplayer_session();
    if( msg.find( R"("type":"reject")" ) != std::string::npos ) {
        std::string reason = _( "The server rejected the connection." );
        std::string code;
        try {
            const JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            const JsonObject jo = value.get_object();
            jo.allow_omitted_members();
            if( jo.get_string( "type", "" ) != "reject" ) {
                return false;
            }
            code = jo.get_string( "code", "" );
            reason = jo.get_string( "reason", reason );
        } catch( const JsonError & ) {
        }
        session.client_reject_code = code;
        leave_client_replica( rt, reason );
        return true;
    }
    if( msg.find( R"("type":"server_shutdown")" ) != std::string::npos ) {
        std::string reason = _( "The server has shut down." );
        try {
            const JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            const JsonObject jo = value.get_object();
            jo.allow_omitted_members();
            if( jo.get_string( "type", "" ) != "server_shutdown" ) {
                return false;
            }
            reason = jo.get_string( "reason", reason );
        } catch( const JsonError & ) {
        }
        leave_client_replica( rt, reason );
        return true;
    }
    return false;
}

bool try_apply_action_ack_msg( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    if( msg.find( R"("type":"action_ack")" ) == std::string::npos ) {
        return false;
    }
    world_session &session = *rt.multiplayer_session();
    try {
        const JsonValue value = json_loader::from_string( msg );
        value.bind_world( &rt );
        const JsonObject jo = value.get_object();
        jo.allow_omitted_members();
        if( jo.get_string( "type", "" ) != "action_ack" ) {
            return false;
        }
        uint64_t seq = 0;
        jo.read( "action_seq", seq );
        session.last_action_ack_seq = seq;
        session.last_action_ack_status = jo.get_string( "status", "" );
        session.last_action_ack_reason = jo.get_string( "reason", "" );
        if( session.last_action_ack_status == "rejected" ) {
            session.client_turn.client_waiting_for_ack = false;
            session.client_inventory_activity.pending_request = 0;
            session.client_inventory_activity.active = false;
            if( !session.last_action_ack_reason.empty() ) {
                ccb::sim::messages::push( &rt, m_warning, "%s",
                                          session.last_action_ack_reason );
            }
        }
        return true;
    } catch( const JsonError &e ) {
        mp_log( std::string( "[cdda-mp] action_ack parse error: " ) + e.what() );
        return true;
    }
}

bool try_apply_choice_request_msg( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    if( msg.find( R"("type":"choice_request")" ) == std::string::npos ) {
        return false;
    }
    uint64_t request_seq = 0;
    ccb::protocol::ChoiceSpec spec;
    if( !deserialize_choice_request( msg, request_seq, spec ) ) {
        return false;
    }
    world_session &session = *rt.multiplayer_session();
    ccb::protocol::ChoiceAnswer answer;
    answer.choice_id = spec.choice_id;
    answer.cancelled = true;
    try {
        if( session.client_choice_resolver ) {
            answer = session.client_choice_resolver( spec );
        } else if( rt.can_invoke_interactive_choice() ) {
            answer = rt.invoke_interactive_choice( spec );
        }
    } catch( const std::exception &e ) {
        mp_log( std::string( "[cdda-mp] choice handler error: " ) + e.what() );
    }
    client_send( session, serialize_choice_response( request_seq, answer ) );
    return true;
}

void apply_state_packet( ccb::sim::WorldRuntime &rt, const std::string &msg, Character &you )
{
    world_session &session = *rt.multiplayer_session();
    try {
        JsonValue jv = json_loader::from_string( msg );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        if( jo.has_int( "grant_seq" ) &&
            jo.get_int64( "grant_seq" ) < session.client_turn.client_last_grant_seq ) {
            return;
        }
        if( jo.has_object( "character_turn" ) &&
            jo.get_int64( "character_revision" ) <= session.client_turn.last_character_revision ) {
            return;
        }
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
        session.initial_state_culled = true;
        apply_host_roster_and_metrics( rt, jo, you );
        apply_host_status_metrics( session, rt, jo );
        apply_host_proxy_visuals_and_actions( rt, jo, you );
        apply_world_and_turn_state( rt, jo, you );
    } catch( const std::exception &e ) {
        mp_log( std::string( "[cdda-mp] exception in state processing: " ) + e.what() );
    } catch( ... ) {
        mp_log( "[cdda-mp] unknown exception in state processing" );
    }
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
