#pragma once
#ifndef CATA_SRC_SESSION_MULTIPLAYER_MP_SESSION_HOOKS_IMPL_H
#define CATA_SRC_SESSION_MULTIPLAYER_MP_SESSION_HOOKS_IMPL_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sim/world/world_session_hooks.h"

namespace ccb::session::mp
{

class MpSessionHooksImpl final : public sim::session::IMpSessionHooks
{
    public:
        ~MpSessionHooksImpl() override = default;

        // Session mode & spatial/lifecycle hooks
        scent_map *scent_for_active_map( const sim::WorldRuntime &rt ) const override;
        void bind_world_session( sim::WorldRuntime &rt ) const override;
        bool is_client_mode( const sim::WorldRuntime &rt ) const override;
        bool is_hosting( const sim::WorldRuntime &rt ) const override;
        bool client_suppress_self_gravity( const Character &who ) const override;
        bool client_ctrl_veh( const sim::WorldRuntime &rt ) const override;
        protocol::world_coord client_ctrl_veh_abs(
            const sim::WorldRuntime &rt ) const override;
        protocol::world_coord mp_client_spawn_omt(
            const sim::WorldRuntime &rt ) const override;
        void mp_client_prepare_spawn( sim::WorldRuntime &rt ) const override;
        void mp_on_world_exit( sim::WorldRuntime &rt ) const override;
        void prepare_for_world_load( sim::WorldRuntime &rt ) const override;
        void refresh_resident_regions(
            sim::WorldRuntime &rt, bool before_primary_relocation ) const override;
        void host_broadcast_vehicle_step( sim::WorldRuntime &rt ) const override;
        void mp_log( const std::string &msg ) const override;
        void mp_log_safemode_check(
            const sim::WorldRuntime &rt, int newseen, int mostseen,
            int safe_mode ) const override;

        // Resident-region & falling-support session queries
        bool has_regions( const sim::WorldRuntime &rt ) const override;
        bool has_remote_players( const sim::WorldRuntime &rt ) const override;
        map *loaded_map_at_sm(
            const sim::WorldRuntime &rt, map &primary,
            const protocol::world_coord &sm_abs ) const override;
        map &map_for_sm(
            const sim::WorldRuntime &rt, map &primary,
            const protocol::world_coord &sm_abs ) const override;
        void visit_resident_maps(
            const sim::WorldRuntime &rt, map &primary,
            const std::function<void( map & )> &visitor ) const override;
        void for_each_active_map(
            const sim::WorldRuntime &rt, map &primary,
            const std::function<void( map & )> &visitor ) const override;
        void insert_pending_support(
            sim::WorldRuntime &rt, const protocol::world_coord &abs_ms ) const override;
        std::vector<protocol::world_coord> take_pending_support(
            sim::WorldRuntime &rt ) const override;
        void shift_map_with_regions(
            const sim::WorldRuntime &rt, map &here, int dx, int dy ) const override;
        void spawn_monsters_with_regions(
            const sim::WorldRuntime &rt, map &here ) const override;

        // Messaging, dialogue & partner hooks
        void mp_relay_shout(
            sim::WorldRuntime &rt, int volume, bool is_order ) const override;
        std::optional<std::string> queue_player_feedback_msg(
            const npc &actor, int msg_type, const std::string &text ) const override;
        void broadcast_observer_message_excl(
            sim::WorldRuntime &rt, const sim::MessageSpec &spec,
            const std::string &subject_name, const std::string &target_name,
            const std::optional<std::string> &exclude_player_id ) const override;
        void notify_craft_owner(
            sim::WorldRuntime &rt, int owner_id, const std::string &message,
            bool alarm ) const override;
        bool is_partner_npc( const sim::WorldRuntime &rt, int char_id ) const override;
        bool is_partner_helping(
            const sim::WorldRuntime &rt, int helper_id, int worker_id ) const override;
        bool is_partner_in_wait_activity(
            const sim::WorldRuntime &rt, int target_id ) const override;
        bool partner_activity_accepts_help(
            const sim::WorldRuntime &rt, int target_id ) const override;
        bool tap_waiting_partner(
            const Character &who, Character &target ) const override;
        bool start_helping_partner(
            sim::WorldRuntime &rt, int target_id ) const override;
        void mark_partner_swap_pending(
            sim::WorldRuntime &rt, int target_id ) const override;
        void mark_partner_push_pending(
            sim::WorldRuntime &rt, int target_id ) const override;
        void client_send_partner_action(
            sim::WorldRuntime &rt, const std::string &action,
            int target_id ) const override;
        void mp_handle_pass_item(
            sim::WorldRuntime &rt, int target_id ) const override;
        void mp_high_five( sim::WorldRuntime &rt, int target_id ) const override;
        std::optional<bool> client_start_dialogue(
            sim::WorldRuntime &rt, const talker &target, bool radio_contact,
            bool is_computer, bool is_not_conversation,
            const std::string &remote_name ) const override;

