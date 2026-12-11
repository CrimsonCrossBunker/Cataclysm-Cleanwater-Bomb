#include "scripting/lua_platform/items/items_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

namespace
{

void register_item_core_and_query_services(
    sol::table &items,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write,
    const std::function<time_point()> &current_time )
{
    items.set_function(
        "snapshot",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<int> &relation_limit ) {
        require_read();
        return item_snapshot_result(
                   lua_state, handle, relation_limit,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "transfer",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & item_handle,
            const sol::table & source_holder,
            const sol::table & destination_holder,
    const sol::optional<std::int64_t> &quantity ) {
        require_item_write();
        return transfer_item(
                   lua_state, item_handle, source_holder,
                   destination_holder, quantity,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "on_map",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const script_tripoint_coord & center,
    const std::int64_t minimum, const std::int64_t maximum ) {
        require_read();
        return items_on_map( lua_state, center, minimum, maximum,
                             current_runtime_generation(), current_world_generation() );
    } );
    items.set_function(
        "page",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const sol::table & holder,
            const sol::object & options,
    const sol::optional<sol::table> &continuation ) {
        require_read();
        return item_page(
                   lua_state, holder, read_optional_table( options, "services.items.page options" ), continuation,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "food_fun",
    [require_read]( const script_game_id & id ) {
        require_read();
        return item_type_food_fun( id );
    } );
    items.set_function(
        "possible_from_group",
        [require_read]( sol::this_state lua_state,
    const script_game_id & group, const sol::optional<sol::table> &options ) {
        require_read();
        return possible_items_from_group(
                   lua_state, group, options );
    } );
    items.set_function(
        "update",
        [current_runtime_generation, current_world_generation, require_item_write, current_time](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & updates ) {
        require_item_write();
        return update_item(
                   lua_state, handle, updates,
                   current_runtime_generation(),
                   current_world_generation(),
                   current_time() );
    } );
    items.set_function(
        "modify_battery_charges",
        [current_runtime_generation, current_world_generation, require_item_write](
    sol::this_state lua_state, const game_handle & handle, const std::int64_t delta ) {
        require_item_write();
        return modify_item_battery_charges( lua_state, handle, delta, current_runtime_generation(),
                                            current_world_generation() );
    } );
    items.set_function(
        "melee_damage",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<script_game_id> &damage_type ) {
        require_read();
        return item_melee_damage(
                   lua_state, handle, damage_type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "gun_damage",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const sol::optional<script_game_id> &damage_type,
    const sol::optional<bool> &with_ammo ) {
        require_read();
        return item_gun_damage(
                   lua_state, handle, damage_type, with_ammo,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_item_property_and_var_services(
    sol::table &items,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write )
{
    items.set_function(
        "quality",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & quality,
    const sol::optional<bool> &strict ) {
        require_read();
        return item_quality(
                   lua_state, handle, quality, strict,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "transform",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & target,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return transform_item(
                   lua_state, handle, target, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "get_var",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    std::string_view key ) {
        require_read();
        return get_item_var(
                   lua_state, handle, key,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "set_var",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & key,
    const sol::object & value ) {
        require_item_write();
        return set_item_var(
                   lua_state, handle, key, value,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "erase_var",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & key ) {
        require_item_write();
        return erase_item_var(
                   lua_state, handle, key,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "has_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & flag ) {
        require_read();
        return item_has_flag(
                   lua_state, handle, flag,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "has_ammo",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & item_handle,
    const game_handle & character ) {
        require_read();
        return item_has_ammo(
                   lua_state, item_handle, character,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "ammo_sufficient",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & item_handle,
            const game_handle & character,
            const sol::optional<std::string> &method,
    const sol::optional<int> &quantity ) {
        require_read();
        return item_ammo_sufficient(
                   lua_state, item_handle, character, method,
                   quantity.value_or( 1 ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "set_flag",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & flag, const bool enabled ) {
        require_item_write();
        return set_item_flag(
                   lua_state, handle, flag, enabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "activate",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & item_handle,
            const game_handle & character_handle, const std::string & method,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return activate_item(
                   lua_state, item_handle, character_handle, method, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_item_fault_technique_owner_services(
    sol::table &items,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write )
{
    items.set_function(
        "set_fault",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & fault,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return set_item_fault(
                   lua_state, handle, fault, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "set_random_fault",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & fault_type,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return set_random_item_fault(
                   lua_state, handle, fault_type, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "has_technique",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & technique ) {
        require_read();
        return item_has_technique(
                   lua_state, handle, technique,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "set_technique",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & technique, const bool enabled ) {
        require_item_write();
        return set_item_technique(
                   lua_state, handle, technique, enabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "set_owner",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & item_handle,
            const game_handle & owner,
    const sol::optional<bool> &remember_previous ) {
        require_item_write();
        return set_item_owner(
                   lua_state, item_handle, owner,
                   remember_previous.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "clear_owner",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & item_handle,
    const sol::optional<bool> &remember_previous ) {
        require_item_write();
        return clear_item_owner(
                   lua_state, item_handle,
                   remember_previous.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    items.set_function(
        "clear_old_owner",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
    const game_handle & item_handle ) {
        require_item_write();
        return clear_item_old_owner(
                   lua_state, item_handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_item_category_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write )
{
    sol::table item_categories = lua.create_table();
    item_categories.set_function(
        "spawn_rate",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_item_category_spawn_rate(
                   lua_state, id );
    } );
    item_categories.set_function(
        "set_spawn_rate",
        [require_item_write]( sol::this_state lua_state,
    const script_game_id & id, const double rate ) {
        require_item_write();
        return set_item_category_spawn_rate(
                   lua_state, id, rate );
    } );
    item_categories.set_function(
        "set_spawn_rates",
        [require_item_write]( sol::this_state lua_state,
    const sol::table & updates ) {
        require_item_write();
        return set_item_category_spawn_rates(
                   lua_state, updates );
    } );
    services["item_categories"] = std::move( item_categories );
}

void register_item_color_grading_services(
    sol::table &items,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write )
{
    items.set_function(
        "get_color_grading_mask",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        const native_handle_result<item> resolved = handle.resolve_item(
                    current_runtime_generation(), current_world_generation() );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        return make_game_value_result( state, color_grading_mask_to_lua(
                                           state, resolved.value->get_color_grading_mask() ) );
    } );
    items.set_function(
        "set_color_grading_mask",
        [current_runtime_generation, current_world_generation, require_item_write](
    sol::this_state lua_state, const game_handle & handle, const sol::object & mask ) {
        require_item_write();
        sol::state_view state( lua_state );
        const native_handle_result<item> resolved = handle.resolve_item(
                    current_runtime_generation(), current_world_generation() );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        resolved.value->set_color_grading_mask( color_grading_mask_from_lua(
                mask, "services.items.set_color_grading_mask" ) );
        return make_game_value_result( state, color_grading_mask_to_lua(
                                           state, resolved.value->get_color_grading_mask() ) );
    } );
}

} // namespace

void register_item_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write,
    const std::function<time_point()> &current_time )
{
    sol::table items = lua.create_table();
    register_item_core_and_query_services(
        items, current_runtime_generation, current_world_generation,
        require_read, require_item_write, current_time );
    register_item_color_grading_services(
        items, current_runtime_generation, current_world_generation,
        require_read, require_item_write );
    register_item_property_and_var_services(
        items, current_runtime_generation, current_world_generation,
        require_read, require_item_write );
    register_item_fault_technique_owner_services(
        items, current_runtime_generation, current_world_generation,
        require_read, require_item_write );
    services["items"] = std::move( items );
    register_item_category_services( services, lua, require_read, require_item_write );
}

void register_equipment_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_item_write )
{
    sol::table equipment = lua.create_table();
    equipment.set_function(
        "wield",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & actor,
            const game_handle & item_handle,
            const sol::table & source_holder,
    const sol::table & displaced_destination ) {
        require_item_write();
        return perform_equipment_transaction(
                   lua_state, actor, item_handle, &source_holder,
                   displaced_destination, equipment_operation::wield,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    equipment.set_function(
        "wear",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & actor,
            const game_handle & item_handle,
            const sol::table & source_holder,
    const sol::table & displaced_destination ) {
        require_item_write();
        return perform_equipment_transaction(
                   lua_state, actor, item_handle, &source_holder,
                   displaced_destination, equipment_operation::wear,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    equipment.set_function(
        "unequip",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & actor,
            const game_handle & item_handle,
    const sol::table & destination_holder ) {
        require_item_write();
        return perform_equipment_transaction(
                   lua_state, actor, item_handle, nullptr,
                   destination_holder, equipment_operation::unequip,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    equipment.set_function(
        "stow_current_weapon",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
    const game_handle & actor ) {
        require_item_write();
        return equipment_stow_current_weapon(
                   lua_state, actor, current_runtime_generation(),
                   current_world_generation() );
    } );
    services["equipment"] = std::move( equipment );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
