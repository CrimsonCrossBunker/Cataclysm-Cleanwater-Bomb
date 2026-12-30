#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_SIM_OPS_H
#define CATA_SRC_SIM_WORLD_WORLD_SIM_OPS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/map_fwd.h"
#include "core/monster_fwd.h"
#include "core/npc_fwd.h"
#include "core/vehicle_fwd.h"
#include "protocol/world_view.h"

class item_location;
class Character;
struct lua_turn_task;

namespace cata_mp
{
struct world_session;
} // namespace cata_mp

namespace ccb::sim
{

class WorldRuntime;

struct MonsterVisibleDirectionSummary {
    std::size_t monster_groups = 0;
    std::int64_t monsters = 0;
    std::size_t npcs = 0;
    bool dangerous = false;
};

struct MonsterVisibleSummary {
    std::array<MonsterVisibleDirectionSummary, 9> directions;
    bool dangerous_in_proximity = false;
    std::size_t newly_seen = 0;
};

/**
 * Pure L1 domain operations bridge implemented by the simulation host layer
 * (src/domains/game/) and attached to each WorldRuntime instance. Keeps
 * rank-3 scripting/session callers decoupled from game.h and domains/.
 */
class IWorldSimOps
{
    public:
        virtual ~IWorldSimOps() = default;

        virtual unsigned int seed() const = 0;
        virtual void set_seed( unsigned int s ) = 0;
        virtual std::string dimension_prefix_str() const = 0;
        virtual void set_npcs_dirty() = 0;
        virtual void set_critter_died() = 0;
        virtual int assign_mission_id() = 0;
        virtual int assign_npc_id_raw() = 0;
        virtual void observe_npc_id_raw( int id ) = 0;
        virtual std::int64_t assign_item_uid() = 0;
        virtual std::int64_t assign_monster_uid() = 0;
        virtual void observe_monster_uid( std::int64_t uid ) = 0;
        virtual std::int64_t assign_vehicle_uid() = 0;
        virtual void observe_vehicle_uid( std::int64_t uid ) = 0;
        virtual std::int64_t assign_construction_uid() = 0;
        virtual void observe_construction_uid( std::int64_t uid ) = 0;

        virtual bool is_empty_bub( const protocol::world_coord &p ) = 0;
        virtual bool is_empty_abs( map *here, const protocol::world_coord &p ) = 0;
        virtual bool is_sheltered_bub( const protocol::world_coord &p ) = 0;
        virtual bool is_sheltered_map( map *here, const protocol::world_coord &p ) = 0;
        virtual bool is_in_sunlight_bub( const protocol::world_coord &p ) = 0;
        virtual bool is_in_sunlight_map( map *here, const protocol::world_coord &p ) = 0;
        virtual float natural_light_level( int zlev ) const = 0;
        virtual unsigned char light_level( int zlev ) const = 0;
        virtual bool check_zone_bub( std::string_view zone_type_id,
                                     const protocol::world_coord &where ) const = 0;
        virtual bool is_dangerous_tile( const protocol::world_coord &dest ) const = 0;

        virtual monster *place_critter_at( std::string_view mtype_id_str,
                                           const protocol::world_coord &p ) = 0;
        virtual monster *place_critter_around( std::string_view mtype_id_str,
                                               const protocol::world_coord &center,
                                               int radius ) = 0;
        virtual bool find_nearby_spawn_point(
            const protocol::world_coord &target, std::string_view mtype_id_str,
            int min_radius, int max_radius, protocol::world_coord &out_point,
            bool outdoor_only, bool indoor_only, bool open_air_allowed ) = 0;
        virtual bool spawn_hallucination(
            const protocol::world_coord &p, std::string_view mtype_id_str,
            std::optional<std::int64_t> lifespan_turns ) = 0;
        virtual bool spawn_npc(
            const protocol::world_coord &p, std::string_view npc_class_str,
            std::string &unique_id, const std::vector<std::string> &trait_ids,
            std::optional<std::int64_t> lifespan_turns ) = 0;
        virtual void remove_npc( int char_id ) = 0;
        virtual void despawn_nonlocal_monsters() = 0;
        virtual std::vector<int> follower_ids() const = 0;
        virtual void add_npc_follower( int char_id ) = 0;
        virtual void remove_npc_follower( int char_id ) = 0;
        virtual std::vector<npc *> allies() = 0;
        virtual bool unique_npc_exists( std::string_view uid ) = 0;
        virtual npc *find_npc_by_unique_id( std::string_view uid ) = 0;
        virtual void place_player( const protocol::world_coord &dest, bool quick ) = 0;
        virtual void place_player_overmap( const protocol::world_coord &om_dest,
                                           bool move_player ) = 0;
        virtual bool travel_to_dimension(
            std::string_view destination, const std::vector<npc *> &npc_travellers,
            const item_location *items, std::size_t item_count,
            const std::optional<protocol::world_coord> &item_travellers_location,
            vehicle *veh ) = 0;
        virtual void ensure_dimension_rollback_snapshot() = 0;
        virtual void knockback( const protocol::world_coord &src,
                                const protocol::world_coord &dst,
                                int force, int stun, int dam_mult ) = 0;
        virtual bool cancel_activity_or_ignore_query(
            int distraction_type_val, const std::string &text ) = 0;
        virtual bool portal_storm_query(
            int distraction_type_val, const std::string &text ) = 0;
        virtual vehicle *remoteveh() = 0;
        virtual void setremoteveh( vehicle *veh ) = 0;
        virtual bool step_headless_turn( bool process_activities ) = 0;

        virtual int safe_mode_value() const = 0;
        virtual bool phasing_move_enchant(
            Character &who, const protocol::world_coord &dest_loc, int phase_distance ) = 0;
        virtual std::vector<lua_turn_task> *avatar_turn_tasks() = 0;

        virtual MonsterVisibleSummary monster_visible_summary() const = 0;
        virtual bool monster_visible_dangerous( int dir ) const = 0;
        virtual bool has_seen_snippet( std::string_view id ) const = 0;
        virtual void add_snippet( std::string_view id ) = 0;
        virtual std::vector<std::string> known_snippets() const = 0;
        virtual int talk_to_npc( Character &who, npc &target, const std::string &topic ) = 0;
        virtual void talk_to_topics( Character &who, const std::vector<std::string> &topics ) = 0;
        virtual void control_npc_menu( Character &who ) = 0;
        virtual void control_npc( Character &who, npc &target ) = 0;
        virtual void insert_follower_id( Character &owner, int follower_id ) = 0;
        virtual void erase_follower_id( Character &owner, int follower_id ) = 0;
        virtual bool has_player_session( const Character &who ) const = 0;
        virtual void copy_translocator( const protocol::world_coord &src,
                                        const protocol::world_coord &dst ) = 0;
};

struct HeadlessRunOptions {
    std::uint64_t seed = 424242;
    int turns = 20;
    std::string datadir;
    std::string user_dir;
    bool verify_only = false;
    std::shared_ptr<cata_mp::world_session> multiplayer_session;
};

struct HeadlessRunResult {
    int exit_code = 0;
    int turns_executed = 0;
    int calendar_turn = 0;
    int avatar_x = 0;
    int avatar_y = 0;
    int avatar_z = 0;
    std::string world_name;
    std::string error;
};

HeadlessRunResult execute_headless_simulation(
    const HeadlessRunOptions &opts,
    const std::function<void( WorldRuntime & )> &on_runtime_ready = {},
    const std::function<void( WorldRuntime & )> &on_runtime_shutdown = {} );

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_SIM_OPS_H
