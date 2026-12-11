#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_overmap.h"

extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_iterator.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe_groups.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
struct mapgen_arguments;
#include "scripting/lua_platform/overmap/overmap_internal.h"

namespace cata::lua_platform
{
using namespace overmap_detail;

void notify_overmap_tile_mutation(
    const tripoint_abs_omt &position )
{
    bump_overmap_tile_revision( position );
}

std::optional<game_handle_error> validate_overmap_tile_token(
    const overmap_tile_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !token.owner_is_current() ) {
        return game_handle_error{
            "stale_owner",
            "Overmap tile token owner is no longer current"
        };
    }
    if( !token.runtime_matches( runtime_generation ) ) {
        return game_handle_error{
            "stale_runtime",
            "Overmap tile token belongs to a different runtime generation"
        };
    }
    if( !token.world_matches( world_generation ) ) {
        return game_handle_error{
            "stale_world",
            "Overmap tile token belongs to a different world generation"
        };
    }
    if( token.native_position() == tripoint_abs_omt::invalid ) {
        return game_handle_error{
            "invalid_position",
            "Overmap tile token has no absolute overmap-terrain position"
        };
    }
    return std::nullopt;
}

overmap_tile_token::overmap_tile_token(
    const tripoint_abs_omt &position,
    const game_handle_runtime &runtime,
    const std::size_t world_generation ) :
    position_( position ),
    runtime_( runtime ),
    world_generation_( world_generation ),
    owner_( active_overmap_tile_owner() ),
    owner_generation_( owner_ ? owner_->generation() : 0 )
{
}

const tripoint_abs_omt &overmap_tile_token::native_position() const noexcept
{
    return position_;
}

std::size_t overmap_tile_token::runtime_generation() const noexcept
{
    return runtime_.generation();
}

std::size_t overmap_tile_token::world_generation() const noexcept
{
    return world_generation_;
}

std::size_t overmap_tile_token::owner_generation() const noexcept
{
    return owner_generation_;
}

bool overmap_tile_token::owner_is_current() const noexcept
{
    const std::shared_ptr<overmap_tile_token_owner> &current =
        active_overmap_tile_owner();
    return owner_ && current &&
           same_overmap_tile_owner( owner_, current ) &&
           owner_generation_ == current->generation() &&
           current->is_active();
}

bool overmap_tile_token::runtime_matches(
    const game_handle_runtime &runtime ) const noexcept
{
    return runtime_.is_active_match( runtime );
}

bool overmap_tile_token::world_matches(
    const std::size_t world_generation ) const noexcept
{
    return world_generation_ != 0 && world_generation != 0 &&
           world_generation_ == world_generation;
}

std::string overmap_tile_token::to_string() const
{
    return "OvermapTileToken<" + position_.to_string() + ":" +
           std::to_string( runtime_generation() ) + ":" +
           std::to_string( world_generation_ ) + ":" +
           std::to_string( owner_generation_ ) + ">";
}

bool operator==( const overmap_tile_token &lhs,
                 const overmap_tile_token &rhs ) noexcept
{
    return lhs.position_ == rhs.position_ &&
           lhs.world_generation_ == rhs.world_generation_ &&
           lhs.owner_generation_ == rhs.owner_generation_ &&
           same_overmap_tile_owner( lhs.owner_, rhs.owner_ ) &&
           lhs.runtime_.same_identity( rhs.runtime_ );
}

void reset_overmap_tile_tokens() noexcept
{
    reset_overmap_mutation_state();
    std::shared_ptr<overmap_tile_token_owner> &owner =
        active_overmap_tile_owner();
    if( owner ) {
        owner->retire();
    }
    const std::size_t next_generation =
        !owner || owner->generation() == std::numeric_limits<std::size_t>::max() ?
        initial_overmap_tile_owner_generation : owner->generation() + 1;
    owner = std::make_shared<overmap_tile_token_owner>( next_generation );
}

