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

#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/global_vars.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_type.h"

#include "scripting/lua_platform/variables/variables_internal.h"

namespace cata::lua_platform
{

using namespace variables_detail;

namespace
{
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
            sol::this_state lua_state, const game_handle & handle,
    const std::string & key ) {
        require_read();
        return get_variable(
                   lua_state, handle, key,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    variables.set_function(
        "get_string",
        [current_runtime_generation, current_world_generation,
                                     require_read]( sol::this_state lua_state, const game_handle & handle,
    const std::string & key ) {
        require_read();
        return get_variable_string(
                   lua_state, handle, key,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    variables.set_function(
        "get_number",
        [current_runtime_generation, current_world_generation,
                                     require_read]( sol::this_state lua_state, const game_handle & handle,
    const std::string & key, const sol::optional<sol::table> &options ) {
        require_read();
        const bool strict = read_variable_number_strict( options );
        return get_variable_number(
                   lua_state, handle, key,
                   current_runtime_generation(),
                   current_world_generation(), strict );
    } );
    variables.set_function(
        "get_tripoint",
        [current_runtime_generation, current_world_generation,
                                     require_read]( sol::this_state lua_state, const game_handle & handle,
    const std::string & key ) {
        require_read();
        return get_variable_tripoint( lua_state, handle, key,
                                      current_runtime_generation(), current_world_generation() );
    } );
    variables.set_function(
        "resolve",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const sol::optional<sol::table> &context,
            const sol::optional<game_handle> &actor, const std::string & scope,
    const std::string & key, const sol::optional<sol::table> &participants ) {
        require_read();
        return resolve_variable( lua_state, context, actor, scope, key,
                                 current_runtime_generation(),
                                 current_world_generation(), participants );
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
            sol::this_state lua_state, const sol::optional<game_handle> &source_owner,
            const std::string & source_key, const sol::optional<game_handle> &target_owner,
    const std::string & target_key ) {
        require_read();
        require_write();
        require_active_callback( has_active_callback, "services.variables.copy" );
        return copy_variable( lua_state, source_owner, source_key, target_owner, target_key,
                              current_runtime_generation(), current_world_generation() );
    } );
    variables.set_function(
        "set",
        [current_runtime_generation, current_world_generation,
                                     require_write, has_active_callback](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & key, const sol::object & value,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.variables.set" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        return set_variable(
                   lua_state, handle, key, value,
                   current_runtime_generation(),
                   current_world_generation(), mutation_options.include_before );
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
            sol::this_state lua_state, const game_handle & handle,
    const std::string & key, const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.variables.remove" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        return remove_variable(
                   lua_state, handle, key,
                   current_runtime_generation(),
                   current_world_generation(), mutation_options.include_before );
    } );
    variables.set_function(
        "set_resolved",
        [current_runtime_generation, current_world_generation,
                                     require_write, has_active_callback](
            sol::this_state lua_state, const sol::optional<sol::table> &context,
            const sol::optional<game_handle> &actor, const std::string & scope,
            const std::string & key, const sol::object & value,
            const sol::object & requested_participants,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback( has_active_callback, "services.variables.set_resolved" );
        const sol::optional<sol::table> participants = read_optional_table(
                    requested_participants, "services.variables.set_resolved participants" );
        const variable_mutation_options mutation_options =
            read_variable_mutation_options( options );
        return set_resolved_variable(
                   lua_state, context, actor, scope, key, value,
                   current_runtime_generation(), current_world_generation(), participants,
                   mutation_options.include_before );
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
