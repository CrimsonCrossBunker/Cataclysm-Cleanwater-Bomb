#define ASIO_STANDALONE
#include "session/dev_bridge.h"

#include <asio.hpp> // IWYU pragma: keep


#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <type_traits>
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
#include "domains/game/sim_world.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/input_enums.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/world_view.h"
#include "protocol/zeus_commands.h"
#include "session/live_sim_session.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/game/worldfactory.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"

#include "session/dev_bridge_internal.h"

namespace ccb::internal::dev_bridge_split
{

static ccb::protocol::entity_kind parse_entity_kind( const std::string &kind_str )
{
    if( kind_str == "monster" ) {
        return ccb::protocol::entity_kind::monster;
    }
    if( kind_str == "character" || kind_str == "npc" ) {
        return ccb::protocol::entity_kind::character;
    }
    if( kind_str == "item" || kind_str == "item_stack" ) {
        return ccb::protocol::entity_kind::item_stack;
    }
    if( kind_str == "vehicle" ) {
        return ccb::protocol::entity_kind::vehicle;
    }
    if( kind_str == "terrain" ) {
        return ccb::protocol::entity_kind::terrain;
    }
    if( kind_str == "furniture" ) {
        return ccb::protocol::entity_kind::furniture;
    }
    if( kind_str == "field" ) {
        return ccb::protocol::entity_kind::field;
    }
    if( kind_str == "trap" ) {
        return ccb::protocol::entity_kind::trap;
    }
    return ccb::protocol::entity_kind::none;
}

static const char *entity_kind_name( const ccb::protocol::entity_kind kind )
{
    switch( kind ) {
        case ccb::protocol::entity_kind::character:
            return "character";
        case ccb::protocol::entity_kind::monster:
            return "monster";
        case ccb::protocol::entity_kind::vehicle:
            return "vehicle";
        case ccb::protocol::entity_kind::item_stack:
            return "item_stack";
        case ccb::protocol::entity_kind::terrain:
            return "terrain";
        case ccb::protocol::entity_kind::furniture:
            return "furniture";
        case ccb::protocol::entity_kind::field:
            return "field";
        case ccb::protocol::entity_kind::trap:
            return "trap";
        case ccb::protocol::entity_kind::none:
            return "none";
    }
    return "none";
}

static ccb::protocol::command_authority parse_zeus_authority( const std::string &auth )
{
    if( auth.empty() || auth == "zeus_gm" ) {
        return ccb::protocol::command_authority::zeus_gm;
    }
    if( auth == "dev_mcp" ) {
        return ccb::protocol::command_authority::dev_mcp;
    }
    if( auth == "player" ) {
        return ccb::protocol::command_authority::player;
    }
    if( auth == "script_director" ) {
        return ccb::protocol::command_authority::script_director;
    }
    throw std::runtime_error( "Unknown Zeus authority: " + auth );
}

static ccb::protocol::ai_order_kind parse_ai_order_kind( const std::string &order )
{
    if( order.empty() || order == "idle" ) {
        return ccb::protocol::ai_order_kind::idle;
    }
    if( order == "move_to" ) {
        return ccb::protocol::ai_order_kind::move_to;
    }
    if( order == "patrol" ) {
        return ccb::protocol::ai_order_kind::patrol;
    }
    if( order == "guard_area" ) {
        return ccb::protocol::ai_order_kind::guard_area;
    }
    if( order == "attack_target" ) {
        return ccb::protocol::ai_order_kind::attack_target;
    }
    throw std::runtime_error( "Unknown AI order: " + order );
}

static std::uint64_t read_uint64_member( const JsonObject &obj, const char *key )
{
    if( !obj.has_int( key ) ) {
        throw std::runtime_error( std::string( "Expected non-negative integer for '" ) + key + "'" );
    }
    return obj.get_member( key ).get_uint64();
}

static ccb::protocol::world_target parse_target_from_obj( const JsonObject &obj,
        const ccb::protocol::world_coord &base )
{
    std::string tkind = obj.get_string( "target_kind", "" );
    if( tkind.empty() ) {
        tkind = obj.get_string( "kind", "" );
    }
    if( tkind == "tile" || tkind == "coord" || tkind == "world_coord" ) {
        return resolve_target_coord( obj, base );
    }
    if( tkind == "actor" ) {
        const char *id_key = obj.has_member( "id" ) ? "id" : "actor_id";
        if( !obj.has_int( id_key ) ) {
            throw std::runtime_error( "Actor target requires integer 'id'" );
        }
        return ccb::protocol::actor_handle{ obj.get_int64( id_key ) };
    }
    if( tkind == "entity" ) {
        const ccb::protocol::entity_kind ek = parse_entity_kind( obj.get_string( "entity_kind", "" ) );
        if( ek == ccb::protocol::entity_kind::none ) {
            throw std::runtime_error( "Entity target requires valid 'entity_kind'" );
        }
        return ccb::protocol::entity_ref::from_raw( ek, read_uint64_member( obj, "id" ) );
    }
    if( !tkind.empty() ) {
        const ccb::protocol::entity_kind direct_ek = parse_entity_kind( tkind );
        if( direct_ek != ccb::protocol::entity_kind::none && obj.has_int( "id" ) ) {
            return ccb::protocol::entity_ref::from_raw( direct_ek, read_uint64_member( obj, "id" ) );
        }
        throw std::runtime_error( "Unknown target kind: " + tkind );
    }
    if( obj.has_string( "entity_kind" ) && obj.has_int( "id" ) ) {
        const ccb::protocol::entity_kind ek = parse_entity_kind( obj.get_string( "entity_kind", "" ) );
        if( ek == ccb::protocol::entity_kind::none ) {
            throw std::runtime_error( "Entity target requires valid 'entity_kind'" );
        }
        return ccb::protocol::entity_ref::from_raw( ek, read_uint64_member( obj, "id" ) );
    }
    if( obj.has_int( "actor_id" ) ) {
        return ccb::protocol::actor_handle{ obj.get_int64( "actor_id" ) };
    }
    if( obj.has_member( "x" ) || obj.has_member( "y" ) || obj.has_member( "z" ) ||
        obj.has_member( "dx" ) || obj.has_member( "dy" ) || obj.has_member( "dz" ) ) {
        return resolve_target_coord( obj, base );
    }
    return std::monostate{};
}

static ccb::protocol::world_target parse_zeus_target( const JsonObject &params,
        const ccb::protocol::world_coord &base )
{
    if( params.has_object( "target" ) ) {
        const JsonObject sub = params.get_object( "target" );
        sub.allow_omitted_members();
        return parse_target_from_obj( sub, base );
    }
    return parse_target_from_obj( params, base );
}

static ccb::protocol::world_coord parse_corner_coord( const JsonObject &params, const char *obj_key,
        const char *x_key, const char *y_key, const char *z_key,
        const ccb::protocol::world_coord &fallback )
{
    if( params.has_object( obj_key ) ) {
        const JsonObject sub = params.get_object( obj_key );
        sub.allow_omitted_members();
        return resolve_target_coord( sub, fallback );
    }
    if( params.has_member( x_key ) || params.has_member( y_key ) || params.has_member( z_key ) ) {
        return ccb::protocol::world_coord{
            params.get_int( x_key, fallback.x ),
            params.get_int( y_key, fallback.y ),
            params.get_int( z_key, fallback.z )
        };
    }
    return fallback;
}

static void write_property_field( JsonOut &js, const ccb::protocol::property_field &f )
{
    js.start_object();
    js.member( "key", f.key );
    js.member( "label", f.label );
    js.member( "category", f.category );
    std::visit( [&js]( const auto & val ) {
        using T = std::decay_t<decltype( val )>;
        if constexpr( std::is_same_v<T, bool> ) {
            js.member( "type", "bool" );
            js.member( "value", val );
        } else if constexpr( std::is_same_v<T, std::int64_t> ) {
            js.member( "type", "int" );
            js.member( "value", val );
        } else if constexpr( std::is_same_v<T, double> ) {
            js.member( "type", "double" );
            js.member( "value", std::isfinite( val ) ? val : 0.0 );
        } else if constexpr( std::is_same_v<T, std::string> ) {
            js.member( "type", "string" );
            js.member( "value", val );
        } else if constexpr( std::is_same_v<T, ccb::protocol::world_coord> ) {
            js.member( "type", "world_coord" );
            write_world_coord( js, "value", val );
        }
    }, f.value );
    js.member( "read_only", f.read_only );
    js.end_object();
}

std::string handle_zeus_inspect( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "zeus_inspect requires an active in-world game session" );
    }
    const std::string kind = params.get_string( "kind", "" );
    if( kind != "tile" && kind != "entity" && kind != "actor" ) {
        throw std::runtime_error( "zeus_inspect requires 'kind' to be 'tile', 'entity', or 'actor'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::protocol::world_coord base_pos =
        session.controller().effective_view_center( session.world() );

    const ccb::protocol::world_target target = parse_target_from_obj( params, base_pos );
    ccb::protocol::inspect_snapshot snap;
    const ccb::core::status st = session.inspect_target( rt, target, snap );
    if( !st.ok() ) {
        throw std::runtime_error( st.message.empty() ? "zeus_inspect failed" : st.message );
    }

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "type_id", snap.type_id );
    js.member( "display_name", snap.display_name );
    js.member( "fields" );
    js.start_array();
    for( const ccb::protocol::property_field &f : snap.fields ) {
        write_property_field( js, f );
    }
    js.end_array();
    js.end_object();
    return os.str();
}

