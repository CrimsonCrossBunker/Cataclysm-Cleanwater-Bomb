#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_factions.h"

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/pimpl.h"
#include "domains/character/stomach.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <bitset>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/npc/faction.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "sim/world/world_runtime.h"

#include "scripting/lua_platform/factions/factions_internal.h"

namespace cata::lua_platform
{
using namespace factions_detail;

namespace
{
struct policy_update {
    std::optional<bool> consumes_food;
    std::optional<std::string> stealing;
};

policy_update read_policy_update(
    const sol::table &requested )
{
    policy_update result;
    for( const auto &pair : requested ) {
        if( pair.first.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                "services.factions.set_policy option keys must be strings" );
        }
        const std::string key =
            pair.first.as<std::string>();
        if( key == "consumes_food" ) {
            if( !pair.second.is<bool>() ) {
                throw std::invalid_argument(
                    "services.factions.set_policy option "
                    "'consumes_food' must be a boolean" );
            }
            result.consumes_food =
                pair.second.as<bool>();
        } else if( key == "stealing" ) {
            if( !pair.second.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.factions.set_policy option "
                    "'stealing' must be a string" );
            }
            const std::string value =
                pair.second.as<std::string>();
            if( value != "ask" &&
                value != "always" &&
                value != "never" ) {
                throw std::invalid_argument(
                    "services.factions.set_policy option "
                    "'stealing' must be ask, always, or never" );
            }
            result.stealing = value;
        } else {
            throw std::invalid_argument(
                "services.factions.set_policy received unknown option '" +
                key + "'" );
        }
    }
    if( !result.consumes_food &&
        !result.stealing ) {
        throw std::invalid_argument(
            "services.factions.set_policy requires at least one option" );
    }
    return result;
}

sol::table set_faction_policy(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::table &requested )
{
    const policy_update update =
        read_policy_update( requested );
    sol::state_view state( lua );
    if( world == nullptr || world->factions() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    faction *entry = resolve_faction( world, id );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The requested faction does not exist"
        } );
    }
    sol::table before =
        snapshot_policy( state, *entry );
    if( update.consumes_food ) {
        entry->consumes_food =
            *update.consumes_food;
    }
    if( update.stealing ) {
        if( *update.stealing == "ask" ) {
            entry->steal_persist =
                std::nullopt;
        } else {
            entry->steal_persist =
                *update.stealing == "always";
        }
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_policy( state, *entry );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

std::optional<npc_factions::relationship>
parse_relationship_flag( const std::string &key )
{
    if( key == "kill_on_sight" ) {
        return npc_factions::relationship::kill_on_sight;
    }
    if( key == "watch_your_back" ) {
        return npc_factions::relationship::watch_your_back;
    }
    if( key == "share_my_stuff" ) {
        return npc_factions::relationship::share_my_stuff;
    }
    if( key == "share_public_goods" ) {
        return npc_factions::relationship::share_public_goods;
    }
    if( key == "guard_your_stuff" ) {
        return npc_factions::relationship::guard_your_stuff;
    }
    if( key == "lets_you_in" ) {
        return npc_factions::relationship::lets_you_in;
    }
    if( key == "defend_your_space" ) {
        return npc_factions::relationship::defend_your_space;
    }
    if( key == "knows_your_voice" ) {
        return npc_factions::relationship::knows_your_voice;
    }
    return std::nullopt;
}

using relationship_updates =
    std::vector<std::pair<
    npc_factions::relationship, bool>>;

relationship_updates read_relationship_updates(
    const sol::table &requested )
{
    relationship_updates result;
    for( const auto &pair : requested ) {
        if( pair.first.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                "services.factions.set_relationship option keys must be strings" );
        }
        const std::string key =
            pair.first.as<std::string>();
        const std::optional <
        npc_factions::relationship > flag =
            parse_relationship_flag( key );
        if( !flag ) {
            throw std::invalid_argument(
                "services.factions.set_relationship received unknown option '" +
                key + "'" );
        }
        if( !pair.second.is<bool>() ) {
            throw std::invalid_argument(
                "services.factions.set_relationship option '" +
                key + "' must be a boolean" );
        }
        result.emplace_back(
            *flag, pair.second.as<bool>() );
    }
    if( result.empty() ) {
        throw std::invalid_argument(
            "services.factions.set_relationship requires at least one option" );
    }
    return result;
}

