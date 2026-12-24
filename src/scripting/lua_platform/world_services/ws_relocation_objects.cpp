#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const itype_id itype_power_cord( "power_cord" );

namespace cata::lua_platform::world_services_detail
{

static game_handle make_relocated_item_handle(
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

namespace
{

bool vehicle_point_is_loaded( map &here, const tripoint_abs_ms &point )
{
    return here.inbounds_z( point.z() ) &&
           ( here.supports_zlevels() ||
             point.z() == here.get_abs_sub().z() ) &&
           here.inbounds( point ) &&
           here.maptile_at( here.get_bub( point ) ).wrapped_submap() != nullptr;
}

std::optional<game_handle_error> validate_vehicle_relocation_source(
    ccb::sim::WorldRuntime *world,
    map &here,
    vehicle &entry,
    const tripoint_abs_ms &source_abs,
    tripoint_bub_ms &out_source_local )
{
    if( !vehicle_point_is_loaded( here, source_abs ) ) {
        return game_handle_error{
            "source_unloaded",
            "services.relocation.move requires the Vehicle source anchor to be loaded and in bounds"
        };
    }
    out_source_local = here.get_bub( source_abs );
    const optional_vpart_position source_vehicle = here.veh_at( out_source_local );
    if( !source_vehicle || &source_vehicle->vehicle() != &entry ) {
        return game_handle_error{
            "source_unloaded",
            "services.relocation.move requires the exact live Vehicle at its source anchor"
        };
    }
    for( const vpart_reference &part : entry.get_all_parts_with_fakes( true ) ) {
        const tripoint_rel_ms relative = part.pos_bub( here ) - out_source_local;
        const tripoint_abs_ms source_part = source_abs + relative;
        if( relative.z() != 0 || source_part.z() != source_abs.z() ) {
            return game_handle_error{
                "z_mismatch",
                "services.relocation.move requires the complete Vehicle footprint to stay on one z-level"
            };
        }
        if( !vehicle_point_is_loaded( here, source_part ) ) {
            return game_handle_error{
                "source_unloaded",
                "services.relocation.move requires the complete Vehicle source footprint to be loaded and in bounds"
            };
        }
    }
    if( !entry.get_riders().empty() || !entry.boarded_parts().empty() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a Vehicle with boarded passengers or riders"
        };
    }
    if( world != nullptr && world->sim_ops() != nullptr &&
        world->sim_ops()->remoteveh() == &entry ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a remotely controlled Vehicle"
        };
    }
    if( entry.is_towing() || entry.is_towed() || entry.has_tow_attached() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a Vehicle with towing or a tow attachment"
        };
    }
    Character &you = ( here.world() != nullptr ? here.world()->u() : world->u() );
    if( you.get_grab_type() == object_type::VEHICLE ) {
        const optional_vpart_position grabbed_vehicle = here.veh_at(
                    you.pos_bub() + you.body_state().grab_point );
        if( grabbed_vehicle && &grabbed_vehicle->vehicle() == &entry ) {
            return game_handle_error{
                "unsupported_state",
                "services.relocation.move does not support a Vehicle linked to a grab"
            };
        }
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_vehicle_relocation_target(
    map &here,
    vehicle &entry,
    const tripoint_abs_ms &source_abs,
    const tripoint_bub_ms &source_local,
    const tripoint_abs_ms &target_abs )
{
    if( target_abs.z() != source_abs.z() ) {
        return game_handle_error{
            "z_mismatch",
            "services.relocation.move requires the target token to use the Vehicle source z-level"
        };
    }
    if( !vehicle_point_is_loaded( here, target_abs ) ) {
        return game_handle_error{
            "target_unloaded",
            "services.relocation.move requires the Vehicle target anchor to be loaded and in bounds"
        };
    }
    static const std::string flag_wiring( "WIRING" );
    for( const vpart_reference &part : entry.get_all_parts_with_fakes( true ) ) {
        const tripoint_rel_ms relative = part.pos_bub( here ) - source_local;
        const tripoint_abs_ms target_part = target_abs + relative;
        if( relative.z() != 0 || target_part.z() != target_abs.z() ) {
            return game_handle_error{
                "z_mismatch",
                "services.relocation.move requires the complete Vehicle footprint to stay on one z-level"
            };
        }
        if( !vehicle_point_is_loaded( here, target_part ) ) {
            return game_handle_error{
                "target_unloaded",
                "services.relocation.move requires the complete Vehicle target footprint to be loaded and in bounds"
            };
        }
        if( part.info().has_flag( flag_wiring ) ||
            part.info().base_item == itype_power_cord ) {
            continue;
        }
        const veh_collision collision = entry.part_collision(
                                            here, part.part_index(), target_part, true, false );
        if( collision.type != veh_coll_nothing ) {
            return game_handle_error{
                "blocked",
                "services.relocation.move Vehicle footprint collides with terrain, furniture, field, Creature, or another Vehicle"
            };
        }
    }
    return std::nullopt;
}

} // namespace

sol::table relocate_vehicle_move(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const relocation_move_options options =
        read_relocation_move_options( requested_options );
    static_cast<void>( options );

    if( handle.kind() != game_handle_kind::vehicle ||
        handle.subtype_name() != "vehicle" ) {
        return make_game_error_result( state, {
            "unsupported",
            "services.relocation.move supports only an exact Vehicle handle"
        } );
    }

    const native_handle_result<vehicle> resolved =
        handle.resolve_vehicle( runtime_generation, world_generation );
    if( !resolved ) {
        if( resolved.error && ( resolved.error->code == "wrong_kind" ||
                                resolved.error->code == "wrong_subtype" ) ) {
            return make_game_error_result( state, {
                "unsupported",
                "services.relocation.move supports only an exact Vehicle handle"
            } );
        }
        return make_game_error_result( state, resolved.error.value_or(
        game_handle_error{
            "invalid_handle",
            "services.relocation.move could not resolve the Vehicle handle"
        } ) );
    }

    if( const std::optional<game_handle_error> token_error =
            validate_map_tile_token(
                target_token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *token_error );
    }

    vehicle &entry = *resolved.value;
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        return make_game_error_result( state, {
            "map_unavailable",
            "The active map is not available"
        } );
    }
    map &here = ( entry.world() != nullptr &&
                  entry.world()->active_map_context() != nullptr ) ? entry.world()->current_map() :
                world->current_map();
    const tripoint_abs_ms source_abs = entry.pos_abs();
    const tripoint_abs_ms target_abs = target_token.native_position();