static void populate_zeus_command_payload( const std::string &action, const JsonObject &params,
        const ccb::protocol::world_coord &base_pos, ccb::protocol::zeus_command_envelope &env )
{
    if( action == "spawn_entity" ) {
        std::string kind_str = params.get_string( "kind", "" );
        if( kind_str.empty() ) {
            kind_str = params.get_string( "entity_kind", "monster" );
        }
        const ccb::protocol::entity_kind ek = parse_entity_kind( kind_str );
        if( ek == ccb::protocol::entity_kind::none ) {
            throw std::runtime_error( "spawn_entity requires valid 'kind'" );
        }
        ccb::protocol::spawn_entity_cmd cmd;
        cmd.kind = ek;
        cmd.type_id = params.get_string( "type_id", "" );
        cmd.position = resolve_play_coord( params, "position", base_pos );
        cmd.count = params.get_int( "count", 1 );
        cmd.radius = params.get_int( "radius", 3 );
        cmd.faction_id = params.get_string( "faction_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "delete_entity" ) {
        ccb::protocol::delete_entity_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.radius = params.get_int( "radius", 0 );
        env.payload = std::move( cmd );
    } else if( action == "teleport_entity" ) {
        ccb::protocol::teleport_entity_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.destination = parse_corner_coord( params, "destination", "dest_x", "dest_y", "dest_z",
                                              resolve_target_coord( params, base_pos ) );
        env.payload = std::move( cmd );
    } else if( action == "set_terrain_brush" ) {
        ccb::protocol::set_terrain_brush_cmd cmd;
        const ccb::protocol::world_coord default_coord = resolve_target_coord( params, base_pos );
        cmd.min_corner = parse_corner_coord( params, "min_corner", "min_x", "min_y", "min_z",
                                             default_coord );
        cmd.max_corner = parse_corner_coord( params, "max_corner", "max_x", "max_y", "max_z",
                                             cmd.min_corner );
        cmd.terrain_id = params.get_string( "terrain_id", "" );
        cmd.furniture_id = params.get_string( "furniture_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "stamp_blueprint" ) {
        ccb::protocol::stamp_blueprint_cmd cmd;
        cmd.origin = resolve_play_coord( params, "origin", base_pos );
        cmd.rotation_steps = params.get_int( "rotation_steps", 0 );
        cmd.lua_source = params.get_string( "lua_source", "" );
        env.payload = std::move( cmd );
    } else if( action == "export_blueprint" ) {
        ccb::protocol::export_blueprint_cmd cmd;
        const ccb::protocol::world_coord default_coord = resolve_target_coord( params, base_pos );
        cmd.min_corner = parse_corner_coord( params, "min_corner", "min_x", "min_y", "min_z",
                                             default_coord );
        cmd.max_corner = parse_corner_coord( params, "max_corner", "max_x", "max_y", "max_z",
                                             cmd.min_corner );
        cmd.blueprint_id = params.get_string( "blueprint_id", "zeus_blueprint" );
        env.payload = std::move( cmd );
    } else if( action == "set_ai_order" ) {
        ccb::protocol::set_ai_order_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.order = parse_ai_order_kind( params.get_string( "order", "idle" ) );
        cmd.destination = parse_corner_coord( params, "destination", "dest_x", "dest_y", "dest_z",
                                              resolve_target_coord( params, base_pos ) );
        cmd.radius = params.get_int( "radius", 6 );
        cmd.faction_id = params.get_string( "faction_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "edit_property" ) {
        ccb::protocol::edit_property_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.key = params.get_string( "key", "" );
        cmd.value_repr = params.get_string( "value_repr", "" );
        env.payload = std::move( cmd );
    } else if( action == "set_environment" ) {
        ccb::protocol::set_environment_cmd cmd;
        if( params.has_member( "turn_delta" ) && !params.has_null( "turn_delta" ) ) {
            if( !params.has_int( "turn_delta" ) ) {
                throw std::runtime_error( "set_environment 'turn_delta' must be an integer" );
            }
            cmd.turn_delta = params.get_int( "turn_delta" );
        }
        cmd.weather_id = params.get_string( "weather_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "undo_edit" ) {
        ccb::protocol::undo_edit_cmd cmd;
        cmd.steps = params.get_int( "steps", 1 );
        env.payload = std::move( cmd );
    } else if( action == "redo_edit" ) {
        ccb::protocol::redo_edit_cmd cmd;
        cmd.steps = params.get_int( "steps", 1 );
        env.payload = std::move( cmd );
    } else {
        throw std::runtime_error( "Unknown zeus_command action: " + action );
    }
}

std::string handle_zeus_command( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "zeus_command requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "zeus_command requires non-empty 'action'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::protocol::world_coord base_pos =
        session.controller().effective_view_center( session.world() );

    ccb::protocol::zeus_command_envelope env;
    env.sequence = ++state().next_zeus_sequence;
    env.authority = parse_zeus_authority( params.get_string( "authority", "zeus_gm" ) );
    populate_zeus_command_payload( action, params, base_pos, env );

    const ccb::sim::zeus_exec_result res = session.submit_zeus( rt, env );

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", res.status.ok() );
    js.member( "error", res.status.message );
    js.member( "affected", static_cast<std::uint64_t>( res.affected ) );
    js.member( "lua_source", res.exported_lua );
    js.member( "spawned" );
    js.start_array();
    for( const ccb::protocol::entity_ref &eh : res.spawned ) {
        js.start_object();
        js.member( "kind", entity_kind_name( eh.kind() ) );
        js.member( "id", eh.raw_id() );
        js.end_object();
    }
    js.end_array();
    js.member( "undo_depth", static_cast<std::uint64_t>( session.executor().undo_depth() ) );
    js.member( "redo_depth", static_cast<std::uint64_t>( session.executor().redo_depth() ) );
    js.end_object();
    return os.str();
}

std::string handle_world_view( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "world_view requires an active in-world game session" );
    }
    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );

    const int radius = std::clamp( params.get_int( "radius", 6 ), 1, 20 );
    const ccb::protocol::world_view_snapshot snap = session.capture_world_view( rt, radius );

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "turn", snap.turn );
    write_world_coord( js, "origin", snap.origin );
    js.member( "radius", snap.radius );
    js.member( "mode",
               snap.mode == ccb::protocol::controller_mode::zeus_observer
               ? "zeus_observer"
               : "attached_actor" );
    js.member( "active_actor", snap.active_actor.value );
    js.member( "tiles" );
    js.start_array();
    for( const ccb::protocol::tile_cell_view &t : snap.tiles ) {
        js.start_object();
        write_world_coord( js, "pos", t.pos );
        js.member( "terrain_id", t.terrain_id );
        js.member( "furniture_id", t.furniture_id );
        js.member( "field_id", t.field_id );
        js.member( "field_intensity", t.field_intensity );
        js.member( "light_level", static_cast<int>( t.light_level ) );
        js.member( "seen", t.seen );
        js.end_object();
    }
    js.end_array();
    js.member( "entities" );
    js.start_array();
    for( const ccb::protocol::dynamic_entity_view &e : snap.entities ) {
        js.start_object();
        js.member( "kind", entity_kind_name( e.handle.kind() ) );
        js.member( "id", e.handle.raw_id() );
        js.member( "type_id", e.type_id );
        js.member( "display_name", e.display_name );
        write_world_coord( js, "pos", e.pos );
        js.member( "hp", e.hp );
        js.member( "hp_max", e.hp_max );
        js.member( "faction_id", e.faction_id );
        js.end_object();
    }
    js.end_array();
    js.end_object();
    return os.str();
}

