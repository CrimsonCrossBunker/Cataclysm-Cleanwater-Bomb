#if CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/calendar.h"
#include "domains/systems/enums.h"
#include <set>

#include "scripting/lua_platform/lua_platform_mutations.h"

extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/character/mutation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

#include "scripting/lua_platform/mutations/mutations_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_mutations_ops.h"

namespace cata::lua_platform
{
using namespace mutations_detail;

namespace
{
const mutation_variant *requested_variant(
    const mutation_branch &definition,
    const sol::optional<std::string> &requested,
    const std::string &api_name )
{
    if( definition.variants.empty() ) {
        if( requested ) {
            throw std::invalid_argument(
                api_name + " received a variant for a mutation without variants" );
        }
        return nullptr;
    }
    if( !requested || requested->empty() ) {
        throw std::invalid_argument(
            api_name + " requires an explicit variant for deterministic mutation changes" );
    }
    const mutation_variant *variant =
        definition.variant( *requested );
    if( variant == nullptr ) {
        throw std::invalid_argument(
            api_name + " received an unknown mutation variant '" +
            *requested + "'" );
    }
    return variant;
}

sol::table replace_conflicting_state(
    sol::this_state lua, const game_handle &handle, const script_game_id &requested_id,
    const sol::optional<std::string> &requested_variant_id,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    require_mutation_id( requested_id, "services.mutations.replace" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( handle, runtime_generation, world_generation,
                           error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    const mutation_variant *variant = id->variant( requested_variant_id.value_or( "" ) );
    const auto existing = character->get_mutations();
    for( const trait_id &other : existing ) {
        if( other == id ) {
            continue;
        }
        for( const std::string &type : other->types ) {
            if( id->types.find( type ) != id->types.end() ) {
                character->unset_mutation( other );
                character = resolve_exact_character(
                                handle, runtime_generation,
                                world_generation, error );
                if( character == nullptr ) {
                    return make_game_error_result( state, *error );
                }
                break;
            }
        }
    }
    character->set_mutation( id, variant );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool present = ccb::domains::character::has_permanent_trait( *character,  id );
    const std::string resulting_variant = mutation_variant_id( *character, id, false );
    sol::table result = state.create_table();
    result["present"] = present;
    result["variant"] = resulting_variant;
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

sol::table grant_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::optional<std::string> &requested_variant_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.grant" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    if( character->has_trait( id ) ||
        ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "already_present",
            "The character already has mutation '" +
            id.str() + "'"
        } );
    }
    const mutation_variant *variant = requested_variant(
                                          id.obj(), requested_variant_id,
                                          "services.mutations.grant" );
    character->set_mutation( id, variant );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "rejected",
            "The engine rejected mutation '" + id.str() + "'"
        } );
    }
    ccb::sim::WorldRuntime *const world =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( world != nullptr && world->events() != nullptr ) {
        ( *world->events() ).send<event_type::gains_mutation>(
            character->getID(), id );
    }
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string variant_id =
        variant == nullptr ? std::string() : variant->id;
    const mutation_state_snapshot snapshot =
        capture_state( *character, id, variant_id );
    sol::table value = snapshot_state( state, snapshot );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table erase_state(
    sol::this_state lua, const game_handle &handle, const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    require_mutation_id( requested_id, "services.mutations.erase" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( handle, runtime_generation, world_generation,
                           error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    const bool existed = ccb::domains::character::has_permanent_trait( *character,  id );
    character->unset_mutation( id );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool present = ccb::domains::character::has_permanent_trait( *character,  id );
    const bool base_trait = character->has_base_trait( id );
    sol::table result = state.create_table();
    result["existed"] = existed;
    result["present"] = present;
    result["base_trait"] = base_trait;
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

sol::table remove_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.remove" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    if( !ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_permanent",
            "The character does not own permanent mutation '" +
            id.str() + "'"
        } );
    }
    const std::string variant =
        mutation_variant_id( *character, id, false );
    const mutation_state_snapshot before_snapshot =
        capture_state( *character, id, variant );
    sol::table before = snapshot_state( state, before_snapshot );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        if( character->has_base_trait( id ) ) {
            character->toggle_trait( id, mutation_variant_id( *character, id, false ) );
        } else {
            ccb::sim::WorldRuntime *const world =
                character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
            if( world != nullptr && world->events() != nullptr ) {
                ( *world->events() ).send<event_type::loses_mutation>(
                    character->getID(), id );
            }
            character = resolve_exact_character(
                            handle, runtime_generation,
                            world_generation, error );
            if( character == nullptr ) {
                return make_game_error_result( state, *error );
            }
            character->unset_mutation( id );
        }
    }
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool present = ccb::domains::character::has_permanent_trait( *character,  id );
    sol::table value = state.create_table();
    value["removed"] = std::move( before );
    value["present"] = present;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table invoke_activation(
    sol::this_state lua, const game_handle &handle, const script_game_id &requested_id,
    const bool active, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id( requested_id, "services.mutations.invoke_activation" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( handle, runtime_generation, world_generation,
                           error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    if( active ) {
        character->activate_mutation( id );
    } else {
        character->deactivate_mutation( id );
    }
    Character *after_character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( after_character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool present = ccb::domains::character::has_permanent_trait( *after_character,  id );
    const bool is_active = after_character->has_active_mutation( id );
    sol::table result = state.create_table();
    result["present"] = present;
    result["active"] = is_active;
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

sol::table set_active_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const bool desired,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool retrigger )
{
    require_mutation_id(
        requested_id, "services.mutations.set_active" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    if( !ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_permanent",
            "Only permanent character mutations can be activated"
        } );
    }
    if( !id->activated ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_activatable",
            "Mutation '" + id.str() + "' is not activatable"
        } );
    }
    const std::string variant =
        mutation_variant_id( *character, id, false );
    const mutation_state_snapshot before_snapshot =
        capture_state( *character, id, variant );
    sol::table before = snapshot_state( state, before_snapshot );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( desired ) {
        if( ccb::domains::character::has_permanent_trait( *character,  id ) &&
            ( retrigger || !character->has_active_mutation( id ) ) ) {
            character->activate_mutation( id );
        }
    } else if( ccb::domains::character::has_permanent_trait( *character,  id ) &&
               ( retrigger || character->has_active_mutation( id ) ) ) {
        character->deactivate_mutation( id );
    }
    Character *after_character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( after_character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool present =
        ccb::domains::character::has_permanent_trait( *after_character,  id );
    const bool active = present &&
                        after_character->has_active_mutation( id );
    std::optional<mutation_state_snapshot> after_snapshot;
    if( present ) {
        after_snapshot = capture_state(
                             *after_character, id,
                             mutation_variant_id(
                                 *after_character, id, false ) );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["requested"] = desired;
    value["accepted"] = active == desired;
    value["present"] = present;
    if( after_snapshot ) {
        value["after"] = snapshot_state( state, *after_snapshot );
    } else {
        value["after"] = sol::nil;
    }
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table set_variant_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const std::string &requested_variant_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.set_variant" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    if( !ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_permanent",
            "Only permanent character mutations can change variants"
        } );
    }
    const mutation_variant *variant = requested_variant(
                                          id.obj(),
                                          sol::optional<std::string>(
                                                  requested_variant_id ),
                                          "services.mutations.set_variant" );
    const std::string before_id =
        mutation_variant_id( *character, id, false );
    const mutation_state_snapshot before_snapshot =
        capture_state( *character, id, before_id );
    sol::table before = snapshot_state( state, before_snapshot );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr || !ccb::domains::character::has_permanent_trait( *character,  id ) ) {
        return character == nullptr ? make_game_error_result( state, *error ) :
        make_game_error_result( state, game_handle_error{
            "not_permanent",
            "The character no longer owns the requested mutation"
        } );
    }
    ccb::domains::character::set_mut_variant( *character,  id, variant );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const mutation_state_snapshot after_snapshot =
        capture_state( *character, id, variant->id );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_state( state, after_snapshot );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

