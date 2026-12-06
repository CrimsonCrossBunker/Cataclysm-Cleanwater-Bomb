#pragma once
#ifndef CATA_SRC_SIM_WORLD_TURN_SCHEDULER_H
#define CATA_SRC_SIM_WORLD_TURN_SCHEDULER_H

#include <cstdint>
#include <functional>

namespace ccb::sim
{

class WorldRuntime;

/** Ordered simulation phases executed once per logical game turn. */
enum class TurnPhase : std::uint8_t {
    advance_clock = 0,
    pre_turn_systems = 1,
    actor_turns = 2,
    world_systems = 3,
    post_turn_commit = 4,
};

constexpr std::uint8_t turn_phase_bit( const TurnPhase phase ) noexcept
{
    return static_cast<std::uint8_t>( 1u << static_cast<unsigned>( phase ) );
}

constexpr std::uint8_t kAllTurnPhasesMask = 0x1Fu;

/** Phase callbacks bound by the simulation loop for one turn execution. */
struct TurnPhaseHooks {
    std::function<void( WorldRuntime & )> on_advance_clock;
    std::function<void( WorldRuntime & )> on_pre_turn_systems;
    std::function<void( WorldRuntime & )> on_actor_turns;
    std::function<void( WorldRuntime & )> on_world_systems;
    std::function<void( WorldRuntime & )> on_post_turn_commit;
};

/**
 * Explicit per-WorldRuntime turn phase state machine replacing implicit global
 * turn sequencing across headless and interactive simulation loops.
 */
class TurnScheduler
{
    public:
        void execute_turn( WorldRuntime &wr, const TurnPhaseHooks &hooks );

        void begin_turn() noexcept;
        void mark_phase( TurnPhase phase ) noexcept;
        void finish_turn( const WorldRuntime &wr ) noexcept;
        void reset() noexcept;

        std::uint64_t turns_completed() const noexcept {
            return turns_completed_;
        }
        std::int64_t last_completed_turn() const noexcept {
            return last_completed_turn_;
        }
        std::uint8_t last_phases_mask() const noexcept {
            return last_phases_mask_;
        }
        bool turn_in_progress() const noexcept {
            return turn_in_progress_;
        }

    private:
        std::uint64_t turns_completed_ = 0;
        std::int64_t last_completed_turn_ = 0;
        std::uint8_t active_phases_mask_ = 0;
        std::uint8_t last_phases_mask_ = 0;
        bool turn_in_progress_ = false;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_TURN_SCHEDULER_H
