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
int checked_axis_offset( const int value, const int offset,
                         const std::string &api_name )
{
    const std::int64_t result = static_cast<std::int64_t>( value ) + offset;
    if( result < std::numeric_limits<int>::min() ||
        result > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            api_name + " query bounds overflow native coordinates" );
    }
    return static_cast<int>( result );
}

overmap_mutation_state &active_overmap_mutation_state()
{
    static overmap_mutation_state state;
    return state;
}

std::size_t next_overmap_mutation_epoch(
    const std::size_t epoch ) noexcept
{
    return epoch == std::numeric_limits<std::size_t>::max() ?
           initial_overmap_mutation_epoch : epoch + 1;
}

std::size_t current_overmap_mutation_epoch() noexcept
{
    return active_overmap_mutation_state().epoch;
}

std::size_t overmap_tile_revision(
    const tripoint_abs_omt &position ) noexcept
{
    const overmap_mutation_state &state =
        active_overmap_mutation_state();
    const auto found = state.revisions.find( position );
    return found == state.revisions.end() ? 0 : found->second;
}

void track_overmap_tile_revision(
    const tripoint_abs_omt &position )
{
    active_overmap_mutation_state().revisions.try_emplace(
        position, 0 );
}

std::size_t bump_overmap_tile_revision(
    const tripoint_abs_omt &position )
{
    overmap_mutation_state &state =
        active_overmap_mutation_state();
    state.epoch = next_overmap_mutation_epoch( state.epoch );
    std::size_t &revision = state.revisions[position];
    if( revision != std::numeric_limits<std::size_t>::max() ) {
        ++revision;
    }
    return revision;
}

void bump_all_tracked_overmap_tile_revisions()
{
    overmap_mutation_state &state =
        active_overmap_mutation_state();
    state.epoch = next_overmap_mutation_epoch( state.epoch );
    for( auto &entry : state.revisions ) {
        if( entry.second != std::numeric_limits<std::size_t>::max() ) {
            ++entry.second;
        }
    }
}

void reset_overmap_mutation_state() noexcept
{
    overmap_mutation_state &state =
        active_overmap_mutation_state();
    state.revisions.clear();
    state.epoch = next_overmap_mutation_epoch( state.epoch );
}

std::shared_ptr<overmap_tile_token_owner> &active_overmap_tile_owner()
{
    static std::shared_ptr<overmap_tile_token_owner> owner =
        std::make_shared<overmap_tile_token_owner>(
            initial_overmap_tile_owner_generation );
    return owner;
}

bool same_overmap_tile_owner(
    const std::shared_ptr<const overmap_tile_token_owner> &lhs,
    const std::shared_ptr<const overmap_tile_token_owner> &rhs ) noexcept
{
    return !lhs.owner_before( rhs ) && !rhs.owner_before( lhs );
}

tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() !=
        coords::scale::overmap_terrain ) {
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

std::string require_selector_text(
    const std::string &value, const std::string &api_name )
{
    if( value.empty() ||
        value.size() > maximum_selector_bytes ) {
        throw std::invalid_argument(
            api_name +
            " terrain selectors must contain 1..256 bytes" );
    }
    for( const unsigned char character : value ) {
        if( character < 0x20 || character == 0x7f ) {
            throw std::invalid_argument(
                api_name +
                " terrain selectors cannot contain control characters" );
        }
    }
    return value;
}

ot_match_type require_match_type(
    const script_enum_value &value,
    const std::string &api_name )
{
    if( value.kind() != "OtMatchType" ||
        value.ordinal() >=
        static_cast<std::size_t>(
            ot_match_type::num_ot_match_type ) ) {
        throw std::invalid_argument(
            api_name + " requires GameEnum<OtMatchType>" );
    }
    return static_cast<ot_match_type>( value.ordinal() );
}

terrain_selector read_selector(
    const sol::object &requested,
    const std::string &api_name )
{
    terrain_selector result;
    if( requested.is<std::string>() ) {
        result.terrain = require_selector_text(
                             requested.as<std::string>(),
                             api_name );
        return result;
    }
    if( requested.is<script_game_id>() ) {
        const script_game_id &id =
            requested.as<const script_game_id &>();
        if( id.kind() != "overmap_terrain" ||
            !id.is_valid() ) {
            throw std::invalid_argument(
                api_name +
                " requires GameId<overmap_terrain>" );
        }
        result.terrain = id.value();
        result.match = ot_match_type::exact;
        return result;
    }
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument(
            api_name +
            " selectors must be strings, GameId<overmap_terrain>, or tables" );
    }

    const sol::table table = requested.as<sol::table>();
    bool has_terrain = false;
    std::optional<ot_match_type> explicit_match;
    for( const auto &entry : table ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " selector keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        if( key == "terrain" ) {
            if( has_terrain ) {
                throw std::invalid_argument(
                    api_name +
                    " selector terrain cannot be repeated" );
            }
            const sol::object value = entry.second;
            if( value.is<std::string>() ) {
                result.terrain = require_selector_text(
                                     value.as<std::string>(),
                                     api_name );
            } else if( value.is<script_game_id>() ) {
                const script_game_id &id =
                    value.as<const script_game_id &>();
                if( id.kind() != "overmap_terrain" ||
                    !id.is_valid() ) {
                    throw std::invalid_argument(
                        api_name +
                        " requires GameId<overmap_terrain>" );
                }
                result.terrain = id.value();
                result.match = ot_match_type::exact;
            } else {
                throw std::invalid_argument(
                    api_name +
                    " selector terrain must be a string or GameId<overmap_terrain>" );
            }
            has_terrain = true;
        } else if( key == "match" ) {
            if( !entry.second.is<script_enum_value>() ) {
                throw std::invalid_argument(
                    api_name +
                    " selector match must be GameEnum<OtMatchType>" );
            }
            explicit_match = require_match_type(
                                 entry.second.as<const script_enum_value &>(),
                                 api_name );
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " selector received unknown key '" ).append( key ).append( "'" ) );
        }
    }
    if( !has_terrain ) {
        throw std::invalid_argument(
            api_name + " selector requires terrain" );
    }
    if( explicit_match ) {
        result.match = *explicit_match;
    }
    return result;
}

terrain_selector read_target_selector(
    const sol::object &requested,
    const std::string &api_name )
{
    terrain_selector result;
    bool has_terrain = false;
    std::optional<ot_match_type> explicit_match;
    const auto read_terrain = [&]( const sol::object & value ) {
        if( value.is<std::string>() ) {
            return value.as<std::string>();
        }
        if( value.is<script_game_id>() ) {
            const script_game_id &id =
                value.as<const script_game_id &>();
            if( id.kind() != "overmap_terrain" ||
                !id.is_valid() ) {
                throw std::invalid_argument(
                    api_name +
                    " requires GameId<overmap_terrain>" );
            }
            return id.value();
        }
        throw std::invalid_argument(
            api_name +
            " selector terrain must be a string or GameId<overmap_terrain>" );
    };

    if( requested.is<std::string>() ||
        requested.is<script_game_id>() ) {
        result.terrain = read_terrain( requested );
        return result;
    }
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument(
            api_name +
            " selector must be a string, GameId<overmap_terrain>, or table" );
    }

    const sol::table table = requested.as<sol::table>();
    for( const auto &entry : table ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " selector keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "terrain" ) {
            result.terrain = read_terrain( entry.second );
            has_terrain = true;
        } else if( key == "match" ) {
            if( !entry.second.is<script_enum_value>() ) {
                throw std::invalid_argument(
                    api_name +
                    " selector match must be GameEnum<OtMatchType>" );
            }
            explicit_match = require_match_type(
                                 entry.second.as<const script_enum_value &>(),
                                 api_name );
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " selector received unknown key '" ).append( key ).append( "'" ) );
        }
    }
    if( !has_terrain ) {
        throw std::invalid_argument(
            api_name + " selector table requires terrain" );
    }
    if( explicit_match ) {
        result.match = *explicit_match;
    }
    return result;
}

std::vector<terrain_selector> read_selectors(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name )
{
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must be an array" ) );
    }
    std::vector<std::pair<std::size_t, terrain_selector>>
    ordered;
    const sol::table table = requested.as<sol::table>();
    for( const auto &entry : table ) {
        const sol::object key_object = entry.first;
        if( !key_object.is<lua_Integer>() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " option '" ).append(
                    option_name ).append( "' must use consecutive integer keys" ) );
        }
        const lua_Integer raw_index =
            key_object.as<lua_Integer>();
        if( raw_index < 1 ||
            raw_index >
            static_cast<lua_Integer>(
                maximum_search_selectors ) ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " option '" ).append(
                    option_name ).append( "' supports at most 16 selectors" ) );
        }
        ordered.emplace_back(
            static_cast<std::size_t>( raw_index ),
            read_selector(
                entry.second,
                std::string( api_name ).append( " option '" ).append( option_name ).append( "'" ) ) );
    }
    std::sort(
        ordered.begin(), ordered.end(),
    []( const auto & lhs, const auto & rhs ) {
        return lhs.first < rhs.first;
    } );
    std::vector<terrain_selector> result;
    result.reserve( ordered.size() );
    for( std::size_t index = 0;
         index < ordered.size(); ++index ) {
        if( ordered[index].first != index + 1 ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " option '" ).append(
                    option_name ).append( "' must use consecutive integer keys" ) );
        }
        result.push_back(
            std::move( ordered[index].second ) );
    }
    return result;
}

