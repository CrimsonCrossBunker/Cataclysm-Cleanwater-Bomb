#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_ridden( "ridden" );

namespace cata::lua_platform::world_services_detail
{

static std::optional<game_handle_error> monster_relocation_state_error(
    monster &value )
{
    if( value.has_effect( effect_ridden ) || value.mounted_player != nullptr ||
        value.mounted_player_id.is_valid() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a mounted or ridden Monster"
        };
    }
    if( value.has_effect( effect_controlled ) ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a controlled Monster"
        };
    }
    if( value.has_effect( effect_grabbed ) ||
        value.has_effect( effect_grabbing ) ||
        !value.grabbed_limbs.empty() || value.dragged_foe_id.is_valid() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a grabbed, grabbing, or dragging Monster"
        };
    }
    if( value.has_effect( effect_leashed ) || value.movement_impaired() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a movement-impaired or coupled Monster"
        };
    }
    return std::nullopt;
}

static sol::table monster_relocation_snapshot(
    sol::state_view state, monster &value, const bool changed,
    const std::int64_t monster_uid,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = value.pos_abs();
    game_handle_locator locator;
    locator.scope = "monster";
    locator.stable_id = monster_uid;
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();

    sol::table result = state.create_table();
    result["changed"] = changed;
    result["scope"] = "monster";
    result["handle"] = game_handle::from_creature(
                           value, std::move( locator ),
                           runtime_generation, world_generation );
    result["position"] = absolute_position( value );
    result["overmap_terrain"] = script_tripoint_coord::from_native(
                                    coords::origin::abs,
                                    coords::scale::overmap_terrain,
                                    project_to<coords::omt>(
                                        position ).raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( result ) ) );
}

static std::optional<game_handle_error> validate_tile_loaded(
    const map &here, const tripoint_abs_ms &pos, const char *code,
    const char *entity_label, const char *role_label )
{
    if( !here.inbounds_z( pos.z() ) ||
        ( !here.supports_zlevels() &&
          pos.z() != here.get_abs_sub().z() ) ||
        !here.inbounds( pos ) ) {
        return game_handle_error{
            code,
            std::string( "services.relocation.move requires the " ) + entity_label + " " +
            role_label + " to be loaded and in bounds"
        };
    }
    const tripoint_bub_ms local = here.get_bub( pos );
    if( here.maptile_at( local ).wrapped_submap() == nullptr ) {
        return game_handle_error{
            code,
            std::string( "services.relocation.move requires the " ) + entity_label + " " +
            role_label + " to be loaded"
        };
    }
    return std::nullopt;
}

static std::optional<game_handle_error> resolve_relocation_monster(
    const game_handle &handle, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, monster *&value )
{
    if( handle.kind() != game_handle_kind::creature ||
        handle.subtype_name() != "monster" ) {
        return game_handle_error{
            "unsupported",
            "services.relocation.move supports only an exact Monster handle"
        };
    }

    std::optional<game_handle_error> error;
    value = resolve_exact_monster( handle, runtime_generation, world_generation, error );
    if( value == nullptr ) {
        if( error && ( error->code == "wrong_subtype" ||
                       error->code == "wrong_kind" ) ) {
            return game_handle_error{
                "unsupported",
                "services.relocation.move supports only an exact Monster handle"
            };
        }
        return error.value_or( game_handle_error{
            "invalid_handle",
            "services.relocation.move could not resolve the Monster handle"
        } );
    }
    return std::nullopt;
}

static std::optional<game_handle_error> validate_monster_relocation_source(
    const game_handle &handle, const monster &value, const map &here,
    creature_tracker &tracker, const tripoint_abs_ms &source_abs,
    std::int64_t &monster_uid )
{
    if( const std::optional<game_handle_error> loaded_error =
            validate_tile_loaded( here, source_abs, "source_unloaded", "Monster", "source" ) ) {
        return loaded_error;
    }

    const shared_ptr_fast<monster> source_occupant = tracker.find( source_abs );
    if( !source_occupant || source_occupant.get() != &value ) {
        return game_handle_error{
            "stale_tracker",
            "services.relocation.move requires the exact live Monster tracker occupant at the source"
        };
    }
    monster_uid = value.uid().get_value();
    const shared_ptr_fast<monster> uid_occupant = tracker.find_by_uid( monster_uid );
    if( monster_uid <= 0 ||
        handle.locator().stable_id != monster_uid ||
        !uid_occupant || uid_occupant.get() != &value ) {
        return game_handle_error{
            "stale_identity",
            "services.relocation.move Monster handle does not match the live persistent Monster identity"
        };
    }
    return std::nullopt;
}