sol::table set_faction_relationship(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const script_game_id &target,
    const sol::table &requested )
{
    require_faction_id( target );
    const relationship_updates updates =
        read_relationship_updates( requested );
    sol::state_view state( lua );
    if( world == nullptr || world->factions() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    faction *entry = resolve_faction( world, id );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The requested faction does not exist"
        } );
    }
    if( resolve_faction( world, target ) == nullptr ) {
        return make_game_error_result(
        state, {
            "target_not_found",
            "The target faction does not exist"
        } );
    }
    const auto found =
        entry->relations.find( target.value() );
    const bool was_defined =
        found != entry->relations.end();
    relationship_bits before;
    if( was_defined ) {
        before = found->second;
    }
    relationship_bits after = before;
    for( const auto &update : updates ) {
        after.set(
            static_cast<std::size_t>(
                update.first ),
            update.second );
    }
    entry->relations[target.value()] = after;
    sol::table before_value =
        snapshot_relationship(
            state, target.value(), before );
    before_value["defined"] = was_defined;
    sol::table after_value =
        snapshot_relationship(
            state, target.value(), after );
    after_value["defined"] = true;
    sol::table value = state.create_table();
    value["before"] =
        std::move( before_value );
    value["after"] =
        std::move( after_value );
    value["changed"] =
        !was_defined || before != after;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table character_faction(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( world == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    faction *entry = character->get_faction();
    if( entry == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found", "The Character has no active faction"
        } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_faction(
                       state, *entry ) ) );
}

} // namespace

void install_faction_api(
    sol::table &services,
    std::function<game_handle_runtime()> current_runtime_generation,
    std::function<std::size_t()> current_world_generation,
    std::function<void()> require_read,
    std::function<void()> require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table factions = lua.create_table();
    factions.set_function(
        "list",
        [current_runtime_generation, require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_factions(
                   lua_state, current_runtime_generation().world_runtime(), options );
    } );
    factions.set_function(
        "get",
        [current_runtime_generation, require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_faction(
                   lua_state, current_runtime_generation().world_runtime(), id );
    } );
    factions.set_function(
        "for_character",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & character ) {
        require_read();
        return character_faction(
                   lua_state, character,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    factions.set_function(
        "members",
        [current_runtime_generation, require_read]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_read();
        return faction_members(
                   lua_state, current_runtime_generation().world_runtime(), id, options );
    } );
    factions.set_function(
        "relationships",
        [current_runtime_generation, require_read]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_read();
        return faction_relationships(
                   lua_state, current_runtime_generation().world_runtime(), id, options );
    } );
    factions.set_function(
        "relationship",
        [current_runtime_generation, require_read]( sol::this_state lua_state,
                const script_game_id & id,
    const script_game_id & target ) {
        require_read();
        return faction_relationship(
                   lua_state, current_runtime_generation().world_runtime(), id, target );
    } );
    factions.set_function(
        "food",
        [current_runtime_generation, require_read]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_read();
        return faction_food(
                   lua_state, current_runtime_generation().world_runtime(), id, options );
    } );
    factions.set_function(
        "rename",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
                const script_game_id & id,
    const std::string & name ) {
        require_write();
        return rename_faction(
                   lua_state, current_runtime_generation().world_runtime(), id, name );
    } );
    factions.set_function(
        "set_known",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
    const script_game_id & id, const bool known ) {
        require_write();
        return set_faction_known(
                   lua_state, current_runtime_generation().world_runtime(), id, known );
    } );
    factions.set_function(
        "modify_reputation",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::table & deltas ) {
        require_write();
        return update_faction_reputation(
                   lua_state, current_runtime_generation().world_runtime(), id,
                   deltas, reputation_operation::modify );
    } );
    factions.set_function(
        "set_reputation",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::table & values ) {
        require_write();
        return update_faction_reputation(
                   lua_state, current_runtime_generation().world_runtime(), id,
                   values, reputation_operation::set );
    } );
    factions.set_function(
        "modify_resources",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::table & deltas ) {
        require_write();
        return modify_faction_resources(
                   lua_state, current_runtime_generation().world_runtime(), id, deltas );
    } );
    factions.set_function(
        "modify_food",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
    const script_game_id & id, const int kcal ) {
        require_write();
        return modify_faction_food(
                   lua_state, current_runtime_generation().world_runtime(), id, kcal );
    } );
    factions.set_function(
        "set_policy",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
                const script_game_id & id,
    const sol::table & options ) {
        require_write();
        return set_faction_policy(
                   lua_state, current_runtime_generation().world_runtime(), id, options );
    } );
    factions.set_function(
        "set_relationship",
        [current_runtime_generation, require_write]( sol::this_state lua_state,
                const script_game_id & id,
                const script_game_id & target,
    const sol::table & options ) {
        require_write();
        return set_faction_relationship(
                   lua_state, current_runtime_generation().world_runtime(), id, target, options );
    } );
    services["factions"] = std::move( factions );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