void execute_queued_command( const std::shared_ptr<queued_command> &cmd )
{
    try {
        const JsonValue jv = json_loader::from_string( cmd->params_json );
        const JsonObject params = jv.get_object();
        params.allow_omitted_members();

        if( cmd->method == "send_keys" ) {
            if( !params.has_array( "keys" ) ) {
                throw std::runtime_error( "send_keys requires array 'keys'" );
            }
            const std::vector<std::string> tokens = params.get_string_array( "keys" );
            const int wait_ms = std::clamp( params.get_int( "wait_ms", 5000 ), 0, 180000 );
            std::deque<input_event> parsed;
            std::string parse_err;
            for( const std::string &tok : tokens ) {
                if( !append_key_token( tok, parsed, parse_err ) ) {
                    throw std::runtime_error( parse_err );
                }
            }
            if( parsed.empty() ) {
                std::ostringstream os;
                JsonOut js( os );
                js.start_object();
                write_status_fields( js );
                js.member( "settled", true );
                js.member( "timed_out", false );
                js.member( "keys_sent", 0 );
                js.end_object();
                cmd->response_promise.set_value( json_rpc_result( cmd->rpc_id_json, os.str() ) );
                return;
            }
            auto waiter = std::make_shared<key_settle_waiter>();
            waiter->rpc_id_json = cmd->rpc_id_json;
            waiter->keys_sent = static_cast<int>( parsed.size() );
            waiter->deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds( wait_ms );
            waiter->response_promise = std::move( cmd->response_promise );
            {
                std::scoped_lock<std::mutex> lock( state().queue_mutex );
                for( input_event &ev : parsed ) {
                    state().injected_keys.push_back( std::move( ev ) );
                }
                state().settle_waiters.push_back( waiter );
                state().has_ready_settle_waiters.store(
                    state().injected_keys.empty() && !state().settle_waiters.empty(),
                    std::memory_order_release );
            }
            return;
        }

        std::string result_json;
        if( cmd->method == "ping" ) {
            result_json = handle_ping();
        } else if( cmd->method == "status" ) {
            result_json = handle_status();
        } else if( cmd->method == "snapshot" ) {
            result_json = handle_snapshot( params );
        } else if( cmd->method == "eval_lua" ) {
            result_json = handle_eval_lua( params );
        } else if( cmd->method == "reload_lua" ) {
            result_json = handle_reload_lua();
        } else if( cmd->method == "drain_errors" ) {
            result_json = handle_drain_errors();
        } else if( cmd->method == "screen_text" ) {
            result_json = handle_screen_text();
        } else if( cmd->method == "screenshot" ) {
            result_json = handle_screenshot( params );
        } else if( cmd->method == "debug_action" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_debug_action( params );
        } else if( cmd->method == "controller" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_controller( params );
        } else if( cmd->method == "play_command" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_play_command( params );
        } else if( cmd->method == "step_turn" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_step_turn( params );
        } else if( cmd->method == "prompt_control" ) {
            result_json = handle_prompt_control( params );
        } else if( cmd->method == "zeus_inspect" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_zeus_inspect( params );
        } else if( cmd->method == "zeus_command" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_zeus_command( params );
        } else if( cmd->method == "world_view" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_world_view( params );
        } else {
            cmd->response_promise.set_value(
                json_rpc_error( cmd->rpc_id_json, -32601, "Unknown method: " + cmd->method ) );
            return;
        }
        cmd->response_promise.set_value( json_rpc_result( cmd->rpc_id_json, result_json ) );
    } catch( const std::exception &err ) {
        try {
            cmd->response_promise.set_value(
                json_rpc_error( cmd->rpc_id_json, -32000, err.what() ) );
        } catch( const std::future_error & ) {
        }
    }
}

