#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_handle.h"

#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_uid.h"
#include "domains/creatures/monster_uid.h"
#include "domains/systems/safe_reference.h"
#include "domains/vehicles/vehicle_uid.h"
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "domains/camp/basecamp.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"

#include "scripting/lua_platform/handle/handle_internal.h"
#include "sim/world/opaque_sync.h"

namespace cata::lua_platform
{
namespace handle_detail
{
namespace
{

constexpr std::size_t initial_identity_state_prune_threshold = 64;

struct camp_identity_key_hash {
    std::size_t operator()( const std::pair<const ccb::sim::WorldRuntime *, std::uint64_t> &key ) const noexcept {
        const std::size_t h1 = std::hash<const ccb::sim::WorldRuntime *>{}( key.first );
        const std::size_t h2 = std::hash<std::uint64_t>{}( key.second );
        return h1 ^ ( h2 + 0x9e3779b9U + ( h1 << 6 ) + ( h1 >> 2 ) );
    }
};

struct item_identity_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<const item *, std::weak_ptr<item_handle_identity_state>> states;
    std::size_t lookups_until_prune = initial_identity_state_prune_threshold;
};

struct vehicle_identity_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<const vehicle *, std::weak_ptr<vehicle_handle_identity_state>> states;
    std::size_t lookups_until_prune = initial_identity_state_prune_threshold;
};

struct camp_identity_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<std::pair<const ccb::sim::WorldRuntime *, std::uint64_t>,
                       std::weak_ptr<camp_handle_identity_state>, camp_identity_key_hash> states;
    std::size_t lookups_until_prune = initial_identity_state_prune_threshold;
};

item_identity_registry &item_identities()
{
    static item_identity_registry *const instance = new item_identity_registry();
    return *instance;
}

vehicle_identity_registry &vehicle_identities()
{
    static vehicle_identity_registry *const instance = new vehicle_identity_registry();
    return *instance;
}

camp_identity_registry &camp_identities()
{
    static camp_identity_registry *const instance = new camp_identity_registry();
    return *instance;
}

template<typename States>
void prune_expired_identity_states( States &states, std::size_t &lookups_until_prune )
{
    if( lookups_until_prune > 0 ) {
        --lookups_until_prune;
    }
    if( lookups_until_prune != 0 ) {
        return;
    }

    for( auto it = states.begin(); it != states.end(); ) {
        if( it->second.expired() ) {
            it = states.erase( it );
        } else {
            ++it;
        }
    }

    lookups_until_prune = states.size() < initial_identity_state_prune_threshold ?
                          initial_identity_state_prune_threshold : states.size();
}
} // namespace

std::shared_ptr<item_handle_identity_state> item_identity_for( item &value )
{
    ccb::sim::OpaqueLock lock( item_identities().mutex );
    prune_expired_identity_states( item_identities().states, item_identities().lookups_until_prune );
    std::weak_ptr<item_handle_identity_state> &stored =
        item_identities().states[&value];
    if( std::shared_ptr<item_handle_identity_state> identity = stored.lock() ) {
        if( identity->reference.get() == &value ) {
            return identity;
        }
    }
    std::shared_ptr<item_handle_identity_state> identity =
        std::make_shared<item_handle_identity_state>();
    identity->reference = value.get_safe_reference();
    stored = identity;
    return identity;
}

std::shared_ptr<camp_handle_identity_state> camp_identity_for(
    basecamp &value, const bool activate )
{
    const std::uint64_t stable_id = value.platform_id();
    const std::pair<const ccb::sim::WorldRuntime *, std::uint64_t> key{
        value.world(), stable_id
    };
    ccb::sim::OpaqueLock lock( camp_identities().mutex );
    prune_expired_identity_states( camp_identities().states, camp_identities().lookups_until_prune );
    std::weak_ptr<camp_handle_identity_state> &stored =
        camp_identities().states[key];
    if( std::shared_ptr<camp_handle_identity_state> identity = stored.lock() ) {
        if( identity->reference.get() == &value ) {
            if( activate && !identity->active ) {
                ++identity->generation;
                identity->active = true;
            }
            return identity;
        }
        ++identity->generation;
        identity->stable_id = stable_id;
        identity->reference = value.get_safe_reference();
        identity->active = activate;
        return identity;
    }
    std::shared_ptr<camp_handle_identity_state> identity =
        std::make_shared<camp_handle_identity_state>();
    identity->stable_id = stable_id;
    identity->reference = value.get_safe_reference();
    identity->active = activate;
    stored = identity;
    return identity;
}

