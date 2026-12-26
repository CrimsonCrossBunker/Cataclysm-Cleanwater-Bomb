#include "scripting/lua_platform/world/world_internal.h"
#include "domains/items/item_reload.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const flag_id json_flag_PRESERVE_SPAWN_LOC( "PRESERVE_SPAWN_LOC" );

namespace cata::lua_platform::world_detail
{

sol::table transform_line(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &first_position,
    const script_tripoint_coord &second_position,
    const script_game_id &requested_transform )
{
    constexpr std::string_view api_name =
        "services.world.transform_line";
    require_id_kind(
        requested_transform, "terrain_furniture_transform",
        std::string( api_name ) );
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms first = require_loaded_position(
                                      here, first_position,
                                      std::string( api_name ) );
    const tripoint_bub_ms second = require_loaded_position(
                                       here, second_position,
                                       std::string( api_name ) );
    const int length = std::max( {
        std::abs( first.x() - second.x() ),
        std::abs( first.y() - second.y() ),
        std::abs( first.z() - second.z() )
    } ) + 1;
    if( length > maximum_transform_line_length ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " line length exceeds the 4096-tile limit" );
    }
    const tripoint_abs_ms first_absolute =
        here.get_abs( first );
    const tripoint_abs_ms second_absolute =
        here.get_abs( second );
    const std::vector<tripoint_abs_ms> points =
        line_to( first_absolute, second_absolute );
    std::vector<std::pair<ter_str_id, furn_str_id>> before;
    before.reserve( points.size() );
    for( const tripoint_abs_ms &point : points ) {
        const tripoint_bub_ms local = here.get_bub( point );
        before.emplace_back( here.ter( local ).id(), here.furn( local ).id() );
    }
    const ter_furn_transform_id transform( requested_transform.value() );
    here.transform_line( transform, first_absolute, second_absolute );
    std::size_t changed = 0;
    for( std::size_t index = 0; index < points.size(); ++index ) {
        const tripoint_bub_ms local = here.get_bub( points[index] );
        if( before[index].first != here.ter( local ).id() ||
            before[index].second != here.furn( local ).id() ) {
            ++changed;
        }
    }
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["first"] = first_position;
    value["second"] = second_position;
    value["tiles"] = points.size();
    value["changed"] = changed;
    value["transform"] = requested_transform;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table emit_field_at(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested_emission,
    const sol::optional<double> &requested_chance )
{
    constexpr std::string_view api_name =
        "services.world.emit";
    const emit_id emission( requested_emission );
    if( requested_emission.empty() ||
        requested_emission.size() > 256 ||
        !emission.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid bounded emission id" );
    }
    const double chance = requested_chance.value_or( 1.0 );
    if( !std::isfinite( chance ) ||
        chance < 0.0 || chance > 1000.0 ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " chance must be finite and within 0..1000" );
    }
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    map &here = world->current_map();
    const tripoint_bub_ms local =
        require_loaded_position(
            here, position, std::string( api_name ) );
    here.emit_field(
        local, emission, static_cast<float>( chance ) );
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["emission"] = requested_emission;
    value["position"] = position;
    value["chance"] = chance;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

static void configure_world_spawn_item(
    item &entry, const std::vector<flag_id> &flags,
    const tripoint_abs_ms &position )
{
    for( const flag_id &flag : flags ) {
        entry.set_flag( flag );
    }
    if( entry.has_flag(
            json_flag_PRESERVE_SPAWN_LOC ) ) {
        ccb::domains::items::preserve_location( entry,  position );
    }
}

sol::table spawn_item(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const script_game_id &requested,
    const std::int64_t quantity,
    const bool allow_overflow,
    const std::vector<flag_id> &flags,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.world.spawn_item";
    require_id_kind(
        requested, "item", std::string( api_name ) );
    if( quantity <= 0 ||
        quantity > maximum_spawn_quantity ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " quantity is outside its limit" );
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    ccb::sim::WorldRuntime &rt = *world;
    map &here = rt.current_map();
    const tripoint_bub_ms local =
        require_loaded_position(
            here, position, std::string( api_name ) );
    const tripoint_abs_ms absolute =
        here.get_abs( local );
    const time_point now = calendar::now( rt );
    const itype_id native( requested.value() );
    const item prototype( native, now );
    const bool count_by_charges =
        prototype.count_by_charges();
    if( !count_by_charges &&
        quantity > maximum_spawn_instances ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " cannot create more than 100 item instances at once" );
    }
    const int attempts = count_by_charges ? 1 :
                         static_cast<int>( quantity );
    sol::state_view state( lua );
    sol::table items = state.create_table( attempts, 0 );
    int returned = 0;
    std::int64_t added_quantity = 0;
    for( int index = 0; index < attempts; ++index ) {
        item created(
            native, now,
            count_by_charges ?
            static_cast<int>( quantity ) : -1 );
        configure_world_spawn_item( created, flags, absolute );
        if( !count_by_charges ) {
            const itype_id default_ammo = created.ammo_default();
            if( !default_ammo.is_null() ) {
                created.ammo_set( default_ammo );
            }
        }
        item_location added =
            here.add_item_or_charges_ret_loc(
                local, std::move( created ), allow_overflow );
        if( !added ) {
            break;
        }
        ++returned;
        added_quantity += count_by_charges ?
                          quantity : 1;
        sol::table value = state.create_table();
        value["handle"] = make_map_item_handle(
                              *added, added.pos_abs(),
                              runtime_generation,
                              world_generation );
        value["uid"] = added->uid().get_value();
        value["id"] = requested;
        value["name"] = added->tname();
        value["charges"] = added->charges;
        items[returned] = std::move( value );
    }
    sol::table value = state.create_table();
    value["id"] = requested;
    value["requested"] = quantity;
    value["added"] = added_quantity;
    value["rejected"] =
        quantity - added_quantity;
    value["count_by_charges"] =
        count_by_charges;
    value["instances"] = returned;
    value["items"] = std::move( items );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

std::vector<flag_id> read_world_spawn_flags(
    const sol::optional<sol::table> &requested,
    const std::string_view api_name )
{
    std::map<std::size_t, flag_id> indexed;
    if( requested ) {
        for( const auto &entry : *requested ) {
            if( !entry.first.is<lua_Integer>() ||
                !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " flags must be a dense GameId<json_flag> array" );
            }
            const lua_Integer raw_index =
                entry.first.as<lua_Integer>();
            if( raw_index <= 0 ||
                static_cast<std::uint64_t>( raw_index ) >
                maximum_world_spawn_flags ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " flag index must be within 1..128" );
            }
            const script_game_id id =
                entry.second.as<script_game_id>();
            require_id_kind(
                id, "json_flag", std::string( api_name ) );
            indexed.emplace(
                static_cast<std::size_t>( raw_index ),
                flag_id( id.value() ) );
        }
    }
    if( !indexed.empty() &&
        indexed.rbegin()->first != indexed.size() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " flags must not contain holes" );
    }
    std::vector<flag_id> result;
    result.reserve( indexed.size() );
    for( const auto &[index, flag] : indexed ) {
        static_cast<void>( index );
        result.push_back( flag );
    }
    return result;
}

