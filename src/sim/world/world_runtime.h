#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H
#define CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <utility>

#include "core/world_services_fwd.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/message_sink.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/turn_scheduler.h"
#include "sim/world/world_mutation_log.h"

namespace ccb::sim
{

struct SimWorld;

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
    std::string secondary_lang = "en";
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

/**
 * Single-world mutable simulation runtime container owned and mutated solely on
 * the single simulation thread.
 */
class WorldRuntime
{
    public:
        WorldRuntime( WorldRuntimeServices services, std::uint64_t seed = 1 );

        static WorldRuntime create_standalone(
            const ContentDatabase &content, const SimConfig &config, std::uint64_t seed = 1 );

        const ContentDatabase &content() const noexcept;
        const SimConfig &config() const noexcept;
        IScriptHookRegistry *script_hooks() const noexcept;
        void set_script_hooks( IScriptHookRegistry *hooks ) noexcept;

        SimulationRegionRegistry &regions() noexcept {
            return regions_;
        }
        const SimulationRegionRegistry &regions() const noexcept {
            return regions_;
        }

        WorldMutationLog &mutation_log() noexcept {
            return mutation_log_;
        }
        const WorldMutationLog &mutation_log() const noexcept {
            return mutation_log_;
        }

        CommandDispatcher &commands() noexcept {
            return commands_;
        }
        const CommandDispatcher &commands() const noexcept {
            return commands_;
        }

        ChoiceSession &activity_choices() noexcept {
            return activity_choices_;
        }
        const ChoiceSession &activity_choices() const noexcept {
            return activity_choices_;
        }
        std::chrono::steady_clock::time_point &activity_interrupt_poll_time() const noexcept {
            return activity_interrupt_poll_time_;
        }

        MessageSink &message_sink() noexcept {
            return message_sink_;
        }
        const MessageSink &message_sink() const noexcept {
            return message_sink_;
        }

        WorldMessages &messages() const noexcept {
            return messages_;
        }

        TurnClock &clock() noexcept {
            return clock_;
        }
        const TurnClock &clock() const noexcept {
            return clock_;
        }

        RandomSource &random() noexcept {
            return *rng_;
        }
        const RandomSource &random() const noexcept {
            return *rng_;
        }
        void set_random( RandomSource *rng ) noexcept;

        using SimRandomEngine = std::minstd_rand0;
        SimRandomEngine &rng_engine() const noexcept {
            return sim_rng_engine_;
        }
        void seed_rng( const unsigned int seed ) const noexcept {
            if( seed != 0 ) {
                sim_rng_engine_.seed( seed );
            }
        }

        WorldRuntimeServices &services() noexcept {
            return services_;
        }
        const WorldRuntimeServices &services() const noexcept {
            return services_;
        }

        void assign_scenario( const ::scenario *active_scenario ) noexcept {
            services_.active_scenario = active_scenario;
        }
        const ::scenario *scenario_ptr() const noexcept {
            return services_.active_scenario;
        }

