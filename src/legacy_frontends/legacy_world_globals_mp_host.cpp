#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "session/multiplayer/mp_internal.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/coop_menu_flow.h"
#include "domains/systems/get_version.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

// Legacy global `g` forwarding wrappers for multiplayer host, session, turn,
// and partner state APIs (split from legacy_world_globals_mp.cpp).

namespace ccb::internal::mp_split
{
cata_mp::world_session &mp_session()
{
    return g->multiplayer_session();
}
const cata_mp::peer_observation &mp_partner_observation( character_id target )
{
    if( g == nullptr ) {
        static const cata_mp::peer_observation empty;
        return empty;
    }
    return mp_partner_observation( g->runtime(), target );
}
npc *mp_host_view_actor()
{
    return g != nullptr ? mp_host_view_actor( g->runtime() ) : nullptr;
}
void mp_chat_display( const std::string &from, const std::string &text, bool from_host )
{
    if( g != nullptr ) {
        mp_chat_display( g->runtime(), from, text, from_host );
    }
}
void mp_start_pending_host()
{
    if( g != nullptr ) {
        mp_start_pending_host( g->runtime() );
    }
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
// mp_gamestate_partner wrappers
player_id partner_identity( character_id actor )
{
    return g != nullptr ? partner_identity( g->runtime(), actor ) : player_id();
}
bool is_host_waiting_for_client()
{
    return is_host_waiting_for_client( ccb::internal::mp_split::mp_session() );
}
bool client_acted_this_turn()
{
    return client_acted_this_turn( ccb::internal::mp_split::mp_session() );
}
bool partner_in_interactive_activity()
{
    return g != nullptr && partner_in_interactive_activity( g->runtime() );
}
bool is_partner_helping( character_id helper, character_id worker )
{
    return g != nullptr && is_partner_helping( g->runtime(), helper, worker );
}
bool start_helping_partner( character_id target )
{
    return g != nullptr && start_helping_partner( g->runtime(), target );
}
bool partner_activity_accepts_help( character_id target )
{
    return g != nullptr && partner_activity_accepts_help( g->runtime(), target );
}
int partner_activity_moves_total( character_id target )
{
    return g != nullptr ? partner_activity_moves_total( g->runtime(), target ) : 0;
}
int partner_activity_pct()
{
    return g != nullptr ? partner_activity_pct( g->runtime() ) : 0;
}
npc *get_partner_npc( character_id target )
{
    return g != nullptr ? get_partner_npc( g->runtime(), target ) : nullptr;
}
bool is_partner_npc( character_id id )
{
    return g != nullptr && is_partner_npc( g->runtime(), id );
}

// mp_gamestate_players & serialize wrappers
void mp_cleanup_stale_npcs_after_load()
{
    if( g != nullptr ) {
        mp_cleanup_stale_npcs_after_load( g->runtime() );
    }
}
void mp_on_world_exit()
{
    if( g != nullptr ) {
        mp_on_world_exit( g->runtime() );
    }
}
bool mp_save_remote_player()
{
    return g != nullptr && mp_save_remote_player( g->runtime() );
}
std::string serialize_remote_player_state( remote_player_session &recipient,
        const std::vector<tripoint_abs_ms> &changed_tiles )
{
    return serialize_remote_player_state( g->runtime(), recipient, changed_tiles );
}

// mp_gamestate_session wrappers
void mp_capture_host_omt( const tripoint_abs_omt &p )
{
    mp_capture_host_omt( ccb::internal::mp_split::mp_session(), p );
}
bool mp_host_omt_valid()
{
    return ccb::internal::mp_split::mp_session().host_info.host_omt.has_value();
}
tripoint_abs_omt mp_host_omt()
{
    const auto position =
        ccb::internal::mp_split::mp_session().host_info.host_omt.value_or(
            std::array<int, 3> {} );
    return tripoint_abs_omt( position[0], position[1], position[2] );
}
unsigned int mp_host_world_seed()
{
    return ccb::internal::mp_split::mp_session().host_info.seed;
}
void mp_set_host_world_name( const std::string &name )
{
    mp_set_host_world_name( ccb::internal::mp_split::mp_session(), name );
}
std::string mp_get_host_world_name()
{
    return ccb::internal::mp_split::mp_session().host_info.world_name;
}
std::string mp_client_host_world_name()
{
    return ccb::internal::mp_split::mp_session().admission.client_host_world_name;
}
void mp_set_client_host_world_name( const std::string &name )
{
    mp_set_client_host_world_name( ccb::internal::mp_split::mp_session(), name );
}
void mp_set_host_player_name( const std::string &name )
{
    mp_set_host_player_name( ccb::internal::mp_split::mp_session(), name );
}
std::string mp_get_host_player_name()
{
    return ccb::internal::mp_split::mp_session().host_info.player_name;
}
std::string mp_client_host_player_name()
{
    return ccb::internal::mp_split::mp_session().admission.client_host_player_name;
}
void mp_set_client_host_player_name( const std::string &name )
{
    mp_set_client_host_player_name( ccb::internal::mp_split::mp_session(), name );
}
void mp_store_pending_welcome( const std::string &msg )
{
    mp_store_pending_welcome( ccb::internal::mp_split::mp_session(), msg );
}
bool mp_request_host_session( uint16_t port, const std::string &password,
                              const std::string &version )
{
    return mp_request_host_session( port, password, version, default_room_players );
}
bool mp_request_host_session( uint16_t port, const std::string &password,
                              const std::string &version, int room_players )
{
    return mp_request_host_session( ccb::internal::mp_split::mp_session(),
                                    port, password, version, room_players,
                                    "0.0.0.0", true );
}
bool mp_menu_start_host_session()
{
    const ccb::legacy_frontends::menus::coop_profile profile =
        ccb::legacy_frontends::menus::load_coop_profile();
    return mp_request_host_session(
               profile.host_port,
               ccb::legacy_frontends::menus::get_coop_session_host_password(),
               getVersionString(),
               profile.host_max_players );
}
void mp_menu_cancel_host()
{
    world_session &session = ccb::internal::mp_split::mp_session();
    session.pending_host_start.reset();
    session.hosting.stop();
    set_host_mode( session, false );
}
bool mp_close_host_session()
{
    return g != nullptr && mp_close_host_session( g->runtime() );
}
WORLD *mp_ensure_client_scratch_world()
{
    worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    return ccb::internal::mp_split::mp_ensure_client_scratch_world( wf );
}
bool mp_world_coop_block( const std::string &worldname,
                          std::vector<std::string> &block_reasons,
                          std::vector<std::string> &warn_reasons )
{
    const worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    return ccb::internal::mp_split::mp_world_coop_block(
               wf, worldname, block_reasons, warn_reasons );
}
bool mp_world_has_history( const std::string &worldname )
{
    const worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    return ccb::internal::mp_split::mp_world_has_history( wf, worldname );
}
std::string mp_world_marker_badge( const std::string &worldname )
{
    const worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    return ccb::internal::mp_split::mp_world_marker_badge( wf, worldname );
}
void mp_world_marker_update()
{
    if( g != nullptr ) {
        mp_world_marker_update( g->runtime() );
    }
}
std::string mp_menu_coop_status_text()
{
    const world_session &session = ccb::internal::mp_split::mp_session();
    if( is_host_mode( session ) ) {
        if( session.pending_host_start ) {
            return string_format(
                       _( "Co-op: armed on port %d (%d players) — pick world / character" ),
                       static_cast<int>( session.pending_host_start->port ),
                       session.pending_host_start->room_players );
        }
        if( const std::shared_ptr<server> srv = session.hosting.active_server() ) {
            return string_format(
                       _( "Co-op: hosting on port %d (%d/%d players)" ),
                       static_cast<int>( srv->port() ),
                       static_cast<int>( session.remote_players.size() ),
                       srv->max_remote_players() );
        }
        return std::string( _( "Co-op: hosting — waiting for players" ) );
    }
    if( is_client_mode( session ) ) {
        const std::string &world_name = session.admission.client_host_world_name;
        if( !mp_client_host_has_avatar( session ) ) {
            return world_name.empty()
                   ? std::string( _( "Co-op: connected to dedicated server — pick character" ) )
                   : string_format(
                       _( "Co-op: connected to dedicated server (%s) — pick character" ),
                       world_name );
        }
        return world_name.empty()
               ? std::string( _( "Co-op: connected to host — pick character" ) )
               : string_format( _( "Co-op: connected to \"%s\" — pick character" ), world_name );
    }
    return std::string();
}

// mp_gamestate_social wrappers
void mp_handle_pass_item( character_id target )
{
    if( g != nullptr ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            mp_handle_pass_item( g->runtime(), target );
        } );
    }
}
void mp_high_five( character_id target )
{
    if( g != nullptr ) {
        mp_high_five( g->runtime(), target );
    }
}
void mp_sync_note_add( const tripoint_abs_omt &pos, std::string_view text )
{
    mp_sync_note_add( ccb::internal::mp_split::mp_session(), pos, text );
}
void mp_sync_note_delete( const tripoint_abs_omt &pos )
{
    mp_sync_note_delete( ccb::internal::mp_split::mp_session(), pos );
}
void mp_sync_note_danger( const tripoint_abs_omt &pos, int radius, bool dangerous )
{
    mp_sync_note_danger( ccb::internal::mp_split::mp_session(), pos, radius, dangerous );
}

