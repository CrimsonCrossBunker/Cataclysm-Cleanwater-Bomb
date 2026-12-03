#include "session/live_sim_session.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "avatar.h"
#include "calendar.h"
#include "character_id.h"
#include "do_turn.h"
#include "game.h"
#include "memory_fast.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "session/live_dialogue_session.h"
#include "session/live_play_adapters.h"
#include "session/live_zeus_adapter.h"
#include "sim/world/world_runtime.h"

namespace ccb::session
{

namespace
{

Character *resolve_live_character( const protocol::actor_handle actor )
{
    if( g == nullptr || !actor.is_valid() || actor.value > std::numeric_limits<int>::max() ) {
        return nullptr;
    }
    const character_id cid( static_cast<int>( actor.value ) );
    if( !cid.is_valid() ) {
        return nullptr;
    }
    avatar &you = g->runtime().u();
    if( you.getID() == cid ) {
        return you.is_dead_state() ? nullptr : &you;
    }
    const shared_ptr_fast<npc> guy = g->runtime().overmaps()->find_npc( cid );
    return ( guy && !guy->is_dead_state() ) ? guy.get() : nullptr;
}

} // namespace

live_sim_session::live_sim_session() = default;

void live_sim_session::mirror_active_controller() const
{
    active_controller() = core_.controller();
}

void live_sim_session::sync()
{
    if( g == nullptr ) {
        return;
    }
    const avatar &you = g->runtime().u();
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

core::status live_sim_session::submit_control( const protocol::control_command_envelope &cmd )
{
    sync();
    const core::status st = core_.submit_control( cmd, world_ );
    mirror_active_controller();
    return st;
}

core::status live_sim_session::restore_primary( const std::uint64_t seq,
        const protocol::command_authority auth )
{
    sync();
    const core::status st = core_.restore_primary( seq, auth, world_ );
    mirror_active_controller();
    return st;
}

dispatch_result live_sim_session::submit_play( const protocol::play_command_envelope &cmd,
        sim::WorldRuntime &runtime, sim::CommandDispatcher &dispatcher,
        choice_resolver_fn choice_resolver )
{
    sync();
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

dispatch_result live_sim_session::submit_play( const protocol::play_command_envelope &cmd,
        choice_resolver_fn choice_resolver )
{
    if( g == nullptr ) {
        dispatch_result out;
        out.status = core::status::failure( core::status_code::precondition_failed,
                                            "Game instance unavailable" );
        return out;
    }
    sim::WorldRuntime &rt = g->runtime();
    return submit_play( cmd, rt, rt.commands(), std::move( choice_resolver ) );
}

dispatch_result live_sim_session::start_dialogue( const protocol::actor_handle actor,
        const std::int64_t preferred_npc_id )
{
    sync();
    dispatch_result out;
    Character *speaker = resolve_live_character( actor );
    if( !speaker ) {
        out.status = core::status::failure( core::status_code::not_found,
                                            "Dialogue actor not found or dead" );
        return out;
    }
    std::string err;
    std::optional<protocol::dialogue_view_model> dlg =
        shared_live_dialogue_sessions().start_dialogue_nearest( *speaker, preferred_npc_id, err );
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

sim::zeus_exec_result live_sim_session::submit_zeus( const protocol::zeus_command_envelope &cmd )
{
    sync();
    live_zeus_adapter &adapter = shared_live_zeus_adapter();
    return core_.submit_zeus( cmd, adapter, &adapter );
}

core::status live_sim_session::inspect_target( const protocol::world_target &target,
        protocol::inspect_snapshot &out_snapshot )
{
    sync();
    return core_.inspect_target( shared_live_zeus_adapter(), target, out_snapshot );
}

protocol::world_view_snapshot live_sim_session::capture_world_view( const int radius )
{
    sync();
    return core_.snapshot_world_view(
    []( const sim::player_control_modes & ctrl, const int r ) {
        return shared_live_zeus_adapter().capture_world_view( ctrl, r );
    },
    radius );
}

step_turns_result live_sim_session::step_turns( const int turns, const bool process_activities )
{
    sync();
    step_turns_result res;
    if( g == nullptr ) {
        res.status = core::status::failure( core::status_code::precondition_failed,
                                            "Game instance unavailable" );
        return res;
    }
    const int clamped_turns = std::clamp( turns, 1, 100 );
    res.turn_before = static_cast<int>( world_.current_turn() );
    res.status = core::status::success();

    for( int i = 0; i < clamped_turns; ++i ) {
        const core::status step_st = core_.step_if_ready( [process_activities, &res]() -> core::status {
            res.game_over = g->step_headless_turn( process_activities );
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

live_sim_session &shared_live_sim_session()
{
    static live_sim_session session;
    return session;
}

} // namespace ccb::session
