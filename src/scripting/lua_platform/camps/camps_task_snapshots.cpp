#include "scripting/lua_platform/camps/camps_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

static sol::table resource_work_value(
    sol::state_view lua, const basecamp_platform_resource_work &work )
{
    auto changes_value = [lua](
    const std::vector<basecamp_platform_resource_change> &changes ) mutable {
        sol::table values = lua.create_table();
        int index = 0;
        for( const basecamp_platform_resource_change &change : changes )
        {
            sol::table value = lua.create_table();
            value["id"] = script_game_id( "item", change.resource_id.str() );
            value["amount"] = static_cast<lua_Integer>( change.delta );
            values[++index] = std::move( value );
        }
        return values;
    };
    sol::table value = lua.create_table();
    value["resource_inputs"] = changes_value( work.resource_inputs );
    value["resource_outputs"] = changes_value( work.resource_outputs );
    if( work.food_input_kcal ) {
        value["food_input_kcal"] = *work.food_input_kcal;
    } else {
        value["food_input_kcal"] = sol::nil;
    }
    if( work.food_output_kcal ) {
        value["food_output_kcal"] = *work.food_output_kcal;
    } else {
        value["food_output_kcal"] = sol::nil;
    }
    value["duration_turns"] = static_cast<lua_Integer>( work.duration_turns );
    return value;
}

static sol::table recipe_holder_value( sol::state_view lua,
                                       const basecamp_platform_recipe_holder &holder )
{
    sol::table value = lua.create_table();
    value["kind"] = "character";
    value["character_id"] = holder.character.get_value();
    value["identity_generation"] = static_cast<lua_Integer>(
                                       holder.identity_generation );
    value["slot"] = holder.slot;
    return value;
}

static sol::table recipe_work_value( sol::state_view lua,
                                     const basecamp_platform_recipe_work &work )
{
    sol::table source_holders = lua.create_table();
    int index = 0;
    for( const basecamp_platform_recipe_holder &holder : work.source_holders ) {
        source_holders[++index] = recipe_holder_value( lua, holder );
    }
    sol::table value = lua.create_table();
    value["recipe_id"] = script_game_id( "recipe", work.recipe_id );
    value["batch"] = work.batch;
    value["duration_turns"] = static_cast<lua_Integer>( work.duration_turns );
    value["source_holders"] = std::move( source_holders );
    value["destination_holder"] = recipe_holder_value( lua, work.destination_holder );
    return value;
}

static sol::table upgrade_mapgen_arguments_value( sol::state_view lua,
        const mapgen_arguments &arguments )
{
    sol::table result = lua.create_table();
    for( const auto &[key, value] : arguments.map ) {
        sol::table typed = lua.create_table();
        switch( value.type() ) {
            case cata_variant_type::int_:
                typed["type"] = "int";
                typed["value"] = value.get<int>();
                break;
            case cata_variant_type::bool_:
                typed["type"] = "bool";
                typed["value"] = value.get<bool>();
                break;
            case cata_variant_type::string:
                typed["type"] = "string";
                typed["value"] = value.get<std::string>();
                break;
            default:
                // The public parser accepts only these detached primitive
                // forms, but preserve an unexpected native value as a
                // diagnostic rather than exposing a pointer or JSON object.
                typed["type"] = "unsupported";
                typed["value"] = value.get_string();
                break;
        }
        result[key] = std::move( typed );
    }
    return result;
}

static sol::table upgrade_work_value( sol::state_view lua,
                                      const basecamp_platform_upgrade_work &work )
{
    sol::table source_holders = lua.create_table();
    int index = 0;
    for( const basecamp_platform_recipe_holder &holder : work.source_holders ) {
        source_holders[++index] = recipe_holder_value( lua, holder );
    }
    sol::table target = lua.create_table();
    target["kind"] = work.target_kind == basecamp_platform_upgrade_target_kind::camp_core ?
                     "camp_core" : "expansion";
    if( work.target_kind == basecamp_platform_upgrade_target_kind::expansion ) {
        target["expansion_id"] = static_cast<lua_Integer>( work.target_expansion_id );
        target["expansion_generation"] = static_cast<lua_Integer>(
                                             work.target_expansion_generation );
        target["generation"] = sol::nil;
    } else {
        target["expansion_id"] = sol::nil;
        target["expansion_generation"] = sol::nil;
        target["generation"] = static_cast<lua_Integer>( work.target_core_generation );
    }
    target["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs,
                             coords::scale::overmap_terrain,
                             work.target_position.raw() );
    target["terrain"] = work.target_terrain;
    target["mapgen_args"] = upgrade_mapgen_arguments_value( lua, work.mapgen_args );

    sol::table value = lua.create_table();
    value["upgrade_id"] = script_game_id( "recipe", work.upgrade_id );
    value["blueprint_id"] = work.blueprint_id;
    value["target"] = std::move( target );
    value["duration_turns"] = static_cast<lua_Integer>( work.duration_turns );
    value["source_holders"] = std::move( source_holders );
    value["destination_holder"] = recipe_holder_value( lua, work.destination_holder );
    return value;
}

static sol::table recipe_escrow_value( sol::state_view lua,
                                       const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
                                       const ccb::sim::WorldRuntime *world )
{
    sol::table items = lua.create_table();
    int index = 0;
    for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
        sol::table value = recipe_escrow_item_snapshot( lua, entry, world );
        value["source_holder"] = recipe_holder_value( lua, entry.source_holder );
        items[++index] = std::move( value );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = static_cast<lua_Integer>( escrow.size() );
    result["returned"] = static_cast<lua_Integer>( escrow.size() );
    result["limit"] = 256;
    result["complete"] = true;
    result["truncated"] = false;
    return result;
}

static sol::table resource_reservation_value(
    sol::state_view lua, const basecamp_platform_task &task )
{
    sol::table resources = lua.create_table();
    int index = 0;
    for( const basecamp_platform_resource_change &change : task.reserved_resources ) {
        sol::table value = lua.create_table();
        value["id"] = script_game_id( "item", change.resource_id.str() );
        value["amount"] = static_cast<lua_Integer>( change.delta );
        resources[++index] = std::move( value );
    }
    sol::table result = lua.create_table();
    result["resources"] = std::move( resources );
    result["food_kcal"] = static_cast<lua_Integer>( task.reserved_food_kcal );
    result["active"] = task.state == basecamp_platform_task_state::running;
    result["discarded"] = task.reservation_discarded;
    return result;
}

sol::table snapshot_platform_task(
    sol::state_view lua, const basecamp_platform_task &task,
    const game_handle &camp, const game_handle &manager, const game_handle &worker,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    const std::optional<camp_task_token> &token )
{
    sol::table value = lua.create_table();
    value["task_id"] = static_cast<lua_Integer>( task.task_id );
    value["identity_generation"] = static_cast<lua_Integer>( task.identity_generation );
    value["camp"] = camp;
    value["manager"] = manager;
    value["worker"] = worker;
    if( task.owner_faction.is_null() ) {
        value["owner"] = sol::nil;
    } else {
        value["owner"] = script_game_id( "faction", task.owner_faction.str() );
    }
    value["kind"] = task.kind;
    value["parameter_schema"] = task.parameters;
    if( task.resource_work ) {
        value["resource_work"] = resource_work_value( lua, *task.resource_work );
    } else {
        value["resource_work"] = sol::nil;
    }
    if( task.recipe_work ) {
        value["recipe_work"] = recipe_work_value( lua, *task.recipe_work );
    } else {
        value["recipe_work"] = sol::nil;
    }
    if( task.upgrade_work ) {
        value["upgrade_work"] = upgrade_work_value( lua, *task.upgrade_work );
    } else {
        value["upgrade_work"] = sol::nil;
    }
    if( !task.recipe_escrow.empty() ) {
        value["recipe_escrow"] = recipe_escrow_value( lua, task.recipe_escrow,
                                                      runtime.world_runtime() );
    } else {
        value["recipe_escrow"] = sol::nil;
    }
    value["recipe_commit_marker"] = static_cast<lua_Integer>(
                                        task.recipe_commit_marker );
    value["upgrade_commit_marker"] = static_cast<lua_Integer>(
                                         task.upgrade_commit_marker );
    value["upgrade_applying_marker"] = static_cast<lua_Integer>(
                                           task.upgrade_applying_marker );
    value["recipe_recovery_required"] = task.recipe_recovery_required;
    value["reservation"] = resource_reservation_value( lua, task );
    value["state"] = basecamp_platform_task_state_name( task.state );
    value["started_at"] = script_time_point::from_native( task.started_at );
    value["due_at"] = script_time_point::from_native( task.due_at );
    if( task.finished_at ) {
        value["finished_at"] = script_time_point::from_native( *task.finished_at );
    } else {
        value["finished_at"] = sol::nil;
    }
    value["reservation_active"] = task.state == basecamp_platform_task_state::running;
    if( token ) {
        value["token"] = *token;
    } else {
        value["token"] = sol::nil;
    }
    static_cast<void>( runtime );
    static_cast<void>( world_generation );
    return value;
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
