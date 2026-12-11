#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_SESSION_HOOKS_H
#define CATA_SRC_SIM_WORLD_WORLD_SESSION_HOOKS_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/vehicle_fwd.h"
#include "protocol/command.h"
#include "protocol/world_view.h"
#include "sim/world/world_session_hooks_domains.h"

class Character;
class JsonObject;
class aim_activity_actor;
struct bionic;
class item;
class item_location;
class map;
class monster;
class npc;
class player_activity;
class scent_map;
class talker;
struct vehicle_part;

struct arc_furnace_dummy;
struct bionic_activation_choices;
struct butchery_selection;
struct construction_selection;
struct deployed_furniture_selection;
struct disassembly_selection;
struct farming_command;
struct fireplace_selection;
struct item_activation_choices;
struct map_viewpoint;
struct safe_interaction;
struct terrain_examine_selection;

namespace arc_furnace
{
struct completion;
} // namespace arc_furnace
namespace autoclave
{
struct command;
} // namespace autoclave
namespace charcoal_kiln
{
struct command;
} // namespace charcoal_kiln
namespace fermentation_vessel
{
struct command;
} // namespace fermentation_vessel
namespace furniture_reload
{
struct command;
} // namespace furniture_reload
namespace keg
{
struct command;
} // namespace keg
namespace mill
{
struct command;
} // namespace mill
namespace smoking_rack
{
struct command;
} // namespace smoking_rack
namespace stook
{
struct command;
} // namespace stook

namespace cata_mp
{
enum class firearm_outcome : int;
struct firearm_state;
struct inventory_activity_host_state;
struct peek_authorization;
struct pickup_host_state;
} // namespace cata_mp

namespace ccb::sim
{
struct MessageSpec;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::session
{

enum class FirearmViewPhase : std::uint8_t {
    inactive = 0,
    preparing,
    pending,
    aiming,
    finished,
    rejected
};

/**
 * Pure L1 port for rank-4 domain/activity code notifying or querying the rank-3
 * multiplayer session layer. Implemented in src/session/multiplayer/ and bound
 * to each WorldRuntime instance via WorldRuntimeServices::mp_hooks.
 */
class IMpSessionHooks : public IMpDomainActionHooks
{
    public:
        ~IMpSessionHooks() override = default;

        // Session mode & spatial/lifecycle hooks
        virtual scent_map *scent_for_active_map( const WorldRuntime &rt ) const = 0;
        virtual void bind_world_session( WorldRuntime &rt ) const = 0;
        virtual bool is_client_mode( const WorldRuntime &rt ) const = 0;
        virtual bool is_hosting( const WorldRuntime &rt ) const = 0;
        virtual bool client_suppress_self_gravity( const Character &who ) const = 0;
        virtual bool client_ctrl_veh( const WorldRuntime &rt ) const = 0;
        virtual protocol::world_coord client_ctrl_veh_abs(
            const WorldRuntime &rt ) const = 0;
        virtual protocol::world_coord mp_client_spawn_omt(
            const WorldRuntime &rt ) const = 0;
        virtual void mp_client_prepare_spawn( WorldRuntime &rt ) const = 0;
        virtual void mp_on_world_exit( WorldRuntime &rt ) const = 0;
        virtual void prepare_for_world_load( WorldRuntime &rt ) const = 0;
        virtual void refresh_resident_regions(
            WorldRuntime &rt, bool before_primary_relocation ) const = 0;
        virtual void host_broadcast_vehicle_step( WorldRuntime &rt ) const = 0;
        virtual void mp_log( const std::string &msg ) const = 0;
        virtual void mp_log_safemode_check(
            const WorldRuntime &rt, int newseen, int mostseen, int safe_mode ) const = 0;

        // Resident-region & falling-support session queries
        virtual bool has_regions( const WorldRuntime &rt ) const = 0;
        virtual bool has_remote_players( const WorldRuntime &rt ) const = 0;
        virtual map *loaded_map_at_sm(
            const WorldRuntime &rt, map &primary,
            const protocol::world_coord &sm_abs ) const = 0;
        virtual map &map_for_sm(
            const WorldRuntime &rt, map &primary,
            const protocol::world_coord &sm_abs ) const = 0;
        virtual void visit_resident_maps(
            const WorldRuntime &rt, map &primary,
            const std::function<void( map & )> &visitor ) const = 0;
        virtual void for_each_active_map(
            const WorldRuntime &rt, map &primary,
            const std::function<void( map & )> &visitor ) const = 0;
        virtual void insert_pending_support(
            WorldRuntime &rt, const protocol::world_coord &abs_ms ) const = 0;
        virtual std::vector<protocol::world_coord> take_pending_support(
            WorldRuntime &rt ) const = 0;
        virtual void shift_map_with_regions(
            const WorldRuntime &rt, map &here, int dx, int dy ) const = 0;
        virtual void spawn_monsters_with_regions(
            const WorldRuntime &rt, map &here ) const = 0;

