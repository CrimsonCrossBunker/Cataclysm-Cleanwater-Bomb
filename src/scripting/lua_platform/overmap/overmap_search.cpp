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
overmap_search_scan scan_existing_overmap(
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &origin,
    const overmap_search_options &options )
{
    overmap_search_scan result;
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    for( int dz = -options.radius_z;
         dz <= options.radius_z; ++dz ) {
        const int z = origin.z() + dz;
        if( z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT ) {
            continue;
        }
        for( int dy = -options.radius;
             dy <= options.radius; ++dy ) {
            for( int dx = -options.radius;
                 dx <= options.radius; ++dx ) {
                const int distance =
                    std::max( std::abs( dx ), std::abs( dy ) );
                if( distance < options.minimum_radius ) {
                    continue;
                }
                // Wide coordinate calculations must retain all 64 bits before native conversion.
                // NOLINTNEXTLINE(cata-combine-locals-into-point)
                const std::int64_t raw_x =
                    static_cast<std::int64_t>(
                        origin.x() ) + dx;
                const std::int64_t raw_y =
                    static_cast<std::int64_t>(
                        origin.y() ) + dy;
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
                ++result.scanned;
                const tripoint_abs_omt position(
                    static_cast<int>( raw_x ),
                    static_cast<int>( raw_y ), z );
                const overmap_with_local_coords located =
                    omb != nullptr ? omb->get_existing_om_global( position )
                    : overmap_with_local_coords{};
                if( !located ) {
                    continue;
                }
                ++result.existing;
                const oter_id terrain =
                    located.om->ter( located.local );
                const om_vision_level vision =
                    located.om->seen( located.local );
                const bool explored =
                    located.om->is_explored(
                        located.local );
                if( matches_filters(
                        world, terrain, position, vision,
                        explored, options ) ) {
                    result.matches.push_back( position );
                }
            }
        }
    }
    std::sort(
        result.matches.begin(), result.matches.end(),
        [&origin]( const tripoint_abs_omt & lhs,
    const tripoint_abs_omt & rhs ) {
        const std::int64_t left_distance =
            distance_key( origin, lhs );
        const std::int64_t right_distance =
            distance_key( origin, rhs );
        if( left_distance != right_distance ) {
            return left_distance < right_distance;
        }
        if( lhs.z() != rhs.z() ) {
            return lhs.z() < rhs.z();
        }
        if( lhs.y() != rhs.y() ) {
            return lhs.y() < rhs.y();
        }
        return lhs.x() < rhs.x();
    } );
    return result;
}

script_enum_value vision_value(
    const om_vision_level vision )
{
    switch( vision ) {
        case om_vision_level::unseen:
            return script_enum_value::from(
                       "OmVisionLevel", "unseen" );
        case om_vision_level::vague:
            return script_enum_value::from(
                       "OmVisionLevel", "vague" );
        case om_vision_level::outlines:
            return script_enum_value::from(
                       "OmVisionLevel", "outlines" );
        case om_vision_level::details:
            return script_enum_value::from(
                       "OmVisionLevel", "details" );
        case om_vision_level::full:
            return script_enum_value::from(
                       "OmVisionLevel", "full" );
        case om_vision_level::last:
            break;
    }
    throw std::logic_error(
        "unknown overmap vision level" );
}

om_vision_level require_vision_level(
    const script_enum_value &vision,
    const std::string &api_name )
{
    if( vision.kind() != "OmVisionLevel" ||
        vision.ordinal() >=
        static_cast<std::size_t>(
            om_vision_level::last ) ) {
        throw std::invalid_argument(
            api_name +
            " requires GameEnum<OmVisionLevel>" );
    }
    return static_cast<om_vision_level>(
               vision.ordinal() );
}

