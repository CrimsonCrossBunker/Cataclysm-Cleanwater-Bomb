#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_missions.h"

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"

extern "C" {
#include <lua.h>
}
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cstddef>
#include <exception>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/missions/missions_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::missions_detail
{
namespace
{
template<typename Id>
void set_optional_typed_id(
    sol::table &table, const std::string &field,
    const Id &id, const std::string &kind )
{
    if( id.is_null() ) {
        table[field] = sol::nil;
    } else {
        table[field] = script_game_id( kind, id.str() );
    }
}

template<typename Id>
void set_optional_string_id(
    sol::table &table, const std::string &field,
    const Id &id )
{
    if( id.is_null() ) {
        table[field] = sol::nil;
    } else {
        table[field] = id.str();
    }
}

sol::table duration_formula(
    sol::state_view lua, const duration_or_var &formula )
{
    sol::table result = lua.create_table();
    const bool minimum_constant =
        formula.min.is_constant();
    const bool has_maximum = formula.max.has_value();
    const bool maximum_constant =
        !has_maximum || formula.max->is_constant();
    if( minimum_constant ) {
        result["minimum"] =
            script_time_duration::from_native(
                formula.min.constant() );
    } else {
        result["minimum"] = sol::nil;
    }
    if( has_maximum ) {
        if( maximum_constant ) {
            result["maximum"] =
                script_time_duration::from_native(
                    formula.max->constant() );
        } else {
            result["maximum"] = sol::nil;
        }
    } else if( minimum_constant ) {
        result["maximum"] =
            script_time_duration::from_native(
                formula.min.constant() );
    } else {
        result["maximum"] = sol::nil;
    }
    result["random_range"] = has_maximum;
    result["dynamic"] =
        !minimum_constant || !maximum_constant;
    return result;
}

sol::table numeric_formula(
    sol::state_view lua, const dbl_or_var &formula )
{
    sol::table result = lua.create_table();
    const bool minimum_constant =
        formula.min.is_constant();
    const bool has_maximum = formula.max.has_value();
    const bool maximum_constant =
        !has_maximum || formula.max->is_constant();
    if( minimum_constant ) {
        result["minimum"] = formula.min.constant();
    } else {
        result["minimum"] = sol::nil;
    }
    if( has_maximum ) {
        if( maximum_constant ) {
            result["maximum"] =
                formula.max->constant();
        } else {
            result["maximum"] = sol::nil;
        }
    } else if( minimum_constant ) {
        result["maximum"] = formula.min.constant();
    } else {
        result["maximum"] = sol::nil;
    }
    result["random_range"] = has_maximum;
    result["dynamic"] =
        !minimum_constant || !maximum_constant;
    return result;
}

sol::table reward_page(
    sol::state_view lua,
    const talk_effect_fun_t::likely_rewards_t &rewards )
{
    const std::size_t total = rewards.size();
    const std::size_t returned = std::min(
                                     total, maximum_relation_values );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        const auto &entry = rewards[index];
        sol::table item = lua.create_table();
        item["chance"] = numeric_formula(
                             lua, entry.first );
        item["dynamic_item"] =
            !entry.second.is_constant();
        if( entry.second.is_constant() ) {
            const std::string value =
                entry.second.constant();
            const script_game_id candidate(
                "item", value );
            if( candidate.is_valid() ) {
                item["item"] = candidate;
            } else {
                item["item"] = sol::nil;
            }
            item["item_value"] = value;
        } else {
            item["item"] = sol::nil;
            item["item_value"] = sol::nil;
        }
        items[index + 1] = std::move( item );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["truncated"] = returned < total;
    return result;
}

sol::table origin_page(
    sol::state_view lua,
    const std::vector<mission_origin> &origins )
{
    const std::size_t total = origins.size();
    const std::size_t returned = std::min(
                                     total, maximum_relation_values );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = script_enum_value::from(
                               "MissionOrigin",
                               io::enum_to_string(
                                   origins[index] ) );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["truncated"] = returned < total;
    return result;
}

sol::table dialogue_page(
    sol::state_view lua,
    const std::map<std::string, translation> &dialogue )
{
    const std::size_t total = dialogue.size();
    const std::size_t returned = std::min(
                                     total, maximum_relation_values );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( const auto &entry : dialogue ) {
        if( index >= returned ) {
            break;
        }
        sol::table item = lua.create_table();
        item["topic"] = entry.first;
        item["text"] = entry.second.translated();
        items[index + 1] = std::move( item );
        ++index;
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["truncated"] = returned < total;
    return result;
}

sol::table source_page(
    sol::state_view lua,
    const std::vector<std::pair<mission_type_id, mod_id>> &sources )
{
    const std::size_t total = sources.size();
    const std::size_t returned = std::min(
                                     total, maximum_relation_values );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        sol::table item = lua.create_table();
        item["mission"] = script_game_id(
                              "mission",
                              sources[index].first.str() );
        item["mod"] = script_game_id(
                          "mod",
                          sources[index].second.str() );
        items[index + 1] = std::move( item );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["truncated"] = returned < total;
    return result;
}

sol::table snapshot_definition(
    sol::state_view lua, const mission_type &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "mission", definition.id.str() );
    result["name"] = definition.tname();
    result["description"] =
        definition.description.translated();
    result["goal"] = script_enum_value::from(
                         "MissionGoal",
                         io::enum_to_string(
                             definition.goal ) );
    result["difficulty"] = definition.difficulty;
    result["value"] = definition.value;
    result["deadline"] = duration_formula(
                             lua, definition.deadline );
    result["urgent"] = definition.urgent;
    result["has_generic_rewards"] =
        definition.has_generic_rewards;
    result["likely_rewards"] = reward_page(
                                   lua,
                                   definition.likely_rewards );
    result["origins"] = origin_page(
                            lua, definition.origins );

    set_optional_typed_id(
        result, "item", definition.item_id, "item" );
    set_optional_string_id(
        result, "item_group", definition.group_id );
    set_optional_typed_id(
        result, "container",
        definition.container_id, "item" );
    set_optional_typed_id(
        result, "empty_container",
        definition.empty_container, "item" );
    result["remove_container"] =
        definition.remove_container;
    result["invisible_on_complete"] =
        definition.invisible_on_complete;
    result["item_count"] = definition.item_count;
    set_optional_string_id(
        result, "recruit_class",
        definition.recruit_class );
    if( definition.target_npc_id.is_valid() ) {
        result["target_npc_id"] =
            definition.target_npc_id.get_value();
    } else {
        result["target_npc_id"] = sol::nil;
    }
    set_optional_typed_id(
        result, "monster",
        definition.monster_type, "monster" );
    set_optional_typed_id(
        result, "monster_species",
        definition.monster_species, "species" );
    result["monster_kill_goal"] =
        definition.monster_kill_goal;
    set_optional_string_id(
        result, "target_overmap_terrain",
        definition.target_id );
    set_optional_typed_id(
        result, "follow_up",
        definition.follow_up, "mission" );
    result["dialogue"] = dialogue_page(
                             lua, definition.dialogue );
    result["sources"] = source_page(
                            lua, definition.src );
    return result;
}


page_options read_definition_options(
    const sol::optional<sol::table> &requested )
{
    page_options result;
    result.limit = default_definition_limit;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.missions.definitions option keys must be strings" );
        }
        const sol::object value = entry.second;
        if( !value.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.missions.definitions options must be integers" );
        }
        const lua_Integer number = value.as<lua_Integer>();
        if( number < 0 ) {
            throw std::invalid_argument(
                "services.missions.definitions options cannot be negative" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min<lua_Integer>(
                                    number, maximum_offset ) );
        } else if( key == "limit" ) {
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   number,
                                   maximum_definition_limit ) );
        } else {
            throw std::invalid_argument(
                "services.missions.definitions received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

} // namespace

std::string mission_status_name( const mission &entry )
{
    if( entry.has_failed() ) {
        return "failure";
    }
    if( entry.in_progress() ) {
        return "active";
    }
    if( !entry.is_assigned() ) {
        return "reserved";
    }
    return "success";
}


void require_mission_id(
    const script_game_id &id, const std::string &api_name )
{
    if( id.kind() != "mission" ) {
        throw std::invalid_argument(
            api_name + " requires GameId<mission>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<mission>" );
    }
}

std::optional<game_handle_error> mission_token_error(
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !token.belongs_to( runtime_generation ) ) {
        return game_handle_error{
            "stale_runtime",
            "MissionToken belongs to an inactive or different Lua runtime"
        };
    }
    if( token.world_generation() != world_generation ) {
        return game_handle_error{
            "stale_world",
            "MissionToken belongs to a different world generation"
        };
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->missions() == nullptr ) {
        return game_handle_error{
            "unavailable",
            "Mission store is unavailable without an active world"
        };
    }
    mission *entry = world->missions()->find( token.uid(), true );
    if( entry == nullptr ) {
        return game_handle_error{
            "missing_mission",
            "The mission referenced by this MissionToken no longer exists"
        };
    }
    if( entry->identity_generation() != token.identity_generation() ) {
        return game_handle_error{
            "stale_mission",
            "The MissionToken refers to a retired mission instance"
        };
    }
    return std::nullopt;
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options )
{
    const page_options options =
        read_definition_options( requested_options );
    std::vector<const mission_type *> definitions;
    const std::vector<mission_type> &all =
        mission_type::get_all();
    definitions.reserve( all.size() );
    for( const mission_type &definition : all ) {
        definitions.push_back( &definition );
    }
    std::sort(
        definitions.begin(), definitions.end(),
    []( const mission_type * lhs, const mission_type * rhs ) {
        // IDs retain byte order independently of the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->id.str() < rhs->id.str();
    } );
    const std::size_t offset = std::min(
                                   options.offset,
                                   definitions.size() );
    const std::size_t returned = std::min(
                                     definitions.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_definition(
                               state,
                               *definitions[offset + index] );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = definitions.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < definitions.size();
    return result;
}

sol::table get_definition(
    sol::this_state lua, const script_game_id &requested_id )
{
    require_mission_id(
        requested_id, "services.missions.definition" );
    sol::state_view state( lua );
    return snapshot_definition(
               state,
               mission_type_id(
                   requested_id.value() ).obj() );
}

sol::table snapshot_instance(
    sol::state_view lua, const mission &source,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::optional<character_id> &selected_owner )
{
    // Lua allocations may run a finalizer that cancels the native mission.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const mission entry = source;
    sol::table result = lua.create_table();
    result["token"] = mission_token(
                          entry.get_id(),
                          entry.identity_generation(),
                          runtime_generation,
                          world_generation );
    result["uid"] = entry.get_id();
    result["id"] = script_game_id(
                       "mission",
                       entry.mission_id().str() );
    result["name"] = entry.name();
    result["description"] =
        entry.get_description();
    result["status"] = mission_status_name( entry );
    result["assigned"] = entry.is_assigned();
    result["in_progress"] = entry.in_progress();
    result["failed"] = entry.has_failed();
    result["selected"] =
        selected_owner &&
        entry.get_assigned_player_id() == *selected_owner;
    result["has_deadline"] = entry.has_deadline();
    if( entry.has_deadline() ) {
        result["deadline"] =
            script_time_point::from_native(
                entry.get_deadline() );
    } else {
        result["deadline"] = sol::nil;
    }
    result["has_target"] = entry.has_target();
    if( entry.has_target() ) {
        result["target"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::overmap_terrain,
                entry.get_target().raw() );
    } else {
        result["target"] = sol::nil;
    }
    if( entry.has_follow_up() ) {
        result["follow_up"] = script_game_id(
                                  "mission",
                                  entry.get_follow_up().str() );
    } else {
        result["follow_up"] = sol::nil;
    }
    result["value"] = entry.get_value();
    set_optional_typed_id(
        result, "item",
        entry.get_item_id(), "item" );
    if( entry.get_npc_id().is_valid() ) {
        result["npc_id"] =
            entry.get_npc_id().get_value();
    } else {
        result["npc_id"] = sol::nil;
    }
    const character_id assigned =
        entry.get_assigned_player_id();
    if( assigned.is_valid() ) {
        result["assigned_player_id"] =
            assigned.get_value();
    } else {
        result["assigned_player_id"] = sol::nil;
    }
    result["likely_rewards"] = reward_page(
                                   lua,
                                   entry.get_likely_rewards() );
    result["has_generic_rewards"] =
        entry.has_generic_rewards();
    return result;
}


} // namespace cata::lua_platform::missions_detail

#endif // CATA_ENABLE_LUA_PLATFORM
