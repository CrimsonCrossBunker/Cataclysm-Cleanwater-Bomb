#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/items/items_internal.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

item_page_options read_item_page_options(
    const sol::optional<sol::table> &requested )
{
    item_page_options result;
    if( !requested ) {
        return result;
    }
    constexpr std::string_view api_name = "services.items.page";
    for( const auto &field : *requested ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " option keys must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key == "page_size" ) {
            const std::int64_t value = integer_option(
                                           field.second, key,
                                           std::string( api_name ) );
            if( value <= 0 ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " page_size must be positive" );
            }
            result.page_size = static_cast<int>( std::min<std::int64_t>(
                    value, maximum_item_page_size ) );
        } else if( key == "max_depth" ) {
            const std::int64_t value = integer_option(
                                           field.second, key,
                                           std::string( api_name ) );
            if( value < 0 ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " max_depth cannot be negative" );
            }
            result.max_depth = static_cast<int>( std::min<std::int64_t>(
                    value, maximum_item_page_depth ) );
        } else if( key == "recursive" ) {
            result.recursive = boolean_option(
                                   field.second, key,
                                   std::string( api_name ) );
        } else {
            throw std::invalid_argument(
                std::string( api_name ) + " received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

std::optional<game_handle_error> build_item_query_root(
    const item_holder_descriptor &descriptor,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    item_query_root &result )
{
    resolved_item_holder resolved;
    if( const std::optional<game_handle_error> error = resolve_item_holder(
                descriptor, runtime_generation, world_generation,
                nullptr, resolved ) ) {
        return error;
    }
    result = {};
    result.holder = std::move( resolved );

    if( descriptor.kind == item_holder_kind::character ) {
        Character &character = *result.holder.character;
        if( descriptor.slot == "wielded" ) {
            if( item_location location = character.get_wielded_item() ) {
                if( location->is_null() ) {
                    return std::nullopt;
                }
                result.roots.push_back( location.get_item() );
            }
        } else if( descriptor.slot == "worn" ) {
            for( item_location location : character.inventory_state().worn.top_items_loc( character ) ) {
                if( location && !location->is_null() ) {
                    result.roots.push_back( location.get_item() );
                }
            }
        } else {
            for( std::list<item> *stack : character.inventory_state().inv->slice() ) {
                if( stack == nullptr ) {
                    return game_handle_error{
                        "traversal_invalid",
                        "Character inventory returned a null item stack"
                    };
                }
                for( item &entry : *stack ) {
                    if( entry.is_null() ) {
                        return game_handle_error{
                            "traversal_invalid",
                            "Character inventory returned a null Item"
                        };
                    }
                    result.roots.push_back( &entry );
                }
            }
        }
    } else if( descriptor.kind == item_holder_kind::map_tile ) {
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
        const tripoint_bub_ms local = here.get_bub(
                                          descriptor.tile->native_position() );
        map_stack stack = here.i_at( local );
        for( item &entry : stack ) {
            if( entry.is_null() ) {
                return game_handle_error{
                    "traversal_invalid", "Map tile returned a null Item"
                };
            }
            result.roots.push_back( &entry );
        }
    } else if( descriptor.kind == item_holder_kind::container_pocket ) {
        for( item *entry : result.holder.pocket->all_items_top() ) {
            if( entry == nullptr || entry->is_null() ) {
                return game_handle_error{
                    "traversal_invalid", "Container pocket returned a null Item"
                };
            }
            result.roots.push_back( entry );
        }
    } else {
        vehicle_stack stack = result.holder.vehicle->get_items( *result.holder.part );
        for( item &entry : stack ) {
            if( entry.is_null() ) {
                return game_handle_error{
                    "traversal_invalid", "Vehicle cargo returned a null Item"
                };
            }
            result.roots.push_back( &entry );
        }
    }
    return std::nullopt;
}

bool query_path_contains_item(
    const item_query_root &root, const std::vector<int> &path,
    const item *wanted )
{
    if( path.empty() ) {
        return false;
    }
    for( std::size_t length = 1; length <= path.size(); length += 2 ) {
        item_query_entry entry;
        bool invalid = false;
        const std::vector<int> prefix( path.begin(), path.begin() + length );
        if( !resolve_query_path( root, prefix, entry, invalid ) ) {
            return false;
        }
        if( entry.value == wanted ) {
            return true;
        }
    }
    return false;
}

bool query_path_contains_pocket(
    const item_query_root &root, const std::vector<int> &path,
    const item_pocket *wanted )
{
    if( wanted == nullptr || path.size() < 3 ) {
        return false;
    }
    for( std::size_t index = 1; index + 1 < path.size(); index += 2 ) {
        item_query_entry parent;
        bool invalid = false;
        const std::vector<int> parent_path( path.begin(), path.begin() + index );
        if( !resolve_query_path( root, parent_path, parent, invalid ) ) {
            return false;
        }
        const std::vector<item_pocket *> pockets =
            parent.value->get_contents().get_pockets(
        []( const item_pocket & ) {
            return true;
        } );
        const int pocket_index = path[index];
        if( pocket_index < 0 ||
            static_cast<std::size_t>( pocket_index ) >= pockets.size() ||
            pockets[pocket_index] == nullptr ) {
            return false;
        }
        if( pockets[pocket_index] == wanted ) {
            return true;
        }
    }
    return false;
}

bool resolve_query_path(
    const item_query_root &root, const std::vector<int> &path,
    item_query_entry &result, bool &invalid )
{
    invalid = false;
    result = {};
    if( path.empty() || path.front() < 0 ||
        static_cast<std::size_t>( path.front() ) >= root.roots.size() ) {
        return false;
    }
    item *current = root.roots[path.front()];
    if( current == nullptr || current->is_null() ) {
        invalid = true;
        return false;
    }
    result.value = current;
    result.depth = 0;
    result.path = path;
    for( std::size_t index = 1; index + 1 < path.size(); index += 2 ) {
        const int pocket_index = path[index];
        const int child_index = path[index + 1];
        const std::vector<item_pocket *> pockets =
            current->get_contents().get_pockets(
        []( const item_pocket & ) {
            return true;
        } );
        if( pocket_index < 0 ||
            static_cast<std::size_t>( pocket_index ) >= pockets.size() ||
            pockets[pocket_index] == nullptr || child_index < 0 ) {
            invalid = true;
            return false;
        }
        std::vector<item *> children;
        for( item *child : pockets[pocket_index]->all_items_top() ) {
            if( child == nullptr || child->is_null() ) {
                invalid = true;
                return false;
            }
            children.push_back( child );
        }
        if( static_cast<std::size_t>( child_index ) >= children.size() ||
            children[child_index] == nullptr || children[child_index]->is_null() ) {
            invalid = true;
            return false;
        }
        result.parent = current;
        result.pocket_index = pocket_index;
        current = children[child_index];
        result.value = current;
        ++result.depth;
    }
    return true;
}

bool first_query_child_path(
    const item_query_root &root, const std::vector<int> &path,
    const item_page_options &options, std::vector<int> &child_path,
    bool &depth_limited, std::string &diagnostic )
{
    item_query_entry current;
    bool invalid = false;
    if( !resolve_query_path( root, path, current, invalid ) ) {
        diagnostic = invalid ? "invalid_pocket" : "complete";
        return false;
    }
    if( !options.recursive ) {
        return false;
    }
    if( current.depth >= options.max_depth ) {
        bool has_children = false;
        const std::vector<item_pocket *> pockets =
            current.value->get_contents().get_pockets(
        []( const item_pocket & ) {
            return true;
        } );
        for( const item_pocket *pocket : pockets ) {
            if( pocket == nullptr ) {
                diagnostic = "invalid_pocket";
                return false;
            }
            for( const item *child : pocket->all_items_top() ) {
                if( child == nullptr || child->is_null() ) {
                    diagnostic = "invalid_pocket";
                    return false;
                }
                has_children = true;
            }
        }
        if( has_children ) {
            depth_limited = true;
        }
        return false;
    }

    const std::vector<item_pocket *> pockets =
        current.value->get_contents().get_pockets(
    []( const item_pocket & ) {
        return true;
    } );
    for( std::size_t pocket_index = 0; pocket_index < pockets.size(); ++pocket_index ) {
        if( pockets[pocket_index] == nullptr ) {
            diagnostic = "invalid_pocket";
            return false;
        }
        std::size_t child_index = 0;
        for( item *child : pockets[pocket_index]->all_items_top() ) {
            if( child == nullptr || child->is_null() ) {
                diagnostic = "invalid_pocket";
                return false;
            }
            child_path = path;
            child_path.push_back( static_cast<int>( pocket_index ) );
            child_path.push_back( static_cast<int>( child_index ) );
            if( query_path_contains_item( root, path, child ) ) {
                diagnostic = "cycle";
                return false;
            }
            if( query_path_contains_pocket(
                    root, path, pockets[pocket_index] ) ) {
                diagnostic = "cycle";
                return false;
            }
            return true;
        }
    }
    return false;
}

bool next_query_path(
    const item_query_root &root, const std::vector<int> &current_path,
    const item_page_options &options, std::vector<int> &next_path,
    bool &depth_limited, std::string &diagnostic )
{
    if( first_query_child_path( root, current_path, options, next_path,
                                depth_limited, diagnostic ) ) {
        return true;
    }
    if( diagnostic == "cycle" || diagnostic == "invalid_pocket" ) {
        return false;
    }

    std::vector<int> candidate = current_path;
    while( true ) {
        if( candidate.size() == 1 ) {
            const int next_root = candidate.front() + 1;
            if( next_root < 0 ||
                static_cast<std::size_t>( next_root ) >= root.roots.size() ) {
                return false;
            }
            next_path = { next_root };
            return true;
        }
        const int pocket_index = candidate[candidate.size() - 2];
        const int child_index = candidate.back();
        const std::vector<int> parent_path(
            candidate.begin(), candidate.end() - 2 );
        item_query_entry parent;
        bool invalid = false;
        if( !resolve_query_path( root, parent_path, parent, invalid ) ) {
            diagnostic = invalid ? "invalid_pocket" : "complete";
            return false;
        }
        const std::vector<item_pocket *> pockets =
            parent.value->get_contents().get_pockets(
        []( const item_pocket & ) {
            return true;
        } );
        if( pocket_index < 0 ||
            static_cast<std::size_t>( pocket_index ) >= pockets.size() ||
            pockets[pocket_index] == nullptr ) {
            diagnostic = "invalid_pocket";
            return false;
        }
        std::size_t sibling_index = static_cast<std::size_t>( child_index ) + 1;
        for( item *sibling : pockets[pocket_index]->all_items_top() ) {
            if( sibling_index == 0 ) {
                if( sibling == nullptr || sibling->is_null() ) {
                    diagnostic = "invalid_pocket";
                    return false;
                }
                next_path = parent_path;
                next_path.push_back( pocket_index );
                next_path.push_back( child_index + 1 );
                if( query_path_contains_item( root, parent_path, sibling ) ) {
                    diagnostic = "cycle";
                    return false;
                }
                return true;
            }
            --sibling_index;
        }
        for( std::size_t next_pocket = static_cast<std::size_t>( pocket_index ) + 1;
             next_pocket < pockets.size(); ++next_pocket ) {
            if( pockets[next_pocket] == nullptr ) {
                diagnostic = "invalid_pocket";
                return false;
            }
            const std::list<item *> children = pockets[next_pocket]->all_items_top();
            if( children.empty() ) {
                continue;
            }
            item *first = children.front();
            if( first == nullptr || first->is_null() ) {
                diagnostic = "invalid_pocket";
                return false;
            }
            next_path = parent_path;
            next_path.push_back( static_cast<int>( next_pocket ) );
            next_path.push_back( 0 );
            if( query_path_contains_item( root, parent_path, first ) ) {
                diagnostic = "cycle";
                return false;
            }
            if( query_path_contains_pocket(
                    root, parent_path, pockets[next_pocket] ) ) {
                diagnostic = "cycle";
                return false;
            }
            return true;
        }
        candidate = parent_path;
    }
}

game_handle make_query_item_handle(
    const item_query_root &root, const item_query_entry &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    game_handle_locator locator;
    switch( root.holder.descriptor.kind ) {
        case item_holder_kind::character: {
            locator.scope = entry.depth == 0 ?
                            "character_" + root.holder.descriptor.slot :
                            "character_contained";
            const tripoint_abs_ms position = root.holder.character->pos_abs();
            locator.x = position.x();
            locator.y = position.y();
            locator.z = position.z();
            break;
        }
        case item_holder_kind::map_tile: {
            locator = map_item_locator( *root.holder.descriptor.tile );
            break;
        }
        case item_holder_kind::container_pocket:
            locator.scope = "container_pocket";
            locator.path.push_back( root.holder.descriptor.pocket_index );
            locator.x = root.holder.descriptor.container->locator().x;
            locator.y = root.holder.descriptor.container->locator().y;
            locator.z = root.holder.descriptor.container->locator().z;
            break;
        case item_holder_kind::vehicle_cargo: {
            locator.scope = "vehicle_cargo";
            locator.path.push_back( root.holder.descriptor.part_index );
            const tripoint_abs_ms position = root.holder.vehicle->pos_abs();
            locator.x = position.x();
            locator.y = position.y();
            locator.z = position.z();
            break;
        }
    }
    locator.path.insert( locator.path.end(), entry.path.begin(), entry.path.end() );
    locator.stable_id = entry.value->uid().get_value();
    return game_handle::from_item(
               *entry.value, std::move( locator ),
               runtime_generation, world_generation );
}

item_holder_descriptor query_entry_holder(
    const item_query_root &root, const item_query_entry &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( entry.depth == 0 ) {
        return root.holder.descriptor;
    }
    item_holder_descriptor result;
    result.kind = item_holder_kind::container_pocket;
    const std::vector<int> parent_path(
        entry.path.begin(), entry.path.end() - 2 );
    item_query_entry parent_entry;
    parent_entry.value = entry.parent;
    parent_entry.path = parent_path;
    parent_entry.depth = entry.depth - 1;
    result.container = make_query_item_handle(
                           root, parent_entry,
                           runtime_generation, world_generation );
    result.pocket_index = entry.pocket_index;
    return result;
}

sol::table item_query_entry_to_lua(
    sol::state_view lua, const item_query_root &root,
    const item_query_entry &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table result = lua.create_table();
    result["handle"] = make_query_item_handle(
                           root, entry, runtime_generation, world_generation );
    result["snapshot"] = snapshot_item(
                             lua, *entry.value, default_item_relation_limit,
                             runtime_generation.world_runtime() );
    result["holder"] = item_holder_to_lua(
                           lua, query_entry_holder(
                               root, entry, runtime_generation,
                               world_generation ) );
    result["depth"] = entry.depth;
    result["uid"] = entry.value->uid().get_value();
    if( entry.parent != nullptr ) {
        result["parent_uid"] = entry.parent->uid().get_value();
    }
    return result;
}

bool same_item_page_options(
    const item_page_options &lhs, const item_page_options &rhs )
{
    return lhs.page_size == rhs.page_size &&
           lhs.max_depth == rhs.max_depth &&
           lhs.recursive == rhs.recursive;
}

bool same_query_holder_descriptor(
    const item_holder_descriptor &lhs,
    const item_holder_descriptor &rhs )
{
    if( lhs.kind != rhs.kind || lhs.slot != rhs.slot ||
        lhs.pocket_index != rhs.pocket_index ) {
        return false;
    }
    if( lhs.tile.has_value() != rhs.tile.has_value() ) {
        return false;
    }
    if( lhs.tile && !( *lhs.tile == *rhs.tile ) ) {
        return false;
    }
    const auto same_handle = []( const std::optional<game_handle> &left,
    const std::optional<game_handle> &right ) {
        if( left.has_value() != right.has_value() ) {
            return false;
        }
        if( !left ) {
            return true;
        }
        return left->kind() == right->kind() &&
               left->runtime_generation() == right->runtime_generation() &&
               left->world_generation() == right->world_generation() &&
               left->locator().scope == right->locator().scope &&
               left->locator().stable_id == right->locator().stable_id &&
               left->locator().x == right->locator().x &&
               left->locator().y == right->locator().y &&
               left->locator().z == right->locator().z &&
               left->locator().path == right->locator().path &&
               left->locator().owner_generation ==
               right->locator().owner_generation;
    };
    return same_handle( lhs.character, rhs.character ) &&
           same_handle( lhs.container, rhs.container ) &&
           same_handle( lhs.vehicle, rhs.vehicle ) &&
           same_handle( lhs.part, rhs.part );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
