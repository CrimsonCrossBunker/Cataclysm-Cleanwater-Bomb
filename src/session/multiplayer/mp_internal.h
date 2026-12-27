#pragma once
#ifndef CATA_SRC_DOMAINS_MULTIPLAYER_MP_INTERNAL_H
#define CATA_SRC_DOMAINS_MULTIPLAYER_MP_INTERNAL_H

#include <chrono> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "session/multiplayer/mp_apply_watchdog.h" // IWYU pragma: export
#include "session/multiplayer/mp_gamestate.h" // IWYU pragma: export
#include "session/multiplayer/mp_inventory_activity.h" // IWYU pragma: export
#include "session/multiplayer/mp_world_session.h" // IWYU pragma: export

class Character;
class JsonObject;
class JsonOut;
class activity_actor;
class character_action_guard;
struct dialogue;
class item;
class map;
class npc;
class player_activity;
struct talk_topic;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::mp_split
{

class mp_apply_step
{
    public:
        explicit mp_apply_step( ccb::sim::WorldRuntime &rt, std::string label );
        mp_apply_step( const mp_apply_step & ) = delete;
        mp_apply_step &operator=( const mp_apply_step & ) = delete;
        ~mp_apply_step();

    private:
        std::string label_;
        std::chrono::steady_clock::time_point t0_;
        cata_mp::apply_watchdog &watchdog_;
        cata_mp::apply_watchdog::token token_;
};

// Core session, logging, and presentation helpers (defined in mp_helpers.cpp).
// STEP3-LEGACY-WRAPPER (LF-ONLY)
cata_mp::world_session &mp_session();
npc *mp_loaded_actor( const ccb::sim::WorldRuntime &rt, cata_mp::actor_binding &binding );
npc *mp_remote_actor( const ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient );
map &remote_actor_map( const ccb::sim::WorldRuntime &rt,
                       const cata_mp::remote_player_session &recipient, const npc &actor );
map &recipient_map( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient );
const cata_mp::peer_observation &mp_partner_observation( const ccb::sim::WorldRuntime &rt,
        character_id target = character_id() );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
const cata_mp::peer_observation &mp_partner_observation( character_id target = character_id() );
npc *mp_host_view_actor( const ccb::sim::WorldRuntime &rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
npc *mp_host_view_actor();
int64_t mp_mono_ms();
std::pair<int, int> mp_worst_limb_hp( const Character &c );
const cata_mp::peek_authorization *active_peek( const ccb::sim::WorldRuntime &rt,
        cata_mp::remote_player_session &recipient );
std::string json_escape_str( std::string_view s );
std::string mp_format_activity( const std::string &act_id );
std::string mp_partner_display_name( const ccb::sim::WorldRuntime &rt );
std::string mp_activity_verb_phrase( const std::string &act_id );
void mp_partner_activity_transition_check( ccb::sim::WorldRuntime &rt );
void mp_chat_display( ccb::sim::WorldRuntime &rt, const std::string &from, const std::string &text,
                      bool from_host );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_chat_display( const std::string &from, const std::string &text, bool from_host );
void mp_handle_chat_msg( ccb::sim::WorldRuntime &rt, const std::string &msg );

// HUD bridge (implemented in src/mp_gamestate.cpp where mp_hud_t/mp_edge_t are complete).
void mark_mp_hud_resize();
void reset_mp_hud();

// mp_gamestate session & lifecycle helpers.
void mp_client_apply_host_seed( ccb::sim::WorldRuntime &rt );
void parse_welcome_fields( cata_mp::world_session &session, ccb::sim::WorldRuntime *rt,
                           const std::string &msg, bool apply_seed_now );
bool mp_world_has_history( const worldfactory *wf, const std::string &worldname );
::WORLD *mp_ensure_client_scratch_world( worldfactory *wf );
bool mp_world_coop_block( const worldfactory *wf, const std::string &worldname,
                          std::vector<std::string> &block_reasons,
                          std::vector<std::string> &warn_reasons );
std::string mp_world_marker_badge( const worldfactory *wf, const std::string &worldname );
void mp_start_pending_host( ccb::sim::WorldRuntime &rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_start_pending_host();
void mp_clear_pending_host_start( cata_mp::world_session &session );

// mp_gamestate player admission & cleanup helpers.
cata_mp::player_store &mp_world_players( ccb::sim::WorldRuntime &rt );
std::optional<std::string> mp_restore_player_record( ccb::sim::WorldRuntime &rt,
        const cata_mp::player_credentials &player );
std::string mp_serialize_player_json( const npc &remote );
bool mp_save_remote_player_session( ccb::sim::WorldRuntime &rt,
                                    cata_mp::remote_player_session &recipient );
void mp_release_guest_seat( npc &guest );
void mp_save_npc_ids( const ccb::sim::WorldRuntime &rt );
void mp_cleanup_stale_npcs( ccb::sim::WorldRuntime &rt );
void mp_cull_local_npcs( ccb::sim::WorldRuntime &rt );
void spawn_remote_player( ccb::sim::WorldRuntime &rt, const std::string &name,
                          const cata_mp::peer_admission &admission,
                          const cata_mp::player_credentials &player,
                          const JsonObject *initial = nullptr );
void release_remote_player( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient );
void remove_remote_player( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient );

// mp_gamestate turn & partner helpers.
std::string activity_help_target( const player_activity &activity );
int mp_compute_activity_pct( const ccb::sim::WorldRuntime &rt, const player_activity &act );
void mp_cancel_help_if_partner_done( ccb::sim::WorldRuntime &rt );
void grant_remote_turn( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient );
bool remote_turns_pending( const cata_mp::world_session &session );

// mp_gamestate host messaging & action dispatch.
void send_post_action_state( ccb::sim::WorldRuntime &rt, cata_mp::server &host,
                             cata_mp::remote_player_session &recipient );
void send_inventory_activity_observers( const ccb::sim::WorldRuntime &rt,
                                        const cata_mp::remote_player_session &initiator );
void finish_remote_grant( cata_mp::remote_player_session &recipient, const char *action_name );
void srv_emit_ack( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                   const char *action_name );
void publish_inventory_update( const ccb::sim::WorldRuntime &rt,
                               cata_mp::remote_player_session &recipient );
Character *resolve_partner_target( const ccb::sim::WorldRuntime &rt,
                                   cata_mp::remote_player_session &sender,
                                   const JsonObject &message );
bool handle_remote_combat_action( ccb::sim::WorldRuntime &rt,
                                  cata_mp::remote_player_session &recipient, npc *&remote,
                                  const std::string &action, const JsonObject &jo );
void handle_remote_action( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                           std::string_view name, const std::string &msg );
void send_action_ack( const ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                      uint64_t action_seq, const std::string &status,
                      const std::string &reason = {} );
void send_remote_state_with_free_flag( const ccb::sim::WorldRuntime &rt,
                                       cata_mp::remote_player_session &recipient );
void finish_remote_world_command_sync( ccb::sim::WorldRuntime &rt,
                                       cata_mp::remote_player_session &recipient );
void handle_inventory_activity_action( ccb::sim::WorldRuntime &rt,
                                       cata_mp::remote_player_session &recipient, npc *remote,
                                       const std::string &action, const std::string &msg,
                                       JsonObject &jo, uint64_t action_seq );
void suspend_peer_for_choice( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                              uint64_t action_seq, ccb::protocol::ChoiceSpec spec,
                              std::string suspended_command_json,
                              std::string suspended_action_json,
                              bool is_inventory_activity = false );
bool dispatch_world_command_for_peer( ccb::sim::WorldRuntime &rt,
                                      cata_mp::remote_player_session &recipient, npc *remote,
                                      uint64_t action_seq, const ccb::protocol::WorldCommand &cmd,
                                      const std::string &action_json );
bool handle_choice_response_action( ccb::sim::WorldRuntime &rt,
                                    cata_mp::remote_player_session &recipient, npc *remote,
                                    const std::string &msg );
void handle_door_action( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                         npc *remote, const std::string &action, JsonObject &jo,
                         uint64_t action_seq );
void handle_partner_action( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                            npc *remote, const std::string &action, JsonObject &jo,
                            uint64_t action_seq );
void handle_wait_action( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient,
                         npc *remote, uint64_t action_seq );
void finish_inventory_activity_dispatch( ccb::sim::WorldRuntime &rt,
        cata_mp::remote_player_session &recipient, int original_z, int64_t request_seq,
        const std::string &result );
std::string stamp_client_action_seq( cata_mp::world_session &session, const std::string &json );

// mp_gamestate world, tile, vehicle, entity, and client state sync.
void mp_drain_pending_omsync( ccb::sim::WorldRuntime &rt );
std::string build_overmap_sync( const ccb::sim::WorldRuntime &rt,
                                cata_mp::remote_player_session &recipient );
std::string build_map_sync_z( const ccb::sim::WorldRuntime &rt,
                              cata_mp::remote_player_session &recipient, int az,
                              bool complete = false );
std::string build_map_sync( const ccb::sim::WorldRuntime &rt,
                            cata_mp::remote_player_session &recipient, bool complete = false );
void apply_pending_terrain( ccb::sim::WorldRuntime &rt );
void apply_overmap_sync_msg( ccb::sim::WorldRuntime &rt, const std::string &msg );
void apply_map_sync_msg( ccb::sim::WorldRuntime &rt, const std::string &msg );
std::string build_tile_changes( const ccb::sim::WorldRuntime &rt,
                                cata_mp::remote_player_session &recipient,
                                const tripoint_abs_ms &center, int radius );
std::string build_bodyparts_json( const Character &who, std::string *out_log );
std::string build_host_fields_json( const ccb::sim::WorldRuntime &rt,
                                    cata_mp::remote_player_session &recipient, const Character &host,
                                    const tripoint_abs_ms &host_pos );
std::string serialize_vehicles_state( const ccb::sim::WorldRuntime &rt,
                                      cata_mp::remote_player_session &recipient,
                                      std::string &removed_vehicles_json );
std::string build_monster_list( const ccb::sim::WorldRuntime &rt,
                                cata_mp::remote_player_session &recipient,
                                const tripoint_abs_ms &center, int radius );
std::string build_viewport( const ccb::sim::WorldRuntime &rt,
                            cata_mp::remote_player_session &recipient,
                            const tripoint_bub_ms &center );
std::string build_player_roster( const ccb::sim::WorldRuntime &rt,
                                 cata_mp::remote_player_session &recipient );
std::string build_npc_roster( const ccb::sim::WorldRuntime &rt,
                              cata_mp::remote_player_session &recipient, const Character &viewer );
void apply_tile_changes( ccb::sim::WorldRuntime &rt, JsonObject &jo );
void apply_vehicle_sync( ccb::sim::WorldRuntime &rt, JsonObject &jo );
void apply_monster_sync( ccb::sim::WorldRuntime &rt, JsonObject &jo );
void client_teleport_avatar( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &abs_pos );
void update_client_host_npc( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &abs_pos,
                             const std::string &name, bool in_veh, bool ctrl_veh );
void apply_player_roster( ccb::sim::WorldRuntime &rt, const JsonObject &message );
void apply_npc_roster( ccb::sim::WorldRuntime &rt, const JsonObject &message );
void leave_client_replica( ccb::sim::WorldRuntime &rt, const std::string &reason );
void apply_host_appearance_and_gear( ccb::sim::WorldRuntime &rt, const JsonObject &jo );
void apply_host_effects_and_hp( ccb::sim::WorldRuntime &rt, const JsonObject &jo );
void apply_client_bodyparts_and_damage( ccb::sim::WorldRuntime &rt, const JsonObject &jo );
bool try_apply_reject_or_shutdown_msg( ccb::sim::WorldRuntime &rt, const std::string &msg );
bool try_apply_action_ack_msg( ccb::sim::WorldRuntime &rt, const std::string &msg );
bool try_apply_choice_request_msg( ccb::sim::WorldRuntime &rt, const std::string &msg );
void apply_state_packet( ccb::sim::WorldRuntime &rt, const std::string &msg, Character &you );

// mp_gamestate social & templates wire-sync helpers.
bool mp_apply_high_five( Character &who );
void mp_handle_shout_recv( const ccb::sim::WorldRuntime &rt,
                           cata_mp::remote_player_session &recipient, const std::string &msg );
void mp_handle_high_five_recv( ccb::sim::WorldRuntime &rt, const std::string &msg );
void mp_handle_note_sync( ccb::sim::WorldRuntime &rt, const std::string &msg );
void mp_templates_sync_on_join( cata_mp::world_session &session,
                                const cata_mp::peer_admission &recipient );
void mp_handle_templates_list( cata_mp::world_session &session, const std::string &msg,
                               const cata_mp::peer_admission &recipient = {} );
void mp_handle_template_request( cata_mp::world_session &session, const std::string &msg,
                                 const cata_mp::peer_admission &recipient = {} );
void mp_handle_template_data( const std::string &msg );

// mp_inventory_activity client transport helpers.
bool begin_client_inventory_activity( ccb::sim::WorldRuntime &rt, const player_activity &activity );
bool begin_client_inventory_activity( ccb::sim::WorldRuntime &rt, const activity_actor &actor );
void send_inventory_activity( ccb::sim::WorldRuntime &rt, const std::string &operation,
                              const std::function<void( JsonOut & )> &fields = {} );

// mp_inventory_activity host dialogue helpers.
void start_owned_dialogue( Character &who, map &here, const JsonObject &request,
                           cata_mp::inventory_activity_host_state &state );
bool dialogue_session_participants_alive( const cata_mp::owned_dialogue_session &ds );
void dialogue_session_finish( cata_mp::owned_dialogue_session &ds, Character &who );
std::string dialogue_session_activity_id( const cata_mp::owned_dialogue_session &ds );
void dialogue_session_cancel( cata_mp::owned_dialogue_session &ds );
bool dialogue_session_choose( cata_mp::owned_dialogue_session &ds, Character &who, map &here,
                              const JsonObject &request,
                              cata_mp::inventory_activity_host_state &state );
const cata_mp::dialogue_view_prompt &dialogue_session_prompt(
    const cata_mp::owned_dialogue_session &ds );

// mp_inventory_activity host activity starters & execution helpers.
bool start_construction( Character &who, map &here, const JsonObject &request,
                         const std::string &kind );
bool start_craft( Character &who, const JsonObject &request );
bool resume_craft( Character &who, map &here, const JsonObject &request );
bool start_read( Character &who, map &here, const JsonObject &request );
bool start_firstaid( Character &who, map &here, const JsonObject &request );
bool start_consume( Character &who, map &here, const JsonObject &request );
void start_movement( Character &who, map &here, const JsonObject &request, bool vertical,
                     std::vector<tripoint_abs_ms> *changed_tiles = nullptr );
void refresh_vehicles_at_changed_tiles( const map &here,
                                        cata_mp::inventory_activity_host_state &state );
bool start_bionic_action( Character &who, const JsonObject &request, bool activate,
                          bool &refresh_observers );
bool start_spell( Character &who, const JsonObject &request );
void refresh_repaired_item( cata_mp::inventory_activity_host_state &state,
                            const item_source &target );
bool start_item_use( Character &who, map &here, const JsonObject &request,
                     cata_mp::inventory_activity_host_state &state, const std::string &kind );
bool start_insert( Character &who, map &here, const JsonObject &request );
bool start_reload( Character &who, map &here, const JsonObject &request );
bool try_handle_world_interact_start(
    Character &who, map &here, const JsonObject &request, const std::string &kind,
    cata_mp::inventory_activity_host_state &state, bool &zone_editor_requested,
    bool &zone_action_menu, const character_action_guard &lifetime );
void execute_inventory_activity_start( Character &who, map &here, const JsonObject &request,
                                       cata_mp::inventory_activity_host_state &state,
                                       bool &zone_editor_requested, bool &zone_action_menu,
                                       std::optional<vertical_move_prompt> &vertical_prompt,
                                       const character_action_guard &lifetime, int64_t sequence );

// mp_inventory_activity client view update helpers.
bool inventory_activity_needs_input( const cata_mp::inventory_activity_client_state &view );
void flush_client_craft_notices( ccb::sim::WorldRuntime &rt,
                                 cata_mp::inventory_activity_client_state &view );
void handle_finished_client_inventory_activity( ccb::sim::WorldRuntime &rt,
        cata_mp::inventory_activity_client_state &view );
bool handle_client_pre_construction_prompts( ccb::sim::WorldRuntime &rt,
        cata_mp::inventory_activity_client_state &view );
void handle_client_post_construction_prompts( ccb::sim::WorldRuntime &rt,
        cata_mp::inventory_activity_client_state &view );
void handle_client_remote_vehicle_prompt( ccb::sim::WorldRuntime &rt, Character &who,
        cata_mp::inventory_activity_client_state &view );
void handle_client_liquid_prompt( ccb::sim::WorldRuntime &rt, Character &who,
                                  cata_mp::inventory_activity_client_state &view );
void handle_client_craft_decision( ccb::sim::WorldRuntime &rt, Character &who,
                                   cata_mp::inventory_activity_client_state &view );

} // namespace ccb::internal::mp_split

#endif // CATA_SRC_DOMAINS_MULTIPLAYER_MP_INTERNAL_H