        map *primary_map() const noexcept {
            return services_.primary_map;
        }
        ::current_map *active_map_context() const noexcept {
            return services_.active_map;
        }
        map &current_map() const;
        mapbuffer *submaps() const noexcept {
            return services_.submaps;
        }
        void set_submaps( mapbuffer *mb ) noexcept {
            services_.submaps = mb;
        }
        overmapbuffer *overmaps() const noexcept {
            return services_.overmaps;
        }
        void set_overmaps( overmapbuffer *ob ) noexcept {
            services_.overmaps = ob;
        }
        creature_tracker *creatures() const noexcept {
            return services_.creatures;
        }
        weather_manager *weather() const noexcept {
            return services_.weather;
        }
        event_bus *events() const noexcept {
            return services_.events;
        }
        timed_event_manager *timed_events() const noexcept {
            return services_.timed_events;
        }
        stats_tracker *stats() const noexcept {
            return services_.stats;
        }
        achievements_tracker *achievements() const noexcept {
            return services_.achievements;
        }
        memorial_logger *memorial() const noexcept {
            return services_.memorial;
        }
        global_variables *globals() const noexcept {
            return services_.globals;
        }
        global_variables *global_vars() const noexcept {
            return services_.globals;
        }
        item_wakeup_manager *item_wakeups() const noexcept {
            return services_.item_wakeups;
        }
        zone_manager *zones() const noexcept {
            return services_.zones;
        }
        void set_zones( zone_manager *zm ) noexcept {
            services_.zones = zm;
        }
        mission_store *missions() const noexcept {
            return services_.missions;
        }
        void set_missions( mission_store *m ) noexcept {
            services_.missions = m;
        }
        using scenario_ptr_t = const ::scenario *;
        scenario_ptr_t scenario() const noexcept {
            return services_.active_scenario;
        }
        scent_map *scent() const noexcept {
            return services_.scent_resolver != nullptr ? services_.scent_resolver( *this ) :
                   services_.primary_scent;
        }
        void *command_exec_ctx() const noexcept {
            return services_.command_exec_ctx;
        }
        void set_command_exec_ctx( void *ctx ) noexcept {
            services_.command_exec_ctx = ctx;
        }
        ChoiceSession *choice_session() const noexcept {
            return choice_session_;
        }
        void set_choice_session( ChoiceSession *session ) noexcept {
            choice_session_ = session;
        }
        scripting::IDomainScriptPort *domain_script_port() const noexcept {
            return services_.domain_script_port;
        }
        void set_domain_script_port( scripting::IDomainScriptPort *port ) noexcept {
            services_.domain_script_port = port;
        }
        options_manager *options() const noexcept {
            return services_.options;
        }
        void set_options( options_manager *opts ) noexcept {
            services_.options = opts;
        }
        player_control_registry *controls() const noexcept {
            return services_.controls;
        }
        npc_lifetime_registry *npc_lifetimes() const noexcept {
            return services_.npc_lifetimes;
        }
        Character *primary_avatar() const noexcept {
            return services_.primary_character;
        }
        Character *primary_character() const noexcept {
            return services_.primary_character;
        }
        Character &u() const noexcept {
            return *services_.primary_character;
        }
        Character &player() const noexcept {
            return *services_.primary_character;
        }
        viewer *player_view() const noexcept {
            return services_.player_view;
        }
        worldfactory *worlds() const noexcept {
            return services_.worlds;
        }
        void set_worlds( worldfactory *wf ) noexcept {
            services_.worlds = wf;
        }
        WORLD *current_world() const noexcept {
            return services_.current_world;
        }
        void set_current_world( WORLD *w ) noexcept {
            services_.current_world = w;
        }
        cata_mp::world_session *multiplayer_session() const noexcept {
            return services_.multiplayer_session;
        }
        faction_manager *factions() const noexcept {
            return services_.factions;
        }
        kill_tracker *kills() const noexcept {
            return services_.kills;
        }
        spell_events *spell_events_ptr() const noexcept {
            return services_.spells;
        }
        power_network_manager *power_networks() const noexcept {
            return services_.power_networks;
        }
        IWorldSimOps *sim_ops() const noexcept {
            return services_.sim_ops;
        }
        void set_sim_ops( IWorldSimOps *ops ) noexcept {
            services_.sim_ops = ops;
        }
        session::ISessionDomainOps *session_domain_ops() const noexcept {
            return services_.session_domain_ops;
        }
        session::IMpSessionHooks *mp_hooks() const noexcept {
            return services_.mp_hooks;
        }

        std::int64_t assign_item_uid() const noexcept;
        std::int64_t assign_monster_uid() const noexcept;
        void observe_monster_uid( std::int64_t uid ) noexcept;
        std::int64_t assign_vehicle_uid() const noexcept;
        void observe_vehicle_uid( std::int64_t uid ) noexcept;
        std::int64_t assign_construction_uid() const noexcept;
        void observe_construction_uid( std::int64_t uid ) noexcept;

        std::int64_t next_item_uid() const noexcept {
            return next_item_uid_.load( std::memory_order_relaxed );
        }
        void set_next_item_uid( std::int64_t uid ) noexcept;
        std::int64_t next_monster_uid() const noexcept {
            return next_monster_uid_.load( std::memory_order_relaxed );
        }
        void set_next_monster_uid( std::int64_t uid ) noexcept;
        std::int64_t next_vehicle_uid() const noexcept {
            return next_vehicle_uid_.load( std::memory_order_relaxed );
        }
        void set_next_vehicle_uid( std::int64_t uid ) noexcept;
        std::int64_t next_construction_uid() const noexcept {
            return next_construction_uid_.load( std::memory_order_relaxed );
        }
        void set_next_construction_uid( std::int64_t uid ) noexcept;
        void reset_uids() noexcept;
        int user_action_counter() const noexcept {
            return user_action_counter_;
        }
        void increment_user_action_counter() noexcept {
            ++user_action_counter_;
        }
        void set_user_action_counter( int v ) noexcept {
            user_action_counter_ = v;
        }

        void bind_owner_thread( std::uint64_t token ) noexcept {
            owner_thread_token_ = token;
        }
        std::uint64_t owner_thread_token() const noexcept {
            return owner_thread_token_;
        }
        bool is_on_owner_thread( const std::uint64_t token ) const noexcept {
            return owner_thread_token_ == 0 || owner_thread_token_ == token;
        }

