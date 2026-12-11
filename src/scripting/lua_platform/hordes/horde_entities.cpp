#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_hordes.h"

#include "domains/systems/enums.h"
extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/horde_map.h"
#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/hordes/hordes_internal.h"

namespace cata::lua_platform::hordes_detail
{
std::optional<entity_match> resolve_entity_token(
    const horde_entity_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    if( !token.owner_is_current() ) {
        error = game_handle_error{
            "stale_owner",
            "HordeEntityToken owner is no longer current"
        };
        return std::nullopt;
    }
    if( !token.belongs_to( runtime_generation ) ) {
        error = game_handle_error{
            "stale_runtime",
            "HordeEntityToken belongs to an inactive or different Lua runtime"
        };
        return std::nullopt;
    }
    if( token.world_generation() == 0 || world_generation == 0 ||
        token.world_generation() != world_generation ) {
        error = game_handle_error{
            "stale_world",
            "HordeEntityToken belongs to a different world generation"
        };
        return std::nullopt;
    }
    if( token.native_identity() == 0 ||
        token.native_monster().empty() ||
        token.native_position() == tripoint_abs_ms::invalid ) {
        error = game_handle_error{
            "invalid_identity",
            "HordeEntityToken does not contain a valid native identity"
        };
        return std::nullopt;
    }
    const point_abs_om overmap_position =
        project_remain<coords::om>(
            token.native_position() ).quotient;
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    overmap *existing =
        world != nullptr && world->overmaps() != nullptr
        ? world->overmaps()->get_existing(
            overmap_position )
        : nullptr;
    if( existing != nullptr ) {
        for( const int flavor : individual_horde_flavors ) {
            for( horde_map::iterator entry =
                     existing->hordes.get_view( flavor ).begin();
                 entry != existing->hordes.end(); ++entry ) {
                if( entry->first !=
                    token.native_position() ) {
                    continue;
                }
                if( entry->second.get_type()->id.str() !=
                    token.native_monster() ) {
                    continue;
                }
                if( entry->second.lua_identity() !=
                    token.native_identity() ) {
                    continue;
                }
                return entity_match{
                    entry->first, &entry->second,
                    existing, flavor, entry
                };
            }
        }
    }
    error = game_handle_error{
        "missing_horde_entity",
        "The horde entity referenced by this token no longer exists"
    };
    return std::nullopt;
}

mongroup *resolve_legacy_token(
    const legacy_horde_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    if( !token.owner_is_current() ) {
        error = game_handle_error{
            "stale_owner",
            "LegacyHordeToken owner is no longer current"
        };
        return nullptr;
    }
    if( !token.belongs_to( runtime_generation ) ) {
        error = game_handle_error{
            "stale_runtime",
            "LegacyHordeToken belongs to an inactive or different Lua runtime"
        };
        return nullptr;
    }
    if( token.world_generation() == 0 || world_generation == 0 ||
        token.world_generation() != world_generation ) {
        error = game_handle_error{
            "stale_world",
            "LegacyHordeToken belongs to a different world generation"
        };
        return nullptr;
    }
    if( token.native_identity() == 0 ||
        token.native_group().empty() ||
        token.native_position() == tripoint_abs_sm::invalid ) {
        error = game_handle_error{
            "invalid_identity",
            "LegacyHordeToken does not contain a valid native identity"
        };
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr ) {
        for( mongroup *group :
             omb->groups_at(
                 token.native_position() ) ) {
            if( group->type.str() !=
                token.native_group() ) {
                continue;
            }
            if( group->lua_identity() !=
                token.native_identity() ) {
                continue;
            }
            return group;
        }
    }
    error = game_handle_error{
        "missing_legacy_horde",
        "The legacy monster group referenced by this token no longer exists"
    };
    return nullptr;
}

sol::table list_entities(
    sol::this_state lua,
    const script_tripoint_coord &center,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.hordes.entities";
    const tripoint_abs_omt native_center =
        require_absolute_omt(
            center, std::string( api_name ) );
    const horde_query_options options =
        read_query_options(
            requested, std::string( api_name ),
            false );
    if( !runtime_generation.has_live_owner() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an active Lua runtime" );
    }
    if( world_generation == 0 ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an active world generation" );
    }
    const entity_scan scan =
        scan_entities(
            runtime_generation.world_runtime(),
            native_center, options,
            std::string( api_name ) );
    const std::size_t offset =
        std::min(
            options.offset,
            scan.matches.size() );
    const std::size_t returned =
        std::min<std::size_t>(
            scan.matches.size() - offset,
            static_cast<std::size_t>(
                options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] =
            snapshot_entity(
                state,
                scan.matches[offset + index],
                runtime_generation,
                world_generation );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = scan.matches.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < scan.matches.size();
    result["radius"] = options.radius;
    result["radius_z"] = options.radius_z;
    result["existing_overmaps"] =
        scan.existing_overmaps;
    result["existing_only"] = true;
    result["flavors"] = options.flavors;
    return result;
}

sol::table list_legacy_groups(
    sol::this_state lua,
    const script_tripoint_coord &center,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.hordes.legacy_groups";
    const tripoint_abs_omt native_center =
        require_absolute_omt(
            center, std::string( api_name ) );
    const horde_query_options options =
        read_query_options(
            requested, std::string( api_name ),
            true );
    if( !runtime_generation.has_live_owner() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an active Lua runtime" );
    }
    if( world_generation == 0 ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an active world generation" );
    }
    const legacy_scan scan =
        scan_legacy_groups(
            runtime_generation.world_runtime(),
            native_center, options,
            std::string( api_name ) );
    const std::size_t offset =
        std::min(
            options.offset,
            scan.matches.size() );
    const std::size_t returned =
        std::min<std::size_t>(
            scan.matches.size() - offset,
            static_cast<std::size_t>(
                options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] =
            snapshot_legacy_group(
                state,
                *scan.matches[offset + index].group,
                runtime_generation,
                world_generation );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = scan.matches.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < scan.matches.size();
    result["radius"] = options.radius;
    result["radius_z"] = options.radius_z;
    result["horde_only"] = options.horde_only;
    result["existing_overmaps"] =
        scan.existing_overmaps;
    result["existing_only"] = true;
    return result;
}

sol::table get_entity(
    sol::this_state lua,
    const horde_entity_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const std::optional<entity_match> resolved =
        resolve_entity_token(
            token, runtime_generation,
            world_generation, error );
    if( !resolved ) {
        return make_game_error_result(
                   state, *error );
    }
    sol::table value = snapshot_entity(
                           state, *resolved,
                           runtime_generation,
                           world_generation );
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table get_legacy_group(
    sol::this_state lua,
    const legacy_horde_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    mongroup *resolved =
        resolve_legacy_token(
            token, runtime_generation,
            world_generation, error );
    if( resolved == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    sol::table value = snapshot_legacy_group(
                           state, *resolved,
                           runtime_generation,
                           world_generation );
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table spawn_entity(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const script_game_id &requested_monster,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.hordes.spawn_entity";
    if( requested_monster.kind() != "monster" ||
        !requested_monster.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<monster>" );
    }
    const tripoint_abs_ms native_position =
        require_absolute_ms(
            position, std::string( api_name ) );
    sol::state_view state( lua );
    if( !runtime_generation.has_live_owner() ) {
        return make_game_error_result(
        state, game_handle_error{
            "stale_runtime",
            "Horde entity creation requires an active Lua runtime"
        } );
    }
    if( world_generation == 0 ) {
        return make_game_error_result(
        state, game_handle_error{
            "stale_world",
            "Horde entity creation requires an active world generation"
        } );
    }
    const point_abs_om overmap_position =
        project_remain<coords::om>(
            native_position ).quotient;
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    overmap *existing = omb != nullptr
                        ? omb->get_existing(
                            overmap_position )
                        : nullptr;
    if( existing == nullptr ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "The target overmap does not already exist"
        } );
    }
    for( const int flavor : individual_horde_flavors ) {
        for( horde_map::iterator entry =
                 existing->hordes.get_view( flavor ).begin();
             entry != existing->hordes.end(); ++entry ) {
            if( entry->first == native_position ) {
                return make_game_error_result(
                state, game_handle_error{
                    "occupied",
                    "A horde entity already occupies the target map square"
                } );
            }
        }
    }
    const horde_map::spawn_result inserted =
        existing->hordes.spawn_entity(
            native_position,
            mtype_id(
                requested_monster.value() ) );
    if( !inserted.inserted || !inserted.position ) {
        return make_game_error_result(
        state, game_handle_error{
            inserted.position ? "occupied" : "rejected",
            inserted.position ?
            "A horde entity already occupies the target map square" :
            "The engine rejected horde entity creation"
        } );
    }
    horde_entity *created =
        &( *inserted.position )->second;
    for( const int flavor : individual_horde_flavors ) {
        for( horde_map::iterator entry =
                 existing->hordes.get_view( flavor ).begin();
             entry != existing->hordes.end(); ++entry ) {
            if( &entry->second == created ) {
                sol::table value = snapshot_entity(
                                       state,
                entity_match{
                    entry->first,
                    &entry->second,
                    existing, flavor,
                    entry
                },
                runtime_generation,
                world_generation );
                value["status"] = "committed";
                return make_game_value_result(
                           state,
                           sol::make_object(
                               state,
                               std::move( value ) ) );
            }
        }
    }
    return make_game_error_result(
    state, game_handle_error{
        "rejected",
        "The created horde entity could not be resolved"
    } );
}

sol::table alert_entity(
    sol::this_state lua,
    const horde_entity_token &token,
    const script_tripoint_coord &destination,
    const int intensity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.hordes.alert_entity";
    if( intensity < 0 ||
        intensity > maximum_tracking_intensity ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " intensity must be within 0..1000000" );
    }
    const tripoint_abs_ms native_destination =
        require_absolute_ms(
            destination, std::string( api_name ) );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const std::optional<entity_match> resolved =
        resolve_entity_token(
            token, runtime_generation,
            world_generation, error );
    if( !resolved ) {
        return make_game_error_result(
                   state, *error );
    }
    const tripoint_abs_ms original_key =
        resolved->native_iterator->first;
    const tripoint_abs_ms original_destination =
        resolved->entry->destination;
    const int original_tracking_intensity =
        resolved->entry->tracking_intensity;
    sol::table before = snapshot_entity(
                            state, *resolved,
                            runtime_generation,
                            world_generation );
    horde_map::node_type node =
        resolved->owner->hordes.extract(
            resolved->native_iterator );
    node.mapped().destination =
            native_destination;
    node.mapped().tracking_intensity =
            intensity;
    horde_map::insert_result inserted =
        resolved->owner->hordes.insert_with_result(
            std::move( node ) );
    const auto rollback = [&]( horde_map::node_type rollback_node ) {
        if( rollback_node.empty() ) {
            return false;
        }
        rollback_node.key() = original_key;
        rollback_node.mapped().destination =
                         original_destination;
        rollback_node.mapped().tracking_intensity =
                         original_tracking_intensity;
        const horde_map::insert_result restored =
            resolved->owner->hordes.insert_with_result(
                std::move( rollback_node ) );
        return restored.inserted && restored.node.empty();
    };
    if( !inserted.inserted ) {
        if( !rollback( std::move( inserted.node ) ) ) {
            return make_game_error_result(
            state, game_handle_error{
                "rollback_failed",
                "Horde entity alert insertion failed and the original entity "
                "could not be restored"
            } );
        }
        return make_game_error_result(
        state, game_handle_error{
            "rolled_back",
            "Horde entity alert insertion failed; the original entity was "
            "restored"
        } );
    }
    std::optional<game_handle_error> after_error;
    const std::optional<entity_match> after =
        resolve_entity_token(
            token, runtime_generation,
            world_generation, after_error );
    if( !after ) {
        horde_map::node_type rollback_node =
            resolved->owner->hordes.extract(
                inserted.position );
        if( !rollback( std::move( rollback_node ) ) ) {
            return make_game_error_result(
            state, game_handle_error{
                "rollback_failed",
                "Horde entity alert commit could not be resolved and the "
                "original entity could not be restored"
            } );
        }
        return make_game_error_result(
        state, game_handle_error{
            "rolled_back",
            "Horde entity alert commit could not be resolved; the original "
            "entity was restored"
        } );
    }
    sol::table value = state.create_table();
    value["status"] = "committed";
    value["before"] = std::move( before );
    value["after"] = snapshot_entity(
                         state, *after,
                         runtime_generation,
                         world_generation );
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table broadcast_signal(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &center,
    const sol::object &requested_power )
{
    constexpr std::string_view api_name =
        "services.hordes.broadcast_signal";
    const lua_Integer power_value = require_integer(
                                        requested_power,
                                        std::string( api_name ),
                                        "signal_power" );
    if( power_value < 0 || power_value > maximum_signal_power ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " signal_power must be within 0..10000" );
    }
    const int signal_power = static_cast<int>( power_value );
    const tripoint_abs_ms native_center =
        require_absolute_ms(
            center, std::string( api_name ) );
    const tripoint_abs_sm submap_center =
        project_to<coords::sm>( native_center );
    const std::int64_t min_coordinate = std::numeric_limits<int>::min();
    const std::int64_t max_coordinate = std::numeric_limits<int>::max();
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t submap_x = submap_center.x();
    const std::int64_t submap_y = submap_center.y();
    const std::int64_t map_square_x =
        static_cast<std::int64_t>( submap_center.x() ) * SEEX;
    const std::int64_t map_square_y =
        static_cast<std::int64_t>( submap_center.y() ) * SEEX;
    if( submap_x - signal_power < min_coordinate ||
        submap_x + signal_power > max_coordinate ||
        submap_y - signal_power < min_coordinate ||
        submap_y + signal_power > max_coordinate ||
        map_square_x < min_coordinate || map_square_x > max_coordinate ||
        map_square_y < min_coordinate || map_square_y > max_coordinate ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " center and signal_power exceed safe absolute-coordinate bounds" );
    }

    if( overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr ) {
        omb->signal_hordes(
            submap_center, signal_power );
    }

    const tripoint_abs_ms broadcast_center =
        project_to<coords::ms>( submap_center );
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["status"] = "broadcast";
    value["center"] = script_tripoint_coord::from_native(
                          coords::origin::abs,
                          coords::scale::map_square,
                          broadcast_center.raw() );
    value["signal_power"] = signal_power;
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_entity(
    sol::this_state lua,
    const horde_entity_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const std::optional<entity_match> resolved =
        resolve_entity_token(
            token, runtime_generation,
            world_generation, error );
    if( !resolved ) {
        return make_game_error_result(
                   state, *error );
    }
    sol::table value = snapshot_entity(
                           state, *resolved,
                           runtime_generation,
                           world_generation );
    resolved->owner->hordes.erase(
        resolved->native_iterator );
    value["removed"] = true;
    value["status"] = "committed";
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::hordes_detail

#endif // CATA_ENABLE_LUA_PLATFORM
