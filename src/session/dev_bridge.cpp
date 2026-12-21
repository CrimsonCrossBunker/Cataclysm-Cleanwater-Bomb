#define ASIO_STANDALONE
#include "session/dev_bridge.h"

#include <asio.hpp> // IWYU pragma: keep


#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>


#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "core/arch_layer.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/init.h"
#include "domains/game/sim_world.h"
#include "protocol/command.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/input_enums.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"
#include "session/live_sim_session.h"
#include "sim/prompts/prompt_types.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/game/worldfactory.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"

#include "session/dev_bridge_internal.h"

namespace ccb::internal::dev_bridge_split
{

bridge_state &state()
{
    DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    if( auto ptr = loader.dev_bridge_state_ptr() ) {
        return *ptr;
    }
    auto ptr = std::make_shared<bridge_state>();
    loader.set_dev_bridge_state_ptr( ptr );
    return *ptr;
}

static const char *status_code_name( const ccb::core::status_code code )
{
    switch( code ) {
        case ccb::core::status_code::ok:
            return "ok";
        case ccb::core::status_code::invalid_argument:
            return "invalid_argument";
        case ccb::core::status_code::precondition_failed:
            return "precondition_failed";
        case ccb::core::status_code::unauthorized:
            return "unauthorized";
        case ccb::core::status_code::not_found:
            return "not_found";
        case ccb::core::status_code::unsupported:
            return "unsupported";
    }
    return "unknown";
}

static const char *world_event_kind_name( const ccb::protocol::world_event_kind kind )
{
    switch( kind ) {
        case ccb::protocol::world_event_kind::entity_moved:
            return "entity_moved";
        case ccb::protocol::world_event_kind::melee_strike:
            return "melee_strike";
        case ccb::protocol::world_event_kind::projectile_fired:
            return "projectile_fired";
        case ccb::protocol::world_event_kind::entity_damaged:
            return "entity_damaged";
        case ccb::protocol::world_event_kind::entity_died:
            return "entity_died";
        case ccb::protocol::world_event_kind::tile_changed:
            return "tile_changed";
        case ccb::protocol::world_event_kind::sound_emitted:
            return "sound_emitted";
        case ccb::protocol::world_event_kind::vfx_triggered:
            return "vfx_triggered";
        case ccb::protocol::world_event_kind::prompt_opened:
            return "prompt_opened";
        case ccb::protocol::world_event_kind::controller_changed:
            return "controller_changed";
    }
    return "unknown";
}

ccb::protocol::world_coord resolve_play_coord( const JsonObject &params, const char *sub_key,
        const ccb::protocol::world_coord &base )
{
    if( params.has_object( sub_key ) ) {
        const JsonObject sub = params.get_object( sub_key );
        sub.allow_omitted_members();
        return resolve_target_coord( sub, base );
    }
    return resolve_target_coord( params, base );
}

static void write_world_event( JsonOut &js, const ccb::protocol::world_event &ev )
{
    js.start_object();
    js.member( "seq", ev.seq );
    js.member( "kind", world_event_kind_name( ev.kind ) );
    write_world_coord( js, "from_pos", ev.from_pos );
    write_world_coord( js, "to_pos", ev.to_pos );
    js.member( "magnitude", ev.magnitude );
    js.member( "tag", ev.tag );
    js.member( "text", ev.text );
    js.end_object();
}

static std::optional<ccb::protocol::ChoiceAnswer> resolve_dev_bridge_choice(
    const ccb::protocol::ChoiceSpec &spec )
{
    ccb::sim::prompts::ScriptedPromptCall call;
    call.source = spec.choice_id;
    call.title = spec.choice_id;
    call.message = spec.prompt_fallback;
    call.allow_cancel = spec.allow_cancel;
    switch( spec.kind ) {
        case ccb::protocol::ChoiceKind::confirm:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::confirm_yn;
            break;
        case ccb::protocol::ChoiceKind::select_one:
        case ccb::protocol::ChoiceKind::select_many:
        case ccb::protocol::ChoiceKind::target_coord:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::choose_option;
            for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                call.options.push_back( {
                    static_cast<int>( i ),
                    spec.options[i].id,
                    spec.options[i].label,
                    spec.options[i].enabled
                } );
            }
            break;
        case ccb::protocol::ChoiceKind::integer_input:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::number_input;
            break;
        case ccb::protocol::ChoiceKind::text_input:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::text_input;
            break;
    }
    const ccb::sim::prompts::ScriptedPromptDecision dec =
        dev_bridge_prompt_handler().handle_prompt( call );
    ccb::protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    ans.cancelled = dec.cancelled;
    ans.confirmed = dec.accepted && !dec.cancelled;
    if( !dec.cancelled ) {
        if( dec.selected_retval >= 0 &&
            static_cast<std::size_t>( dec.selected_retval ) < spec.options.size() ) {
            ans.selected_index = dec.selected_retval;
            ans.selected_id = !dec.selected_id.empty()
                              ? dec.selected_id
                              : spec.options[dec.selected_retval].id;
            ans.selected_indices.push_back( dec.selected_retval );
        } else if( !dec.selected_id.empty() ) {
            ans.selected_id = dec.selected_id;
            for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                if( spec.options[i].id == dec.selected_id ) {
                    ans.selected_index = static_cast<int>( i );
                    ans.selected_indices.push_back( static_cast<int>( i ) );
                    break;
                }
            }
        }
        if( spec.kind == ccb::protocol::ChoiceKind::integer_input ) {
            ans.int_value = static_cast<int>( dec.number_value );
        } else if( spec.kind == ccb::protocol::ChoiceKind::text_input ) {
            ans.text_value = dec.text_value;
        } else if( spec.kind == ccb::protocol::ChoiceKind::target_coord &&
                   spec.suggested_target ) {
            ans.target_coord = *spec.suggested_target;
        }
    }
    return ans;
}

