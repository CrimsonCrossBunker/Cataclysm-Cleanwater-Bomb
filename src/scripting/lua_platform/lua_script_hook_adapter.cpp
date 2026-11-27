#include "scripting/lua_platform/lua_script_hook_adapter.h"

#include <string>
#include <variant>
#include <vector>

#include "coordinates.h"
#include "lua_platform_hooks.h"

namespace cata::lua_platform
{

namespace
{

native_callback_id to_native_id( const ccb::protocol::entity_ref &ref )
{
    std::string kind_name = "unknown";
    switch( ref.kind() ) {
        case ccb::protocol::entity_kind::none:
            kind_name = "none";
            break;
        case ccb::protocol::entity_kind::character:
            kind_name = "character";
            break;
        case ccb::protocol::entity_kind::monster:
            kind_name = "monster";
            break;
        case ccb::protocol::entity_kind::vehicle:
            kind_name = "vehicle";
            break;
        case ccb::protocol::entity_kind::item_stack:
            kind_name = "item";
            break;
        case ccb::protocol::entity_kind::terrain:
            kind_name = "terrain";
            break;
        case ccb::protocol::entity_kind::furniture:
            kind_name = "furniture";
            break;
        case ccb::protocol::entity_kind::field:
            kind_name = "field";
            break;
        case ccb::protocol::entity_kind::trap:
            kind_name = "trap";
            break;
    }
    return native_callback_id{ std::move( kind_name ), std::to_string( ref.raw_id() ) };
}

native_callback_arguments to_native_arguments( const ccb::sim::HookArgs &args )
{
    native_callback_arguments out;
    out.reserve( args.entries.size() );
    for( const auto &entry : args.entries ) {
        native_callback_value converted = std::visit( []( const auto & val ) -> native_callback_value {
            using T = std::decay_t<decltype( val )>;
            if constexpr( std::is_same_v<T, ccb::protocol::entity_ref> ) {
                return native_callback_value( to_native_id( val ) );
            } else if constexpr( std::is_same_v<T, ccb::protocol::world_coord> ) {
                return native_callback_value( native_callback_point{
                    "abs_ms",
                    tripoint_rel_ms( val.x, val.y, val.z )
                } );
            } else {
                return native_callback_value( val );
            }
        }, entry.second );
        out.push_back( native_callback_argument{ entry.first, std::move( converted ) } );
    }
    return out;
}

ccb::sim::HookResult invoke_via_platform( const std::string_view hook_id,
        const ccb::sim::HookArgs &args )
{
    const native_hook_result res = dispatch_native_hook_result(
                                       hook_id, to_native_arguments( args ) );
    ccb::sim::HookResult out;
    out.allowed = res.allowed;
    out.results = res.results;
    return out;
}

} // namespace

bool LuaScriptHookAdapter::has_hook( const std::string_view hook_id ) const
{
    return has_native_hook( hook_id );
}

ccb::sim::HookResult LuaScriptHookAdapter::invoke_item_use(
    const std::string_view hook_id, const ccb::sim::HookArgs &args )
{
    return invoke_via_platform( hook_id, args );
}

ccb::sim::HookResult LuaScriptHookAdapter::invoke_mapgen_hook(
    const std::string_view hook_id, const ccb::sim::HookArgs &args )
{
    return invoke_via_platform( hook_id, args );
}

ccb::sim::HookResult LuaScriptHookAdapter::invoke_event_hook(
    const std::string_view hook_id, const ccb::sim::HookArgs &args )
{
    return invoke_via_platform( hook_id, args );
}

LuaScriptHookAdapter &shared_lua_script_hook_adapter() noexcept
{
    static LuaScriptHookAdapter adapter;
    return adapter;
}

void mount_lua_script_hook_registry() noexcept
{
    ccb::sim::mount_default_script_hook_registry( &shared_lua_script_hook_adapter() );
}

void unmount_lua_script_hook_registry() noexcept
{
    if( ccb::sim::default_script_hook_registry() == &shared_lua_script_hook_adapter() ) {
        ccb::sim::mount_default_script_hook_registry( nullptr );
    }
}

} // namespace cata::lua_platform
