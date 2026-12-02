#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H
#define CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H

#include <cstdint>
#include <memory>
#include <random>
#include <utility>

#include "core/world_services_fwd.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/message_sink.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_mutation_log.h"

namespace ccb::sim
{

struct SimWorld;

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

/** Explicit service table bound to one WorldRuntime instance. */
struct WorldRuntimeServices {
    const ContentDatabase *content = nullptr;
    const SimConfig *config = nullptr;
    IScriptHookRegistry *script_hooks = nullptr;
    map *primary_map = nullptr;
    current_map *active_map = nullptr;
    scent_map *primary_scent = nullptr;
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
    player_control_registry *controls = nullptr;
    npc_lifetime_registry *npc_lifetimes = nullptr;
    avatar *primary_avatar = nullptr;
    Character *primary_character = nullptr;
    viewer *player_view = nullptr;
    const scenario *active_scenario = nullptr;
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

        MessageSink &message_sink() noexcept {
            return message_sink_;
        }
        const MessageSink &message_sink() const noexcept {
            return message_sink_;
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

        WorldRuntimeServices &services() noexcept {
            return services_;
        }
        const WorldRuntimeServices &services() const noexcept {
            return services_;
        }

        void set_scenario( const scenario *active_scenario ) noexcept {
            services_.active_scenario = active_scenario;
        }
        const scenario *scenario_ptr() const noexcept {
            return services_.active_scenario;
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
        TurnClock clock_;
        SeededRandomSource default_rng_;
        RandomSource *rng_ = &default_rng_;
        std::uint64_t owner_thread_token_ = 0;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_RUNTIME_H