// mp_gamestate_turn wrappers
void refresh_resident_regions( bool before_primary_relocation )
{
    if( g != nullptr ) {
        refresh_resident_regions( g->runtime(), before_primary_relocation );
    }
}
void grant_client_turn()
{
    if( g != nullptr ) {
        grant_client_turn( g->runtime() );
    }
}
void wait_for_client_action()
{
    if( g != nullptr ) {
        wait_for_client_action( g->runtime() );
    }
}
bool host_is_in_wait_activity()
{
    return g != nullptr && host_is_in_wait_activity( g->runtime() );
}
bool should_advance_calendar()
{
    return g == nullptr || should_advance_calendar( *g->runtime().multiplayer_session() );
}
bool client_begin_simulation_turn()
{
    return g != nullptr && client_begin_simulation_turn( *g->runtime().multiplayer_session() );
}
bool should_fast_forward()
{
    return g != nullptr && should_fast_forward( g->runtime() );
}
void mp_after_quicksave()
{
    if( g != nullptr ) {
        mp_after_quicksave( g->runtime() );
    }
}
void mp_notify_session_ending()
{
    mp_notify_session_ending( ccb::internal::mp_split::mp_session() );
}

// mp_helpers wrappers
client_connection *current_client_connection()
{
    return g ? &ccb::internal::mp_split::mp_session().client : nullptr;
}
std::shared_ptr<server> get_active_server()
{
    return g ? ccb::internal::mp_split::mp_session().hosting.active_server() : nullptr;
}
event_queue &get_mp_queue()
{
    return ccb::internal::mp_split::mp_session().hosting.events();
}
bool is_server_mode()
{
    return g && ccb::internal::mp_split::mp_session().server_mode;
}
void set_server_mode( bool enabled )
{
    ccb::internal::mp_split::mp_session().server_mode = enabled;
}
bool is_host_mode()
{
    return g && ccb::internal::mp_split::mp_session().host_mode;
}
void set_host_mode( bool enabled )
{
    ccb::internal::mp_split::mp_session().host_mode = enabled;
}
bool is_session_active()
{
    return g != nullptr && is_session_active( ccb::internal::mp_split::mp_session() );
}
bool is_hosting()
{
    return g != nullptr && is_hosting( ccb::internal::mp_split::mp_session() );
}
void host_queue_sfx( const std::string &id, const std::string &variant, int vol )
{
    if( g != nullptr ) {
        host_queue_sfx( g->runtime(), id, variant, vol );
    }
}
} // namespace cata_mp
