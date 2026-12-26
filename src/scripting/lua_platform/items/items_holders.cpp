#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/items/items_internal.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

std::int64_t integer_option(
    const sol::object &value, const std::string &name,
    const std::string &api_name )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            api_name + " option '" + name +
            "' must be an integer" );
    }
    return value.as<lua_Integer>();
}

bool boolean_option(
    const sol::object &value, const std::string &name,
    const std::string &api_name )
{
    if( !value.is<bool>() ) {
        throw std::invalid_argument(
            api_name + " option '" + name +
            "' must be a boolean" );
    }
    return value.as<bool>();
}

game_handle make_character_holder_handle(
    Character &character, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = character.pos_abs();
    game_handle_locator locator;
    locator.scope = std::string( character.script_actor_kind() == "avatar" ? "avatar" :
                                 character.trade_party_kind() );
    locator.stable_id = character.getID().get_value();
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return game_handle::from_creature(
               character, std::move( locator ),
               runtime_generation, world_generation );
}

game_handle make_character_item_handle(
    Character &character, item &entry, const std::string_view scope,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = character.pos_abs();
    game_handle_locator locator;
    locator.scope = std::string( scope );
    locator.stable_id = entry.uid().get_value();
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return game_handle::from_item(
               entry, std::move( locator ),
               runtime_generation, world_generation );
}

game_handle_locator map_item_locator( const map_tile_token &tile )
{
    const tripoint_abs_ms position = tile.native_position();
    game_handle_locator locator;
    locator.scope = "map";
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    locator.owner_generation = tile.owner_generation();
    return locator;
}

std::string_view item_holder_kind_name( const item_holder_kind kind )
{
    switch( kind ) {
        case item_holder_kind::character:
            return "character";
        case item_holder_kind::map_tile:
            return "map_tile";
        case item_holder_kind::container_pocket:
            return "container_pocket";
        case item_holder_kind::vehicle_cargo:
            return "vehicle_cargo";
    }
    return "unknown";
}

item_holder_descriptor character_item_holder_descriptor(
    Character &character, item &entry, item *known_parent,
    const int known_pocket_index,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    item_holder_descriptor result;
    result.character = make_character_holder_handle(
                           character, runtime_generation, world_generation );
    if( character.is_wielding( entry ) ) {
        result.slot = "wielded";
        return result;
    }
    if( character.is_worn( entry ) ) {
        result.slot = "worn";
        return result;
    }

    item *parent = known_parent;
    int pocket_index = known_pocket_index;
    if( parent == nullptr ) {
        const std::vector<item *> parents = character.parents( entry );
        if( !parents.empty() ) {
            parent = parents.front();
        }
    }
    if( parent != nullptr && pocket_index < 0 ) {
        const std::vector<item_pocket *> pockets =
            parent->get_contents().get_pockets(
        []( const item_pocket & ) {
            return true;
        } );
        for( std::size_t index = 0; index < pockets.size(); ++index ) {
            if( pockets[index] != nullptr && pockets[index]->has_item( entry ) ) {
                pocket_index = static_cast<int>( index );
                break;
            }
        }
    }
    if( parent != nullptr && pocket_index >= 0 ) {
        result.kind = item_holder_kind::container_pocket;
        result.container = make_character_item_handle(
                               character, *parent, "character_container",
                               runtime_generation, world_generation );
        result.pocket_index = pocket_index;
        return result;
    }

    result.slot = "inventory";
    return result;
}

sol::table item_holder_to_lua(
    sol::state_view lua, const item_holder_descriptor &holder )
{
    sol::table result = lua.create_table();
    result["kind"] = std::string( item_holder_kind_name( holder.kind ) );
    if( holder.kind == item_holder_kind::character ) {
        result["character"] = *holder.character;
        result["slot"] = holder.slot;
    } else if( holder.kind == item_holder_kind::map_tile ) {
        result["tile"] = *holder.tile;
    } else if( holder.kind == item_holder_kind::container_pocket ) {
        result["container"] = *holder.container;
        result["pocket_index"] = holder.pocket_index;
    } else if( holder.kind == item_holder_kind::vehicle_cargo ) {
        result["vehicle"] = *holder.vehicle;
        result["part"] = *holder.part;
    }
    return result;
}