namespace
{

struct overmap_api_callbacks {
    std::function<game_handle_runtime()> current_runtime_generation;
    std::function<std::size_t()> current_world_generation;
    std::function<void()> require_read;
    std::function<void()> require_write;
    std::function<std::size_t( std::size_t )> random_index;
};

void register_overmap_tile_and_search_functions(
    sol::table &overmap, const overmap_api_callbacks &cb )
{
    overmap.set_function(
        "limits",
    [cb]( sol::this_state lua_state ) {
        cb.require_read();
        return overmap_limits( lua_state );
    } );
    overmap.set_function(
        "tile_token",
        [cb]( sol::this_state lua_state,
    const script_tripoint_coord & position ) -> sol::table {
        cb.require_read();
        return overmap_tile_token_from_position(
            lua_state, position, cb.current_runtime_generation(),
            cb.current_world_generation() );
    } );
    overmap.set_function(
        "snapshot",
        [cb]( sol::this_state lua_state,
    const overmap_tile_token & token ) -> sol::table {
        cb.require_read();
        return overmap_tile_snapshot_from_token(
            lua_state, token, cb.current_runtime_generation(),
            cb.current_world_generation() );
    } );
    overmap.set_function(
        "edit",
        [cb]( sol::this_state lua_state, const overmap_tile_token & token,
              const lua_Integer expected_revision,
    const sol::table & changes ) {
        if( expected_revision < 0 ) {
            throw std::invalid_argument(
                "services.overmap.edit expected_revision cannot be negative" );
        }
        cb.require_write();
        return edit_overmap(
                   lua_state, token,
                   static_cast<std::size_t>( expected_revision ),
                   changes, cb.current_runtime_generation(),
                   cb.current_world_generation() );
    } );
    overmap.set_function(
        "search",
        [cb]( sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return overmap_search(
                   lua_state, cb.current_runtime_generation().world_runtime(),
                   origin, options );
    } );
    overmap.set_function(
        "closest",
        [cb]( sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return overmap_closest(
                   lua_state, cb.current_runtime_generation().world_runtime(),
                   origin, options );
    } );
    overmap.set_function(
        "find_target",
        [cb]( const script_tripoint_coord & origin, const sol::object & selector,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return overmap_find_target(
                   cb.current_runtime_generation().world_runtime(),
                   origin, selector, options, cb.require_write );
    } );
    overmap.set_function(
        "closest_city",
        [cb]( sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::optional<bool> &known ) {
        cb.require_read();
        return overmap_closest_city(
                   lua_state, cb.current_runtime_generation().world_runtime(),
                   origin, known );
    } );
    overmap.set_function(
        "random",
        [cb]( sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::optional<sol::table> &options ) {
        cb.require_read();
        return overmap_random(
                   lua_state, cb.current_runtime_generation().world_runtime(),
                   origin, options, cb.random_index );
    } );
}

void register_overmap_query_and_reveal_functions(
    sol::table &overmap, const overmap_api_callbacks &cb )
{
    overmap.set_function(
        "matches",
        [cb]( const script_tripoint_coord & position, const sol::object & selector,
    const sol::optional<script_enum_value> &match ) {
        cb.require_read();
        return overmap_matches(
                   cb.current_runtime_generation().world_runtime(),
                   position, selector, match );
    } );
    overmap.set_function(
        "matches_terrain",
        [cb]( const script_tripoint_coord & position,
    const std::string & terrain_id ) {
        cb.require_read();
        return overmap_matches_terrain(
                   cb.current_runtime_generation().world_runtime(),
                   position, terrain_id );
    } );
    overmap.set_function(
        "matches_location",
        [cb]( const script_tripoint_coord & position,
    const std::string & location_id ) {
        cb.require_read();
        return overmap_matches_location(
                   cb.current_runtime_generation().world_runtime(),
                   position, location_id );
    } );
    overmap.set_function(
        "matches_location_near",
        [cb]( const script_tripoint_coord & position,
    const std::string & location_id, const int radius ) {
        cb.require_read();
        return overmap_matches_location_near(
                   cb.current_runtime_generation().world_runtime(),
                   position, location_id, radius );
    } );
    overmap.set_function(
        "is_safe",
    [cb]( const script_tripoint_coord & position ) {
        cb.require_read();
        ccb::sim::WorldRuntime *const world = cb.current_runtime_generation().world_runtime();
        overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
        return omb != nullptr && omb->is_safe(
                   require_absolute_omt( position, "services.overmap.is_safe" ) );
    } );
    overmap.set_function(
        "is_camp",
        [cb]( const script_tripoint_coord & position,
    const sol::optional<bool> &include_legacy_terrain ) {
        cb.require_read();
        return overmap_is_camp(
                   cb.current_runtime_generation().world_runtime(),
                   position, include_legacy_terrain.value_or( true ) );
    } );
    overmap.set_function(
        "is_camp_start",
    [cb]( const script_tripoint_coord & position ) {
        cb.require_read();
        return overmap_is_camp_start(
                   cb.current_runtime_generation().world_runtime(), position );
    } );
    overmap.set_function(
        "is_in_city",
    [cb]( const script_tripoint_coord & position ) {
        cb.require_read();
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.overmap.is_in_city requires an absolute map-square Tripoint" );
        }
        const tripoint_abs_omt target_pos = project_to<coords::omt>(
                                                tripoint_abs_ms( position.to_native() ) );
        if( target_pos.z() < -1 ) {
            return false;
        }
        ccb::sim::WorldRuntime *const world = cb.current_runtime_generation().world_runtime();
        overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
        return omb != nullptr && omb->is_in_city( target_pos );
    } );
    overmap.set_function(
        "reveal",
        [cb]( sol::this_state lua_state, const script_tripoint_coord & center,
    const int radius ) {
        cb.require_write();
        return reveal_existing_overmap(
                   lua_state, cb.current_runtime_generation().world_runtime(),
                   center, radius );
    } );
    overmap.set_function(
        "reveal_native",
        [cb]( const script_tripoint_coord & center,
    const sol::object & radius ) {
        cb.require_write();
        return reveal_native_overmap(
                   cb.current_runtime_generation().world_runtime(),
                   center, radius );
    } );
    overmap.set_function(
        "reveal_route",
        [cb]( const script_tripoint_coord & start, const script_tripoint_coord & end,
    const sol::object & radius, const bool road_only ) {
        cb.require_write();
        return reveal_overmap_route(
                   cb.current_runtime_generation().world_runtime(),
                   start, end, radius, road_only );
    } );
}

} // namespace

