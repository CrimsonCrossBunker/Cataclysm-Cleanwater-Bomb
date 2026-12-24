#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_mapgen.h"

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/ret_val.h"

extern "C" {
#include <lua.h>
}
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_scale_constants.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/systems/debug.h"
#include "domains/items/item_group.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/omdata.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/mapgen/mapgen_internal.h"
#include "domains/map/map.h"

namespace cata::lua_platform
{
namespace
{
void invalidate_bubble_cache( const ccb::sim::WorldRuntime *world, const int z )
{
    if( map *bubble = world != nullptr ? world->primary_map() : nullptr ) {
        bubble->invalidate_map_cache( z );
    }
}
} // namespace

std::optional<game_handle_error> validate_mapgen_update_token(
    const mapgen_update_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !token.owner_is_current() ) {
        return game_handle_error{
            "stale_owner",
            "Mapgen update token runtime owner is no longer live"
        };
    }
    if( !token.runtime_matches( runtime_generation ) ) {
        return game_handle_error{
            "stale_runtime",
            "Mapgen update token belongs to a different runtime generation"
        };
    }
    if( !token.world_matches( world_generation ) ) {
        return game_handle_error{
            "stale_world",
            "Mapgen update token belongs to a different world generation"
        };
    }
    if( !token.native_id().is_valid() ||
        !has_update_mapgen_for( token.native_id() ) ) {
        return game_handle_error{
            "invalid_id",
            "Mapgen update token has no valid registered update-mapgen id"
        };
    }
    return std::nullopt;
}
} // namespace cata::lua_platform

namespace cata::lua_platform::mapgen_detail
{
void require_native_mapgen_target_range(
    const tripoint_abs_omt &target, const std::string_view api_name )
{
    const auto require_axis = [api_name]( const int coordinate, const int factor,
    const int maximum_offset, const std::string_view scale_name ) {
        const std::int64_t scaled = static_cast<std::int64_t>( coordinate ) * factor;
        if( scaled < std::numeric_limits<int>::min() ||
            scaled + maximum_offset > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " target cannot be represented across the native " +
                std::string( scale_name ) + " footprint" );
        }
    };
    const int omt_to_sm = coords::map_squares_per( coords::scale::overmap_terrain ) /
                          coords::map_squares_per( coords::scale::submap );
    const int omt_to_ms = coords::map_squares_per( coords::scale::overmap_terrain );
    require_axis( target.x(), omt_to_sm, 1, "submap" );
    require_axis( target.y(), omt_to_sm, 1, "submap" );
    const int omt_map_square_max_offset = omt_to_ms - 1;
    require_axis( target.x(), omt_to_ms, omt_map_square_max_offset, "map-square" );
    require_axis( target.y(), omt_to_ms, omt_map_square_max_offset, "map-square" );
}

