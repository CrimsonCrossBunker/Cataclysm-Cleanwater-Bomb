#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_handle.h"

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
#include "domains/creatures/monster.h"
#include "domains/vehicles/vehicle.h"

#include "scripting/lua_platform/handle/handle_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

namespace cata::lua_platform
{
using namespace handle_detail;

namespace
{
sol::table locator_to_lua( sol::state_view lua, const game_handle_locator &locator )
{
    sol::table result = lua.create_table();
    result["scope"] = locator.scope;
    result["stable_id"] = locator.stable_id;
    sol::table position = lua.create_table();
    position["x"] = locator.x;
    position["y"] = locator.y;
    position["z"] = locator.z;
    result["owner_generation"] = locator.owner_generation;
    result["position"] = std::move( position );
    sol::table path = lua.create_table();
    for( std::size_t index = 0; index < locator.path.size(); ++index ) {
        path[index + 1] = locator.path[index];
    }
    result["path"] = std::move( path );
    return result;
}

sol::table handle_value_to_lua( sol::state_view lua, const game_handle &handle )
{
    sol::table result = lua.create_table();
    result["kind"] = handle.kind_name();
    result["subtype"] = handle.subtype_name();
    result["identity_generation"] = handle.identity_generation();
    result["locator"] = locator_to_lua( lua, handle.locator() );
    return result;
}

} // namespace

game_handle_runtime_owner_ptr make_game_handle_runtime_owner( ccb::sim::WorldRuntime *const world )
{
    auto owner = std::make_shared<game_handle_runtime_owner>();
    owner->set_world_runtime( world );
    return owner;
}

bool game_handle_runtime_owner::is_active() const noexcept
{
    return active_.load( std::memory_order_acquire );
}

void game_handle_runtime_owner::retire() const noexcept
{
    active_.store( false, std::memory_order_release );
}

void game_handle_runtime_owner::set_world_runtime( ccb::sim::WorldRuntime *world ) const noexcept
{
    world_runtime_.store( world, std::memory_order_release );
}

ccb::sim::WorldRuntime *game_handle_runtime_owner::world_runtime() const noexcept
{
    return world_runtime_.load( std::memory_order_acquire );
}

void game_handle_runtime_owner::set_active_npc_service_dialogue( const void *scope ) const noexcept
{
    active_npc_service_dialogue_.store( scope, std::memory_order_release );
}

const void *game_handle_runtime_owner::active_npc_service_dialogue() const noexcept
{
    return active_npc_service_dialogue_.load( std::memory_order_acquire );
}

void game_handle_runtime_owner::set_active_fatal_creature( const Creature *creature ) const noexcept
{
    active_fatal_creature_.store( creature, std::memory_order_release );
}

const Creature *game_handle_runtime_owner::active_fatal_creature() const noexcept
{
    return active_fatal_creature_.load( std::memory_order_acquire );
}

game_handle_runtime::game_handle_runtime(
    const game_handle_runtime_owner_ptr &owner,
    const std::size_t generation ) : owner_( owner ), generation_( generation )
{
}

std::size_t game_handle_runtime::generation() const noexcept
{
    return generation_;
}

bool game_handle_runtime::has_live_owner() const noexcept
{
    const std::shared_ptr<const game_handle_runtime_owner> owner = owner_.lock();
    return owner != nullptr && owner->is_active();
}

ccb::sim::WorldRuntime *game_handle_runtime::world_runtime() const noexcept
{
    const std::shared_ptr<const game_handle_runtime_owner> owner = owner_.lock();
    return ( owner != nullptr && owner->is_active() ) ? owner->world_runtime() : nullptr;
}

bool game_handle_runtime::same_identity(
    const game_handle_runtime &other ) const noexcept
{
    const std::weak_ptr<const game_handle_runtime_owner> empty;
    const bool has_identity = owner_.owner_before( empty ) ||
                              empty.owner_before( owner_ );
    return has_identity && generation_ == other.generation_ &&
           !owner_.owner_before( other.owner_ ) &&
           !other.owner_.owner_before( owner_ );
}

bool game_handle_runtime::is_active_match(
    const game_handle_runtime &other ) const noexcept
{
    return has_live_owner() && other.has_live_owner() &&
           same_identity( other );
}

game_handle_kind game_handle::kind() const noexcept
{
    return kind_;
}

std::string game_handle::kind_name() const
{
    return std::string( game_handle_kind_name( kind_ ) );
}

std::string game_handle::subtype_name() const
{
    if( kind_ != game_handle_kind::creature ) {
        return kind_name();
    }
    return locator_.scope.empty() ? "creature" : locator_.scope;
}

const game_handle_locator &game_handle::locator() const noexcept
{
    return locator_;
}

std::size_t game_handle::runtime_generation() const noexcept
{
    return runtime_generation_;
}

std::size_t game_handle::world_generation() const noexcept
{
    return world_generation_;
}

std::size_t game_handle::identity_generation() const noexcept
{
    switch( kind_ ) {
        case game_handle_kind::creature:
            return npc_identity_.generation();
        case game_handle_kind::item:
            return item_identity_ ? item_identity_generation_ : 0;
        case game_handle_kind::vehicle:
        case game_handle_kind::vehicle_part:
            return vehicle_identity_ ? vehicle_identity_generation_ : 0;
        case game_handle_kind::camp:
            return camp_identity_ ? camp_identity_generation_ : 0;
        case game_handle_kind::computer:
        case game_handle_kind::none:
            return 0;
    }
    return 0;
}

std::optional<game_handle_error> game_handle::validate_creature_handle(
    const game_handle_runtime &current_runtime ) const
{
    if( !creature_ || creature_.get() == nullptr ) {
        return destroyed_error( kind_ );
    }
    const std::shared_ptr<const game_handle_runtime_owner> current_owner =
        current_runtime.owner_.lock();
    const bool allow_fatal_creature =
        current_owner && current_owner->active_fatal_creature() == creature_.get();
    if( creature_->is_dead_state() && !allow_fatal_creature ) {
        return dead_error( kind_ );
    }
    if( const monster *mon = creature_->as_monster(); mon != nullptr && mon->is_dead() ) {
        return dead_error( kind_ );
    }
    if( avatar_stable_id_ ) {
        if( creature_->script_actor_kind() != "avatar" ||
            creature_->character_stable_id().value_or( -1 ) != *avatar_stable_id_ ) {
            return game_handle_error{
                "stale_avatar_identity",
                "GameHandle avatar identity changed after control transfer"
            };
        }
    }
    if( npc_stable_id_ ) {
        const auto *owner = ( creature_->world() != nullptr &&
                              creature_->world()->npc_lifetimes() != nullptr )
                            ? creature_->world()->npc_lifetimes()
                            : ( current_runtime.world_runtime() != nullptr &&
                                current_runtime.world_runtime()->npc_lifetimes() != nullptr )
                            ? current_runtime.world_runtime()->npc_lifetimes()
                            : nullptr;
        if( !owner || npc_identity_.resolve( *owner, allow_fatal_creature ) != creature_.get() ) {
            return stale_npc_identity_error();
        }
    }
    if( monster_uid_ ) {
        const monster *mon = creature_->as_monster();
        if( mon == nullptr || !mon->uid().is_valid() ||
            static_cast<std::int64_t>( mon->uid().get_value() ) != *monster_uid_ ) {
            return game_handle_error{
                "stale_monster_identity",
                "GameHandle monster identity changed"
            };
        }
    }
    return std::nullopt;
}

std::optional<game_handle_error> game_handle::validation_error(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    const std::shared_ptr<const game_handle_runtime_owner> owner =
        runtime_owner_.lock();
    const std::shared_ptr<const game_handle_runtime_owner> current_owner =
        current_runtime.owner_.lock();
    if( !owner || !owner->is_active() ) {
        return game_handle_error{
            "stale_runtime",
            "GameHandle owner runtime is no longer alive"
        };
    }
    if( !current_owner || !current_owner->is_active() || owner != current_owner ) {
        return game_handle_error{
            "stale_runtime",
            "GameHandle belongs to a different Lua runtime owner"
        };
    }
    if( runtime_generation_ != current_runtime.generation_ ) {
        return game_handle_error{
            "stale_runtime",
            "GameHandle belongs to an inactive Lua runtime generation"
        };
    }
    if( world_generation_ != current_world_generation ) {
        return game_handle_error{
            "stale_world",
            "GameHandle belongs to a different world generation"
        };
    }
    switch( kind_ ) {
        case game_handle_kind::creature:
            return validate_creature_handle( current_runtime );
        case game_handle_kind::item:
            if( !item_ || item_.get() == nullptr ) {
                return destroyed_error( kind_ );
            }
            if( item_->is_null() ) {
                return game_handle_error{
                    "invalid_item",
                    "The GameHandle does not reference a live item instance"
                };
            }
            if( item_uid_ &&
                item_->uid().get_value() != *item_uid_ ) {
                return replaced_item_error();
            }
            if( !item_type_id_.empty() &&
                item_->typeId().str() != item_type_id_ ) {
                return replaced_item_error();
            }
            if( !item_identity_ ||
                item_identity_generation_ != item_identity_->generation ) {
                return replaced_item_error();
            }
            break;
        case game_handle_kind::vehicle:
            if( !vehicle_ ) {
                return destroyed_error( kind_ );
            }
            if( !vehicle_uid_ || *vehicle_uid_ <= 0 ||
                vehicle_->uid().get_value() != *vehicle_uid_ ) {
                return stale_vehicle_error();
            }
            if( !vehicle_identity_ ||
                vehicle_identity_generation_ != vehicle_identity_->generation ) {
                return stale_vehicle_error();
            }
            break;
        case game_handle_kind::vehicle_part:
            if( !vehicle_ ) {
                return destroyed_error( kind_ );
            }
            if( !vehicle_uid_ || *vehicle_uid_ <= 0 ||
                vehicle_->uid().get_value() != *vehicle_uid_ ) {
                return stale_vehicle_error();
            }
            if( !vehicle_identity_ ||
                vehicle_identity_generation_ != vehicle_identity_->generation ) {
                return stale_vehicle_error();
            }
            if( !vehicle_part_uid_ || *vehicle_part_uid_ <= 0 ) {
                return stale_vehicle_part_error();
            }
            break;
        case game_handle_kind::camp:
            if( !camp_ || camp_.get() == nullptr ) {
                return destroyed_error( kind_ );
            }
            if( !camp_identity_ || !camp_identity_->active ||
                camp_identity_generation_ != camp_identity_->generation ||
                camp_identity_->reference.get() != camp_.get() ||
                camp_identity_->stable_id != camp_->platform_id() ) {
                return stale_camp_identity_error();
            }
            if( !camp_->is_valid() ) {
                return game_handle_error{
                    "invalid_camp",
                    "The GameHandle does not reference a live camp"
                };
            }
            break;
        case game_handle_kind::computer:
            if( !computer_ || computer_.get() == nullptr ) {
                return destroyed_error( kind_ );
            }
            break;
        case game_handle_kind::none:
            return game_handle_error{
                "wrong_kind", "GameHandle does not reference a game object"
            };
    }
    return std::nullopt;
}

native_handle_result<Creature> game_handle::resolve_creature(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    if( kind_ != game_handle_kind::creature ) {
        return { nullptr, wrong_kind_error( game_handle_kind::creature, kind_ ) };
    }
    if( const std::optional<game_handle_error> error =
            validation_error( current_runtime, current_world_generation ) ) {
        return { nullptr, error };
    }
    Creature *value = creature_.get();
    return value == nullptr ?
           native_handle_result<Creature> { nullptr, destroyed_error( kind_ ) } :
           native_handle_result<Creature> { value, std::nullopt };
}

native_handle_result<item> game_handle::resolve_item(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    if( kind_ != game_handle_kind::item ) {
        return { nullptr, wrong_kind_error( game_handle_kind::item, kind_ ) };
    }
    if( const std::optional<game_handle_error> error =
            validation_error( current_runtime, current_world_generation ) ) {
        return { nullptr, error };
    }
    item *value = item_.get();
    return value == nullptr ?
           native_handle_result<item> { nullptr, destroyed_error( kind_ ) } :
           native_handle_result<item> { value, std::nullopt };
}

native_handle_result<vehicle> game_handle::resolve_vehicle(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    if( kind_ != game_handle_kind::vehicle ) {
        return { nullptr, wrong_kind_error( game_handle_kind::vehicle, kind_ ) };
    }
    if( const std::optional<game_handle_error> error =
            validation_error( current_runtime, current_world_generation ) ) {
        return { nullptr, error };
    }
    vehicle *value = vehicle_.get();
    return value == nullptr ?
           native_handle_result<vehicle> { nullptr, destroyed_error( kind_ ) } :
           native_handle_result<vehicle> { value, std::nullopt };
}

native_handle_result<basecamp> game_handle::resolve_camp(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    if( kind_ != game_handle_kind::camp ) {
        return { nullptr, wrong_kind_error( game_handle_kind::camp, kind_ ) };
    }
    if( const std::optional<game_handle_error> error =
            validation_error( current_runtime, current_world_generation ) ) {
        return { nullptr, error };
    }
    basecamp *value = camp_.get();
    return value == nullptr ?
           native_handle_result<basecamp> { nullptr, destroyed_error( kind_ ) } :
           native_handle_result<basecamp> { value, std::nullopt };
}

native_handle_result<vehicle_part> game_handle::resolve_vehicle_part(
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    if( kind_ != game_handle_kind::vehicle_part ) {
        return { nullptr, wrong_kind_error( game_handle_kind::vehicle_part, kind_ ) };
    }
    if( const std::optional<game_handle_error> error =
            validation_error( current_runtime, current_world_generation ) ) {
        return { nullptr, error };
    }
    vehicle *owner = vehicle_.get();
    if( owner == nullptr ) {
        return { nullptr, destroyed_error( kind_ ) };
    }
    vehicle_part *match = nullptr;
    for( int index = 0; index < owner->part_count(); ++index ) {
        vehicle_part &candidate = owner->part( index );
        if( candidate.get_base().uid().get_value() != *vehicle_part_uid_ ) {
            continue;
        }
        if( match != nullptr ) {
            return { nullptr, game_handle_error{
                    "duplicate_vehicle_part_identity",
                    "The Vehicle contains duplicate stable VehiclePart identities"
                } };
        }
        match = &candidate;
    }
    if( match == nullptr || match->removed || match->is_fake ) {
        return { nullptr, stale_vehicle_part_error() };
    }
    return { match, std::nullopt };
}

native_handle_result<vehicle_part> game_handle::resolve_vehicle_part_for_vehicle(
    const game_handle &owner_handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation ) const
{
    const native_handle_result<vehicle> owner = owner_handle.resolve_vehicle(
                current_runtime, current_world_generation );
    if( !owner ) {
        return { nullptr, owner.error };
    }
    const native_handle_result<vehicle_part> part = resolve_vehicle_part(
                current_runtime, current_world_generation );
    if( !part ) {
        return part;
    }
    if( vehicle_.get() != owner.value ) {
        return { nullptr, game_handle_error{
                "wrong_vehicle",
                "The VehiclePart does not belong to the requested Vehicle"
            } };
    }
    return part;
}

Creature *resolve_exact_creature(
    const game_handle &handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( current_runtime, current_world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    error.reset();
    return resolved.value;
}

Character *resolve_exact_character(
    const game_handle &handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::optional<game_handle_error> &error )
{
    Creature *creature = resolve_exact_creature(
                             handle, current_runtime, current_world_generation, error );
    if( creature == nullptr ) {
        return nullptr;
    }
    Character *character = creature->as_character();
    if( character == nullptr ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not reference a Character"
        };
        return nullptr;
    }
    error.reset();
    return character;
}

npc *resolve_exact_npc(
    const game_handle &handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<Creature> resolved = handle.resolve_creature(
                current_runtime, current_world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    if( handle.subtype_name() != "npc" ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not carry the exact NPC subtype"
        };
        return nullptr;
    }
    npc *value = resolved.value->as_npc();
    if( value == nullptr ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not reference an NPC"
        };
        return nullptr;
    }
    if( handle.locator().stable_id <= 0 ||
        value->getID().get_value() != handle.locator().stable_id ) {
        error = game_handle_error{
            "stale_identity",
            "The GameHandle no longer identifies the same NPC"
        };
        return nullptr;
    }
    error.reset();
    return value;
}

