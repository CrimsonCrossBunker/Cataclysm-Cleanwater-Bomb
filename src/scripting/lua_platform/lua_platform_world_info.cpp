#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_world_info.h"

#include "domains/systems/enums.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/map/lightmap.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"

namespace cata::lua_platform
{

namespace
{

constexpr std::int64_t default_message_limit = 20;
constexpr std::int64_t maximum_message_limit = 256;
constexpr std::size_t maximum_message_bytes = 8192;
constexpr std::int64_t minimum_random_integer = -1000000000;
constexpr std::int64_t maximum_random_integer = 1000000000;
constexpr std::int64_t maximum_random_denominator = 1000000000;
constexpr double maximum_random_real = 1000000000.0;

void require_active_callback(
    const std::function<bool()> &has_active_callback,
    const std::string_view api_name )
{
    if( !has_active_callback() ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " is only available from an active callback" );
    }
}

std::size_t message_limit(
    const sol::optional<std::int64_t> &requested )
{
    const std::int64_t value =
        requested.value_or( default_message_limit );
    if( value < 0 || value > maximum_message_limit ) {
        throw std::invalid_argument(
            "services.messages.recent limit must be within 0..256" );
    }
    return static_cast<std::size_t>( value );
}

sol::table recent_messages(
    sol::this_state lua,
    ccb::sim::WorldRuntime *const world,
    const sol::optional<std::int64_t> &requested )
{
    const std::size_t limit = message_limit( requested );
    const std::size_t total = ccb::sim::messages::size( world );
    const std::vector<std::pair<std::string, std::string>> entries =
        limit == 0 ?
        std::vector<std::pair<std::string, std::string>>() :
        ccb::sim::messages::recent( world, limit );

    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( entries.size() ), 0 );
    for( std::size_t index = 0; index < entries.size(); ++index ) {
        sol::table entry = state.create_table();
        entry["time"] = entries[index].first;
        entry["text"] = entries[index].second;
        items[index + 1] = std::move( entry );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = entries.size();
    result["limit"] = limit;
    result["truncated"] = entries.size() < total;
    return result;
}

game_message_type message_type_from_name( const std::string_view name )
{
    if( name == "good" ) {
        return m_good;
    }
    if( name == "bad" ) {
        return m_bad;
    }
    if( name == "mixed" ) {
        return m_mixed;
    }
    if( name == "warning" ) {
        return m_warning;
    }
    if( name == "info" ) {
        return m_info;
    }
    if( name == "neutral" ) {
        return m_neutral;
    }
    if( name == "debug" ) {
        return m_debug;
    }
    if( name == "headshot" ) {
        return m_headshot;
    }
    if( name == "critical" ) {
        return m_critical;
    }
    if( name == "grazing" ) {
        return m_grazing;
    }
    throw std::invalid_argument(
        "services.messages.add received unknown message type '" +
        std::string( name ) + "'" );
}

void add_script_message(
    ccb::sim::WorldRuntime *const world,
    const std::string &message,
    const sol::optional<std::string> &requested_type )
{
    if( message.size() > maximum_message_bytes ) {
        throw std::invalid_argument(
            "services.messages.add message exceeds 8192 bytes" );
    }
    const game_message_type type = message_type_from_name(
                                       requested_type.value_or( "neutral" ) );
    ccb::sim::messages::push( world, game_message_params( type ), message );
}

sol::table constants_snapshot( sol::this_state lua )
{
    sol::state_view state( lua );
    sol::table body_temperature = state.create_table();
    body_temperature["cold_c"] = units::to_celsius( BODYTEMP_COLD );
    body_temperature["normal_c"] = units::to_celsius( BODYTEMP_NORM );
    body_temperature["hot_c"] = units::to_celsius( BODYTEMP_HOT );

    sol::table lighting = state.create_table();
    lighting["ambient_lit"] = LIGHT_AMBIENT_LIT;

    sol::table result = state.create_table();
    result["body_temperature"] = std::move( body_temperature );
    result["lighting"] = std::move( lighting );
    return result;
}

int random_integer(
    const std::int64_t minimum,
    const std::int64_t maximum,
    const ccb::sim::WorldRuntime *world )
{
    if( minimum < minimum_random_integer ||
        maximum > maximum_random_integer ||
        minimum > maximum ) {
        throw std::invalid_argument(
            "services.random.int requires an ordered range within "
            "-1000000000..1000000000" );
    }
    return ccb::sim::random::range( world, static_cast<int>( minimum ), static_cast<int>( maximum ) );
}

bool random_chance(
    const std::int64_t numerator,
    const std::int64_t denominator,
    const ccb::sim::WorldRuntime *world )
{
    if( denominator <= 0 ||
        denominator > maximum_random_denominator ||
        numerator < 0 ||
        numerator > denominator ) {
        throw std::invalid_argument(
            "services.random.chance requires 0 <= numerator <= denominator "
            "<= 1000000000" );
    }
    return ccb::sim::random::ratio(
               world,
               static_cast<double>( numerator ),
               static_cast<double>( denominator ) );
}

std::string option_string( const std::string &name,
                           const ccb::sim::WorldRuntime *world )
{
    options_manager *const opts = world != nullptr ? world->options() : nullptr;
    if( name.empty() || name.size() > 128 ||
        name.find( '\0' ) != std::string::npos ||
        !options_manager::has_option( opts, name ) ) {
        throw std::invalid_argument(
            "services.options.get requires an existing option name within 128 bytes" );
    }
    return options_manager::get_option<std::string>( opts, name );
}

double random_real( const double minimum, const double maximum,
                    const ccb::sim::WorldRuntime *world )
{
    if( !std::isfinite( minimum ) || !std::isfinite( maximum ) ||
        minimum < -maximum_random_real ||
        maximum > maximum_random_real ||
        minimum > maximum ) {
        throw std::invalid_argument(
            "services.random.real requires a finite ordered range within "
            "-1000000000..1000000000" );
    }
    return rng_float( world, minimum, maximum );
}

void validate_mod_id_text(
    const std::string &id, const std::string_view api_name )
{
    if( id.empty() || id.size() > 256 ||
        std::any_of( id.begin(), id.end(),
                     []( const unsigned char ch ) {
        return ch < 0x20U || ch == 0x7fU;
    } ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " id must contain 1 to 256 non-control bytes" );
    }
}

WORLD *resolve_current_world( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    if( world->current_world() != nullptr ) {
        return world->current_world();
    }
    return world->worlds() != nullptr ? world->worlds()->current_world : nullptr;
}

bool mod_is_active( const std::string &id, const ccb::sim::WorldRuntime *world )
{
    validate_mod_id_text( id, "services.mods.is_active" );
    const WORLD *cur_world = resolve_current_world( world );
    if( cur_world == nullptr ) {
        return false;
    }
    const mod_id requested( id );
    const std::vector<mod_id> &active = cur_world->active_mod_order;
    return std::find(
               active.begin(), active.end(), requested ) !=
           active.end();
}

sol::table active_mods( sol::this_state lua, const ccb::sim::WorldRuntime *world )
{
    sol::state_view state( lua );
    const WORLD *cur_world = resolve_current_world( world );
    const std::vector<mod_id> empty;
    const std::vector<mod_id> &active =
        cur_world != nullptr ? cur_world->active_mod_order : empty;
    sol::table items = state.create_table(
                           static_cast<int>( active.size() ), 0 );
    for( std::size_t index = 0; index < active.size(); ++index ) {
        items[index + 1] = active[index].str();
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = active.size();
    result["world_active"] = cur_world != nullptr;
    return result;
}

// Matches enum safe_mode_type in domains/game/game_types.h (0=OFF, 1=ON, 2=STOP).
constexpr int safe_mode_off = 0;
constexpr int safe_mode_on = 1;
constexpr int safe_mode_stop = 2;

std::string safe_mode_name( const int mode )
{
    switch( mode ) {
        case safe_mode_off:
            return "off";
        case safe_mode_on:
            return "on";
        case safe_mode_stop:
            return "triggered";
    }
    return "unknown";
}

sol::table safety_snapshot( sol::this_state lua, const ccb::sim::WorldRuntime *world )
{
    sol::state_view state( lua );
    if( world == nullptr || world->primary_avatar() == nullptr || world->sim_ops() == nullptr ) {
        throw std::runtime_error(
            "services.safety.snapshot requires an active game" );
    }
    static constexpr std::array<std::string_view, 9> direction_names = {
        "north", "northeast", "east", "southeast", "south",
        "southwest", "west", "northwest", "local"
    };
    const ccb::sim::MonsterVisibleSummary visible =
        world->sim_ops()->monster_visible_summary();
    sol::table directions = state.create_table( 9, 0 );
    for( std::size_t index = 0;
         index < direction_names.size(); ++index ) {
        sol::table direction = state.create_table();
        direction["id"] = std::string( direction_names[index] );
        direction["monster_groups"] = visible.directions[index].monster_groups;
        direction["monsters"] = visible.directions[index].monsters;
        direction["npcs"] = visible.directions[index].npcs;
        direction["dangerous"] = visible.directions[index].dangerous;
        directions[index + 1] = std::move( direction );
    }
    sol::table result = state.create_table();
    const int safe_mode = world->sim_ops()->safe_mode_value();
    result["mode"] = safe_mode_name( safe_mode );
    result["triggered"] = safe_mode == safe_mode_stop;
    result["dangerous_in_proximity"] = visible.dangerous_in_proximity;
    result["newly_seen"] = visible.newly_seen;
    result["directions"] = std::move( directions );
    return result;
}

} // namespace

void install_world_info_api(
    sol::table &services,
    std::function<void()> require_read,
    std::function<void()> require_actions,
    std::function<bool()> has_active_callback,
    std::function<ccb::sim::WorldRuntime *()> world_runtime )
{
    sol::state_view state( services.lua_state() );

    sol::table messages = state.create_table();
    messages.set_function(
        "recent",
        [require_read, world_runtime](
            sol::this_state lua,
            const sol::optional<std::int64_t> &limit ) {
        require_read();
        return recent_messages( lua, world_runtime ? world_runtime() : nullptr, limit );
    } );
    messages.set_function(
        "add",
        [require_actions, has_active_callback, world_runtime](
            const std::string & message,
            const sol::optional<std::string> &type ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.messages.add" );
        add_script_message( world_runtime ? world_runtime() : nullptr, message, type );
    } );
    services["messages"] = std::move( messages );

    sol::table constants = state.create_table();
    constants.set_function(
        "snapshot",
        [require_read]( sol::this_state lua ) {
        require_read();
        return constants_snapshot( lua );
    } );
    services["constants"] = std::move( constants );

    sol::table random = state.create_table();
    random.set_function(
        "int",
        [require_read, has_active_callback, world_runtime](
            const std::int64_t minimum,
            const std::int64_t maximum ) {
        require_read();
        require_hook_registry_purity( active_hook_registry().get(), "services.random.int" );
        require_active_callback(
            has_active_callback, "services.random.int" );
        return random_integer( minimum, maximum, world_runtime ? world_runtime() : nullptr );
    } );
    random.set_function(
        "chance",
        [require_read, has_active_callback, world_runtime](
            const std::int64_t numerator,
            const std::int64_t denominator ) {
        require_read();
        require_hook_registry_purity( active_hook_registry().get(), "services.random.chance" );
        require_active_callback(
            has_active_callback, "services.random.chance" );
        return random_chance( numerator, denominator, world_runtime ? world_runtime() : nullptr );
    } );
    random.set_function(
        "real",
        [require_read, has_active_callback, world_runtime](
            const double minimum,
            const double maximum ) {
        require_read();
        require_hook_registry_purity( active_hook_registry().get(), "services.random.real" );
        require_active_callback(
            has_active_callback, "services.random.real" );
        return random_real( minimum, maximum, world_runtime ? world_runtime() : nullptr );
    } );
    services["random"] = std::move( random );

    sol::table options = state.create_table();
    options.set_function(
        "get",
        [require_read, world_runtime]( const std::string & name ) {
        require_read();
        return option_string( name, world_runtime ? world_runtime() : nullptr );
    } );
    services["options"] = std::move( options );

    sol::table mods = state.create_table();
    mods.set_function(
        "is_active",
        [require_read, world_runtime]( const std::string & id ) {
        require_read();
        return mod_is_active( id, world_runtime ? world_runtime() : nullptr );
    } );
    mods.set_function(
        "active",
        [require_read, world_runtime]( sol::this_state lua ) {
        require_read();
        return active_mods( lua, world_runtime ? world_runtime() : nullptr );
    } );
    services["mods"] = std::move( mods );

    sol::table safety = state.create_table();
    safety.set_function(
        "snapshot",
        [require_read, world_runtime]( sol::this_state lua ) {
        require_read();
        return safety_snapshot( lua, world_runtime ? world_runtime() : nullptr );
    } );
    services["safety"] = std::move( safety );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