        // Host execution bridges
        bool execute_throw_cmd(
            Character &actor, map &here, const protocol::ThrowCmd &cmd,
            const cata_mp::peek_authorization *peek ) const override;
        cata_mp::firearm_outcome execute_firearm_cmd(
            Character &actor, map &here, cata_mp::firearm_state &state,
            const protocol::FirearmActionCmd &cmd ) const override;
        cata_mp::firearm_outcome execute_firearm_cmd_stateless(
            Character &actor, map &here,
            const protocol::FirearmActionCmd &cmd ) const override;
        void finish_firearm_activity(
            Character &who, cata_mp::firearm_state &state,
            bool canceled, bool unload_ras ) const override;
        std::string execute_pickup_request(
            Character &who, map &here, const JsonObject &request,
            cata_mp::pickup_host_state &state ) const override;
        bool execute_equipment_intent_json(
            Character &who, map &here, const std::string &raw_intent_json,
            std::string &out_operation ) const override;
        std::string execute_give_request(
            Character &giver, Character *receiver, const JsonObject &request,
            cata_mp::pickup_host_state &state, bool &out_transferred ) const override;
        std::string execute_inventory_activity_request(
            Character &who, map &here, const JsonObject &request,
            cata_mp::inventory_activity_host_state &state,
            cata_mp::pickup_host_state &inventory, bool authorized ) const override;
        void do_owned_wear_json(
            player_activity &activity, Character &who,
            std::string &selection_json ) const override;

        // Client inventory/ranged/world activity hooks
        sim::session::FirearmViewPhase client_firearm_phase(
            const sim::WorldRuntime &rt ) const override;
        bool client_uses_firearm_intents(
            const sim::WorldRuntime &rt, const item &weapon ) const override;
        void client_start_firearm_activity(
            sim::WorldRuntime &rt, unsigned int bionic_uid ) const override;
        void client_request_firearm(
            sim::WorldRuntime &rt, const protocol::world_coord &target_bub,
            const std::string &action ) const override;
        void client_apply_firearm_preview(
            sim::WorldRuntime &rt, aim_activity_actor &aim ) const override;
        void client_cancel_firearm_activity(
            sim::WorldRuntime &rt, bool unload_ras ) const override;
        void client_finish_firearm_activity( sim::WorldRuntime &rt ) const override;
        const item *bionic_firearm_source(
            const Character &who, unsigned int uid ) const override;
        void client_step_inventory_activity( sim::WorldRuntime &rt ) const override;
        void client_cancel_inventory_activity( sim::WorldRuntime &rt ) const override;
        void set_client_turn_activity(
            sim::WorldRuntime &rt, const std::string &activity_id_str ) const override;
        void client_send_activity_start(
            sim::WorldRuntime &rt, const std::string &activity_id_str ) const override;

