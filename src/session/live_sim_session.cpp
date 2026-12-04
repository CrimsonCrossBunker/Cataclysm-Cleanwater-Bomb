#include "session/live_sim_session.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "avatar.h"
#include "calendar.h"
#include "character_id.h"
#include "game.h" // STEP3-LEGACY-WRAPPER
#include "memory_fast.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "session/live_dialogue_session.h"
#include "session/live_play_adapters.h"
#include "session/live_zeus_adapter.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

namespace ccb::session
{

namespace
{

Character *resolve_live_character( sim::WorldRuntime *const world, const protocol::actor_handle actor )
{
    if( world == nullptr || !actor.is_valid() || actor.value > std::numeric_limits<int>::max() ) {
        return nullptr;
    }
    const character_id cid( static_cast<int>( actor.value ) );
    if( !cid.is_valid() ) {
        return nullptr;
    }
    avatar &you = world->u();
    if( you.getID() == cid ) {
        return you.is_dead_state() ? nullptr : &you;
    }
    const shared_ptr_fast<npc> guy = world->overmaps()->find_npc( cid );
    return ( guy && !guy->is_dead_state() ) ? guy.get() : nullptr;
}

} // namespace

live_sim_session::live_sim_session() = default;
live_sim_session::live_sim_session( sim::WorldRuntime *const runtime ) noexcept
    : world_( runtime ), runtime_( runtime ) {}

void live_sim_session::mirror_active_controller() const
{
    active_controller() = core_.controller();
}

void live_sim_session::sync( sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return;
    }
    bind_runtime( world );
    shared_live_zeus_adapter().bind_runtime( world );
    shared_live_dialogue_sessions().bind_runtime( world );
    const avatar &you = world->u();
    const character_id avatar_id = you.getID();
    if( !avatar_id.is_valid() ) {
        return;
    }
    const protocol::actor_handle avatar_handle{ avatar_id.get_value() };
    sim::player_control_modes &ctrl = core_.controller();
    if( ctrl.primary_actor().is_valid() && ctrl.primary_actor() != avatar_handle ) {
        core_.reset();
    }
    if( !ctrl.primary_actor().is_valid() ) {
        core_.bind_primary_actor( avatar_handle );
    }
    if( ctrl.mode() == protocol::controller_mode::attached_actor &&
        !ctrl.attached_actor().is_valid() ) {
        protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = protocol::command_authority::dev_mcp;
        env.payload = protocol::possess_actor_cmd{ avatar_handle };
        core_.submit_control( env, world_ );
    }
    mirror_active_controller();
}

void live_sim_session::reset()
{
    core_.reset();
    shared_live_dialogue_sessions().clear();
    reset_active_controller();
}

core::status live_sim_session::submit_control( sim::WorldRuntime *const world,
        const protocol::control_command_envelope &cmd )
{
    sync( world );
    const core::status st = core_.submit_control( cmd, world_ );
    mirror_active_controller();
    return st;
}

core::status live_sim_session::restore_primary( sim::WorldRuntime *const world,
        const std::uint64_t seq, const protocol::command_authority auth )
{
    sync( world );
    const core::status st = core_.restore_primary( seq, auth, world_ );
    mirror_active_controller();
    return st;
}

dispatch_result live_sim_session::submit_play( const protocol::play_command_envelope &cmd,
        sim::WorldRuntime &runtime, sim::CommandDispatcher &dispatcher,
        choice_resolver_fn choice_resolver )
{
    sync( &runtime );
    dispatch_result captured;
    core_.submit_play( cmd, [&captured, &runtime, &dispatcher, &choice_resolver](
                           const protocol::play_command_envelope & env,
                           sim::prompt_queue & prompts,
                           std::vector<protocol::world_event> &out_events,
                           std::optional<protocol::crafting_view_model> &out_crafting,
                           std::optional<protocol::dialogue_view_model> &out_dialogue,
    std::string & out_error ) -> bool {
        captured = dispatch_live_play( env, prompts, runtime, dispatcher, choice_resolver );
        out_events = captured.events;
        out_crafting = captured.crafting_view;
        out_dialogue = captured.dialogue_view;
        if( !captured.status.ok() )
        {
            out_error = captured.status.message;
            return false;
        }
        return true;
    } );
    mirror_active_controller();
    return captured;
}

dispatch_result live_sim_session::start_dialogue( sim::WorldRuntime *const world,
        const protocol::actor_handle actor,
        const std::int64_t preferred_npc_id )
{
    sync( world );
    dispatch_result out;
    Character *speaker = resolve_live_character( world, actor );
    if( !speaker ) {
        out.status = core::status::failure( core::status_code::not_found,
                                            "Dialogue actor not found or dead" );
        return out;
    }
    std::string err;
    std::optional<protocol::dialogue_view_model> dlg =
        shared_live_dialogue_sessions().start_dialogue_nearest( world, *speaker, preferred_npc_id, err );
    if( !dlg ) {
        out.status = core::status::failure(
                         core::status_code::precondition_failed,
                         err.empty() ? "Failed to start dialogue" : std::move( err ) );
        return out;
    }
    core_.set_dialogue_view( *dlg );
    out.status = core::status::success();
    out.dialogue_view = std::move( dlg );
    return out;
}

