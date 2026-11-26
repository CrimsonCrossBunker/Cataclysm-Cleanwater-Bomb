#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_martial_arts.h"

#include <pimpl.h>
#include <translation.h>
#include <type_id.h>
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

#include "character.h"
#include "calendar.h"
#include "character_martial_arts.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "lua_platform_relation_page.h"
#include "martialarts.h"
#include "ret_val.h"

static const matype_id style_kicks( "style_kicks" );
static const matype_id style_none( "style_none" );

namespace cata::lua_platform
{

namespace
{

constexpr int default_definition_limit = 64;
constexpr int maximum_definition_limit = 256;
constexpr int maximum_definition_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr std::size_t maximum_nested_ids = 256;
constexpr int default_state_limit = 64;
constexpr int maximum_state_limit = 256;
constexpr int maximum_state_offset = 1000000;

struct definition_options {
    int offset = 0;
    int limit = default_definition_limit;
    std::string query;
};

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

definition_options read_definition_options(
    const sol::optional<sol::table> &requested )
{
    definition_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.query = requested->get_or(
                           "query", result.query );
    }
    if( result.offset < 0 ||
        result.offset > maximum_definition_offset ) {
        throw std::invalid_argument(
            "services.martial_arts.definitions offset "
            "must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.martial_arts.definitions limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_definition_limit );
    if( result.query.size() > maximum_query_bytes ) {
        throw std::invalid_argument(
            "services.martial_arts.definitions query exceeds 128 bytes" );
    }
    return result;
}

void require_style_id(
    const script_game_id &id, const std::string_view api_name )
{
    if( id.kind() != "martial_art" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<martial_art>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<martial_art>" );
    }
}

sol::table snapshot_technique_definition(
    sol::state_view lua, const ma_technique &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "martial_art_technique", definition.id.str() );
    result["name"] = definition.name.translated();
    result["description"] = definition.get_description();
    result["flavor_description"] = definition.description.translated();
    result["goal"] = definition.goal;
    result["avatar_message"] = definition.avatar_message.translated();
    result["npc_message"] = definition.npc_message.translated();
    result["defensive"] = definition.defensive;
    result["side_switch"] = definition.side_switch;
    result["dummy"] = definition.dummy;
    result["critical_only"] = definition.crit_tec;
    result["critical_compatible"] = definition.crit_ok;
    result["manual_activation"] = definition.can_activate();
    result["cooldown_seconds"] = to_seconds<double>( definition.cooldown );
    result["dynamic_cooldown"] = !definition.lua_platform_cooldown_handler.empty();
    result["target_mode"] = definition.targets_position() ? "position" : "creature";
    result["cooldown_turns"] = to_turns<int>( definition.cooldown );
    result["grapple_action"] = definition.grapple_action;
    result["grapple_power"] = definition.grapple_power;
    result["grapple_stamina"] = definition.grapple_stamina;
    result["grapple_cooldown_turns"] = to_turns<int>( definition.grapple_cooldown );
    result["scripted_grapple"] = !definition.lua_platform_grapple_handler.empty();
    result["conditional_activation"] =
        !definition.lua_platform_condition_handler.empty();
    result["reach_only"] = definition.reach_tec;
    result["reach_compatible"] = definition.reach_ok;
    result["dodge_counter"] = definition.dodge_counter;
    result["block_counter"] = definition.block_counter;
    result["miss_recovery"] = definition.miss_recovery;
    result["grab_break"] = definition.grab_break;
    result["disarms"] = definition.disarms;
    result["take_weapon"] = definition.take_weapon;
    result["needs_ammo"] = definition.needs_ammo;
    result["wall_adjacent"] = definition.wall_adjacent;
    result["weight"] = definition.weighting;
    result["repeat_min"] = definition.repeat_min;
    result["repeat_max"] = definition.repeat_max;
    result["down_duration"] = definition.down_dur;
    result["stun_duration"] = definition.stun_dur;
    result["knockback_distance"] = definition.knockback_dist;
    result["knockback_spread"] = definition.knockback_spread;
    result["knockback_follow"] = definition.knockback_follow;
    result["area"] = definition.aoe;
    result["flags"] = detail::make_string_page(
                          lua, maximum_nested_ids, definition.flags );
    result["attack_vectors"] = detail::make_typed_id_page(
                                   lua, maximum_nested_ids, definition.attack_vectors, "attack_vector" );
    result["eocs"] = detail::make_typed_id_page(
                         lua, maximum_nested_ids, std::vector<effect_on_condition_id> {}, "effect_on_condition" );
    return result;
}

sol::table snapshot_definition(
    sol::state_view lua, const martialart &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "martial_art", definition.id.str() );
    result["name"] = definition.name.translated();
    result["description"] =
        definition.description.translated();
    result["priority"] = definition.priority;
    result["teachable"] = definition.teachable;
    result["learn_difficulty"] =
        definition.learn_difficulty;
    result["arm_block"] = definition.arm_block;
    result["leg_block"] = definition.leg_block;
    result["nonstandard_block"] =
        definition.nonstandard_block;
    if( definition.primary_skill.is_null() ) {
        result["primary_skill"] = sol::nil;
    } else {
        result["primary_skill"] = script_game_id(
                                      "skill",
                                      definition.primary_skill.str() );
    }
    result["strictly_unarmed"] =
        definition.strictly_unarmed;
    result["strictly_melee"] =
        definition.strictly_melee;
    result["allow_all_weapons"] =
        definition.allow_all_weapons;
    result["force_unarmed"] =
        definition.force_unarmed;
    result["prevent_weapon_blocking"] =
        definition.prevent_weapon_blocking;
    result["techniques"] = detail::make_typed_id_page(
                               lua, maximum_nested_ids, definition.techniques, "martial_art_technique" );
    result["weapons"] = detail::make_typed_id_page(
                            lua, maximum_nested_ids, definition.weapons, "item" );
    result["weapon_categories"] = detail::make_typed_id_page(
                                      lua, maximum_nested_ids, definition.weapon_category, "weapon_category" );
    return result;
}

std::vector<matype_id> matching_definitions(
    const std::string &requested_query )
{
    const std::string query = lowercase_ascii( requested_query );
    const std::vector<matype_id> all =
        all_martialart_types();
    std::vector<matype_id> result;
    result.reserve( all.size() );
    for( const matype_id &id : all ) {
        const martialart &definition = id.obj();
        if( query.empty() ||
            lowercase_ascii( id.str() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii(
                definition.name.translated() ).find( query ) !=
            std::string::npos ) {
            result.push_back( id );
        }
    }
    std::sort( result.begin(), result.end(), matype_id::LexCmp{} );
    return result;
}

std::vector<matec_id> matching_technique_definitions(
    const std::string &requested_query )
{
    const std::string query = lowercase_ascii( requested_query );
    std::vector<matec_id> result;
    result.reserve( ma_technique::get_all().size() );
    for( const ma_technique &definition : ma_technique::get_all() ) {
        if( query.empty() ||
            lowercase_ascii( definition.id.str() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii( definition.name.translated() ).find( query ) !=
            std::string::npos ) {
            result.push_back( definition.id );
        }
    }
    std::sort( result.begin(), result.end(), matec_id::LexCmp{} );
    return result;
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<matype_id> definitions =
        matching_definitions( options.query );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit, definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] =
            snapshot_definition(
                state, definitions[index].obj() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] = last < definitions.size();
    return result;
}

sol::table get_definition(
    sol::this_state lua, const script_game_id &id )
{
    require_style_id(
        id, "services.martial_arts.definition" );
    return snapshot_definition(
               sol::state_view( lua ),
               matype_id( id.value() ).obj() );
}

sol::table list_technique_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<matec_id> definitions =
        matching_technique_definitions( options.query );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit, definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] = snapshot_technique_definition(
                                       state, definitions[index].obj() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] = last < definitions.size();
    return result;
}

