#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/camps/camps_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

static faction *resolve_camp_owner( basecamp &camp,
                                    const game_handle_runtime &runtime,
                                    std::optional<game_handle_error> &error )
{
    const ccb::sim::WorldRuntime *const world =
        camp.world() != nullptr ? camp.world() : runtime.world_runtime();
    if( world == nullptr || world->factions() == nullptr ) {
        error = game_handle_error{ "unavailable", "No faction manager is available" };
        return nullptr;
    }
    const faction_id owner_id = camp.get_owner();
    if( owner_id.is_null() ) {
        error = game_handle_error{ "invalid_owner", "The camp has no owner faction" };
        return nullptr;
    }
    faction *owner = world->factions()->get( owner_id, false );
    if( owner == nullptr ) {
        error = game_handle_error{ "invalid_owner", "The camp owner faction is not live" };
        return nullptr;
    }
    error.reset();
    return owner;
}

static sol::table make_map_tile_holder( sol::state_view lua,
                                        const tripoint_abs_ms &position,
                                        const game_handle_runtime &runtime,
                                        const std::size_t world_generation )
{
    sol::table holder = lua.create_table();
    holder["kind"] = "map_tile";
    holder["tile"] = map_tile_token( position, runtime, world_generation );
    return holder;
}

static sol::table camp_resource_value( sol::state_view lua, faction &owner,
                                       const std::vector<basecamp_resource> &resources,
                                       const camp_page_options &options )
{
    const std::size_t begin = std::min( options.offset, resources.size() );
    const std::size_t end = std::min(
                                resources.size(), begin + static_cast<std::size_t>( options.limit ) );
    sol::table entries = lua.create_table();
    int returned = 0;
    for( std::size_t index = begin; index < end; ++index ) {
        const basecamp_resource &resource = resources[index];
        sol::table value = lua.create_table();
        if( resource.fake_id.is_valid() ) {
            value["id"] = script_game_id( "item", resource.fake_id.str() );
        } else {
            value["id"] = sol::nil;
        }
        if( resource.ammo_id.is_valid() ) {
            value["ammo_id"] = script_game_id( "item", resource.ammo_id.str() );
        } else {
            value["ammo_id"] = sol::nil;
        }
        value["available"] = resource.available;
        value["consumed"] = resource.consumed;
        entries[++returned] = std::move( value );
    }

    const nutrients food_supply = owner.food_supply();
    sol::table food = lua.create_table();
    food["kcal"] = food_supply.calories / 1000;
    food["consumes_food"] = owner.consumes_food;

    sol::table result = lua.create_table();
    result["resources"] = std::move( entries );
    result["total"] = static_cast<std::int64_t>( resources.size() );
    result["offset"] = static_cast<std::int64_t>( options.offset );
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["complete"] = end == resources.size();
    result["truncated"] = end < resources.size();
    result["food"] = std::move( food );
    return result;
}

