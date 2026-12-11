#include "sim/world/turn_scheduler.h"

#include "sim/world/world_runtime.h"

namespace ccb::sim
{

void TurnScheduler::execute_turn( WorldRuntime &wr, const TurnPhaseHooks &hooks )
{
    begin_turn();
    if( hooks.on_advance_clock ) {
        hooks.on_advance_clock( wr );
    } else {
        wr.clock().advance( 1 );
    }
    mark_phase( TurnPhase::advance_clock );

    if( hooks.on_pre_turn_systems ) {
        hooks.on_pre_turn_systems( wr );
    }
    mark_phase( TurnPhase::pre_turn_systems );

    if( hooks.on_actor_turns ) {
        hooks.on_actor_turns( wr );
    }
    mark_phase( TurnPhase::actor_turns );

    if( hooks.on_world_systems ) {
        hooks.on_world_systems( wr );
    }
    mark_phase( TurnPhase::world_systems );

    if( hooks.on_post_turn_commit ) {
        hooks.on_post_turn_commit( wr );
    }
    mark_phase( TurnPhase::post_turn_commit );
    finish_turn( wr );
}

void TurnScheduler::begin_turn() noexcept
{
    turn_in_progress_ = true;
    active_phases_mask_ = 0;
}

void TurnScheduler::mark_phase( const TurnPhase phase ) noexcept
{
    if( !turn_in_progress_ ) {
        begin_turn();
    }
    active_phases_mask_ |= turn_phase_bit( phase );
}

void TurnScheduler::finish_turn( const WorldRuntime &wr ) noexcept
{
    last_phases_mask_ = active_phases_mask_;
    active_phases_mask_ = 0;
    turn_in_progress_ = false;
    ++turns_completed_;
    last_completed_turn_ = wr.clock().current_turn();
}

void TurnScheduler::reset() noexcept
{
    turns_completed_ = 0;
    last_completed_turn_ = 0;
    active_phases_mask_ = 0;
    last_phases_mask_ = 0;
    turn_in_progress_ = false;
}

} // namespace ccb::sim