static std::optional<game_handle_error> validate_monster_relocation_target(
    monster &value, const map &here, creature_tracker &tracker,
    const tripoint_abs_ms &source_abs, const tripoint_abs_ms &target_abs,
    const tripoint_bub_ms &target_local )
{
    if( target_abs.z() != source_abs.z() ) {
        return game_handle_error{
            "z_mismatch",
            "services.relocation.move requires the target token to use the Monster source z-level"
        };
    }
    const optional_vpart_position target_vehicle = here.veh_at( target_local );
    if( target_vehicle ) {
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

    const Creature *target_occupant = tracker.creature_at<Creature>( target_abs, true );
    if( target_occupant != nullptr ) {
        return game_handle_error{
            "occupied",
            "services.relocation.move target tile contains a Creature"
        };
    }

    return monster_relocation_state_error( value );
}

static sol::table commit_monster_relocation(
    sol::state_view state, monster &value, creature_tracker &tracker,
    const tripoint_abs_ms &source_abs, const tripoint_abs_ms &target_abs,
    const std::int64_t monster_uid,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    bool tracker_update_attempted = false;
    sol::table result = state.create_table();
    const auto restore_tracker_source = [&]() noexcept {
        try {
            const shared_ptr_fast<monster> current_source = tracker.find( source_abs );
            if( current_source && current_source.get() == &value ) {
                return true;
            }
            return tracker.update_pos( value, target_abs, source_abs );
        } catch( const std::exception & ) {
            return false;
        }
    };
    try {
        tracker_update_attempted = true;
        if( !tracker.update_pos( value, source_abs, target_abs ) ) {
            if( !restore_tracker_source() ) {
                return make_game_error_result( state, {
                    "rollback_failed",
                    "services.relocation.move could not update the Monster tracker and tracker rollback failed"
                } );
            }
            return make_game_error_result( state, {
                "tracker_move_failed",
                "services.relocation.move could not update the Monster tracker"
            } );
        }
        // Keep the raw position write separate: Monster::on_move() triggers
        // native zombie tracker updates, which would update the tracker twice and
        // break this transaction's rollback boundary.
        value.set_pos_abs_only( target_abs );
        result = monster_relocation_snapshot(
                     state, value, true, monster_uid,
                     runtime_generation, world_generation );
    } catch( const std::exception &exception ) {
        value.set_pos_abs_only( source_abs );
        if( tracker_update_attempted && !restore_tracker_source() ) {
            return make_game_error_result( state, {
                "rollback_failed",
                std::string( "services.relocation.move failed and tracker rollback failed: " ) +
                exception.what()
            } );
        }
        return make_game_error_result( state, {
            "move_failed",
            std::string( "services.relocation.move failed: " ) + exception.what()
        } );
    }

    bump_map_mutation_epoch();
    return result;
}

static std::optional<game_handle_error> resolve_relocation_avatar(
    const game_handle &handle, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, Character *&value )
{
    if( handle.kind() != game_handle_kind::creature ||
        handle.subtype_name() != "avatar" ) {
        return game_handle_error{
            "unsupported",
            "services.relocation.move supports only an exact Avatar handle"
        };
    }

    std::optional<game_handle_error> error;
    value = resolve_exact_avatar( handle, runtime_generation, world_generation, error );
    if( value == nullptr ) {
        if( error && ( error->code == "wrong_subtype" ||
                       error->code == "wrong_kind" ) ) {
            return game_handle_error{
                "unsupported",
                "services.relocation.move supports only an exact Avatar handle"
            };
        }
        return error.value_or( game_handle_error{
            "invalid_handle",
            "services.relocation.move could not resolve the Avatar handle"
        } );
    }
    return std::nullopt;
}

static std::optional<game_handle_error> avatar_relocation_state_error( const Character &value )
{
    if( value.is_mounted() || value.body_state().mounted_creature != nullptr ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a mounted Avatar"
        };
    }
    if( value.body_state().in_vehicle ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an Avatar in a vehicle"
        };
    }
    if( value.get_grab_type() != object_type::NONE ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an Avatar with a grab target"
        };
    }
    if( value.is_hauling() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support a hauling Avatar"
        };
    }
    if( !value.mind().activity.is_null() ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an Avatar with an active activity"
        };
    }
    if( value.is_auto_moving() || value.has_destination() ||
        ccb::domains::character::has_destination_activity( value ) ) {
        return game_handle_error{
            "unsupported_state",
            "services.relocation.move does not support an auto-moving Avatar or an Avatar with a destination"
        };
    }
    return std::nullopt;
}