std::shared_ptr<camp_handle_identity_state> camp_identity_for_retirement(
    const basecamp &value )
{
    const std::pair<const ccb::sim::WorldRuntime *, std::uint64_t> key{
        value.world(), value.platform_id()
    };
    ccb::sim::OpaqueLock lock( camp_identities().mutex );
    prune_expired_identity_states( camp_identities().states, camp_identities().lookups_until_prune );
    const auto found = camp_identities().states.find( key );
    if( found == camp_identities().states.end() ) {
        return nullptr;
    }
    const std::shared_ptr<camp_handle_identity_state> identity =
        found->second.lock();
    if( !identity || identity->reference.get() != &value ) {
        return nullptr;
    }
    return identity;
}

game_handle_error stale_npc_identity_error()
{
    return {
        "stale_identity",
        "The GameHandle no longer identifies the same live NPC instance"
    };
}

game_handle_error stale_camp_identity_error()
{
    return {
        "stale_camp",
        "The GameHandle no longer identifies the same live camp instance"
    };
}

std::shared_ptr<vehicle_handle_identity_state> vehicle_identity_for( vehicle &value )
{
    ccb::sim::OpaqueLock lock( vehicle_identities().mutex );
    prune_expired_identity_states(
        vehicle_identities().states, vehicle_identities().lookups_until_prune );
    std::weak_ptr<vehicle_handle_identity_state> &stored =
        vehicle_identities().states[&value];
    if( std::shared_ptr<vehicle_handle_identity_state> identity = stored.lock() ) {
        if( identity->reference.get() == &value ) {
            return identity;
        }
    }
    std::shared_ptr<vehicle_handle_identity_state> identity =
        std::make_shared<vehicle_handle_identity_state>();
    identity->reference = value.get_safe_reference();
    stored = identity;
    return identity;
}

game_handle_error wrong_kind_error( const game_handle_kind expected,
                                    const game_handle_kind actual )
{
    return {
        "wrong_kind",
        "GameHandle kind '" + std::string( game_handle_kind_name( actual ) ) +
        "' cannot be used as '" + std::string( game_handle_kind_name( expected ) ) + "'"
    };
}

game_handle_error destroyed_error( const game_handle_kind kind )
{
    return {
        "destroyed",
        "The native " + std::string( game_handle_kind_name( kind ) ) +
        " referenced by this GameHandle no longer exists"
    };
}

game_handle_error dead_error( const game_handle_kind kind )
{
    return {
        "dead",
        "The native " + std::string( game_handle_kind_name( kind ) ) +
        " referenced by this GameHandle is dead"
    };
}

game_handle_error replaced_item_error()
{
    return {
        "stale_item",
        "The item referenced by this GameHandle was transformed or replaced"
    };
}

game_handle_error stale_vehicle_error()
{
    return {
        "stale_vehicle",
        "The Vehicle referenced by this GameHandle was replaced or retired"
    };
}

game_handle_error stale_vehicle_part_error()
{
    return {
        "stale_vehicle_part",
        "The VehiclePart referenced by this GameHandle was removed or replaced"
    };
}

} // namespace handle_detail

using namespace handle_detail;

game_handle game_handle::from_creature(
    Creature &value, game_handle_locator locator,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    if( value.world() == nullptr && runtime.world_runtime() != nullptr ) {
        value.bind_world( runtime.world_runtime() );
    }
    game_handle result;
    result.kind_ = game_handle_kind::creature;
    result.locator_ = std::move( locator );
    result.runtime_owner_ = runtime.owner_;
    result.runtime_generation_ = runtime.generation_;
    result.world_generation_ = world_generation;
    result.creature_ = value.get_safe_reference();
    if( npc *npc_value = value.as_npc();
        npc_value != nullptr && npc_value->getID().is_valid() ) {
        auto *owner = ( npc_value->world() != nullptr && npc_value->world()->npc_lifetimes() != nullptr )
                      ? npc_value->world()->npc_lifetimes()
                      : ( runtime.world_runtime() != nullptr &&
                          runtime.world_runtime()->npc_lifetimes() != nullptr )
                      ? runtime.world_runtime()->npc_lifetimes()
                      : nullptr;
        if( owner != nullptr ) {
            result.npc_identity_ = owner->acquire( *npc_value );
        }
        result.npc_stable_id_ = npc_value->getID().get_value();
        result.locator_.stable_id = *result.npc_stable_id_;
    } else if( value.script_actor_kind() == "avatar" ) {
        result.avatar_stable_id_ = value.character_stable_id().value_or( -1 );
        result.locator_.stable_id = *result.avatar_stable_id_;
    } else if( const std::optional<uint64_t> mon_uid = value.ensure_monster_uid() ) {
        result.monster_uid_ = static_cast<std::int64_t>( *mon_uid );
        result.locator_.stable_id = *result.monster_uid_;
    }
    return result;
}