        // Messaging, dialogue & partner hooks
        virtual void mp_relay_shout(
            WorldRuntime &rt, int volume, bool is_order ) const = 0;
        virtual std::optional<std::string> queue_player_feedback_msg(
            const npc &actor, int msg_type, const std::string &text ) const = 0;
        virtual void broadcast_observer_message_excl(
            WorldRuntime &rt, const MessageSpec &spec,
            const std::string &subject_name, const std::string &target_name,
            const std::optional<std::string> &exclude_player_id ) const = 0;
        virtual void notify_craft_owner(
            WorldRuntime &rt, int owner_id, const std::string &message,
            bool alarm ) const = 0;
        virtual bool is_partner_npc(
            const WorldRuntime &rt, int char_id ) const = 0;
        virtual bool is_partner_helping(
            const WorldRuntime &rt, int helper_id, int worker_id ) const = 0;
        virtual bool is_partner_in_wait_activity(
            const WorldRuntime &rt, int target_id ) const = 0;
        virtual bool partner_activity_accepts_help(
            const WorldRuntime &rt, int target_id ) const = 0;
        virtual bool tap_waiting_partner(
            const Character &who, Character &target ) const = 0;
        virtual bool start_helping_partner(
            WorldRuntime &rt, int target_id ) const = 0;
        virtual void mark_partner_swap_pending(
            WorldRuntime &rt, int target_id ) const = 0;
        virtual void mark_partner_push_pending(
            WorldRuntime &rt, int target_id ) const = 0;
        virtual void client_send_partner_action(
            WorldRuntime &rt, const std::string &action, int target_id ) const = 0;
        virtual void mp_handle_pass_item(
            WorldRuntime &rt, int target_id ) const = 0;
        virtual void mp_high_five(
            WorldRuntime &rt, int target_id ) const = 0;
        virtual std::optional<bool> client_start_dialogue(
            WorldRuntime &rt, const talker &target, bool radio_contact,
            bool is_computer, bool is_not_conversation,
            const std::string &remote_name ) const = 0;

        // Host execution bridges (for CombatSystem, WorldCommandHandlers, wear_activity_actor)
        virtual bool execute_throw_cmd(
            Character &actor, map &here, const protocol::ThrowCmd &cmd,
            const cata_mp::peek_authorization *peek ) const = 0;
        virtual cata_mp::firearm_outcome execute_firearm_cmd(
            Character &actor, map &here, cata_mp::firearm_state &state,
            const protocol::FirearmActionCmd &cmd ) const = 0;
        virtual cata_mp::firearm_outcome execute_firearm_cmd_stateless(
            Character &actor, map &here,
            const protocol::FirearmActionCmd &cmd ) const = 0;
        virtual void finish_firearm_activity(
            Character &who, cata_mp::firearm_state &state,
            bool canceled, bool unload_ras ) const = 0;
        virtual std::string execute_pickup_request(
            Character &who, map &here, const JsonObject &request,
            cata_mp::pickup_host_state &state ) const = 0;
        virtual bool execute_equipment_intent_json(
            Character &who, map &here, const std::string &raw_intent_json,
            std::string &out_operation ) const = 0;
        virtual std::string execute_give_request(
            Character &giver, Character *receiver, const JsonObject &request,
            cata_mp::pickup_host_state &state, bool &out_transferred ) const = 0;
        virtual std::string execute_inventory_activity_request(
            Character &who, map &here, const JsonObject &request,
            cata_mp::inventory_activity_host_state &state,
            cata_mp::pickup_host_state &inventory, bool authorized ) const = 0;
        virtual void do_owned_wear_json(
            player_activity &activity, Character &who,
            std::string &selection_json ) const = 0;

        // Client inventory/ranged/world activity hooks
        virtual FirearmViewPhase client_firearm_phase(
            const WorldRuntime &rt ) const = 0;
        virtual bool client_uses_firearm_intents(
            const WorldRuntime &rt, const item &weapon ) const = 0;
        virtual void client_start_firearm_activity(
            WorldRuntime &rt, unsigned int bionic_uid ) const = 0;
        virtual void client_request_firearm(
            WorldRuntime &rt, const protocol::world_coord &target_bub,
            const std::string &action ) const = 0;
        virtual void client_apply_firearm_preview(
            WorldRuntime &rt, aim_activity_actor &aim ) const = 0;
        virtual void client_cancel_firearm_activity(
            WorldRuntime &rt, bool unload_ras ) const = 0;
        virtual void client_finish_firearm_activity(
            WorldRuntime &rt ) const = 0;
        virtual const item *bionic_firearm_source(
            const Character &who, unsigned int uid ) const = 0;
        virtual void client_step_inventory_activity(
            WorldRuntime &rt ) const = 0;
        virtual void client_cancel_inventory_activity(
            WorldRuntime &rt ) const = 0;
        virtual void set_client_turn_activity(
            WorldRuntime &rt, const std::string &activity_id_str ) const = 0;
        virtual void client_send_activity_start(
            WorldRuntime &rt, const std::string &activity_id_str ) const = 0;