sol::table snapshot_overmap_tile(
    sol::state_view lua,
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &position )
{
    sol::table result = lua.create_table();
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::overmap_terrain,
            position.raw() );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const overmap_with_local_coords located =
        omb != nullptr ? omb->get_existing_om_global( position )
        : overmap_with_local_coords{};
    result["exists"] = static_cast<bool>( located );
    if( !located ) {
        return result;
    }

    const oter_id terrain =
        located.om->ter( located.local );
    const om_vision_level vision =
        located.om->seen( located.local );
    result["terrain"] = script_game_id(
                            "overmap_terrain",
                            terrain.id().str() );
    result["terrain_type"] =
        terrain->get_type_id().str();
    result["name"] =
        terrain->get_name( om_vision_level::full );
    result["visible_name"] =
        terrain->get_name( vision );
    result["mapgen_id"] =
        terrain->get_mapgen_id();
    result["rotation"] =
        terrain->get_rotation();
    result["linear"] =
        terrain->is_linear();
    result["rotatable"] =
        terrain->is_rotatable();
    result["vision"] =
        vision_value( vision );
    result["seen"] =
        vision != om_vision_level::unseen;
    result["explored"] =
        located.om->is_explored( located.local );
    result["generated"] =
        located.om->is_omt_generated(
            located.local );

    const std::string note =
        located.om->note( located.local );
    if( note.empty() ) {
        result["note"] = sol::nil;
        result["note_truncated"] = false;
    } else {
        const bool truncated =
            utf8_width( note ) >
            static_cast<int>( maximum_note_width );
        result["note"] = truncated ?
                         utf8_truncate(
                             note, maximum_note_width ) :
                         note;
        result["note_truncated"] = truncated;
    }
    const int note_danger_radius =
        located.om->note_danger_radius(
            located.local );
    result["note_dangerous"] =
        note_danger_radius >= 0;
    result["note_danger_radius"] =
        note_danger_radius;
    result["has_extra"] =
        located.om->has_extra( located.local );
    if( located.om->has_extra( located.local ) ) {
        result["extra"] =
            located.om->extra(
                located.local ).str();
    } else {
        result["extra"] = sol::nil;
    }
    result["has_camp"] =
        omb->has_camp( position );
    result["has_vehicle"] =
        omb->has_vehicle( position );
    return result;
}

