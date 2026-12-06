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
std::shared_ptr<horde_token_owner> &active_horde_token_owner()
{
    static std::shared_ptr<horde_token_owner> owner =
        std::make_shared<horde_token_owner>(
            initial_horde_token_owner_generation );
    return owner;
}

bool same_horde_token_owner(
    const std::shared_ptr<const horde_token_owner> &lhs,
    const std::shared_ptr<const horde_token_owner> &rhs ) noexcept
{
    return !lhs.owner_before( rhs ) && !rhs.owner_before( lhs );
}

const std::array<int, 4> individual_horde_flavors = {
    horde_map_flavors::active,
    horde_map_flavors::idle,
    horde_map_flavors::dormant,
    horde_map_flavors::immobile
};

std::string horde_flavor_name( const int flavor )
{
    switch( flavor ) {
        case horde_map_flavors::active:
            return "active";
        case horde_map_flavors::idle:
            return "idle";
        case horde_map_flavors::dormant:
            return "dormant";
        case horde_map_flavors::immobile:
            return "immobile";
        default:
            throw std::invalid_argument( "unknown horde entity flavor" );
    }
}

int horde_flavor_value( const std::string &name, const std::string &api_name )
{
    for( const int flavor : individual_horde_flavors ) {
        if( horde_flavor_name( flavor ) == name ) {
            return flavor;
        }
    }
    throw std::invalid_argument(
        api_name + " received unknown horde flavor '" + name + "'" );
}

lua_Integer require_integer(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name )
{
    if( !requested.is<lua_Integer>() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must be an integer" ) );
    }
    return requested.as<lua_Integer>();
}

bool require_boolean(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name )
{
    if( !requested.is<bool>() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must be a boolean" ) );
    }
    return requested.as<bool>();
}

page_options read_page_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name, const bool allow_native_order )
{
    page_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "order" && allow_native_order ) {
            const sol::object value = entry.second;
            if( value.get_type() != sol::type::string ) {
                throw std::invalid_argument( api_name + " order must be id or native" );
            }
            const std::string order = value.as<std::string>();
            if( order != "id" && order != "native" ) {
                throw std::invalid_argument( api_name + " order must be id or native" );
            }
            result.native_order = order == "native";
        } else if( key == "offset" ) {
            const lua_Integer value = require_integer(
                                          entry.second, api_name, key );
            if( value < 0 ||
                value > static_cast<lua_Integer>( maximum_offset ) ) {
                throw std::invalid_argument(
                    api_name + " offset is outside its limit" );
            }
            result.offset = static_cast<std::size_t>( value );
        } else if( key == "limit" ) {
            const lua_Integer value = require_integer(
                                          entry.second, api_name, key );
            if( value < 0 ) {
                throw std::invalid_argument(
                    api_name + " limit cannot be negative" );
            }
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   value, maximum_page_limit ) );
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
        }
    }
    return result;
}

int read_flavors(
    const sol::object &requested,
    const std::string &api_name )
{
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument(
            api_name + " option 'flavors' must be an array" );
    }
    std::vector<std::pair<std::size_t, int>> ordered;
    for( const auto &entry : requested.as<sol::table>() ) {
        if( !entry.first.is<lua_Integer>() ) {
            throw std::invalid_argument(
                api_name + " option 'flavors' must use integer keys" );
        }
        const lua_Integer index = entry.first.as<lua_Integer>();
        if( index < 1 || index > 4 ) {
            throw std::invalid_argument(
                api_name + " option 'flavors' supports at most four values" );
        }
        if( !entry.second.is<std::string>() ) {
            throw std::invalid_argument(
                api_name + " option 'flavors' values must be strings" );
        }
        ordered.emplace_back(
            static_cast<std::size_t>( index ),
            horde_flavor_value(
                entry.second.as<std::string>(), api_name ) );
    }
    std::sort(
        ordered.begin(), ordered.end(),
    []( const auto & lhs, const auto & rhs ) {
        return lhs.first < rhs.first;
    } );
    int result = 0;
    for( std::size_t index = 0; index < ordered.size(); ++index ) {
        if( ordered[index].first != index + 1 ) {
            throw std::invalid_argument(
                api_name + " option 'flavors' must use consecutive keys" );
        }
        result |= ordered[index].second;
    }
    return result;
}

