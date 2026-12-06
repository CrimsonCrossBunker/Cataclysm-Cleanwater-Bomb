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

#include "domains/npc/faction.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "sim/world/world_runtime.h"

#include "scripting/lua_platform/factions/factions_internal.h"

namespace cata::lua_platform::factions_detail
{
namespace
{
void validate_faction_name(
    const std::string &name )
{
    if( name.empty() ) {
        throw std::invalid_argument(
            "services.factions.rename name cannot be empty" );
    }
    if( name.size() >
        maximum_faction_name_bytes ) {
        throw std::invalid_argument(
            "services.factions.rename name exceeds 40 bytes" );
    }
    if( std::any_of(
    name.begin(), name.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.factions.rename name cannot contain control characters" );
    }
}

struct reputation_values {
    std::optional<int> likes;
    std::optional<int> respects;
    std::optional<int> trusts;
};

reputation_values read_reputation_values(
    const sol::table &requested, const reputation_operation operation )
{
    const std::string api = operation == reputation_operation::set ?
                            "services.factions.set_reputation" : "services.factions.modify_reputation";
    reputation_values result;
    for( const auto &pair : requested ) {
        if( pair.first.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                api + " option keys must be strings" );
        }
        const std::string key =
            pair.first.as<std::string>();
        if( key != "likes" &&
            key != "respects" &&
            key != "trusts" ) {
            throw std::invalid_argument(
                api + " received unknown option '" + key + "'" );
        }
        if( !pair.second.is<int>() ) {
            throw std::invalid_argument(
                api + " option '" + key + "' must be an integer" );
        }
        const int value = pair.second.as<int>();
        if( operation == reputation_operation::modify &&
            ( value < -maximum_reputation_delta || value > maximum_reputation_delta ) ) {
            throw std::invalid_argument(
                api + " option '" + key + "' must be within -1000000..1000000" );
        }
        if( key == "likes" ) {
            result.likes = value;
        } else if( key == "respects" ) {
            result.respects = value;
        } else {
            result.trusts = value;
        }
    }
    if( !result.likes &&
        !result.respects &&
        !result.trusts ) {
        throw std::invalid_argument(
            api + ( operation == reputation_operation::set ? " requires at least one value" :
                    " requires at least one delta" ) );
    }
    return result;
}

struct resource_deltas {
    std::optional<int> size;
    std::optional<int> power;
    std::optional<int> wealth;
};

resource_deltas read_resource_deltas(
    const sol::table &requested )
{
    resource_deltas result;
    for( const auto &pair : requested ) {
        if( pair.first.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                "services.factions.modify_resources option keys must be strings" );
        }
        const std::string key =
            pair.first.as<std::string>();
        if( key != "size" &&
            key != "power" &&
            key != "wealth" ) {
            throw std::invalid_argument(
                "services.factions.modify_resources received unknown option '" +
                key + "'" );
        }
        if( !pair.second.is<int>() ) {
            throw std::invalid_argument(
                "services.factions.modify_resources option '" +
                key + "' must be an integer" );
        }
        const int delta =
            pair.second.as<int>();
        if( delta < -maximum_resource_delta ||
            delta > maximum_resource_delta ) {
            throw std::invalid_argument(
                "services.factions.modify_resources option '" +
                key +
                "' must be within -1000000000..1000000000" );
        }
        if( key == "size" ) {
            result.size = delta;
        } else if( key == "power" ) {
            result.power = delta;
        } else {
            result.wealth = delta;
        }
    }
    if( !result.size &&
        !result.power &&
        !result.wealth ) {
        throw std::invalid_argument(
            "services.factions.modify_resources requires at least one delta" );
    }
    return result;
}

} // namespace

sol::table rename_faction(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const std::string &requested_name )
{
    validate_faction_name( requested_name );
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
    const std::string before =
        entry->get_name();
    entry->set_name( requested_name );
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->get_name();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_faction_known(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const bool known )
{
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
    const bool before = entry->known_by_u;
    entry->known_by_u = known;
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->known_by_u;
    value["changed"] =
        before != entry->known_by_u;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

int adjusted_integer(
    const int current, const int delta,
    const int minimum )
{
    const std::int64_t adjusted =
        static_cast<std::int64_t>( current ) +
        static_cast<std::int64_t>( delta );
    return static_cast<int>(
               std::clamp<std::int64_t>(
                   adjusted, minimum,
                   std::numeric_limits<int>::max() ) );
}

sol::table update_faction_reputation(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::table &requested, const reputation_operation operation )
{
    const reputation_values values = read_reputation_values( requested, operation );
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
        snapshot_reputation(
            state, *entry );
    const auto apply_value = [operation]( int &current, const std::optional<int> value ) {
        if( value ) {
            current = operation == reputation_operation::set ? *value : adjusted_integer( current, *value );
        }
    };
    apply_value( entry->likes_u, values.likes );
    apply_value( entry->respects_u, values.respects );
    apply_value( entry->trusts_u, values.trusts );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_reputation(
            state, *entry );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table modify_faction_resources(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::table &requested )
{
    const resource_deltas deltas =
        read_resource_deltas( requested );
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
        snapshot_resources(
            state, *entry );
    if( deltas.size ) {
        entry->size =
            adjusted_integer(
                entry->size,
                *deltas.size, 0 );
    }
    if( deltas.power ) {
        entry->power =
            adjusted_integer(
                entry->power,
                *deltas.power, 0 );
    }
    if( deltas.wealth ) {
        entry->wealth =
            adjusted_integer(
                entry->wealth,
                *deltas.wealth, 0 );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_resources(
            state, *entry );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table modify_faction_food(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const int requested_kcal )
{
    if( requested_kcal <
        -maximum_food_delta_kcal ||
        requested_kcal >
        maximum_food_delta_kcal ) {
        throw std::invalid_argument(
        "services.factions.modify_food kcal must be within "
        "-1000000000..1000000000" );
    }
    if( requested_kcal == 0 ) {
        throw std::invalid_argument(
            "services.factions.modify_food kcal cannot be zero" );
    }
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
    const int before =
        entry->food_supply().kcal();
    if( requested_kcal > 0 ) {
        nutrients added;
        added.calories =
            static_cast<std::int64_t>(
                requested_kcal ) * 1000;
        entry->add_to_food_supply( {
            { calendar::turn_zero, added }
        } );
    } else {
        const int removable =
            std::min(
                before, -requested_kcal );
        if( removable > 0 ) {
            nutrients consumed;
            consumed.calories =
                static_cast<std::int64_t>(
                    removable ) * 1000;
            entry->consume_food_supply(
                consumed );
        }
    }
    const int after =
        entry->food_supply().kcal();
    sol::table value = state.create_table();
    value["requested"] = requested_kcal;
    value["applied"] = after - before;
    value["before"] = before;
    value["after"] = after;
    value["clamped"] =
        after - before != requested_kcal;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}


} // namespace cata::lua_platform::factions_detail

#endif // CATA_ENABLE_LUA_PLATFORM