        // Client action forwarding hooks
        virtual bool client_name_monster(
            WorldRuntime &rt, const monster &subject,
            const protocol::world_coord &origin_abs, const std::string &name,
            const map_viewpoint *observation ) const = 0;
        virtual void client_request_melee(
            WorldRuntime &rt, const protocol::world_coord &target_bub,
            protocol::MeleeActionKind action ) const = 0;
        virtual bool client_auto_mine(
            WorldRuntime &rt, const protocol::world_coord &target_abs ) const = 0;
        virtual bool client_query_ledge_move(
            WorldRuntime &rt, const protocol::world_coord &ledge_abs ) const = 0;
        virtual bool client_query_vertical_move(
            WorldRuntime &rt, int direction,
            const std::optional<protocol::world_coord> &ledge_abs ) const = 0;
        virtual bool client_query_peek(
            WorldRuntime &rt, int direction ) const = 0;
        virtual bool client_peek(
            WorldRuntime &rt, const protocol::world_coord &origin_abs,
            const protocol::world_coord &target_abs ) const = 0;
        virtual std::optional<bool> client_activate_bionic(
            WorldRuntime &rt, const bionic &bio,
            const bionic_activation_choices *choices ) const = 0;
        virtual std::optional<bool> client_deactivate_bionic(
            WorldRuntime &rt, const bionic &bio ) const = 0;
        virtual std::optional<bool> client_cast_spell(
            WorldRuntime &rt, const std::string &spell_id_str,
            const std::optional<protocol::world_coord> &target_abs ) const = 0;
        virtual bool client_start_read(
            WorldRuntime &rt, const item_location &book,
            const item_location &ereader, bool continuous,
            int learner_id ) const = 0;
        virtual void client_start_reload(
            WorldRuntime &rt, const item_location &selected,
            const item_location &target, const item_location &ammo,
            int quantity, int pocket, bool allow_theft,
            bool allow_hammer ) const = 0;
        virtual bool client_activate_item(
            WorldRuntime &rt, const item_location &source, std::string &method,
            const std::optional<protocol::world_coord> &target_abs,
            const item_activation_choices *choices ) const = 0;
        virtual void client_resume_craft(
            WorldRuntime &rt, const item_location &source ) const = 0;
        virtual bool client_start_butchery(
            WorldRuntime &rt,
            const std::vector<butchery_selection> &selected ) const = 0;
        virtual bool client_start_disassembly(
            WorldRuntime &rt,
            const std::vector<disassembly_selection> &selected,
            bool recursive ) const = 0;
        virtual void client_start_construction(
            WorldRuntime &rt, const construction_selection &selected ) const = 0;
        virtual bool client_start_blueprint_construction(
            WorldRuntime &rt, const std::string &construction_id_str,
            const protocol::world_coord &position_abs ) const = 0;
        virtual bool client_change_construction(
            WorldRuntime &rt, const protocol::world_coord &position_abs,
            std::int64_t uid, bool remove ) const = 0;
        virtual bool client_examine_pry(
            WorldRuntime &rt, const item_location &tool,
            const protocol::world_coord &target_abs ) const = 0;
        virtual bool client_take_down_furniture(
            WorldRuntime &rt,
            const deployed_furniture_selection &choice ) const = 0;
        virtual bool client_terrain_examine(
            WorldRuntime &rt, const terrain_examine_selection &choice ) const = 0;
        virtual bool client_safe_interaction(
            WorldRuntime &rt, const safe_interaction &choice ) const = 0;
        virtual bool client_fireplace_selection(
            WorldRuntime &rt, const fireplace_selection &choice ) const = 0;
        virtual bool client_finish_arc_furnace(
            WorldRuntime &rt, const arc_furnace::completion &choice ) const = 0;
        virtual bool client_stook_command(
            WorldRuntime &rt, const stook::command &choice ) const = 0;
        virtual bool client_autoclave_command(
            WorldRuntime &rt, const autoclave::command &choice ) const = 0;
        virtual bool client_mill_command(
            WorldRuntime &rt, const mill::command &choice ) const = 0;
        virtual bool client_farming_command(
            WorldRuntime &rt, const farming_command &command ) const = 0;
        virtual bool client_kiln_command(
            WorldRuntime &rt, const charcoal_kiln::command &command ) const = 0;
        virtual bool client_smoking_rack_command(
            WorldRuntime &rt, const smoking_rack::command &command ) const = 0;
        virtual bool client_fermentation_command(
            WorldRuntime &rt,
            const fermentation_vessel::command &command ) const = 0;
        virtual bool client_keg_command(
            WorldRuntime &rt, const keg::command &command ) const = 0;
        virtual bool client_furniture_reload(
            WorldRuntime &rt, const furniture_reload::command &command ) const = 0;
        virtual bool client_siphon_vehicle(
            Character &who, map &here, vehicle &target,
            const vehicle_part &part ) const = 0;
};

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_WORLD_WORLD_SESSION_HOOKS_H
