#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_interaction.h"

extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
#include <cstdlib>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "domains/systems/cached_options.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/systems/units.h"

#include "scripting/lua_platform/interaction/interaction_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{
using namespace interaction_detail;

namespace
{
std::optional<tripoint_bub_ms> opt_bub(
    const std::optional<ccb::protocol::world_coord> &coord )
{
    if( !coord ) {
        return std::nullopt;
    }
    return tripoint_bub_ms( coord->x, coord->y, coord->z );
}

std::optional<tripoint_rel_ms> opt_rel(
    const std::optional<ccb::protocol::world_coord> &coord )
{
    if( !coord ) {
        return std::nullopt;
    }
    return tripoint_rel_ms( coord->x, coord->y, coord->z );
}

sol::object choose_adjacent_position(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_adjacent" );
    map &here = require_active_map(
                    world, "services.targeting.choose_adjacent" );
    return absolute_selection(
               sol::state_view( lua ), here,
               opt_bub( ccb::sim::prompts::choose_adjacent_tile( message, allow_vertical ) ) );
}

sol::object choose_direction_offset(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_direction" );
    require_active_map( world, "services.targeting.choose_direction" );
    return relative_selection(
               sol::state_view( lua ),
               opt_rel( ccb::sim::prompts::choose_direction_delta(
                            message, allow_vertical, false ) ) );
}

sol::object look_around_position(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    map &here = require_active_map(
                    world, "services.targeting.look_around" );
    return absolute_selection(
               sol::state_view( lua ), here,
               opt_bub( ccb::sim::prompts::look_around_simple() ) );
}

sol::object choose_map_square(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const sol::optional<script_tripoint_coord> &requested_center,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_map_square" );
    map &here = require_active_map(
                    world, "services.targeting.choose_map_square" );
    Character &player = ( here.world() != nullptr ? here.world()->u() : world->u() );
    tripoint_bub_ms center =
        player.pos_bub( here ) + player.mind().view_offset;
    if( requested_center ) {
        center = require_loaded_position(
                     here, *requested_center,
                     "services.targeting.choose_map_square" );
    }
    return absolute_selection(
               sol::state_view( lua ), here,
               opt_bub( ccb::sim::prompts::choose_scripting_map_square(
                            { center.x(), center.y(), center.z() }, message, allow_vertical ) ) );
}

sol::object choose_visible_map_square(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const int range )
{
    require_target_prompt(
        message, "message",
        "services.targeting.choose_visible_map_square" );
    map &here = require_active_map(
                    world, "services.targeting.choose_visible_map_square" );
    if( range < 0 || range > maximum_targeting_range ) {
        throw std::invalid_argument(
            "services.targeting.choose_visible_map_square range must be within 0..1000" );
    }
    const std::optional<tripoint_bub_ms> picked =
        opt_bub( ccb::sim::prompts::choose_scripting_visible_map_square( message, range ) );
    if( !picked ) {
        return sol::make_object(
                   sol::state_view( lua ), sol::nil );
    }
    return sol::make_object(
               sol::state_view( lua ),
               script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::map_square,
                   here.get_abs( *picked ).raw() ) );
}

tripoint_abs_omt require_overmap_center(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ) {
        throw std::invalid_argument(
            api_name + " center must use absolute coordinates" );
    }
    if( position.native_scale() ==
        coords::scale::overmap_terrain ) {
        return tripoint_abs_omt( position.to_native() );
    }
    if( position.native_scale() ==
        coords::scale::map_square ) {
        return project_to<coords::omt>(
                   tripoint_abs_ms( position.to_native() ) );
    }
    throw std::invalid_argument(
        api_name +
        " center must be an absolute map-square or overmap-terrain Tripoint" );
}