        void attach_sim_world( std::shared_ptr<SimWorld> world ) noexcept {
            sim_world_ = std::move( world );
        }
        SimWorld *sim_world() noexcept {
            return sim_world_.get();
        }
        const SimWorld *sim_world() const noexcept {
            return sim_world_.get();
        }

        TurnScheduler &turn_scheduler() noexcept {
            return turn_scheduler_;
        }
        const TurnScheduler &turn_scheduler() const noexcept {
            return turn_scheduler_;
        }

        CalendarState &calendar_state() const noexcept {
            return calendar_state_;
        }
        DistractionSettings &distractions() const noexcept {
            return distractions_;
        }
        OvermapUiSettings &overmap_ui() const noexcept {
            return overmap_ui_;
        }
        ActivityUiSettings &activity_ui() const noexcept {
            return activity_ui_;
        }
        RuntimeTransientState &transient_state() const noexcept {
            return transient_state_;
        }

        std::shared_ptr<void> &craft_reservations_slot() const noexcept {
            return craft_reservations_slot_;
        }
        std::shared_ptr<void> &sounds_slot() const noexcept {
            return sounds_slot_;
        }
        std::shared_ptr<void> &explosions_slot() const noexcept {
            return explosions_slot_;
        }
        std::shared_ptr<void> &recipe_search_cache_slot() const noexcept {
            return recipe_search_cache_slot_;
        }
        std::shared_ptr<void> &can_craft_cache_slot() const noexcept {
            return can_craft_cache_slot_;
        }
        std::shared_ptr<void> &lightmap_cache_slot() const noexcept {
            return lightmap_cache_slot_;
        }
        std::shared_ptr<void> &goes_bad_cache_slot() const noexcept {
            return goes_bad_cache_slot_;
        }
        std::shared_ptr<void> &ui_session_slot() const noexcept {
            return ui_session_slot_;
        }
        std::shared_ptr<void> &display_overmap_cache_slot() const noexcept {
            return display_overmap_cache_slot_;
        }
        std::shared_ptr<void> &display_bodygraph_cache_slot() const noexcept {
            return display_bodygraph_cache_slot_;
        }
        std::shared_ptr<void> &zone_route_cache_slot() const noexcept {
            return zone_route_cache_slot_;
        }

    private:
        // Declared first so SimWorld outlives services_, regions_, and logs during teardown.
        std::shared_ptr<SimWorld> sim_world_;
        WorldRuntimeServices services_;
        SimulationRegionRegistry regions_;
        WorldMutationLog mutation_log_;
        CommandDispatcher commands_;
        std::vector<protocol::ChoiceAnswer> activity_choice_answers_;
        ChoiceSession activity_choices_{ activity_choice_answers_ };
        MessageSink message_sink_;
        mutable WorldMessages messages_;
        TurnClock clock_;
        TurnScheduler turn_scheduler_;
        SeededRandomSource default_rng_;
        RandomSource *rng_ = &default_rng_;
        mutable SimRandomEngine sim_rng_engine_;
        mutable std::atomic<std::int64_t> next_item_uid_{ 1 };
        mutable std::atomic<std::int64_t> next_monster_uid_{ 1 };
        mutable std::atomic<std::int64_t> next_vehicle_uid_{ 1 };
        mutable std::atomic<std::int64_t> next_construction_uid_{ 1 };
        mutable CalendarState calendar_state_;
        mutable DistractionSettings distractions_;
        mutable OvermapUiSettings overmap_ui_;
        mutable ActivityUiSettings activity_ui_;
        mutable RuntimeTransientState transient_state_;
        mutable std::shared_ptr<void> craft_reservations_slot_;
        mutable std::shared_ptr<void> sounds_slot_;
        mutable std::shared_ptr<void> explosions_slot_;
        mutable std::shared_ptr<void> recipe_search_cache_slot_;
        mutable std::shared_ptr<void> can_craft_cache_slot_;
        mutable std::shared_ptr<void> lightmap_cache_slot_;
        mutable std::shared_ptr<void> goes_bad_cache_slot_;
        mutable std::shared_ptr<void> ui_session_slot_;
        mutable std::shared_ptr<void> display_overmap_cache_slot_;
        mutable std::shared_ptr<void> display_bodygraph_cache_slot_;
        mutable std::shared_ptr<void> zone_route_cache_slot_;
        ChoiceSession *choice_session_ = nullptr;
        mutable std::chrono::steady_clock::time_point activity_interrupt_poll_time_ =
            std::chrono::steady_clock::now();
        std::uint64_t owner_thread_token_ = 0;
        int user_action_counter_ = 0;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H
