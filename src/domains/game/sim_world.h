#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_SIM_WORLD_H
#define CATA_SRC_DOMAINS_GAME_SIM_WORLD_H

#include <array>
#include <chrono>
#include <climits>
#include <cstdint>
#include <ctime>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/character/character_types.h"
#include "domains/game/game_types.h"
#include "domains/systems/global_vars.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"

class Character;
class Creature;
class achievements_tracker;
class creature_tracker;
class current_map;
class event_bus;
class faction_manager;
class item_wakeup_manager;
class kill_tracker;
class map;
class mapbuffer;
class memorial_logger;
class mission_store;
class npc;
class npc_lifetime_registry;
class options_manager;
class overmapbuffer;
class player_control;
class player_control_registry;
class power_network_manager;
class scenario;
class scent_map;
class spell_events;
class stats_tracker;
class timed_event_manager;
class worldfactory;
class zone_manager;
enum action_id : int;
struct special_game;

namespace cata_mp
{
struct world_session;
} // namespace cata_mp

namespace ccb::sim
{

class IWorldSimOps;
class SimulationRegion;
class WorldRuntime;
struct ContentDatabase;
struct SimConfig;
namespace session
{
class IMpSessionHooks;
class ISessionDomainOps;
} // namespace session

struct SimOvermapNavState {
    bool overmap_only_auto_travel = false;
    int distance = INT_MAX;
    tripoint_abs_omt origin_pos = tripoint_abs_omt( -1, -1, -1 );
};

/**
 * Simulation-owned world state container held by WorldRuntime.
 * Keeps all authoritative world, entity, tracker, weather, faction, ID-allocator,
 * and session simulation state separated from the legacy game/viewport shell.
 */
struct SimWorld {
    SimWorld();
    ~SimWorld();
    SimWorld( const SimWorld & ) = delete;
    SimWorld &operator=( const SimWorld & ) = delete;

    WorldRuntime *owner_runtime = nullptr; // NOLINT(cata-serialize)

    pimpl<map> map_ptr; // NOLINT(cata-serialize)
    pimpl<::current_map> current_map_ptr; // NOLINT(cata-serialize)
    pimpl<Character> u_ptr; // NOLINT(cata-serialize)
    pimpl<scent_map> scent_ptr; // NOLINT(cata-serialize)
    pimpl<timed_event_manager> timed_event_manager_ptr; // NOLINT(cata-serialize)
    pimpl<item_wakeup_manager> item_wakeup_manager_ptr;
    pimpl<event_bus> event_bus_ptr; // NOLINT(cata-serialize)
    pimpl<stats_tracker> stats_tracker_ptr;
    pimpl<achievements_tracker> achievements_tracker_ptr;
    pimpl<kill_tracker> kill_tracker_ptr;
    pimpl<memorial_logger> memorial_logger_ptr; // NOLINT(cata-serialize)
    pimpl<mission_store> missions_ptr; // NOLINT(cata-serialize)
    pimpl<spell_events> spell_events_ptr; // NOLINT(cata-serialize)
    pimpl<power_network_manager> power_networks_ptr;
    std::shared_ptr<cata_mp::world_session> multiplayer_session_ptr; // NOLINT(cata-serialize)
    pimpl<npc_lifetime_registry> npc_lifetimes_ptr; // NOLINT(cata-serialize)
    pimpl<player_control_registry> player_controls_ptr; // NOLINT(cata-serialize)
    pimpl<player_control> local_player_control_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<ccb::sim::ContentDatabase> content_db_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<ccb::sim::SimConfig> sim_config_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<ccb::sim::SimulationRegion> primary_region_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<ccb::sim::IWorldSimOps> sim_ops_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<ccb::sim::session::ISessionDomainOps>
    session_domain_ops_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<ccb::sim::session::IMpSessionHooks> mp_hooks_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<mapbuffer> owned_submaps_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<overmapbuffer> owned_overmaps_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<worldfactory> owned_worlds_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<zone_manager> owned_zones_ptr; // NOLINT(cata-serialize)
    std::unique_ptr<options_manager> owned_options_ptr; // NOLINT(cata-serialize)

    map &m; // NOLINT(cata-serialize)
    ::current_map &current_map; // NOLINT(cata-serialize)
    Character &u;
    scent_map &scent;
    const scenario *scen = nullptr; // NOLINT(cata-serialize)
    timed_event_manager &timed_events; // NOLINT(cata-serialize)

    global_variables global_variables_instance;
    std::unordered_map<std::string, point_abs_om> unique_npcs;
    std::vector<lua_turn_task> lua_avatar_turn_tasks;

    pimpl<creature_tracker> critter_tracker;
    pimpl<faction_manager> faction_manager_ptr; // NOLINT(cata-serialize)