static sol::table place_world_spawn_items(
    sol::this_state lua, ccb::sim::WorldRuntime &rt,
    std::vector<item> generated,
    const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms absolute = require_absolute_ms(
                                         position,
                                         "services.world item spawning" );
    map &here = rt.current_map();
    const std::optional<tripoint_bub_ms> local_position =
        map_bubble_position_if_representable( here, absolute );
    const bool loaded = local_position && here.inbounds( *local_position );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( generated.size() ), 0 );
    std::size_t added_count = 0;
    if( loaded ) {
        for( item &created : generated ) {
            item_location added =
                here.add_item_or_charges_ret_loc(
                    *local_position, std::move( created ), false );
            if( !added ) {
                break;
            }
            sol::table entry = state.create_table();
            entry["handle"] = make_map_item_handle(
                                  *added, absolute,
                                  runtime_generation,
                                  world_generation );
            entry["uid"] = added->uid().get_value();
            entry["id"] = script_game_id(
                              "item", added->typeId().str() );
            entry["name"] = added->tname();
            entry["charges"] = added->charges;
            items[++added_count] = std::move( entry );
        }
    } else {
        tinymap distant( here.world() ? here.world() : &rt );
        const tripoint_abs_omt distant_origin =
            project_to<coords::omt>( absolute );
        const int factor = coords::map_squares_per( coords::scale::overmap_terrain );
        const int distant_map_max_offset =
            distant.cast_to_map()->getmapsize() * coords::map_squares_per( coords::scale::submap ) - 1;
        checked_scale_up_axis(
            distant_origin.x(), factor, distant_map_max_offset,
            "services.world item spawning" );
        checked_scale_up_axis(
            distant_origin.y(), factor, distant_map_max_offset,
            "services.world item spawning" );
        distant.load( distant_origin, false );
        const tripoint_omt_ms local = distant.get_omt( absolute );
        for( item &created : generated ) {
            item &added = distant.add_item_or_charges(
                              local, std::move( created ), false );
            if( added.is_null() ) {
                break;
            }
            sol::table entry = state.create_table();
            entry["handle"] = sol::nil;
            entry["uid"] = added.uid().get_value();
            entry["id"] = script_game_id(
                              "item", added.typeId().str() );
            entry["name"] = added.tname();
            entry["charges"] = added.charges;
            items[++added_count] = std::move( entry );
        }
    }
    sol::table value = state.create_table();
    value["position"] = position;
    value["loaded"] = loaded;
    value["generated"] = generated.size();
    value["added"] = added_count;
    value["rejected"] = generated.size() - added_count;
    value["items"] = std::move( items );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table spawn_world_item_group(
    sol::this_state lua, const script_tripoint_coord &position,
    const script_game_id &group,
    const sol::optional<sol::table> &requested_flags,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.world.spawn_item_group";
    require_id_kind(
        group, "item_group", std::string( api_name ) );
    const tripoint_abs_ms absolute = require_absolute_ms(
                                         position,
                                         std::string( api_name ) );
    const std::vector<flag_id> flags =
        read_world_spawn_flags(
            requested_flags, api_name );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    ccb::sim::WorldRuntime &rt = *world;
    item_group::ItemList generated = item_group::items_from(
                                         item_group_id( group.value() ),
                                         calendar::now( rt ) );
    if( generated.size() > maximum_world_group_items ) {
        sol::state_view state( lua );
        return make_game_error_result( state, {
            "result_limit",
            "The item group generated more than 256 top-level items"
        } );
    }
    for( item &entry : generated ) {
        configure_world_spawn_item(
            entry, flags, absolute );
    }
    return place_world_spawn_items(
               lua, rt, std::move( generated ), position,
               runtime_generation, world_generation );
}