static sol::table camp_resources_snapshot(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const camp_page_options options = read_camp_page_options(
                                          requested, "services.camps.resources.snapshot",
                                          default_resource_limit, maximum_resource_limit );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    faction *owner = resolve_camp_owner( *camp, runtime, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::vector<basecamp_resource> resources;
    std::string rejection;
    if( !camp->platform_resource_snapshot( resources, rejection ) ) {
        return make_game_error_result( state, {
            "ambiguous_resource", "Camp resources cannot use fake_id as a unique key: " +
            rejection
        } );
    }
    sol::table value = camp_resource_value( state, *owner, resources, options );
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static std::vector<basecamp_platform_resource_change> read_resource_changes(
    const sol::table &requested )
{
    std::vector<basecamp_platform_resource_change> changes;
    for( const auto &entry : requested ) {
        if( !entry.first.is<lua_Integer>() ||
            entry.first.as<lua_Integer>() !=
            ( static_cast<lua_Integer>( changes.size() ) + 1 ) ) {
            throw std::invalid_argument(
                "services.camps.resources.adjust changes must be a dense array" );
        }
        if( !entry.second.is<sol::table>() ) {
            throw std::invalid_argument(
                "services.camps.resources.adjust changes must contain typed descriptors" );
        }
        const sol::table descriptor = entry.second.as<sol::table>();
        const sol::object raw_id = descriptor["id"];
        const sol::object raw_delta = descriptor["delta"];
        if( !raw_id.is<script_game_id>() || !raw_delta.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.camps.resources.adjust change requires item id and integer delta" );
        }
        const script_game_id &resource_id = raw_id.as<script_game_id>();
        if( resource_id.kind() != "item" || !resource_id.is_valid() ) {
            throw std::invalid_argument(
                "services.camps.resources.adjust change id must be GameId<item>" );
        }
        const lua_Integer raw_amount = raw_delta.as<lua_Integer>();
        if( raw_amount == 0 || raw_amount < -maximum_platform_food_kcal ||
            raw_amount > maximum_platform_food_kcal ) {
            throw std::invalid_argument(
                "services.camps.resources.adjust delta is outside its bound" );
        }
        changes.push_back( { itype_id( resource_id.value() ),
                             static_cast<std::int64_t>( raw_amount ) } );
    }
    if( changes.empty() || changes.size() > maximum_resource_changes ) {
        throw std::invalid_argument(
            "services.camps.resources.adjust requires 1..64 changes" );
    }
    return changes;
}

static sol::table adjust_camp_resources(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle,
    const std::vector<basecamp_platform_resource_change> &changes,
    const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::string rejection;
    if( !camp->platform_adjust_resources( changes, rejection ) ) {
        return make_game_error_result( state, {
            "resource_rejected", "Camp resource adjustment was rejected: " + rejection
        } );
    }
    sol::table value = state.create_table();
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    value["changed"] = true;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table adjust_camp_food(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const std::int64_t kcal,
    const bool add, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    if( kcal <= 0 || kcal > maximum_platform_food_kcal ) {
        throw std::invalid_argument(
            "services.camps.food amount must be within 1..1000000000 kcal" );
    }
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    faction *owner = resolve_camp_owner( *camp, runtime, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const nutrients before = owner->food_supply();
    if( before.calories < 0 ) {
        return make_game_error_result( state, {
            "invalid_food", "The camp owner has an invalid negative food supply"
        } );
    }
    const std::int64_t delta_calories = kcal * 1000;
    std::vector<basecamp_platform_resource_change> outstanding_resources;
    std::int64_t outstanding_food_kcal = 0;
    std::string liability_error;
    if( !camp->platform_reservation_liability(
            outstanding_resources, outstanding_food_kcal, liability_error ) ) {
        return make_game_error_result( state, {
            "invalid_reservation", "The camp has an invalid outstanding task reservation: " +
            liability_error
        } );
    }
    static_cast<void>( outstanding_resources );
    if( add ) {
        if( outstanding_food_kcal >
            std::numeric_limits<std::int64_t>::max() / 1000 ) {
            return make_game_error_result( state, {
                "overflow", "The camp food reservation liability would overflow"
            } );
        }
        const std::int64_t liability_calories = outstanding_food_kcal * 1000;
        if( liability_calories > std::numeric_limits<std::int64_t>::max() -
            before.calories ||
            delta_calories > std::numeric_limits<std::int64_t>::max() -
            before.calories - liability_calories ) {
            return make_game_error_result( state, {
                "overflow", "The camp food supply would overflow its reserved capacity"
            } );
        }
        nutrients added;
        added.calories = delta_calories;
        std::map<time_point, nutrients> additions;
        additions.emplace( calendar::turn_zero, added );
        owner->add_to_food_supply( additions );
    } else {
        if( !owner->consumes_food ) {
            return make_game_error_result( state, {
                "food_disabled", "The camp owner does not consume a finite food supply"
            } );
        }
        if( before.calories < delta_calories ) {
            return make_game_error_result( state, {
                "insufficient_food", "The camp food supply cannot satisfy this request"
            } );
        }
        nutrients consumed = before;
        const double fraction = static_cast<double>( delta_calories ) /
                                static_cast<double>( before.calories );
        consumed *= fraction;
        consumed.calories = delta_calories;
        owner->consume_food_supply( consumed );
    }
    const nutrients after = owner->food_supply();
    sol::table value = state.create_table();
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    value["before_kcal"] = before.calories / 1000;
    value["after_kcal"] = after.calories / 1000;
    value["amount_kcal"] = kcal;
    value["added"] = add;
    value["consumed"] = !add;
    value["changed"] = before.calories != after.calories;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table camp_storage_tiles(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const camp_page_options options = read_camp_page_options(
                                          requested, "services.camps.inventory.storage_tiles",
                                          default_storage_tile_limit, maximum_storage_tile_limit );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::vector<tripoint_abs_ms> positions(
        camp->get_storage_tiles().begin(), camp->get_storage_tiles().end() );
    std::sort( positions.begin(), positions.end(), []( const tripoint_abs_ms & lhs,
    const tripoint_abs_ms & rhs ) {
        return std::make_tuple( lhs.x(), lhs.y(), lhs.z() ) <
               std::make_tuple( rhs.x(), rhs.y(), rhs.z() );
    } );
    const std::size_t begin = std::min( options.offset, positions.size() );
    const std::size_t end = std::min(
                                positions.size(), begin + static_cast<std::size_t>( options.limit ) );
    sol::table entries = state.create_table();
    int returned = 0;
    for( std::size_t index = begin; index < end; ++index ) {
        sol::table value = state.create_table();
        value["holder"] = make_map_tile_holder(
                              state, positions[index], runtime, world_generation );
        entries[++returned] = std::move( value );
    }
    sol::table value = state.create_table();
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    value["items"] = std::move( entries );
    value["total"] = static_cast<std::int64_t>( positions.size() );
    value["offset"] = static_cast<std::int64_t>( options.offset );
    value["limit"] = options.limit;
    value["returned"] = returned;
    value["complete"] = end == positions.size();
    value["truncated"] = end < positions.size();
    value["page_api"] = "services.items.page";
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

void register_camp_resource_services(
    sol::state_view lua,
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::table resources = lua.create_table();
    resources.set_function( "snapshot",
                            [current_runtime_generation, current_world_generation, require_read](
                                sol::this_state state, const game_handle & camp, const game_handle & manager,
    const sol::optional<sol::table> &options ) {
        require_read();
        return camp_resources_snapshot( state, camp, manager, options,
                                        current_runtime_generation(),
                                        current_world_generation() );
    } );
    resources.set_function( "adjust",
                            [current_runtime_generation, current_world_generation, require_write](
                                sol::this_state state, const game_handle & camp, const game_handle & manager,
    const sol::table & requested ) {
        require_write();
        return adjust_camp_resources(
                   state, camp, manager, read_resource_changes( requested ),
                   current_runtime_generation(), current_world_generation() );
    } );
    resources.set_function( "add",
                            [current_runtime_generation, current_world_generation, require_write](
                                sol::this_state state, const game_handle & camp, const game_handle & manager,
    const script_game_id & resource_id, const std::int64_t amount ) {
        require_write();
        if( resource_id.kind() != "item" || !resource_id.is_valid() ) {
            throw std::invalid_argument(
                "services.camps.resources.add requires GameId<item>" );
        }
        if( amount <= 0 || amount > maximum_platform_food_kcal ) {
            throw std::invalid_argument(
                "services.camps.resources.add amount is outside its bound" );
        }
        return adjust_camp_resources(
                   state, camp, manager,
        { { itype_id( resource_id.value() ), amount } },
        current_runtime_generation(), current_world_generation() );
    } );
    resources.set_function( "consume",
                            [current_runtime_generation, current_world_generation, require_write](
                                sol::this_state state, const game_handle & camp, const game_handle & manager,
    const script_game_id & resource_id, const std::int64_t amount ) {
        require_write();
        if( resource_id.kind() != "item" || !resource_id.is_valid() ) {
            throw std::invalid_argument(
                "services.camps.resources.consume requires GameId<item>" );
        }
        if( amount <= 0 || amount > maximum_platform_food_kcal ) {
            throw std::invalid_argument(
                "services.camps.resources.consume amount is outside its bound" );
        }
        return adjust_camp_resources(
                   state, camp, manager,
        { { itype_id( resource_id.value() ), -amount } },
        current_runtime_generation(), current_world_generation() );
    } );

    sol::table food = lua.create_table();
    food.set_function( "add",
                       [current_runtime_generation, current_world_generation, require_write](
                           sol::this_state state, const game_handle & camp, const game_handle & manager,
    const std::int64_t kcal ) {
        require_write();
        return adjust_camp_food( state, camp, manager, kcal, true,
                                 current_runtime_generation(),
                                 current_world_generation() );
    } );
    food.set_function( "consume",
                       [current_runtime_generation, current_world_generation, require_write](
                           sol::this_state state, const game_handle & camp, const game_handle & manager,
    const std::int64_t kcal ) {
        require_write();
        return adjust_camp_food( state, camp, manager, kcal, false,
                                 current_runtime_generation(),
                                 current_world_generation() );
    } );

    sol::table inventory = lua.create_table();
    inventory.set_function( "storage_tiles",
                            [current_runtime_generation, current_world_generation, require_read](
                                sol::this_state state, const game_handle & camp, const game_handle & manager,
    const sol::optional<sol::table> &options ) {
        require_read();
        return camp_storage_tiles( state, camp, manager, options,
                                   current_runtime_generation(),
                                   current_world_generation() );
    } );

    camps["resources"] = std::move( resources );
    camps["food"] = std::move( food );
    camps["inventory"] = std::move( inventory );
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