item_holder_descriptor read_item_holder_descriptor(
    const sol::table &requested, const std::string_view api_name )
{
    const sol::object raw_kind = requested.raw_get<sol::object>( "kind" );
    if( !raw_kind.is<std::string>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " holder.kind must be a string" );
    }
    const std::string kind = raw_kind.as<std::string>();
    item_holder_descriptor result;
    if( kind == "character" ) {
        result.kind = item_holder_kind::character;
    } else if( kind == "map_tile" ) {
        result.kind = item_holder_kind::map_tile;
    } else if( kind == "container_pocket" ) {
        result.kind = item_holder_kind::container_pocket;
    } else if( kind == "vehicle_cargo" ) {
        result.kind = item_holder_kind::vehicle_cargo;
    } else {
        throw std::invalid_argument(
            std::string( api_name ) + " holder.kind is not supported" );
    }

    const auto require_handle = [&]( const char *field ) {
        const sol::object value = requested.raw_get<sol::object>( field );
        if( !value.is<game_handle>() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " holder." + field +
                " must be a GameHandle" );
        }
        return value.as<game_handle>();
    };
    const auto require_index = [&]( const char *field, const int maximum ) {
        const std::int64_t value = integer_option(
                                       requested.raw_get<sol::object>( field ),
                                       field, std::string( api_name ) );
        if( value < 0 || value > maximum ) {
            throw std::invalid_argument(
                std::string( api_name ) + " holder." + field +
                " is outside its native range" );
        }
        return static_cast<int>( value );
    };

    for( const auto &field : requested ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " holder keys must be strings" );
        }
        const std::string name = field.first.as<std::string>();
        const bool allowed =
            name == "kind" ||
            ( result.kind == item_holder_kind::character &&
              ( name == "character" || name == "slot" ) ) ||
            ( result.kind == item_holder_kind::map_tile &&
              name == "tile" ) ||
            ( result.kind == item_holder_kind::container_pocket &&
              ( name == "container" || name == "pocket_index" ) ) ||
            ( result.kind == item_holder_kind::vehicle_cargo &&
              ( name == "vehicle" || name == "part" ) );
        if( !allowed ) {
            throw std::invalid_argument(
                std::string( api_name ) + " holder received unknown field '" +
                name + "'" );
        }
    }

    if( result.kind == item_holder_kind::character ) {
        result.character = require_handle( "character" );
        const sol::object raw_slot = requested.raw_get<sol::object>( "slot" );
        if( !raw_slot.is<std::string>() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " character holder.slot must be a string" );
        }
        result.slot = raw_slot.as<std::string>();
        if( result.slot != "inventory" && result.slot != "worn" &&
            result.slot != "wielded" ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " character holder.slot must be inventory, worn, or wielded" );
        }
    } else if( result.kind == item_holder_kind::map_tile ) {
        const sol::object raw_tile =
            requested.raw_get<sol::object>( "tile" );
        if( !raw_tile.is<map_tile_token>() ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " map_tile holder.tile must be a MapTileToken" );
        }
        result.tile = raw_tile.as<map_tile_token>();
    } else if( result.kind == item_holder_kind::container_pocket ) {
        result.container = require_handle( "container" );
        result.pocket_index = require_index( "pocket_index", 256 );
    } else {
        result.vehicle = require_handle( "vehicle" );
        result.part = require_handle( "part" );
    }
    return result;
}

