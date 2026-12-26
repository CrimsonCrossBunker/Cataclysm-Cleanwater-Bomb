#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_riding( "riding" );

namespace cata::lua_platform::world_services_detail
{

creature_teleport_outcome perform_creature_teleport(
    ccb::sim::WorldRuntime *world,
    Creature &creature, const tripoint_abs_ms &destination, const character_teleport_options &options,
    const std::string_view api_name )
{
    map &here = require_active_map( world, api_name );
    const std::optional<tripoint_bub_ms> target_local =
        map_bubble_position_if_representable( here, destination );
    if( !target_local ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " destination exceeds the native map-square delta range" );
    }
    if( !here.inbounds( *target_local ) ) {
        require_avatar_overmap_load_range( destination, api_name );
    }
    const auto reference = creature.get_safe_reference();
    const Character *character = creature.as_character();
    const tripoint_abs_ms before = creature.pos_abs();
    const bool was_in_vehicle = character && character->body_state().in_vehicle;
    const bool accepted = teleport::teleport_to_point( creature, *target_local, true, false, false,
                          options.force, options.force_safe );
    Creature *moved = reference.get();
    if( !moved ) {
        bump_map_mutation_epoch();
        return { accepted, true };
    }
    const tripoint_abs_ms after = moved->pos_abs();
    Character *moved_character = moved->as_character();
    if( accepted && moved_character ) {
        translate_relocated_linked_items( *moved_character, after - before );
    }
    const bool changed = accepted || before != after ||
                         ( was_in_vehicle && moved_character && !moved_character->body_state().in_vehicle );
    if( changed ) {
        bump_map_mutation_epoch();
    }
    return { accepted, changed };
}

sol::table teleport_creature_to_position(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const creature_teleport_scope scope )
{
    const bool avatar_only = scope == creature_teleport_scope::avatar;
    const bool any_creature = scope == creature_teleport_scope::creature;
    const std::string_view api_name = avatar_only ? "services.relocation.teleport_avatar" :
                                      any_creature ? "services.relocation.teleport_creature" :
                                      "services.relocation.teleport_character";
    const std::string supported = std::string( api_name ) + ( avatar_only ?
                                  " supports only an exact Avatar handle" : any_creature ?
                                  " supports only an exact Creature handle" :
                                  " supports only an exact Avatar or NPC handle" );
    sol::state_view state( lua );
    const character_teleport_options options =
        read_character_teleport_options( requested_options, api_name );
    const tripoint_abs_ms destination = require_absolute_ms(
                                            requested_position, api_name );

    if( handle.kind() != game_handle_kind::creature ||
        ( !any_creature && handle.subtype_name() != "avatar" &&
          ( avatar_only || handle.subtype_name() != "npc" ) ) ) {
        return make_game_error_result( state, {
            "unsupported",
            supported
        } );
    }

    std::optional<game_handle_error> error;
    Creature *value = resolve_exact_creature( handle, runtime_generation, world_generation, error );
    if( value == nullptr ) {
        if( error && ( error->code == "wrong_subtype" ||
                       error->code == "wrong_kind" ) ) {
            return make_game_error_result( state, {
                "unsupported",
                supported
            } );
        }
        return make_game_error_result( state, error.value_or( game_handle_error{
            "invalid_handle",
            std::string( api_name ) + ( avatar_only ? " could not resolve the Avatar handle" :
                                        any_creature ? " could not resolve the Creature handle" :
                                        " could not resolve the Character handle" )
        } ) );
    }

    const auto reference = value->get_safe_reference();
    const creature_teleport_outcome outcome = perform_creature_teleport(
                runtime_generation.world_runtime(), *value, destination, options, api_name );
    value = reference.get();
    if( !value ) {
        return make_game_error_result( state, {
            "destroyed", std::string( api_name ) + " target was destroyed by a synchronous callback"
        } );
    }
    const tripoint_abs_ms after = value->pos_abs();
    sol::table result = state.create_table();
    result["accepted"] = outcome.accepted;
    result["changed"] = outcome.changed;
    result["scope"] = creature_scope( *value );
    result["handle"] = make_creature_handle(
                           *value, runtime_generation, world_generation );
    result["position"] = absolute_position( *value );
    result["overmap_terrain"] = script_tripoint_coord::from_native(
                                    coords::origin::abs,
                                    coords::scale::overmap_terrain,
                                    project_to<coords::omt>( after ).raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( result ) ) );
}