int require_integer(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name )
{
    if( !requested.is<lua_Integer>() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must be an integer" ) );
    }
    const lua_Integer value =
        requested.as<lua_Integer>();
    if( value < 0 ||
        value > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must be a non-negative int" ) );
    }
    return static_cast<int>( value );
}

int require_native_int(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name )
{
    if( requested.is<lua_Integer>() ) {
        const lua_Integer value = requested.as<lua_Integer>();
        if( value < std::numeric_limits<int>::min() ||
            value > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " option '" ).append(
                    option_name ).append( "' must truncate to a native int" ) );
        }
        return static_cast<int>( value );
    }
    if( !requested.is<double>() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must be a number" ) );
    }
    const double value = requested.as<double>();
    const double truncated = std::trunc( value );
    if( !std::isfinite( value ) ||
        truncated < std::numeric_limits<int>::min() ||
        truncated > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ).append( " option '" ).append(
                option_name ).append( "' must truncate to a native int" ) );
    }
    return static_cast<int>( truncated );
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

overmap_target_options read_overmap_target_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name )
{
    overmap_target_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "random" ) {
            result.random = require_boolean(
                                entry.second, api_name, key );
        } else if( key == "unseen_only" ) {
            result.unseen_only = require_boolean( entry.second, api_name, key );
        } else if( key == "fallback_to_origin" ) {
            result.fallback_to_origin = require_boolean( entry.second, api_name, key );
        } else if( key == "special" ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument( api_name + " option 'special' requires GameId<overmap_special>" );
            }
            const script_game_id &id = entry.second.as<const script_game_id &>();
            if( id.kind() != "overmap_special" || !id.is_valid() ) {
                throw std::invalid_argument( api_name + " option 'special' requires GameId<overmap_special>" );
            }
            result.special = overmap_special_id( id.value() );
        } else if( key == "create_special" ) {
            result.create_special = require_boolean( entry.second, api_name, key );
        } else if( key == "search_range" ) {
            result.search_range = require_native_int(
                                      entry.second, api_name, key );
        } else if( key == "min_distance" ) {
            result.min_distance = require_native_int(
                                      entry.second, api_name, key );
        } else if( key == "z" ) {
            result.z = require_native_int(
                           entry.second, api_name, key );
        } else if( key == "offset" ) {
            if( !entry.second.is<script_tripoint_coord>() ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'offset' must be a relative OMT Tripoint" );
            }
            const script_tripoint_coord &offset =
                entry.second.as<const script_tripoint_coord &>();
            if( offset.native_origin() != coords::origin::relative ||
                offset.native_scale() != coords::scale::overmap_terrain ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'offset' must be a relative OMT Tripoint" );
            }
            result.offset = tripoint_rel_omt( offset.to_native() );
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
        }
    }
    if( result.create_special && !result.special ) {
        throw std::invalid_argument( api_name + " option 'create_special' requires 'special'" );
    }
    return result;
}

void validate_native_target_search_range(
    const overmap_target_options &options,
    const tripoint_abs_omt &origin,
    const std::string &api_name )
{
    const std::int64_t requested_radius = options.search_range == 0 ?
                                          ( options.random ? OMAPX : OMAPX * 5 ) :
                                          options.search_range;
    const std::int64_t radius = std::max<std::int64_t>( 0, requested_radius );
    const std::int64_t minimum_distance =
        std::max<std::int64_t>( 0, options.min_distance );
    if( radius > maximum_native_square_search_radius ||
        minimum_distance > maximum_native_square_search_radius ) {
        throw std::invalid_argument(
            api_name +
            " search_range/min_distance exceed the native square-search arithmetic range" );
    }
    if( minimum_distance <= radius ) {
        const auto coordinate_fits = [radius]( const int coordinate ) {
            const std::int64_t wide = coordinate;
            return wide - radius >= std::numeric_limits<int>::min() &&
                   wide + radius <= std::numeric_limits<int>::max();
        };
        if( !coordinate_fits( origin.x() ) || !coordinate_fits( origin.y() ) ) {
            throw std::invalid_argument(
                api_name +
                " origin and native search range exceed the signed coordinate range" );
        }
    }
}

overmap_search_options read_search_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name,
    const int maximum_radius )
{
    overmap_search_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        if( key == "types" ) {
            result.types = read_selectors(
                               entry.second, api_name, key );
        } else if( key == "exclude_types" ) {
            result.exclude_types = read_selectors(
                                       entry.second, api_name, key );
        } else if( key == "special" ) {
            if( !entry.second.is<std::string>() ) {
                throw std::invalid_argument(
                    api_name + " option 'special' must be a string" );
            }
            const std::string value = entry.second.as<std::string>();
            result.special = require_selector_text(
                                 value, api_name );
        } else if( key == "minimum_radius" ) {
            result.minimum_radius =
                require_integer(
                    entry.second, api_name, key );
        } else if( key == "radius" ) {
            result.radius =
                require_integer(
                    entry.second, api_name, key );
        } else if( key == "radius_z" ) {
            result.radius_z =
                require_integer(
                    entry.second, api_name, key );
        } else if( key == "seen" ) {
            result.seen =
                require_boolean(
                    entry.second, api_name, key );
        } else if( key == "explored" ) {
            result.explored =
                require_boolean(
                    entry.second, api_name, key );
        } else if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                require_integer(
                                    entry.second,
                                    api_name, key ) );
        } else if( key == "limit" ) {
            result.limit =
                require_integer(
                    entry.second, api_name, key );
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
        }
    }
    if( result.radius > maximum_radius ) {
        throw std::invalid_argument(
            api_name + " radius cannot exceed " +
            std::to_string( maximum_radius ) );
    }
    if( result.minimum_radius > result.radius ) {
        throw std::invalid_argument(
            api_name +
            " minimum_radius cannot exceed radius" );
    }
    if( result.radius_z > maximum_search_radius_z ) {
        throw std::invalid_argument(
            api_name + " radius_z cannot exceed 5" );
    }
    if( result.offset > maximum_search_offset ) {
        throw std::invalid_argument(
            api_name + " offset cannot exceed 1000000" );
    }
    if( result.limit > maximum_search_limit ) {
        throw std::invalid_argument(
            api_name + " limit cannot exceed 256" );
    }
    return result;
}

bool matches_any(
    const oter_id &terrain,
    const std::vector<terrain_selector> &selectors )
{
    return std::any_of(
               selectors.begin(), selectors.end(),
    [&terrain]( const terrain_selector & selector ) {
        return is_ot_match(
                   selector.terrain,
                   terrain, selector.match );
    } );
}

bool matches_filters(
    const ccb::sim::WorldRuntime *world,
    const oter_id &terrain,
    const tripoint_abs_omt &position,
    const om_vision_level vision,
    const bool explored,
    const overmap_search_options &options )
{
    if( !options.types.empty() &&
        !matches_any( terrain, options.types ) ) {
        return false;
    }
    if( !options.exclude_types.empty() &&
        matches_any(
            terrain, options.exclude_types ) ) {
        return false;
    }
    if( options.special ) {
        overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
        if( omb == nullptr || !omb->check_overmap_special_type_existing(
                overmap_special_id( *options.special ), position ) ) {
            return false;
        }
    }
    const bool seen =
        vision != om_vision_level::unseen;
    if( options.seen && *options.seen != seen ) {
        return false;
    }
    if( options.explored &&
        *options.explored != explored ) {
        return false;
    }
    return true;
}

std::int64_t distance_key(
    const tripoint_abs_omt &origin,
    const tripoint_abs_omt &position )
{
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t dx =
        std::abs(
            static_cast<std::int64_t>( position.x() ) -
            origin.x() );
    const std::int64_t dy =
        std::abs(
            static_cast<std::int64_t>( position.y() ) -
            origin.y() );
    const std::int64_t dz =
        std::abs(
            static_cast<std::int64_t>( position.z() ) -
            origin.z() );
    return std::max( { dx, dy, dz } );
}

} // namespace cata::lua_platform::overmap_detail

#endif // CATA_ENABLE_LUA_PLATFORM
