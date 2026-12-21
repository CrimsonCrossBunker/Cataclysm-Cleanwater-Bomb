#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_crafting.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "activities/player_activity.h"

extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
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

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/items/itype.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/type_id.h"

class temp_crafting_inventory;

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );


#include "scripting/lua_platform/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"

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
    ccb::domains::character::forget_recipe( *character,  &definition );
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
        ccb::domains::character::get_learned_recipes( *character );
    const std::vector<const recipe *> matches =
        recipes_from_cat(
            known,
            crafting_category_id( requested_category.value() ),
            subcategory,
            character->world() ).first;
    for( const recipe *definition : matches ) {
        ccb::domains::character::forget_recipe( *character,  definition );
    }
    sol::table value = state.create_table();
    value["category"] = requested_category;
    value["subcategory"] = subcategory;
    value["removed"] = matches.size();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

struct crafting_api_callbacks {
    std::function<game_handle_runtime()> current_runtime_generation;
    std::function<std::size_t()> world_generation;
    std::function<void()> require_read;
    std::function<void()> require_write;
};

sol::table recipe_list_result(
    sol::this_state lua, const game_handle &character_handle,
    const sol::optional<sol::table> &options,
    const char *api_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t current_world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               current_world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, recipe_page(
                       lua, *character, read_recipe_options(
                           options, api_name ) ) ) );
}

void register_recipe_query_functions(
    sol::table &recipes, const crafting_api_callbacks &cb )
{
    recipes.set_function(
        "limits",
    [cb]( sol::this_state lua ) {
        cb.require_read();
        return recipe_limits( lua );
    } );
    recipes.set_function(
        "list",
        [cb]( sol::this_state lua, const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return recipe_list_result(
                   lua, character_handle, options, "services.recipes.list",
                   cb.current_runtime_generation(), cb.world_generation() );
    } );
    recipes.set_function(
        "all",
        [cb]( sol::this_state lua, const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return recipe_list_result(
                   lua, character_handle, options, "services.recipes.all",
                   cb.current_runtime_generation(), cb.world_generation() );
    } );
    recipes.set_function(
        "by_skill",
        [cb]( sol::this_state lua, const script_game_id & skill,
              const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        require_id( skill, "skill", "services.recipes.by_skill" );
        recipe_options parsed = read_recipe_options(
                                    options, "services.recipes.by_skill" );
        parsed.skill = skill;
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   cb.current_runtime_generation(),
                                   cb.world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, recipe_page( lua, *character, parsed ) ) );
    } );
    recipes.set_function(
        "by_flag",
        [cb]( sol::this_state lua, const std::string & flag,
              const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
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
                                   cb.current_runtime_generation(),
                                   cb.world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, recipe_page( lua, *character, parsed ) ) );
    } );
    recipes.set_function(
        "get",
        [cb]( sol::this_state lua, const game_handle & character_handle,
              const script_game_id & id,
    const sol::optional<int> &batch ) {
        cb.require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   cb.current_runtime_generation(),
                                   cb.world_generation(), error );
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
        [cb]( const script_game_id & id,
    const std::string & flag ) {
        cb.require_read();
        require_id( id, "recipe", "services.recipes.has_flag" );
        if( flag.empty() ||
            flag.size() > maximum_filter_bytes ||
            flag.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.recipes.has_flag flag must contain "
                "1 to 128 non-NUL bytes" );
        }
        return recipe_id( id.value() )->has_flag( flag );
    } );
}