        // Client action forwarding hooks
        bool client_name_monster(
            sim::WorldRuntime &rt, const monster &subject,
            const protocol::world_coord &origin_abs, const std::string &name,
            const map_viewpoint *observation ) const override;
        void client_request_melee(
            sim::WorldRuntime &rt, const protocol::world_coord &target_bub,
            protocol::MeleeActionKind action ) const override;
        bool client_auto_mine(
            sim::WorldRuntime &rt, const protocol::world_coord &target_abs ) const override;
        bool client_query_ledge_move(
            sim::WorldRuntime &rt, const protocol::world_coord &ledge_abs ) const override;
        bool client_query_vertical_move(
            sim::WorldRuntime &rt, int direction,
            const std::optional<protocol::world_coord> &ledge_abs ) const override;
        bool client_query_peek( sim::WorldRuntime &rt, int direction ) const override;
        bool client_peek(
            sim::WorldRuntime &rt, const protocol::world_coord &origin_abs,
            const protocol::world_coord &target_abs ) const override;
        std::optional<bool> client_activate_bionic(
            sim::WorldRuntime &rt, const bionic &bio,
            const bionic_activation_choices *choices ) const override;
        std::optional<bool> client_deactivate_bionic(
            sim::WorldRuntime &rt, const bionic &bio ) const override;
        std::optional<bool> client_cast_spell(
            sim::WorldRuntime &rt, const std::string &spell_id_str,
            const std::optional<protocol::world_coord> &target_abs ) const override;
        bool client_start_read(
            sim::WorldRuntime &rt, const item_location &book,
            const item_location &ereader, bool continuous,
            int learner_id ) const override;
        void client_start_reload(
            sim::WorldRuntime &rt, const item_location &selected,
            const item_location &target, const item_location &ammo,
            int quantity, int pocket, bool allow_theft,
            bool allow_hammer ) const override;
        bool client_activate_item(
            sim::WorldRuntime &rt, const item_location &source, std::string &method,
            const std::optional<protocol::world_coord> &target_abs,
            const item_activation_choices *choices ) const override;
        void client_resume_craft(
            sim::WorldRuntime &rt, const item_location &source ) const override;
        bool client_start_butchery(
            sim::WorldRuntime &rt,
            const std::vector<butchery_selection> &selected ) const override;
        bool client_start_disassembly(
            sim::WorldRuntime &rt,
            const std::vector<disassembly_selection> &selected,
            bool recursive ) const override;
        void client_start_construction(
            sim::WorldRuntime &rt, const construction_selection &selected ) const override;
        bool client_start_blueprint_construction(
            sim::WorldRuntime &rt, const std::string &construction_id_str,
            const protocol::world_coord &position_abs ) const override;
        bool client_change_construction(
            sim::WorldRuntime &rt, const protocol::world_coord &position_abs,
            std::int64_t uid, bool remove ) const override;
        bool client_examine_pry(
            sim::WorldRuntime &rt, const item_location &tool,
            const protocol::world_coord &target_abs ) const override;
        bool client_take_down_furniture(
            sim::WorldRuntime &rt,
            const deployed_furniture_selection &choice ) const override;
        bool client_terrain_examine(
            sim::WorldRuntime &rt, const terrain_examine_selection &choice ) const override;
        bool client_safe_interaction(
            sim::WorldRuntime &rt, const safe_interaction &choice ) const override;
        bool client_fireplace_selection(
            sim::WorldRuntime &rt, const fireplace_selection &choice ) const override;
        bool client_finish_arc_furnace(
            sim::WorldRuntime &rt, const arc_furnace::completion &choice ) const override;
        bool client_stook_command(
            sim::WorldRuntime &rt, const stook::command &choice ) const override;
        bool client_autoclave_command(
            sim::WorldRuntime &rt, const autoclave::command &choice ) const override;
        bool client_mill_command(
            sim::WorldRuntime &rt, const mill::command &choice ) const override;
        bool client_farming_command(
            sim::WorldRuntime &rt, const farming_command &command ) const override;
        bool client_kiln_command(
            sim::WorldRuntime &rt, const charcoal_kiln::command &command ) const override;
        bool client_smoking_rack_command(
            sim::WorldRuntime &rt, const smoking_rack::command &command ) const override;
        bool client_fermentation_command(
            sim::WorldRuntime &rt,
            const fermentation_vessel::command &command ) const override;
        bool client_keg_command(
            sim::WorldRuntime &rt, const keg::command &command ) const override;
        bool client_furniture_reload(
            sim::WorldRuntime &rt, const furniture_reload::command &command ) const override;
        bool client_siphon_vehicle(
            Character &who, map &here, vehicle &target,
            const vehicle_part &part ) const override;