static void populate_play_command_payload( const std::string &action, const JsonObject &params,
                                    const ccb::protocol::world_coord &base_pos,
                                    ccb::sim::WorldRuntime *const rt,
                                    ccb::session::live_sim_session &session,
                                    ccb::protocol::play_command_envelope &env,
                                    ccb::session::dispatch_result &res,
                                    bool &handled_directly )
{
    if( action == "move_rel" ) {
        env.payload = ccb::protocol::move_rel_cmd{
            params.get_int( "dx", 0 ),
            params.get_int( "dy", 0 ),
            params.get_int( "dz", 0 )
        };
    } else if( action == "interact_tile" ) {
        env.payload = ccb::protocol::interact_tile_cmd{
            resolve_play_coord( params, "target", base_pos )
        };
    } else if( action == "pickup_items" ) {
        env.payload = ccb::protocol::pickup_items_cmd{
            resolve_play_coord( params, "source", base_pos ),
            params.get_string( "item_id", "" ),
            params.get_int( "count", 1 )
        };
    } else if( action == "drop_item" ) {
        env.payload = ccb::protocol::drop_item_cmd{
            params.get_string( "item_id", "" ),
            params.get_int( "count", 1 )
        };
    } else if( action == "wear_item" ) {
        env.payload = ccb::protocol::wear_item_cmd{
            params.get_string( "item_id", "" ),
            params.get_bool( "wear", true )
        };
    } else if( action == "wield_item" ) {
        env.payload = ccb::protocol::wield_item_cmd{
            params.get_string( "item_id", "" )
        };
    } else if( action == "use_item" ) {
        ccb::protocol::world_target target = std::monostate{};
        if( params.has_object( "target" ) || params.has_member( "x" ) || params.has_member( "y" ) ||
            params.has_member( "z" ) || params.has_member( "dx" ) || params.has_member( "dy" ) ||
            params.has_member( "dz" ) ) {
            target = resolve_play_coord( params, "target", base_pos );
        }
        env.payload = ccb::protocol::use_item_cmd{
            params.get_string( "item_id", "" ),
            target
        };
    } else if( action == "melee_attack" ) {
        env.payload = ccb::protocol::melee_attack_cmd{
            resolve_play_coord( params, "target", base_pos ),
            params.get_string( "technique_id", "" )
        };
    } else if( action == "fire_weapon" ) {
        env.payload = ccb::protocol::fire_weapon_cmd{
            resolve_play_coord( params, "target", base_pos ),
            params.get_int( "burst", 1 )
        };
    } else if( action == "throw_item" ) {
        env.payload = ccb::protocol::throw_item_cmd{
            params.get_string( "item_id", "" ),
            resolve_play_coord( params, "target", base_pos )
        };
    } else if( action == "craft_recipe" ) {
        env.payload = ccb::protocol::craft_recipe_cmd{
            params.get_string( "recipe_id", "" ),
            params.get_int( "batch", 1 )
        };
    } else if( action == "dialogue_reply" ) {
        std::uint64_t session_id = 0;
        if( params.has_member( "session_id" ) ) {
            if( !params.has_int( "session_id" ) ) {
                throw std::runtime_error( "play_command 'session_id' must be an integer" );
            }
            const std::int64_t raw_sid = params.get_int64( "session_id" );
            if( raw_sid < 0 ) {
                throw std::runtime_error( "play_command 'session_id' must be non-negative" );
            }
            session_id = static_cast<std::uint64_t>( raw_sid );
        }
        const int response_index = params.get_int( "response_index", 0 );
        std::int64_t npc_id = 0;
        if( params.has_member( "npc_id" ) ) {
            if( !params.has_int( "npc_id" ) ) {
                throw std::runtime_error( "play_command 'npc_id' must be an integer" );
            }
            npc_id = params.get_int64( "npc_id" );
        }
        if( session_id == 0 ) {
            res = session.start_dialogue( rt, env.actor, npc_id );
            if( !res.status.ok() ) {
                throw std::runtime_error( res.status.message.empty()
                                          ? "Failed to start dialogue"
                                          : res.status.message );
            }
            handled_directly = true;
        } else {
            env.payload = ccb::protocol::dialogue_select_cmd{ session_id, response_index };
        }
    } else {
        throw std::runtime_error( "Unknown play_command action: " + action );
    }
}

