#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_overmap.h"

extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/worldgen/north_america_elevation.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_iterator.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe_groups.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
struct mapgen_arguments;
#include "scripting/lua_platform/overmap/overmap_internal.h"

namespace cata::lua_platform::overmap_detail
{
namespace
{
tripoint_abs_omt require_absolute_omt_in_world(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::overmap_terrain ) {
        throw std::invalid_argument(
            api_name + " requires an absolute overmap-terrain Tripoint" );
    }
    const tripoint_abs_omt result( position.to_native() );
    const int min_z = north_america::elevation_active( world ) ?
                      north_america::minimum_overmap_z( world, result.xy() ) : -OVERMAP_DEPTH;
    const int max_z = north_america::elevation_active( world ) ?
                      north_america::maximum_overmap_z( world, result.xy() ) : OVERMAP_HEIGHT;
    if( result.z() < min_z || result.z() > max_z ) {
        throw std::invalid_argument(
            api_name + " z-level is outside the overmap bounds" );
    }
    return result;
}
} // namespace

bool overmap_matches(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const sol::object &requested,
    const sol::optional<script_enum_value> &requested_match )
{
    constexpr std::string_view api_name =
        "services.overmap.matches";
    terrain_selector selector =
        read_selector(
            requested, std::string( api_name ) );
    if( requested_match ) {
        selector.match =
            require_match_type(
                *requested_match,
                std::string( api_name ) );
    }
    const tripoint_abs_omt native_position =
        require_absolute_omt(
            position, std::string( api_name ) );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const overmap_with_local_coords located =
        omb->get_existing_om_global(
            native_position );
    return located &&
           is_ot_match(
               selector.terrain,
               located.om->ter( located.local ),
               selector.match );
}

bool overmap_matches_terrain(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested )
{
    constexpr std::string_view api_name =
        "services.overmap.matches_terrain";
    const tripoint_abs_omt native_position =
        require_absolute_omt( position, std::string( api_name ) );
    const std::string terrain_id =
        require_selector_text( requested, std::string( api_name ) );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const oter_id &terrain = omb->ter( native_position );
    return oter_no_dir_or_connections( terrain ) == terrain_id;
}

bool overmap_matches_location(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested )
{
    constexpr std::string_view api_name =
        "services.overmap.matches_location";
    const tripoint_abs_omt native_position =
        require_absolute_omt_in_world( world, position, std::string( api_name ) );
    const std::string location_id =
        require_selector_text( requested, std::string( api_name ) );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const oter_id &terrain = omb->ter( native_position );
    if( location_id == "FACTION_CAMP_ANY" ) {
        if( omb->find_camp( native_position.xy() ) ) {
            return true;
        }
        // Preserve the native condition's legacy camp-terrain fallback.
        return terrain.id().str().find( "faction_base_camp" ) !=
               std::string::npos;
    }
    if( location_id == "FACTION_CAMP_START" ) {
        if( native_position.z() < -OVERMAP_DEPTH || native_position.z() > OVERMAP_HEIGHT ) {
            return false;
        }
        const std::optional<mapgen_arguments> *arguments =
            omb->mapgen_args( native_position );
        return !recipe_group::get_recipes_by_id(
                   "all_faction_base_types", terrain, arguments ).empty();
    }
    return oter_no_dir_or_connections( terrain ) == location_id;
}

bool overmap_matches_location_near(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested,
    const int radius )
{
    constexpr std::string_view api_name =
        "services.overmap.matches_location_near";
    if( radius < 0 || radius > maximum_location_near_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) + " radius must be within 0.." +
            std::to_string( maximum_location_near_radius ) );
    }
    const tripoint_abs_omt origin = require_absolute_omt_in_world(
                                        world, position, std::string( api_name ) );
    const std::string location_id = require_selector_text(
                                        requested, std::string( api_name ) );
    checked_axis_offset( origin.x(), -radius, std::string( api_name ) );
    checked_axis_offset( origin.x(), radius, std::string( api_name ) );
    checked_axis_offset( origin.y(), -radius, std::string( api_name ) );
    checked_axis_offset( origin.y(), radius, std::string( api_name ) );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const bool in_base_z = origin.z() >= -OVERMAP_DEPTH && origin.z() <= OVERMAP_HEIGHT;
    const bool is_camp_any = location_id == "FACTION_CAMP_ANY";
    const bool is_camp_start = location_id == "FACTION_CAMP_START";
    if( is_camp_start && !in_base_z ) {
        return false;
    }
    const std::optional<mapgen_arguments> *const origin_args =
        is_camp_start ? omb->mapgen_args( origin ) : nullptr;
    for( const tripoint_abs_omt &curr_pos : points_in_radius( origin, radius ) ) {
        const oter_id &terrain = omb->ter_existing( curr_pos );
        if( terrain.id().is_null() ) {
            continue;
        }
        if( is_camp_any ) {
            if( omb->find_camp( curr_pos.xy() ) ) {
                return true;
            }
            // Preserve the native condition's legacy camp-terrain fallback.
            if( terrain.id().str().find( "faction_base_camp" ) != std::string::npos ) {
                return true;
            }
        } else if( ( is_camp_start &&
                     !recipe_group::get_recipes_by_id(
                         "all_faction_base_types", terrain, origin_args ).empty() ) ||
                   oter_no_dir_or_connections( terrain ) == location_id ) {
            return true;
        }
    }
    return false;
}

