#include "scripting/lua_platform/world/world_internal.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

namespace
{

sol::table snapshot_map_vehicle_part(
    sol::state_view lua, map &here, const tripoint_bub_ms &position )
{
    sol::table result = lua.create_table();
    const optional_vpart_position found = here.veh_at( position );
    if( !found ) {
        result["present"] = false;
        return result;
    }

    vehicle &entry = found->vehicle();
    const std::size_t part_index = found->part_index();
    if( part_index >= static_cast<std::size_t>( std::max( 0, entry.part_count() ) ) ) {
        result["present"] = false;
        return result;
    }
    const vehicle_part &part = entry.part( static_cast<int>( part_index ) );
    const vpart_info &definition = part.info();
    const std::int64_t part_uid = part.get_base().uid().get_value();

    result["present"] = true;
    result["id"] = script_game_id(
                       "vehicle_part", definition.id.str() );
    result["location"] = script_game_id(
                             "vehicle_part_location", definition.location.str() );
    result["name"] = part.name( false );
    sol::table mount = lua.create_table();
    mount["x"] = part.mount.x();
    mount["y"] = part.mount.y();
    result["mount"] = std::move( mount );
    result["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs,
                             coords::scale::map_square,
                             found->pos_abs().raw() );
    result["vehicle_prototype"] = script_game_id(
                                      "vehicle_prototype", entry.type.str() );
    result["index"] = part_index;
    if( part_uid > 0 ) {
        result["part_uid"] = part_uid;
    } else {
        result["part_uid"] = sol::nil;
    }
    result["variant"] = part.variant;
    result["hp"] = part.hp();
    result["durability"] = definition.durability;
    result["damage_percent"] = part.damage_percent();
    result["broken"] = part.is_broken();
    result["available"] = part.is_available();
    result["enabled"] = part.enabled;
    result["power_disabled"] = part.power_disabled;
    result["removed"] = part.removed;
    result["fake"] = part.is_fake;
    result["inside"] = found->is_inside();
    if( const std::optional<std::string> label = found->get_label() ) {
        result["label"] = *label;
    } else {
        result["label"] = sol::nil;
    }
    return result;
}

sol::table snapshot_map_tile_value(
    sol::state_view lua, const map_tile_token &token,
    const resolved_map_tile &resolved, const map_snapshot_options &options,
    const std::uint64_t revision )
{
    map &here = *resolved.value;
    const tripoint_bub_ms &position = resolved.local;
    const ter_id terrain = here.ter( position );
    const furn_id furniture = here.furn( position );
    const trap &trap_at_position = here.tr_at( position );

    sol::table result = lua.create_table();
    result["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs,
                             coords::scale::map_square,
                             token.native_position().raw() );
    result["terrain"] = script_game_id(
                            "terrain", terrain.id().str() );
    result["terrain_name"] = terrain->name();
    if( furniture.id().is_null() ) {
        result["furniture"] = sol::nil;
        result["furniture_name"] = sol::nil;
    } else {
        result["furniture"] = script_game_id(
                                  "furniture", furniture.id().str() );
        result["furniture_name"] = furniture->name();
    }
    if( trap_at_position.is_null() ) {
        result["trap"] = sol::nil;
        result["trap_name"] = sol::nil;
        result["trap_benign"] = sol::nil;
    } else {
        result["trap"] = script_game_id(
                             "trap", trap_at_position.id.str() );
        result["trap_name"] = trap_at_position.name();
        result["trap_benign"] = trap_at_position.is_benign();
    }
    result["fields"] = snapshot_fields(
                           lua, here.field_at( position ),
                           options.field_limit );
    const std::string signage = here.get_signage( position );
    const bool signage_truncated = signage.size() > options.signage_limit;
    result["signage"] = signage.substr( 0, options.signage_limit );
    result["signage_truncated"] = signage_truncated;
    result["vehicle_part"] = snapshot_map_vehicle_part(
                                 lua, here, position );
    result["item_count"] = here.i_at( position ).size();
    result["revision"] = revision;
    return result;
}

map_tile_edit_plan make_map_tile_edit_plan(
    const map_tile_changes &changes, const map &here,
    const tripoint_bub_ms &position )
{
    constexpr std::string_view api_name = "services.map.edit";
    map_tile_edit_plan result;
    result.fields.reserve( changes.fields.size() );

    if( changes.terrain ) {
        const ter_str_id id( *changes.terrain );
        if( !id.is_valid() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " requires a valid terrain id" );
        }
        result.terrain = id.id();
    }
    if( changes.furniture_requested ) {
        result.furniture_requested = true;
        if( changes.furniture ) {
            const furn_str_id id( *changes.furniture );
            if( !id.is_valid() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " requires a valid furniture id" );
            }
            result.furniture = id.id();
        } else {
            result.furniture = furn_str_id::NULL_ID().id();
        }
    }
    if( changes.trap_requested ) {
        result.trap_requested = true;
        if( changes.trap ) {
            const trap_str_id id( *changes.trap );
            if( !id.is_valid() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " requires a valid trap id" );
            }
            result.trap = id.id();
        } else {
            result.trap = tr_null;
        }
    }

    const ter_id final_terrain = result.terrain.value_or( here.ter( position ) );
    const furn_id final_furniture = result.furniture_requested ?
                                    result.furniture : here.furn( position );
    const auto final_has_flag = [&final_terrain, &final_furniture](
    const ter_furn_flag flag ) {
        return final_terrain->has_flag( flag ) ||
               final_furniture->has_flag( flag );
    };
    for( const map_tile_field_change &change : changes.fields ) {
        if( change.hit_player ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " is limited to tile state and cannot hit a player" );
        }
        const field_type_str_id string_id( change.id );
        if( !string_id.is_valid() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " requires a valid field id" );
        }
        const field_type_id id = string_id.id();
        if( !id ) {
            throw std::invalid_argument(
                std::string( api_name ) + " requires a valid field type" );
        }
        if( !change.remove &&
            change.intensity > id->get_max_intensity() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " field intensity exceeds the field definition limit" );
        }
        if( !change.remove &&
            ( final_has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
              id->phase != phase_id::GAS ) ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " cannot place a non-gas field on an open-air tile" );
        }
        if( !change.remove &&
            final_has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
            id->phase == phase_id::LIQUID ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " cannot place a liquid field on a swimmable tile" );
        }
        map_tile_field_plan staged;
        staged.id = id;
        staged.intensity = change.intensity;
        staged.age = change.age;
        staged.remove = change.remove;
        result.fields.push_back( staged );
    }
    return result;
}