Character *resolve_exact_avatar(
    const game_handle &handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<Creature> resolved = handle.resolve_creature(
                current_runtime, current_world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    if( handle.subtype_name() != "avatar" ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not carry the exact avatar subtype"
        };
        return nullptr;
    }
    Character *character = resolved.value->as_character();
    Character *value = ( character != nullptr && character->script_actor_kind() == "avatar" ) ?
                       character : nullptr;
    if( value == nullptr ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not reference the avatar"
        };
        return nullptr;
    }
    if( handle.locator().stable_id <= 0 ||
        value->getID().get_value() != handle.locator().stable_id ) {
        error = game_handle_error{
            "stale_identity",
            "The GameHandle no longer identifies the same avatar"
        };
        return nullptr;
    }
    error.reset();
    return value;
}

monster *resolve_exact_monster(
    const game_handle &handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<Creature> resolved = handle.resolve_creature(
                current_runtime, current_world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    if( handle.subtype_name() != "monster" ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not carry the exact monster subtype"
        };
        return nullptr;
    }
    monster *value = resolved.value->as_monster();
    if( value == nullptr ) {
        error = game_handle_error{
            "wrong_subtype",
            "The GameHandle does not reference a monster"
        };
        return nullptr;
    }
    if( handle.locator().stable_id <= 0 ||
        !value->uid().is_valid() ||
        value->uid().get_value() != handle.locator().stable_id ) {
        error = game_handle_error{
            "stale_identity",
            "The GameHandle no longer identifies the same monster"
        };
        return nullptr;
    }
    error.reset();
    return value;
}

