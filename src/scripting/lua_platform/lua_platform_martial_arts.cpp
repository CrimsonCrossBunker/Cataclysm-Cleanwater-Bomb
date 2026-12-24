#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_martial_arts.h"

#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/character/martialarts.h"
#include "domains/systems/ret_val.h"

static const matype_id style_kicks( "style_kicks" );
static const matype_id style_none( "style_none" );

#include "scripting/lua_platform/martial_arts/martial_arts_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform
{
using namespace martial_arts_detail;

namespace
{
constexpr int default_state_limit = 64;
constexpr int maximum_state_limit = 256;
constexpr int maximum_state_offset = 1000000;

sol::table snapshot_state(
    sol::state_view lua, const Character &character,
    const matype_id &id )
{
    const martialart &definition = id.obj();
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "martial_art", id.str() );
    result["name"] = definition.name.translated();
    result["known"] = character.has_martialart( id );
    result["selected"] =
        character.progression().martial_arts_data->selected_style() == id;
    result["teachable"] = definition.teachable;
    result["strictly_unarmed"] =
        definition.strictly_unarmed;
    result["strictly_melee"] =
        definition.strictly_melee;
    result["allow_all_weapons"] =
        definition.allow_all_weapons;
    result["force_unarmed"] =
        definition.force_unarmed;
    result["keep_hands_free"] =
        character.progression().martial_arts_data->keep_hands_free;
    return result;
}

struct state_list_options {
    int offset = 0;
    int limit = default_state_limit;
    bool teachable_only = false;
};

state_list_options read_state_list_options(
    const sol::optional<sol::table> &requested )
{
    state_list_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.teachable_only = requested->get_or(
                                    "teachable_only",
                                    result.teachable_only );
    }
    if( result.offset < 0 || result.offset > maximum_state_offset ) {
        throw std::invalid_argument(
            "services.martial_arts.list offset "
            "must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.martial_arts.list limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_state_limit );
    return result;
}

sol::table list_states(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const state_list_options options =
        read_state_list_options( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    std::vector<matype_id> styles =
        ccb::domains::character::known_styles( *character,  options.teachable_only );
    std::sort( styles.begin(), styles.end(), matype_id::LexCmp{} );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, styles.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit, styles.size() );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] =
            snapshot_state(
                state, *character, styles[index] );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["offset"] = options.offset;
    value["limit"] = options.limit;
    value["total"] = styles.size();
    value["returned"] = last - first;
    value["has_more"] = last < styles.size();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_style_id(
        requested_id, "services.martial_arts.get" );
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
                   state, snapshot_state(
                       state, *character,
                       matype_id(
                           requested_id.value() ) ) ) );
}

sol::table get_current_state(
    sol::this_state lua, const game_handle &handle,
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
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_state(
                       state, *character,
                       character->progression().martial_arts_data->
                       selected_style() ) ) );
}

