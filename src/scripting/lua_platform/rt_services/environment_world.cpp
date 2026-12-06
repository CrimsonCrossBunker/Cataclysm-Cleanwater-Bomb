#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/map/field_type.h"
#include "domains/map/line.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

namespace cata::lua_platform::rt_services_detail
{

namespace
{

std::optional<tripoint_range<tripoint_bub_ms>> clipped_area_range(
    const map &here, const tripoint_bub_ms &center, const int radius )
{
    const std::int64_t radius_wide = radius;
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t max_x = static_cast<std::int64_t>( here.getmapsize() ) * SEEX - 1;
    const std::int64_t max_y = static_cast<std::int64_t>( here.getmapsize() ) * SEEY - 1;
    const std::int64_t min_x = std::max<std::int64_t>( 0,
        static_cast<std::int64_t>( center.x() ) - radius_wide );
    const std::int64_t clipped_max_x = std::min( max_x,
        static_cast<std::int64_t>( center.x() ) + radius_wide );
    const std::int64_t min_y = std::max<std::int64_t>( 0,
        static_cast<std::int64_t>( center.y() ) - radius_wide );
    const std::int64_t clipped_max_y = std::min( max_y,
        static_cast<std::int64_t>( center.y() ) + radius_wide );
    if( min_x > clipped_max_x || min_y > clipped_max_y ) {
        return std::nullopt;
    }

    // tripoint_range advances x first, then y, then z. Clipping away only
    // out-of-map XY candidates preserves the native order of every inbounds
    // square. Keep the requested z so native non-zlevel storage semantics and
    // loaded-submap checks remain with the map mutation operation.
    return tripoint_range<tripoint_bub_ms>(
               tripoint_bub_ms( static_cast<int>( min_x ), static_cast<int>( min_y ), center.z() ),
               tripoint_bub_ms( static_cast<int>( clipped_max_x ), static_cast<int>( clipped_max_y ),
                                center.z() ) );
}

} // namespace

int set_platform_furniture( ccb::sim::WorldRuntime *world,
                            const tripoint_abs_ms &absolute,
                            const std::string &furniture_id,
                            const double requested_radius, const bool square,
                            const bool avoid_creatures )
{
    if( world == nullptr || world->active_map_context() == nullptr ) {
        throw std::runtime_error(
            "services.gameplay.environment.set_furniture requires an active game" );
    }
    if( furniture_id.empty() || furniture_id.size() > 256 ||
        furniture_id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_furniture requires a 1 to 256 byte furniture id" );
    }
    const furn_str_id source_furniture( furniture_id );
    if( !source_furniture.is_valid() ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_furniture requires a registered furniture id" );
    }
    const furn_id target_furniture = source_furniture.id();

    // The native EOC has no radius cap; 2 * 32767^2 remains below INT_MAX,
    // keeping its int-based circle distance representable within this bound.
    constexpr int maximum_safe_radius = 32767;
    if( !std::isfinite( requested_radius ) ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_furniture radius must be finite" );
    }
    const double truncated_radius = std::trunc( requested_radius );
    if( truncated_radius < 0 || truncated_radius > maximum_safe_radius ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_furniture radius must truncate to 0..32767 map squares" );
    }
    const int radius = static_cast<int>( truncated_radius );

    map &here = world->current_map();
    if( !here.inbounds_z( absolute.z() ) ) {
        return 0;
    }
    const tripoint_abs_ms bubble_origin = here.get_abs( tripoint_bub_ms::zero );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t local_x = static_cast<std::int64_t>( absolute.x() ) - bubble_origin.x();
    const std::int64_t local_y = static_cast<std::int64_t>( absolute.y() ) - bubble_origin.y();
    if( local_x < std::numeric_limits<int>::lowest() ||
        local_x > std::numeric_limits<int>::max() ||
        local_y < std::numeric_limits<int>::lowest() ||
        local_y > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_furniture position is outside native map coordinates" );
    }
    const tripoint_bub_ms center( static_cast<int>( local_x ),
                                  static_cast<int>( local_y ), absolute.z() );
    const float circle_radius = static_cast<float>( radius ) + 0.5f;
    int accepted_tiles = 0;
    const std::optional<tripoint_range<tripoint_bub_ms>> area =
        clipped_area_range( here, center, radius );
    if( !area ) {
        return 0;
    }
    for( const tripoint_bub_ms &destination : *area ) {
        if( !square && trig_dist( center, destination ) >= circle_radius ) {
            continue;
        }
        if( here.furn_set( destination, target_furniture, false, avoid_creatures ) ) {
            ++accepted_tiles;
        }
    }
    return accepted_tiles;
}

int set_platform_terrain( ccb::sim::WorldRuntime *world,
                          const tripoint_abs_ms &absolute,
                          const std::string &terrain_id,
                          const double requested_radius, const bool square,
                          const bool avoid_creatures )
{
    if( world == nullptr || world->active_map_context() == nullptr ) {
        throw std::runtime_error(
            "services.gameplay.environment.set_terrain requires an active game" );
    }
    if( terrain_id.empty() || terrain_id.size() > 256 ||
        terrain_id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_terrain requires a 1 to 256 byte terrain id" );
    }
    const ter_str_id source_terrain( terrain_id );
    if( !source_terrain.is_valid() ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_terrain requires a registered terrain id" );
    }
    const ter_id target_terrain = source_terrain.id();

    // This bound keeps the native trig_dist integer squares and their sum
    // representable, while preventing pathological ranges from doing unbounded work.
    constexpr int maximum_safe_radius = 32767;
    if( !std::isfinite( requested_radius ) ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_terrain radius must be finite" );
    }
    const double truncated_radius = std::trunc( requested_radius );
    if( truncated_radius < 0 || truncated_radius > maximum_safe_radius ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_terrain radius must truncate to 0..32767 map squares" );
    }
    const int radius = static_cast<int>( truncated_radius );

    map &here = world->current_map();
    if( !here.inbounds_z( absolute.z() ) ) {
        return 0;
    }
    const tripoint_abs_ms bubble_origin = here.get_abs( tripoint_bub_ms::zero );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t local_x = static_cast<std::int64_t>( absolute.x() ) - bubble_origin.x();
    const std::int64_t local_y = static_cast<std::int64_t>( absolute.y() ) - bubble_origin.y();
    if( local_x < std::numeric_limits<int>::lowest() ||
        local_x > std::numeric_limits<int>::max() ||
        local_y < std::numeric_limits<int>::lowest() ||
        local_y > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.gameplay.environment.set_terrain position is outside native map coordinates" );
    }
    const tripoint_bub_ms center( static_cast<int>( local_x ),
                                  static_cast<int>( local_y ), absolute.z() );
    const float circle_radius = static_cast<float>( radius ) + 0.5f;
    int changed_tiles = 0;
    const std::optional<tripoint_range<tripoint_bub_ms>> area =
        clipped_area_range( here, center, radius );
    if( !area ) {
        return 0;
    }
    for( const tripoint_bub_ms &destination : *area ) {
        if( !square && trig_dist( center, destination ) >= circle_radius ) {
            continue;
        }
        if( here.ter_set( destination, target_terrain, avoid_creatures ) ) {
            ++changed_tiles;
        }
    }
    return changed_tiles;
}

int set_platform_trap_area( ccb::sim::WorldRuntime *world,
                            const tripoint_abs_ms &absolute,
                            const std::string &trap_text,
                            const double requested_radius, const bool square )
{
    constexpr std::string_view api_name = "services.gameplay.environment.set_trap_area";
    if( world == nullptr || world->active_map_context() == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_abs_ms bubble_origin = here.get_abs( tripoint_bub_ms::zero );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t local_x = static_cast<std::int64_t>( absolute.x() ) - bubble_origin.x();
    const std::int64_t local_y = static_cast<std::int64_t>( absolute.y() ) - bubble_origin.y();
    if( local_x < std::numeric_limits<int>::lowest() ||
        local_x > std::numeric_limits<int>::max() ||
        local_y < std::numeric_limits<int>::lowest() ||
        local_y > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " position is outside native map coordinates" );
    }
    const tripoint_bub_ms center( static_cast<int>( local_x ),
                                  static_cast<int>( local_y ), absolute.z() );
    if( !std::isfinite( requested_radius ) ) {
        throw std::invalid_argument( std::string( api_name ) + " radius must be finite" );
    }
    const double truncated_radius = std::trunc( requested_radius );
    if( truncated_radius < std::numeric_limits<int>::lowest() ||
        truncated_radius > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " radius must truncate to a native int" );
    }
    const int radius = static_cast<int>( truncated_radius );

