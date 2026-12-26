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
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/npc/npc.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"

#include "scripting/lua_platform/handle/handle_internal.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "sim/world/opaque_sync.h"

namespace cata::lua_platform
{
namespace handle_detail
{
namespace
{

constexpr std::size_t initial_identity_state_prune_threshold = 64;

struct world_handle_identity_state {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<const item *, std::weak_ptr<item_handle_identity_state>> item_states;
    std::size_t item_lookups_until_prune = initial_identity_state_prune_threshold;
    std::unordered_map<const vehicle *, std::weak_ptr<vehicle_handle_identity_state>> vehicle_states;
    std::size_t vehicle_lookups_until_prune = initial_identity_state_prune_threshold;
    std::unordered_map<std::uint64_t, std::weak_ptr<camp_handle_identity_state>> camp_states;
    std::size_t camp_lookups_until_prune = initial_identity_state_prune_threshold;
};

world_handle_identity_state &worldless_handle_identities()
{
    static world_handle_identity_state fallback;
    return fallback;
}

std::shared_ptr<world_handle_identity_state> identity_state_owner_for(
    const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    return std::static_pointer_cast<world_handle_identity_state>(
               world->get_or_init_cache_slot( ccb::sim::WorldDomainSlot::lua_handle_identity,
    []() -> std::shared_ptr<void> {
        return std::make_shared<world_handle_identity_state>();
    } ) );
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
    const std::shared_ptr<world_handle_identity_state> world_owner =
        identity_state_owner_for( value.runtime_state().world );
    world_handle_identity_state &reg =
        world_owner ? *world_owner : worldless_handle_identities();
    ccb::sim::OpaqueLock lock( reg.mutex );
    prune_expired_identity_states( reg.item_states, reg.item_lookups_until_prune );
    std::weak_ptr<item_handle_identity_state> &stored = reg.item_states[&value];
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
    basecamp &value, const bool activate,
    const ccb::sim::WorldRuntime *const fallback_world )
{
    const std::uint64_t stable_id = value.platform_id();
    const std::shared_ptr<world_handle_identity_state> world_owner =
        identity_state_owner_for( value.world() != nullptr ? value.world() : fallback_world );
    world_handle_identity_state &reg =
        world_owner ? *world_owner : worldless_handle_identities();
    ccb::sim::OpaqueLock lock( reg.mutex );
    prune_expired_identity_states( reg.camp_states, reg.camp_lookups_until_prune );
    std::weak_ptr<camp_handle_identity_state> &stored = reg.camp_states[stable_id];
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
    const basecamp &value,
    const ccb::sim::WorldRuntime *const fallback_world )
{
    const std::uint64_t stable_id = value.platform_id();
    const std::shared_ptr<world_handle_identity_state> world_owner =
        identity_state_owner_for( value.world() != nullptr ? value.world() : fallback_world );
    world_handle_identity_state &reg =
        world_owner ? *world_owner : worldless_handle_identities();
    ccb::sim::OpaqueLock lock( reg.mutex );
    prune_expired_identity_states( reg.camp_states, reg.camp_lookups_until_prune );
    const auto found = reg.camp_states.find( stable_id );
    if( found == reg.camp_states.end() ) {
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
    const std::shared_ptr<world_handle_identity_state> world_owner =
        identity_state_owner_for( value.world() );
    world_handle_identity_state &reg =
        world_owner ? *world_owner : worldless_handle_identities();
    ccb::sim::OpaqueLock lock( reg.mutex );
    prune_expired_identity_states( reg.vehicle_states, reg.vehicle_lookups_until_prune );
    std::weak_ptr<vehicle_handle_identity_state> &stored = reg.vehicle_states[&value];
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
            const std::shared_ptr<const game_handle_runtime_owner> current_owner =
                runtime.owner_.lock();
            const bool allow_fatal =
                current_owner && current_owner->active_fatal_creature() == &value;
            result.npc_identity_ = allow_fatal
                                   ? owner->track_active( *npc_value, true )
                                   : owner->acquire( *npc_value );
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
    result.camp_identity_ = camp_identity_for( value, true, runtime.world_runtime() );
    result.camp_identity_generation_ = result.camp_identity_->generation;
    result.locator_.scope = "camp";
    result.locator_.stable_id = static_cast<std::int64_t>( value.platform_id() );
    const tripoint_abs_omt position = value.camp_omt_pos();
    result.locator_.x = position.x();
    result.locator_.y = position.y();
    result.locator_.z = position.z();
    return result;
}

game_handle game_handle::from_computer(
    computer &value, game_handle_locator locator,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    game_handle result;
    result.kind_ = game_handle_kind::computer;
    result.locator_ = std::move( locator );
    result.runtime_owner_ = runtime.owner_;
    result.runtime_generation_ = runtime.generation_;
    result.world_generation_ = world_generation;
    result.computer_ = value.get_safe_reference();
    result.locator_.scope = "computer";
    result.locator_.x = value.loc.x();
    result.locator_.y = value.loc.y();
    result.locator_.z = value.loc.z();
    return result;
}

native_handle_result<computer> game_handle::resolve_computer(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    if( kind_ != game_handle_kind::computer ) {
        return { nullptr, wrong_kind_error( game_handle_kind::computer, kind_ ) };
    }
    if( const std::optional<game_handle_error> error =
            validation_error( current_runtime, current_world_generation ) ) {
        return { nullptr, error };
    }
    computer *value = computer_.get();
    return value == nullptr ?
           native_handle_result<computer> { nullptr, destroyed_error( kind_ ) } :
           native_handle_result<computer> { value, std::nullopt };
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
    runtime_forget_character_recurring_cache( value );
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
