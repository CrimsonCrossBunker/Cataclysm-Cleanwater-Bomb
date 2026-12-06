#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_time.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "domains/systems/calendar.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/systems/timed_event.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

namespace
{

std::string season_id( const season_type season )
{
    static constexpr std::array<std::string_view, NUM_SEASONS> names = {
        "spring", "summer", "autumn", "winter"
    };
    const int index = static_cast<int>( season );
    return index >= 0 &&
           index < static_cast<int>( names.size() ) ?
           std::string(
               names[static_cast<std::size_t>( index )] ) :
           "unknown";
}

std::string moon_phase_id( const moon_phase phase )
{
    static constexpr std::array<std::string_view, MOON_PHASE_MAX> names = {
        "new",
        "waxing_crescent",
        "waxing_half",
        "waxing_gibbous",
        "full",
        "waning_gibbous",
        "waning_half",
        "waning_crescent"
    };
    const int index = static_cast<int>( phase );
    return index >= 0 &&
           index < static_cast<int>( names.size() ) ?
           std::string(
               names[static_cast<std::size_t>( index )] ) :
           "unknown";
}

std::int64_t turn_number(
    const time_point &point )
{
    return to_turn<std::int64_t>( point );
}

std::int64_t duration_turns(
    const time_duration &duration )
{
    return to_turns<std::int64_t>( duration );
}

void require_snapshot_point(
    const time_point &point,
    const std::string_view api_name )
{
    const std::int64_t turn =
        turn_number( point );
    if( turn <
        turn_number( calendar::turn_zero ) ||
        turn >
        turn_number( calendar::turn_max ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
        " point must be within turn_zero..turn_max" );
    }
}

sol::table snapshot_season(
    sol::state_view lua,
    const ccb::sim::WorldRuntime *const world,
    const season_type season,
    const time_point &point )
{
    sol::table result =
        lua.create_table();
    result["id"] =
        season_id( season );
    result["index"] =
        static_cast<int>( season );
    result["name"] =
        calendar::name_season( season );
    result["day"] =
        day_of_season<int>( world, point ) + 1;
    return result;
}

sol::table snapshot_point(
    sol::state_view lua,
    const ccb::sim::WorldRuntime *const world,
    const time_point &point )
{
    require_snapshot_point(
        point, "services.time.snapshot" );
    const season_type season =
        season_of_year( world, point );
    const std::int64_t point_turn =
        turn_number( point );
    const std::int64_t season_turns =
        duration_turns(
            calendar::season_length( world ) );
    const std::int64_t year_turns =
        duration_turns(
            calendar::year_length( world ) );
    const std::int64_t year_offset =
        duration_turns(
            calendar::turn_zero_offset( world ) );
    const std::int64_t day_turns =
        duration_turns( 1_days );
    const std::int64_t day_of_year =
        ( point_turn + year_offset ) %
        year_turns / day_turns;

    sol::table result =
        lua.create_table();
    result["point"] =
        script_time_point::from_native(
            point, world );
    result["turn"] =
        point_turn;
    result["display"] =
        ::to_string( world, point );
    result["time_of_day"] =
        to_string_time_of_day( point );
    result["year"] =
        ( point_turn + year_offset ) /
        year_turns + 1;
    result["day_of_year"] =
        day_of_year + 1;
    result["second"] =
        static_cast<int>(
            point_turn % 60 );
    result["minute"] =
        minute_of_hour<int>( point );
    result["hour"] =
        hour_of_day<int>( point );
    result["season"] =
        snapshot_season(
            lua, world, season, point );
    result["moon_phase"] =
        moon_phase_id(
            get_moon_phase( world, point ) );
    result["is_day"] =
        is_day( world, point );
    result["is_night"] =
        is_night( world, point );
    result["is_dawn"] =
        is_dawn( world, point );
    result["is_dusk"] =
        is_dusk( world, point );
    result["is_twilight"] =
        is_twilight( world, point );
    result["sunrise"] =
        script_time_point::from_native(
            sunrise( world, point ), world );
    result["sunset"] =
        script_time_point::from_native(
            sunset( world, point ), world );
    result["daylight"] =
        script_time_point::from_native(
            daylight_time( world, point ), world );
    result["nightfall"] =
        script_time_point::from_native(
            night_time( world, point ), world );
    result["noon"] =
        script_time_point::from_native(
            ::noon( point ), world );
    result["turns_since_cataclysm"] =
        point_turn -
        turn_number(
            calendar::start_of_cataclysm_for( world ) );
    result["turns_since_game_start"] =
        point_turn -
        turn_number(
            calendar::start_of_game_for( world ) );
    result["season_turns"] =
        season_turns;
    return result;
}

sol::table calendar_snapshot(
    sol::this_state lua,
    ccb::sim::WorldRuntime *const world )
{
    sol::state_view state( lua );
    sol::table result =
        state.create_table();
    result["now"] =
        snapshot_point(
            state, world, calendar::now( world ) );
    result["turn_zero"] =
        script_time_point::from_native(
            calendar::turn_zero, world );
    result["start_of_cataclysm"] =
        script_time_point::from_native(
            calendar::start_of_cataclysm_for( world ), world );
    result["start_of_game"] =
        script_time_point::from_native(
            calendar::start_of_game_for( world ), world );
    result["season_length"] =
        script_time_duration::from_native(
            calendar::season_length( world ) );
    result["year_length"] =
        script_time_duration::from_native(
            calendar::year_length( world ) );
    result["turn_zero_offset"] =
        script_time_duration::from_native(
            calendar::turn_zero_offset( world ) );
    sol::table initial_season =
        state.create_table();
    const season_type init_season =
        calendar::initial_season_for( world );
    initial_season["id"] =
        season_id(
            init_season );
    initial_season["index"] =
        static_cast<int>(
            init_season );
    initial_season["name"] =
        calendar::name_season(
            init_season );
    result["initial_season"] =
        std::move( initial_season );
    result["eternal_season"] =
        calendar::eternal_season( world );
    result["eternal_day"] =
        calendar::eternal_day( world );
    result["eternal_night"] =
        calendar::eternal_night( world );
    return result;
}

sol::table time_limits(
    sol::this_state lua )
{
    sol::state_view state( lua );
    sol::table result =
        state.create_table();
    result["minimum"] =
        script_time_point::from_native(
            calendar::turn_zero );
    result["maximum"] =
        script_time_point::from_native(
            calendar::turn_max );
    result["minimum_turn"] =
        turn_number(
            calendar::turn_zero );
    result["maximum_turn"] =
        turn_number(
            calendar::turn_max );
    result["set_now_simulates_turns"] =
        false;
    return result;
}

ccb::sim::WorldRuntime &require_world_runtime(
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime,
    const std::string_view api_name )
{
    ccb::sim::WorldRuntime *const world = world_runtime ? world_runtime() : nullptr;
    if( world == nullptr ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " requires an active game" );
    }
    return *world;
}

