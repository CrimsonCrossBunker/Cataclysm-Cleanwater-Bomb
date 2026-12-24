#include "scripting/lua_platform/world/world_internal.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace world_detail
{

std::shared_ptr<map_tile_token_owner> &active_map_tile_owner()
{
    static std::shared_ptr<map_tile_token_owner> owner =
        std::make_shared<map_tile_token_owner>( initial_map_tile_owner_generation );
    return owner;
}

std::atomic<std::uint64_t> &active_map_mutation_epoch()
{
    static std::atomic<std::uint64_t> epoch { initial_map_mutation_epoch };
    return epoch;
}

bool same_map_tile_owner(
    const std::shared_ptr<const map_tile_token_owner> &lhs,
    const std::shared_ptr<const map_tile_token_owner> &rhs ) noexcept
{
    return lhs && rhs && lhs.get() == rhs.get();
}

std::optional<resolved_map_tile> resolve_map_tile_token(
    const map_tile_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    if( !token.owner_is_current() ) {
        error = game_handle_error{
            "stale_owner",
            "The MapTileToken belongs to an inactive map-token owner"
        };
        return std::nullopt;
    }
    if( !token.runtime_matches( runtime_generation ) ) {
        error = game_handle_error{
            "stale_runtime",
            "The MapTileToken belongs to an inactive or different Lua runtime"
        };
        return std::nullopt;
    }
    if( !token.world_matches( world_generation ) ) {
        error = game_handle_error{
            "stale_world",
            "The MapTileToken belongs to a different world generation"
        };
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        error = game_handle_error{
            "map_unavailable",
            "The active map is not available"
        };
        return std::nullopt;
    }

    map &here = world->current_map();
    const tripoint_abs_ms absolute = token.native_position();
    if( absolute == tripoint_abs_ms::invalid ) {
        error = game_handle_error{
            "invalid_position",
            "The MapTileToken does not contain a valid absolute map-square position"
        };
        return std::nullopt;
    }
    if( !here.inbounds_z( absolute.z() ) ) {
        error = game_handle_error{
            "out_of_world",
            "The MapTileToken position is outside the supported world z range"
        };
        return std::nullopt;
    }
    if( !here.supports_zlevels() &&
        absolute.z() != here.get_abs_sub().z() ) {
        error = game_handle_error{
            "z_unloaded",
            "The MapTileToken position is on a z-level not loaded by the active map"
        };
        return std::nullopt;
    }

    const std::optional<tripoint_bub_ms> local =
        map_bubble_position_if_representable( here, absolute );
    if( !local || !here.inbounds( *local ) ) {
        error = game_handle_error{
            "out_of_world",
            "The MapTileToken position is outside the active map bounds"
        };
        return std::nullopt;
    }
    if( here.maptile_at( *local ).wrapped_submap() == nullptr ) {
        error = game_handle_error{
            "unloaded",
            "The MapTileToken position is not in a loaded map bubble"
        };
        return std::nullopt;
    }
    return resolved_map_tile{ &here, *local };
}

sol::table map_tile_from_position(
    sol::this_state lua, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const tripoint_abs_ms absolute = require_absolute_ms(
                                         position, "services.map.tile" );
    const map_tile_token token(
        absolute, runtime_generation, world_generation );
    std::optional<game_handle_error> error;
    if( !resolve_map_tile_token(
            token, runtime_generation, world_generation, error ) ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, token ) );
}

} // namespace world_detail

std::optional<game_handle_error> validate_map_tile_token(
    const map_tile_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    std::optional<game_handle_error> error;
    static_cast<void>( world_detail::resolve_map_tile_token(
                           token, runtime_generation, world_generation, error ) );
    return error;
}

map_tile_token::map_tile_token(
    const tripoint_abs_ms &position,
    const game_handle_runtime &runtime,
    const std::size_t world_generation ) :
    position_( position ),
    runtime_( runtime ),
    world_generation_( world_generation ),
    owner_( world_detail::active_map_tile_owner() ),
    owner_generation_( owner_ ? owner_->generation() : 0 )
{
}

const tripoint_abs_ms &map_tile_token::native_position() const noexcept
{
    return position_;
}

std::size_t map_tile_token::runtime_generation() const noexcept
{
    return runtime_.generation();
}

std::size_t map_tile_token::world_generation() const noexcept
{
    return world_generation_;
}

std::size_t map_tile_token::owner_generation() const noexcept
{
    return owner_generation_;
}

bool map_tile_token::owner_is_current() const noexcept
{
    const std::shared_ptr<map_tile_token_owner> &current =
        world_detail::active_map_tile_owner();
    return owner_ && current &&
           world_detail::same_map_tile_owner( owner_, current ) &&
           owner_generation_ == current->generation() &&
           current->is_active();
}

bool map_tile_token::runtime_matches(
    const game_handle_runtime &runtime ) const noexcept
{
    return runtime_.is_active_match( runtime );
}

bool map_tile_token::world_matches(
    const std::size_t world_generation ) const noexcept
{
    return world_generation_ != 0 && world_generation != 0 &&
           world_generation_ == world_generation;
}

std::string map_tile_token::to_string() const
{
    return "MapTileToken<" + position_.to_string() + ":" +
           std::to_string( runtime_generation() ) + ":" +
           std::to_string( world_generation_ ) + ":" +
           std::to_string( owner_generation_ ) + ">";
}

bool operator==( const map_tile_token &lhs,
                 const map_tile_token &rhs ) noexcept
{
    return lhs.position_ == rhs.position_ &&
           lhs.world_generation_ == rhs.world_generation_ &&
           lhs.owner_generation_ == rhs.owner_generation_ &&
           world_detail::same_map_tile_owner( lhs.owner_, rhs.owner_ ) &&
           lhs.runtime_.same_identity( rhs.runtime_ );
}

std::uint64_t map_mutation_epoch() noexcept
{
    return world_detail::active_map_mutation_epoch().load( std::memory_order_acquire );
}

void bump_map_mutation_epoch() noexcept
{
    std::atomic<std::uint64_t> &epoch = world_detail::active_map_mutation_epoch();
    std::uint64_t current = epoch.load( std::memory_order_acquire );
    while( true ) {
        const std::uint64_t next =
            current == std::numeric_limits<std::uint64_t>::max() ?
            world_detail::initial_map_mutation_epoch : current + 1;
        if( epoch.compare_exchange_weak(
                current, next,
                std::memory_order_acq_rel,
                std::memory_order_acquire ) ) {
            return;
        }
    }
}

void reset_map_tile_tokens() noexcept
{
    std::shared_ptr<map_tile_token_owner> &owner = world_detail::active_map_tile_owner();
    if( owner ) {
        owner->retire();
    }
    const std::size_t next_generation =
        !owner || owner->generation() == std::numeric_limits<std::size_t>::max() ?
        world_detail::initial_map_tile_owner_generation : owner->generation() + 1;
    owner = std::make_shared<map_tile_token_owner>( next_generation );
    world_detail::active_map_mutation_epoch().store(
        world_detail::initial_map_mutation_epoch, std::memory_order_release );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