sol::table spawn_world_item_in_container(
    sol::this_state lua, const script_tripoint_coord &position,
    const script_game_id &contents_id,
    const std::int64_t quantity,
    const script_game_id &container_id,
    const sol::optional<sol::table> &requested_flags,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.world.spawn_item_in_container";
    require_id_kind(
        contents_id, "item", std::string( api_name ) );
    require_id_kind(
        container_id, "item", std::string( api_name ) );
    if( quantity <= 0 || quantity > maximum_spawn_quantity ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " quantity is outside its limit" );
    }
    const tripoint_abs_ms absolute = require_absolute_ms(
                                         position,
                                         std::string( api_name ) );
    const std::vector<flag_id> flags =
        read_world_spawn_flags(
            requested_flags, api_name );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    item contents(
        itype_id( contents_id.value() ),
        now );
    contents.charges = static_cast<int>( quantity );
    configure_world_spawn_item(
        contents, flags, absolute );
    item container(
        itype_id( container_id.value() ),
        now );
    container.put_in(
        contents, pocket_type::CONTAINER );
    std::vector<item> generated;
    generated.push_back( std::move( container ) );
    return place_world_spawn_items(
               lua, rt, std::move( generated ), position,
               runtime_generation, world_generation );
}

sol::table remove_item(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.world.remove_item";
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        return make_game_error_result( state, {
            "unavailable",
            "No active world runtime is available"
        } );
    }
    map &here = world->current_map();
    const tripoint_bub_ms local =
        require_loaded_position(
            here, position, std::string( api_name ) );
    map_stack entries = here.i_at( local );
    const auto found = std::find_if(
                           entries.begin(), entries.end(),
    [&resolved]( const item & entry ) {
        return &entry == resolved.value;
    } );
    if( found == entries.end() ) {
        return make_game_error_result(
        state, game_handle_error{
            "wrong_location",
            "The item is not a top-level item at the requested map tile"
        } );
    }
    sol::table value = state.create_table();
    value["uid"] =
        resolved.value->uid().get_value();
    value["id"] = script_game_id(
                      "item",
                      resolved.value->typeId().str() );
    value["name"] = resolved.value->tname();
    here.i_rem( local, resolved.value );
    value["removed"] = true;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