std::optional<item_location> exact_character_item_location(
    Character &character, item *target )
{
    if( target == nullptr || target->is_null() ) {
        return std::nullopt;
    }
    std::optional<item_location> result;
    character.visit_items( [&character, target, &result]( item * candidate, item * ) {
        if( candidate == target ) {
            result.emplace( character, target );
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return result;
}

std::optional<game_handle_error> resolve_item_holder(
    const item_holder_descriptor &descriptor,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    item *target, resolved_item_holder &result )
{
    result = {};
    result.descriptor = descriptor;
    result.target = target;
    if( descriptor.kind == item_holder_kind::character ) {
        std::optional<game_handle_error> error;
        result.character = resolve_exact_character(
                               *descriptor.character, runtime_generation,
                               world_generation, error );
        if( result.character == nullptr ) {
            return error;
        }
        if( target != nullptr ) {
            result.location = exact_character_item_location(
                                  *result.character, target );
            if( !result.location ) {
                return game_handle_error{
                    "wrong_holder",
                    "The Character holder does not contain the exact Item handle"
                };
            }
            const bool slot_matches =
                ( descriptor.slot == "wielded" &&
                  result.character->is_wielding( *target ) ) ||
                ( descriptor.slot == "worn" &&
                  result.character->is_worn( *target ) ) ||
                ( descriptor.slot == "inventory" &&
                  !result.character->is_wielding( *target ) &&
                  !result.character->is_worn( *target ) &&
                  result.character->parents( *target ).empty() );
            if( !slot_matches ) {
                return game_handle_error{
                    "wrong_holder",
                    "The exact Item handle is not in the requested Character slot"
                };
            }
        }
        return std::nullopt;
    }

    if( descriptor.kind == item_holder_kind::map_tile ) {
        if( const std::optional<game_handle_error> error =
                validate_map_tile_token( *descriptor.tile, runtime_generation,
                                         world_generation ) ) {
            return error;
        }
        ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
        if( rt == nullptr || rt->active_map_context() == nullptr ) {
            return game_handle_error{ "unavailable", "No active game map is available" };
        }
        map &here = rt->current_map();
        const tripoint_abs_ms absolute = descriptor.tile->native_position();
        const tripoint_bub_ms local = here.get_bub( absolute );
        if( target != nullptr ) {
            map_stack stack = here.i_at( local );
            for( item &candidate : stack ) {
                if( &candidate == target ) {
                    result.location.emplace(
                        map_cursor( here, absolute ), target );
                    return std::nullopt;
                }
            }
            return game_handle_error{
                "wrong_holder",
                "The map tile holder does not contain the exact Item handle"
            };
        }
        return std::nullopt;
    }

    if( descriptor.kind == item_holder_kind::container_pocket ) {
        const native_handle_result<item> resolved =
            descriptor.container->resolve_item(
                runtime_generation, world_generation );
        if( !resolved ) {
            return resolved.error;
        }
        result.container = resolved.value;
        const std::vector<item_pocket *> pockets =
            result.container->get_contents().get_pockets(
        []( const item_pocket & ) {
            return true;
        } );
        if( descriptor.pocket_index < 0 ||
            static_cast<std::size_t>( descriptor.pocket_index ) >= pockets.size() ||
            pockets[descriptor.pocket_index] == nullptr ) {
            return game_handle_error{
                "wrong_holder", "The requested container pocket does not exist"
            };
        }
        result.pocket = pockets[descriptor.pocket_index];
        bool direct_member = false;
        if( target != nullptr ) {
            for( item *candidate : result.pocket->all_items_top() ) {
                if( candidate == target ) {
                    direct_member = true;
                    break;
                }
            }
        }
        if( target != nullptr && !direct_member ) {
            return game_handle_error{
                "wrong_holder",
                "The container pocket does not contain the exact Item handle"
            };
        }
        return std::nullopt;
    }

    const native_handle_result<vehicle> resolved =
        descriptor.vehicle->resolve_vehicle(
            runtime_generation, world_generation );
    if( !resolved ) {
        return resolved.error;
    }
    result.vehicle = resolved.value;
    const native_handle_result<vehicle_part> resolved_part =
        descriptor.part->resolve_vehicle_part_for_vehicle(
            *descriptor.vehicle, runtime_generation, world_generation );
    if( !resolved_part ) {
        return resolved_part.error;
    }
    result.part = resolved_part.value;
    result.descriptor.part_index = result.vehicle->index_of_part(
                                       result.part, true );
    if( result.descriptor.part_index < 0 ) {
        return game_handle_error{
            "stale_vehicle_part",
            "The exact VehiclePart is no longer owned by this Vehicle"
        };
    }
    if( !result.part->info().has_flag( VPFLAG_CARGO ) ) {
        return game_handle_error{
            "wrong_holder", "The requested vehicle part is not cargo"
        };
    }
    if( target != nullptr ) {
        vehicle_stack stack = result.vehicle->get_items( *result.part );
        for( item &candidate : stack ) {
            if( &candidate == target ) {
                return std::nullopt;
            }
        }
        return game_handle_error{
            "wrong_holder",
            "The vehicle cargo part does not contain the exact Item handle"
        };
    }
    return std::nullopt;
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