sol::table set_now(
    sol::this_state lua,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime,
    const script_time_point &requested,
    const sol::optional<script_time_point> &expected )
{
    constexpr std::string_view api_name =
        "services.time.set_now";
    ccb::sim::WorldRuntime &world = require_world_runtime( world_runtime, api_name );
    const time_point target =
        requested.to_native();
    require_snapshot_point(
        target, api_name );
    const time_point previous =
        calendar::now( &world );

    sol::state_view state( lua );
    if( expected &&
        expected->to_native() != previous ) {
        return make_game_error_result(
        state, {
            "conflict",
            "The world clock no longer matches expected"
        } );
    }

    calendar::set_now( world, target );
    sol::table value =
        state.create_table();
    value["previous"] =
        snapshot_point(
            state, &world, previous );
    value["current"] =
        snapshot_point(
            state, &world, calendar::now( &world ) );
    value["delta"] =
        script_time_duration::from(
            turn_number( target ) -
            turn_number( previous ),
            "turn" );
    value["simulated_turns"] =
        false;
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

sol::table advance(
    sol::this_state lua,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime,
    const script_time_duration &duration,
    const sol::optional<script_time_point> &expected )
{
    constexpr std::string_view api_name =
        "services.time.advance";
    ccb::sim::WorldRuntime &world = require_world_runtime( world_runtime, api_name );
    const std::int64_t current =
        turn_number( calendar::now( &world ) );
    const std::int64_t delta =
        duration.turns();
    const std::int64_t minimum =
        turn_number( calendar::turn_zero );
    const std::int64_t maximum =
        turn_number( calendar::turn_max );
    if( delta > maximum - current ||
        delta < minimum - current ) {
        throw std::invalid_argument(
            "services.time.advance would exceed "
            "turn_zero..turn_max" );
    }
    return set_now(
               lua,
               world_runtime,
               script_time_point::from_turn(
                   current + delta ),
               expected );
}

sol::table reschedule_events(
    sol::this_state lua,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime,
    const std::string &key,
    const script_time_duration &duration )
{
    constexpr std::string_view api_name =
        "services.time.reschedule";
    ccb::sim::WorldRuntime &world = require_world_runtime( world_runtime, api_name );
    if( key.size() > 256 || key.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.time.reschedule key must be at most 256 bytes" );
    }
    const std::int64_t turns = duration.turns();
    if( turns < -31536000 || turns > 31536000 ) {
        throw std::invalid_argument(
            "services.time.reschedule duration must be within +/-31536000 turns" );
    }
    const std::size_t matched = static_cast<std::size_t>( std::count_if(
                                    ( *world.timed_events() ).get_all().begin(),
                                    ( *world.timed_events() ).get_all().end(),
    [&key]( const timed_event & event ) {
        return event.key == key;
    } ) );
    ( *world.timed_events() ).set_all( key, duration.to_native() );

    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["key"] = key;
    value["duration"] = duration;
    value["matched"] = matched;
    value["changed"] = matched != 0;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace

void install_time_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    sol::table time =
        services["time"];
    time.set_function( "now", [require_read, world_runtime]() {
        require_read();
        ccb::sim::WorldRuntime *const world = world_runtime ? world_runtime() : nullptr;
        return script_time_point::from_native( calendar::now( world ), world );
    } );
    time.set_function(
        "snapshot",
        [require_read, world_runtime](
            sol::this_state lua,
    const sol::optional<script_time_point> &point ) {
        require_read();
        sol::state_view state( lua );
        ccb::sim::WorldRuntime *const world = world_runtime ? world_runtime() : nullptr;
        return snapshot_point(
                   state,
                   world,
                   point ?
                   point->to_native() :
                   calendar::now( world ) );
    } );
    time.set_function(
        "calendar",
    [require_read, world_runtime]( sol::this_state lua ) {
        require_read();
        ccb::sim::WorldRuntime *const world = world_runtime ? world_runtime() : nullptr;
        return calendar_snapshot( lua, world );
    } );
    time.set_function(
        "limits",
    [require_read]( sol::this_state lua ) {
        require_read();
        return time_limits( lua );
    } );
    time.set_function(
        "set_now",
        [require_write, world_runtime](
            sol::this_state lua,
            const script_time_point & point,
    const sol::optional<script_time_point> &expected ) {
        require_write();
        return set_now(
                   lua, world_runtime, point, expected );
    } );
    time.set_function(
        "advance",
        [require_write, world_runtime](
            sol::this_state lua,
            const script_time_duration & duration,
    const sol::optional<script_time_point> &expected ) {
        require_write();
        return advance(
                   lua, world_runtime, duration, expected );
    } );
    time.set_function(
        "reschedule",
        [require_write, world_runtime]( sol::this_state lua,
                         const std::string & key,
    const script_time_duration & duration ) {
        require_write();
        return reschedule_events( lua, world_runtime, key, duration );
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
