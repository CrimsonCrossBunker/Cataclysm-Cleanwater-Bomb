#pragma once
#ifndef CATA_SRC_MP_CLIENT_SYNC_API_H
#define CATA_SRC_MP_CLIENT_SYNC_API_H

#include <climits>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "protocol/command.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_session_state_api.h"

class Character;
class aim_activity_actor;
class item;
class item_location;
class monster;
struct map_viewpoint;

namespace Pickup
{
struct selection;
} // namespace Pickup

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata_mp
{
enum class melee_action;
struct throw_intent;
struct world_session;

using mp_choice_handler =
    std::function<ccb::protocol::ChoiceAnswer( const ccb::protocol::ChoiceSpec & )>;

// Client incoming message application & turn progression.
void client_process_incoming( ccb::sim::WorldRuntime &rt );
void client_process_incoming();
bool client_apply_message( ccb::sim::WorldRuntime &rt, const std::string &msg );
bool client_apply_message( const std::string &msg );
void client_wait_for_initial_position( ccb::sim::WorldRuntime &rt );
bool client_begin_simulation_turn( world_session &session );
bool client_begin_simulation_turn();

// Client choice resolver & structured connection status queries.
void mp_set_choice_handler( world_session &session, mp_choice_handler handler );
std::string mp_client_reject_code( const world_session &session );
std::string mp_client_disconnect_reason( const world_session &session );
bool mp_client_host_has_avatar( const world_session &session );
std::vector<mp_roster_entry> mp_client_roster_snapshot( const world_session &session );

// Client action enrichment & forwarding.
void client_close_peek( ccb::sim::WorldRuntime &rt, int64_t request );
bool client_name_monster( ccb::sim::WorldRuntime &rt, const monster &subject,
                          const tripoint_abs_ms &origin, const std::string &name,
                          const std::optional<map_viewpoint> &observation );
std::string client_enrich_action( const ccb::sim::WorldRuntime &rt, const std::string &json );
std::string client_enrich_action( const std::string &json );
void client_request_pickup( ccb::sim::WorldRuntime &rt, const Pickup::selection &selection );
void client_request_pickup( const Pickup::selection &selection );
void client_request_melee( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &target,
                           melee_action action, const matec_id &technique = matec_id() );
void client_request_melee( const tripoint_bub_ms &target, melee_action action,
                           const matec_id &technique = matec_id() );

bool client_uses_firearm_intents( const ccb::sim::WorldRuntime &rt, const item &weapon );
bool client_uses_firearm_intents( const item &weapon );
void client_start_firearm_activity( ccb::sim::WorldRuntime &rt, unsigned int bionic_uid = 0 );
void client_finish_firearm_activity( ccb::sim::WorldRuntime &rt );
void client_apply_firearm_preview( ccb::sim::WorldRuntime &rt, aim_activity_actor &aim );
void client_finish_ready_firearm_activity( ccb::sim::WorldRuntime &rt );
firearm_view_phase client_firearm_phase( const world_session &session );
firearm_view_phase client_firearm_phase();
void client_request_firearm( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &target,
                             const std::string &action );
void client_request_firearm( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &target,
                             const std::string &action, const item_location &ammo,
                             int burst_rounds = 0 );
void client_request_firearm( const tripoint_bub_ms &target, const std::string &action,
                             const item_location &ammo, int burst_rounds = 0 );
void client_cancel_firearm_activity( ccb::sim::WorldRuntime &rt, bool unload_ras );
void client_request_throw( ccb::sim::WorldRuntime &rt, const throw_intent &intent );
void client_request_throw( const throw_intent &intent );

// Client ACK / activity / vehicle-control state.
void client_mark_action_sent( world_session &session );
void client_mark_action_sent();
bool is_client_waiting_for_ack( const world_session &session );
bool is_client_waiting_for_ack();
void mp_client_post_action( ccb::sim::WorldRuntime &rt, int pre_moves = INT_MAX );
void mp_client_post_action( int pre_moves = INT_MAX );

void set_client_turn_activity( world_session &session, const std::string &activity_id_str );
const std::string &get_client_turn_activity( const world_session &session );
void client_dispatch_wait_for_activity( ccb::sim::WorldRuntime &rt,
                                        const activity_id &pre_id = activity_id(),
                                        bool force_idle = false );
void client_dispatch_wait_for_activity( const activity_id &pre_id = activity_id(),
                                        bool force_idle = false );
void client_send_activity_start( world_session &session, const std::string &activity_id_str );
void client_send_activity_end( world_session &session, const std::string &activity_id_str );

int ms_since_last_grant( const world_session &session );
bool client_render_can_throttle( const ccb::sim::WorldRuntime &rt );
bool client_ctrl_veh( const world_session &session );
bool client_ctrl_veh();
void set_client_ctrl_veh( world_session &session, bool b );
tripoint_abs_ms client_ctrl_veh_abs( const world_session &session );

bool is_client_host_at( const ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &abs );
bool client_suppress_self_gravity( const Character &who );

} // namespace cata_mp

#endif // CATA_SRC_MP_CLIENT_SYNC_API_H