sol::object choose_overmap_point(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const sol::optional<script_tripoint_coord> &requested_center,
    const sol::optional<int> &requested_distance )
{
    constexpr std::string_view api_name =
        "services.targeting.choose_overmap_point";
    require_target_prompt(
        message, "message", api_name );
    map &here = require_active_map( world, api_name );
    const tripoint_abs_omt center = requested_center ?
                                    require_overmap_center(
                                        *requested_center,
                                        std::string( api_name ) ) :
                                    ( here.world() != nullptr ? here.world()->u() : world->u() ).pos_abs_omt();
    const int distance = requested_distance.value_or(
                             std::numeric_limits<int>::max() );
    if( distance < 0 ||
        ( requested_distance &&
          distance > maximum_targeting_range ) ) {
        throw std::invalid_argument(
            "services.targeting.choose_overmap_point distance must be within 0..1000" );
    }
    const std::optional<int> clamped_dist = requested_distance ?
                                            std::optional<int>( distance ) :
                                            std::nullopt;
    const std::optional<ccb::protocol::world_coord> selected =
        ccb::sim::prompts::choose_scripting_overmap_point(
            message, { center.x(), center.y(), center.z() }, clamped_dist );
    if( !selected ) {
        return sol::make_object(
                   sol::state_view( lua ), sol::nil );
    }
    return sol::make_object(
               sol::state_view( lua ),
               script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::overmap_terrain,
                   tripoint( selected->x, selected->y, selected->z ) ) );
}

sol::object choose_area(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const sol::optional<script_tripoint_coord> &requested_start,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_area" );
    map &here = require_active_map(
                    world, "services.targeting.choose_area" );
    Character &player = ( here.world() != nullptr ? here.world()->u() : world->u() );
    tripoint_bub_ms center =
        player.pos_bub( here ) + player.mind().view_offset;
    if( requested_start ) {
        center = require_loaded_position(
                     here, *requested_start,
                     "services.targeting.choose_area" );
    }
    const std::optional<std::pair<ccb::protocol::world_coord, ccb::protocol::world_coord>> bounds =
        ccb::sim::prompts::choose_scripting_area(
            { center.x(), center.y(), center.z() }, message, allow_vertical );
    sol::state_view state( lua );
    if( !bounds ) {
        return sol::make_object( state, sol::nil );
    }

    const tripoint_bub_ms minimum(
        std::min( bounds->first.x, bounds->second.x ),
        std::min( bounds->first.y, bounds->second.y ),
        std::min( bounds->first.z, bounds->second.z ) );
    const tripoint_bub_ms maximum(
        std::max( bounds->first.x, bounds->second.x ),
        std::max( bounds->first.y, bounds->second.y ),
        std::max( bounds->first.z, bounds->second.z ) );
    sol::table result = state.create_table();
    result["first"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square,
                          here.get_abs( minimum ).raw() );
    result["second"] = script_tripoint_coord::from_native(
                           coords::origin::abs, coords::scale::map_square,
                           here.get_abs( maximum ).raw() );
    return sol::make_object( state, std::move( result ) );
}

sol::object choose_adjacent_for_action(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const std::string &failure_message,
    const std::string &action_name,
    const bool allow_vertical,
    const bool allow_autoselect )
{
    require_target_prompt(
        message, "message",
        "services.targeting.choose_adjacent_for_action" );
    require_target_prompt(
        failure_message, "failure_message",
        "services.targeting.choose_adjacent_for_action" );
    const action_id action = look_up_action( action_name );
    if( action == ACTION_NULL ) {
        throw std::invalid_argument(
            "services.targeting.choose_adjacent_for_action received "
            "an unknown action id" );
    }
    map &here = require_active_map(
                    world, "services.targeting.choose_adjacent_for_action" );
    return absolute_selection(
               sol::state_view( lua ), here,
               opt_bub( ccb::sim::prompts::choose_adjacent_highlight_action(
                            here, message, failure_message, action,
                            allow_vertical, allow_autoselect ) ) );
}

sol::object choose_adjacent_where(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &message,
    const std::string &failure_message,
    const sol::table &requested_candidates,
    const bool allow_vertical,
    const bool allow_autoselect )
{
    require_target_prompt(
        message, "message",
        "services.targeting.choose_adjacent_where" );
    require_target_prompt(
        failure_message, "failure_message",
        "services.targeting.choose_adjacent_where" );
    map &here = require_active_map(
                    world, "services.targeting.choose_adjacent_where" );
    const tripoint_bub_ms center =
        ( here.world() != nullptr ? here.world()->u() : world->u() ).pos_bub( here );
    const std::vector<tripoint_bub_ms> candidates =
        read_adjacent_candidates(
            here, requested_candidates, center,
            "services.targeting.choose_adjacent_where" );
    return absolute_selection(
               sol::state_view( lua ), here,
               opt_bub( ccb::sim::prompts::choose_adjacent_highlight_pred(
                            here, message, failure_message,
    [&candidates]( const ccb::protocol::world_coord position ) {
        return std::binary_search(
                   candidates.begin(), candidates.end(),
                   tripoint_bub_ms( position.x, position.y, position.z ) );
    },
    allow_vertical, allow_autoselect ) ) );
}