sol::table get_technique_definition(
    sol::this_state lua, const script_game_id &id )
{
    if( id.kind() != "martial_art_technique" || !id.is_valid() ) {
        throw std::invalid_argument(
            "services.martial_arts.technique_definition requires a valid "
            "GameId<martial_art_technique>" );
    }
    return snapshot_technique_definition(
               sol::state_view( lua ), matec_id( id.value() ).obj() );
}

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
        character.martial_arts_data->selected_style() == id;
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
        character.martial_arts_data->keep_hands_free;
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
        character->known_styles( options.teachable_only );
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
                       character->martial_arts_data->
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
        character->martial_arts_data->learn_style(
            id, character->is_avatar() );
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
            character->martial_arts_data->selected_style() == id;
        if( was_selected ) {
            character->martial_arts_data->
            clear_all_effects( *character );
        }
        character->martial_arts_data->clear_style( id );
        if( was_selected ) {
            character->martial_arts_data->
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
            character->martial_arts_data->selected_style() );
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
        character->martial_arts_data->selected_style();
    sol::table before =
        snapshot_state( state, *character, before_id );
    if( before_id != id ) {
        character->martial_arts_data->
        clear_all_effects( *character );
        character->martial_arts_data->set_style( id );
        character->martial_arts_data->
        ma_static_effects( *character );
        character->martial_arts_data->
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
        character->martial_arts_data->keep_hands_free;
    character->martial_arts_data->keep_hands_free =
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
        *character->martial_arts_data;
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

} // namespace

