#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

struct inventory_give_options {
    std::optional<itype_id> container;
    std::vector<flag_id> flags;
};

static inventory_give_options read_inventory_give_options(
    const sol::optional<sol::table> &requested )
{
    inventory_give_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.inventory.give option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        if( key == "container" ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    "services.inventory.give container must be a GameId<item>" );
            }
            const script_game_id id =
                entry.second.as<script_game_id>();
            require_id_kind(
                id, "item", "services.inventory.give" );
            result.container = itype_id( id.value() );
        } else if( key == "flags" ) {
            if( !entry.second.is<sol::table>() ) {
                throw std::invalid_argument(
                    "services.inventory.give flags must be a dense GameId array" );
            }
            const sol::table flags =
                entry.second.as<sol::table>();
            std::map<std::size_t, flag_id> indexed;
            for( const auto &flag_entry : flags ) {
                if( !flag_entry.first.is<lua_Integer>() ||
                    !flag_entry.second.is<script_game_id>() ) {
                    throw std::invalid_argument(
                        "services.inventory.give flags must be a dense GameId array" );
                }
                const lua_Integer raw_index =
                    flag_entry.first.as<lua_Integer>();
                if( raw_index <= 0 ||
                    static_cast<std::uint64_t>( raw_index ) >
                    maximum_inventory_spawn_flags ) {
                    throw std::invalid_argument(
                        "services.inventory.give flag index must be within 1..128" );
                }
                const script_game_id id =
                    flag_entry.second.as<script_game_id>();
                require_id_kind(
                    id, "json_flag", "services.inventory.give" );
                indexed.emplace(
                    static_cast<std::size_t>( raw_index ),
                    flag_id( id.value() ) );
            }
            if( !indexed.empty() &&
                indexed.rbegin()->first != indexed.size() ) {
                throw std::invalid_argument(
                    "services.inventory.give flags must not contain holes" );
            }
            for( const auto &[index, flag] : indexed ) {
                static_cast<void>( index );
                result.flags.push_back( flag );
            }
        } else {
            throw std::invalid_argument(
                "services.inventory.give received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

static void configure_spawned_inventory_item(
    item &entry, const inventory_give_options &options,
    const tripoint_abs_ms &position )
{
    for( const flag_id &flag : options.flags ) {
        entry.set_flag( flag );
    }
    if( entry.has_flag( flag_PRESERVE_SPAWN_LOC ) ) {
        ccb::domains::items::preserve_location( entry,  position );
    }
}

sol::table character_item_to_lua(
    sol::state_view lua, Character &character, item &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::vector<item *> parents =
        character.parents( entry );
    std::string location = "carried";
    if( character.is_wielding( entry ) ) {
        location = "wielded";
    } else if( character.is_worn( entry ) ) {
        location = "worn";
    } else if( !parents.empty() ) {
        location = "contained";
    }

    game_handle_locator locator;
    locator.scope = "character_" + location;
    locator.stable_id = entry.uid().get_value();
    const tripoint_abs_ms position = character.pos_abs();
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();

    sol::table result = lua.create_table();
    result["handle"] = game_handle::from_item(
                           entry, std::move( locator ),
                           runtime_generation, world_generation );
    result["holder"] = item_holder_to_lua(
                           lua, character_item_holder_descriptor(
                               character, entry,
                               parents.empty() ? nullptr : parents.front(),
                               -1, runtime_generation, world_generation ) );
    result["uid"] = entry.uid().get_value();
    result["id"] = script_game_id(
                       "item", entry.typeId().str() );
    result["name"] = bounded_item_text(
                         entry.display_name() );
    result["location"] = location;
    result["depth"] =
        static_cast<int>( parents.size() );
    if( !parents.empty() ) {
        result["parent_uid"] =
            parents.front()->uid().get_value();
    }
    return result;
}

sol::table receive_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, const std::int64_t quantity, const bool group,
    const sol::optional<sol::table> &options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind( type, group ? "item_group" : "item",
                     group ? "services.inventory.receive_group" : "services.inventory.receive_item" );
    if( quantity < std::numeric_limits<int>::min() || quantity > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "Item receipt quantity must fit the native signed integer range" );
    }
    bool force_equip = false;
    std::optional<itype_id> container_id;
    if( options ) {
        for( const auto &option : *options ) {
            if( option.first.get_type() != sol::type::string ) {
                throw std::invalid_argument( "Item receipt option names must be strings" );
            }
            const std::string key = option.first.as<std::string>();
            if( key == "force_equip" && option.second.is<bool>() ) {
                force_equip = option.second.as<bool>();
            } else if( !group && key == "container" && option.second.is<script_game_id>() ) {
                const script_game_id container = option.second.as<script_game_id>();
                require_id_kind( container, "item", "services.inventory.receive_item container" );
                container_id.emplace( container.value() );
            } else {
                throw std::invalid_argument( "Invalid item receipt option '" + key + "'" );
            }
        }
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( character_handle, runtime_generation,
                           world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::size_t attempted = 0;
    std::size_t accepted = 0;
    std::optional<std::string> received_name;
    const tripoint_abs_ms spawn_position = character->pos_abs();
    const auto preserve_spawn_location = [&]( item & created ) {
        if( created.has_flag( flag_PRESERVE_SPAWN_LOC ) ) {
            ccb::domains::items::preserve_location( created,  spawn_position );
        }
    };
    const auto deliver = [&]( item & created, const bool preserve_location = true ) {
        if( preserve_location ) {
            preserve_spawn_location( created );
        }
        ++attempted;
        if( force_equip ) {
            talker::create( *character )->i_add_or_drop( created, true );
            ++accepted;
        } else if( character->i_add_or_drop( created ) ) {
            ++accepted;
        }
    };
    if( group ) {
        item_group::ItemList generated = item_group::items_from( item_group_id( type.value() ),
                                         calendar::now( character->world() ) );
        for( item &created : generated ) {
            deliver( created );
        }
    } else {
        item created( itype_id( type.value() ), calendar::now( character->world() ) );
        if( container_id ) {
            preserve_spawn_location( created );
            item container( *container_id, calendar::now( character->world() ) );
            created.charges = static_cast<int>( quantity );
            container.put_in( created, pocket_type::CONTAINER );
            deliver( container, false );
            received_name = container.tname();
        } else if( created.count_by_charges() ) {
            created.charges = static_cast<int>( quantity );
            deliver( created );
            received_name = created.tname();
        } else {
            for( int index = 0; index < quantity; ++index ) {
                if( !created.ammo_default().is_null() ) {
                    created.ammo_set( created.ammo_default() );
                }
                deliver( created );
            }
            received_name = created.tname();
        }
    }
    character->invalidate_crafting_inventory();
    sol::table value = state.create_table();
    value["id"] = type;
    value["attempted_instances"] = attempted;
    value["accepted_instances"] = accepted;
    if( received_name ) {
        value["name"] = *received_name;
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table give_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, const std::int64_t quantity,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        type, "item", "services.inventory.give" );
    if( quantity <= 0 ||
        quantity > maximum_inventory_resource_quantity ) {
        throw std::invalid_argument(
            "services.inventory.give quantity is outside its limit" );
    }
    const inventory_give_options options =
        read_inventory_give_options( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const itype_id native( type.value() );
    const item prototype( native, calendar::now( character->world() ) );
    const bool counted_by_charges =
        prototype.count_by_charges();
    if( !counted_by_charges && !options.container &&
        quantity > maximum_inventory_give_instances ) {
        throw std::invalid_argument(
            "services.inventory.give cannot create more than 100 item instances at once" );
    }

    const int attempts = options.container || counted_by_charges ? 1 :
                         static_cast<int>( quantity );
    sol::table items = state.create_table( attempts, 0 );
    int returned = 0;
    std::int64_t added_quantity = 0;
    for( int index = 0; index < attempts; ++index ) {
        item created;
        if( options.container ) {
            item contents( native, calendar::now( character->world() ) );
            contents.charges = static_cast<int>( quantity );
            configure_spawned_inventory_item(
                contents, options, character->pos_abs() );
            created = item( *options.container, calendar::now( character->world() ) );
            created.put_in(
                contents, pocket_type::CONTAINER );
        } else {
            created = item(
                          native, calendar::now( character->world() ),
                          counted_by_charges ?
                          static_cast<int>( quantity ) : -1 );
            configure_spawned_inventory_item(
                created, options, character->pos_abs() );
        }
        item_location added = character->i_add(
                                  created, true, nullptr, nullptr,
                                  false, false );
        if( !added || !added.held_by( *character ) ) {
            break;
        }
        ++returned;
        added_quantity += options.container || counted_by_charges ?
                          quantity : 1;
        items[returned] = character_item_to_lua(
                              state, *character, *added,
                              runtime_generation,
                              world_generation );
    }
    character->invalidate_crafting_inventory();

    sol::table value = state.create_table();
    value["id"] = type;
    value["requested"] = quantity;
    value["added"] = added_quantity;
    value["rejected"] =
        quantity - added_quantity;
    value["count_by_charges"] =
        counted_by_charges;
    value["instances"] = returned;
    value["items"] = std::move( items );
    value["contained"] = static_cast<bool>( options.container );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table give_inventory_item_group(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &group,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        group, "item_group", "services.inventory.give_group" );
    const inventory_give_options options =
        read_inventory_give_options( requested );
    if( options.container ) {
        throw std::invalid_argument(
            "services.inventory.give_group does not support a container option because groups preserve their native containers" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    item_group::ItemList generated = item_group::items_from(
                                         item_group_id( group.value() ),
                                         calendar::now( character->world() ) );
    if( generated.size() > maximum_inventory_group_items ) {
        return make_game_error_result( state, {
            "result_limit",
            "The item group generated more than 256 top-level items"
        } );
    }
    sol::table items = state.create_table(
                           static_cast<int>( generated.size() ), 0 );
    std::size_t added = 0;
    for( item &created : generated ) {
        configure_spawned_inventory_item(
            created, options, character->pos_abs() );
        item_location location = character->i_add(
                                     created, true, nullptr, nullptr,
                                     false, false );
        if( !location || !location.held_by( *character ) ) {
            break;
        }
        ++added;
        items[added] = character_item_to_lua(
                           state, *character, *location,
                           runtime_generation, world_generation );
    }
    character->invalidate_crafting_inventory();
    sol::table value = state.create_table();
    value["group"] = group;
    value["generated"] = generated.size();
    value["added"] = added;
    value["rejected"] = generated.size() - added;
    value["items"] = std::move( items );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