sol::object choose_adjacent_where_at(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &requested_center,
    const std::string &message,
    const std::string &failure_message,
    const sol::optional<sol::table> &requested_candidates,
    const bool allow_vertical,
    const bool allow_autoselect )
{
    constexpr std::string_view api_name =
        "services.targeting.choose_adjacent_where_at";
    require_target_prompt(
        message, "message", api_name );
    require_target_prompt(
        failure_message, "failure_message", api_name );
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms center =
        require_loaded_position(
            here, requested_center,
            std::string( api_name ) );
    const std::vector<tripoint_bub_ms> candidates = requested_candidates ?
        read_adjacent_candidates( here, *requested_candidates, center, std::string( api_name ) ) :
        std::vector<tripoint_bub_ms>();
    return absolute_selection(
               sol::state_view( lua ), here,
               opt_bub( ccb::sim::prompts::choose_adjacent_highlight_from_pred(
                            here, { center.x(), center.y(), center.z() }, message, failure_message,
    [&candidates, &requested_candidates]( const ccb::protocol::world_coord position ) {
        return !requested_candidates || std::binary_search(
                   candidates.begin(), candidates.end(),
                   tripoint_bub_ms( position.x, position.y, position.z ) );
    },
    allow_vertical, allow_autoselect ) ) );
}

bool confirm_interaction( const std::string &message )
{
    require_target_prompt(
        message, "message", "services.interaction.confirm" );
    return ccb::sim::prompts::confirm_scripting_interaction(
               "lua_platform::confirm", message );
}

sol::table input_interaction_text(
    sol::this_state lua, const sol::object &title,
    const sol::optional<sol::table> &requested_options )
{
    const prepared_text_input_spec parsed = parse_interaction_text_input_spec(
            title, requested_options );
    ccb::sim::prompts::PromptTextInputConfig cfg;
    cfg.width = parsed.width;
    cfg.default_value = parsed.default_text;
    cfg.label = parsed.label;
    cfg.description = parsed.description;
    cfg.identifier = parsed.identifier;
    std::string entered = parsed.default_text;
    bool accepted = false;
    if( const std::optional<std::string> res =
            ccb::sim::prompts::prompt_scripting_text_input(
                "lua_platform::input_text", cfg ) ) {
        entered = *res;
        accepted = true;
    }
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["cancelled"] = !accepted;
    // Native query returns the initial value on cancellation.
    value["value"] = entered;
    return value;
}

sol::table input_interaction_number(
    sol::this_state lua, const std::string &description,
    const int default_value )
{
    require_target_prompt(
        description, "description",
        "services.interaction.input_number" );
    int entered = default_value;
    bool accepted = false;
    if( const std::optional<int> val =
            ccb::sim::prompts::prompt_scripting_number_input(
                "lua_platform::input_number", description, default_value ) ) {
        entered = *val;
        accepted = true;
    }
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["cancelled"] = !accepted;
    value["value"] = accepted ? entered : default_value;
    return value;
}

