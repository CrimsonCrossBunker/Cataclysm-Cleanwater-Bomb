#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H
#define CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "core/world_services_fwd.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/message_sink.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/turn_scheduler.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime_services.h" // IWYU pragma: export

namespace monster_motion_profile
{
struct frame;
} // namespace monster_motion_profile

namespace ccb::sim
{

enum class WorldDomainSlot : std::size_t {
    craft_reservations = 0,
    sounds,
    explosions,
    recipe_search_cache,
    can_craft_cache,
    lightmap_cache,
    goes_bad_cache,
    ui_session,
    display_overmap_cache,
    display_bodygraph_cache,
    zone_route_cache,
    vehicle_power_graph,
    crop_climate,
    na_elevation_dem,
    na_elevation_surface,
    na_elevation_hydrology,
    na_shore_hydrology,
    na_transport,
    map_null_computer,
    lua_handle_identity,
    lua_event_bridge,
    lua_hook_registry,
    safemode,
    dialogue_ui_window,
    monster_path_batch,
    monster_scent_batch,
    async_save_writer,
    npc_perception_cache,
    count
};

/**
 * Single-world mutable simulation runtime container owned and mutated solely on
 * the single simulation thread.
 */
class WorldRuntime
{
    public:
        using DestroyHook = std::function<void( std::uint64_t )>;
        using InteractiveChoiceHandler = ccb::sim::InteractiveChoiceHandler;

        WorldRuntime( WorldRuntimeServices services, std::uint64_t seed = 1 );
        ~WorldRuntime();