bool resolve_exact_item_for_character(
    const game_handle &character_handle,
    const game_handle &item_handle,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    Character *&character,
    item *&entry,
    std::optional<game_handle_error> &error )
{
    character = resolve_exact_character(
                    character_handle, current_runtime,
                    current_world_generation, error );
    if( character == nullptr ) {
        entry = nullptr;
        return false;
    }
    const native_handle_result<item> resolved = item_handle.resolve_item(
                current_runtime, current_world_generation );
    if( !resolved ) {
        entry = nullptr;
        error = resolved.error;
        return false;
    }
    if( !character->has_item( *resolved.value ) ) {
        entry = nullptr;
        error = game_handle_error{
            "not_owned",
            "The Character does not own the referenced item"
        };
        return false;
    }
    entry = resolved.value;
    error.reset();
    return true;
}

std::string_view game_handle_kind_name( const game_handle_kind kind )
{
    switch( kind ) {
        case game_handle_kind::none:
            return "none";
        case game_handle_kind::creature:
            return "creature";
        case game_handle_kind::item:
            return "item";
        case game_handle_kind::vehicle:
            return "vehicle";
        case game_handle_kind::vehicle_part:
            return "vehicle_part";
        case game_handle_kind::camp:
            return "camp";
        case game_handle_kind::computer:
            return "computer";
    }
    throw std::invalid_argument( "unknown GameHandle kind" );
}

