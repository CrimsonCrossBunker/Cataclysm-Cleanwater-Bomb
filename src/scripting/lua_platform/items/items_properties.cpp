#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "domains/combat/ranged.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

struct item_updates {
    std::optional<int> charges;
    std::optional<int> damage;
    std::optional<int> degradation;
    std::optional<int> burnt;
    std::optional<bool> favorite;
    std::optional<bool> active;
    std::optional<bool> browsed;
    std::optional<double> relative_rot;
    std::optional<time_duration> rot;
};

static item_updates read_item_updates(
    const item &entry, const sol::table &requested )
{
    item_updates result;
    bool found = false;
    for( const auto &field : requested ) {
        const sol::object key_object = field.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.items.update field names must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = field.second;
        if( key == "charges" ) {
            const std::int64_t charges = integer_option(
                                             value, key,
                                             "services.items.update" );
            if( charges < 0 ||
                charges > maximum_item_charges ) {
                throw std::invalid_argument(
                    "services.items.update charges is outside its limit" );
            }
            if( !entry.type->can_have_charges() ) {
                throw std::invalid_argument(
                    "services.items.update cannot set charges on this item type" );
            }
            result.charges = static_cast<int>( charges );
        } else if( key == "damage" ) {
            const std::int64_t damage = integer_option(
                                            value, key,
                                            "services.items.update" );
            if( damage < 0 ||
                damage > entry.max_damage() ) {
                throw std::invalid_argument(
                    "services.items.update damage is outside this item's range" );
            }
            result.damage = static_cast<int>( damage );
        } else if( key == "degradation" ) {
            const std::int64_t degradation = integer_option(
                                                 value, key, "services.items.update" );
            if( degradation < 0 ||
                degradation > entry.max_damage() ) {
                throw std::invalid_argument(
                    "services.items.update degradation is outside this item's range" );
            }
            result.degradation = static_cast<int>( degradation );
        } else if( key == "burnt" ) {
            const std::int64_t burnt = integer_option(
                                           value, key,
                                           "services.items.update" );
            if( burnt < 0 || burnt > maximum_item_burnt ) {
                throw std::invalid_argument(
                    "services.items.update burnt is outside its limit" );
            }
            if( ccb::domains::items::base_volume( entry ) <= 0_ml ) {
                throw std::invalid_argument(
                    "services.items.update cannot set burnt on a zero-volume item" );
            }
            result.burnt = static_cast<int>( burnt );
        } else if( key == "favorite" ) {
            result.favorite = boolean_option(
                                  value, key,
                                  "services.items.update" );
        } else if( key == "active" ) {
            result.active = boolean_option(
                                value, key,
                                "services.items.update" );
        } else if( key == "browsed" ) {
            result.browsed = boolean_option(
                                 value, key,
                                 "services.items.update" );
        } else if( key == "relative_rot" ) {
            if( !value.is<double>() && !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.items.update relative_rot must be numeric" );
            }
            const double relative_rot = value.as<double>();
            if( !std::isfinite( relative_rot ) ||
                relative_rot < -maximum_item_relative_rot ||
                relative_rot > maximum_item_relative_rot ) {
                throw std::invalid_argument(
                    "services.items.update relative_rot must be finite and within its limit" );
            }
            if( !ccb::domains::items::goes_bad( entry ) ) {
                throw std::invalid_argument(
                    "services.items.update cannot set relative_rot on an item that does not rot" );
            }
            result.relative_rot = relative_rot;
        } else if( key == "rot" ) {
            if( !value.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    "services.items.update rot must be a TimeDuration" );
            }
            if( !ccb::domains::items::goes_bad( entry ) ) {
                throw std::invalid_argument(
                    "services.items.update cannot set rot on an item that does not rot" );
            }
            result.rot = value.as<script_time_duration>().to_native();
        } else {
            throw std::invalid_argument(
                "services.items.update received unknown field '" +
                key + "'" );
        }
        found = true;
    }
    if( !found ) {
        throw std::invalid_argument(
            "services.items.update requires at least one field" );
    }
    if( result.rot && result.relative_rot ) {
        throw std::invalid_argument(
            "services.items.update cannot set rot and relative_rot together" );
    }
    return result;
}