sol::table overmap_tile_snapshot_from_token(
    sol::this_state lua,
    const overmap_tile_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token(
                token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = snapshot_overmap_tile(
                           state, runtime_generation.world_runtime(),
                           token.native_position() );
    track_overmap_tile_revision( token.native_position() );
    value["epoch"] = current_overmap_mutation_epoch();
    value["revision"] = overmap_tile_revision(
                            token.native_position() );
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table overmap_tile_token_from_position(
    sol::this_state lua, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<tripoint_abs_omt> absolute;
    try {
        absolute = require_absolute_omt(
                       position, "services.overmap.tile_token" );
    } catch( const std::invalid_argument &error ) {
        const bool is_absolute_omt =
            position.native_origin() == coords::origin::abs &&
            position.native_scale() == coords::scale::overmap_terrain;
        if( is_absolute_omt ) {
            const tripoint_abs_omt candidate( position.to_native() );
            if( candidate.z() < -OVERMAP_DEPTH ||
                candidate.z() > OVERMAP_HEIGHT ) {
                return make_game_error_result( state, {
                    "out_of_world",
                    "The OvermapTileToken position is outside the supported world z range"
                } );
            }
        }
        return make_game_error_result( state, game_handle_error{
            "invalid_position", error.what()
        } );
    }

    const overmap_tile_token token(
        *absolute, runtime_generation, world_generation );
    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token(
                token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, token ) );
}

sol::table overmap_limits( sol::this_state lua )
{
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["maximum_radius"] =
        maximum_search_radius;
    result["maximum_closest_radius"] =
        maximum_closest_radius;
    result["maximum_radius_z"] =
        maximum_search_radius_z;
    result["maximum_limit"] =
        maximum_search_limit;
    result["maximum_offset"] =
        maximum_search_offset;
    result["maximum_selectors"] =
        maximum_search_selectors;
    result["maximum_note_width"] =
        maximum_note_width;
    result["maximum_note_bytes"] =
        maximum_note_bytes;
    result["maximum_note_danger_radius"] =
        maximum_note_danger_radius;
    result["maximum_reveal_radius"] =
        maximum_reveal_radius;
    result["existing_only"] = true;
    return result;
}

sol::table overmap_search(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.overmap.search";
    const tripoint_abs_omt native_origin =
        require_absolute_omt(
            origin, std::string( api_name ) );
    const overmap_search_options options =
        read_search_options(
            requested, std::string( api_name ),
            maximum_search_radius );
    overmap_search_scan scan =
        scan_existing_overmap(
            world, native_origin, options );
    const std::size_t offset =
        std::min(
            options.offset, scan.matches.size() );
    const std::size_t returned =
        std::min(
            scan.matches.size() - offset,
            static_cast<std::size_t>(
                options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] =
            snapshot_overmap_tile(
                state, world,
                scan.matches[offset + index] );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = scan.matches.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < scan.matches.size();
    result["scanned"] = scan.scanned;
    result["existing"] = scan.existing;
    result["minimum_radius"] =
        options.minimum_radius;
    result["radius"] = options.radius;
    result["radius_z"] = options.radius_z;
    result["existing_only"] = true;
    result["maximum_radius"] =
        maximum_search_radius;
    result["maximum_radius_z"] =
        maximum_search_radius_z;
    result["maximum_limit"] =
        maximum_search_limit;
    return result;
}

sol::table overmap_closest(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.overmap.closest";
    const tripoint_abs_omt native_origin =
        require_absolute_omt(
            origin, std::string( api_name ) );
    const overmap_search_options options =
        read_search_options(
            requested, std::string( api_name ),
            maximum_closest_radius );
    const bool native_compatible =
        options.exclude_types.empty() &&
        !options.explored && options.offset == 0 &&
        !options.types.empty();
    if( !native_compatible &&
        options.radius > maximum_search_radius ) {
        throw std::invalid_argument(
            "services.overmap.closest long-range queries require terrain types "
            "without exclude_types, explored, or offset filters" );
    }
    std::optional<tripoint_abs_omt> native_match;
    overmap_search_scan scan;
    if( native_compatible ) {
        const int native_search_range = options.radius + 1;
        checked_axis_offset( native_origin.x(), -native_search_range,
                             std::string( api_name ) );
        checked_axis_offset( native_origin.x(), native_search_range,
                             std::string( api_name ) );
        checked_axis_offset( native_origin.y(), -native_search_range,
                             std::string( api_name ) );
        checked_axis_offset( native_origin.y(), native_search_range,
                             std::string( api_name ) );
        omt_find_params params;
        params.types.reserve( options.types.size() );
        for( const terrain_selector &selector : options.types ) {
            params.types.emplace_back(
                selector.terrain, selector.match );
        }
        params.search_range = options.radius + 1;
        params.min_distance = options.minimum_radius;
        params.must_see = options.seen.value_or( false );
        params.cant_see = options.seen && !*options.seen;
        params.existing_only = true;
        params.min_z = std::max(
                           -OVERMAP_DEPTH,
                           native_origin.z() - options.radius_z );
        params.max_z = std::min(
                           OVERMAP_HEIGHT,
                           native_origin.z() + options.radius_z );
        if( options.special ) {
            params.om_special =
                overmap_special_id( *options.special );
        }
        overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
        const tripoint_abs_omt found = omb != nullptr
                                       ? omb->find_closest(
                                           native_origin, params )
                                       : tripoint_abs_omt::invalid;
        if( !found.is_invalid() ) {
            native_match = found;
        }
    } else {
        scan = scan_existing_overmap(
                   world, native_origin, options );
    }
    sol::state_view state( lua );
    if( !native_match && scan.matches.empty() ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "No existing overmap tile matched the bounded search"
        } );
    }
    const tripoint_abs_omt matched =
        native_match ? *native_match : scan.matches.front();
    sol::table value =
        snapshot_overmap_tile(
            state, world, matched );
    value["minimum_radius"] = options.minimum_radius;
    value["radius"] = options.radius;
    value["maximum_radius"] = maximum_closest_radius;
    value["native_query"] = native_compatible;
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

std::optional<script_tripoint_coord> overmap_find_target(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::object &requested_selector,
    const sol::optional<sol::table> &requested_options,
    const std::function<void()> &require_write )
{
    constexpr std::string_view api_name =
        "services.overmap.find_target";
    tripoint_abs_omt target = require_absolute_omt(
                                  origin, std::string( api_name ) );
    const terrain_selector selector = read_target_selector(
                                          requested_selector,
                                          std::string( api_name ) );
    const overmap_target_options options = read_overmap_target_options(
            requested_options, std::string( api_name ) );

    if( options.z ) {
        target.z() = *options.z;
    }
    const tripoint_abs_omt search_origin = target;
    if( !selector.terrain.empty() ) {
        validate_native_target_search_range(
            options, search_origin, std::string( api_name ) );
        omt_find_params params;
        params.types.emplace_back( selector.terrain, selector.match );
        params.search_range = options.search_range;
        params.min_distance = options.min_distance;
        params.cant_see = options.unseen_only;
        params.existing_only = true;
        params.om_special = options.special;

        overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
        if( omb == nullptr ) {
            return std::nullopt;
        }
        const auto find = [&]() {
            return options.random ?
                   omb->find_random( search_origin, params ) :
                   omb->find_closest( search_origin, params );
        };
        if( options.special && omb->contains_unique_special( *options.special ) ) {
            target = omb->find_existing_globally_unique( search_origin, params );
        } else {
            const auto find_or_place = [&]() {
                tripoint_abs_omt position = find();
                if( position.is_invalid() && options.create_special ) {
                    require_write();
                    if( omb->place_special( *options.special, search_origin, options.search_range ) ) {
                        position = omb->find_closest( search_origin, params );
                    }
                }
                return position;
            };
            target = find_or_place();
            if( target.is_invalid() ) {
                // The native non-existing-only search can generate overmaps.
                require_write();
                params.existing_only = false;
                target = find_or_place();
            }
        }
        if( target.is_invalid() ) {
            if( !options.fallback_to_origin ) {
                return std::nullopt;
            }
            target = search_origin;
        }
    }

    if( options.offset ) {
        const tripoint_rel_omt &offset = *options.offset;
        // Wide coordinate calculations must retain all 64 bits before native conversion.
        // NOLINTNEXTLINE(cata-combine-locals-into-point)
        const std::int64_t x = static_cast<std::int64_t>( target.x() ) + offset.x();
        const std::int64_t y = static_cast<std::int64_t>( target.y() ) + offset.y();
        const std::int64_t z = static_cast<std::int64_t>( target.z() ) + offset.z();
        if( x < std::numeric_limits<int>::min() || x > std::numeric_limits<int>::max() ||
            y < std::numeric_limits<int>::min() || y > std::numeric_limits<int>::max() ||
            z < std::numeric_limits<int>::min() || z > std::numeric_limits<int>::max() ) {
            throw std::overflow_error(
                std::string( api_name ) + " offset exceeds the signed coordinate range" );
        }
        target = tripoint_abs_omt( static_cast<int>( x ), static_cast<int>( y ),
                                   static_cast<int>( z ) );
    }
    return script_tripoint_coord::from_native(
               coords::origin::abs,
               coords::scale::overmap_terrain,
               target.raw() );
}

sol::table overmap_closest_city(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<bool> &requested_known )
{
    constexpr std::string_view api_name =
        "services.overmap.closest_city";
    if( origin.native_origin() != coords::origin::abs ||
        origin.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    const tripoint_abs_ms location( origin.to_native() );
    const tripoint_abs_sm location_sm = project_to<coords::sm>( location );
    const bool known = requested_known.value_or( true );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const city_reference reference = omb == nullptr
                                     ? city_reference::invalid
                                     : ( known
                                         ? omb->closest_known_city( location_sm )
                                         : omb->closest_city( location_sm ) );
    sol::state_view state( lua );
    if( !reference ) {
        return make_game_error_result(
        state, {
            "not_found",
            known ? "No known city exists near the requested location" :
            "No city exists near the requested location"
        } );
    }
    const tripoint_abs_omt center =
        project_to<coords::omt>( reference.abs_sm_pos );
    sol::table value = state.create_table();
    // Preserve the legacy effect's raw map-square representation for direct
    // round-tripping through a character/context variable.  New Lua code can
    // use the explicitly typed overmap position instead.
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs, coords::scale::map_square,
                            center.raw() );
    value["overmap_position"] = script_tripoint_coord::from_native(
                                    coords::origin::abs,
                                    coords::scale::overmap_terrain,
                                    center.raw() );
    value["name"] = reference.city->name;
    value["size"] = reference.city->size;
    value["distance"] = reference.distance;
    value["known"] = known;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table overmap_random(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested,
    const std::function<std::size_t( std::size_t )> &random_index )
{
    constexpr std::string_view api_name =
        "services.overmap.random";
    const tripoint_abs_omt native_origin =
        require_absolute_omt(
            origin, std::string( api_name ) );
    const overmap_search_options options =
        read_search_options(
            requested, std::string( api_name ),
            maximum_closest_radius );
    const bool native_compatible =
        options.exclude_types.empty() &&
        !options.explored && options.offset == 0 &&
        !options.types.empty();
    if( !native_compatible &&
        options.radius > maximum_search_radius ) {
        throw std::invalid_argument(
            "services.overmap.random long-range queries require terrain types "
            "without exclude_types, explored, or offset filters" );
    }
    std::vector<tripoint_abs_omt> native_matches;
    overmap_search_scan scan;
    if( native_compatible ) {
        const int native_search_range = options.radius + 1;
        checked_axis_offset( native_origin.x(), -native_search_range,
                             std::string( api_name ) );
        checked_axis_offset( native_origin.x(), native_search_range,
                             std::string( api_name ) );
        checked_axis_offset( native_origin.y(), -native_search_range,
                             std::string( api_name ) );
        checked_axis_offset( native_origin.y(), native_search_range,
                             std::string( api_name ) );
        omt_find_params params;
        params.types.reserve( options.types.size() );
        for( const terrain_selector &selector : options.types ) {
            params.types.emplace_back(
                selector.terrain, selector.match );
        }
        params.search_range = options.radius + 1;
        params.min_distance = options.minimum_radius;
        params.must_see = options.seen.value_or( false );
        params.cant_see = options.seen && !*options.seen;
        params.existing_only = true;
        params.min_z = std::max(
                           -OVERMAP_DEPTH,
                           native_origin.z() - options.radius_z );
        params.max_z = std::min(
                           OVERMAP_HEIGHT,
                           native_origin.z() + options.radius_z );
        if( options.special ) {
            params.om_special =
                overmap_special_id( *options.special );
        }
        overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
        if( omb != nullptr ) {
            native_matches = omb->find_all(
                                 native_origin, params );
        }
    } else {
        scan = scan_existing_overmap(
                   world, native_origin, options );
    }
    sol::state_view state( lua );
    const std::size_t match_count = native_compatible ?
                                    native_matches.size() :
                                    scan.matches.size();
    if( match_count == 0 ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "No existing overmap tile matched the bounded search"
        } );
    }
    const std::size_t selected =
        random_index( match_count );
    if( selected >= match_count ) {
        throw std::runtime_error(
            "services.overmap.random selector returned an invalid index" );
    }
    const tripoint_abs_omt matched = native_compatible ?
                                     native_matches[selected] :
                                     scan.matches[selected];
    sol::table value =
        snapshot_overmap_tile(
            state, world, matched );
    value["minimum_radius"] = options.minimum_radius;
    value["radius"] = options.radius;
    value["maximum_radius"] = maximum_closest_radius;
    value["native_query"] = native_compatible;
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::overmap_detail

#endif // CATA_ENABLE_LUA_PLATFORM