sol::table make_game_value_result( sol::state_view lua, const sol::object &value )
{
    sol::table result = lua.create_table();
    result["ok"] = true;
    result["value"] = value;
    return result;
}

sol::table make_game_error_result( sol::state_view lua, const game_handle_error &error )
{
    sol::table result = lua.create_table();
    result["ok"] = false;
    sol::table detail = lua.create_table();
    detail["code"] = error.code;
    detail["message"] = error.message;
    result["error"] = std::move( detail );
    return result;
}

void install_game_handle_api(
    sol::state &lua, sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    lua.new_usertype<game_handle>(
        "GameHandle", sol::no_constructor,
        "kind", sol::property( &game_handle::kind_name ),
        "subtype", sol::property( &game_handle::subtype_name ),
        "identity_generation", sol::property( &game_handle::identity_generation ),
    "locator", []( sol::this_state lua_state, const game_handle & self ) {
        return locator_to_lua( sol::state_view( lua_state ), self.locator() );
    },
    "is_valid",
    [current_runtime, current_world_generation]( const game_handle & self ) {
        return !self.validation_error(
                   current_runtime(), current_world_generation() );
    },
    "status",
    [current_runtime, current_world_generation](
        sol::this_state lua_state, const game_handle & self ) {
        sol::state_view state( lua_state );
        if( const std::optional<game_handle_error> error =
                self.validation_error(
                    current_runtime(), current_world_generation() ) ) {
            return make_game_error_result( state, *error );
        }
        return make_game_value_result(
                   state, sol::make_object( state, handle_value_to_lua( state, self ) ) );
    } );

    sol::table handles = lua.create_table();
    handles.set_function( "avatar", [
                           current_runtime,
                           current_world_generation,
                           require_read
    ]() {
        require_read();
        const game_handle_runtime rt = current_runtime();
        ccb::sim::WorldRuntime *const world = rt.world_runtime();
        if( world == nullptr ) {
            throw std::runtime_error( "services.handles.avatar requires an active game" );
        }
        Character &player = world->u();
        const tripoint_abs_ms position = player.pos_abs();
        return game_handle::from_creature(
        player, {
            "avatar", player.getID().get_value(),
            position.x(), position.y(), position.z(), {}
        },
        rt, current_world_generation() );
    } );
    services["handles"] = std::move( handles );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