sim::zeus_exec_result live_sim_session::submit_zeus( sim::WorldRuntime *const world,
        const protocol::zeus_command_envelope &cmd )
{
    sync( world );
    live_zeus_adapter &adapter = shared_live_zeus_adapter();
    return core_.submit_zeus( cmd, adapter, &adapter );
}

core::status live_sim_session::inspect_target( sim::WorldRuntime *const world,
        const protocol::world_target &target,
        protocol::inspect_snapshot &out_snapshot )
{
    sync( world );
    return core_.inspect_target( shared_live_zeus_adapter(), target, out_snapshot );
}

protocol::world_view_snapshot live_sim_session::capture_world_view( sim::WorldRuntime *const world,
        const int radius )
{
    sync( world );
    return core_.snapshot_world_view(
    [world]( const sim::player_control_modes & ctrl, const int r ) {
        return shared_live_zeus_adapter().capture_world_view( world, ctrl, r );
    },
    radius );
}

step_turns_result live_sim_session::step_turns( sim::WorldRuntime *const world,
        const int turns, const bool process_activities )
{
    sync( world );
    step_turns_result res;
    if( world == nullptr || world->sim_ops() == nullptr ) {
        res.status = core::status::failure( core::status_code::precondition_failed,
                                            "Game instance unavailable" );
        return res;
    }
    const int clamped_turns = std::clamp( turns, 1, 100 );
    res.turn_before = static_cast<int>( world_.current_turn() );
    res.status = core::status::success();

    for( int i = 0; i < clamped_turns; ++i ) {
        const core::status step_st = core_.step_if_ready( [world, process_activities, &res]() -> core::status {
            res.game_over = world->sim_ops()->step_headless_turn( process_activities );
            ++res.turns_stepped;
            return core::status::success();
        } );
        if( !step_st.ok() ) {
            res.status = step_st;
            break;
        }
        if( res.game_over ) {
            break;
        }
    }

    res.turn_after = static_cast<int>( world_.current_turn() );
    return res;
}

bool live_sim_session::resolve_prompt( const protocol::prompt_response &resp )
{
    const bool resolved = core_.resolve_prompt( resp );
    mirror_active_controller();
    return resolved;
}

protocol::ui_panel_state live_sim_session::read_ui_state() const
{
    return core_.read_ui_state();
}

std::vector<protocol::world_event> live_sim_session::drain_events()
{
    return core_.drain_events();
}

// STEP3-LEGACY-WRAPPER
void live_sim_session::sync()
{
    sync( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ) );
}

// STEP3-LEGACY-WRAPPER
core::status live_sim_session::submit_control( const protocol::control_command_envelope &cmd )
{
    return submit_control( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ),
                           cmd );
}

// STEP3-LEGACY-WRAPPER
core::status live_sim_session::restore_primary( const std::uint64_t seq,
        const protocol::command_authority auth )
{
    return restore_primary( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ),
                            seq, auth );
}

// STEP3-LEGACY-WRAPPER
dispatch_result live_sim_session::submit_play( const protocol::play_command_envelope &cmd,
        choice_resolver_fn choice_resolver )
{
    sim::WorldRuntime *const world =
        runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr );
    if( world == nullptr ) {
        dispatch_result out;
        out.status = core::status::failure( core::status_code::precondition_failed,
                                            "Game instance unavailable" );
        return out;
    }
    return submit_play( cmd, *world, world->commands(), std::move( choice_resolver ) );
}

// STEP3-LEGACY-WRAPPER
dispatch_result live_sim_session::start_dialogue( const protocol::actor_handle actor,
        const std::int64_t preferred_npc_id )
{
    return start_dialogue( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ),
                           actor, preferred_npc_id );
}

// STEP3-LEGACY-WRAPPER
sim::zeus_exec_result live_sim_session::submit_zeus( const protocol::zeus_command_envelope &cmd )
{
    return submit_zeus( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ),
                        cmd );
}

// STEP3-LEGACY-WRAPPER
core::status live_sim_session::inspect_target( const protocol::world_target &target,
        protocol::inspect_snapshot &out_snapshot )
{
    return inspect_target( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ),
                           target, out_snapshot );
}

// STEP3-LEGACY-WRAPPER
protocol::world_view_snapshot live_sim_session::capture_world_view( const int radius )
{
    return capture_world_view(
               runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ), radius );
}

// STEP3-LEGACY-WRAPPER
step_turns_result live_sim_session::step_turns( const int turns, const bool process_activities )
{
    return step_turns( runtime_ != nullptr ? runtime_ : ( g != nullptr ? &g->runtime() : nullptr ),
                       turns, process_activities );
}

live_sim_session &shared_live_sim_session()
{
    static live_sim_session session;
    return session;
}

} // namespace ccb::session