game_handle game_handle::from_item(
    item &value, game_handle_locator locator,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    if( value.runtime_state().world == nullptr && runtime.world_runtime() != nullptr ) {
        ccb::domains::items::bind_item_world( value, runtime.world_runtime() );
    }
    game_handle result;
    result.kind_ = game_handle_kind::item;
    result.locator_ = std::move( locator );
    result.runtime_owner_ = runtime.owner_;
    result.runtime_generation_ = runtime.generation_;
    result.world_generation_ = world_generation;
    result.item_ = value.get_safe_reference();
    result.item_identity_ = item_identity_for( value );
    result.item_identity_generation_ = result.item_identity_->generation;
    result.locator_.stable_id = value.uid().get_value();
    result.item_uid_ = value.uid().get_value();
    result.item_type_id_ = value.typeId().str();
    return result;
}

game_handle game_handle::from_vehicle(
    vehicle &value, game_handle_locator locator,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    if( value.world() == nullptr && runtime.world_runtime() != nullptr ) {
        value.bind_world( runtime.world_runtime() );
    }
    game_handle result;
    result.kind_ = game_handle_kind::vehicle;
    result.locator_ = std::move( locator );
    result.runtime_owner_ = runtime.owner_;
    result.runtime_generation_ = runtime.generation_;
    result.world_generation_ = world_generation;
    result.vehicle_ = value.get_safe_reference();
    result.vehicle_uid_ = value.uid().get_value();
    result.vehicle_identity_ = vehicle_identity_for( value );
    result.vehicle_identity_generation_ = result.vehicle_identity_->generation;
    result.locator_.stable_id = *result.vehicle_uid_;
    return result;
}

game_handle game_handle::from_vehicle_part(
    vehicle_part &value, vehicle &owner, game_handle_locator locator,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    if( owner.world() == nullptr && runtime.world_runtime() != nullptr ) {
        owner.bind_world( runtime.world_runtime() );
    }
    const std::int64_t part_uid = value.get_base().uid().get_value();
    if( part_uid <= 0 || value.removed || value.is_fake ||
        owner.index_of_part( &value, true ) < 0 ) {
        return game_handle();
    }
    game_handle result;
    result.kind_ = game_handle_kind::vehicle_part;
    result.locator_ = std::move( locator );
    result.runtime_owner_ = runtime.owner_;
    result.runtime_generation_ = runtime.generation_;
    result.world_generation_ = world_generation;
    result.vehicle_ = owner.get_safe_reference();
    result.vehicle_uid_ = owner.uid().get_value();
    result.vehicle_identity_ = vehicle_identity_for( owner );
    result.vehicle_identity_generation_ = result.vehicle_identity_->generation;
    result.vehicle_part_uid_ = part_uid;
    result.locator_.stable_id = *result.vehicle_part_uid_;
    return result;
}

game_handle game_handle::from_camp(
    basecamp &value, game_handle_locator locator,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    game_handle result;
    result.kind_ = game_handle_kind::camp;
    result.locator_ = std::move( locator );
    result.runtime_owner_ = runtime.owner_;
    result.runtime_generation_ = runtime.generation_;
    result.world_generation_ = world_generation;
    result.camp_ = value.get_safe_reference();
    result.camp_identity_ = camp_identity_for( value, true );
    result.camp_identity_generation_ = result.camp_identity_->generation;
    result.locator_.scope = "camp";
    result.locator_.stable_id = static_cast<std::int64_t>( value.platform_id() );
    const tripoint_abs_omt position = value.camp_omt_pos();
    result.locator_.x = position.x();
    result.locator_.y = position.y();
    result.locator_.z = position.z();
    return result;
}

void retire_item_handle_identity( item &value )
{
    const std::shared_ptr<item_handle_identity_state> identity =
        item_identity_for( value );
    ++identity->generation;
}

void register_npc_handle_identity( npc &value )
{
    activate_npc_lifetime( value );
}

void retire_npc_handle_identity( npc &value )
{
    retire_npc_lifetime( value );
}

void register_camp_handle_identity( basecamp &value )
{
    if( !value.is_valid() || value.platform_id() == 0 ) {
        return;
    }
    camp_identity_for( value, true );
}

void retire_camp_handle_identity( const basecamp &value )
{
    const std::shared_ptr<camp_handle_identity_state> identity =
        camp_identity_for_retirement( value );
    if( identity && identity->active ) {
        ++identity->generation;
        identity->active = false;
    }
}

void retire_vehicle_handle_identity( vehicle &value )
{
    const std::shared_ptr<vehicle_handle_identity_state> identity =
        vehicle_identity_for( value );
    ++identity->generation;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
