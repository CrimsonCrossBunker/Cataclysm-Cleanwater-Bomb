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
#include "domains/character/char_mutations_ops.h"

namespace cata::lua_platform::mutations_detail
{
namespace
{
struct state_options {
    std::size_t offset = 0;
    int limit = default_state_limit;
    bool include_hidden = true;
    bool include_enchantment = true;
};

state_options read_state_options(
    const sol::optional<sol::table> &requested )
{
    state_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.mutations.list option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "offset" || key == "limit" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.mutations.list pagination options must be integers" );
            }
            const lua_Integer number = value.as<lua_Integer>();
            if( number < 0 ) {
                throw std::invalid_argument(
                    "services.mutations.list pagination options cannot be negative" );
            }
            if( key == "offset" ) {
                result.offset = static_cast<std::size_t>(
                                    std::min<lua_Integer>(
                                        number,
                                        maximum_definition_offset ) );
            } else {
                result.limit = static_cast<int>(
                                   std::min<lua_Integer>(
                                       number,
                                       maximum_state_limit ) );
            }
        } else if( key == "include_hidden" ||
                   key == "include_enchantment" ) {
            if( value.get_type() != sol::type::boolean ) {
                throw std::invalid_argument(
                    "services.mutations.list filter options must be booleans" );
            }
            if( key == "include_hidden" ) {
                result.include_hidden = value.as<bool>();
            } else {
                result.include_enchantment = value.as<bool>();
            }
        } else {
            throw std::invalid_argument(
                "services.mutations.list received unknown option '" +
                key + "'" );
        }
    }
    return result;
}


mut_count_type mutation_count_type(
    const sol::optional<std::string> &requested,
    const std::string &api_name )
{
    const std::string value = requested.value_or( "ALL" );
    if( value == "POSITIVE" ) {
        return mut_count_type::POSITIVE;
    }
    if( value == "NEGATIVE" ) {
        return mut_count_type::NEGATIVE;
    }
    if( value == "ALL" ) {
        return mut_count_type::ALL;
    }
    throw std::invalid_argument(
        api_name + " type must be POSITIVE, NEGATIVE, or ALL" );
}

} // namespace

std::string mutation_variant_id(
    const Character &character, const trait_id &id,
    const bool include_enchantment )
{
    const std::vector<trait_and_var> mutations =
        ccb::domains::character::get_mutations_variants( character,
                true, !include_enchantment );
    const auto found = std::find_if(
                           mutations.begin(), mutations.end(),
    [&id]( const trait_and_var & entry ) {
        return entry.trait == id;
    } );
    return found == mutations.end() ?
           std::string() : found->variant;
}

mutation_state_snapshot capture_state(
    const Character &character, const trait_id &id,
    const std::string &variant )
{
    const mutation_branch &definition = id.obj();
    return {
        id.str(),
        definition.name( variant ),
        character.mutation_desc( id ),
        variant,
        character.has_trait( id ),
        ccb::domains::character::has_permanent_trait( character,  id ),
        character.has_base_trait( id ),
        definition.activated,
        character.has_active_mutation( id ),
        definition.activated &&ccb::domains::character::can_power_mutation( character,  id ),
        ccb::domains::character::get_cost_timer( character,  id )
    };
}

sol::table snapshot_state(
    sol::state_view lua, const mutation_state_snapshot &state )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "mutation", state.id );
    result["name"] = state.name;
    result["description"] = state.description;
    result["functioning"] = state.functioning;
    result["permanent"] = state.permanent;
    result["base_trait"] = state.base_trait;
    result["activatable"] = state.activatable;
    result["active"] = state.active;
    result["can_activate"] = state.can_activate;
    result["cost_timer"] =
        script_time_duration::from_native(
            state.cost_timer );
    if( state.variant.empty() ) {
        result["variant"] = sol::nil;
    } else {
        result["variant"] = state.variant;
    }
    return result;
}

sol::table list_states(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const state_options options =
        read_state_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::vector<trait_and_var> mutations =
        ccb::domains::character::get_mutations_variants( *character,
                options.include_hidden,
                !options.include_enchantment );
    std::sort(
        mutations.begin(), mutations.end(),
        []( const trait_and_var & lhs,
    const trait_and_var & rhs ) {
        // Stable API identifiers must not depend on the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs.trait.str() <
               rhs.trait.str();
    } );
    const std::size_t offset = std::min(
                                   options.offset,
                                   mutations.size() );
    const std::size_t returned = std::min(
                                     mutations.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    std::vector<mutation_state_snapshot> snapshots;
    snapshots.reserve( returned );
    for( std::size_t index = 0; index < returned; ++index ) {
        const trait_and_var &entry = mutations[offset + index];
        snapshots.push_back( capture_state(
                                 *character, entry.trait,
                                 entry.variant ) );
    }
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_state(
                               state, snapshots[index] );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = mutations.size();
    value["offset"] = offset;
    value["limit"] = options.limit;
    value["returned"] = returned;
    value["has_more"] =
        offset + returned < mutations.size();
    value["include_hidden"] = options.include_hidden;
    value["include_enchantment"] =
        options.include_enchantment;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table has_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.has" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool present = character->has_trait(
                             trait_id( requested_id.value() ) );
    return make_game_value_result(
               state, sol::make_object( state, present ) );
}

