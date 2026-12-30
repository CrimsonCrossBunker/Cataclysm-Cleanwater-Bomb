#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#include "domains/character/character.h"
#include "domains/game/world_identity.h"
#include "domains/map/map.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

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

bool try_apply_pickup_and_inv_delta( ccb::sim::WorldRuntime &rt, const std::string &msg,
                                     Character &you )
{
    if( msg.find( "pickup_result" ) == std::string::npos &&
        msg.find( "inventory_update" ) == std::string::npos &&
        msg.find( "inventory_delta" ) == std::string::npos ) {
        return false;
    }
    world_session &session = *rt.multiplayer_session();
    try {
        JsonValue value = json_loader::from_string( msg );
        value.bind_world( &rt );
        JsonObject result = value.get_object();
        result.allow_omitted_members();
        const std::string type = result.get_string( "type", "" );
        if( type == "inventory_delta" ) {
            apply_inventory_turn_update( you, result, session.client_pickup );
            return true;
        }
        if( type == "inventory_update" ) {
            apply_inventory_update( you, result, session.client_pickup );
            return true;
        }
        if( type == "pickup_result" ) {
            const bool complete = result.get_bool( "complete" );
            if( apply_pickup_result( you, result, session.client_pickup ) && !complete ) {
                ccb::sim::messages::push( you.world(), m_info,
                                          _( "Some selected items could not be moved." ) );
            }
            return true;
        }
    } catch( const std::exception &error ) {
        mp_log( std::string( "[ccb-mp] invalid pickup response: " ) + error.what() );
        leave_client_replica( rt,
                              _( "Invalid pickup response.  Reconnect to synchronize your inventory." ) );
        return true;
    }
    return false;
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
    return try_apply_pickup_and_inv_delta( rt, msg, you );
}

bool try_apply_welcome_and_create( ccb::sim::WorldRuntime &rt, const std::string &msg,
                                   Character &you )
{
    world_session &session = *rt.multiplayer_session();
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
        parse_welcome_fields( session, &rt, msg, /*apply_seed_now=*/true );
        return true;
    }
    if( msg.find( R"("type":"player_create_request")" ) != std::string::npos ) {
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
    return false;
}

std::optional<bool> try_apply_session_message( ccb::sim::WorldRuntime &rt, const std::string &msg,
        Character &you )
{
    if( try_apply_reject_or_shutdown_msg( rt, msg ) ||
        try_apply_action_ack_msg( rt, msg ) ||
        try_apply_choice_request_msg( rt, msg ) ) {
        return true;
    }
    if( msg.find( R"("type":"error")" ) != std::string::npos ) {
        std::string reason = _( "The co-op host rejected the connection." );
        try {
            const JsonValue value = json_loader::from_string( msg );
            value.bind_world( &rt );
            const JsonObject error = value.get_object();
            error.allow_omitted_members();
            reason = error.get_string( "message", reason );
        } catch( const JsonError & ) {
        }
        leave_client_replica( rt, reason );
        return true;
    }
    if( msg.find( R"("type":"welcome")" ) != std::string::npos ||
        msg.find( R"("type":"player_create_request")" ) != std::string::npos ) {
        return try_apply_welcome_and_create( rt, msg, you );
    }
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
    if( msg.find( R"("type":"session_ending")" ) != std::string::npos ) {
        mp_log( "[cdda-mp] SESSION-END RECV: host is leaving" );
        leave_client_replica( rt, _( "The host saved and closed the co-op session." ) );
        return true;
    }
    if( msg.find( R"("type":"save_done")" ) != std::string::npos ) {
        const JsonValue value = json_loader::from_string( msg );
        value.bind_world( &rt );
        const JsonObject result = value.get_object();
        result.allow_omitted_members();
        const bool saved = result.get_bool( "saved", false );
        ccb::sim::messages::push( you.world(), saved ? m_good : m_bad,
                                  saved ? _( "The host saved the shared world and your character." )
                                  : _( "The host did not confirm a successful save.  Keep the session open and ask the host to retry saving." ) );
        return true;
    }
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
    if( msg.find( R"("type":"you_died")" ) != std::string::npos ) {
        ccb::sim::messages::push( you.world(), m_bad, "%s", _( "You died." ) );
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

} // namespace

void mp_set_choice_handler( world_session &session, mp_choice_handler handler )
{
    session.client_choice_resolver = std::move( handler );
}

std::string mp_client_reject_code( const world_session &session )
{
    return !session.client_reject_code.empty() ? session.client_reject_code :
           session.client.reject_code();
}

std::string mp_client_disconnect_reason( const world_session &session )
{
    return !session.client_turn.exit_reason.empty() ? session.client_turn.exit_reason :
           session.client.disconnect_reason();
}

bool mp_client_host_has_avatar( const world_session &session )
{
    return session.client_host_has_avatar && session.client.host_has_avatar();
}

std::vector<mp_roster_entry> mp_client_roster_snapshot( const world_session &session )
{
    return session.client_roster;
}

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
    const size_t preview_len = std::min( msg.size(), static_cast<size_t>( 120 ) );
    mp_log( "[cdda-mp] recv-packet: " + msg.substr( 0, preview_len ) );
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
