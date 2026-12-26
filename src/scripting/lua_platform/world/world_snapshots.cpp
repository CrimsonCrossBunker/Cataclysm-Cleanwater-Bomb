#include "scripting/lua_platform/world/world_internal.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

static void read_tile_option(
    tile_options &result, const std::string &key,
    const sol::object &value, const std::string &api_name )
{
    const int number =
        require_integer_option( value, api_name, key );
    if( key == "item_limit" ) {
        result.item_limit =
            std::min( number, maximum_tile_item_limit );
    } else if( key == "field_limit" ) {
        result.field_limit =
            std::min( number, maximum_tile_field_limit );
    } else {
        throw std::invalid_argument(
            api_name + " received unknown option '" + key + "'" );
    }
}

static region_options read_region_options(
    const sol::optional<sol::table> &requested )
{
    region_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.world.region";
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
        if( key == "radius" ) {
            result.radius =
                std::min( number, maximum_region_radius );
        } else if( key == "radius_z" ) {
            result.radius_z =
                std::min( number, maximum_region_radius_z );
        } else if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min(
                                    number,
                                    static_cast<int>(
                                        maximum_offset ) ) );
        } else if( key == "limit" ) {
            result.limit =
                std::min( number, maximum_region_limit );
        } else {
            read_tile_option(
                result.tile, key, entry.second,
                std::string( api_name ) );
        }
    }
    return result;
}

game_handle make_map_item_handle(
    item &entry, const tripoint_abs_ms &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    game_handle_locator locator;
    locator.scope = "map";
    locator.stable_id = entry.uid().get_value();
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return game_handle::from_item(
               entry, std::move( locator ),
               runtime_generation, world_generation );
}

game_handle make_vehicle_handle(
    vehicle &entry, const tripoint_abs_ms &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    game_handle_locator locator;
    locator.scope = "map_vehicle";
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return game_handle::from_vehicle(
               entry, std::move( locator ),
               runtime_generation, world_generation );
}

sol::table snapshot_fields(
    sol::state_view lua, const field &entries,
    const int limit )
{
    std::vector<const field_entry *> ordered;
    ordered.reserve( entries.field_count() );
    for( const auto &pair : entries ) {
        ordered.push_back( &pair.second );
    }
    std::sort(
        ordered.begin(), ordered.end(),
    []( const field_entry * lhs, const field_entry * rhs ) {
        // Technical IDs use a stable, language-independent order.
        return field_type_str_id::LexCmp{}(
                   lhs->get_field_type().id(), rhs->get_field_type().id() );
    } );

    const std::size_t returned = std::min(
                                     ordered.size(),
                                     static_cast<std::size_t>( limit ) );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        const field_entry &entry = *ordered[index];
        sol::table value = lua.create_table();
        value["id"] = script_game_id(
                          "field",
                          entry.get_field_type().id().str() );
        value["name"] = entry.name();
        value["intensity"] =
            entry.get_field_intensity();
        value["maximum_intensity"] =
            entry.get_max_field_intensity();
        value["age"] =
            script_time_duration::from_native(
                entry.get_field_age() );
        value["dangerous"] = entry.is_dangerous();
        value["mop_safe"] = entry.is_mopsafe();
        items[index + 1] = std::move( value );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = ordered.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < ordered.size();
    return result;
}

static sol::table snapshot_items(
    sol::state_view lua, map_stack entries,
    const tripoint_abs_ms &position, const int limit,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::size_t total = entries.size();
    const std::size_t returned = std::min(
                                     total,
                                     static_cast<std::size_t>( limit ) );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( item &entry : entries ) {
        if( index >= returned ) {
            break;
        }
        sol::table value = lua.create_table();
        value["handle"] = make_map_item_handle(
                              entry, position,
                              runtime_generation,
                              world_generation );
        value["uid"] = entry.uid().get_value();
        value["id"] = script_game_id(
                          "item", entry.typeId().str() );
        value["name"] = entry.tname();
        value["charges"] = entry.charges;
        value["count_by_charges"] =
            entry.count_by_charges();
        value["active"] = entry.active;
        items[index + 1] = std::move( value );
        ++index;
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < total;
    return result;
}

static sol::table snapshot_vehicle_at(
    sol::state_view lua, map &here,
    const tripoint_bub_ms &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table result = lua.create_table();
    const optional_vpart_position found =
        here.veh_at( position );
    if( !found ) {
        result["present"] = false;
        return result;
    }
    vehicle &entry = found->vehicle();
    const tripoint_abs_ms absolute =
        found->pos_abs();
    result["present"] = true;
    result["handle"] = make_vehicle_handle(
                           entry, absolute,
                           runtime_generation,
                           world_generation );
    result["name"] = entry.disp_name();
    result["prototype"] = entry.type.str();
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            absolute.raw() );
    result["part_index"] =
        static_cast<std::size_t>(
            found->part_index() );
    result["inside"] = found->is_inside();
    if( const std::optional<std::string> label =
            found->get_label() ) {
        result["label"] = *label;
    } else {
        result["label"] = sol::nil;
    }
    return result;
}