    tripoint_bub_ms source_local;
    if( const std::optional<game_handle_error> source_error =
            validate_vehicle_relocation_source( world, here, entry, source_abs, source_local ) ) {
        return make_game_error_result( state, *source_error );
    }

    if( source_abs == target_abs ) {
        return vehicle_relocation_snapshot(
                   state, entry, false, runtime_generation,
                   world_generation );
    }

    if( const std::optional<game_handle_error> target_error =
            validate_vehicle_relocation_target(
                here, entry, source_abs, source_local, target_abs ) ) {
        return make_game_error_result( state, *target_error );
    }

    if( !teleport::teleport_vehicle( entry, target_abs, false ) ) {
        return make_game_error_result( state, {
            "blocked",
            "services.relocation.move could not teleport the Vehicle"
        } );
    }
    translate_vehicle_item_links( entry, entry.pos_abs() - source_abs );
    bump_map_mutation_epoch();
    return vehicle_relocation_snapshot(
               state, entry, true, runtime_generation,
               world_generation );
}

sol::table relocate_item(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool teleport )
{
    const std::string_view api_name = teleport ?
                                      "services.relocation.teleport_item" : "services.relocation.item_at";
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    map &here = require_active_map( world, api_name );
    const tripoint_abs_ms destination = require_absolute_ms(
                                            requested_position,
                                            api_name );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    sol::state_view state( lua );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    std::optional<item_location> source =
        locate_relocation_item( world, handle, *resolved.value );
    if( !source ) {
        return make_game_error_result( state, {
            "wrong_location",
            "The referenced item is not in a relocatable loaded location"
        } );
    }

    const tripoint_abs_ms before = source->pos_abs();
    const tripoint_rel_ms relocation_offset =
        checked_world_coordinate_offset( destination, before, api_name );
    const std::optional<tripoint_bub_ms> target_local =
        map_bubble_position_if_representable( here, destination );
    const bool target_is_loaded = target_local && here.inbounds( *target_local );
    item moved = **source;
    const item *const source_item = & **source;
    require_relocated_linked_item_targets_fit(
        moved, relocation_offset, api_name );
    translate_relocated_linked_items(
        moved, relocation_offset );

    sol::table value = state.create_table();
    const script_tripoint_coord before_value =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            before.raw() );
    value["source_removed"] = false;
    value["before"] = before_value;
    value["requested"] = requested_position;

    if( target_is_loaded ) {
        item &placed = teleport ? here.add_item_or_charges( *target_local, moved ) :
                       here.add_item( *target_local, std::move( moved ) );
        if( placed.is_null() ) {
            if( teleport ) {
                source->remove_item();
            }
            value["accepted"] = false;
            value["changed"] = teleport;
            value["source_removed"] = teleport;
            value["reason"] = "blocked";
            value["after"] = teleport ? sol::make_object( state, sol::nil ) :
                             sol::make_object( state, before_value );
            return make_game_value_result(
                       state, sol::make_object(
                           state, std::move( value ) ) );
        }
        const bool target_is_source = &placed == source_item;
        source->remove_item();
        value["source_removed"] = true;
        value["accepted"] = true;
        value["changed"] = true;
        value["remote"] = false;
        value["reason"] = sol::nil;
        value["after"] = requested_position;
        if( target_is_source ) {
            value["handle"] = sol::nil;
        } else {
            value["handle"] = make_relocated_item_handle(
                                  placed, destination,
                                  runtime_generation,
                                  world_generation );
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, std::move( value ) ) );
    }

    bool placed = false;
    {
        tinymap target_bay( here.world() ? here.world() : world );
        const tripoint_abs_omt target_omt = project_to<coords::omt>( destination );
        require_native_omt_map_load_range(
            target_omt, target_bay.cast_to_map()->getmapsize(), api_name );
        target_bay.load( target_omt, false );
        swap_map swap( *target_bay.cast_to_map() );
        item &remote_item = teleport ?
                            target_bay.add_item_or_charges( target_bay.get_omt( destination ), moved ) :
                            target_bay.add_item( target_bay.get_omt( destination ), std::move( moved ) );
        placed = !remote_item.is_null();
    }
    if( !placed ) {
        if( teleport ) {
            source->remove_item();
        }
        value["accepted"] = false;
        value["changed"] = teleport;
        value["source_removed"] = teleport;
        value["reason"] = "blocked";
        value["after"] = teleport ? sol::make_object( state, sol::nil ) :
                         sol::make_object( state, before_value );
        return make_game_value_result(
                   state, sol::make_object(
                       state, std::move( value ) ) );
    }
    source->remove_item();
    value["source_removed"] = true;
    value["accepted"] = true;
    value["changed"] = true;
    value["remote"] = true;
    value["reason"] = sol::nil;
    value["after"] = requested_position;
    value["handle"] = sol::nil;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
