#pragma once
#ifndef CATA_SRC_SIM_SESSION_SESSION_DOMAIN_OPS_H
#define CATA_SRC_SIM_SESSION_SESSION_DOMAIN_OPS_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/map_fwd.h"
#include "core/vehicle_fwd.h"
#include "protocol/world_view.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;
class cata_path;
class item;
class item_location;
class kill_statistics;
class npc;
class player_activity;
class vehicle;
class vpart_reference;
struct walk_move_choices;

namespace ccb::sim
{
class WorldMutationLog;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::session
{

struct SmashSummary {
    bool did_smash = false;
    bool can_smash = false;
    bool success = false;
};

/**
 * L1 boundary for rank-3 session code calling into rank-4 domain/activity logic.
 * Implemented by src/domains/game/session_domain_ops_impl.cpp and bound to each
 * WorldRuntime instance via WorldRuntimeServices::session_domain_ops.
 */
class ISessionDomainOps
{
    public:
        virtual ~ISessionDomainOps() = default;

        // World / SimWorld state & NPC lifecycle
        virtual bool is_quitting( const WorldRuntime &rt ) const = 0;
        virtual void set_quit_nosaved( WorldRuntime &rt ) const = 0;
        virtual bool north_america_world( const WorldRuntime &rt ) const = 0;
        virtual void set_north_america_world( WorldRuntime &rt, bool val ) const = 0;
        virtual int mostseen( const WorldRuntime &rt ) const = 0;
        virtual bool save_world( WorldRuntime &rt ) const = 0;
        virtual void cleanup_dead( WorldRuntime &rt ) const = 0;
        virtual void load_npcs( WorldRuntime &rt, map *terrain = nullptr ) const = 0;
        virtual void unload_creatures_outside_resident_maps( WorldRuntime &rt ) const = 0;
        virtual bool swap_critters( WorldRuntime &rt, Character &a, Character &b ) const = 0;
        virtual bool check_safe_mode_allowed( WorldRuntime &rt ) const = 0;
        virtual std::string local_faction_action_warning(
            const WorldRuntime &rt, Character &who ) const = 0;
        virtual bool warn_character_maybe_anger_local_faction(
            const WorldRuntime &rt, Character &who, bool really_bad_offense,
            bool public_goods, std::optional<bool> consent ) const = 0;
        virtual void look_from_and_apply_peek(
            WorldRuntime &rt, const protocol::world_coord &viewpoint_bub,
            bool standing, int z_range,
            const std::function<bool()> &is_still_active,
            int &out_peek_action ) const = 0;

        // Character / NPC state & reading / crafting checks
        virtual void store_player_state( const Character &who, JsonOut &out ) const = 0;
        virtual void store_needs_state( const Character &who, JsonOut &out ) const = 0;
        virtual void store_practice_state(
            const Character &who, JsonOut &out, bool include_recipes ) const = 0;
        virtual void load_needs_state( Character &who, const JsonObject &obj ) const = 0;
        virtual void load_practice_state( Character &who, const JsonObject &obj ) const = 0;
        virtual kill_statistics &get_kill_statistics( Character &who ) const = 0;
        virtual const kill_statistics &get_kill_statistics( const Character &who ) const = 0;
        virtual void set_npc_id( npc &who, int id ) const = 0;
        virtual void clear_worn( Character &who ) const = 0;
        virtual void search_surroundings( Character &who ) const = 0;
        virtual void abort_automove( Character &who ) const = 0;
        virtual bool cant_do_mounted( const Character &who ) const = 0;
        virtual bool will_eat_succeeds(
            Character &who, const item &it, bool interactive ) const = 0;
        virtual bool making_would_work(
            Character &who, std::string_view recipe_id_str, int batch ) const = 0;
        virtual float active_light( const Character &who ) const = 0;
        virtual SmashSummary smash_tile(
            Character &who, map &here, const protocol::world_coord &bub,
            std::optional<bool> theft ) const = 0;
        virtual std::vector<item_location> top_items_loc( Character &who ) const = 0;
        virtual bool activity_item_reserved_for_other(
            const item &it, const Character &who ) const = 0;
        virtual bool ammo_sufficient( const item &it, const Character *who ) const = 0;
        virtual const Character *get_book_reader(
            const Character &who, const item &book,
            std::vector<std::string> &reasons ) const = 0;
        virtual std::vector<Character *> get_crafting_helpers(
            const Character &who ) const = 0;
        virtual bool can_helper_learn_book(
            const Character &learner, const item &book ) const = 0;