map_tile_original_state capture_map_tile_original_state(
    const map &here, const tripoint_bub_ms &position )
{
    map_tile_original_state result;
    result.terrain = here.ter( position );
    result.furniture = here.furn( position );
    result.trap = here.tr_at( position ).id;
    const field &fields = here.field_at( position );
    result.fields.reserve( fields.field_count() );
    for( const auto &entry : fields ) {
        map_tile_field_plan saved;
        saved.id = entry.second.get_field_type();
        saved.intensity = entry.second.get_field_intensity();
        saved.age = entry.second.get_field_age();
        saved.alive = entry.second.is_field_alive();
        result.fields.push_back( saved );
    }
    return result;
}

void restore_map_tile_original_state(
    map &here, const tripoint_bub_ms &position,
    const map_tile_original_state &original )
{
    // Furniture can have native side effects (for example, plant furniture
    // can adjust terrain), so restore it before restoring terrain.
    if( here.furn( position ) != original.furniture &&
        !here.furn_set( position, original.furniture, true, false, true ) ) {
        throw std::runtime_error( "map tile furniture rollback was rejected" );
    }
    if( here.ter( position ) != original.terrain &&
        !here.ter_set( position, original.terrain, false ) ) {
        throw std::runtime_error( "map tile terrain rollback was rejected" );
    }
    if( here.tr_at( position ).id.id() != original.trap ) {
        here.trap_set( position, original.trap );
    }

    here.clear_fields( position );
    for( const map_tile_field_plan &saved : original.fields ) {
        if( !saved.id ||
            !here.add_field( position, saved.id, saved.intensity,
                             saved.age, false ) ) {
            throw std::runtime_error( "map tile field rollback was rejected" );
        }
        if( !saved.alive ) {
            here.remove_field( position, saved.id );
        }
    }
}