void register_recipe_knowledge_functions(
    sol::table &recipes, const crafting_api_callbacks &cb )
{
    recipes.set_function(
        "knows",
        [cb]( sol::this_state lua, const game_handle & character,
    const script_game_id & id ) {
        cb.require_read();
        return recipe_known_result(
                   lua, character, id,
                   cb.current_runtime_generation(),
                   cb.world_generation() );
    } );
    recipes.set_function(
        "learn",
        [cb]( sol::this_state lua, const game_handle & character,
              const script_game_id & id,
    const sol::optional<bool> &override_never_learn ) {
        cb.require_write();
        return learn_recipe_result(
                   lua, character, id,
                   override_never_learn.value_or( false ),
                   cb.current_runtime_generation(),
                   cb.world_generation() );
    } );
    recipes.set_function(
        "forget",
        [cb]( sol::this_state lua, const game_handle & character,
    const script_game_id & id ) {
        cb.require_write();
        return forget_recipe_result(
                   lua, character, id,
                   cb.current_runtime_generation(),
                   cb.world_generation() );
    } );
    recipes.set_function(
        "forget_category",
        [cb]( sol::this_state lua, const game_handle & character,
              const script_game_id & category,
    const sol::optional<std::string> &subcategory ) {
        cb.require_write();
        return forget_recipe_category_result(
                   lua, character, category, subcategory,
                   cb.current_runtime_generation(),
                   cb.world_generation() );
    } );
}

sol::table start_crafting_result(
    const crafting_api_callbacks &cb,
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &id,
    const sol::optional<std::int64_t> &requested_batch,
    const sol::optional<bool> &continue_while_possible )
{
    cb.require_write();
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
                               cb.current_runtime_generation(),
                               cb.world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( lua_state, *error );
    }
    if( character->script_actor_kind() != "avatar" ) {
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
        ccb::domains::character::make_all_craft( *character,  native_id, static_cast<int>( batch ),
                                   std::nullopt );
    } else {
        ccb::domains::character::make_craft( *character,  native_id, static_cast<int>( batch ) );
    }

    character = resolve_exact_character(
                    character_handle, cb.current_runtime_generation(),
                    cb.world_generation(), error );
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
}

void register_requirement_functions(
    sol::table &requirements, const crafting_api_callbacks &cb )
{
    requirements.set_function(
        "limits",
    [cb]( sol::this_state lua ) {
        cb.require_read();
        return requirement_limits( lua );
    } );
    requirements.set_function(
        "list",
        [cb]( sol::this_state lua, const game_handle & character_handle,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   cb.current_runtime_generation(),
                                   cb.world_generation(), error );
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
        [cb]( sol::this_state lua, const game_handle & character_handle,
              const std::string & id,
    const sol::optional<int> &batch ) {
        cb.require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   cb.current_runtime_generation(),
                                   cb.world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, get_requirement(
                       lua, id, batch.value_or( 1 ), *character ) );
    } );
    requirements.set_function(
        "for_recipe",
        [cb]( sol::this_state lua, const game_handle & character_handle,
              const script_game_id & id,
    const sol::optional<int> &batch ) {
        cb.require_read();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   cb.current_runtime_generation(),
                                   cb.world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, requirements_for_recipe(
                           lua, id, batch.value_or( 1 ), *character ) ) );
    } );
}

} // namespace

void install_crafting_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    const crafting_api_callbacks cb{
        current_runtime_generation, world_generation,
        require_read, require_write
    };
    sol::state_view state( services.lua_state() );
    sol::table recipes = state.create_table();
    register_recipe_query_functions( recipes, cb );
    register_recipe_knowledge_functions( recipes, cb );
    services["recipes"] = std::move( recipes );

    sol::table crafting = state.create_table();
    crafting.set_function(
        "start",
        [cb]( sol::this_state lua, const game_handle & character_handle,
              const script_game_id & id,
              const sol::optional<std::int64_t> &requested_batch,
    const sol::optional<bool> &continue_while_possible ) {
        return start_crafting_result(
                   cb, lua, character_handle, id, requested_batch,
                   continue_while_possible );
    } );
    services["crafting"] = std::move( crafting );

    sol::table requirements = state.create_table();
    register_requirement_functions( requirements, cb );
    services["requirements"] = std::move( requirements );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