sol::table choose_interaction_entry(
    sol::this_state lua, const sol::table &requested_entries,
    const sol::optional<sol::table> &requested_options )
{
    const prepared_interaction_menu_spec spec = parse_interaction_menu_spec(
            requested_entries, requested_options );
    int selected = -1;
    std::string selected_id;
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = spec.title;
    cfg.allow_cancel = spec.allow_cancel;
    cfg.hilight_disabled = spec.highlight_disabled;
    cfg.desc_enabled = spec.desc_enabled;
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( spec.choices.size() );
    for( std::size_t idx = 0; idx < spec.choices.size(); ++idx ) {
        const prepared_interaction_choice &c = spec.choices[idx];
        options.emplace_back(
            static_cast<int>( idx ), c.id, c.label, c.enabled,
            c.hotkey.value_or( -1 ), c.description );
    }
    const int chosen = ccb::sim::prompts::choose_scripting_menu(
                           "lua_platform::choose", cfg, options );
    if( chosen >= 0 && static_cast<std::size_t>( chosen ) < spec.choices.size() &&
        spec.choices[static_cast<std::size_t>( chosen )].enabled ) {
        selected = chosen;
        selected_id = spec.choices[static_cast<std::size_t>( chosen )].id;
    }
    const bool accepted = selected >= 0;
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["cancelled"] = !accepted;
    if( accepted ) {
        value["index"] = selected + 1;
        value["id"] = selected_id;
    } else {
        value["index"] = sol::nil;
        value["id"] = sol::nil;
    }
    return value;
}

void register_interaction_service(
    sol::state_view state, sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback )
{
    sol::table interaction = state.create_table();
    interaction.set_function(
        "confirm",
        [require_actions, has_active_callback]( const std::string & message ) {
        require_actions();
        require_active_callback( has_active_callback, "services.interaction.confirm" );
        return confirm_interaction( message );
    } );
    interaction.set_function(
        "input_text",
        [require_actions, has_active_callback](
            sol::this_state lua, const sol::object & title,
    const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback( has_active_callback, "services.interaction.input_text" );
        return input_interaction_text( lua, title, options );
    } );
    interaction.set_function(
        "input_number",
        [require_actions, has_active_callback](
            sol::this_state lua, const std::string & description, const int default_value ) {
        require_actions();
        require_active_callback( has_active_callback, "services.interaction.input_number" );
        return input_interaction_number( lua, description, default_value );
    } );
    interaction.set_function(
        "choose",
        [require_actions, has_active_callback](
            sol::this_state lua, const sol::table & entries,
    const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback( has_active_callback, "services.interaction.choose" );
        return choose_interaction_entry( lua, entries, options );
    } );
    services["interaction"] = std::move( interaction );
}

void register_sound_service(
    sol::state_view state, sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    sol::table sound = state.create_table();
    sound.set_function(
        "play",
        [require_actions, has_active_callback, world_runtime](
            const std::string_view id, const std::string_view variant,
    const int volume, const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback( has_active_callback, "services.sound.play" );
        play_variant_sound(
            world_runtime ? world_runtime() : nullptr,
            id, variant, volume, options );
    } );
    sound.set_function(
        "play_ambient",
        [require_actions, has_active_callback, world_runtime](
            const std::string_view id, const std::string_view variant,
    const int volume, const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback( has_active_callback, "services.sound.play_ambient" );
        play_ambient_sound(
            world_runtime ? world_runtime() : nullptr,
            id, variant, volume, options );
    } );
    sound.set_function(
        "emit",
        [require_actions, has_active_callback, world_runtime](
            const script_tripoint_coord & position,
            const int volume, const std::string & category,
            const std::string & description,
            const sol::optional<bool> &ambient,
            const sol::optional<std::string> &id,
    const sol::optional<std::string> &variant ) {
        require_actions();
        require_active_callback( has_active_callback, "services.sound.emit" );
        emit_gameplay_sound(
            world_runtime ? world_runtime() : nullptr,
            position, volume, category, description, ambient, id, variant );
    } );
    sound.set_function(
        "channels",
    [require_actions]( sol::this_state lua ) {
        require_actions();
        sol::state_view lua_state( lua );
        sol::table result = lua_state.create_table(
                                static_cast<int>( ambient_channel_names.size() ), 0 );
        for( std::size_t index = 0; index < ambient_channel_names.size(); ++index ) {
            result[index + 1] = std::string( ambient_channel_names[index].first );
        }
        return result;
    } );
    services["sound"] = std::move( sound );
}