static sol::table snapshot_tile(
    sol::state_view lua, map &here,
    const tripoint_bub_ms &position,
    const tile_options &options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms absolute =
        here.get_abs( position );
    const ter_id terrain = here.ter( position );
    const furn_id furniture = here.furn( position );
    const trap &trap_at_position =
        here.tr_at( position );
    sol::table result = lua.create_table();
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            absolute.raw() );
    result["terrain"] = script_game_id(
                            "terrain",
                            terrain.id().str() );
    result["terrain_name"] =
        here.tername( position );
    if( furniture.id().is_null() ) {
        result["furniture"] = sol::nil;
        result["furniture_name"] = sol::nil;
    } else {
        result["furniture"] = script_game_id(
                                  "furniture",
                                  furniture.id().str() );
        result["furniture_name"] =
            here.furnname( position );
    }
    if( trap_at_position.is_null() ) {
        result["trap"] = sol::nil;
        result["trap_name"] = sol::nil;
        result["trap_benign"] = sol::nil;
    } else {
        result["trap"] = script_game_id(
                             "trap",
                             trap_at_position.id.str() );
        result["trap_name"] =
            trap_at_position.name();
        result["trap_benign"] =
            trap_at_position.is_benign();
    }
    result["outside"] =
        here.is_outside( position );
    result["passable"] =
        here.passable( position );
    result["move_cost"] =
        here.move_cost( position );
    result["ambient_light"] =
        here.ambient_light_at( position );
    result["light_level"] =
        static_cast<int>( here.light_at( position ) );
    result["dangerous_field"] =
        here.dangerous_field_at( position );
    result["fields"] = snapshot_fields(
                           lua, here.field_at( position ),
                           options.field_limit );
    result["items"] = snapshot_items(
                          lua, here.i_at( position ),
                          absolute, options.item_limit,
                          runtime_generation,
                          world_generation );
    result["vehicle"] = snapshot_vehicle_at(
                            lua, here, position,
                            runtime_generation,
                            world_generation );
    return result;
}

sol::table world_region(
    sol::this_state lua,
    const script_tripoint_coord &center,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        throw std::runtime_error( "services.world.region requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms local_center =
        require_loaded_position(
            here, center, "services.world.region" );
    const region_options options =
        read_region_options( requested_options );
    std::vector<tripoint_bub_ms> positions;
    for( const tripoint_bub_ms &position :
         here.points_in_radius(
             local_center, options.radius,
             options.radius_z ) ) {
        if( here.inbounds( position ) ) {
            positions.push_back( position );
        }
    }
    std::sort(
        positions.begin(), positions.end(),
        [&here]( const tripoint_bub_ms & lhs,
    const tripoint_bub_ms & rhs ) {
        const tripoint_abs_ms left = here.get_abs( lhs );
        const tripoint_abs_ms right = here.get_abs( rhs );
        if( left.z() != right.z() ) {
            return left.z() < right.z();
        }
        if( left.y() != right.y() ) {
            return left.y() < right.y();
        }
        return left.x() < right.x();
    } );
    const std::size_t offset =
        std::min( options.offset, positions.size() );
    const std::size_t returned = std::min(
                                     positions.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_tile(
                               state, here,
                               positions[offset + index],
                               options.tile,
                               runtime_generation,
                               world_generation );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = positions.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < positions.size();
    result["radius"] = options.radius;
    result["radius_z"] = options.radius_z;
    return result;
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