    // f_set_trap converts the string to trap_id before map::trap_set.  Keep
    // the native unknown-ID diagnostic/null-ID fallback and accept the full
    // std::string byte sequence, including long strings and embedded NULs.
    const trap_id target_trap = trap_str_id( trap_text ).id();
    if( !here.inbounds_z( absolute.z() ) ) {
        return 0;
    }

    // points_in_radius forms center +/- radius in native ints, and its range
    // iterator increments x/y after visiting the last point.  Every endpoint
    // must be representable and each maximum must leave room for that step.
    const std::int64_t min_x = static_cast<std::int64_t>( center.x() ) - radius;
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t max_x = static_cast<std::int64_t>( center.x() ) + radius;
    const std::int64_t min_y = static_cast<std::int64_t>( center.y() ) - radius;
    const std::int64_t max_y = static_cast<std::int64_t>( center.y() ) + radius;
    constexpr std::int64_t iterator_min = std::numeric_limits<int>::lowest();
    constexpr std::int64_t iterator_max = std::numeric_limits<int>::max() - 1;
    if( min_x < iterator_min || min_x > iterator_max ||
        max_x < iterator_min || max_x > iterator_max ||
        min_y < iterator_min || min_y > iterator_max ||
        max_y < iterator_min || max_y > iterator_max ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " radius would overflow native range coordinates" );
    }
    // trig_dist squares each int coordinate difference before converting to
    // double.  46340^2 fits in int; 46341^2 does not.  Square ranges do not
    // call trig_dist and keep their larger native-safe radius support.
    if( !square && ( radius < -46340 || radius > 46340 ) ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " circle radius would overflow native trig_dist" );
    }

    if( radius < 0 ) {
        // Reversed native ranges are empty for both square and circle modes.
        return 0;
    }

    const float circle_radius = static_cast<float>( radius ) + 0.5f;
    int attempted_squares = 0;
    const std::optional<tripoint_range<tripoint_bub_ms>> area =
        clipped_area_range( here, center, radius );
    if( !area ) {
        return 0;
    }
    for( const tripoint_bub_ms &destination : *area ) {
        if( !square && trig_dist( center, destination ) >= circle_radius ) {
            continue;
        }
        // map::trap_set is void: count each in-bounds setter call, including
        // same-id resets and attempts refused by built-in terrain traps.
        here.trap_set( destination, target_trap );
        ++attempted_squares;
    }
    return attempted_squares;
}