sol::table has_id_text_state(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_id_text,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    // Legacy has_trait/has_any_trait build a trait_id from raw str_or_var
    // text and look it up in Character's mutation cache. Preserve that
    // behavior for unknown, long, and control-containing text rather than
    // applying the stricter services.types.id validation contract.
    const bool present = character->has_trait( trait_id( requested_id_text ) );
    return make_game_value_result(
               state, sol::make_object( state, present ) );
}

sol::table category_count(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_category,
    const sol::optional<std::string> &requested_type,
    const sol::optional<bool> &requested_permanent_only,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_category.kind() != "mutation_category" ||
        !requested_category.is_valid() ) {
        throw std::invalid_argument(
            "services.mutations.category_count requires a valid GameId<mutation_category>" );
    }
    const mut_count_type count_type = mutation_count_type(
                                          requested_type,
                                          "services.mutations.category_count" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const mutation_category_id category(
        requested_category.value() );
    const bool permanent_only =
        requested_permanent_only.value_or( false );
    const int count = permanent_only ?
                      ccb::domains::character::get_total_in_category_char_has( *character,
                              category, count_type ) :
                      ccb::domains::character::get_total_in_category( *character,
                              category, count_type );
    return make_game_value_result(
               state, sol::make_object( state, count ) );
}

sol::table is_visible_to(
    sol::this_state lua, const game_handle &observed_handle,
    const game_handle &observer_handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.is_visible_to" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *observed = resolve_exact_character(
                              observed_handle, runtime_generation,
                              world_generation, error );
    if( observed == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *observer = resolve_exact_character(
                              observer_handle, runtime_generation,
                              world_generation, error );
    if( observer == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    const mutation_branch &definition = id.obj();
    const int visibility_cap =
        ccb::domains::character::get_mutation_visibility_cap( *observer,  observed );
    const bool visible = observed->has_trait( id ) &&
                         definition.visibility > 0 &&
                         definition.visibility >= visibility_cap;
    return make_game_value_result(
               state, sol::make_object( state, visible ) );
}

sol::table is_purifiable(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.is_purifiable" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, character->purifiable(
                       trait_id( requested_id.value() ) ) ) );
}

sol::table is_purifiable_id_text(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_id_text,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    // The native condition constructs a trait_id from raw str_or_var text
    // and Character::purifiable returns the null definition's false default
    // for unknown IDs. Preserve that lookup without GameId pre-validation.
    const bool can_be_purified = character->purifiable(
                                     trait_id( requested_id_text ) );
    return make_game_value_result(
               state, sol::make_object( state, can_be_purified ) );
}