void install_martial_art_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table martial_arts = lua.create_table();
    martial_arts.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    martial_arts.set_function(
        "definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    martial_arts.set_function(
        "technique_definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_technique_definitions( lua_state, options );
    } );
    martial_arts.set_function(
        "technique_definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_technique_definition( lua_state, id );
    } );
    martial_arts.set_function(
        "technique_state",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle, const script_game_id & id ) {
        require_read();
        if( id.kind() != "martial_art_technique" || !id.is_valid() ) {
            throw std::invalid_argument( "services.martial_arts.technique_state requires a valid technique id" );
        }
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   handle, current_runtime_generation(), current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const matec_id technique( id.value() );
        const ret_val<void> availability = character->active_technique_availability( technique );
        sol::table snapshot = state.create_table();
        snapshot["id"] = id;
        snapshot["available"] = availability.success();
        snapshot["reason"] = availability.str();
        snapshot["base_cooldown_seconds"] = to_seconds<double>( technique->cooldown );
        snapshot["remaining_seconds"] = to_seconds<double>(
                                            character->martial_arts_data->technique_cooldown_remaining( technique ) );
        return make_game_value_result( state, sol::make_object( state, std::move( snapshot ) ) );
    } );
    martial_arts.set_function( "technique_name", [require_read]( const std::string & id ) {
        require_read();
        return matec_id( id )->name.translated();
    } );
    martial_arts.set_function( "technique_description", [require_read]( const std::string & id ) {
        require_read();
        // Authored short text, without the generated rule description.
        return matec_id( id )->description.translated();
    } );
    martial_arts.set_function(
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
    martial_arts.set_function(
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
    martial_arts.set_function(
        "current",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_current_state(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    martial_arts.set_function(
        "learn",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_write();
        return learn_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    martial_arts.set_function(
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
    martial_arts.set_function(
        "select",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_write();
        return select_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    martial_arts.set_function(
        "set_hands_free",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const bool keep_hands_free ) {
        require_write();
        return set_hands_free_state(
                   lua_state, handle, keep_hands_free,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    martial_arts.set_function(
        "trigger",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & trigger ) {
        require_write();
        return trigger_state(
                   lua_state, handle, trigger,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    services["martial_arts"] = std::move( martial_arts );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