static std::string serialize_json_value_or_null( const JsonObject &jo,
        const std::string &member_name )
{
    if( !jo.has_member( member_name ) ) {
        return "null";
    }
    if( jo.has_int( member_name ) ) {
        return std::to_string( jo.get_int( member_name ) );
    }
    if( jo.has_string( member_name ) ) {
        std::ostringstream os;
        JsonOut js( os );
        js.write( jo.get_string( member_name ) );
        return os.str();
    }
    return "null";
}

std::string process_rpc_line( const std::string &line )
{
    std::string id_json = "null";
    try {
        const JsonValue jv = json_loader::from_string( line );
        const JsonObject req = jv.get_object();
        req.allow_omitted_members();
        id_json = serialize_json_value_or_null( req, "id" );

        const std::string token = req.get_string( "token", "" );
        if( token.empty() || token != state().auth_token ) {
            return json_rpc_error( id_json, -32001, "Unauthorized dev_bridge token" );
        }
        const std::string method = req.get_string( "method", "" );
        if( method.empty() ) {
            return json_rpc_error( id_json, -32600, "Missing RPC method" );
        }
        if( method == "ping" ) {
            return json_rpc_result( id_json, handle_ping() );
        }
        std::string params_json = "{}";
        if( req.has_object( "params" ) ) {
            const JsonObject params_obj = req.get_object( "params" );
            params_obj.allow_omitted_members();
            params_json = params_obj.str();
        }

        auto cmd = std::make_shared<queued_command>();
        cmd->method = method;
        cmd->params_json = std::move( params_json );
        cmd->rpc_id_json = id_json;
        std::future<std::string> fut = cmd->response_promise.get_future();

        {
            std::scoped_lock<std::mutex> lock( state().queue_mutex );
            if( state().stop_requested.load( std::memory_order_acquire ) ) {
                return json_rpc_error( id_json, -32002, "dev_bridge shutting down" );
            }
            state().command_queue.push_back( cmd );
            state().has_pending_commands.store( true, std::memory_order_release );
            state().queue_cv.notify_all();
        }

        const auto max_wait = std::chrono::seconds( 195 );
        if( fut.wait_for( max_wait ) != std::future_status::ready ) {
            return json_rpc_error( id_json, -32003, "Timed out waiting for main thread safe point" );
        }
        return fut.get();
    } catch( const std::exception &err ) {
        return json_rpc_error( id_json, -32700, std::string( "Invalid request: " ) + err.what() );
    }
}

} // namespace ccb::internal::dev_bridge_split