static std::string serialize_play_command_result( const std::string &action,
        const ccb::protocol::play_command_envelope &env,
        const ccb::session::dispatch_result &res )
{
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", res.status.ok() );
    js.member( "action", action );
    js.member( "actor_id", env.actor.value );
    js.member( "status_code", status_code_name( res.status.code ) );
    js.member( "message", res.status.message );
    js.member( "prompt_id", res.prompt_id );
    js.member( "events" );
    js.start_array();
    for( const ccb::protocol::world_event &ev : res.events ) {
        write_world_event( js, ev );
    }
    js.end_array();
    if( res.dialogue_view ) {
        js.member( "dialogue" );
        js.start_object();
        js.member( "session_id", res.dialogue_view->session_id );
        js.member( "speaker_name", res.dialogue_view->speaker_name );
        js.member( "body_text", res.dialogue_view->body_text );
        js.member( "responses" );
        js.start_array();
        for( const ccb::protocol::dialogue_response_view &rv : res.dialogue_view->responses ) {
            js.start_object();
            js.member( "index", rv.index );
            js.member( "text", rv.text );
            js.member( "enabled", rv.enabled );
            js.end_object();
        }
        js.end_array();
        js.end_object();
    }
    if( res.crafting_view ) {
        js.member( "crafting" );
        js.start_object();
        js.member( "owner", res.crafting_view->owner.value );
        js.member( "recipe_count", static_cast<int>( res.crafting_view->recipes.size() ) );
        js.end_object();
    }
    js.end_object();
    return os.str();
}