horde_query_options read_query_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name,
    const bool legacy )
{
    horde_query_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "offset" ) {
            const lua_Integer value = require_integer(
                                          entry.second, api_name, key );
            if( value < 0 ||
                value > static_cast<lua_Integer>( maximum_offset ) ) {
                throw std::invalid_argument(
                    api_name + " offset is outside its limit" );
            }
            result.offset = static_cast<std::size_t>( value );
        } else if( key == "limit" ) {
            const lua_Integer value = require_integer(
                                          entry.second, api_name, key );
            if( value < 0 ) {
                throw std::invalid_argument(
                    api_name + " limit cannot be negative" );
            }
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   value, maximum_page_limit ) );
        } else if( key == "radius" ) {
            const lua_Integer value = require_integer(
                                          entry.second, api_name, key );
            if( value < 0 || value > maximum_query_radius ) {
                throw std::invalid_argument(
                    api_name + " radius must be within 0..30" );
            }
            result.radius = static_cast<int>( value );
        } else if( key == "radius_z" ) {
            const lua_Integer value = require_integer(
                                          entry.second, api_name, key );
            if( value < 0 || value > maximum_query_radius_z ) {
                throw std::invalid_argument(
                    api_name + " radius_z must be within 0..5" );
            }
            result.radius_z = static_cast<int>( value );
        } else if( key == "flavors" && !legacy ) {
            result.flavors = read_flavors( entry.second, api_name );
        } else if( key == "monster" && !legacy ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'monster' must be GameId<monster>" );
            }
            const script_game_id &id =
                entry.second.as<const script_game_id &>();
            if( id.kind() != "monster" || !id.is_valid() ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'monster' must be a valid GameId<monster>" );
            }
            result.monster = id.value();
        } else if( key == "horde_only" && legacy ) {
            result.horde_only = require_boolean(
                                    entry.second, api_name, key );
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
        }
    }
    return result;
}

tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::overmap_terrain ) {
        throw std::invalid_argument(
            api_name +
            " requires an absolute overmap-terrain Tripoint" );
    }
    const tripoint_abs_omt result( position.to_native() );
    if( result.z() < -OVERMAP_DEPTH ||
        result.z() > OVERMAP_HEIGHT ) {
        throw std::invalid_argument(
            api_name + " z-level is outside the overmap bounds" );
    }
    return result;
}

tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name +
            " requires an absolute map-square Tripoint" );
    }
    const tripoint_abs_ms result( position.to_native() );
    if( result.z() < -OVERMAP_DEPTH ||
        result.z() > OVERMAP_HEIGHT ) {
        throw std::invalid_argument(
            api_name + " z-level is outside the overmap bounds" );
    }
    return result;
}

tripoint_abs_sm require_absolute_sm(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::submap ) {
        throw std::invalid_argument(
            api_name +
            " requires an absolute submap Tripoint" );
    }
    const tripoint_abs_sm result( position.to_native() );
    if( result.z() < -OVERMAP_DEPTH ||
        result.z() > OVERMAP_HEIGHT ) {
        throw std::invalid_argument(
            api_name + " z-level is outside the overmap bounds" );
    }
    return result;
}

int checked_axis_offset(
    const int value, const int offset,
    const std::string &api_name )
{
    const std::int64_t result =
        static_cast<std::int64_t>( value ) + offset;
    if( result < std::numeric_limits<int>::min() ||
        result > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            api_name + " query bounds overflow native coordinates" );
    }
    return static_cast<int>( result );
}

overmap_scan_bounds query_overmap_bounds(
    const tripoint_abs_omt &center,
    const int radius,
    const std::string &api_name )
{
    const tripoint_abs_omt minimum(
        checked_axis_offset(
            center.x(), -radius, api_name ),
        checked_axis_offset(
            center.y(), -radius, api_name ),
        center.z() );
    const tripoint_abs_omt maximum(
        checked_axis_offset(
            center.x(), radius, api_name ),
        checked_axis_offset(
            center.y(), radius, api_name ),
        center.z() );
    return {
        project_to<coords::om>( minimum.xy() ),
        project_to<coords::om>( maximum.xy() )
    };
}

bool within_query(
    const tripoint_abs_omt &position,
    const tripoint_abs_omt &center,
    const horde_query_options &options )
{
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t dx =
        static_cast<std::int64_t>( position.x() ) - center.x();
    const std::int64_t dy =
        static_cast<std::int64_t>( position.y() ) - center.y();
    const std::int64_t dz =
        static_cast<std::int64_t>( position.z() ) - center.z();
    return dx >= -options.radius && dx <= options.radius &&
           dy >= -options.radius && dy <= options.radius &&
           dz >= -options.radius_z && dz <= options.radius_z;
}