std::optional<game_handle_error> read_mapgen_apply_options(
    const sol::optional<sol::object> &requested,
    mapgen_apply_options &result )
{
    constexpr std::string_view api_name = "services.mapgen.apply";
    if( !requested ) {
        return std::nullopt;
    }
    if( requested->get_type() != sol::type::table ) {
        return game_handle_error{
            "invalid_options",
            std::string( api_name ) + " options must be a table"
        };
    }

    const sol::table options = requested->as<sol::table>();
    for( const auto &entry : options ) {
        if( entry.first.get_type() != sol::type::string ) {
            return game_handle_error{
                "invalid_options",
                std::string( api_name ) + " option keys must be strings"
            };
        }
        const std::string key = entry.first.as<std::string>();
        const sol::object value = entry.second;
        if( key == "mirror_horizontal" ||
            key == "mirror_vertical" ||
            key == "cancel_on_collision" ) {
            if( !value.is<bool>() ) {
                return game_handle_error{
                    "invalid_options",
                    std::string( api_name ) + " option '" + key +
                    "' must be a boolean"
                };
            }
            const bool enabled = value.as<bool>();
            if( key == "mirror_horizontal" ) {
                if( enabled ) {
                    return game_handle_error{
                        "unsupported_transform",
                        std::string( api_name ) +
                        " option 'mirror_horizontal' only supports false"
                    };
                }
                result.mirror_horizontal = enabled;
            } else if( key == "mirror_vertical" ) {
                if( enabled ) {
                    return game_handle_error{
                        "unsupported_transform",
                        std::string( api_name ) +
                        " option 'mirror_vertical' only supports false"
                    };
                }
                result.mirror_vertical = enabled;
            } else if( !enabled ) {
                return game_handle_error{
                    "invalid_options",
                    std::string( api_name ) +
                    " option 'cancel_on_collision' must be true"
                };
            }
        } else if( key == "rotation" ) {
            if( !value.is<lua_Integer>() ) {
                return game_handle_error{
                    "invalid_options",
                    std::string( api_name ) +
                    " option 'rotation' must be an integer"
                };
            }
            const lua_Integer rotation = value.as<lua_Integer>();
            if( rotation != 0 ) {
                return game_handle_error{
                    "unsupported_transform",
                    std::string( api_name ) +
                    " option 'rotation' only supports 0"
                };
            }
            result.rotation = static_cast<int>( rotation );
        } else {
            return game_handle_error{
                "invalid_options",
                std::string( api_name ) +
                " received unknown option '" + key + "'"
            };
        }
    }
    return std::nullopt;
}

bool mapgen_transaction_has_footprint(
    const platform_mapgen_transaction_footprint &footprint )
{
    return footprint.max_submap_x >= footprint.min_submap_x &&
           footprint.max_submap_y >= footprint.min_submap_y &&
           footprint.max_z >= footprint.min_z;
}

sol::table mapgen_transaction_footprint_value(
    sol::state_view state,
    const platform_mapgen_transaction_footprint &footprint )
{
    sol::table result = state.create_table();
    result["min_submap_x"] = footprint.min_submap_x;
    result["max_submap_x"] = footprint.max_submap_x;
    result["min_submap_y"] = footprint.min_submap_y;
    result["max_submap_y"] = footprint.max_submap_y;
    result["min_z"] = footprint.min_z;
    result["max_z"] = footprint.max_z;
    result["complete_omt_z_stack"] = footprint.complete_omt_z_stack;
    return result;
}

const char *mapgen_transaction_state_name(
    const platform_mapgen_transaction_state state )
{
    switch( state ) {
        case platform_mapgen_transaction_state::committed:
            return "committed";
        case platform_mapgen_transaction_state::rejected:
            return "rejected";
        case platform_mapgen_transaction_state::rolled_back:
            return "rolled_back";
        case platform_mapgen_transaction_state::rollback_failed:
            return "rollback_failed";
    }
    return "rejected";
}

sol::table mapgen_transaction_value(
    sol::state_view state,
    const overmap_tile_token &target,
    const mapgen_update_token &update,
    const platform_mapgen_transaction_report &report )
{
    sol::table value = state.create_table();
    value["state"] = mapgen_transaction_state_name( report.state );
    value["code"] = report.code;
    value["message"] = report.message;
    if( mapgen_transaction_has_footprint( report.footprint ) ) {
        value["footprint"] = mapgen_transaction_footprint_value(
                                 state, report.footprint );
    }
    value["target"] = target;
    value["update"] = update;
    return value;
}

sol::table mapgen_transaction_error(
    const sol::state_view &state,
    const overmap_tile_token &target,
    const mapgen_update_token &update,
    const platform_mapgen_transaction_report &report )
{
    sol::table result = make_game_error_result( state, {
        report.code.empty() ? "mapgen_rejected" : report.code,
        report.message
    } );
    result["error"]["state"] = mapgen_transaction_state_name( report.state );
    result["error"]["target"] = target;
    result["error"]["update"] = update;
    if( mapgen_transaction_has_footprint( report.footprint ) ) {
        result["error"]["footprint"] = mapgen_transaction_footprint_value(
                                           state, report.footprint );
    }
    return result;
}

