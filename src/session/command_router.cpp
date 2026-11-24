#include "session/command_router.h"

#include <type_traits>
#include <utility>
#include <variant>

namespace ccb::session
{

namespace
{

template <typename T>
struct is_map_cmd : std::false_type {};
template <>
struct is_map_cmd<protocol::move_rel_cmd> : std::true_type {};
template <>
struct is_map_cmd<protocol::interact_tile_cmd> : std::true_type {};

template <typename T>
struct is_item_cmd : std::false_type {};
template <>
struct is_item_cmd<protocol::pickup_items_cmd> : std::true_type {};
template <>
struct is_item_cmd<protocol::drop_item_cmd> : std::true_type {};
template <>
struct is_item_cmd<protocol::wear_item_cmd> : std::true_type {};
template <>
struct is_item_cmd<protocol::wield_item_cmd> : std::true_type {};
template <>
struct is_item_cmd<protocol::use_item_cmd> : std::true_type {};

template <typename T>
struct is_combat_cmd : std::false_type {};
template <>
struct is_combat_cmd<protocol::melee_attack_cmd> : std::true_type {};
template <>
struct is_combat_cmd<protocol::fire_weapon_cmd> : std::true_type {};
template <>
struct is_combat_cmd<protocol::throw_item_cmd> : std::true_type {};

} // namespace

dispatch_result dispatch_play( const protocol::play_command_envelope &cmd, router_deps &deps )
{
    return std::visit( [&]( const auto & payload ) -> dispatch_result {
        using payload_t = std::decay_t<decltype( payload )>;
        dispatch_result out;

        if constexpr( is_map_cmd<payload_t>::value )
        {
            sim::map_ops::tile_op_result res = sim::map_ops::execute_map_command( cmd, deps.map_ops );
            out.status = std::move( res.status );
            out.events = std::move( res.events );
        } else if constexpr( is_item_cmd<payload_t>::value )
        {
            sim::items::item_op_result res = sim::items::execute_item_command( cmd, deps.items, deps.prompts );
            out.status = std::move( res.status );
            out.events = std::move( res.events );
            out.prompt_id = res.prompt_id;
        } else if constexpr( is_combat_cmd<payload_t>::value )
        {
            sim::combat::combat_op_result res = sim::combat::execute_combat_command( cmd, deps.combat,
                deps.body );
            out.status = std::move( res.status );
            out.events = std::move( res.events );
        } else if constexpr( std::is_same_v<payload_t, protocol::craft_recipe_cmd> )
        {
            sim::crafting::craft_op_result res = sim::crafting::execute_craft_command( cmd, deps.crafting );
            out.status = std::move( res.status );
            out.events = std::move( res.events );
            out.crafting_view = std::move( res.view );
        } else if constexpr( std::is_same_v<payload_t, protocol::dialogue_select_cmd> )
        {
            sim::creatures::dialogue_op_result res = sim::creatures::execute_dialogue_command( cmd,
                deps.dialogue );
            out.status = std::move( res.status );
            out.dialogue_view = std::move( res.view );
        } else
        {
            out.status = core::status::failure( core::status_code::unsupported,
                                                "Unsupported play command payload" );
        }
        return out;
    }, cmd.payload );
}

} // namespace ccb::session