static std::optional<game_handle_error> validate_avatar_relocation_target(
    ccb::sim::WorldRuntime *world,
    const Character &value, map &here,
    const tripoint_abs_ms &source_abs, const tripoint_abs_ms &target_abs,
    const tripoint_bub_ms &target_local )
{
    if( target_abs.z() != source_abs.z() ) {
        return game_handle_error{
            "z_mismatch",
            "services.relocation.move requires the target token to use the Avatar source z-level"
        };
    }
    if( const std::optional<game_handle_error> target_loaded_error =
            validate_tile_loaded( here, target_abs, "target_unloaded", "Avatar", "target" ) ) {
        return target_loaded_error;
    }

    const optional_vpart_position target_vehicle = here.veh_at( target_local );
    if( target_vehicle ) {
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
    return avatar_relocation_state_error( value );
}

sol::table relocate_monster(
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

    monster *value = nullptr;
    if( const std::optional<game_handle_error> handle_error =
            resolve_relocation_monster( handle, runtime_generation, world_generation, value ) ) {
        return make_game_error_result( state, *handle_error );
    }
    if( const std::optional<game_handle_error> token_error =
            validate_map_tile_token( target_token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *token_error );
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
    creature_tracker &tracker = ( *world->creatures() );
    const tripoint_abs_ms target_abs = target_token.native_position();
    const tripoint_bub_ms target_local = here.get_bub( target_abs );
    const tripoint_abs_ms source_abs = value->pos_abs();

    std::int64_t monster_uid = 0;
    if( const std::optional<game_handle_error> source_error =
            validate_monster_relocation_source(
                handle, *value, here, tracker, source_abs, monster_uid ) ) {
        return make_game_error_result( state, *source_error );
    }
    if( source_abs == target_abs ) {
        return monster_relocation_snapshot(
                   state, *value, false, monster_uid,
                   runtime_generation, world_generation );
    }
    if( const std::optional<game_handle_error> target_error =
            validate_monster_relocation_target(
                *value, here, tracker, source_abs, target_abs, target_local ) ) {
        return make_game_error_result( state, *target_error );
    }
    return commit_monster_relocation(
               state, *value, tracker, source_abs, target_abs, monster_uid,
               runtime_generation, world_generation );
}

sol::table relocate_avatar(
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

    Character *value = nullptr;
    if( const std::optional<game_handle_error> handle_error =
            resolve_relocation_avatar( handle, runtime_generation, world_generation, value ) ) {
        return make_game_error_result( state, *handle_error );
    }
    if( const std::optional<game_handle_error> token_error =
            validate_map_tile_token( target_token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *token_error );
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
            validate_tile_loaded( here, source_abs, "source_unloaded", "Avatar", "source" ) ) {
        return make_game_error_result( state, *source_error );
    }
    if( source_abs == target_abs ) {
        return creature_relocation_snapshot(
                   state, *value, false, runtime_generation,
                   world_generation );
    }
    if( const std::optional<game_handle_error> target_error =
            validate_avatar_relocation_target(
                world, *value, here, source_abs, target_abs, target_local ) ) {
        return make_game_error_result( state, *target_error );
    }

    value->setpos( here, target_local, false );
    here.invalidate_visibility_cache();
    here.update_visibility_cache( value->posz() );
    sol::table result = creature_relocation_snapshot(
                            state, *value, true, runtime_generation,
                            world_generation );
    bump_map_mutation_epoch();
    return result;
}

sol::table travel_avatar_to_omt(
    sol::this_state lua, const game_handle &handle,
    const overmap_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const relocation_move_options options =
        read_relocation_move_options( requested_options );
    static_cast<void>( options );

    if( handle.kind() != game_handle_kind::creature ||
        handle.subtype_name() != "avatar" ) {
        return make_game_error_result( state, {
            "unsupported",
            "services.relocation.move supports only an exact Avatar handle"
        } );
    }

    std::optional<game_handle_error> error;
    Character *value = resolve_exact_avatar(
                           handle, runtime_generation, world_generation, error );
    if( value == nullptr ) {
        if( error && ( error->code == "wrong_subtype" ||
                       error->code == "wrong_kind" ) ) {
            return make_game_error_result( state, {
                "unsupported",
                "services.relocation.move supports only an exact Avatar handle"
            } );
        }
        return make_game_error_result( state, error.value_or( game_handle_error{
            "invalid_handle",
            "services.relocation.move could not resolve the Avatar handle"
        } ) );
    }

    if( const std::optional<game_handle_error> token_error =
            validate_overmap_tile_token(
                target_token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *token_error );
    }

    const tripoint_abs_omt current_omt =
        project_to<coords::omt>( value->pos_abs() );
    const tripoint_abs_omt target_omt = target_token.native_position();
    if( current_omt == target_omt ) {
        return creature_relocation_snapshot(
                   state, *value, false, runtime_generation,
                   world_generation );
    }

    if( value->is_mounted() || value->body_state().mounted_creature != nullptr ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support a mounted Avatar"
        } );
    }
    if( value->body_state().in_vehicle ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support an Avatar in a vehicle"
        } );
    }
    if( value->get_grab_type() != object_type::NONE ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support an Avatar with a grab target"
        } );
    }
    if( value->is_hauling() ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support a hauling Avatar"
        } );
    }
    if( !value->mind().activity.is_null() ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support an Avatar with an active activity"
        } );
    }
    if( value->is_auto_moving() || value->has_destination() ||
        ccb::domains::character::has_destination_activity( *value ) ) {
        return make_game_error_result( state, {
            "unsupported_state",
            "services.relocation.move does not support an auto-moving Avatar or an Avatar with a destination"
        } );
    }

    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->sim_ops() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable",
            "No active game is available"
        } );
    }

    world->sim_ops()->place_player_overmap(
        ccb::protocol::world_coord{ target_omt.x(), target_omt.y(), target_omt.z() }, true );
    sol::table result = creature_relocation_snapshot(
                            state, *value, true, runtime_generation,
                            world_generation );
    bump_map_mutation_epoch();
    return result;
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