        // IMpDomainActionHooks overrides (mp_session_hooks_impl_domains.cpp)
        bool is_server_mode( const sim::WorldRuntime &rt ) const override;
        bool is_mp_mode( const sim::WorldRuntime &rt ) const override;
        bool is_session_active( const sim::WorldRuntime &rt ) const override;
        bool is_client_waiting_for_ack( const sim::WorldRuntime &rt ) const override;
        bool should_advance_calendar( const sim::WorldRuntime &rt ) const override;
        void wait_for_client_action( sim::WorldRuntime &rt ) const override;
        void notify_client_host_died( sim::WorldRuntime &rt ) const override;
        std::string client_exit_reason( const sim::WorldRuntime &rt ) const override;
        std::optional<std::string> client_item_use_progress(
            const sim::WorldRuntime &rt ) const override;
        bool prepare_remote_character_turn( npc &actor ) const override;
        void mp_tick_proxy_activity( npc &guy ) const override;
        void finish_remote_character_turn( npc &actor ) const override;
        bool is_player_proxy( const npc &actor ) const override;
        void mp_cleanup_stale_npcs_after_load( sim::WorldRuntime &rt ) const override;
        bool mp_save_remote_player( sim::WorldRuntime &rt ) const override;
        std::string mp_game_report_section( const sim::WorldRuntime &rt ) const override;
        std::string partner_identity_str(
            const sim::WorldRuntime &rt, int actor_id ) const override;
        std::vector<sim::session::PlayerLight> player_lights(
            const sim::WorldRuntime &rt ) const override;
        std::vector<std::reference_wrapper<map>> active_maps(
                const sim::WorldRuntime &rt, map &primary ) const override;
        void with_simulation_regions(
            const sim::WorldRuntime &rt, map &primary,
            const std::function<void( const map_simulation_regions * )> &visitor ) const override;
        void for_each_active_region(
            const sim::WorldRuntime &rt,
            const std::function<void( const sim::session::ResidentRegionView & )> &visitor )
        const override;

        bool client_creature_throw( sim::WorldRuntime &rt,
                                    const grab_selection &choice ) const override;
        // IMpDomainActionHooks overrides (mp_session_hooks_impl_actions.cpp)
        bool can_prepare_throw(
            Character &who, const item_location &source ) const override;
        bool throw_keeps_wielded(
            Character &who, const item_location &source ) const override;
        protocol::ThrowCmd make_throw_cmd(
            const Character &who, const item_location &source ) const override;
        std::optional<sim::session::PeekAuthorizationView> client_peek_authorization(
            const sim::WorldRuntime &rt ) const override;
        void client_request_throw(
            sim::WorldRuntime &rt, const protocol::ThrowCmd &cmd ) const override;
        bool owns_inventory_activity( const Character &who ) const override;
        bool inventory_activity_view( const player_activity &activity ) const override;
        void client_request_pickup(
            sim::WorldRuntime &rt, const Pickup::selection &selection ) const override;
        bool client_appliance_conversion(
            sim::WorldRuntime &rt,
            const appliance_conversion_selection &choice ) const override;
        bool client_select_martial_style(
            sim::WorldRuntime &rt, const martial_style_choice &choice ) const override;
        void client_start_consume(
            sim::WorldRuntime &rt, const item_location &source,
            bool allow_consequences, bool allow_theft, bool reprompt ) const override;
        void client_start_consume_ground(
            sim::WorldRuntime &rt, const ground_food_target &target,
            bool allow_consequences ) const override;
        void client_start_craft(
            sim::WorldRuntime &rt, const craft_command &command ) const override;
        void client_start_firstaid(
            sim::WorldRuntime &rt, const item_location &source, Character &patient,
            const std::string &bodypart_id_str, bool allow_theft,
            bool reprompt ) const override;
        void client_start_insert(
            sim::WorldRuntime &rt, const insert_selection &selection ) const override;
        void client_start_item_move(
            sim::WorldRuntime &rt, const item_move_selection &selection ) const override;
        void client_start_mending(
            sim::WorldRuntime &rt, const item_location &target,
            const item_repair::mending_selection &selection ) const override;
        bool client_start_selected_repair(
            sim::WorldRuntime &rt, const item_location &tool, const std::string &method,
            const item_repair::repair_target &target ) const override;
        bool client_vehicle_control(
            sim::WorldRuntime &rt, const vehicle_control_selection &choice ) const override;
        bool client_manage_vehicle(
            Character &who, map &here, vehicle &target,
            const vehicle_management_selection &choice,
            const vehicle_part *part ) const override;
};

std::unique_ptr<ccb::sim::session::IMpSessionHooks> create_mp_session_hooks();

} // namespace ccb::session::mp

#endif // CATA_SRC_SESSION_MULTIPLAYER_MP_SESSION_HOOKS_IMPL_H