bool overmap_is_camp(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const bool include_legacy_terrain )
{
    const tripoint_abs_omt native_position =
        require_absolute_omt(
            position, "services.overmap.is_camp" );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    if( omb->has_camp( native_position ) ) {
        return true;
    }
    if( !include_legacy_terrain ) {
        return false;
    }
    const oter_id &terrain = omb->ter_existing( native_position );
    return !terrain.id().is_null() &&
           terrain.id().str().find( "faction_base_camp" ) != std::string::npos;
}

bool overmap_is_camp_start(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position )
{
    const tripoint_abs_omt native_position =
        require_absolute_omt(
            position, "services.overmap.is_camp_start" );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const oter_id terrain =
        omb->ter( native_position );
    const std::optional<mapgen_arguments> *arguments =
        omb->mapgen_args( native_position );
    return !recipe_group::get_recipes_by_id(
               "all_faction_base_types",
               terrain, arguments ).empty();
}

void validate_note(
    const std::string_view note,
    const std::string &api_name )
{
    if( note.size() > maximum_note_bytes ) {
        throw std::invalid_argument(
            api_name +
            " note cannot exceed 4096 bytes" );
    }
    if( note.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            api_name +
            " note cannot contain NUL bytes" );
    }
}

sol::table reveal_existing_overmap(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &center,
    const int radius )
{
    constexpr std::string_view api_name =
        "services.overmap.reveal";
    if( radius < 0 ||
        radius > maximum_reveal_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " radius must be within 0..30" );
    }
    const tripoint_abs_omt native_center =
        require_absolute_omt(
            center, std::string( api_name ) );
    std::size_t scanned = 0;
    std::size_t existing = 0;
    std::size_t changed = 0;
    for( int dy = -radius;
         dy <= radius; ++dy ) {
        for( int dx = -radius;
             dx <= radius; ++dx ) {
            // Wide coordinate calculations must retain all 64 bits before native conversion.
            // NOLINTNEXTLINE(cata-combine-locals-into-point)
            const std::int64_t raw_x =
                static_cast<std::int64_t>(
                    native_center.x() ) + dx;
            const std::int64_t raw_y =
                static_cast<std::int64_t>(
                    native_center.y() ) + dy;
            if( raw_x <
                std::numeric_limits<int>::min() ||
                raw_x >
                std::numeric_limits<int>::max() ||
                raw_y <
                std::numeric_limits<int>::min() ||
                raw_y >
                std::numeric_limits<int>::max() ) {
                continue;
            }
            ++scanned;
            const tripoint_abs_omt position(
                static_cast<int>( raw_x ),
                static_cast<int>( raw_y ),
                native_center.z() );
            overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
            const overmap_with_local_coords located =
                omb != nullptr
                ? omb->get_existing_om_global(
                    position )
                : overmap_with_local_coords{};
            if( !located ) {
                continue;
            }
            ++existing;
            const om_vision_level before =
                located.om->seen( located.local );
            if( before < om_vision_level::full ) {
                located.om->set_seen(
                    located.local,
                    om_vision_level::full );
                if( located.om->seen( located.local ) !=
                    before ) {
                    ++changed;
                }
            }
        }
    }
    if( changed > 0 ) {
        bump_all_tracked_overmap_tile_revisions();
    }
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["scanned"] = scanned;
    value["existing"] = existing;
    value["changed"] = changed;
    value["radius"] = radius;
    value["vision"] =
        vision_value( om_vision_level::full );
    value["existing_only"] = true;
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

bool reveal_native_overmap(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &center,
    const sol::object &raw_radius )
{
    constexpr std::string_view api_name =
        "services.overmap.reveal_native";
    const int radius = require_integer(
                           raw_radius, std::string( api_name ), "radius" );
    if( radius > maximum_native_reveal_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) + " radius must be within 0..36" );
    }
    const tripoint_abs_omt native_center = require_absolute_omt(
            center, std::string( api_name ) );
    // overmapbuffer::reveal adds each radius offset using int coordinates.
    // Reject centers whose square would overflow before calling native code.
    if( native_center.x() < std::numeric_limits<int>::min() + radius ||
        native_center.x() > std::numeric_limits<int>::max() - radius ||
        native_center.y() < std::numeric_limits<int>::min() + radius ||
        native_center.y() > std::numeric_limits<int>::max() - radius ) {
        throw std::invalid_argument(
            std::string( api_name ) + " center and radius exceed coordinate range" );
    }
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const bool changed = omb != nullptr && omb->reveal( native_center, radius );
    if( changed ) {
        // Native reveal may touch multiple tiles and does not expose them.
        bump_all_tracked_overmap_tile_revisions();
    }
    return changed;
}

bool reveal_overmap_route(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &start,
    const script_tripoint_coord &end,
    const sol::object &raw_radius,
    const bool road_only )
{
    constexpr std::string_view api_name =
        "services.overmap.reveal_route";
    const int radius = require_integer(
                           raw_radius, std::string( api_name ), "radius" );
    if( radius > maximum_reveal_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) + " radius must be within 0..30" );
    }
    const tripoint_abs_omt native_start = require_absolute_omt(
            start, std::string( api_name ) + " start" );
    const tripoint_abs_omt native_end = require_absolute_omt(
                                            end, std::string( api_name ) + " end" );

    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const bool found_route = omb != nullptr && omb->reveal_route(
                                 native_start, native_end, radius, road_only );
    if( found_route ) {
        // Native route search does not expose the path nodes, so invalidate
        // tracked snapshots conservatively after a successful route reveal.
        bump_all_tracked_overmap_tile_revisions();
    }
    return found_route;
}

} // namespace cata::lua_platform::overmap_detail

#endif // CATA_ENABLE_LUA_PLATFORM
