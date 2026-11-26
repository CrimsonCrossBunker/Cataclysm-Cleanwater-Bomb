#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_interaction.h"

extern "C" {
#include <lua.h>
}
#include <translation.h>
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

#include "action.h"
#include "avatar.h"
#include "cached_options.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "game.h"
#include "lua_platform_bindings_coords.h"
#include "map.h"
#include "overmap_ui.h"
#include "point.h"
#include "scripting/lua_platform/interaction/interaction_ui_bridge.h"
#include "sounds.h"
#include "units.h"

#include "scripting/lua_platform/interaction/interaction_internal.h"

namespace cata::lua_platform
{
using namespace interaction_detail;

namespace
{
sol::object choose_adjacent_position(
    sol::this_state lua, const std::string &message,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_adjacent" );
    map &here = require_active_map(
                    "services.targeting.choose_adjacent" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return absolute_selection(
               sol::state_view( lua ), here,
               choose_adjacent( message, allow_vertical ) );
}

sol::object choose_direction_offset(
    sol::this_state lua, const std::string &message,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_direction" );
    require_active_map( "services.targeting.choose_direction" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return relative_selection(
               sol::state_view( lua ),
               choose_direction( message, allow_vertical ) );
}

sol::object look_around_position( sol::this_state lua )
{
    map &here = require_active_map(
                    "services.targeting.look_around" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return absolute_selection(
               sol::state_view( lua ), here, g->look_around() );
}

sol::object choose_map_square(
    sol::this_state lua, const std::string &message,
    const sol::optional<script_tripoint_coord> &requested_center,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_map_square" );
    map &here = require_active_map(
                    "services.targeting.choose_map_square" );
    avatar &player = get_avatar();
    tripoint_bub_ms center =
        player.pos_bub( here ) + player.view_offset;
    if( requested_center ) {
        center = require_loaded_position(
                     here, *requested_center,
                     "services.targeting.choose_map_square" );
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return absolute_selection(
               sol::state_view( lua ), here,
               choose_map_square_ui( center, message, allow_vertical ) );
}

sol::object choose_visible_map_square(
    sol::this_state lua, const std::string &message,
    const int range )
{
    require_target_prompt(
        message, "message",
        "services.targeting.choose_visible_map_square" );
    map &here = require_active_map(
                    "services.targeting.choose_visible_map_square" );
    if( range < 0 || range > maximum_targeting_range ) {
        throw std::invalid_argument(
            "services.targeting.choose_visible_map_square range must be within 0..1000" );
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    const std::optional<tripoint_bub_ms> picked =
        choose_visible_map_square_ui( message, range );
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
    sol::this_state lua, const std::string &message,
    const sol::optional<script_tripoint_coord> &requested_center,
    const sol::optional<int> &requested_distance )
{
    constexpr std::string_view api_name =
        "services.targeting.choose_overmap_point";
    require_target_prompt(
        message, "message", api_name );
    require_active_map( api_name );
    const tripoint_abs_omt center = requested_center ?
                                    require_overmap_center(
                                        *requested_center,
                                        std::string( api_name ) ) :
                                    get_avatar().pos_abs_omt();
    const int distance = requested_distance.value_or(
                             std::numeric_limits<int>::max() );
    if( distance < 0 ||
        ( requested_distance &&
          distance > maximum_targeting_range ) ) {
        throw std::invalid_argument(
            "services.targeting.choose_overmap_point distance must be within 0..1000" );
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object(
                   sol::state_view( lua ), sol::nil );
    }
    if( requested_distance ) {
        ui::omap::range_mark( center, distance );
    }
    const tripoint_abs_omt selected =
        ui::omap::choose_point(
            message, center, false, distance );
    if( requested_distance ) {
        ui::omap::range_mark( center, distance, false );
    }
    if( selected == tripoint_abs_omt::invalid ) {
        return sol::make_object(
                   sol::state_view( lua ), sol::nil );
    }
    return sol::make_object(
               sol::state_view( lua ),
               script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::overmap_terrain,
                   selected.raw() ) );
}

sol::object choose_area(
    sol::this_state lua, const std::string &message,
    const sol::optional<script_tripoint_coord> &requested_start,
    const bool allow_vertical )
{
    require_target_prompt(
        message, "message", "services.targeting.choose_area" );
    map &here = require_active_map(
                    "services.targeting.choose_area" );
    avatar &player = get_avatar();
    tripoint_bub_ms center =
        player.pos_bub( here ) + player.view_offset;
    if( requested_start ) {
        center = require_loaded_position(
                     here, *requested_start,
                     "services.targeting.choose_area" );
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }

    const std::optional<std::pair<tripoint_bub_ms, tripoint_bub_ms>> bounds =
        choose_area_ui( center, message, allow_vertical );
    sol::state_view state( lua );
    if( !bounds ) {
        return sol::make_object( state, sol::nil );
    }

    const tripoint_bub_ms minimum(
        std::min( bounds->first.x(), bounds->second.x() ),
        std::min( bounds->first.y(), bounds->second.y() ),
        std::min( bounds->first.z(), bounds->second.z() ) );
    const tripoint_bub_ms maximum(
        std::max( bounds->first.x(), bounds->second.x() ),
        std::max( bounds->first.y(), bounds->second.y() ),
        std::max( bounds->first.z(), bounds->second.z() ) );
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
    sol::this_state lua, const std::string &message,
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
                    "services.targeting.choose_adjacent_for_action" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return absolute_selection(
               sol::state_view( lua ), here,
               choose_adjacent_highlight(
                   here, message, failure_message, action,
                   allow_vertical, allow_autoselect ) );
}

sol::object choose_adjacent_where(
    sol::this_state lua, const std::string &message,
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
                    "services.targeting.choose_adjacent_where" );
    const tripoint_bub_ms center =
        get_avatar().pos_bub( here );
    const std::vector<tripoint_bub_ms> candidates =
        read_adjacent_candidates(
            here, requested_candidates, center,
            "services.targeting.choose_adjacent_where" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return absolute_selection(
               sol::state_view( lua ), here,
               choose_adjacent_highlight(
                   here, message, failure_message,
    [&candidates]( const tripoint_bub_ms & position ) {
        return std::binary_search(
                   candidates.begin(), candidates.end(), position );
    },
    allow_vertical, allow_autoselect ) );
}

sol::object choose_adjacent_where_at(
    sol::this_state lua,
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
    map &here = require_active_map( api_name );
    const tripoint_bub_ms center =
        require_loaded_position(
            here, requested_center,
            std::string( api_name ) );
    const std::vector<tripoint_bub_ms> candidates = requested_candidates ?
        read_adjacent_candidates( here, *requested_candidates, center, std::string( api_name ) ) :
        std::vector<tripoint_bub_ms>();
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return sol::make_object( sol::state_view( lua ), sol::nil );
    }
    return absolute_selection(
               sol::state_view( lua ), here,
               choose_adjacent_highlight(
                   here, center, message, failure_message,
    [&candidates, &requested_candidates]( const tripoint_bub_ms & position ) {
        return !requested_candidates || std::binary_search(
                   candidates.begin(), candidates.end(), position );
    },
    allow_vertical, allow_autoselect ) );
}

bool confirm_interaction( const std::string &message )
{
    require_target_prompt(
        message, "message", "services.interaction.confirm" );
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "lua_platform_interaction::confirm", message ) ) {
        return *ans;
    }
    return confirm_interaction_ui( message );
}

sol::table input_interaction_text(
    sol::this_state lua, const sol::object &title,
    const sol::optional<sol::table> &requested_options )
{
    std::string entered;
    bool accepted = false;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const sol::object label = read_interaction_text_provider( title, "title" );
        const text_input_options options = read_text_input_options( requested_options );
        const std::string title_text = evaluate_interaction_text( label, "title" );
        evaluate_interaction_text( options.description, "description" );
        evaluate_interaction_text( options.identifier, "identifier" );
        if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                "lua_platform_interaction::input_text", title_text, options.default_text ) ) {
            entered = *res;
            accepted = true;
        } else {
            entered = options.default_text;
            accepted = false;
        }
    } else {
        const prepared_text_input_spec spec = parse_interaction_text_input_spec(
                title, requested_options );
        std::tie( entered, accepted ) = run_text_input_popup_ui( spec );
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
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<double> val = ccb::core::try_headless_number_input(
                "lua_platform_interaction::input_number",
                description, static_cast<double>( default_value ) ) ) {
            if( std::isfinite( *val ) &&
                *val >= static_cast<double>( std::numeric_limits<int>::min() ) &&
                *val <= static_cast<double>( std::numeric_limits<int>::max() ) ) {
                entered = static_cast<int>( *val );
                accepted = true;
            }
        }
    } else {
        std::tie( entered, accepted ) = run_number_input_popup_ui( description, default_value );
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
    int selected = -1;
    std::string selected_id;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<prepared_interaction_choice> choices =
            read_interaction_choices( requested_entries );
        const interaction_choice_options options =
            read_interaction_choice_options( requested_options );
        std::vector<ccb::core::ui_prompt_option> prompt_options;
        prompt_options.reserve( choices.size() );
        for( std::size_t index = 0; index < choices.size(); ++index ) {
            prompt_options.push_back( {
                static_cast<int>( index ),
                choices[index].id,
                choices[index].label,
                choices[index].enabled
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "lua_platform_interaction::choose", options.title, prompt_options,
                options.allow_cancel ) ) {
            if( *chosen >= 0 && static_cast<std::size_t>( *chosen ) < choices.size() &&
                choices[static_cast<std::size_t>( *chosen )].enabled ) {
                selected = *chosen;
                selected_id = choices[static_cast<std::size_t>( *chosen )].id;
            }
        }
    } else if( test_mode ) {
        const std::vector<prepared_interaction_choice> choices =
            read_interaction_choices( requested_entries );
        const interaction_choice_options options =
            read_interaction_choice_options( requested_options );
        if( !options.allow_cancel ) {
            const auto first = std::find_if( choices.begin(), choices.end(),
            []( const prepared_interaction_choice & choice ) {
                return choice.enabled;
            } );
            if( first != choices.end() ) {
                selected = static_cast<int>( first - choices.begin() );
                selected_id = first->id;
            }
        }
    } else {
        const prepared_interaction_menu_spec spec = parse_interaction_menu_spec(
                requested_entries, requested_options );
        const int chosen = run_interaction_menu_ui( spec );
        if( chosen >= 0 && chosen < static_cast<int>( spec.choices.size() ) ) {
            selected = chosen;
            selected_id = spec.choices[static_cast<std::size_t>( selected )].id;
        }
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

} // namespace
void install_game_interaction_api(
    sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback )
{
    sol::state_view state( services.lua_state() );

    sol::table interaction = state.create_table();
    interaction.set_function(
        "confirm",
        [require_actions, has_active_callback](
    const std::string & message ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.interaction.confirm" );
        return confirm_interaction( message );
    } );
    interaction.set_function(
        "input_text",
        [require_actions, has_active_callback](
            sol::this_state lua, const sol::object & title,
    const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.interaction.input_text" );
        return input_interaction_text(
                   lua, title, options );
    } );
    interaction.set_function(
        "input_number",
        [require_actions, has_active_callback](
            sol::this_state lua,
            const std::string & description,
    const int default_value ) {
        require_actions();
        require_active_callback(
            has_active_callback,
            "services.interaction.input_number" );
        return input_interaction_number(
                   lua, description, default_value );
    } );
    interaction.set_function(
        "choose",
        [require_actions, has_active_callback](
            sol::this_state lua, const sol::table & entries,
    const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.interaction.choose" );
        return choose_interaction_entry(
                   lua, entries, options );
    } );
    services["interaction"] = std::move( interaction );

    sol::table sound = state.create_table();
    sound.set_function(
        "play",
        [require_actions, has_active_callback](
            const std::string_view id, const std::string_view variant,
    const int volume, const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.sound.play" );
        play_variant_sound( id, variant, volume, options );
    } );
    sound.set_function(
        "play_ambient",
        [require_actions, has_active_callback](
            const std::string_view id, const std::string_view variant,
    const int volume, const sol::optional<sol::table> &options ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.sound.play_ambient" );
        play_ambient_sound( id, variant, volume, options );
    } );
    sound.set_function(
        "emit",
        [require_actions, has_active_callback](
            const script_tripoint_coord & position,
            const int volume, const std::string & category,
            const std::string & description,
            const sol::optional<bool> &ambient,
            const sol::optional<std::string> &id,
    const sol::optional<std::string> &variant ) {
        require_actions();
        require_active_callback(
            has_active_callback, "services.sound.emit" );
        emit_gameplay_sound(
            position, volume, category, description,
            ambient, id, variant );
    } );
    sound.set_function(
        "channels",
    [require_actions]( sol::this_state lua ) {
        require_actions();
        sol::state_view lua_state( lua );
        sol::table result = lua_state.create_table(
                                static_cast<int>( ambient_channel_names.size() ), 0 );
        for( std::size_t index = 0;
             index < ambient_channel_names.size(); ++index ) {
            result[index + 1] =
                std::string( ambient_channel_names[index].first );
        }
        return result;
    } );
    services["sound"] = std::move( sound );

    const auto authorize = [
                               require_actions,
                               has_active_callback
    ]( const std::string_view api_name ) {
        require_actions();
        require_active_callback(
            has_active_callback, api_name );
    };
    sol::table targeting = state.create_table();
    targeting.set_function(
        "choose_adjacent",
        [authorize](
            sol::this_state lua, const std::string & message,
    const sol::optional<bool> &allow_vertical ) {
        authorize( "services.targeting.choose_adjacent" );
        return choose_adjacent_position(
                   lua, message, allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "choose_direction",
        [authorize](
            sol::this_state lua, const std::string & message,
    const sol::optional<bool> &allow_vertical ) {
        authorize( "services.targeting.choose_direction" );
        return choose_direction_offset(
                   lua, message, allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "look_around",
    [authorize]( sol::this_state lua ) {
        authorize( "services.targeting.look_around" );
        return look_around_position( lua );
    } );
    targeting.set_function(
        "choose_map_square",
        [authorize](
            sol::this_state lua, const std::string & message,
            const sol::optional<script_tripoint_coord> &center,
    const sol::optional<bool> &allow_vertical ) {
        authorize( "services.targeting.choose_map_square" );
        return choose_map_square(
                   lua, message, center,
                   allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "choose_visible_map_square",
        [authorize](
            sol::this_state lua, const std::string & message,
    const int range ) {
        authorize(
            "services.targeting.choose_visible_map_square" );
        return choose_visible_map_square(
                   lua, message, range );
    } );
    targeting.set_function(
        "choose_overmap_point",
        [authorize](
            sol::this_state lua, const std::string & message,
            const sol::optional<script_tripoint_coord> &center,
    const sol::optional<int> &distance ) {
        authorize( "services.targeting.choose_overmap_point" );
        return choose_overmap_point(
                   lua, message, center, distance );
    } );
    targeting.set_function(
        "choose_area",
        [authorize](
            sol::this_state lua, const std::string & message,
            const sol::optional<script_tripoint_coord> &start,
    const sol::optional<bool> &allow_vertical ) {
        authorize( "services.targeting.choose_area" );
        return choose_area(
                   lua, message, start,
                   allow_vertical.value_or( false ) );
    } );
    targeting.set_function(
        "choose_adjacent_for_action",
        [authorize](
            sol::this_state lua, const std::string & message,
            const std::string & failure_message,
            const std::string & action,
            const sol::optional<bool> &allow_vertical,
    const sol::optional<bool> &allow_autoselect ) {
        authorize(
            "services.targeting.choose_adjacent_for_action" );
        return choose_adjacent_for_action(
                   lua, message, failure_message, action,
                   allow_vertical.value_or( false ),
                   allow_autoselect.value_or( true ) );
    } );
    targeting.set_function(
        "choose_adjacent_where",
        [authorize](
            sol::this_state lua, const std::string & message,
            const std::string & failure_message,
            const sol::table & candidates,
            const sol::optional<bool> &allow_vertical,
    const sol::optional<bool> &allow_autoselect ) {
        authorize( "services.targeting.choose_adjacent_where" );
        return choose_adjacent_where(
                   lua, message, failure_message, candidates,
                   allow_vertical.value_or( false ),
                   allow_autoselect.value_or( true ) );
    } );
    targeting.set_function(
        "choose_adjacent_where_at",
        [authorize](
            sol::this_state lua,
            const script_tripoint_coord & center,
            const std::string & message,
            const std::string & failure_message,
            const sol::optional<sol::table> &candidates,
            const sol::optional<bool> &allow_vertical,
    const sol::optional<bool> &allow_autoselect ) {
        authorize(
            "services.targeting.choose_adjacent_where_at" );
        return choose_adjacent_where_at(
                   lua, center, message, failure_message,
                   candidates,
                   allow_vertical.value_or( false ),
                   allow_autoselect.value_or( true ) );
    } );
    services["targeting"] = std::move( targeting );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
