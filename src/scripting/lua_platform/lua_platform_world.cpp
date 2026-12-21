#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_world.h"
#include "scripting/lua_platform/world/world_internal.h"
#include "domains/map/map.h"

namespace cata::lua_platform
{

using namespace world_detail;

void install_map_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<map_tile_token>(
        "MapTileToken", sol::no_constructor,
        "position", sol::property(
    []( const map_tile_token & token ) {
        return script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::map_square,
                   token.native_position().raw() );
    } ),
    "runtime_generation",
    sol::property( &map_tile_token::runtime_generation ),
    "world_generation",
    sol::property( &map_tile_token::world_generation ),
    "owner_generation",
    sol::property( &map_tile_token::owner_generation ),
    "is_valid",
    [current_runtime_generation, current_world_generation, require_read](
        const map_tile_token & token ) {
        require_read();
        std::optional<game_handle_error> error;
        return resolve_map_tile_token(
                   token, current_runtime_generation(),
                   current_world_generation(), error ).has_value();
    },
    sol::meta_function::to_string,
    &map_tile_token::to_string,
    sol::meta_function::equal_to,
    []( const map_tile_token & lhs, const map_tile_token & rhs ) {
        return lhs == rhs;
    } );

    sol::table map_api = lua.create_table();
    map_api.set_function(
        "tile",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state state,
    const script_tripoint_coord & position ) {
        require_read();
        return map_tile_from_position(
                   state, position, current_runtime_generation(),
                   current_world_generation() );
    } );
    map_api.set_function(
        "snapshot",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state state,
            const map_tile_token & token,
    const sol::optional<sol::table> &options ) {
        require_read();
        return snapshot_map_tile(
                   state, token, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    map_api.set_function(
        "edit",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state,
            const map_tile_token & token,
            const lua_Integer expected_revision,
    const sol::table & requested_changes ) {
        if( expected_revision < 0 ) {
            throw std::invalid_argument(
                "services.map.edit expected_revision cannot be negative" );
        }
        const map_tile_changes changes = read_map_tile_changes(
                                             requested_changes );
        require_write();
        return edit_map_tile(
                   state, token,
                   static_cast<std::uint64_t>( expected_revision ),
                   changes, current_runtime_generation(),
                   current_world_generation() );
    } );
    map_api.set_function(
        "trap_set",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state,
            const map_tile_token & token,
            const lua_Integer expected_revision,
    const script_game_id & trap ) {
        if( expected_revision < 0 ) {
            throw std::invalid_argument(
                "services.map.trap_set expected_revision cannot be negative" );
        }
        require_write();
        return trap_set_map_tile(
                   state, token,
                   static_cast<std::uint64_t>( expected_revision ), trap,
                   current_runtime_generation(), current_world_generation() );
    } );
    services["map"] = std::move( map_api );
}

