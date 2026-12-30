#pragma once
#ifndef CATA_SRC_MP_TURN_SYNC_API_H
#define CATA_SRC_MP_TURN_SYNC_API_H

#include <string>
#include <string_view>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/character/player_identity.h"

class Character;
class npc;

namespace ccb::sim
{
class WorldMutationLog;
class WorldRuntime;
} // namespace ccb::sim

namespace cata_mp
{
struct remote_player_session;
struct world_session;

// Minimum moves_total for the partner's activity to surface the "Help with
// task" bump-menu entry.
constexpr int HELPER_MIN_MOVES_TOTAL = 10000;

// Turn & event loop hooks.
void process_mp_events( ccb::sim::WorldRuntime &rt );
void process_mp_events();
void process_session_turn( ccb::sim::WorldRuntime &rt );
void process_session_turn();

void grant_client_turn( ccb::sim::WorldRuntime &rt );
void grant_client_turn();
void wait_for_client_action( ccb::sim::WorldRuntime &rt );
void wait_for_client_action();

void set_last_monmove_ms( world_session &session, int ms );
void set_last_host_action_label( world_session &session, const std::string &label );

void host_broadcast_vehicle_step( ccb::sim::WorldRuntime &rt );
void host_broadcast_vehicle_step( ccb::sim::WorldRuntime &rt,
                                  const ccb::sim::WorldMutationLog &mutation_log );
void host_broadcast_post_action( ccb::sim::WorldRuntime &rt );

std::string serialize_remote_player_state( const ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient,
        const std::vector<tripoint_abs_ms> &changed_tiles = {} );
std::string serialize_remote_player_state( remote_player_session &recipient,
        const std::vector<tripoint_abs_ms> &changed_tiles = {} );
std::string format_json_double( double value );

bool host_is_in_wait_activity( const ccb::sim::WorldRuntime &rt );
bool host_is_in_wait_activity();
bool should_advance_calendar( const world_session &session );
bool should_advance_calendar();
bool is_passive_activity( const std::string &activity_id_str );
bool should_fast_forward( const ccb::sim::WorldRuntime &rt );
bool should_fast_forward();
bool mp_in_burst_mode( const ccb::sim::WorldRuntime &rt );

bool is_host_waiting_for_client( const world_session &session );
bool is_host_waiting_for_client();
bool client_acted_this_turn( const world_session &session );
bool client_acted_this_turn();
bool partner_in_interactive_activity( const ccb::sim::WorldRuntime &rt );
bool partner_in_interactive_activity();

// Proxy NPC turn & activity lifecycle.
void mp_tick_proxy_activity( ::npc &guy );
bool prepare_remote_character_turn( npc &actor );
void finish_remote_character_turn( npc &actor );
void host_queue_sfx( ccb::sim::WorldRuntime &rt, const std::string &id,
                     const std::string &variant, int vol );
void host_queue_sfx( const std::string &id, const std::string &variant, int vol );
void notify_client_host_died( world_session &session );

// Partner & social helpers.
player_id partner_identity( const ccb::sim::WorldRuntime &rt, character_id actor );
player_id partner_identity( character_id actor );
std::string client_partner_action( ccb::sim::WorldRuntime &rt, const std::string &action,
                                   character_id target );
bool is_partner_npc( const ccb::sim::WorldRuntime &rt, character_id id );
bool is_partner_npc( character_id id );
bool is_partner_in_wait_activity( const ccb::sim::WorldRuntime &rt,
                                  character_id target = character_id() );
bool is_partner_helping( const ccb::sim::WorldRuntime &rt, character_id helper,
                         character_id worker );
bool is_partner_helping( character_id helper, character_id worker );
bool start_helping_partner( ccb::sim::WorldRuntime &rt, character_id target );
bool start_helping_partner( character_id target );
bool partner_activity_accepts_help( const ccb::sim::WorldRuntime &rt,
                                    character_id target = character_id() );
bool partner_activity_accepts_help( character_id target = character_id() );
int partner_activity_moves_total( const ccb::sim::WorldRuntime &rt,
                                  character_id target = character_id() );
int partner_activity_moves_total( character_id target = character_id() );
int partner_activity_pct( const ccb::sim::WorldRuntime &rt );
int partner_activity_pct();
bool tap_waiting_partner( const Character &who, Character &target );
void mark_partner_swap_pending( ccb::sim::WorldRuntime &rt, character_id target );
void mark_partner_push_pending( ccb::sim::WorldRuntime &rt, character_id target );
::npc *get_partner_npc( const ccb::sim::WorldRuntime &rt,
                        character_id target = character_id() );
::npc *get_partner_npc( character_id target = character_id() );

void mp_handle_pass_item( ccb::sim::WorldRuntime &rt, character_id target = character_id() );
void mp_handle_pass_item( character_id target = character_id() );
void mp_high_five( ccb::sim::WorldRuntime &rt, character_id target = character_id() );
void mp_high_five( character_id target = character_id() );
void mp_relay_shout( world_session &session, int vol, bool order );
void mp_templates_sync_on_join( world_session &session );

// Overmap note sync.
void mp_sync_note_add( world_session &session, const tripoint_abs_omt &pos, std::string_view text );
void mp_sync_note_add( const tripoint_abs_omt &pos, std::string_view text );
void mp_sync_note_delete( world_session &session, const tripoint_abs_omt &pos );
void mp_sync_note_delete( const tripoint_abs_omt &pos );
void mp_sync_note_danger( world_session &session, const tripoint_abs_omt &pos, int radius,
                          bool dangerous );
void mp_sync_note_danger( const tripoint_abs_omt &pos, int radius, bool dangerous );

// Lighting & host proxy lookup.
struct player_light {
    tripoint_bub_ms position;
    float luminance;
};
std::vector<player_light> player_lights( const ccb::sim::WorldRuntime &rt );
character_id get_host_npc_character_id( const world_session &session );
character_id get_host_npc_character_id();

} // namespace cata_mp

#endif // CATA_SRC_MP_TURN_SYNC_API_H