sol::table set_creature_position(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.relocation.set_position";
    sol::state_view state( lua );
    const tripoint_abs_ms destination = require_absolute_ms( requested_position, api_name );
    if( handle.kind() != game_handle_kind::creature ) {
        return make_game_error_result( state, {
            "unsupported",
            std::string( api_name ) + " supports only an exact Creature handle"
        } );
    }
    std::optional<game_handle_error> error;
    Creature *value = resolve_exact_creature( handle, runtime_generation, world_generation, error );
    if( value == nullptr ) {
        return make_game_error_result( state, error.value_or( game_handle_error{
            "invalid_handle",
            std::string( api_name ) + " could not resolve the Creature handle"
        } ) );
    }
    const auto reference = value->get_safe_reference();
    value->setpos( destination );
    value = reference.get();
    bump_map_mutation_epoch();
    if( !value ) {
        return make_game_error_result( state, {
            "destroyed", std::string( api_name ) + " target was destroyed by a synchronous callback"
        } );
    }
    return make_game_value_result( state, sol::make_object( state, absolute_position( *value ) ) );
}

namespace
{

std::optional<game_handle_error> validate_npc_relocation_source(
    map &here, const tripoint_abs_ms &source_abs )
{
    if( !here.inbounds_z( source_abs.z() ) ||
        ( !here.supports_zlevels() &&
          source_abs.z() != here.get_abs_sub().z() ) ||
        !here.inbounds( source_abs ) ) {
        return game_handle_error{
            "source_unloaded",
            "services.relocation.move requires the NPC source to be loaded and in bounds"
        };
    }
    const tripoint_bub_ms source_local = here.get_bub( source_abs );
    if( here.maptile_at( source_local ).wrapped_submap() == nullptr ) {
        return game_handle_error{
            "source_unloaded",
            "services.relocation.move requires the NPC source to be loaded"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_npc_relocation_target(
    ccb::sim::WorldRuntime *world,
    map &here, const tripoint_abs_ms &source_abs,
    const tripoint_abs_ms &target_abs, const tripoint_bub_ms &target_local )
{
    if( target_abs.z() != source_abs.z() ) {
        return game_handle_error{
            "z_mismatch",
            "services.relocation.move requires the target token to use the NPC source z-level"
        };
    }
    if( !here.inbounds_z( target_abs.z() ) ||
        ( !here.supports_zlevels() &&
          target_abs.z() != here.get_abs_sub().z() ) ||
        !here.inbounds( target_abs ) ) {
        return game_handle_error{
            "target_unloaded",
            "services.relocation.move requires the NPC target to be loaded and in bounds"
        };
    }
    if( here.maptile_at( target_local ).wrapped_submap() == nullptr ) {
        return game_handle_error{
            "target_unloaded",
            "services.relocation.move requires the NPC target to be loaded"
        };
    }
    if( here.veh_at( target_local ) ) {
        return game_handle_error{
            "vehicle_occupied",
            "services.relocation.move target tile is occupied by a vehicle"
        };
    }
    if( !here.passable( target_local ) ) {
        return game_handle_error{
            "blocked",
            "services.relocation.move target tile is not passable"
        };
    }
    if( world->sim_ops() == nullptr ||
        !world->sim_ops()->is_empty_abs(
            &here, ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() } ) ) {
        return game_handle_error{
            "occupied",
            "services.relocation.move target tile contains another Creature"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_npc_relocation_state( const npc &value )
{
    if( value.is_mounted() || value.body_state().mounted_creature != nullptr ||
        value.has_effect( effect_riding ) ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a mounted or riding NPC"
        };
    }
    if( value.body_state().in_vehicle ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an NPC in a vehicle"
        };
    }
    if( !value.mind().activity.is_null() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an NPC with an active activity"
        };
    }
    if( value.is_auto_moving() || value.has_destination() ||
        ccb::domains::character::has_destination_activity( value ) ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an auto-moving NPC or an NPC with a destination"
        };
    }
    const bool has_active_positional_role =
        !value.companion_mission_role_id.empty() ||
        value.has_companion_mission() ||
        value.assigned_camp.has_value() ||
        value.mission == NPC_MISSION_SHELTER ||
        value.mission == NPC_MISSION_SHOPKEEP ||
        value.mission == NPC_MISSION_GUARD_ALLY ||
        value.mission == NPC_MISSION_GUARD ||
        value.mission == NPC_MISSION_GUARD_PATROL ||
        value.mission == NPC_MISSION_CAMP_RESIDENT ||
        value.marked_for_death;
    if( has_active_positional_role ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an NPC with an active positional assignment or pending death"
        };
    }
    return std::nullopt;
}

} // namespace