sol::table learn_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_style_id(
        requested_id, "services.martial_arts.learn" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const matype_id id( requested_id.value() );
    const bool known_before =
        character->has_martialart( id );
    sol::table before =
        snapshot_state( state, *character, id );
    if( !known_before ) {
        character->progression().martial_arts_data->learn_style(
            id, character->script_actor_kind() == "avatar", character->world() );
    }
    sol::table value = state.create_table();
    value["changed"] =
        !known_before && character->has_martialart( id );
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, id );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table remove_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_style_id(
        requested_id, "services.martial_arts.remove" );
    const matype_id id( requested_id.value() );
    if( id == style_none ||
        id == style_kicks ) {
        throw std::invalid_argument(
            "services.martial_arts.remove cannot remove "
            "a built-in fallback style" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const bool known_before =
        character->has_martialart( id );
    sol::table before =
        snapshot_state( state, *character, id );
    if( known_before ) {
        const bool was_selected =
            character->progression().martial_arts_data->selected_style() == id;
        if( was_selected ) {
            character->progression().martial_arts_data->
            clear_all_effects( *character );
        }
        character->progression().martial_arts_data->clear_style( id );
        if( was_selected ) {
            character->progression().martial_arts_data->
            ma_static_effects( *character );
        }
    }
    sol::table value = state.create_table();
    value["changed"] =
        known_before && !character->has_martialart( id );
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, id );
    value["current"] =
        snapshot_state(
            state, *character,
            character->progression().martial_arts_data->selected_style() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table select_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_style_id(
        requested_id, "services.martial_arts.select" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const matype_id id( requested_id.value() );
    if( !character->has_martialart( id ) ) {
        throw std::invalid_argument(
            "services.martial_arts.select requires "
            "a known martial art" );
    }
    const matype_id before_id =
        character->progression().martial_arts_data->selected_style();
    sol::table before =
        snapshot_state( state, *character, before_id );
    if( before_id != id ) {
        character->progression().martial_arts_data->
        clear_all_effects( *character );
        character->progression().martial_arts_data->set_style( id );
        character->progression().martial_arts_data->
        ma_static_effects( *character );
        character->progression().martial_arts_data->
        martialart_use_message( *character );
    }
    sol::table value = state.create_table();
    value["changed"] = before_id != id;
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, id );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_hands_free_state(
    sol::this_state lua, const game_handle &handle,
    const bool keep_hands_free,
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

    const bool before =
        character->progression().martial_arts_data->keep_hands_free;
    character->progression().martial_arts_data->keep_hands_free =
        keep_hands_free;
    sol::table value = state.create_table();
    value["changed"] = before != keep_hands_free;
    value["before"] = before;
    value["after"] = keep_hands_free;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table trigger_state(
    sol::this_state lua, const game_handle &handle,
    const std::string &trigger,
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

    character_martial_arts &arts =
        *character->progression().martial_arts_data;
    if( trigger == "static" ) {
        arts.ma_static_effects( *character );
    } else if( trigger == "move" ) {
        arts.ma_onmove_effects( *character );
    } else if( trigger == "pause" ) {
        arts.ma_onpause_effects( *character );
    } else if( trigger == "hit" ) {
        arts.ma_onhit_effects( *character );
    } else if( trigger == "attack" ) {
        arts.ma_onattack_effects( *character );
    } else if( trigger == "dodge" ) {
        arts.ma_ondodge_effects( *character );
    } else if( trigger == "block" ) {
        arts.ma_onblock_effects( *character );
    } else if( trigger == "get_hit" ) {
        arts.ma_ongethit_effects( *character );
    } else if( trigger == "miss" ) {
        arts.ma_onmiss_effects( *character );
    } else if( trigger == "crit" ) {
        arts.ma_oncrit_effects( *character );
    } else if( trigger == "kill" ) {
        arts.ma_onkill_effects( *character );
    } else {
        throw std::invalid_argument(
            "services.martial_arts.trigger received "
            "an unknown trigger" );
    }

    sol::table value = state.create_table();
    value["trigger"] = trigger;
    value["current"] =
        snapshot_state(
            state, *character, arts.selected_style() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct martial_art_api_callbacks {
    std::function<game_handle_runtime()> current_runtime_generation;
    std::function<std::size_t()> current_world_generation;
    std::function<void()> require_read;
    std::function<void()> require_write;
};

sol::table technique_state_result(
    sol::this_state lua_state, const game_handle &handle,
    const script_game_id &id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( id.kind() != "martial_art_technique" || !id.is_valid() ) {
        throw std::invalid_argument( "services.martial_arts.technique_state requires a valid technique id" );
    }
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const matec_id technique( id.value() );
    const ret_val<void> availability = ccb::domains::character::active_technique_availability(
                                           *character,  technique );
    sol::table snapshot = state.create_table();
    snapshot["id"] = id;
    snapshot["available"] = availability.success();
    snapshot["reason"] = availability.str();
    snapshot["base_cooldown_seconds"] = to_seconds<double>( technique->cooldown );
    snapshot["remaining_seconds"] = to_seconds<double>(
                                        character->progression().martial_arts_data->technique_cooldown_remaining( technique,
                                                calendar::now( character->world() ) ) );
    return make_game_value_result( state, sol::make_object( state, std::move( snapshot ) ) );
}

void register_martial_art_definition_functions(
    sol::table &martial_arts, const martial_art_api_callbacks &cb )
{
    martial_arts.set_function(
        "definitions",
        [cb]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return list_definitions( lua_state, options );
    } );
    martial_arts.set_function(
        "definition",
        [cb]( sol::this_state lua_state,
    const script_game_id & id ) {
        cb.require_read();
        return get_definition( lua_state, id );
    } );
    martial_arts.set_function(
        "technique_definitions",
        [cb]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return list_technique_definitions( lua_state, options );
    } );
    martial_arts.set_function(
        "technique_definition",
        [cb]( sol::this_state lua_state,
    const script_game_id & id ) {
        cb.require_read();
        return get_technique_definition( lua_state, id );
    } );
    martial_arts.set_function(
        "technique_state",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        cb.require_read();
        return technique_state_result(
                   lua_state, handle, id,
                   cb.current_runtime_generation(), cb.current_world_generation() );
    } );
    martial_arts.set_function( "technique_name", [cb]( const std::string & id ) {
        cb.require_read();
        return matec_id( id )->name.translated();
    } );
    martial_arts.set_function( "technique_description", [cb]( const std::string & id ) {
        cb.require_read();
        // Authored short text, without the generated rule description.
        return matec_id( id )->description.translated();
    } );
}

void register_martial_art_state_functions(
    sol::table &martial_arts, const martial_art_api_callbacks &cb )
{
    martial_arts.set_function(
        "list",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return list_states(
                   lua_state, handle, options,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "get",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        cb.require_read();
        return get_state(
                   lua_state, handle, id,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "current",
    [cb]( sol::this_state lua_state, const game_handle & handle ) {
        cb.require_read();
        return get_current_state(
                   lua_state, handle,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "learn",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        cb.require_write();
        return learn_state(
                   lua_state, handle, id,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "remove",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        cb.require_write();
        return remove_state(
                   lua_state, handle, id,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "select",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        cb.require_write();
        return select_state(
                   lua_state, handle, id,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "set_hands_free",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const bool keep_hands_free ) {
        cb.require_write();
        return set_hands_free_state(
                   lua_state, handle, keep_hands_free,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    martial_arts.set_function(
        "trigger",
        [cb]( sol::this_state lua_state, const game_handle & handle,
    const std::string & trigger ) {
        cb.require_write();
        return trigger_state(
                   lua_state, handle, trigger,
                   cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
}

} // namespace

void install_martial_art_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    const martial_art_api_callbacks cb{
        current_runtime_generation, current_world_generation,
        require_read, require_write
    };
    sol::state_view lua( services.lua_state() );
    sol::table martial_arts = lua.create_table();
    register_martial_art_definition_functions( martial_arts, cb );
    register_martial_art_state_functions( martial_arts, cb );
    services["martial_arts"] = std::move( martial_arts );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