entity_scan scan_entities(
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &center,
    const horde_query_options &options,
    const std::string &api_name )
{
    entity_scan result;
    const overmap_scan_bounds bounds =
        query_overmap_bounds(
            center, options.radius, api_name );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return result;
    }
    for( int x = bounds.minimum.x();
         x <= bounds.maximum.x(); ++x ) {
        for( int y = bounds.minimum.y();
             y <= bounds.maximum.y(); ++y ) {
            overmap *existing =
                omb->get_existing(
                    point_abs_om( x, y ) );
            if( existing == nullptr ) {
                continue;
            }
            ++result.existing_overmaps;
            for( const int flavor : individual_horde_flavors ) {
                if( !( options.flavors & flavor ) ) {
                    continue;
                }
                for( horde_map::iterator entry =
                         existing->hordes.get_view( flavor ).begin();
                     entry != existing->hordes.end(); ++entry ) {
                    const tripoint_abs_omt position =
                        project_to<coords::omt>( entry->first );
                    if( !within_query(
                            position, center, options ) ) {
                        continue;
                    }
                    const std::string monster =
                        entry->second.get_type()->id.str();
                    if( options.monster &&
                        monster != *options.monster ) {
                        continue;
                    }
                    result.matches.push_back( {
                        entry->first, &entry->second,
                        existing, flavor, entry
                    } );
                }
            }
        }
    }
    std::sort(
        result.matches.begin(), result.matches.end(),
    []( const entity_match & lhs, const entity_match & rhs ) {
        if( lhs.position != rhs.position ) {
            return lhs.position < rhs.position;
        }
        if( lhs.flavor != rhs.flavor ) {
            return lhs.flavor < rhs.flavor;
        }
        if( lhs.entry->get_type()->id.str() !=
            rhs.entry->get_type()->id.str() ) {
            // IDs retain byte order independently of the UI locale.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs.entry->get_type()->id.str() <
                   rhs.entry->get_type()->id.str();
        }
        return lhs.entry->lua_identity() <
               rhs.entry->lua_identity();
    } );
    return result;
}

legacy_scan scan_legacy_groups(
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &center,
    const horde_query_options &options,
    const std::string &api_name )
{
    legacy_scan result;
    const overmap_scan_bounds bounds =
        query_overmap_bounds(
            center, options.radius, api_name );
    const int minimum_x = checked_axis_offset(
                              center.x(), -options.radius, api_name );
    const int maximum_x = checked_axis_offset(
                              center.x(), options.radius, api_name );
    const int minimum_y = checked_axis_offset(
                              center.y(), -options.radius, api_name );
    const int maximum_y = checked_axis_offset(
                              center.y(), options.radius, api_name );
    const int omt_to_sm =
        coords::map_squares_per( coords::scale::overmap_terrain ) /
        coords::map_squares_per( coords::scale::submap );
    const auto projected_axis_fits = []( const int coordinate,
    const int maximum_offset ) {
        const std::int64_t projected =
            static_cast<std::int64_t>( coordinate ) * omt_to_sm;
        return projected >= std::numeric_limits<int>::min() &&
               projected + maximum_offset <= std::numeric_limits<int>::max();
    };
    if( !projected_axis_fits( minimum_x, 0 ) ||
        !projected_axis_fits( maximum_x, 1 ) ||
        !projected_axis_fits( minimum_y, 0 ) ||
        !projected_axis_fits( maximum_y, 1 ) ) {
        throw std::invalid_argument(
            api_name +
            " query bounds cannot be represented as native submap coordinates" );
    }
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return result;
    }
    for( int x = bounds.minimum.x();
         x <= bounds.maximum.x(); ++x ) {
        for( int y = bounds.minimum.y();
             y <= bounds.maximum.y(); ++y ) {
            if( omb->get_existing(
                    point_abs_om( x, y ) ) != nullptr ) {
                ++result.existing_overmaps;
            }
        }
    }

    const int minimum_z = std::max(
                              -OVERMAP_DEPTH,
                              center.z() - options.radius_z );
    const int maximum_z = std::min(
                              OVERMAP_HEIGHT,
                              center.z() + options.radius_z );
    std::unordered_set<const mongroup *> seen;
    for( int z = minimum_z; z <= maximum_z; ++z ) {
        for( int x = minimum_x; x <= maximum_x; ++x ) {
            for( int y = minimum_y; y <= maximum_y; ++y ) {
                const tripoint_abs_omt omt( x, y, z );
                const tripoint_abs_sm base =
                    project_to<coords::sm>( omt );
                for( const point &offset :
                std::array<point, 4> {
                point::zero, point::south,
                point::east, point::south_east
            } ) {
                    for( mongroup *group :
                         omb->groups_at(
                             base + offset ) ) {
                        if( !seen.insert( group ).second ) {
                            continue;
                        }
                        if( options.horde_only &&
                            !group->horde ) {
                            continue;
                        }
                        result.matches.push_back( { group } );
                    }
                }
            }
        }
    }
    std::sort(
        result.matches.begin(), result.matches.end(),
    []( const legacy_match & lhs, const legacy_match & rhs ) {
        if( lhs.group->abs_pos != rhs.group->abs_pos ) {
            return lhs.group->abs_pos < rhs.group->abs_pos;
        }
        if( lhs.group->type != rhs.group->type ) {
            // IDs retain byte order independently of the UI locale.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs.group->type.str() <
                   rhs.group->type.str();
        }
        if( lhs.group->population != rhs.group->population ) {
            return lhs.group->population <
                   rhs.group->population;
        }
        return lhs.group->lua_identity() <
               rhs.group->lua_identity();
    } );
    return result;
}

} // namespace cata::lua_platform::hordes_detail

#endif // CATA_ENABLE_LUA_PLATFORM