sol::table apply_mapgen_update(
    sol::this_state lua,
    const sol::object &requested_target,
    const sol::object &requested_update,
    const sol::optional<sol::object> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write )
{
    sol::state_view state( lua );
    if( !requested_target.is<overmap_tile_token>() ) {
        return make_game_error_result( state, {
            "invalid_target",
            "services.mapgen.apply requires an OvermapTileToken target"
        } );
    }
    const overmap_tile_token &target =
        requested_target.as<const overmap_tile_token &>();
    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token(
                target, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }

    if( !requested_update.is<mapgen_update_token>() ) {
        return make_game_error_result( state, {
            "invalid_update",
            "services.mapgen.apply requires a MapgenUpdateToken update"
        } );
    }
    const mapgen_update_token &update =
        requested_update.as<const mapgen_update_token &>();
    if( const std::optional<game_handle_error> error =
            validate_mapgen_update_token(
                update, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }

    require_native_mapgen_target_range(
        target.native_position(), "services.mapgen.apply" );

    mapgen_apply_options options;
    if( const std::optional<game_handle_error> error =
            read_mapgen_apply_options( requested_options, options ) ) {
        return make_game_error_result( state, *error );
    }

    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    platform_mapgen_transaction_footprint footprint;
    std::string preflight_error;
    if( !platform_transaction_safe( rt, update.native_id(), target.native_position(),
                                    footprint, preflight_error ) ) {
        platform_mapgen_transaction_report report;
        report.state = platform_mapgen_transaction_state::rejected;
        report.code = "unsafe_operator";
        report.message = preflight_error;
        return mapgen_transaction_error( state, target, update, report );
    }

    require_write();
    platform_mapgen_transaction_report report;
    run_mapgen_update_func_transactional(
        rt, update.native_id(), target.native_position(), {}, nullptr,
        options.cancel_on_collision, options.mirror_horizontal,
        options.mirror_vertical, options.rotation, std::nullopt,
        std::nullopt, &report );

    if( report.state == platform_mapgen_transaction_state::committed ) {
        if( rt != nullptr ) {
            set_queued_points( *rt );
        }
        invalidate_bubble_cache( rt, target.native_position().z() );
        bump_map_mutation_epoch();
        notify_overmap_tile_mutation( target.native_position() );
        return make_game_value_result(
                   state, sol::make_object(
                       state, mapgen_transaction_value(
                           state, target, update, report ) ) );
    }

    if( report.state == platform_mapgen_transaction_state::rollback_failed ) {
        invalidate_bubble_cache( rt, target.native_position().z() );
        bump_map_mutation_epoch();
        notify_overmap_tile_mutation( target.native_position() );
    }

    return mapgen_transaction_error( state, target, update, report );
}

int patch_integer( const sol::object &value, int min, int max, std::string_view field )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument( "Mapgen patch " + std::string( field ) + " requires an integer" );
    }
    const lua_Integer number = value.as<lua_Integer>();
    if( number < min || number > max ) {
        throw std::invalid_argument( "Mapgen patch " + std::string( field ) + " is out of range" );
    }
    return static_cast<int>( number );
}

jmapgen_int patch_range( const sol::object &value, int min, int max, std::string_view field )
{
    if( value.is<sol::table>() ) {
        const sol::table range = value.as<sol::table>();
        const int first = patch_integer( range.raw_get<sol::object>( 1 ), min, max, field );
        const int last = patch_integer( range.raw_get<sol::object>( 2 ), min, max, field );
        if( range.size() != 2 || first > last ) {
            throw std::invalid_argument( "Mapgen patch " + std::string( field ) +
                                         " requires an ascending pair" );
        }
        return jmapgen_int( first, last );
    }
    return jmapgen_int( patch_integer( value, min, max, field ) );
}

jmapgen_place patch_at( const sol::object &x, const sol::object &y )
{
    jmapgen_place where;
    where.x = patch_range( x, 0, script_mapgen_context::map_width - 1, "x" );
    where.y = patch_range( y, 0, script_mapgen_context::map_height - 1, "y" );
    return where;
}

