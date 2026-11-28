#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_crafting.h"

#include <calendar.h>
#include <coordinates.h>
#include <crafting.h>
#include <player_activity.h>

extern "C" {
#include <lua.h>
}
#include <translation.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "character.h"
#include "creature.h"
#include "itype.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "scripting/lua_platform/crafting/crafting_category_bridge.h"
#include "type_id.h"

class temp_crafting_inventory;

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );


#include "scripting/lua_platform/crafting/crafting_internal.h"

namespace cata::lua_platform
{
using namespace crafting_detail;

namespace
{
sol::table recipe_known_result(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id(
        requested_id, "recipe", "services.recipes.knows" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const recipe &definition =
        recipe_id( requested_id.value() ).obj();
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   character->knows_recipe( &definition ) ) );
}

sol::table learn_recipe_result(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const bool override_never_learn,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id(
        requested_id, "recipe", "services.recipes.learn" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const recipe &definition =
        recipe_id( requested_id.value() ).obj();
    const bool before =
        character->knows_recipe( &definition );
    character->learn_recipe(
        &definition, override_never_learn );
    const bool after =
        character->knows_recipe( &definition );
    sol::table value = state.create_table();
    value["recipe"] = requested_id;
    value["before"] = before;
    value["after"] = after;
    value["changed"] = before != after;
    value["never_learn"] = definition.never_learn;
    value["overrode_never_learn"] =
        definition.never_learn && override_never_learn;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table forget_recipe_result(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id(
        requested_id, "recipe", "services.recipes.forget" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const recipe &definition =
        recipe_id( requested_id.value() ).obj();
    const bool before =
        character->knows_recipe( &definition );
    character->forget_recipe( &definition );
    sol::table value = state.create_table();
    value["recipe"] = requested_id;
    value["before"] = before;
    value["after"] = false;
    value["changed"] = before;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table forget_recipe_category_result(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_category,
    const sol::optional<std::string> &requested_subcategory,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id(
        requested_category, "crafting_category",
        "services.recipes.forget_category" );
    const std::string subcategory =
        requested_subcategory.value_or( std::string() );
    if( subcategory.size() > 256 ||
        subcategory.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.recipes.forget_category subcategory cannot exceed "
            "256 non-NUL bytes" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const recipe_subset &known =
        character->get_learned_recipes();
    const std::vector<const recipe *> matches =
        recipes_from_category_bridge(
            known,
            crafting_category_id(
                requested_category.value() ),
            subcategory );
    for( const recipe *definition : matches ) {
        character->forget_recipe( definition );
    }
    sol::table value = state.create_table();
    value["category"] = requested_category;
    value["subcategory"] = subcategory;
    value["removed"] = matches.size();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace

void install_crafting_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view state( services.lua_state() );
    sol::table recipes = state.create_table();
    recipes.set_function(
        "limits",
    [require_read]( sol::this_state lua ) {
        require_read();
        return recipe_limits( lua );
    } );
    recipes.set_function(
        "list",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua,
            const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, recipe_page(
                           lua, *character, read_recipe_options(
                               options, "services.recipes.list" ) ) ) );
    } );
    recipes.set_function(
        "all",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua,
            const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, recipe_page(
                           lua, *character, read_recipe_options(
                               options, "services.recipes.all" ) ) ) );
    } );
    recipes.set_function(
        "by_skill",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua, const script_game_id & skill,
            const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        require_id(
            skill, "skill", "services.recipes.by_skill" );
        recipe_options parsed = read_recipe_options(
                                    options, "services.recipes.by_skill" );
        parsed.skill = skill;
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, recipe_page( lua, *character, parsed ) ) );
    } );
    recipes.set_function(
        "by_flag",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua, const std::string & flag,
            const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        if( flag.empty() ||
            flag.size() > maximum_filter_bytes ||
            flag.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.recipes.by_flag flag must contain "
                "1 to 128 non-NUL bytes" );
        }
        recipe_options parsed = read_recipe_options(
                                    options, "services.recipes.by_flag" );
        parsed.flag = flag;
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, recipe_page( lua, *character, parsed ) ) );
    } );
    recipes.set_function(
        "get",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua, const game_handle & character_handle,
            const script_game_id & id,
    const sol::optional<int> &batch ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, get_recipe(
                           lua, id, batch.value_or( 1 ), *character ) ) );
    } );
    recipes.set_function(
        "has_flag",
        [require_read](
            const script_game_id & id,
    const std::string & flag ) {
        require_read();
        require_id(
            id, "recipe", "services.recipes.has_flag" );
        if( flag.empty() ||
            flag.size() > maximum_filter_bytes ||
            flag.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.recipes.has_flag flag must contain "
                "1 to 128 non-NUL bytes" );
        }
        return recipe_id( id.value() )->has_flag( flag );
    } );
    recipes.set_function(
        "knows",
        [require_read, current_runtime_generation,
         world_generation](
            sol::this_state lua,
            const game_handle & character,
    const script_game_id & id ) {
        require_read();
        return recipe_known_result(
                   lua, character, id,
                   current_runtime_generation(),
                   world_generation() );
    } );
    recipes.set_function(
        "learn",
        [require_write, current_runtime_generation,
         world_generation](
            sol::this_state lua,
            const game_handle & character,
            const script_game_id & id,
    const sol::optional<bool> &override_never_learn ) {
        require_write();
        return learn_recipe_result(
                   lua, character, id,
                   override_never_learn.value_or( false ),
                   current_runtime_generation(),
                   world_generation() );
    } );
    recipes.set_function(
        "forget",
        [require_write, current_runtime_generation,
         world_generation](
            sol::this_state lua,
            const game_handle & character,
    const script_game_id & id ) {
        require_write();
        return forget_recipe_result(
                   lua, character, id,
                   current_runtime_generation(),
                   world_generation() );
    } );
    recipes.set_function(
        "forget_category",
        [require_write, current_runtime_generation,
         world_generation](
            sol::this_state lua,
            const game_handle & character,
            const script_game_id & category,
    const sol::optional<std::string> &subcategory ) {
        require_write();
        return forget_recipe_category_result(
                   lua, character, category, subcategory,
                   current_runtime_generation(),
                   world_generation() );
    } );
    services["recipes"] = std::move( recipes );

    sol::table crafting = state.create_table();
    crafting.set_function(
        "start",
        [require_write, current_runtime_generation, world_generation](
            sol::this_state lua, const game_handle & character_handle,
            const script_game_id & id,
            const sol::optional<std::int64_t> &requested_batch,
    const sol::optional<bool> &continue_while_possible ) {
        require_write();
        require_id( id, "recipe", "services.crafting.start" );
        const std::int64_t batch = requested_batch.value_or( 1 );
        if( batch < 1 || batch > maximum_recipe_batch ) {
            throw std::invalid_argument(
                "services.crafting.start batch must be within 1..1000" );
        }

        sol::state_view lua_state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( lua_state, *error );
        }
        if( !character->capabilities().requires_prompts ) {
            return make_game_error_result( lua_state, {
                "wrong_target",
                "services.crafting.start requires the avatar; use the native NPC craft "
                "job for NPCs"
            } );
        }

        const recipe_id native_id( id.value() );
        const recipe &definition = native_id.obj();
        if( !character->has_recipe( &definition ) ) {
            return make_game_error_result( lua_state, {
                "recipe_unavailable",
                "The avatar does not currently have access to this recipe"
            } );
        }

        if( continue_while_possible.value_or( false ) ) {
            character->make_all_craft( native_id, static_cast<int>( batch ),
                                       std::nullopt );
        } else {
            character->make_craft( native_id, static_cast<int>( batch ) );
        }

        character = resolve_exact_character(
                        character_handle, current_runtime_generation(),
                        world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( lua_state, *error );
        }

        const bool craft_activity_active = character->mind().activity &&
                                           ( character->mind().activity.id() == ACT_CRAFT ||
                                             character->mind().activity.id() ==
                                             ACT_CRAFT_WAIT );
        const std::optional<script_game_id> activity = character->mind().activity ?
            std::make_optional( script_game_id(
                                    "activity", character->mind().activity.id().str() ) ) : std::nullopt;
        sol::table value = lua_state.create_table();
        value["recipe"] = id;
        value["batch"] = batch;
        value["continue_while_possible"] =
            continue_while_possible.value_or( false );
        value["craft_activity_active"] = craft_activity_active;
        if( activity ) {
            value["activity"] = *activity;
        } else {
            value["activity"] = sol::nil;
        }
        return make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    services["crafting"] = std::move( crafting );

    sol::table requirements = state.create_table();
    requirements.set_function(
        "limits",
    [require_read]( sol::this_state lua ) {
        require_read();
        return requirement_limits( lua );
    } );
    requirements.set_function(
        "list",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua,
            const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, requirement_page(
                           lua, *character, read_requirement_options(
                               options, "services.requirements.list" ) ) ) );
    } );
    requirements.set_function(
        "get",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua, const game_handle & character_handle,
            const std::string & id,
    const sol::optional<int> &batch ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, get_requirement(
                       lua, id, batch.value_or( 1 ), *character ) );
    } );
    requirements.set_function(
        "for_recipe",
        [require_read, current_runtime_generation, world_generation](
            sol::this_state lua, const game_handle & character_handle,
            const script_game_id & id,
    const sol::optional<int> &batch ) {
        require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, requirements_for_recipe(
                           lua, id, batch.value_or( 1 ), *character ) ) );
    } );
    services["requirements"] = std::move( requirements );

}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
