#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_RUNTIME_SERVICES_H
#define CATA_SRC_SIM_WORLD_WORLD_RUNTIME_SERVICES_H

#include <cstdint>
#include <memory>
#include <random>
#include <string>

#include "core/world_services_fwd.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/turn_scheduler.h"

namespace ccb::sim
{

struct SimWorld;
class WorldRuntime;

namespace session
{
class IMpSessionHooks;
class ISessionDomainOps;
} // namespace session

/** Instance-owned simulation turn clock (decoupled from global calendar::turn). */
class TurnClock
{
    public:
        using read_hook = std::int64_t ( * )( void * );
        using write_hook = void ( * )( void *, std::int64_t );

        explicit TurnClock( std::int64_t initial_turn = 0 ) noexcept;

        void bind_external( read_hook reader, write_hook writer, void *ctx ) noexcept;
        std::int64_t current_turn() const noexcept;
        void set_turn( std::int64_t turn ) noexcept;
        void advance( std::int64_t delta = 1 ) noexcept;

    private:
        std::int64_t turn_ = 0;
        read_hook reader_ = nullptr;
        write_hook writer_ = nullptr;
        void *ctx_ = nullptr;
};

/** Instance-owned deterministic RNG interface for simulation systems. */
class RandomSource
{
    public:
        virtual ~RandomSource() = default;

        virtual std::uint64_t next_u64() = 0;
        virtual int range( int lo, int hi ) = 0;
        virtual bool chance_one_in( int chance ) = 0;
        virtual bool chance_x_in_y( double x, double y ) = 0;
};

class SeededRandomSource final : public RandomSource
{
    public:
        explicit SeededRandomSource( std::uint64_t seed = 1 );

        void reseed( std::uint64_t seed );
        std::uint64_t next_u64() override;
        int range( int lo, int hi ) override;
        bool chance_one_in( int chance ) override;
        bool chance_x_in_y( double x, double y ) override;

    private:
        std::mt19937_64 engine_;
};

/** Per-WorldRuntime calendar and seasonal state previously held in process globals. */
struct CalendarState {
    struct LegacyExternalHooks {
        using turn_read_hook = std::int64_t ( * )( void * );
        using turn_write_hook = void ( * )( void *, std::int64_t );
        using season_read_hook = int ( * )( void * );
        using season_write_hook = void ( * )( void *, int );

        turn_read_hook read_start_of_cataclysm = nullptr;
        turn_write_hook write_start_of_cataclysm = nullptr;
        turn_read_hook read_start_of_game = nullptr;
        turn_write_hook write_start_of_game = nullptr;
        season_read_hook read_initial_season = nullptr;
        season_write_hook write_initial_season = nullptr;
        void *ctx = nullptr;
    };

    std::int64_t start_of_cataclysm_turns = 0;
    std::int64_t start_of_game_turns = 0;
    int initial_season = 0;
    bool eternal_season = false;
    bool eternal_night = false;
    bool eternal_day = false;
    int cur_season_length = 1;
    double location_latitude_deg = 42.36;
    double location_longitude_deg = -71.06;
    mutable std::shared_ptr<void> seasonal_cycle_slot;
    LegacyExternalHooks legacy_hooks;
};

/** Per-WorldRuntime distraction interrupt flags decoupled from global uistate. */
struct DistractionSettings {
    bool distraction_noise = true;
    bool distraction_pain = true;
    bool distraction_attack = true;
    bool distraction_hostile_close = true;
    bool distraction_dangerous_field = true;
    bool distraction_hunger = true;
    bool distraction_thirst = true;
    bool distraction_temperature = true;
    bool distraction_mutation = true;
    bool distraction_weather_change = true;
    bool distraction_hostile_spotted = true;
    bool distraction_conversation = true;
    bool distraction_asthma = true;
    bool distraction_oxygen = true;
    bool distraction_withdrawal = true;
    bool distraction_non_hostile_melee = true;
    bool distraction_craft_step_complete = true;
    bool distraction_toxin_food = true;
};

/** Per-WorldRuntime overmap display toggles decoupled from global uistate. */
struct OvermapUiSettings {
    bool overmap_debug_mongroup = false;
    bool overmap_debug_weather = false;
    bool overmap_show_land_use_codes = false;
    bool overmap_show_map_notes = true;
    bool overmap_show_forest_trails = true;
};

/** Per-WorldRuntime activity/iexamine UI cursor indices decoupled from global uistate. */
struct ActivityUiSettings {
    int ags_pay_gas_selected_pump = 0;
    int iexamine_atm_selected = 0;
    int adv_inv_container_location = 11;
    bool aim_transfer_reset_pending = false;
};

/** Per-WorldRuntime transient scalar caches/counters previously held as file statics. */
struct RuntimeTransientState {
    int current_winddir = 1000;
    std::int64_t mon_info_previous_turn = -1;
    bool chargen_outfit_gender = true;
    int platform_event_dispatch_depth = 0;
    bool save_loading_failed = false;
    std::string secondary_lang = "en";
    double turn_save_io_ms = 0.0;
    double turn_map_shift_gen_ms = 0.0;
    bool overmap_seen_cache_valid = false;
    int overmap_seen_cache_x = 0;
    int overmap_seen_cache_y = 0;
    int overmap_seen_cache_z = 0;
    int overmap_seen_cache_dist = -1;
    bool overmap_seen_cache_trigdist = false;
};

/** Explicit service table bound to one WorldRuntime instance. */
struct WorldRuntimeServices {
    const ContentDatabase *content = nullptr;
    const SimConfig *config = nullptr;
    IScriptHookRegistry *script_hooks = nullptr;
    map *primary_map = nullptr;
    current_map *active_map = nullptr;
    scent_map *primary_scent = nullptr;
    scent_map *( *scent_resolver )( const WorldRuntime & ) = nullptr;
    mapbuffer *submaps = nullptr;
    creature_tracker *creatures = nullptr;
    overmapbuffer *overmaps = nullptr;
    weather_manager *weather = nullptr;
    event_bus *events = nullptr;
    timed_event_manager *timed_events = nullptr;
    stats_tracker *stats = nullptr;
    achievements_tracker *achievements = nullptr;
    memorial_logger *memorial = nullptr;
    global_variables *globals = nullptr;
    item_wakeup_manager *item_wakeups = nullptr;
    zone_manager *zones = nullptr;
    mission_store *missions = nullptr;
    player_control_registry *controls = nullptr;
    scripting::IDomainScriptPort *domain_script_port = nullptr;
    options_manager *options = nullptr;
    npc_lifetime_registry *npc_lifetimes = nullptr;
    Character *primary_character = nullptr;
    viewer *player_view = nullptr;
    const scenario *active_scenario = nullptr;
    worldfactory *worlds = nullptr;
    WORLD *current_world = nullptr;
    void *command_exec_ctx = nullptr;
    cata_mp::world_session *multiplayer_session = nullptr;
    faction_manager *factions = nullptr;
    kill_tracker *kills = nullptr;
    spell_events *spells = nullptr;
    power_network_manager *power_networks = nullptr;
    IWorldSimOps *sim_ops = nullptr;
    session::ISessionDomainOps *session_domain_ops = nullptr;
    session::IMpSessionHooks *mp_hooks = nullptr;
    bool ( *load_session_ui_state )( WorldRuntime & ) = nullptr;
    bool ( *save_session_ui_state )( const WorldRuntime & ) = nullptr;
    void ( *apply_loaded_session_ui_zoom )( const WorldRuntime & ) = nullptr;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_RUNTIME_SERVICES_H