        // Item & craft state
        virtual std::string gun_get_mode_id_str( const item &it ) const = 0;
        virtual void set_itype_variant(
            item &it, const std::string &var, const WorldRuntime *rt ) const = 0;
        virtual std::string get_itype_variant_id( const item &it ) const = 0;
        virtual item &legacy_front( item &it ) const = 0;
        virtual const item &legacy_front( const item &it ) const = 0;
        virtual int item_armor_side_int( const item &it ) const = 0;
        virtual bool is_frozen_liquid( const item &it ) const = 0;
        virtual int num_item_stacks( const item &it ) const = 0;
        virtual bool has_relic_activation( const item &it ) const = 0;
        virtual const item *get_usable_item(
            const item &it, const std::string &method ) const = 0;
        virtual bool has_power_for_bionic_gun(
            const Character &who, const item &gun ) const = 0;
        virtual void setup_resumed_craft_item(
            item &workpiece, int crafter_id ) const = 0;
        virtual bool craft_has_remaining_attention_steps(
            const item &craft ) const = 0;
        virtual bool prompt_and_serialize_craft_plans(
            Character &who, const item &craft, JsonOut &out ) const = 0;
        virtual const std::vector<item> &craft_pending_results(
            const item &craft ) const = 0;

        // Map, vehicle & activity helpers
        virtual void map_vertical_shift( map &m, int newz ) const = 0;
        virtual void board_vehicle(
            map &m, const protocol::world_coord &bub, Character *driver ) const = 0;
        virtual void unboard_vehicle(
            map &m, const protocol::world_coord &bub ) const = 0;
        virtual void unboard_vehicle_seat(
            map &m, const vpart_reference &seat, Character *passenger ) const = 0;
        virtual bool map_has_floor_or_water(
            const map &m, const protocol::world_coord &bub ) const = 0;
        virtual std::string map_graffiti_at(
            const map &m, const protocol::world_coord &bub ) const = 0;
        virtual bool has_partial_con(
            const map &m, const protocol::world_coord &bub ) const = 0;
        virtual std::string partial_con_sig(
            const map &m, const protocol::world_coord &bub ) const = 0;
        virtual std::string partial_con_json(
            const map &m, const protocol::world_coord &bub ) const = 0;
        virtual void apply_partial_con_sync(
            map &m, const protocol::world_coord &bub,
            const std::string &con_id, std::int64_t uid, int counter,
            std::vector<item> &&components ) const = 0;
        virtual void remove_partial_con(
            map &m, const protocol::world_coord &bub ) const = 0;
        virtual bool handle_host_partial_con_action(
            Character &who, map &here, const protocol::world_coord &pos_abs,
            std::int64_t expected_site_uid, bool cancel ) const = 0;
        virtual void add_item_unprocessed(
            map &m, const protocol::world_coord &bub,
            item &&it, bool retain_liquid ) const = 0;
        virtual void clear_vehicle_point_from_cache(
            map &m, vehicle *veh, const protocol::world_coord &bub ) const = 0;
        virtual void add_vehicle_to_cache( map &m, vehicle *veh ) const = 0;
        virtual void displace_vehicle(
            map &m, vehicle &veh, const protocol::world_coord &dp ) const = 0;
        virtual void precalc_mounts(
            vehicle &veh, int idx, int angle_deg,
            map *pivot_from_map ) const = 0;
        virtual void invalidate_vehicle_mass( vehicle &veh ) const = 0;
        virtual vehicle *restore_vehicle_snapshot(
            map &m, std::unique_ptr<vehicle> replica,
            const protocol::world_coord &new_abs, vehicle *previous ) const = 0;
        virtual protocol::world_coord mount_to_abs(
            const vehicle &veh, const protocol::world_coord &mount ) const = 0;
        virtual player_activity make_fill_liquid_activity() const = 0;
        virtual bool execute_walk_move_action(
            WorldRuntime &rt, Character &who, map &here,
            const walk_move_choices &choices, int dx, int dy, int dz,
            WorldMutationLog *out_log ) const = 0;

        // Player session identity, dialogue radio state & guest map memory
        virtual std::string get_player_id_str( const Character &who ) const = 0;
        virtual bool &dialogue_by_radio( Character &who ) const = 0;
        virtual std::string &dialogue_remote_name( Character &who ) const = 0;
        virtual void use_guest_map_memory(
            Character &who, const cata_path &directory ) const = 0;
        virtual bool has_guest_map_memory( const Character &who ) const = 0;
        virtual bool save_map_memory( Character &who ) const = 0;
        virtual void use_local_map_memory( Character &who ) const = 0;
        virtual void request_client_consume_menu_reprompt( const WorldRuntime &rt ) const = 0;
};

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_SESSION_DOMAIN_OPS_H