jmapgen_int patch_stamp_height( const sol::object &value )
{
    constexpr int z_span = OVERMAP_DEPTH + OVERMAP_HEIGHT;
    return jmapgen_int( patch_integer( value, -z_span, z_span, "stamp z" ) );
}

void add_patch_monster_group( mapgen_patch &patch, std::string group,
                              const sol::object &x, const sol::object &y,
                              const sol::optional<sol::table> &options )
{
    const mongroup_id group_id( std::move( group ) );
    if( !group_id.is_valid() ) {
        throw std::invalid_argument( "Mapgen patch requires a valid monster group" );
    }
    jmapgen_place where = patch_at( x, y );
    jmapgen_int pack( 1 );
    bool one_or_none = true;
    bool target = false;
    std::optional<translation> name;
    if( options ) {
        constexpr int max_count = std::numeric_limits<std::int16_t>::max();
        const sol::object repeats = options->raw_get<sol::object>( "repetitions" );
        const sol::object pack_size = options->raw_get<sol::object>( "pack_size" );
        if( repeats.valid() ) {
            where.repeat = patch_range( repeats, 0, max_count, "repetitions" );
            one_or_none = false;
        }
        if( pack_size.valid() ) {
            pack = patch_range( pack_size, 1, max_count, "pack_size" );
            one_or_none = false;
        }
        target = options->get_or( "mission_target", false );
        const sol::object label = options->raw_get<sol::object>( "name" );
        if( label.valid() ) {
            name = detail::read_singular_text( label, {}, "mapgen monster name" ).native();
        }
    }
    patch.add_monster_group( where, group_id, pack, one_or_none, target, name );
}