namespace
{

void install_world_tile_and_spatial_queries(
    sol::table &world,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    world.set_function(
        "to_absolute",
        [current_runtime_generation, require_read](
    const script_tripoint_coord & position ) {
        require_read();
        return world_to_absolute(
                   current_runtime_generation().world_runtime(), position );
    } );
    world.set_function(
        "to_bubble",
        [current_runtime_generation, require_read](
    const script_tripoint_coord & position ) {
        require_read();
        return world_to_bubble(
                   current_runtime_generation().world_runtime(), position );
    } );
    world.set_function(
        "remove_trap",
        [current_runtime_generation, require_write](
    const script_tripoint_coord & position ) {
        require_write();
        static_cast<void>( require_absolute_ms( position, "services.world.remove_trap" ) );
        ccb::sim::WorldRuntime *const wr = current_runtime_generation().world_runtime();
        const script_tripoint_coord local = world_to_bubble( wr, position );
        wr->current_map().remove_trap( tripoint_bub_ms( local.to_native() ) );
    } );
    world.set_function(
        "bounds",
    [current_runtime_generation, require_read]( sol::this_state lua_state ) {
        require_read();
        return world_bounds(
                   lua_state, current_runtime_generation().world_runtime() );
    } );
    world.set_function(
        "dimension",
    [current_runtime_generation, require_read]() {
        require_read();
        ccb::sim::WorldRuntime *const wr = current_runtime_generation().world_runtime();
        if( wr == nullptr || wr->sim_ops() == nullptr ) {
            throw std::runtime_error( "services.world.dimension requires an active game" );
        }
        return wr->sim_ops()->dimension_prefix_str();
    } );
    world.set_function(
        "has_line_of_sight",
        [current_runtime_generation, require_read](
            const script_tripoint_coord & first,
            const script_tripoint_coord & second,
            const sol::optional<int> &range,
    const sol::optional<bool> &with_fields ) {
        require_read();
        return world_has_line_of_sight(
                   current_runtime_generation().world_runtime(),
                   first, second, range, with_fields );
    } );
    world.set_function(
        "tile_has_flag",
        [current_runtime_generation, require_read](
            const script_tripoint_coord & position,
            const std::string & layer,
    const std::string & flag ) {
        require_read();
        return world_tile_has_flag(
                   current_runtime_generation().world_runtime(),
                   position, layer, flag );
    } );
    world.set_function(
        "light_level",
        [current_runtime_generation, require_read](
    const script_tripoint_coord & position ) {
        require_read();
        return world_light_level(
                   current_runtime_generation().world_runtime(), position );
    } );
    world.set_function(
        "field_strength",
        [current_runtime_generation, require_read](
            const script_tripoint_coord & position,
    const script_game_id & field ) {
        require_read();
        return world_field_strength(
                   current_runtime_generation().world_runtime(), position, field );
    } );
    world.set_function(
        "find_location",
        [current_runtime_generation, require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & origin,
            const sol::object & selector,
    const sol::optional<sol::table> &options ) {
        require_read();
        return find_world_location(
                   lua_state, current_runtime_generation().world_runtime(), origin,
                   read_optional_table( selector, "services.world.find_location selector" ),
                   options );
    } );
}

void install_world_area_queries(
    sol::table &world,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    world.set_function(
        "region",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & center,
    const sol::optional<sol::table> &options ) {
        require_read();
        return world_region(
                   lua_state, center, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    world.set_function(
        "items_nearby",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & origin,
    const sol::optional<sol::table> &options ) {
        require_read();
        return world_items_nearby(
                   lua_state, origin, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    world.set_function(
        "points_nearby",
        std::function<sol::table(
            sol::this_state,
            const script_tripoint_coord &,
            const sol::optional<sol::table> & )>(
            [require_read](
                sol::this_state lua_state,
                const script_tripoint_coord & origin,
    const sol::optional<sol::table> &options ) {
        require_read();
        return world_points_nearby(
                   lua_state, origin, options );
    } ) );
    world.set_function(
        "vehicles",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return world_vehicles(
                   lua_state, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void install_world_transform_and_schedule_functions(
    sol::table &world,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<void()> &require_write )
{
    world.set_function(
        "transform_line",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & first,
            const script_tripoint_coord & second,
    const script_game_id & transform_id ) {
        require_write();
        return transform_line(
                   lua_state, current_runtime_generation().world_runtime(),
                   first, second, transform_id );
    } );
    world.set_function(
        "transform_radius",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
            const int radius,
            const script_game_id & transform_id,
    const sol::optional<sol::table> &options ) {
        require_write();
        return transform_world_radius(
                   lua_state, current_runtime_generation().world_runtime(),
                   position, radius,
                   transform_id, options );
    } );
    world.set_function(
        "schedule_location_revert",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
            const script_time_duration & delay,
    const sol::object & key ) {
        require_write();
        return schedule_world_location_revert(
                   lua_state, current_runtime_generation().world_runtime(),
                   position, delay, key );
    } );
    world.set_function(
        "schedule_location_copy",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & source,
            const script_tripoint_coord & destination,
            const script_time_duration & delay,
    const sol::object & key ) {
        require_write();
        return schedule_world_location_copy(
                   lua_state, current_runtime_generation().world_runtime(),
                   source, destination,
                   delay, key );
    } );
    world.set_function(
        "override_place_name",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const std::string & name,
            const script_time_duration & duration,
    const sol::optional<std::string> &key ) {
        require_write();
        return override_world_place_name(
                   lua_state, current_runtime_generation().world_runtime(),
                   name, duration, key );
    } );
    world.set_function(
        "reschedule_events",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const std::string & key,
    const script_time_duration & delay ) {
        require_write();
        return reschedule_world_events(
                   lua_state, current_runtime_generation().world_runtime(),
                   key, delay );
    } );
    world.set_function(
        "emit",
        [current_runtime_generation, require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
            const std::string & emission,
    const sol::optional<double> &chance ) {
        require_write();
        return emit_field_at(
                   lua_state, current_runtime_generation().world_runtime(),
                   position, emission, chance );
    } );
}

void install_world_item_functions(
    sol::table &world,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    world.set_function(
        "spawn_item",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
            const script_game_id & id,
            const std::int64_t quantity,
            const sol::optional<bool> &allow_overflow,
    const sol::optional<sol::table> &flags ) {
        require_write();
        return spawn_item(
                   lua_state, position, id, quantity, allow_overflow.value_or( false ),
                   read_world_spawn_flags( flags, "services.world.spawn_item" ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    world.set_function(
        "spawn_item_group",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
            const script_game_id & group,
    const sol::optional<sol::table> &flags ) {
        require_write();
        return spawn_world_item_group(
                   lua_state, position, group, flags,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    world.set_function(
        "spawn_item_in_container",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
            const script_game_id & contents,
            const std::int64_t quantity,
            const script_game_id & container,
    const sol::optional<sol::table> &flags ) {
        require_write();
        return spawn_world_item_in_container(
                   lua_state, position, contents,
                   quantity, container, flags,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    world.set_function(
        "remove_item",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
    const game_handle & handle ) {
        require_write();
        return remove_item(
                   lua_state, position, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void install_world_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table world = lua.create_table();
    install_world_tile_and_spatial_queries(
        world, current_runtime_generation, require_read, require_write );
    install_world_area_queries(
        world, current_runtime_generation, current_world_generation, require_read );
    install_world_transform_and_schedule_functions(
        world, current_runtime_generation, require_write );
    install_world_item_functions(
        world, current_runtime_generation, current_world_generation, require_write );
    services["world"] = std::move( world );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