void register_targeting_position_services(
    sol::table &targeting,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    const auto authorize = [require_actions, has_active_callback, world_runtime](
    const std::string_view api_name ) -> ccb::sim::WorldRuntime * {
        require_actions();
        require_active_callback( has_active_callback, api_name );
        return world_runtime ? world_runtime() : nullptr;
    };
    targeting.set_function(
        "choose_adjacent",
        [authorize]( sol::this_state lua, const std::string & message,
    const sol::optional<bool> &allow_vertical ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_adjacent" );
        return choose_adjacent_position( lua, world, message, allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "choose_direction",
        [authorize]( sol::this_state lua, const std::string & message,
    const sol::optional<bool> &allow_vertical ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_direction" );
        return choose_direction_offset( lua, world, message, allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "look_around",
    [authorize]( sol::this_state lua ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.look_around" );
        return look_around_position( lua, world );
    } );
    targeting.set_function(
        "choose_map_square",
        [authorize]( sol::this_state lua, const std::string & message,
                     const sol::optional<script_tripoint_coord> &center,
    const sol::optional<bool> &allow_vertical ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_map_square" );
        return choose_map_square( lua, world, message, center, allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "choose_visible_map_square",
        [authorize]( sol::this_state lua, const std::string & message, const int range ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_visible_map_square" );
        return choose_visible_map_square( lua, world, message, range );
    } );
    targeting.set_function(
        "choose_overmap_point",
        [authorize]( sol::this_state lua, const std::string & message,
                     const sol::optional<script_tripoint_coord> &center,
    const sol::optional<int> &distance ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_overmap_point" );
        return choose_overmap_point( lua, world, message, center, distance );
    } );
    targeting.set_function(
        "choose_area",
        [authorize]( sol::this_state lua, const std::string & message,
                     const sol::optional<script_tripoint_coord> &start,
    const sol::optional<bool> &allow_vertical ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_area" );
        return choose_area( lua, world, message, start, allow_vertical.value_or( false ) );
    } );
}

void register_targeting_adjacent_services(
    sol::table &targeting,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    const auto authorize = [require_actions, has_active_callback, world_runtime](
    const std::string_view api_name ) -> ccb::sim::WorldRuntime * {
        require_actions();
        require_active_callback( has_active_callback, api_name );
        return world_runtime ? world_runtime() : nullptr;
    };
    targeting.set_function(
        "choose_adjacent_for_action",
        [authorize]( sol::this_state lua, const std::string & message,
                     const std::string & failure_message, const std::string & action,
                     const sol::optional<bool> &allow_vertical,
    const sol::optional<bool> &allow_autoselect ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_adjacent_for_action" );
        return choose_adjacent_for_action(
                   lua, world, message, failure_message, action,
                   allow_vertical.value_or( false ), allow_autoselect.value_or( true ) );
    } );
    targeting.set_function(
        "choose_adjacent_where",
        [authorize]( sol::this_state lua, const std::string & message,
                     const std::string & failure_message, const sol::table & candidates,
                     const sol::optional<bool> &allow_vertical,
    const sol::optional<bool> &allow_autoselect ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_adjacent_where" );
        return choose_adjacent_where(
                   lua, world, message, failure_message, candidates,
                   allow_vertical.value_or( false ), allow_autoselect.value_or( true ) );
    } );
    targeting.set_function(
        "choose_adjacent_where_at",
        [authorize]( sol::this_state lua, const script_tripoint_coord & center,
                     const std::string & message, const std::string & failure_message,
                     const sol::optional<sol::table> &candidates,
                     const sol::optional<bool> &allow_vertical,
    const sol::optional<bool> &allow_autoselect ) {
        ccb::sim::WorldRuntime *world = authorize( "services.targeting.choose_adjacent_where_at" );
        return choose_adjacent_where_at(
                   lua, world, center, message, failure_message, candidates,
                   allow_vertical.value_or( false ), allow_autoselect.value_or( true ) );
    } );
}

} // namespace

void install_game_interaction_api(
    sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    sol::state_view state( services.lua_state() );
    register_interaction_service( state, services, require_actions, has_active_callback );
    register_sound_service(
        state, services, require_actions, has_active_callback, world_runtime );
    sol::table targeting = state.create_table();
    register_targeting_position_services(
        targeting, require_actions, has_active_callback, world_runtime );
    register_targeting_adjacent_services(
        targeting, require_actions, has_active_callback, world_runtime );
    services["targeting"] = std::move( targeting );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void install_game_interaction_api(
    sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback )
{
    install_game_interaction_api(
        services, require_actions, has_active_callback,
    []() -> ccb::sim::WorldRuntime * {
        return nullptr;
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
