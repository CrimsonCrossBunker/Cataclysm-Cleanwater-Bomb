#include "sim/session/sim_session.h"

#include <algorithm>
#include <type_traits>
#include <utility>
#include <variant>

namespace ccb::sim
{

namespace
{

protocol::world_event make_zeus_event( const protocol::zeus_command_envelope &cmd,
                                       const zeus_exec_result &res )
{
    protocol::world_event ev;
    ev.seq = cmd.sequence;
    ev.magnitude = static_cast<int>( res.affected );
    std::visit( [&ev, &res]( const auto & payload ) {
        using payload_t = std::decay_t<decltype( payload )>;
        if constexpr( std::is_same_v<payload_t, protocol::spawn_entity_cmd> ) {
            ev.kind = protocol::world_event_kind::vfx_triggered;
            ev.to_pos = payload.position;
            if( !res.spawned.empty() ) {
                ev.target = res.spawned.front();
            }
            ev.tag = "spawn_entity";
            ev.text = payload.type_id;
        } else if constexpr( std::is_same_v<payload_t, protocol::delete_entity_cmd> ) {
            ev.kind = protocol::world_event_kind::entity_died;
            ev.target = payload.target;
            ev.tag = "delete_entity";
        } else if constexpr( std::is_same_v<payload_t, protocol::teleport_entity_cmd> ) {
            ev.kind = protocol::world_event_kind::entity_moved;
            ev.target = payload.target;
            ev.to_pos = payload.destination;
            ev.tag = "teleport_entity";
        } else if constexpr( std::is_same_v<payload_t, protocol::set_terrain_brush_cmd> ) {
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.from_pos = payload.min_corner;
            ev.to_pos = payload.max_corner;
            ev.tag = "set_terrain_brush";
            ev.text = payload.terrain_id.empty() ? payload.furniture_id : payload.terrain_id;
        } else if constexpr( std::is_same_v<payload_t, protocol::stamp_blueprint_cmd> ) {
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.to_pos = payload.origin;
            ev.tag = "stamp_blueprint";
        } else if constexpr( std::is_same_v<payload_t, protocol::export_blueprint_cmd> ) {
            ev.kind = protocol::world_event_kind::vfx_triggered;
            ev.from_pos = payload.min_corner;
            ev.to_pos = payload.max_corner;
            ev.tag = "export_blueprint";
            ev.text = payload.blueprint_id;
        } else if constexpr( std::is_same_v<payload_t, protocol::set_ai_order_cmd> ) {
            ev.kind = protocol::world_event_kind::controller_changed;
            ev.target = payload.target;
            ev.to_pos = payload.destination;
            ev.tag = "set_ai_order";
        } else if constexpr( std::is_same_v<payload_t, protocol::edit_property_cmd> ) {
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.target = payload.target;
            ev.tag = "edit_property";
            ev.text = payload.key;
        } else if constexpr( std::is_same_v<payload_t, protocol::set_environment_cmd> ) {
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.tag = "set_environment";
            ev.text = payload.weather_id;
        } else if constexpr( std::is_same_v<payload_t, protocol::undo_edit_cmd> ) {
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.tag = "undo_edit";
        } else if constexpr( std::is_same_v<payload_t, protocol::redo_edit_cmd> ) {
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.tag = "redo_edit";
        }
    }, cmd.payload );
    return ev;
}

} // namespace

sim_session::sim_session( const std::size_t max_event_buffer,
                          const std::size_t max_undo_depth,
                          const std::size_t max_recent_messages )
    : max_event_buffer_( std::max<std::size_t>( 1, max_event_buffer ) ),
      max_undo_depth_( max_undo_depth ),
      max_recent_messages_( max_recent_messages ),
      executor_( max_undo_depth )
{
}

void sim_session::reset()
{
    controller_ = session_controller{};
    executor_ = zeus_executor( max_undo_depth_ );
    events_.clear();
    inventory_view_.reset();
    crafting_view_.reset();
    dialogue_view_.reset();
    recent_messages_.clear();
    next_event_seq_ = 1;
}

void sim_session::bind_primary_actor( const protocol::actor_handle primary )
{
    controller_.bind_primary_actor( primary );
}

core::status sim_session::submit_control( const protocol::control_command_envelope &cmd,
        const sim_world_iface &world )
{
    const core::status st = controller_.apply( cmd, world );
    if( st.ok() ) {
        protocol::world_event ev;
        ev.seq = cmd.sequence;
        ev.kind = protocol::world_event_kind::controller_changed;
        if( controller_.state().attached_actor().is_valid() ) {
            ev.actor = controller_.state().attached_actor();
        }
        ev.to_pos = controller_.effective_view_center( world );
        ev.tag = controller_.state().mode() == protocol::controller_mode::zeus_observer
                 ? "zeus_observer"
                 : "attached_actor";
        push_event( std::move( ev ) );
    }
    return st;
}

core::status sim_session::restore_primary( const std::uint64_t seq,
        const protocol::command_authority auth,
        const sim_world_iface &world )
{
    const core::status st = controller_.restore_primary( seq, auth, world );
    if( st.ok() ) {
        protocol::world_event ev;
        ev.seq = seq;
        ev.kind = protocol::world_event_kind::controller_changed;
        if( controller_.primary_actor().is_valid() ) {
            ev.actor = controller_.primary_actor();
        }
        ev.to_pos = controller_.effective_view_center( world );
        ev.tag = "restore_primary";
        push_event( std::move( ev ) );
    }
    return st;
}

core::status sim_session::submit_play( const protocol::play_command_envelope &cmd,
                                       const play_dispatch_fn &dispatcher )
{
    if( !dispatcher ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "Play dispatcher is not bound" );
    }