int add_platform_field_area( ccb::sim::WorldRuntime *world,
                             const tripoint_abs_ms &absolute,
                             const std::string &field_id,
                             const sol::optional<sol::table> &requested_options )
{
    constexpr std::string_view api_name = "services.gameplay.environment.add_field_area";
    if( world == nullptr || world->active_map_context() == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    if( field_id.empty() || field_id.size() > 256 || field_id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " requires a 1 to 256 byte field id" );
    }

    double requested_radius = 1.0;
    double requested_intensity = 1.0;
    time_duration age = 1_turns;
    bool square = false;
    bool outdoor_only = false;
    bool indoor_only = false;
    bool hit_player = true;
    if( requested_options ) {
        for( const auto &entry : *requested_options ) {
            if( entry.first.get_type() != sol::type::string ) {
                throw std::invalid_argument( std::string( api_name ) +
                                             " option keys must be strings" );
            }
            const std::string key = entry.first.as<std::string>();
            const sol::object value = entry.second;
            if( key == "radius" || key == "intensity" ) {
                if( !value.is<double>() ) {
                    throw std::invalid_argument( std::string( api_name ) + " " + key +
                                                 " must be numeric" );
                }
                if( key == "radius" ) {
                    requested_radius = value.as<double>();
                } else {
                    requested_intensity = value.as<double>();
                }
            } else if( key == "age" ) {
                if( !value.is<cata::lua_platform::script_time_duration>() ) {
                    throw std::invalid_argument( std::string( api_name ) +
                                                 " age must be a TimeDuration" );
                }
                age = value.as<cata::lua_platform::script_time_duration>().to_native();
            } else if( key == "square" || key == "outdoor_only" ||
                       key == "indoor_only" || key == "hit_player" ) {
                if( !value.is<bool>() ) {
                    throw std::invalid_argument( std::string( api_name ) + " " + key +
                                                 " must be boolean" );
                }
                const bool enabled = value.as<bool>();
                if( key == "square" ) {
                    square = enabled;
                } else if( key == "outdoor_only" ) {
                    outdoor_only = enabled;
                } else if( key == "indoor_only" ) {
                    indoor_only = enabled;
                } else {
                    hit_player = enabled;
                }
            } else {
                throw std::invalid_argument( std::string( api_name ) +
                                             " received unknown option '" + key + "'" );
            }
        }
    }

    if( !std::isfinite( requested_radius ) ) {
        throw std::invalid_argument( std::string( api_name ) + " radius must be finite" );
    }
    constexpr int maximum_safe_radius = 32767;
    const double truncated_radius = std::trunc( requested_radius );
    if( truncated_radius < 0 || truncated_radius > maximum_safe_radius ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " radius must truncate to 0..32767 map squares" );
    }
    const int radius = static_cast<int>( truncated_radius );

    if( !std::isfinite( requested_intensity ) ) {
        throw std::invalid_argument( std::string( api_name ) + " intensity must be finite" );
    }
    const double truncated_intensity = std::trunc( requested_intensity );
    if( truncated_intensity < std::numeric_limits<int>::lowest() ||
        truncated_intensity > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " intensity must truncate to a native int" );
    }
    const int intensity = static_cast<int>( truncated_intensity );

    const field_type_str_id source_field( field_id );
    if( !source_field.is_valid() ) {
        return 0;
    }
    map &here = world->current_map();
    if( !here.inbounds_z( absolute.z() ) ) {
        return 0;
    }
    const tripoint_abs_ms bubble_origin = here.get_abs( tripoint_bub_ms::zero );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t local_x = static_cast<std::int64_t>( absolute.x() ) - bubble_origin.x();
    const std::int64_t local_y = static_cast<std::int64_t>( absolute.y() ) - bubble_origin.y();
    if( local_x < std::numeric_limits<int>::lowest() ||
        local_x > std::numeric_limits<int>::max() ||
        local_y < std::numeric_limits<int>::lowest() ||
        local_y > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " position is outside native map coordinates" );
    }
    const tripoint_bub_ms center( static_cast<int>( local_x ),
                                  static_cast<int>( local_y ), absolute.z() );
    const float circle_radius = static_cast<float>( radius ) + 0.5f;
    int accepted_tiles = 0;
    const std::optional<tripoint_range<tripoint_bub_ms>> area =
        clipped_area_range( here, center, radius );
    if( !area ) {
        return 0;
    }
    for( const tripoint_bub_ms &destination : *area ) {
        if( !square && trig_dist( center, destination ) >= circle_radius ) {
            continue;
        }
        if( outdoor_only && !here.is_outside( destination ) ) {
            continue;
        }
        if( indoor_only && here.is_outside( destination ) ) {
            continue;
        }
        if( here.add_field( destination, source_field.id(), intensity, age, hit_player ) ) {
            ++accepted_tiles;
        }
    }
    return accepted_tiles;
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