void commit_map_tile_edit(
    map &here, const tripoint_bub_ms &position,
    const map_tile_edit_plan &plan,
    const map_tile_original_state &original )
{
    const ter_id desired_terrain = plan.terrain.value_or( original.terrain );
    if( plan.terrain && here.ter( position ) != desired_terrain &&
        !here.ter_set( position, desired_terrain, false ) ) {
        throw std::runtime_error( "map tile terrain edit was rejected" );
    }
    if( plan.furniture_requested &&
        here.furn( position ) != plan.furniture &&
        !here.furn_set( position, plan.furniture, true, false, true ) ) {
        throw std::runtime_error( "map tile furniture edit was rejected" );
    }
    // A furniture setter may normalize a terrain (notably for plant
    // furniture).  The edit contract changes terrain only when requested.
    if( here.ter( position ) != desired_terrain &&
        !here.ter_set( position, desired_terrain, false ) ) {
        throw std::runtime_error( "map tile terrain normalization was rejected" );
    }
    if( plan.terrain && here.ter( position ) != desired_terrain ) {
        throw std::runtime_error( "map tile terrain edit did not commit" );
    }
    if( plan.furniture_requested &&
        here.furn( position ) != plan.furniture ) {
        throw std::runtime_error( "map tile furniture edit did not commit" );
    }
    if( plan.trap_requested ) {
        if( here.tr_at( position ).id.id() != plan.trap ) {
            here.trap_set( position, plan.trap );
        }
        if( here.tr_at( position ).id.id() != plan.trap ) {
            throw std::runtime_error( "map tile trap edit did not commit" );
        }
    }
    for( const map_tile_field_plan &change : plan.fields ) {
        if( change.remove ) {
            here.remove_field( position, change.id );
        } else if( !here.add_field( position, change.id, change.intensity,
                                    change.age, false ) ) {
            throw std::runtime_error( "map tile field edit was rejected" );
        }
        if( !change.remove && here.get_field( position, change.id ) == nullptr ) {
            throw std::runtime_error( "map tile field edit did not commit" );
        }
    }
}

} // namespace

sol::table snapshot_map_tile(
    sol::this_state lua, const map_tile_token &token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const map_snapshot_options options = read_map_snapshot_options(
            requested_options );
    std::optional<game_handle_error> error;
    const std::optional<resolved_map_tile> resolved = resolve_map_tile_token(
                token, runtime_generation, world_generation, error );
    if( !resolved ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_map_tile_value(
                       state, token, *resolved, options,
                       map_mutation_epoch() ) ) );
}

sol::table edit_map_tile(
    sol::this_state lua, const map_tile_token &token,
    const std::uint64_t expected_revision,
    const map_tile_changes &changes,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const std::optional<resolved_map_tile> resolved = resolve_map_tile_token(
                token, runtime_generation, world_generation, error );
    if( !resolved ) {
        return make_game_error_result( state, *error );
    }
    const std::uint64_t current_revision = map_mutation_epoch();
    if( current_revision != expected_revision ) {
        return make_game_error_result( state, {
            "revision_conflict",
            "The MapTileToken edit expected revision " +
            std::to_string( expected_revision ) +
            " but the active map revision is " +
            std::to_string( current_revision )
        } );
    }

    const map_tile_edit_plan plan = make_map_tile_edit_plan(
                                        changes, *resolved->value,
                                        resolved->local );
    const map_tile_original_state original = capture_map_tile_original_state(
                *resolved->value, resolved->local );
    try {
        commit_map_tile_edit(
            *resolved->value, resolved->local, plan, original );
    } catch( const std::exception &exception ) {
        try {
            restore_map_tile_original_state(
                *resolved->value, resolved->local, original );
        } catch( const std::exception &rollback_exception ) {
            return make_game_error_result( state, {
                "rollback_failed",
                std::string( "Map tile edit failed and rollback failed: " ) +
                rollback_exception.what()
            } );
        }
        return make_game_error_result( state, {
            "edit_failed",
            std::string( "Map tile edit failed: " ) + exception.what()
        } );
    }

    bump_map_mutation_epoch();
    const map_snapshot_options snapshot_options;
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_map_tile_value(
                       state, token, *resolved, snapshot_options,
                       map_mutation_epoch() ) ) );
}

sol::table trap_set_map_tile(
    sol::this_state lua, const map_tile_token &token,
    const std::uint64_t expected_revision,
    const script_game_id &requested_trap,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.map.trap_set";
    require_id_kind( requested_trap, "trap", std::string( api_name ) );
    const trap_str_id trap_type( requested_trap.value() );
    if( !trap_type.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " requires a valid trap id" );
    }

    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const std::optional<resolved_map_tile> resolved = resolve_map_tile_token(
                token, runtime_generation, world_generation, error );
    if( !resolved ) {
        return make_game_error_result( state, *error );
    }
    const std::uint64_t current_revision = map_mutation_epoch();
    if( current_revision != expected_revision ) {
        return make_game_error_result( state, {
            "revision_conflict",
            "The MapTileToken trap_set expected revision " +
            std::to_string( expected_revision ) +
            " but the active map revision is " +
            std::to_string( current_revision )
        } );
    }

    // Preserve map::trap_set behavior, including same-id reapplication and
    // native no-op placement on terrain with a built-in trap.
    resolved->value->trap_set( resolved->local, trap_type.id() );
    bump_map_mutation_epoch();
    const map_snapshot_options snapshot_options;
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_map_tile_value(
                       state, token, *resolved, snapshot_options,
                       map_mutation_epoch() ) ) );
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
