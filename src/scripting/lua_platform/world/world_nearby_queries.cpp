#include "scripting/lua_platform/world/world_internal.h"
#include "domains/items/item_reload.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

static std::vector<std::string> map_filter_values(
    const sol::table &descriptor, const std::string &key )
{
    const sol::object raw = descriptor.raw_get<sol::object>( key );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        return {};
    }
    std::vector<std::string> result;
    const auto append = [&result, &key]( const sol::object & entry ) {
        if( !entry.is<std::string>() ) {
            throw std::invalid_argument( "services.world.items_nearby filter '" + key +
                                         "' values must be strings" );
        }
        const std::string value = entry.as<std::string>();
        if( value.empty() || value.size() > 256 || value.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( "services.world.items_nearby filter values are out of bounds" );
        }
        result.push_back( value );
    };
    if( raw.is<std::string>() ) {
        append( raw );
    } else if( raw.get_type() == sol::type::table ) {
        const sol::table values = raw.as<sol::table>();
        const std::size_t count = require_dense_lua_array(
                                      values, "services.world.items_nearby filter", 0, 128 );
        for( std::size_t index = 1; index <= count; ++index ) {
            append( values.raw_get<sol::object>( index ) );
        }
    } else {
        throw std::invalid_argument( "services.world.items_nearby filter values must be strings or arrays" );
    }
    return result;
}

static bool map_item_matches_filter( const item &entry, const sol::table &descriptor )
{
    const std::vector<std::string> ids = map_filter_values( descriptor, "id" );
    const std::vector<std::string> excluded_ids = map_filter_values( descriptor, "id_blacklist" );
    const std::vector<std::string> categories = map_filter_values( descriptor, "category" );
    const std::vector<std::string> materials = map_filter_values( descriptor, "material" );
    const std::vector<std::string> flags = map_filter_values( descriptor, "flags" );
    const std::vector<std::string> excluded_flags = map_filter_values( descriptor, "excluded_flags" );
    const std::string id = entry.typeId().str();
    if( !ids.empty() && std::find( ids.begin(), ids.end(), id ) == ids.end() ) {
        return false;
    }
    if( std::find( excluded_ids.begin(), excluded_ids.end(), id ) != excluded_ids.end() ) {
        return false;
    }
    const std::string category = ccb::domains::items::get_category_shallow( entry ).get_id().str();
    if( !categories.empty() &&
        std::find( categories.begin(), categories.end(), category ) == categories.end() ) {
        return false;
    }
    if( !materials.empty() && std::none_of( materials.begin(), materials.end(),
    [&entry]( const std::string & value ) {
    return entry.made_of( material_id( value ) ) > 0;
    } ) ) {
        return false;
    }
    if( !flags.empty() && std::none_of( flags.begin(), flags.end(),
    [&entry]( const std::string & value ) {
    return entry.has_flag( flag_id( value ) );
    } ) ) {
        return false;
    }
    if( std::any_of( excluded_flags.begin(), excluded_flags.end(),
    [&entry]( const std::string & value ) {
    return entry.has_flag( flag_id( value ) );
    } ) ) {
        return false;
    }
    for( const char *key : {
             "uses_energy", "is_chargeable"
         } ) {
        const sol::object raw = descriptor.raw_get<sol::object>( key );
        if( raw.valid() && raw.get_type() != sol::type::nil ) {
            if( !raw.is<bool>() ) {
                throw std::invalid_argument( "services.world.items_nearby filter booleans are required" );
            }
            const bool actual = std::string_view( key ) == "uses_energy" ?
                                ccb::domains::items::uses_energy( entry ) : ccb::domains::items::is_chargeable( entry );
            if( actual != raw.as<bool>() ) {
                return false;
            }
        }
    }
    for( const char *key : {
             "worn_only", "wielded_only", "held_only"
         } ) {
        const sol::object raw = descriptor.raw_get<sol::object>( key );
        if( raw.valid() && raw.get_type() != sol::type::nil ) {
            if( !raw.is<bool>() ) {
                throw std::invalid_argument( "services.world.items_nearby filter booleans are required" );
            }
            if( raw.as<bool>() ) {
                return false;
            }
        }
    }
    for( const auto &member : descriptor ) {
        if( !member.first.is<std::string>() ) {
            throw std::invalid_argument( "services.world.items_nearby filter keys must be strings" );
        }
        const std::string key = member.first.as<std::string>();
        if( key != "id" && key != "id_blacklist" && key != "category" &&
            key != "material" && key != "flags" && key != "excluded_flags" &&
            key != "uses_energy" && key != "is_chargeable" && key != "worn_only" &&
            key != "wielded_only" && key != "held_only" ) {
            throw std::invalid_argument( "services.world.items_nearby unknown filter field '" + key + "'" );
        }
    }
    return true;
}