sol::table run_mapgen_update(
    sol::this_state lua,
    const sol::object &requested_target,
    const sol::object &requested_update,
    const sol::optional<sol::object> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write )
{
    sol::state_view state( lua );
    if( !requested_target.is<overmap_tile_token>() ) {
        return make_game_error_result( state, {
            "invalid_target",
            "services.mapgen.run_update requires an OvermapTileToken target"
        } );
    }
    const overmap_tile_token &target =
        requested_target.as<const overmap_tile_token &>();
    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token(
                target, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    const mapgen_update_token *update = nullptr;
    const mapgen_patch *patch = nullptr;
    if( requested_update.is<mapgen_update_token>() ) {
        update = &requested_update.as<const mapgen_update_token &>();
        if( const std::optional<game_handle_error> error =
                validate_mapgen_update_token( *update, runtime_generation, world_generation ) ) {
            return make_game_error_result( state, *error );
        }
    } else if( requested_update.is<mapgen_patch>() ) {
        patch = &requested_update.as<const mapgen_patch &>();
    } else {
        return make_game_error_result( state, {
            "invalid_update",
            "services.mapgen.run_update requires a MapgenUpdateToken or MapgenPatch"
        } );
    }

    bool cancel_on_collision = true;
    mission *active_mission = nullptr;
    if( requested_options && requested_options->get_type() != sol::type::nil ) {
        if( !requested_options->is<sol::table>() ) {
            return make_game_error_result( state, {
                "invalid_options",
                "services.mapgen.run_update options must be a table"
            } );
        }
        const sol::table options = requested_options->as<sol::table>();
        for( const auto &entry : options ) {
            if( !entry.first.is<std::string>() ) {
                return make_game_error_result( state, {
                    "invalid_options", "Mapgen update option keys must be strings"
                } );
            }
            const std::string key = entry.first.as<std::string>();
            if( key == "cancel_on_collision" && entry.second.is<bool>() ) {
                cancel_on_collision = entry.second.as<bool>();
            } else if( key == "mission_source" && entry.second.is<game_handle>() ) {
                if( options["mission"].valid() ) {
                    return make_game_error_result( state, {
                        "invalid_options", "Specify either mission or mission_source"
                    } );
                }
                std::optional<game_handle_error> error;
                Character *actor = resolve_exact_character( entry.second.as<const game_handle &>(),
                                   runtime_generation, world_generation, error );
                if( !actor ) {
                    return make_game_error_result( state, *error );
                }
                active_mission = talker::create( *actor )->selected_mission();
            } else if( key == "mission" && entry.second.is<mission_token>() ) {
                std::optional<game_handle_error> error;
                active_mission = resolve_mission( entry.second.as<const mission_token &>(),
                                                  runtime_generation, world_generation, error );
                if( active_mission == nullptr ) {
                    return make_game_error_result( state, *error );
                }
                if( !active_mission->in_progress() ) {
                    return make_game_error_result( state, {
                        "not_active", "Mapgen update mission must be active"
                    } );
                }
            } else {
                return make_game_error_result( state, {
                    "invalid_options", "Invalid mapgen update option '" + key + "'"
                } );
            }
        }
    }
    require_native_mapgen_target_range(
        target.native_position(), "services.mapgen.run_update" );

    require_write();
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    // This is the native immediate update path.  Unlike apply(), it does not
    // preflight or roll back external mapgen side effects; the native EOC path
    // also runs this operation with the runner's default collision policy and
    // without a transaction.
    const ret_val<void> outcome = patch ?
                                  patch->run( rt, target.native_position(), active_mission, cancel_on_collision ) :
                                  run_mapgen_update_func( rt, update->native_id(), target.native_position(), {},
                                          active_mission, cancel_on_collision );
    if( rt != nullptr ) {
        set_queued_points( *rt );
    }
    invalidate_bubble_cache( rt, target.native_position().z() );
    // A native failure can still have changed map state before it returned.
    bump_map_mutation_epoch();
    notify_overmap_tile_mutation( target.native_position() );
    return make_game_value_result(
               state, sol::make_object( state, outcome.success() ) );
}

sol::table schedule_mapgen_update(
    sol::this_state lua,
    const sol::object &requested_target,
    const sol::object &requested_update,
    const script_time_duration &requested_delay,
    const sol::optional<std::string> &requested_key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write )
{
    sol::state_view state( lua );
    if( !requested_target.is<overmap_tile_token>() ) {
        return make_game_error_result( state, {
            "invalid_target",
            "services.mapgen.schedule_update requires an OvermapTileToken target"
        } );
    }
    const overmap_tile_token &target =
        requested_target.as<const overmap_tile_token &>();
    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token(
                target, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    if( !requested_update.is<mapgen_update_token>() ) {
        return make_game_error_result( state, {
            "invalid_update",
            "services.mapgen.schedule_update requires a MapgenUpdateToken update"
        } );
    }
    const mapgen_update_token &update =
        requested_update.as<const mapgen_update_token &>();
    if( const std::optional<game_handle_error> error =
            validate_mapgen_update_token(
                update, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    if( requested_delay.turns() <= 0 ) {
        throw std::invalid_argument(
            "services.mapgen.schedule_update delay must be positive" );
    }
    const tripoint_abs_omt target_position = target.native_position();
    require_native_mapgen_target_range(
        target_position, "services.mapgen.schedule_update" );
    const tripoint_abs_ms event_position =
        project_to<coords::ms>( target_position );
    const std::string key = requested_key.value_or( "" );

    require_write();
    // Match the native delayed path's one-second offset: timed events run
    // before the player turn, while the originating callbacks run during it.
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->timed_events() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game is available"
        } );
    }
    const time_point when = timed_event_due_time(
                                calendar::now( *rt ), requested_delay.to_native(), 1_seconds );
    ( *rt->timed_events() ).add(
        timed_event_type::UPDATE_MAPGEN, when, -1,
        event_position, 0,
        update.native_id().str(), key );
    return make_game_value_result(
               state, sol::make_object(
                   state, script_time_point::from_native( when ) ) );
}

} // namespace cata::lua_platform::mapgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM
