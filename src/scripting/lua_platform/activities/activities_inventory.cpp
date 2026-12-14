#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/activities/activities_internal.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "scripting/lua_platform/lua_platform_activities_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"

namespace cata::lua_platform::activities_detail
{

sol::table handle_drop_item(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &character_handle,
    const game_handle &item_handle,
    const std::int64_t quantity,
    const sol::optional<script_tripoint_coord> &placement,
    const sol::optional<bool> &force_ground )
{
    ctx.require_write();
    if( quantity <= 0 ||
        quantity > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.activities.drop_item quantity is outside native bounds" );
    }
    sol::state_view state( lua );
    if( !placement ) {
        return make_game_error_result( state, {
            "missing_placement",
            "services.activities.drop_item requires an explicit relative map-square placement"
        } );
    }
    if( placement->native_origin() != coords::origin::relative ||
        placement->native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            "services.activities.drop_item placement must be a relative map-square Tripoint" );
    }
    const tripoint_rel_ms native_placement = tripoint_rel_ms(
            placement->to_native() );
    const game_handle_runtime runtime =
        ctx.current_runtime_generation();
    const std::size_t world = ctx.current_world_generation();
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime,
                               world, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<Character> character_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *character );
    if( !character_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    std::optional<item_location> location =
        resolve_owned_item_location(
            *character, character_handle, item_handle,
            runtime, world, error );
    if( !location ) {
        return make_game_error_result( state, *error );
    }
    if( quantity > ( **location ).count() ) {
        return make_game_error_result( state, {
            "insufficient_quantity",
            "The requested drop quantity exceeds the item count"
        } );
    }
    const std::int64_t item_uid = ( **location ).uid().get_value();
    retire_item_handle_identity( **location );
    const std::vector<drop_or_stash_item_info> items = {
        drop_or_stash_item_info(
            *location, static_cast<int>( quantity ) )
    };
    character->assign_activity(
        drop_activity_actor(
            items, native_placement,
            force_ground.value_or( false ) ) );
    error.reset();
    character = resolve_exact_character(
                    character_handle, ctx.current_runtime_generation(),
                    ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data activity =
        capture_activity_snapshot( character->mind().activity );
    sol::table value = state.create_table();
    value["quantity"] = quantity;
    value["item_uid"] = item_uid;
    value["input_handle_retired"] = true;
    value["activity"] = activity_snapshot( state, activity );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::activities_detail

#endif // CATA_ENABLE_LUA_PLATFORM