static map_item_options read_map_item_options(
    const sol::optional<sol::table> &requested )
{
    map_item_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name =
        "services.world.items_nearby";
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const int number = key == "filters" ? 0 :
                           require_integer_option(
                               entry.second, std::string( api_name ), key );
        if( key != "filters" && number < 0 ) {
            throw std::invalid_argument(
                std::string( api_name ) + " numeric options cannot be negative" );
        }
        if( key == "min_radius" ) {
            result.min_radius =
                std::min( number, maximum_location_search_radius );
        } else if( key == "max_radius" ) {
            result.max_radius =
                std::min( number, maximum_location_search_radius );
        } else if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min(
                                    number,
                                    static_cast<int>(
                                        maximum_offset ) ) );
        } else if( key == "limit" ) {
            result.limit =
                std::min( number, maximum_map_item_limit );
        } else if( key == "filters" ) {
            if( entry.second.get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " filters must be a dense descriptor array" );
            }
            result.filters = entry.second.as<sol::table>();
        } else {
            throw std::invalid_argument(
                std::string( api_name ) +
                " received unknown option '" + key + "'" );
        }
    }
    if( result.min_radius > result.max_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " min_radius cannot exceed max_radius" );
    }
    return result;
}

static map_item_options read_point_page_options(
    const sol::optional<sol::table> &requested )
{
    map_item_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name =
        "services.world.points_nearby";
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const int number =
            require_integer_option(
                entry.second, std::string( api_name ), key );
        if( key != "filters" && number < 0 ) {
            throw std::invalid_argument(
                std::string( api_name ) + " numeric options cannot be negative" );
        }
        if( key == "min_radius" ) {
            result.min_radius =
                std::min( number, maximum_location_search_radius );
        } else if( key == "max_radius" ) {
            result.max_radius =
                std::min( number, maximum_location_search_radius );
        } else if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min(
                                    number,
                                    static_cast<int>(
                                        maximum_offset ) ) );
        } else if( key == "limit" ) {
            result.limit =
                std::min( number, maximum_map_item_limit );
        } else {
            throw std::invalid_argument(
                std::string( api_name ) +
                " received unknown option '" + key + "'" );
        }
    }
    if( result.min_radius > result.max_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " min_radius cannot exceed max_radius" );
    }
    return result;
}

static vehicle_options read_vehicle_options(
    const sol::optional<sol::table> &requested )
{
    vehicle_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name =
        "services.world.vehicles";
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const int number =
            require_integer_option(
                entry.second, std::string( api_name ), key );
        if( number < 0 ) {
            throw std::invalid_argument(
                std::string( api_name ) + " numeric options cannot be negative" );
        }
        if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min(
                                    number,
                                    static_cast<int>(
                                        maximum_offset ) ) );
        } else if( key == "limit" ) {
            result.limit =
                std::min( number, maximum_vehicle_limit );
        } else {
            throw std::invalid_argument(
                std::string( api_name ) +
                " received unknown option '" + key + "'" );
        }
    }
    return result;
}

sol::table world_points_nearby(
    sol::this_state lua,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested_options )
{
    constexpr std::string_view api_name =
        "services.world.points_nearby";
    if( origin.native_origin() != coords::origin::abs ||
        origin.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    const map_item_options options =
        read_point_page_options(
            requested_options );
    const tripoint_abs_ms center(
        origin.to_native() );
    const std::vector<tripoint_abs_ms> positions =
        closest_points_first(
            center, options.min_radius,
            options.max_radius );
    const std::size_t first =
        std::min( options.offset, positions.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            positions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        sol::table value = state.create_table();
        value["position"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                positions[index].raw() );
        value["distance"] =
            rl_dist( center, positions[index] );
        items[index - first + 1] =
            std::move( value );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["origin"] = origin;
    result["min_radius"] = options.min_radius;
    result["max_radius"] = options.max_radius;
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = positions.size();
    result["returned"] = last - first;
    result["has_more"] = last < positions.size();
    return result;
}

sol::table world_items_nearby(
    sol::this_state lua,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.world.items_nearby";
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms center =
        require_loaded_position(
            here, origin, std::string( api_name ) );
    const map_item_options options =
        read_map_item_options( requested_options );
    std::vector<sol::table> filters;
    if( options.filters ) {
        const std::size_t count = require_dense_lua_array(
                                      *options.filters, "services.world.items_nearby filters", 0, 128 );
        filters.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object descriptor = options.filters->raw_get<sol::object>( index );
            if( !descriptor.is<sol::table>() ) {
                throw std::invalid_argument(
                    "services.world.items_nearby filters must contain descriptor tables" );
            }
            filters.push_back( descriptor.as<sol::table>() );
        }
    }

    struct match {
        item *value = nullptr;
        tripoint_abs_ms position = tripoint_abs_ms::zero;
        int distance = 0;
    };
    std::vector<match> matches;
    for( const tripoint_bub_ms &position :
         here.points_in_radius(
             center, options.max_radius ) ) {
        if( !here.inbounds( position ) ) {
            continue;
        }
        const int distance =
            rl_dist( center, position );
        if( distance < options.min_radius ) {
            continue;
        }
        const tripoint_abs_ms absolute =
            here.get_abs( position );
        for( item &entry : here.i_at( position ) ) {
            if( !filters.empty() && std::none_of( filters.begin(), filters.end(),
            [&entry]( const sol::table & descriptor ) {
            return map_item_matches_filter( entry, descriptor );
            } ) ) {
                continue;
            }
            matches.push_back( {
                &entry, absolute, distance
            } );
        }
    }
    std::sort(
        matches.begin(), matches.end(),
    []( const match & lhs, const match & rhs ) {
        if( lhs.position.z() != rhs.position.z() ) {
            return lhs.position.z() < rhs.position.z();
        }
        if( lhs.position.y() != rhs.position.y() ) {
            return lhs.position.y() < rhs.position.y();
        }
        if( lhs.position.x() != rhs.position.x() ) {
            return lhs.position.x() < rhs.position.x();
        }
        return lhs.value->uid().get_value() <
               rhs.value->uid().get_value();
    } );

    const std::size_t first =
        std::min( options.offset, matches.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            matches.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        const match &found = matches[index];
        item &entry = *found.value;
        sol::table value = state.create_table();
        value["handle"] = make_map_item_handle(
                              entry, found.position,
                              runtime_generation,
                              world_generation );
        value["uid"] = entry.uid().get_value();
        value["id"] = script_game_id(
                          "item", entry.typeId().str() );
        value["name"] = entry.tname();
        value["position"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                found.position.raw() );
        value["distance"] = found.distance;
        value["charges"] = entry.charges;
        value["count_by_charges"] =
            entry.count_by_charges();
        value["active"] = entry.active;
        items[index - first + 1] =
            std::move( value );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["origin"] = origin;
    result["min_radius"] = options.min_radius;
    result["max_radius"] = options.max_radius;
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = matches.size();
    result["returned"] = last - first;
    result["has_more"] = last < matches.size();
    return result;
}

sol::table world_vehicles(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const vehicle_options options =
        read_vehicle_options( requested_options );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        throw std::runtime_error( "services.world.vehicles requires an active game" );
    }
    map &here = world->current_map();
    VehicleList entries = here.get_vehicles();
    entries.erase(
        std::remove_if(
            entries.begin(), entries.end(),
    []( const wrapped_vehicle & entry ) {
        return entry.v == nullptr;
    } ),
    entries.end() );
    std::sort(
        entries.begin(), entries.end(),
        [&here]( const wrapped_vehicle & lhs,
    const wrapped_vehicle & rhs ) {
        const tripoint_abs_ms left =
            here.get_abs( lhs.pos );
        const tripoint_abs_ms right =
            here.get_abs( rhs.pos );
        if( left.z() != right.z() ) {
            return left.z() < right.z();
        }
        if( left.y() != right.y() ) {
            return left.y() < right.y();
        }
        return left.x() < right.x();
    } );
    const std::size_t offset =
        std::min( options.offset, entries.size() );
    const std::size_t returned = std::min(
                                     entries.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        const wrapped_vehicle &wrapped =
            entries[offset + index];
        vehicle &entry = *wrapped.v;
        const tripoint_abs_ms position =
            here.get_abs( wrapped.pos );
        sol::table value = state.create_table();
        value["handle"] = make_vehicle_handle(
                              entry, position,
                              runtime_generation,
                              world_generation );
        value["name"] = entry.disp_name();
        value["prototype"] = entry.type.str();
        value["position"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                position.raw() );
        items[index + 1] = std::move( value );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = entries.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < entries.size();
    return result;
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