void register_mutation_read_api(
    sol::table &mutations,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    mutations.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    mutations.set_function(
        "definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    mutations.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_states(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "has",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return has_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "has_id_text",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & id_text ) {
        require_read();
        return has_id_text_state(
                   lua_state, handle, id_text,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "category_count",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & category,
            const sol::optional<std::string> &type,
    const sol::optional<bool> &permanent_only ) {
        require_read();
        return category_count(
                   lua_state, handle, category, type, permanent_only,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "is_visible_to",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & observed,
            const game_handle & observer,
    const script_game_id & id ) {
        require_read();
        return is_visible_to(
                   lua_state, observed, observer, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "is_purifiable",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return is_purifiable(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "is_purifiable_id_text",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & id_text ) {
        require_read();
        return is_purifiable_id_text(
                   lua_state, handle, id_text,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return get_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_mutation_grant_and_mutate_api(
    sol::table &mutations,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    mutations.set_function(
        "mutate",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const sol::optional<double> &chance,
    const sol::optional<bool> &use_vitamins ) {
        require_write();
        return mutate_state(
                   lua_state, handle, chance, use_vitamins,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "mutate_category",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const sol::optional<script_game_id> &category,
            const sol::optional<bool> &use_vitamins,
    const sol::optional<bool> &true_random ) {
        require_write();
        return mutate_category_state(
                   lua_state, handle, category, use_vitamins, true_random,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "mutate_towards",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
            const sol::optional<script_game_id> &category,
    const sol::optional<bool> &use_vitamins ) {
        require_write();
        return mutate_towards_state(
                   lua_state, handle, id, category, use_vitamins,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "replace",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle, const script_game_id & id,
    const sol::optional<std::string> &variant ) {
        require_write();
        return replace_conflicting_state( lua_state, handle, id, variant,
                                          current_runtime_generation(), current_world_generation() );
    } );
    mutations.set_function(
        "grant",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const sol::optional<std::string> &variant ) {
        require_write();
        return grant_state(
                   lua_state, handle, id, variant,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "erase",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const script_game_id & id ) {
        require_write();
        return erase_state( lua_state, handle, id,
                            current_runtime_generation(), current_world_generation() );
    } );
    mutations.set_function(
        "remove",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_write();
        return remove_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_mutation_state_api(
    sol::table &mutations,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    mutations.set_function(
        "set_purifiable",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const bool purifiable ) {
        require_write();
        return set_purifiable(
                   lua_state, handle, id, purifiable,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "remove_category",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & category ) {
        require_write();
        return remove_category(
                   lua_state, handle, category,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "remove_type",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & type ) {
        require_write();
        return remove_type(
                   lua_state, handle, type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    mutations.set_function(
        "invoke_activation",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const bool active ) {
        require_write();
        return invoke_activation( lua_state, handle, id, active,
                                  current_runtime_generation(), current_world_generation() );
    } );
    mutations.set_function(
        "set_active",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const bool active, const sol::optional<bool> &retrigger ) {
        require_write();
        return set_active_state(
                   lua_state, handle, id, active,
                   current_runtime_generation(),
                   current_world_generation(), retrigger.value_or( false ) );
    } );
    mutations.set_function(
        "set_variant",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const std::string & variant ) {
        require_write();
        return set_variant_state(
                   lua_state, handle, id, variant,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void install_mutation_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table mutations = lua.create_table();
    register_mutation_read_api(
        mutations, current_runtime_generation, current_world_generation, require_read );
    register_mutation_grant_and_mutate_api(
        mutations, current_runtime_generation, current_world_generation, require_write );
    register_mutation_state_api(
        mutations, current_runtime_generation, current_world_generation, require_write );
    services["mutations"] = std::move( mutations );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
