#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/items/item_reload.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_services_detail
{

sol::table relocation_snapshot(
    sol::state_view state, ccb::sim::WorldRuntime *world, const bool changed )
{
    if( world == nullptr ) {
        throw std::runtime_error( "services.relocation requires an active game" );
    }
    const Character &player = world->u();
    sol::table value = state.create_table();
    value["changed"] = changed;
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs,
                            coords::scale::map_square,
                            player.pos_abs().raw() );
    value["overmap_terrain"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::overmap_terrain,
            player.pos_abs_omt().raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

character_teleport_options read_character_teleport_options(
    const sol::optional<sol::table> &requested_options, const std::string_view api_name )
{
    const std::string name( api_name );
    character_teleport_options result;
    if( !requested_options ) {
        return result;
    }

    for( const auto &[key_object, value_object] : *requested_options ) {
        if( !key_object.is<std::string>() ) {
            throw std::invalid_argument(
                name + " option names must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "force" ) {
            if( !value_object.is<bool>() ) {
                throw std::invalid_argument(
                    name + " force must be a boolean" );
            }
            result.force = value_object.as<bool>();
        } else if( key == "force_safe" ) {
            if( !value_object.is<bool>() ) {
                throw std::invalid_argument(
                    name + " force_safe must be a boolean" );
            }
            result.force_safe = value_object.as<bool>();
        } else {
            throw std::invalid_argument(
                name + " received unsupported option '" +
                key + "'" );
        }
    }
    return result;
}

relocation_move_options read_relocation_move_options(
    const sol::optional<sol::table> &requested )
{
    relocation_move_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &field : *requested ) {
        if( field.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.relocation.move option names must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key != "strict" ) {
            if( key == "force" ) {
                throw std::invalid_argument(
                    "services.relocation.move does not support force; only strict is accepted" );
            }
            throw std::invalid_argument(
                "services.relocation.move received unsupported option '" + key +
                "'; only strict is accepted" );
        }
        if( !field.second.is<bool>() ) {
            throw std::invalid_argument(
                "services.relocation.move strict must be a boolean" );
        }
        result.strict = field.second.as<bool>();
        if( !result.strict ) {
            throw std::invalid_argument(
                "services.relocation.move requires strict=true; force is unsupported" );
        }
    }
    return result;
}

void translate_relocated_linked_items(
    visitable &items, const tripoint_rel_ms &offset )
{
    static constexpr std::string_view cable_turn_key =
        "eoc_cable_relocation_turn";
    items.visit_items( [&]( item * entry, item * ) {
        if( ccb::domains::items::has_link_data( *( entry ) ) &&
            !ccb::domains::items::has_no_links( *( entry ) ) &&
            ccb::domains::items::link( *( entry ) ).t_abs_pos != tripoint_abs_ms::invalid ) {
            ccb::domains::items::link( *( entry ) ).t_abs_pos += offset;
            ccb::domains::items::link( *( entry ) ).s_bub_pos = tripoint_bub_ms::invalid;
            entry->set_var( std::string( cable_turn_key ), -1 );
        }
        return VisitResponse::NEXT;
    } );
}

void require_relocated_linked_item_targets_fit(
    visitable &items, const tripoint_rel_ms &offset,
    const std::string_view api_name )
{
    items.visit_items( [&]( item * entry, item * ) {
        if( ccb::domains::items::has_link_data( *( entry ) ) &&
            !ccb::domains::items::has_no_links( *( entry ) ) &&
            ccb::domains::items::link( *( entry ) ).t_abs_pos != tripoint_abs_ms::invalid ) {
            const tripoint_abs_ms &target = ccb::domains::items::link( *( entry ) ).t_abs_pos;
            // Wide coordinate calculations must retain all 64 bits before native conversion.
            // NOLINTNEXTLINE(cata-combine-locals-into-point)
            const std::int64_t x = static_cast<std::int64_t>( target.x() ) + offset.x();
            const std::int64_t y = static_cast<std::int64_t>( target.y() ) + offset.y();
            const std::int64_t z = static_cast<std::int64_t>( target.z() ) + offset.z();
            if( x < std::numeric_limits<int>::min() || x > std::numeric_limits<int>::max() ||
                y < std::numeric_limits<int>::min() || y > std::numeric_limits<int>::max() ||
                z < std::numeric_limits<int>::min() || z > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " linked item target exceeds the native map-square coordinate range" );
            }
        }
        return VisitResponse::NEXT;
    } );
}

sol::table creature_relocation_snapshot(
    sol::state_view state, Creature &creature, const bool changed,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table value = state.create_table();
    value["changed"] = changed;
    value["scope"] = creature_scope( creature );
    value["handle"] = make_creature_handle(
                          creature, runtime_generation,
                          world_generation );
    value["position"] = absolute_position( creature );
    value["overmap_terrain"] = script_tripoint_coord::from_native(
                                   coords::origin::abs,
                                   coords::scale::overmap_terrain,
                                   project_to<coords::omt>(
                                       creature.pos_abs() ).raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static game_handle make_relocated_vehicle_handle(
    vehicle &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = entry.pos_abs();
    game_handle_locator locator;
    locator.scope = "map_vehicle";
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return game_handle::from_vehicle(
               entry, std::move( locator ),
               runtime_generation, world_generation );
}

sol::table vehicle_relocation_snapshot(
    sol::state_view state, vehicle &entry, const bool changed,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = entry.pos_abs();
    sol::table result = state.create_table();
    result["changed"] = changed;
    result["scope"] = "vehicle";
    result["handle"] = make_relocated_vehicle_handle(
                           entry, runtime_generation, world_generation );
    result["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs,
                             coords::scale::map_square,
                             position.raw() );
    result["overmap_terrain"] = script_tripoint_coord::from_native(
                                    coords::origin::abs,
                                    coords::scale::overmap_terrain,
                                    project_to<coords::omt>(
                                        position ).raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( result ) ) );
}

std::optional<item_location> locate_relocation_item(
    ccb::sim::WorldRuntime *world,
    const game_handle &handle, item &resolved )
{
    const game_handle_locator &locator = handle.locator();
    if( world == nullptr || locator.scope != "map" || !locator.path.empty() ) {
        return std::nullopt;
    }
    map &here = world->current_map();
    const tripoint_abs_ms absolute( locator.x, locator.y, locator.z );
    if( !here.inbounds( absolute ) ) {
        return std::nullopt;
    }
    map_stack stack = here.i_at( here.get_bub( absolute ) );
    for( item &candidate : stack ) {
        if( &candidate == &resolved ) {
            return item_location( map_cursor( here, absolute ), &candidate );
        }
    }
    return std::nullopt;
}

void translate_vehicle_item_links(
    vehicle &entry, const tripoint_rel_ms &offset )
{
    for( const vpart_reference &part : entry.get_all_parts() ) {
        for( item &cargo :
             entry.get_items(
                 entry.part( part.part_index() ) ) ) {
            translate_relocated_linked_items(
                cargo, offset );
        }
    }
    for( const rider_data &rider : entry.get_riders() ) {
        if( rider.psg == nullptr ) {
            continue;
        }
        if( Character *character =
                rider.psg->as_character() ) {
            translate_relocated_linked_items(
                *character, offset );
        }
    }
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
