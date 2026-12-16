#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_variables.h"

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/computer/computer.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/talker_furniture.h"
#include "domains/systems/global_vars.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/systems/math_parser_diag_value.h"
#include "sim/world/world_runtime.h"

#include "scripting/lua_platform/variables/variables_internal.h"

namespace cata::lua_platform
{

namespace variables_detail
{

resolved_variable_talker resolve_variable_talker(
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    resolved_variable_talker result;
    if( handle.kind() == game_handle_kind::creature ) {
        const native_handle_result<Creature> creature =
            handle.resolve_creature( runtime_generation, world_generation );
        if( !creature ) {
            result.error = creature.error;
            return result;
        }
        result.value = talker::create( *creature.value );
        return result;
    }
    if( handle.kind() == game_handle_kind::vehicle ) {
        const native_handle_result<vehicle> target =
            handle.resolve_vehicle( runtime_generation, world_generation );
        if( !target ) {
            result.error = target.error;
            return result;
        }
        result.value = talker::create( *target.value );
        return result;
    }
    if( handle.kind() == game_handle_kind::item ) {
        const native_handle_result<item> target =
            handle.resolve_item( runtime_generation, world_generation );
        if( !target ) {
            result.error = target.error;
            return result;
        }
        result.item_value = target.value;
        return result;
    }
    if( handle.kind() == game_handle_kind::computer ) {
        const native_handle_result<computer> target =
            handle.resolve_computer( runtime_generation, world_generation );
        if( !target ) {
            result.error = target.error;
            return result;
        }
        result.value = std::make_unique<talker_furniture>( target.value );
        return result;
    }
    result.error = game_handle_error{
        "wrong_kind",
        "services.variables requires a creature, item, vehicle, or computer GameHandle"
    };
    return result;
}

std::optional<game_handle> try_extract_variable_handle(
    const sol::object &actor, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !actor.valid() || actor.get_type() == sol::type::nil ||
        actor.get_type() == sol::type::none ) {
        return std::nullopt;
    }
    if( actor.is<game_handle>() ) {
        return actor.as<game_handle>();
    }
    if( actor.get_type() != sol::type::table ) {
        return std::nullopt;
    }
    const sol::table tbl = actor.as<sol::table>();
    const sol::object mt_obj = tbl[sol::metatable_key];
    if( mt_obj.valid() && mt_obj.get_type() == sol::type::table ) {
        const sol::object hidden =
            mt_obj.as<sol::table>().raw_get<sol::object>( "__ccb_handle" );
        if( hidden.valid() && hidden.is<game_handle>() ) {
            return hidden.as<game_handle>();
        }
    }
    const sol::optional<std::string> kind = tbl.raw_get<sol::optional<std::string>>( "kind" );
    if( !kind || *kind != "computer" ) {
        return std::nullopt;
    }
    const sol::optional<sol::table> pos_tbl = tbl.raw_get<sol::optional<sol::table>>( "position" );
    ccb::sim::WorldRuntime *const wr = runtime_generation.world_runtime();
    if( !pos_tbl || wr == nullptr || wr->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    const sol::optional<int> x = pos_tbl->raw_get<sol::optional<int>>( "x" );
    const sol::optional<int> y = pos_tbl->raw_get<sol::optional<int>>( "y" );
    const sol::optional<int> z = pos_tbl->raw_get<sol::optional<int>>( "z" );
    if( !x || !y || !z ) {
        return std::nullopt;
    }
    map &here = wr->current_map();
    const tripoint_abs_ms pos( *x, *y, *z );
    computer *const comp = here.computer_at( here.get_bub( pos ) );
    if( comp == nullptr ) {
        return std::nullopt;
    }
    return game_handle::from_computer(
    *comp, { "computer", 0, pos.x(), pos.y(), pos.z(), {} },
    runtime_generation, world_generation );
}

game_handle require_variable_handle(
    const sol::object &actor, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const std::string_view api_name )
{
    if( std::optional<game_handle> extracted =
            try_extract_variable_handle( actor, runtime_generation, world_generation ) ) {
        return *extracted;
    }
    throw std::invalid_argument(
        std::string( api_name ) + " requires a GameHandle or computer talker" );
}

} // namespace variables_detail

using namespace variables_detail;

namespace
{

sol::optional<game_handle> optional_variable_handle(
    const sol::object &actor, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const std::string_view api_name )
{
    if( !actor.valid() || actor.get_type() == sol::type::nil ||
        actor.get_type() == sol::type::none ) {
        return std::nullopt;
    }
    return require_variable_handle( actor, runtime_generation, world_generation, api_name );
}
sol::table get_variable(
    sol::this_state lua, const game_handle &handle,
    const std::string &key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    resolved_variable_talker resolved = resolve_variable_talker(
                                            handle, runtime_generation,
                                            world_generation );
    if( resolved.error ) {
        return make_game_error_result( state, *resolved.error );
    }
    sol::table value = state.create_table();
    const diag_value *stored = resolved_variable_get( resolved, key );
    value["exists"] = stored != nullptr;
    if( stored != nullptr ) {
        value["value"] = native_variable_value_to_lua(
                             state, *stored );
    } else {
        value["value"] = sol::nil;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_variable_string(
    sol::this_state lua, const game_handle &handle,
    const std::string &key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    resolved_variable_talker resolved = resolve_variable_talker(
                                            handle, runtime_generation,
                                            world_generation );
    if( resolved.error ) {
        return make_game_error_result( state, *resolved.error );
    }
    const diag_value *stored = resolved_variable_get( resolved, key );
    sol::table value = state.create_table();
    value["exists"] = stored != nullptr;
    // Match native value_or_var<std::string>::evaluate directly.  This avoids
    // snapshotting unrelated array contents and retains diag_value::str's
    // native conversion and type-mismatch diagnostic.
    value["value"] = stored != nullptr ?
                     sol::make_object( state, stored->str() ) :
                     sol::make_object( state, sol::nil );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_variable_number(
    sol::this_state lua, const game_handle &handle,
    const std::string &key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool strict )
{
    sol::state_view state( lua );
    resolved_variable_talker resolved = resolve_variable_talker(
                                            handle, runtime_generation,
                                            world_generation );
    if( resolved.error ) {
        return make_game_error_result( state, *resolved.error );
    }
    const diag_value *stored = resolved_variable_get( resolved, key );
    // Read the native numeric type without converting unrelated array data.
    // Preserve legacy conversion, presence and diag_value::dbl diagnostics.
    return native_variable_number_read( state, stored, strict );
}

sol::table get_variable_tripoint(
    sol::this_state lua, const game_handle &handle, const std::string &key,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    resolved_variable_talker resolved = resolve_variable_talker(
                                            handle, runtime_generation, world_generation );
    if( resolved.error ) {
        return make_game_error_result( state, *resolved.error );
    }
    return native_variable_tripoint_read( state, resolved_variable_get( resolved, key ) );
}

sol::table remove_variable(
    sol::this_state lua, const game_handle &handle,
    const std::string &key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool include_before )
{
    sol::state_view state( lua );
    resolved_variable_talker resolved = resolve_variable_talker(
                                            handle, runtime_generation,
                                            world_generation );
    if( resolved.error ) {
        return make_game_error_result( state, *resolved.error );
    }
    sol::table value = state.create_table();
    const diag_value *before = resolved_variable_get( resolved, key );
    value["removed"] = before != nullptr;
    if( include_before ) {
        if( before != nullptr ) {
            value["before"] = native_variable_value_to_lua(
                                  state, *before );
        } else {
            value["before"] = sol::nil;
        }
    }
    if( before != nullptr ) {
        resolved_variable_remove( resolved, key );
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void install_actor_variable_reads(
    sol::table &variables,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    variables.set_function(
        "get",
        [current_runtime_generation, current_world_generation,
                                     require_read](
            sol::this_state lua_state, const sol::object & actor,
    const std::string & key ) {
        require_read();
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const game_handle handle = require_variable_handle(
                                       actor, rt, world_gen, "services.variables.get" );
        return get_variable( lua_state, handle, key, rt, world_gen );
    } );
    variables.set_function(
        "get_string",
        [current_runtime_generation, current_world_generation,
                                     require_read]( sol::this_state lua_state, const sol::object & actor,
    const std::string & key ) {
        require_read();
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const game_handle handle = require_variable_handle(
                                       actor, rt, world_gen, "services.variables.get_string" );
        return get_variable_string( lua_state, handle, key, rt, world_gen );
    } );
    variables.set_function(
        "get_number",
        [current_runtime_generation, current_world_generation,
                                     require_read]( sol::this_state lua_state, const sol::object & actor,
    const std::string & key, const sol::optional<sol::table> &options ) {
        require_read();
        const bool strict = read_variable_number_strict( options );
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const game_handle handle = require_variable_handle(
                                       actor, rt, world_gen, "services.variables.get_number" );
        return get_variable_number( lua_state, handle, key, rt, world_gen, strict );
    } );
    variables.set_function(
        "get_tripoint",
        [current_runtime_generation, current_world_generation,
                                     require_read]( sol::this_state lua_state, const sol::object & actor,
    const std::string & key ) {
        require_read();
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const game_handle handle = require_variable_handle(
                                       actor, rt, world_gen, "services.variables.get_tripoint" );
        return get_variable_tripoint( lua_state, handle, key, rt, world_gen );
    } );
    variables.set_function(
        "resolve",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const sol::optional<sol::table> &context,
            const sol::object & actor, const std::string & scope,
    const std::string & key, const sol::optional<sol::table> &participants ) {
        require_read();
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const sol::optional<game_handle> actor_handle = optional_variable_handle(
                    actor, rt, world_gen, "services.variables.resolve" );
        return resolve_variable( lua_state, context, actor_handle, scope, key,
                                 rt, world_gen, participants );
    } );
}

void install_actor_variable_writes(
    sol::table &variables,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback )
{
    variables.set_function(
        "copy",
        [current_runtime_generation, current_world_generation,
                                     require_read, require_write, has_active_callback](
            sol::this_state lua_state, const sol::object & source_owner,
            const std::string & source_key, const sol::object & target_owner,
    const std::string & target_key ) {
        require_read();
        require_write();
        require_active_callback( has_active_callback, "services.variables.copy" );
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const sol::optional<game_handle> src = optional_variable_handle(
                source_owner, rt, world_gen, "services.variables.copy" );
        const sol::optional<game_handle> dst = optional_variable_handle(
                target_owner, rt, world_gen, "services.variables.copy" );
        return copy_variable( lua_state, src, source_key, dst, target_key, rt, world_gen );
    } );
    variables.set_function(
        "set",
        [current_runtime_generation, current_world_generation,
                                     require_write, has_active_callback](
            sol::this_state lua_state, const sol::object & actor,
            const std::string & key, const sol::object & value,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.variables.set" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const game_handle handle = require_variable_handle(
                                       actor, rt, world_gen, "services.variables.set" );
        return set_variable(
                   lua_state, handle, key, value, rt, world_gen,
                   mutation_options.include_before );
    } );
    variables.set_function(
        "set_string_notifying",
        [current_runtime_generation, current_world_generation, require_write, has_active_callback](
    const game_handle & handle, const std::string & key, const std::string & value ) {
        require_write();
        require_active_callback( has_active_callback, "services.variables.set_string_notifying" );
        const auto resolved = handle.resolve_creature( current_runtime_generation(),
                              current_world_generation() );
        if( !resolved || !resolved.value->has_multi_part_anatomy() ) {
            throw std::runtime_error( "services.variables.set_string_notifying requires a live Character" );
        }
        dialogue context( talker::create( *resolved.value ), nullptr );
        dialogue_action::set_actor_value( false, key, std::vector<std::string> { value } )( context );
    } );
    variables.set_function(
        "remove",
        [current_runtime_generation, current_world_generation,
                                     require_write, has_active_callback](
            sol::this_state lua_state, const sol::object & actor,
    const std::string & key, const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.variables.remove" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const game_handle handle = require_variable_handle(
                                       actor, rt, world_gen, "services.variables.remove" );
        return remove_variable(
                   lua_state, handle, key, rt, world_gen, mutation_options.include_before );
    } );
    variables.set_function(
        "set_resolved",
        [current_runtime_generation, current_world_generation,
                                     require_write, has_active_callback](
            sol::this_state lua_state, const sol::optional<sol::table> &context,
            const sol::object & actor, const std::string & scope,
            const std::string & key, const sol::object & value,
            const sol::object & requested_participants,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback( has_active_callback, "services.variables.set_resolved" );
        const sol::optional<sol::table> participants = read_optional_table(
                    requested_participants, "services.variables.set_resolved participants" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        const game_handle_runtime rt = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const sol::optional<game_handle> actor_handle = optional_variable_handle(
                    actor, rt, world_gen, "services.variables.set_resolved" );
        return set_resolved_variable(
                   lua_state, context, actor_handle, scope, key, value,
                   rt, world_gen, participants, mutation_options.include_before );
    } );
}

void install_global_and_context_variables(
    sol::table &variables,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback )
{
    variables.set_function(
        "get_global",
        [current_runtime_generation, require_read](
    sol::this_state lua_state, const std::string & key ) {
        require_read();
        return get_global_variable( lua_state, key, current_runtime_generation() );
    } );
    variables.set_function(
        "get_global_string",
        [current_runtime_generation, require_read](
    sol::this_state lua_state, const std::string & key ) {
        require_read();
        return get_global_variable_string(
                   lua_state, key, current_runtime_generation() );
    } );
    variables.set_function(
        "get_context_string",
        [require_read]( sol::this_state lua_state, const sol::optional<sol::table> &context,
    const std::string & key ) {
        require_read();
        return get_context_variable_string( lua_state, context, key );
    } );
    variables.set_function(
        "get_global_number",
        [current_runtime_generation, require_read](
            sol::this_state lua_state, const std::string & key,
    const sol::optional<sol::table> &options ) {
        require_read();
        const bool strict = read_variable_number_strict( options );
        return get_global_variable_number(
                   lua_state, key, current_runtime_generation(), strict );
    } );
    variables.set_function(
        "get_context_number",
        [require_read]( sol::this_state lua_state, const sol::optional<sol::table> &context,
    const std::string & key, const sol::optional<sol::table> &options ) {
        require_read();
        const bool strict = read_variable_number_strict( options );
        return get_context_variable_number( lua_state, context, key, strict );
    } );
    variables.set_function(
        "get_global_tripoint",
        [current_runtime_generation, require_read](
    sol::this_state lua_state, const std::string & key ) {
        require_read();
        return get_global_variable_tripoint(
                   lua_state, key, current_runtime_generation() );
    } );
    variables.set_function(
        "get_context_tripoint",
        [require_read]( sol::this_state lua_state, const sol::optional<sol::table> &context,
    const std::string & key ) {
        require_read();
        return get_context_variable_tripoint( lua_state, context, key );
    } );
    variables.set_function(
        "set_global",
        [current_runtime_generation, require_write, has_active_callback](
            sol::this_state lua_state,
            const std::string & key, const sol::object & value,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback( has_active_callback, "services.variables.set_global" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        return set_global_variable(
                   lua_state, key, value, current_runtime_generation(),
                   mutation_options.include_before );
    } );
    variables.set_function(
        "remove_global",
        [current_runtime_generation, require_write, has_active_callback](
            sol::this_state lua_state,
    const std::string & key, const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback( has_active_callback, "services.variables.remove_global" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        return remove_global_variable(
                   lua_state, key, current_runtime_generation(),
                   mutation_options.include_before );
    } );
}

} // namespace


void install_variable_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback )
{
    sol::state_view lua( services.lua_state() );

    sol::table variables = lua.create_table();
    install_actor_variable_reads(
        variables, current_runtime_generation, current_world_generation, require_read );
    install_actor_variable_writes(
        variables, current_runtime_generation, current_world_generation,
        require_read, require_write, has_active_callback );
    install_global_and_context_variables(
        variables, current_runtime_generation, require_read, require_write, has_active_callback );
    services["variables"] = std::move( variables );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