std::string handle_play_command( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "play_command requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "play_command requires non-empty 'action'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::session::live_world_adapter &world = session.world();
    const ccb::sim::player_control_modes &ctrl = session.controller();

    ccb::protocol::play_command_envelope env;
    env.sequence = ctrl.last_sequence() + 1;
    env.authority = ccb::protocol::command_authority::dev_mcp;
    if( params.has_member( "actor_id" ) ) {
        if( !params.has_int( "actor_id" ) ) {
            throw std::runtime_error( "play_command 'actor_id' must be an integer" );
        }
        env.actor = ccb::protocol::actor_handle{ params.get_int64( "actor_id" ) };
    } else if( ctrl.attached_actor().is_valid() ) {
        env.actor = ctrl.attached_actor();
    } else {
        env.actor = ctrl.primary_actor();
    }

    const ccb::protocol::world_coord base_pos =
        world.actor_position( env.actor ).value_or( ctrl.effective_view_center( world ) );

    ccb::session::dispatch_result res;
    bool handled_directly = false;
    populate_play_command_payload( action, params, base_pos, rt, session, env, res,
                                     handled_directly );

    if( !handled_directly ) {
        ccb::sim::WorldRuntime &runtime = *rt;
        ccb::sim::CommandDispatcher &dispatcher = runtime.commands();
        res = session.submit_play( env, runtime, dispatcher, resolve_dev_bridge_choice );
    }
    if( !res.status.ok() && res.prompt_id == 0 ) {
        throw std::runtime_error( res.status.message.empty()
                                  ? "play_command failed"
                                  : res.status.message );
    }

    return serialize_play_command_result( action, env, res );
}

} // namespace ccb::internal::dev_bridge_split

