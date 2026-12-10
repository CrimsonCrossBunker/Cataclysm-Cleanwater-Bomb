#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_HANDLE_HANDLE_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_HANDLE_HANDLE_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <memory> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export

class basecamp;
class item;
class vehicle;

namespace cata::lua_platform
{
#if CATA_ENABLE_LUA_PLATFORM
struct item_handle_identity_state {
    // Zero is reserved for handles that do not carry a generation-safe Item
    // identity.  A newly registered live Item therefore starts at generation
    // one, and every retirement advances it from there.
    std::size_t generation = 1;
    // The address-keyed registry must not reconnect a new native object to
    // an identity retained by a stale GameHandle after address reuse.
    safe_reference<item> reference;
};

struct camp_handle_identity_state {
    std::uint64_t stable_id = 0;
    std::size_t generation = 0;
    bool active = false;
    safe_reference<basecamp> reference;
};

struct vehicle_handle_identity_state {
    std::size_t generation = 0;
    // Vehicle addresses can be reused after unload/destroy.  Keep the native
    // lifetime token alongside the address-keyed registry entry.
    safe_reference<vehicle> reference;
};

namespace handle_detail
{
std::shared_ptr<item_handle_identity_state> item_identity_for( item &value );
std::shared_ptr<camp_handle_identity_state> camp_identity_for(
    basecamp &value, bool create,
    const ccb::sim::WorldRuntime *fallback_world = nullptr );
std::shared_ptr<camp_handle_identity_state> camp_identity_for_retirement(
    const basecamp &value,
    const ccb::sim::WorldRuntime *fallback_world = nullptr );
std::shared_ptr<vehicle_handle_identity_state> vehicle_identity_for( vehicle &value );
game_handle_error stale_npc_identity_error();
game_handle_error stale_camp_identity_error();
game_handle_error wrong_kind_error( game_handle_kind expected, game_handle_kind actual );
game_handle_error destroyed_error( game_handle_kind kind );
game_handle_error dead_error( game_handle_kind kind );
game_handle_error replaced_item_error();
game_handle_error stale_vehicle_error();
game_handle_error stale_vehicle_part_error();
} // namespace handle_detail
#endif
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_HANDLE_HANDLE_INTERNAL_H