    bool north_america_world = false;
    quit_status uquit = QUIT_NO; // NOLINT(cata-serialize)
    bool new_game = false; // NOLINT(cata-serialize)
    bool auto_travel_mode = false;
    safe_mode_type safe_mode = SAFE_MODE_ON;
    time_duration turnssincelastmon = 0_turns;
    weather_manager weather; // NOLINT(cata-serialize)
    int mostseen = 0;

    shared_ptr_fast<Character> u_shared_ptr; // NOLINT(cata-serialize)

    bool safe_mode_warning_logged = false; // NOLINT(cata-serialize)
    bool suppress_prefix_avatar_activity = false; // NOLINT(cata-serialize)
    float sfx_volume_multiplier = 1.0f; // NOLINT(cata-serialize)
    std::shared_ptr<void> zone_route_cache_ptr; // NOLINT(cata-serialize)
    character_id next_npc_id; // NOLINT(cata-serialize)
    int next_mission_id = 0; // NOLINT(cata-serialize)

    std::chrono::seconds time_played_at_last_load; // NOLINT(cata-serialize)
    std::chrono::time_point<std::chrono::steady_clock> time_of_last_load; // NOLINT(cata-serialize)
    std::chrono::steady_clock::time_point last_wait_overlay_redraw{}; // NOLINT(cata-serialize)
    std::chrono::steady_clock::time_point last_wait_terrain_redraw{}; // NOLINT(cata-serialize)
    std::chrono::steady_clock::time_point last_async_render_pub{}; // NOLINT(cata-serialize)
    std::chrono::steady_clock::time_point last_async_sidebar_pub{}; // NOLINT(cata-serialize)
    std::chrono::steady_clock::time_point last_ff_hud_pub{}; // NOLINT(cata-serialize)
    std::chrono::steady_clock::time_point ff_rate_sample_wall{}; // NOLINT(cata-serialize)
    int ff_rate_sample_turn = 0; // NOLINT(cata-serialize)
    float ff_smoothed_speed_x = 0.0f; // NOLINT(cata-serialize)
    int ff_adaptive_render_interval_ms = 16; // NOLINT(cata-serialize)
    int moves_since_last_save = 0; // NOLINT(cata-serialize)
    std::time_t last_save_timestamp = 0; // NOLINT(cata-serialize)

    mutable std::array<float, OVERMAP_LAYERS> latest_lightlevels; // NOLINT(cata-serialize)
    bool npcs_dirty = false; // NOLINT(cata-serialize)
    bool critter_died = false; // NOLINT(cata-serialize)
    std::unique_ptr<special_game> gamemode; // NOLINT(cata-serialize)
    unsigned int seed = 0; // NOLINT(cata-serialize)

    bool swapping_dimensions = false; // NOLINT(cata-serialize)
    bool dimension_checkpoint_pending = false; // NOLINT(cata-serialize)
    dimension_id dimension_prefix;

    // Shared runtime UI-state mirrors accessed by sim world ops and bound by legacy game shell.
    bool is_looking = false; // NOLINT(cata-serialize)
    std::map<tripoint_bub_ms, std::pair<std::string, nc_color>>
            async_anim_layer_curses; // NOLINT(cata-serialize)
    std::map<tripoint_bub_ms, std::pair<std::string, nc_color>>
            blink_layer_curses; // NOLINT(cata-serialize)
    bool blink_active_phase = true; // NOLINT(cata-serialize)
    bool vehicle_guidance = false; // NOLINT(cata-serialize)
    std::optional<action_id> displaying_overlays; // NOLINT(cata-serialize)
    bool should_draw = true; // NOLINT(cata-serialize)
    tripoint_bub_ms ter_view_p; // NOLINT(cata-serialize)
    SimOvermapNavState overmap_nav; // NOLINT(cata-serialize)
    point_rel_ms driving_view_offset;
    bool debug_pathfinding = false; // NOLINT(cata-serialize)
    npc *follower_path_to_show = nullptr; // NOLINT(cata-serialize)
    Creature *displaying_visibility_creature = nullptr; // NOLINT(cata-serialize)
    int displaying_lighting_condition = 0; // NOLINT(cata-serialize)
    bool show_panel_adm = false; // NOLINT(cata-serialize)
    bool fullscreen = false; // NOLINT(cata-serialize)
    bool was_fullscreen = false; // NOLINT(cata-serialize)
    bool queue_screenshot = false; // NOLINT(cata-serialize)
    game_debug_hour_timer debug_hour_timer; // NOLINT(cata-serialize)
    bool bVMonsterLookFire = false;
    bool first_redraw_since_waiting_started = true; // NOLINT(cata-serialize)
    bool skip_mid_step_render = false; // NOLINT(cata-serialize)
    bool zones_manager_open = false; // NOLINT(cata-serialize)
    std::vector<tripoint_bub_ms> destination_preview; // NOLINT(cata-serialize)
    bool save_in_progress = false; // NOLINT(cata-serialize)
    bool quicksave_in_progress = false; // NOLINT(cata-serialize)
};

} // namespace ccb::sim

#endif // CATA_SRC_DOMAINS_GAME_SIM_WORLD_H