namespace dev_bridge
{

using ccb::internal::dev_bridge_split::execute_queued_command;
using ccb::internal::dev_bridge_split::generate_random_token;
using ccb::internal::dev_bridge_split::handle_client_socket;
using ccb::internal::dev_bridge_split::is_loopback_host;
using ccb::internal::dev_bridge_split::json_rpc_error;
using ccb::internal::dev_bridge_split::key_settle_waiter;
using ccb::internal::dev_bridge_split::max_error_buffer;
using ccb::internal::dev_bridge_split::queued_command;
using ccb::internal::dev_bridge_split::resolve_waiter;
using ccb::internal::dev_bridge_split::state;
using ccb::internal::dev_bridge_split::write_info_file;


namespace
{

void schedule_dev_bridge_accept()
{
    if( state().stop_requested.load( std::memory_order_acquire ) || !state().acceptor ||
        !state().io_ctx ) {
        return;
    }
    std::shared_ptr<asio::io_context> ctx = state().io_ctx;
    auto sock = std::make_shared<asio::ip::tcp::socket>( *ctx );
    state().acceptor->async_accept( *sock, [ctx, sock]( const asio::error_code & ec ) {
        if( !ec && !state().stop_requested.load( std::memory_order_acquire ) ) {
            std::thread( [ctx, s = std::move( *sock )]() mutable {
                handle_client_socket( std::move( s ) );
                ( void )ctx;
            } ).detach();
        }
        if( !state().stop_requested.load( std::memory_order_acquire ) ) {
            schedule_dev_bridge_accept();
        }
    } );
}

} // namespace

bool start( const config &cfg, std::string &error )
{
    error.clear();
    if( state().active.load( std::memory_order_acquire ) ) {
        error = "dev_bridge is already running";
        return false;
    }
    if( !is_loopback_host( cfg.bind_host ) ) {
        error = "dev_bridge only allows loopback bind hosts (127.0.0.1, localhost, ::1)";
        return false;
    }
    try {
        const asio::ip::address addr = cfg.bind_host == "::1"
                                       ? asio::ip::address( asio::ip::address_v6::loopback() )
                                       : asio::ip::address( asio::ip::address_v4::loopback() );
        const asio::ip::tcp::endpoint ep( addr, cfg.bind_port );

        state().io_ctx = std::make_shared<asio::io_context>();
        state().acceptor = std::make_unique<asio::ip::tcp::acceptor>( *state().io_ctx );
        state().acceptor->open( ep.protocol() );
        state().acceptor->set_option( asio::ip::tcp::acceptor::reuse_address( true ) );
        state().acceptor->bind( ep );
        state().acceptor->listen();

        state().bind_host = addr.to_string();
        state().bound_port = state().acceptor->local_endpoint().port();
        state().info_path = cfg.info_path;
        state().auth_token = cfg.token.empty() ? generate_random_token() : cfg.token;
        state().suppress_popups.store( cfg.suppress_error_popups, std::memory_order_release );
        state().stop_requested.store( false, std::memory_order_release );

        if( !write_info_file( state().info_path, state().bind_host, state().bound_port,
                              state().auth_token, error ) ) {
            state().acceptor.reset();
            state().io_ctx.reset();
            return false;
        }

        state().active.store( true, std::memory_order_release );
        schedule_dev_bridge_accept();
        state().io_thread = std::thread( []() {
            state().io_ctx->run();
        } );
        return true;
    } catch( const std::exception &err ) {
        error = std::string( "Failed to start dev_bridge: " ) + err.what();
        stop();
        return false;
    }
}

void stop()
{
    const bool was_active = state().active.exchange( false, std::memory_order_acq_rel );
    state().stop_requested.store( true, std::memory_order_release );

    if( state().io_ctx && state().io_thread.joinable() ) {
        asio::post( *state().io_ctx, []() {
            if( state().acceptor ) {
                asio::error_code ec;
                state().acceptor->close( ec );
            }
        } );
        state().io_thread.join();
    } else if( state().acceptor ) {
        asio::error_code ec;
        state().acceptor->close( ec );
    }
    state().acceptor.reset();
    state().io_ctx.reset();

    {
        std::scoped_lock<std::mutex> lock( state().queue_mutex );
        while( !state().command_queue.empty() ) {
            std::shared_ptr<queued_command> cmd = std::move( state().command_queue.front() );
            state().command_queue.pop_front();
            try {
                cmd->response_promise.set_value(
                    json_rpc_error( cmd->rpc_id_json, -32002, "dev_bridge stopped" ) );
            } catch( const std::future_error & ) {
            }
        }
        state().injected_keys.clear();
        for( const std::shared_ptr<key_settle_waiter> &waiter : state().settle_waiters ) {
            resolve_waiter( waiter, false, false );
        }
        state().settle_waiters.clear();
        state().has_pending_commands.store( false, std::memory_order_release );
        state().has_ready_settle_waiters.store( false, std::memory_order_release );
        state().queue_cv.notify_all();
    }
    if( was_active && !state().info_path.empty() ) {
        std::remove( state().info_path.c_str() );
        state().info_path.clear();
    }
}

bool is_active()
{
    return state().active.load( std::memory_order_acquire );
}

bool has_pending_commands()
{
    return is_active() && state().has_pending_commands.load( std::memory_order_acquire );
}

bool has_ready_settle_waiters()
{
    return is_active() && state().has_ready_settle_waiters.load( std::memory_order_acquire );
}

bool suppress_error_popups()
{
    return state().active.load( std::memory_order_acquire ) &&
           state().suppress_popups.load( std::memory_order_acquire );
}

void record_debugmsg( const char *filename, const char *line, const char *funcname,
                      const std::string &text )
{
    if( !is_active() ) {
        return;
    }
    std::scoped_lock<std::mutex> lock( state().error_mutex );
    if( state().errors.size() >= max_error_buffer ) {
        state().errors.pop_front();
    }
    state().errors.push_back( {
        state().next_error_seq++,
        filename != nullptr ? filename : "",
        line != nullptr ? line : "",
        funcname != nullptr ? funcname : "",
        text
    } );
}

void pump_main_thread()
{
    if( !is_active() ) {
        return;
    }
    if( state().pumping_main_thread.exchange( true, std::memory_order_acq_rel ) ) {
        return;
    }
    struct reset_guard {
        ~reset_guard() {
            state().pumping_main_thread.store( false, std::memory_order_release );
        }
    } guard;

    while( true ) {
        std::shared_ptr<queued_command> cmd;
        {
            std::scoped_lock<std::mutex> lock( state().queue_mutex );
            if( state().command_queue.empty() ) {
                state().has_pending_commands.store( false, std::memory_order_release );
                break;
            }
            cmd = std::move( state().command_queue.front() );
            state().command_queue.pop_front();
            state().has_pending_commands.store( !state().command_queue.empty(),
                                                std::memory_order_release );
        }
        execute_queued_command( cmd );
    }

    // Check any expired send_keys waiters while main thread is ticking.
    const auto now = std::chrono::steady_clock::now();
    std::vector<std::shared_ptr<key_settle_waiter>> expired;
    {
        std::scoped_lock<std::mutex> lock( state().queue_mutex );
        auto it = state().settle_waiters.begin();
        while( it != state().settle_waiters.end() ) {
            if( ( *it )->deadline <= now ) {
                expired.push_back( *it );
                it = state().settle_waiters.erase( it );
            } else {
                ++it;
            }
        }
        state().has_ready_settle_waiters.store(
            state().injected_keys.empty() && !state().settle_waiters.empty(),
            std::memory_order_release );
    }
    for( const std::shared_ptr<key_settle_waiter> &w : expired ) {
        resolve_waiter( w, false, true );
    }
}

bool try_pop_injected_key( input_event &out )
{
    std::scoped_lock<std::mutex> lock( state().queue_mutex );
    if( state().injected_keys.empty() ) {
        return false;
    }
    out = std::move( state().injected_keys.front() );
    state().injected_keys.pop_front();
    if( state().injected_keys.empty() && !state().settle_waiters.empty() ) {
        state().has_ready_settle_waiters.store( true, std::memory_order_release );
    }
    return true;
}

void on_wait_poll_boundary()
{
    if( !is_active() ) {
        return;
    }
    std::vector<std::shared_ptr<key_settle_waiter>> ready;
    {
        std::scoped_lock<std::mutex> lock( state().queue_mutex );
        if( state().injected_keys.empty() && !state().settle_waiters.empty() ) {
            ready.swap( state().settle_waiters );
            state().has_ready_settle_waiters.store( false, std::memory_order_release );
        }
    }
    for( const std::shared_ptr<key_settle_waiter> &w : ready ) {
        resolve_waiter( w, true, false );
    }
}

input_event wait_for_headless_input( const int timeout_ms )
{
    const bool infinite = timeout_ms < 0;
    const auto end_time = infinite
                          ? std::chrono::steady_clock::time_point::max()
                          : std::chrono::steady_clock::now() + std::chrono::milliseconds( timeout_ms );
    while( is_active() ) {
        on_wait_poll_boundary();
        pump_main_thread();
        input_event ev;
        if( try_pop_injected_key( ev ) ) {
            return ev;
        }
        std::unique_lock<std::mutex> lock( state().queue_mutex );
        if( !state().command_queue.empty() || !state().injected_keys.empty() || !is_active() ) {
            continue;
        }
        if( infinite ) {
            state().queue_cv.wait_for( lock, std::chrono::milliseconds( 50 ) );
        } else {
            const auto now = std::chrono::steady_clock::now();
            if( now >= end_time ) {
                input_event rval;
                rval.type = timeout_ms > 0 ? input_event_t::timeout : input_event_t::error;
                return rval;
            }
            const auto slice = std::min( end_time - now,
                                         std::chrono::steady_clock::duration( std::chrono::milliseconds( 25 ) ) );
            state().queue_cv.wait_for( lock, slice );
        }
    }
    input_event rval;
    rval.type = timeout_ms > 0 ? input_event_t::timeout : input_event_t::error;
    return rval;
}

void set_in_world( const bool active, ccb::sim::WorldRuntime *const world )
{
    const bool prev = state().in_world.exchange( active, std::memory_order_acq_rel );
    state().world_.store( active ? world : nullptr, std::memory_order_release );
    if( active && world != nullptr ) {
        ccb::session::shared_live_sim_session().bind_runtime( world );
    }
    if( !active || !prev ) {
        ccb::session::shared_live_sim_session().reset();
        if( !active ) {
            ccb::session::shared_live_sim_session().bind_runtime( nullptr );
        }
    }
}

namespace
{

struct DevDebugHookRegistrar {
    DevDebugHookRegistrar() noexcept {
        ccb::domains::systems::register_dev_debug_hooks( &record_debugmsg, &suppress_error_popups );
    }
    ~DevDebugHookRegistrar() noexcept {
        ccb::domains::systems::register_dev_debug_hooks( nullptr, nullptr );
    }
};

DevDebugHookRegistrar dev_debug_hook_registrar;

} // namespace

} // namespace dev_bridge