sol::table relocate_npc(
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

    if( handle.kind() != game_handle_kind::creature ||
        handle.subtype_name() != "npc" ) {
        return make_game_error_result( state, {
            "unsupported",
            "services.relocation.move supports only an exact NPC handle"
        } );
    }

    std::optional<game_handle_error> error;
    npc *value = resolve_exact_npc(
                     handle, runtime_generation, world_generation, error );
    if( value == nullptr ) {
        if( error && ( error->code == "wrong_subtype" ||
                       error->code == "wrong_kind" ) ) {
            return make_game_error_result( state, {
                "unsupported",
                "services.relocation.move supports only an exact NPC handle"
            } );
        }
        return make_game_error_result( state, error.value_or( game_handle_error{
            "invalid_handle",
            "services.relocation.move could not resolve the NPC handle"
        } ) );
    }

    if( const std::optional<game_handle_error> token_error =
            validate_map_tile_token(
                target_token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *token_error );
    }

    if( value->is_dead() || !value->is_active() ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support a dead or inactive NPC"
        } );
    }

    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        return make_game_error_result( state, {
            "unavailable",
            "No active game is available"
        } );
    }

    map &here = ( value->world() != nullptr &&
                  value->world()->active_map_context() != nullptr ) ? value->world()->current_map() :
                world->current_map();
    const tripoint_abs_ms target_abs = target_token.native_position();
    const tripoint_bub_ms target_local = here.get_bub( target_abs );
    const tripoint_abs_ms source_abs = value->pos_abs();

    if( const std::optional<game_handle_error> source_error =
            validate_npc_relocation_source( here, source_abs ) ) {
        return make_game_error_result( state, *source_error );
    }
    if( source_abs == target_abs ) {
        return creature_relocation_snapshot(
                   state, *value, false, runtime_generation,
                   world_generation );
    }
    if( const std::optional<game_handle_error> target_error =
            validate_npc_relocation_target( world, here, source_abs, target_abs, target_local ) ) {
        return make_game_error_result( state, *target_error );
    }
    if( const std::optional<game_handle_error> state_error =
            validate_npc_relocation_state( *value ) ) {
        return make_game_error_result( state, *state_error );
    }

    value->setpos( here, target_local, false );
    translate_relocated_linked_items(
        *value, value->pos_abs() - source_abs );
    sol::table result = creature_relocation_snapshot(
                            state, *value, true, runtime_generation,
                            world_generation );
    bump_map_mutation_epoch();
    return result;
}

sol::table relocate_entity_move(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( handle.kind() == game_handle_kind::vehicle &&
        handle.subtype_name() == "vehicle" ) {
        return relocate_vehicle_move(
                   lua, handle, target_token, requested_options,
                   runtime_generation, world_generation );
    }
    if( handle.kind() == game_handle_kind::creature &&
        handle.subtype_name() == "monster" ) {
        return relocate_monster(
                   lua, handle, target_token, requested_options,
                   runtime_generation, world_generation );
    }
    if( handle.kind() == game_handle_kind::creature &&
        handle.subtype_name() == "npc" ) {
        return relocate_npc(
                   lua, handle, target_token, requested_options,
                   runtime_generation, world_generation );
    }
    if( handle.kind() == game_handle_kind::creature &&
        handle.subtype_name() == "avatar" ) {
        return relocate_avatar(
                   lua, handle, target_token, requested_options,
                   runtime_generation, world_generation );
    }

    sol::state_view state( lua );
    return make_game_error_result( state, {
        "unsupported",
        "services.relocation.move supports only exact Vehicle, Monster, NPC, or Avatar handles"
    } );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