        std::uint64_t instance_id() const noexcept {
            return instance_id_;
        }
        void register_destroy_hook( DestroyHook hook ) const;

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
        std::chrono::steady_clock::time_point &map_cache_trim_retry_after() const noexcept {
            return map_cache_trim_retry_after_;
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
        void *active_choice_context() const noexcept {
            return active_choice_context_;
        }
        void set_active_choice_context( void *ctx ) noexcept {
            active_choice_context_ = ctx;
        }
        void set_interactive_choice_handler( InteractiveChoiceHandler handler,
                                             bool rich_ui = false ) noexcept;
        InteractiveChoiceHandler swap_interactive_choice_handler(
            InteractiveChoiceHandler handler, bool rich_ui = false ) noexcept;
        bool has_interactive_choice_handler() const noexcept;
        bool has_rich_interactive_ui() const noexcept;
        bool can_invoke_interactive_choice() const noexcept;
        protocol::ChoiceAnswer invoke_interactive_choice( const protocol::ChoiceSpec &spec ) const;
        const protocol::ChoiceAnswer *store_transient_choice_answer(
            protocol::ChoiceAnswer answer ) const;
        void clear_transient_choice_answers() const noexcept;
        ChoiceSession *interactive_fallback_session() const noexcept;
        void push_non_blocking_choices() noexcept;
        void pop_non_blocking_choices() noexcept;
        bool non_blocking_choices_active() const noexcept;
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
        void observe_item_uid( std::int64_t uid ) const noexcept;
        std::int64_t assign_monster_uid() const noexcept;
        void observe_monster_uid( std::int64_t uid ) noexcept;
        std::int64_t assign_vehicle_uid() const noexcept;
        void observe_vehicle_uid( std::int64_t uid ) noexcept;
        std::int64_t assign_construction_uid() const noexcept;
        void observe_construction_uid( std::int64_t uid ) noexcept;

        std::int64_t next_item_uid() const noexcept;
        void set_next_item_uid( std::int64_t uid ) noexcept;
        std::int64_t next_monster_uid() const noexcept;
        void set_next_monster_uid( std::int64_t uid ) noexcept;
        std::int64_t next_vehicle_uid() const noexcept;
        void set_next_vehicle_uid( std::int64_t uid ) noexcept;
        std::int64_t next_construction_uid() const noexcept;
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
        monster_motion_profile::frame *&monster_motion_profile_slot() const noexcept {
            return monster_motion_profile_;
        }
        monster_motion_profile::frame *active_monster_motion_profile() const noexcept {
            return monster_motion_profile_;
        }

        std::shared_ptr<void> domain_slot( WorldDomainSlot slot ) const noexcept;
        std::shared_ptr<void> &domain_slot( WorldDomainSlot slot ) noexcept;
        void set_domain_slot( WorldDomainSlot slot, std::shared_ptr<void> value ) noexcept;
        std::shared_ptr<void> get_or_init_cache_slot(
            WorldDomainSlot slot,
            const std::function<std::shared_ptr<void>()> &factory ) const;

        template<typename T, typename Factory>
        T *get_or_init_cache_ptr( const WorldDomainSlot slot, Factory &&factory ) const {
            const std::size_t index = static_cast<std::size_t>( slot );
            if( index < domain_slot_ptrs_.size() ) {
                if( void *const cached = domain_slot_ptrs_[index].load( std::memory_order_acquire ) ) {
                    return static_cast<T *>( cached );
                }
            }
            return static_cast<T *>(
                       get_or_init_cache_slot( slot, std::forward<Factory>( factory ) ).get() );
        }

        std::shared_ptr<void> &craft_reservations_slot() noexcept {
            return domain_slot( WorldDomainSlot::craft_reservations );
        }
        std::shared_ptr<void> craft_reservations_slot() const noexcept {
            return domain_slot( WorldDomainSlot::craft_reservations );
        }
        std::shared_ptr<void> &sounds_slot() noexcept {
            return domain_slot( WorldDomainSlot::sounds );
        }
        std::shared_ptr<void> sounds_slot() const noexcept {
            return domain_slot( WorldDomainSlot::sounds );
        }
        std::shared_ptr<void> &explosions_slot() noexcept {
            return domain_slot( WorldDomainSlot::explosions );
        }
        std::shared_ptr<void> explosions_slot() const noexcept {
            return domain_slot( WorldDomainSlot::explosions );
        }
        std::shared_ptr<void> &recipe_search_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::recipe_search_cache );
        }
        std::shared_ptr<void> recipe_search_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::recipe_search_cache );
        }
        std::shared_ptr<void> &can_craft_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::can_craft_cache );
        }
        std::shared_ptr<void> can_craft_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::can_craft_cache );
        }
        std::shared_ptr<void> &lightmap_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::lightmap_cache );
        }
        std::shared_ptr<void> lightmap_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::lightmap_cache );
        }
        std::shared_ptr<void> &goes_bad_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::goes_bad_cache );
        }
        std::shared_ptr<void> goes_bad_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::goes_bad_cache );
        }
        std::shared_ptr<void> &ui_session_slot() noexcept {
            return domain_slot( WorldDomainSlot::ui_session );
        }
        std::shared_ptr<void> ui_session_slot() const noexcept {
            return domain_slot( WorldDomainSlot::ui_session );
        }
        std::shared_ptr<void> &display_overmap_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::display_overmap_cache );
        }
        std::shared_ptr<void> display_overmap_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::display_overmap_cache );
        }
        std::shared_ptr<void> &display_bodygraph_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::display_bodygraph_cache );
        }
        std::shared_ptr<void> display_bodygraph_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::display_bodygraph_cache );
        }
        std::shared_ptr<void> &zone_route_cache_slot() noexcept {
            return domain_slot( WorldDomainSlot::zone_route_cache );
        }
        std::shared_ptr<void> zone_route_cache_slot() const noexcept {
            return domain_slot( WorldDomainSlot::zone_route_cache );
        }

    private:
        // Declared before sim_world_ so domain_slots_mutex_ outlives SimWorld vehicles/maps on teardown.
        mutable std::unique_ptr<OpaqueMutex> domain_slots_mutex_;
        // Declared before services_, regions_, and logs during teardown.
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
        mutable std::vector<DestroyHook> destroy_hooks_;
        mutable std::array < std::shared_ptr<void>,
                static_cast<std::size_t>( WorldDomainSlot::count ) > domain_slots_;
        mutable std::array < std::atomic<void *>,
                static_cast<std::size_t>( WorldDomainSlot::count ) > domain_slot_ptrs_{};
        ChoiceSession *choice_session_ = nullptr;
        void *active_choice_context_ = nullptr;
        InteractiveChoiceHandler interactive_choice_handler_;
        bool rich_interactive_ui_ = false;
        int non_blocking_choices_depth_ = 0;
        mutable std::deque<protocol::ChoiceAnswer> transient_choice_answers_;
        mutable ChoiceSession interactive_fallback_session_;
        mutable monster_motion_profile::frame *monster_motion_profile_ = nullptr;
        mutable std::chrono::steady_clock::time_point activity_interrupt_poll_time_ =
            std::chrono::steady_clock::now();
        mutable std::chrono::steady_clock::time_point map_cache_trim_retry_after_ =
            std::chrono::steady_clock::time_point::min();
        std::uint64_t instance_id_ = 0;
        std::uint64_t owner_thread_token_ = 0;
        int user_action_counter_ = 0;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H
