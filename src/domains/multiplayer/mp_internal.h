#pragma once
#ifndef CATA_SRC_DOMAINS_MULTIPLAYER_MP_INTERNAL_H
#define CATA_SRC_DOMAINS_MULTIPLAYER_MP_INTERNAL_H

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "character_id.h"
#include "coordinates.h"
#include "mp_apply_watchdog.h"
#include "mp_gamestate.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"

class Character;
class JsonObject;
class JsonOut;
class activity_actor;
class build_construction_activity_actor;
class character_action_guard;
class consume_activity_actor;
class craft_activity_actor;
class dialogue;
class dialogue_window;
class firstaid_activity_actor;
class insert_item_activity_actor;
class item;
class map;
class npc;
class player_activity;
class reload_activity_actor;
class unload_activity_actor;
struct talk_topic;

namespace ccb::internal::mp_split
{

class mp_apply_step
{
    public:
        explicit mp_apply_step( std::string label );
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
cata_mp::world_session &mp_session();
void mp_log_host( const std::string &msg );
void mp_log_client( const std::string &msg );
npc *mp_loaded_actor( cata_mp::actor_binding &binding );
npc *mp_remote_actor( cata_mp::remote_player_session &recipient );
map &remote_actor_map( const cata_mp::remote_player_session &recipient, const npc &actor );
map &recipient_map( cata_mp::remote_player_session &recipient );
const cata_mp::peer_observation &mp_partner_observation( character_id target = character_id() );
npc *mp_host_view_actor();
cata_mp::client_connection *current_client_connection();
std::shared_ptr<cata_mp::server> get_active_server();
cata_mp::event_queue &get_mp_queue();
int64_t mp_mono_ms();
std::pair<int, int> mp_worst_limb_hp( const Character &c );
const cata_mp::peek_authorization *active_peek( cata_mp::remote_player_session &recipient );
std::string json_escape_str( std::string_view s );
std::string mp_format_activity( const std::string &act_id );
std::string mp_partner_display_name();
std::string mp_activity_verb_phrase( const std::string &act_id );
void mp_partner_activity_transition_check();
void mp_chat_display( const std::string &from, const std::string &text, bool from_host );
void mp_handle_chat_msg( const std::string &msg );

// HUD bridge (implemented in src/mp_gamestate.cpp where mp_hud_t/mp_edge_t are complete).
void mark_mp_hud_resize();
void reset_mp_hud();

// mp_gamestate session & lifecycle helpers.
void mp_client_apply_host_seed();
void parse_welcome_fields( const std::string &msg, bool apply_seed_now );
void mp_start_pending_host();
void mp_clear_pending_host_start();

// mp_gamestate player admission & cleanup helpers.
void mp_save_npc_ids();
void mp_cleanup_stale_npcs();
void mp_cull_local_npcs();
void spawn_remote_player( const std::string &name, const cata_mp::peer_admission &admission,
                          const cata_mp::player_credentials &player,
                          const JsonObject *initial = nullptr );
void release_remote_player( cata_mp::remote_player_session &recipient );
void remove_remote_player( cata_mp::remote_player_session &recipient );

// mp_gamestate turn & partner helpers.
std::string activity_help_target( const player_activity &activity );
int mp_compute_activity_pct( const player_activity &act );
void mp_cancel_help_if_partner_done();
void grant_remote_turn( cata_mp::remote_player_session &recipient );
bool remote_turns_pending();

// mp_gamestate host messaging & action dispatch.
void flush_action_msgs( cata_mp::remote_player_session &recipient, unsigned long long pre_msg,
                        const std::string &npc_name );
void mp_addressee_to_you( std::string &s, const std::string &own_name, const std::string &name );
void send_post_action_state( cata_mp::server &host, cata_mp::remote_player_session &recipient );
void send_inventory_activity_observers( const cata_mp::remote_player_session &initiator );
void finish_remote_grant( cata_mp::remote_player_session &recipient, const char *action_name );
void srv_emit_ack( cata_mp::remote_player_session &recipient, const char *action_name );
void publish_inventory_update( cata_mp::remote_player_session &recipient );
Character *resolve_partner_target( cata_mp::remote_player_session &sender,
                                   const JsonObject &message );
bool handle_remote_combat_action( cata_mp::remote_player_session &recipient, npc *&remote,
                                  const std::string &action, const JsonObject &jo );
void handle_remote_action( cata_mp::remote_player_session &recipient, std::string_view name,
                           const std::string &msg );

// mp_gamestate world, tile, vehicle, entity, and client state sync.
void mp_drain_pending_omsync();
std::string build_overmap_sync( cata_mp::remote_player_session &recipient );
std::string build_map_sync_z( cata_mp::remote_player_session &recipient, int az,
                              bool complete = false );
std::string build_map_sync( cata_mp::remote_player_session &recipient, bool complete = false );
void apply_pending_terrain();
void apply_overmap_sync_msg( const std::string &msg );
void apply_map_sync_msg( const std::string &msg );
std::string build_tile_changes( cata_mp::remote_player_session &recipient,
                                const tripoint_abs_ms &center, int radius );
std::string build_monster_list( cata_mp::remote_player_session &recipient,
                                const tripoint_abs_ms &center, int radius );
std::string build_viewport( cata_mp::remote_player_session &recipient,
                            const tripoint_bub_ms &center );
std::string build_player_roster( cata_mp::remote_player_session &recipient );
std::string build_npc_roster( cata_mp::remote_player_session &recipient, const Character &viewer );
void apply_tile_changes( JsonObject &jo );
void apply_vehicle_sync( JsonObject &jo );
void apply_monster_sync( JsonObject &jo );
void client_teleport_avatar( const tripoint_abs_ms &abs_pos );
void update_client_host_npc( const tripoint_abs_ms &abs_pos, const std::string &name,
                             bool in_veh, bool ctrl_veh );
void apply_player_roster( const JsonObject &message );
void apply_npc_roster( const JsonObject &message );
void leave_client_replica( const std::string &reason );
void apply_host_appearance_and_gear( const JsonObject &jo );
void apply_host_effects_and_hp( const JsonObject &jo );
void apply_client_bodyparts_and_damage( const JsonObject &jo );

// mp_gamestate social & templates wire-sync helpers.
bool mp_apply_high_five( Character &who );
void mp_handle_shout_recv( cata_mp::remote_player_session &recipient, const std::string &msg );
void mp_handle_high_five_recv( const std::string &msg );
void mp_handle_note_sync( const std::string &msg );
void mp_templates_sync_on_join( const cata_mp::peer_admission &recipient );
void mp_handle_templates_list( const std::string &msg,
                               const cata_mp::peer_admission &recipient = {} );
void mp_handle_template_request( const std::string &msg,
                                 const cata_mp::peer_admission &recipient = {} );
void mp_handle_template_data( const std::string &msg );

// mp_inventory_activity UI bridge (implemented in src/mp_inventory_activity.cpp).
std::shared_ptr<dialogue_window> create_owned_dialogue_window(
    bool is_computer, bool is_not_conversation, const std::string &remote_name );
std::string dialogue_speaker_name( dialogue &session, const dialogue_window &window );
bool dialogue_window_is_computer( const dialogue_window &window );
const std::string &dialogue_window_remote_name( const dialogue_window &window );
bool dialogue_window_is_not_conversation( const dialogue_window &window );
bool dialogue_window_is_remote( const dialogue_window &window );
std::optional<talk_topic> dialogue_select_special_talk(
    dialogue &session, const std::string &action, uint64_t revision, dialogue_window &window );
void update_client_dialogue_window( std::shared_ptr<dialogue_window> &ui, bool reset,
                                    const cata_mp::dialogue_view_prompt &prompt );
void query_client_dialogue_prompt( dialogue_window &d_win,
                                   const cata_mp::dialogue_view_prompt &prompt );

// mp_inventory_activity client transport helpers.
bool begin_client_inventory_activity( const player_activity &activity );
bool begin_client_inventory_activity( const activity_actor &actor );
void send_inventory_activity( const std::string &operation,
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
reload_activity_actor *native_reload( Character &who );
unload_activity_actor *native_unload( Character &who );
insert_item_activity_actor *native_insert( Character &who );
consume_activity_actor *native_consume( Character &who );
firstaid_activity_actor *native_firstaid( Character &who );
craft_activity_actor *native_craft( Character &who );
build_construction_activity_actor *native_construction( Character &who );
bool start_construction( Character &who, map &here, const JsonObject &request,
                         const std::string &kind );
bool start_craft( Character &who, const JsonObject &request, bool repeat = false );
bool resume_craft( Character &who, map &here, const JsonObject &request );
bool start_read( Character &who, map &here, const JsonObject &request );
bool start_firstaid( Character &who, map &here, const JsonObject &request );
bool start_consume( Character &who, map &here, const JsonObject &request );
void start_movement( Character &who, map &here, const JsonObject &request, bool vertical );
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
bool reload_locations_accessible( Character &who, map &here,
                                  const reload_activity_actor &actor );
bool reload_wield_allowed( const Character &who, const reload_activity_actor &actor,
                           const item &preview );
bool start_reload( Character &who, map &here, const JsonObject &request );
void execute_inventory_activity_start( Character &who, map &here, const JsonObject &request,
                                       cata_mp::inventory_activity_host_state &state,
                                       bool &zone_editor_requested, bool &zone_action_menu,
                                       std::optional<vertical_move_prompt> &vertical_prompt,
                                       const character_action_guard &lifetime, int64_t sequence );

// mp_inventory_activity client view update helpers.
bool inventory_activity_needs_input( const cata_mp::inventory_activity_client_state &view );
void flush_client_craft_notices( cata_mp::inventory_activity_client_state &view );
void handle_finished_client_inventory_activity( cata_mp::inventory_activity_client_state &view );
bool handle_client_pre_construction_prompts( cata_mp::inventory_activity_client_state &view );
void handle_client_post_construction_prompts( cata_mp::inventory_activity_client_state &view );

} // namespace ccb::internal::mp_split

#endif // CATA_SRC_DOMAINS_MULTIPLAYER_MP_INTERNAL_H