    std::vector<protocol::world_event> emitted;
    std::optional<protocol::crafting_view_model> crafting;
    std::optional<protocol::dialogue_view_model> dialogue;
    std::string error;

    const bool ok = dispatcher( cmd, controller_.prompts(), emitted, crafting, dialogue, error );
    for( protocol::world_event &ev : emitted ) {
        push_event( std::move( ev ) );
    }

    if( !ok ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      error.empty() ? "Play command dispatch failed" : std::move( error ) );
    }

    if( crafting.has_value() ) {
        crafting_view_ = std::move( crafting );
    }
    if( dialogue.has_value() ) {
        dialogue_view_ = std::move( dialogue );
    }
    return core::status::success();
}

zeus_exec_result sim_session::submit_zeus( const protocol::zeus_command_envelope &cmd,
        zeus_world_iface &world,
        inspect_target_iface *inspect_backend )
{
    zeus_exec_result res = executor_.execute( cmd, world, inspect_backend );
    if( res.status.ok() ) {
        push_event( make_zeus_event( cmd, res ) );
    }
    return res;
}

core::status sim_session::inspect_target( const inspect_target_iface &backend,
        const protocol::world_target &target,
        protocol::inspect_snapshot &out_snapshot ) const
{
    return inspector_.read_snapshot( backend, target, out_snapshot );
}

bool sim_session::resolve_prompt( const protocol::prompt_response &resp )
{
    return controller_.prompts().resolve( resp ).ok();
}

void sim_session::push_event( protocol::world_event ev )
{
    if( ev.seq == 0 ) {
        ev.seq = next_event_seq_++;
    } else if( ev.seq >= next_event_seq_ ) {
        next_event_seq_ = ev.seq + 1;
    }

    while( events_.size() >= max_event_buffer_ ) {
        events_.erase( events_.begin() );
    }
    events_.push_back( std::move( ev ) );
}

std::vector<protocol::world_event> sim_session::drain_events()
{
    std::vector<protocol::world_event> drained;
    drained.swap( events_ );
    return drained;
}

void sim_session::push_message( std::string msg )
{
    if( msg.empty() || max_recent_messages_ == 0 ) {
        return;
    }
    while( recent_messages_.size() >= max_recent_messages_ ) {
        recent_messages_.erase( recent_messages_.begin() );
    }
    recent_messages_.push_back( std::move( msg ) );
}

void sim_session::set_inventory_view( std::optional<protocol::inventory_view_model> view )
{
    inventory_view_ = std::move( view );
}

void sim_session::set_crafting_view( std::optional<protocol::crafting_view_model> view )
{
    crafting_view_ = std::move( view );
}

void sim_session::set_dialogue_view( std::optional<protocol::dialogue_view_model> view )
{
    dialogue_view_ = std::move( view );
}

protocol::ui_panel_state sim_session::read_ui_state() const
{
    protocol::ui_panel_state state;
    state.pending_prompts = controller_.prompts().pending();
    state.inventory = inventory_view_;
    state.crafting = crafting_view_;
    state.dialogue = dialogue_view_;
    state.recent_messages = recent_messages_;
    return state;
}

core::status sim_session::step_if_ready( const step_turn_fn &stepper )
{
    if( !controller_.prompts().empty() ) {
        return core::status::failure(
                   core::status_code::precondition_failed,
                   "blocked_by_prompt: resolve pending prompts before advancing turn" );
    }
    if( !stepper ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "Turn stepper callback is not bound" );
    }
    return stepper();
}

protocol::world_view_snapshot sim_session::snapshot_world_view(
    const snapshot_world_view_fn &snapshotter, const int radius ) const
{
    if( !snapshotter ) {
        return protocol::world_view_snapshot{};
    }
    return snapshotter( controller_, radius );
}

} // namespace ccb::sim