void install_overmap_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<std::size_t( std::size_t )> &random_index )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<overmap_tile_token>(
        "OvermapTileToken", sol::no_constructor,
        "position", sol::property(
    []( const overmap_tile_token & token ) {
        return script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::overmap_terrain,
                   token.native_position().raw() );
    } ),
    "runtime_generation",
    sol::property( &overmap_tile_token::runtime_generation ),
    "world_generation",
    sol::property( &overmap_tile_token::world_generation ),
    "owner_generation",
    sol::property( &overmap_tile_token::owner_generation ),
    "is_valid",
    [current_runtime_generation, current_world_generation, require_read](
        const overmap_tile_token & token ) {
        require_read();
        return !validate_overmap_tile_token(
                   token, current_runtime_generation(),
                   current_world_generation() ).has_value();
    },
    sol::meta_function::to_string,
    &overmap_tile_token::to_string,
    sol::meta_function::equal_to,
    []( const overmap_tile_token & lhs, const overmap_tile_token & rhs ) {
        return lhs == rhs;
    } );

    const overmap_api_callbacks cb{
        current_runtime_generation, current_world_generation,
        require_read, require_write, random_index
    };
    sol::table overmap = lua.create_table();
    register_overmap_tile_and_search_functions( overmap, cb );
    register_overmap_query_and_reveal_functions( overmap, cb );
    services["overmap"] = std::move( overmap );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