static sol::table mutable_item_state(
    sol::state_view lua, const item &entry )
{
    sol::table result = lua.create_table();
    result["uid"] = entry.uid().get_value();
    result["id"] = script_game_id(
                       "item", entry.typeId().str() );
    result["charges"] = entry.charges;
    result["damage"] = entry.damage();
    result["degradation"] = entry.degradation();
    result["damage_level"] = entry.damage_level();
    result["max_damage"] = entry.max_damage();
    result["burnt"] = entry.burnt;
    result["favorite"] = entry.is_favorite;
    result["active"] = entry.is_active();
    result["browsed"] = ccb::domains::items::is_browsed( entry );
    result["temperature_tracked"] = ccb::domains::items::has_temperature( entry );
    result["goes_bad"] = ccb::domains::items::goes_bad( entry );
    result["rot"] =
        script_time_duration::from_native( ccb::domains::items::get_rot( entry ) );
    result["relative_rot"] = ccb::domains::items::get_relative_rot( entry );
    return result;
}

sol::table modify_item_battery_charges(
    sol::this_state lua, const game_handle &handle, const std::int64_t delta,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    if( delta < std::numeric_limits<int>::min() || delta > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.items.modify_battery_charges delta must fit a native integer" );
    }
    sol::state_view state( lua );
    const native_handle_result<item> resolved = handle.resolve_item( runtime_generation,
        world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    static const itype_id battery( "battery" );
    static const ammotype battery_ammo( "battery" );
    item &entry = *resolved.value;
    const int before = entry.ammo_remaining();
    const auto amount = std::clamp<std::int64_t>( before + delta, 0,
        ccb::domains::items::ammo_capacity( entry, battery_ammo, false,
                                            runtime_generation.world_runtime() ) );
    entry.ammo_set( battery, static_cast<int>( amount ) );
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry.ammo_remaining();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table update_item(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const time_point &now )
{
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    item &entry = *resolved.value;
    const item_updates updates =
        read_item_updates( entry, requested );
    sol::table value = state.create_table();
    value["before"] =
        mutable_item_state( state, entry );
    if( updates.charges ) {
        entry.charges = *updates.charges;
    }
    if( updates.degradation ) {
        entry.set_degradation( *updates.degradation );
    }
    if( updates.damage ) {
        entry.set_damage( *updates.damage );
    }
    if( updates.burnt ) {
        entry.burnt = *updates.burnt;
    }
    if( updates.favorite ) {
        ccb::domains::items::set_favorite( entry,  *updates.favorite );
    }
    if( updates.active ) {
        // Temperature-tracked items must remain in the active-item queue.
        entry.active = *updates.active || ccb::domains::items::has_temperature( entry );
    }
    if( updates.browsed ) {
        ccb::domains::items::set_browsed( entry,  *updates.browsed );
    }
    if( updates.rot ) {
        ccb::domains::items::set_rot( entry,  *updates.rot );
    } else if( updates.relative_rot ) {
        ccb::domains::items::set_relative_rot( entry,  *updates.relative_rot, now );
    }
    value["after"] =
        mutable_item_state( state, entry );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

static std::optional<damage_type_id> optional_damage_type(
    const sol::optional<script_game_id> &requested,
    const std::string &api_name )
{
    if( !requested ) {
        return std::nullopt;
    }
    require_id_kind( *requested, "damage_type", api_name );
    return damage_type_id( requested->value() );
}

sol::table item_melee_damage(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_damage_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::optional<damage_type_id> selected_damage_type =
        optional_damage_type(
            requested_damage_type, "services.items.melee_damage" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    int value = 0;
    if( selected_damage_type ) {
        value = ccb::domains::items::damage_melee( *(resolved.value),  *selected_damage_type );
    } else {
        for( const damage_type &entry : damage_type::get_all() ) {
            value += ccb::domains::items::damage_melee( *(resolved.value),  entry.id );
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

sol::table item_gun_damage(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_damage_type,
    const sol::optional<bool> &requested_with_ammo,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::optional<damage_type_id> selected_damage_type =
        optional_damage_type(
            requested_damage_type, "services.items.gun_damage" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    const damage_instance damage =
        ccb::domains::items::gun_damage( *(resolved.value), 
            requested_with_ammo.value_or( true ) );
    const double value = selected_damage_type ?
                         damage.type_damage( *selected_damage_type ) :
                         damage.total_damage();
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

sol::table item_quality(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_quality,
    const sol::optional<bool> &requested_strict,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_quality, "quality", "services.items.quality" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    const int value = ccb::domains::items::get_quality( *(resolved.value), 
                          quality_id( requested_quality.value() ),
                          requested_strict.value_or( false ) );
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

struct item_transform_options {
    std::optional<game_handle> carrier;
    std::optional<bool> active;
    std::optional<bool> browsed;
};

static item_transform_options read_item_transform_options(
    const sol::optional<sol::table> &requested )
{
    item_transform_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &field : *requested ) {
        const sol::object key_object = field.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.items.transform option names must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = field.second;
        if( key == "carrier" ) {
            if( !value.is<game_handle>() ) {
                throw std::invalid_argument(
                    "services.items.transform option 'carrier' must be a GameHandle" );
            }
            result.carrier = value.as<game_handle>();
        } else if( key == "active" ) {
            result.active = boolean_option(
                                value, key,
                                "services.items.transform" );
        } else if( key == "browsed" ) {
            result.browsed = boolean_option(
                                 value, key,
                                 "services.items.transform" );
        } else {
            throw std::invalid_argument(
                "services.items.transform received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

sol::table transform_item(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &target,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        target, "item", "services.items.transform" );
    const item_transform_options options =
        read_item_transform_options( requested );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }

    Character *carrier = nullptr;
    if( options.carrier ) {
        item *owned_item = nullptr;
        std::optional<game_handle_error> carrier_error;
        if( !resolve_exact_item_for_character(
                *options.carrier, handle, runtime_generation,
                world_generation, carrier, owned_item, carrier_error ) ) {
            return make_game_error_result( state, *carrier_error );
        }
        if( owned_item != resolved.value ) {
            return make_game_error_result( state, {
                "stale_item",
                "The transform item identity changed while resolving its carrier"
            } );
        }
    }

    item &entry = *resolved.value;
    sol::table value = state.create_table();
    value["before"] = mutable_item_state( state, entry );
    retire_item_handle_identity( entry );
    entry.convert( itype_id( target.value() ), carrier );
    if( options.active ) {
        // Match the native active-item invariant without exposing legacy EOC
        // fields: temperature-tracked items cannot be removed from processing.
        entry.active = *options.active || ccb::domains::items::has_temperature( entry );
    }
    if( options.browsed ) {
        ccb::domains::items::set_browsed( entry,  *options.browsed );
    }
    value["after"] = mutable_item_state( state, entry );
    value["changed"] = true;
    value["old_handle_stale"] = true;
    game_handle_locator replacement_locator = handle.locator();
    value["handle"] = game_handle::from_item(
                          entry, std::move( replacement_locator ),
                          runtime_generation, world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

static item_category_id require_item_category_id(
    const script_game_id &id, const std::string_view api_name )
{
    if( id.kind() != "item_category" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<item_category>" );
    }
    const item_category_id native_id( id.value() );
    if( !native_id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<item_category>" );
    }
    return native_id;
}

static float require_item_category_spawn_rate(
    const double rate, const std::string_view api_name )
{
    if( !std::isfinite( rate ) || rate < 0.0 ||
        rate > maximum_item_category_spawn_rate ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " spawn rate must be finite and within 0..1000000" );
    }
    return static_cast<float>( rate );
}

sol::table get_item_category_spawn_rate(
    sol::this_state lua, const script_game_id &id )
{
    constexpr std::string_view api_name =
        "services.item_categories.spawn_rate";
    const item_category_id native_id =
        require_item_category_id( id, api_name );
    sol::state_view state( lua );
    return make_game_value_result(
               state, sol::make_object(
                   state, native_id.obj().get_spawn_rate() ) );
}

sol::table set_item_category_spawn_rate(
    sol::this_state lua, const script_game_id &id,
    const double requested_rate )
{
    constexpr std::string_view api_name =
        "services.item_categories.set_spawn_rate";
    const item_category_id native_id =
        require_item_category_id( id, api_name );
    const float rate = require_item_category_spawn_rate(
                           requested_rate, api_name );
    const float before = native_id.obj().get_spawn_rate();
    const std::vector<std::pair<item_category_id, float>> native_updates = {
        { native_id, rate }
    };
    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["id"] = id;
    value["before"] = before;
    value["after"] = rate;
    value["changed"] = before != rate;
    sol::table result = make_game_value_result(
                            state, sol::make_object( state, std::move( value ) ) );
    item_category_spawn_rates::get_item_category_spawn_rates().set_spawn_rates(
        native_updates );
    return result;
}

struct item_category_spawn_rate_update {
    script_game_id script_id;
    item_category_id native_id;
    float rate = 1.0F;
    float before = 1.0F;
};

static std::vector<item_category_spawn_rate_update>
read_item_category_spawn_rate_updates( const sol::table &requested )
{
    constexpr std::string_view api_name =
        "services.item_categories.set_spawn_rates";
    if( requested.size() > maximum_spawn_rate_updates ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires at most 256 updates" );
    }
    std::map<std::size_t, sol::table> indexed;
    for( const auto &entry : requested ) {
        if( !entry.first.is<lua_Integer>() ||
            !entry.second.is<sol::table>() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " requires a dense array of update tables" );
        }
        const lua_Integer raw_index =
            entry.first.as<lua_Integer>();
        if( raw_index <= 0 ||
            static_cast<std::uint64_t>( raw_index ) >
            maximum_spawn_rate_updates ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " update index is outside 1..256" );
        }
        if( !indexed.emplace(
                static_cast<std::size_t>( raw_index ),
                entry.second.as<sol::table>() ).second ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " update indexes cannot repeat" );
        }
    }
    if( indexed.empty() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires at least one update" );
    }
    if( indexed.rbegin()->first != indexed.size() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a dense array without holes" );
    }
    std::set<item_category_id> seen;
    std::vector<item_category_spawn_rate_update> updates;
    updates.reserve( indexed.size() );
    for( const auto &[index, table] : indexed ) {
        static_cast<void>( index );
        const script_game_id id =
            table.get<script_game_id>( "id" );
        const item_category_id native_id =
            require_item_category_id( id, api_name );
        if( !seen.insert( native_id ).second ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " item categories cannot repeat" );
        }
        const float rate = require_item_category_spawn_rate(
                               table.get<double>( "spawn_rate" ), api_name );
        updates.push_back( {
            id, native_id, rate, native_id.obj().get_spawn_rate()
        } );
    }
    return updates;
}

sol::table set_item_category_spawn_rates(
    sol::this_state lua, const sol::table &requested )
{
    const std::vector<item_category_spawn_rate_update> updates =
        read_item_category_spawn_rate_updates( requested );
    sol::state_view state( lua );
    sol::table changed = state.create_table(
                             static_cast<int>( updates.size() ), 0 );
    std::vector<std::pair<item_category_id, float>> native_updates;
    native_updates.reserve( updates.size() );
    for( std::size_t index = 0; index < updates.size(); ++index ) {
        const item_category_spawn_rate_update &update =
            updates[index];
        sol::table entry = state.create_table();
        entry["id"] = update.script_id;
        entry["before"] = update.before;
        entry["after"] = update.rate;
        entry["changed"] = update.before != update.rate;
        changed[index + 1] = std::move( entry );
        native_updates.emplace_back( update.native_id, update.rate );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( changed );
    value["count"] = updates.size();
    sol::table result = make_game_value_result(
                            state, sol::make_object( state, std::move( value ) ) );
    item_category_spawn_rates::get_item_category_spawn_rates().set_spawn_rates(
        native_updates );
    return result;
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