sol::table set_purifiable(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const bool purifiable,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.set_purifiable" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    const bool before = character->purifiable( id );
    if( character->has_trait( id ) ) {
        if( purifiable ) {
            character->body_state().my_intrinsic_mutations.erase( id );
        } else {
            character->body_state().my_intrinsic_mutations.insert( id );
        }
    }
    const bool after = character->purifiable( id );
    const bool present = character->has_trait( id );
    const bool changed = before != after;
    sol::table value = state.create_table();
    value["present"] = present;
    value["before"] = before;
    value["after"] = after;
    value["changed"] = changed;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_category(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_category,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_category.kind() != "mutation_category" ||
        !requested_category.is_valid() ) {
        throw std::invalid_argument(
            "services.mutations.remove_category requires a valid "
            "GameId<mutation_category>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const mutation_category_id category(
        requested_category.value() );
    std::vector<trait_id> to_remove;
    for( const trait_id &id : character->get_mutations() ) {
        const std::vector<mutation_category_id> &categories =
            id.obj().category;
        if( std::find(
                categories.begin(), categories.end(), category ) !=
            categories.end() ) {
            to_remove.push_back( id );
        }
    }
    sol::table removed = state.create_table(
                             static_cast<int>( to_remove.size() ), 0 );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    for( std::size_t index = 0; index < to_remove.size(); ++index ) {
        removed[index + 1] = script_game_id(
                                 "mutation", to_remove[index].str() );
        character = resolve_exact_character(
                        handle, runtime_generation,
                        world_generation, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        character->unset_mutation( to_remove[index] );
        character = resolve_exact_character(
                        handle, runtime_generation,
                        world_generation, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
    }
    sol::table value = state.create_table();
    value["category"] = requested_category;
    value["removed"] = std::move( removed );
    value["removed_count"] = to_remove.size();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_type(
    sol::this_state lua, const game_handle &handle,
    const std::string &type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( type.empty() || type.size() > 256 || type.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.mutations.remove_type requires a nonempty, NUL-free type of at most 256 bytes" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    // Snapshot before removal: unset_mutation changes the Character's mutation
    // collection.  Match the native type-removal effect, without purifier downgrades.
    std::vector<trait_id> to_remove;
    for( const trait_id &id : character->get_mutations() ) {
        if( id.obj().types.count( type ) > 0 ) {
            to_remove.push_back( id );
        }
    }
    sol::table removed = state.create_table(
                             static_cast<int>( to_remove.size() ), 0 );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    for( std::size_t index = 0; index < to_remove.size(); ++index ) {
        removed[index + 1] = script_game_id( "mutation", to_remove[index].str() );
        character = resolve_exact_character(
                        handle, runtime_generation,
                        world_generation, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        character->unset_mutation( to_remove[index] );
        character = resolve_exact_character(
                        handle, runtime_generation,
                        world_generation, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
    }
    sol::table value = state.create_table();
    value["type"] = type;
    value["removed"] = std::move( removed );
    value["removed_count"] = to_remove.size();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_id, "services.mutations.get" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id id( requested_id.value() );
    if( !character->has_trait( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "The character does not have a functioning mutation '" +
            id.str() + "'"
        } );
    }
    const std::string variant = mutation_variant_id(
                                    *character, id, true );
    const mutation_state_snapshot snapshot =
        capture_state( *character, id, variant );
    sol::table value = snapshot_state( state, snapshot );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table mutate_state(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<double> &requested_chance,
    const sol::optional<bool> &requested_use_vitamins,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const double raw_chance = requested_chance.value_or( 0.0 );
    if( !std::isfinite( raw_chance ) ||
        std::trunc( raw_chance ) != raw_chance ||
        raw_chance < 0 || raw_chance > maximum_random_mutation_chance ) {
        throw std::invalid_argument(
            "services.mutations.mutate true_random_chance must be within 0..1000000" );
    }
    const int chance = static_cast<int>( raw_chance );
    const bool use_vitamins = requested_use_vitamins.value_or( true );
    const std::vector<trait_and_var> before = mutation_state( *character );
    character->mutate( chance, use_vitamins );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<trait_and_var> after = mutation_state( *character );
    return make_game_value_result(
               state,
               sol::make_object( state,
                                 mutation_operation_result( state, before, after ) ) );
}

sol::table mutate_category_state(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_category,
    const sol::optional<bool> &requested_use_vitamins,
    const sol::optional<bool> &requested_true_random,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const mutation_category_id category = resolve_mutation_category(
            requested_category,
            "services.mutations.mutate_category" );
    const bool use_vitamins = requested_use_vitamins.value_or( true );
    const bool true_random = requested_true_random.value_or( false );
    const std::vector<trait_and_var> before = mutation_state( *character );
    ccb::domains::character::mutate_category( *character,  category, use_vitamins, true_random );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<trait_and_var> after = mutation_state( *character );
    return make_game_value_result(
               state,
               sol::make_object( state,
                                 mutation_operation_result( state, before, after ) ) );
}

sol::table mutate_towards_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_mutation,
    const sol::optional<script_game_id> &requested_category,
    const sol::optional<bool> &requested_use_vitamins,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mutation_id(
        requested_mutation, "services.mutations.mutate_towards" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const mutation_category_id category = resolve_mutation_category(
            requested_category,
            "services.mutations.mutate_towards" );
    const bool use_vitamins = requested_use_vitamins.value_or( true );
    const std::vector<trait_and_var> before = mutation_state( *character );
    const bool accepted = character->mutate_towards(
                              trait_id( requested_mutation.value() ),
                              category, nullptr, use_vitamins );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<trait_and_var> after = mutation_state( *character );
    return make_game_value_result(
               state,
               sol::make_object( state,
                                 mutation_operation_result(
                                     state, before, after, accepted ) ) );
}


} // namespace cata::lua_platform::mutations_detail

#endif // CATA_ENABLE_LUA_PLATFORM
