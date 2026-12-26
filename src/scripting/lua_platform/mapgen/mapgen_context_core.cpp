#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_mapgen.h"

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/ret_val.h"

extern "C" {
#include <lua.h>
}
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_scale_constants.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "domains/items/item_group.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/omdata.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/mapgen/mapgen_internal.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

namespace cata::lua_platform::mapgen_detail
{
void require_id_kind( const script_game_id &id, const std::string_view kind,
                      const std::string_view api_name )
{
    if( id.kind() != kind || !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " requires a valid GameId<" +
            std::string( kind ) + ">" );
    }
}

void require_mapgen_id( const std::string_view id, const std::string_view api_name )
{
    if( id.empty() || id.size() > 256 ||
        id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " id must contain 1 to 256 non-NUL bytes" );
    }
}

void require_rectangle( const point &from, const point &to,
                        const std::string_view api_name )
{
    if( from.x < 0 || from.y < 0 || to.x < from.x || to.y < from.y ||
        to.x >= script_mapgen_context::map_width ||
        to.y >= script_mapgen_context::map_height ) {
        throw std::out_of_range(
            std::string( api_name ) +
            " rectangle must stay within the current 24x24 OMT" );
    }
}

script_game_id overmap_terrain_id( const oter_id &id )
{
    return script_game_id( "overmap_terrain", id.id().str() );
}

} // namespace cata::lua_platform::mapgen_detail

namespace cata::lua_platform
{
using namespace mapgen_detail;

script_mapgen_context::script_mapgen_context(
    mapgendata &data, const bool allow_write,
    const std::uint64_t deterministic_seed, std::string platform_mod_id )
    : state_( std::make_shared<context_state>() )
{
    state_->data = &data;
    state_->allow_write = allow_write;
    state_->random_state = deterministic_seed;
    state_->platform_mod_id = std::move( platform_mod_id );
}

bool script_mapgen_context::valid() const noexcept
{
    return state_ != nullptr && state_->data != nullptr;
}

void script_mapgen_context::invalidate() noexcept
{
    if( state_ != nullptr ) {
        state_->npcs.clear();
        state_->zones.clear();
        state_->data = nullptr;
    }
}

namespace
{

struct scoped_map_world_binding {
    map &m;
    bool bound = false;

    scoped_map_world_binding( map &target, ccb::sim::WorldRuntime *const rt ) noexcept : m( target ) {
        if( m.world() == nullptr && rt != nullptr ) {
            m.bind_world( rt );
            bound = true;
        }
    }
    ~scoped_map_world_binding() {
        if( bound ) {
            m.bind_world( nullptr );
        }
    }
    scoped_map_world_binding( const scoped_map_world_binding & ) = delete;
    scoped_map_world_binding &operator=( const scoped_map_world_binding & ) = delete;
};

} // namespace

bool script_mapgen_context::publish_deferred(
    const platform_mapgen_transaction_report &report,
    ccb::sim::WorldRuntime *world )
{
    context_state &state = require_state();
    if( report.state != platform_mapgen_transaction_state::committed ) {
        throw std::runtime_error( "Lua mapgen deferred placement requires a committed map" );
    }
    if( state.published ) {
        return state.publication_succeeded;
    }
    state.published = true;
    state.allow_write = false;
    ccb::sim::WorldRuntime *const rt = world != nullptr ? world : state.data->m.world();
    const scoped_map_world_binding bind_map_world( state.data->m, rt );
    // Zones must exist before native NPC loading/restocking can inspect the shop.
    // These are post-commit native spawns, not mutations inside the Lua transaction.
    const auto failure = [&state, rt]( const char *kind, const std::string & id ) {
        state.publication_succeeded = false;
        detail::report_lua_error(
            state.platform_mod_id, id, "mapgen:post_commit",
            std::string( "post-commit " ) + kind + " placement failed", {}, rt );
    };
    for( const context_state::deferred_zone &zone : state.zones ) {
        try {
            if( rt == nullptr || rt->zones() == nullptr ||
                rt->zones()->add( zone.name, zone.type, zone.faction,
                                  false, true, zone.start, zone.end, zone.options,
                                  true, &state.data->m, false ) == nullptr ) {
                failure( "zone", zone.type.str() );
            }
        } catch( ... ) {
            failure( "zone", zone.type.str() );
        }
    }
    for( const context_state::deferred_npc &request : state.npcs ) {
        try {
            if( !request.unique_id.empty() && rt != nullptr &&
                rt->sim_ops() != nullptr && rt->sim_ops()->unique_npc_exists( request.unique_id ) ) {
                continue;
            }
            const character_id id = state.data->m.place_npc( request.position.xy(), request.type );
            npc *const placed =
                rt != nullptr && rt->creatures() != nullptr ?
                rt->creatures()->find_npc( id ) : nullptr;
            if( placed == nullptr ) {
                failure( "NPC", request.type.str() );
                continue;
            }
            if( !request.unique_id.empty() ) {
                placed->set_unique_id( request.unique_id );
            }
            // Match native mapgen NPC placement, including reality-bubble activation.
            const map *bubble = state.data->m.world() ? &state.data->m.bubble_map() :
                                ( rt != nullptr ? rt->primary_map() : nullptr );
            if( bubble != nullptr && bubble->inbounds( state.data->m.get_abs( request.position ) ) ) {
                state.data->m.queue_main_cleanup();
            }
        } catch( ... ) {
            failure( "NPC", request.type.str() );
        }
    }
    state.zones.clear();
    state.npcs.clear();
    return state.publication_succeeded;
}

script_mapgen_context::context_state &script_mapgen_context::require_state() const
{
    if( !valid() ) {
        throw std::runtime_error(
            "Lua mapgen context is no longer valid" );
    }
    return *state_;
}

script_mapgen_context::context_state &
script_mapgen_context::require_write_state() const
{
    context_state &state = require_state();
    if( !state.allow_write ) {
        throw std::runtime_error(
            "Lua mapgen mutation requires an active Platform write callback" );
    }
    return state;
}

[[noreturn]] void script_mapgen_context::reject_external_mutation() const
{
    throw std::runtime_error( "Lua mapgen external mutation is unsupported" );
}

void script_mapgen_context::consume( const std::size_t amount ) const
{
    context_state &state = require_state();
    if( amount > maximum_operations - state.operations ) {
        throw std::runtime_error(
            "Lua mapgen operation budget exceeded" );
    }
    state.operations += amount;
}

std::size_t script_mapgen_context::operations_used() const
{
    return require_state().operations;
}

std::size_t script_mapgen_context::operations_remaining() const
{
    return maximum_operations - require_state().operations;
}

script_game_id script_mapgen_context::id() const
{
    consume( 1 );
    return overmap_terrain_id(
               require_state().data->terrain_type() );
}

script_game_id script_mapgen_context::north() const
{
    return get_nesw( 0 );
}

script_game_id script_mapgen_context::east() const
{
    return get_nesw( 1 );
}

script_game_id script_mapgen_context::south() const
{
    return get_nesw( 2 );
}

script_game_id script_mapgen_context::west() const
{
    return get_nesw( 3 );
}

script_game_id script_mapgen_context::neast() const
{
    return get_nesw( 4 );
}

script_game_id script_mapgen_context::seast() const
{
    return get_nesw( 5 );
}

script_game_id script_mapgen_context::swest() const
{
    return get_nesw( 6 );
}

script_game_id script_mapgen_context::nwest() const
{
    return get_nesw( 7 );
}

script_game_id script_mapgen_context::above() const
{
    consume( 1 );
    return overmap_terrain_id(
               require_state().data->above() );
}

script_game_id script_mapgen_context::below() const
{
    consume( 1 );
    return overmap_terrain_id(
               require_state().data->below() );
}

script_game_id script_mapgen_context::get_nesw( const int index ) const
{
    if( index < 0 || index >= 8 ) {
        throw std::out_of_range(
            "Lua mapgen neighbor index must be within 0..7" );
    }
    consume( 1 );
    return overmap_terrain_id(
               require_state().data->t_nesw[
                static_cast<std::size_t>( index )] );
}

int script_mapgen_context::zlevel() const
{
    consume( 1 );
    return require_state().data->zlevel();
}

int script_mapgen_context::get_direction( const int index ) const
{
    if( index < 0 || index >= 8 ) {
        throw std::out_of_range(
            "Lua mapgen direction index must be within 0..7" );
    }
    consume( 1 );
    return require_state().data->dir( index );
}

void script_mapgen_context::set_dir( const int index, const int value )
{
    if( index < 0 || index >= 8 ) {
        throw std::out_of_range(
            "Lua mapgen direction index must be within 0..7" );
    }
    if( value < minimum_direction_factor ||
        value > maximum_direction_factor ) {
        throw std::out_of_range(
            "Lua mapgen direction value must be within "
            "-1000000..1000000" );
    }
    require_write_state();
    consume( 1 );
    require_state().data->set_dir( index, value );
}

int script_mapgen_context::get_rotation() const
{
    consume( 1 );
    return require_state().data->terrain_type()->get_rotation();
}

std::string script_mapgen_context::get_rot_suffix() const
{
    const int rotation = get_rotation();
    if( rotation < 0 ||
        rotation >= static_cast<int>( rotation_suffixes.size() ) ) {
        throw std::runtime_error(
            "Lua mapgen terrain has an invalid rotation" );
    }
    return std::string(
               rotation_suffixes[static_cast<std::size_t>( rotation )] );
}

std::uint64_t script_mapgen_context::next_random()
{
    context_state &state = require_state();
    state.random_state += UINT64_C( 0x9e3779b97f4a7c15 );
    std::uint64_t value = state.random_state;
    value = ( value ^ ( value >> 30 ) ) *
            UINT64_C( 0xbf58476d1ce4e5b9 );
    value = ( value ^ ( value >> 27 ) ) *
            UINT64_C( 0x94d049bb133111eb );
    return value ^ ( value >> 31 );
}

int script_mapgen_context::random_int( const int minimum, const int maximum )
{
    if( minimum < minimum_random_integer ||
        maximum > maximum_random_integer ||
        minimum > maximum ) {
        throw std::invalid_argument(
            "Lua mapgen random integer bounds must be ordered and "
            "within -1000000000..1000000000" );
    }
    consume( 1 );
    const std::uint64_t range =
        static_cast<std::uint64_t>(
            static_cast<std::int64_t>( maximum ) -
            static_cast<std::int64_t>( minimum ) ) + 1;
    const std::uint64_t threshold =
        static_cast<std::uint64_t>( -range ) % range;
    std::uint64_t value;
    do {
        value = next_random();
    } while( value < threshold );
    return static_cast<int>(
               static_cast<std::int64_t>( minimum ) +
               static_cast<std::int64_t>( value % range ) );
}

bool script_mapgen_context::random_chance(
    const std::uint64_t numerator, const std::uint64_t denominator )
{
    if( denominator == 0 || numerator > denominator ||
        denominator > UINT64_C( 1000000000 ) ) {
        throw std::invalid_argument(
            "Lua mapgen chance requires 0 <= numerator <= "
            "denominator <= 1000000000" );
    }
    consume( 1 );
    if( numerator == 0 ) {
        return false;
    }
    if( numerator == denominator ) {
        return true;
    }
    const std::uint64_t threshold =
        static_cast<std::uint64_t>( -denominator ) % denominator;
    std::uint64_t value;
    do {
        value = next_random();
    } while( value < threshold );
    return value % denominator < numerator;
}

script_game_id script_mapgen_context::terrain_at(
    const int x, const int y ) const
{
    context_state &state = require_state();
    const tripoint_bub_ms position =
        bounded_position( state, point( x, y ) );
    consume( 1 );
    return script_game_id(
               "terrain", state.data->m.ter( position ).id().str() );
}

std::optional<script_game_id> script_mapgen_context::furniture_at(
    const int x, const int y ) const
{
    context_state &state = require_state();
    const tripoint_bub_ms position =
        bounded_position( state, point( x, y ) );
    consume( 1 );
    const furn_str_id id =
        state.data->m.furn( position ).id();
    if( id.is_null() ) {
        return std::nullopt;
    }
    return script_game_id( "furniture", id.str() );
}

std::optional<script_game_id> script_mapgen_context::trap_at(
    const int x, const int y ) const
{
    context_state &state = require_state();
    const tripoint_bub_ms position =
        bounded_position( state, point( x, y ) );
    consume( 1 );
    const trap_str_id id =
        state.data->m.tr_at( position ).id;
    if( id.is_null() ) {
        return std::nullopt;
    }
    return script_game_id( "trap", id.str() );
}

bool script_mapgen_context::set_terrain(
    const int x, const int y, const script_game_id &id )
{
    require_id_kind(
        id, "terrain", "Lua mapgen set_terrain" );
    context_state &state = require_write_state();
    const tripoint_bub_ms position =
        bounded_position( state, point( x, y ) );
    consume( 1 );
    return state.data->m.ter_set(
               position, ter_str_id( id.value() ).id() );
}

bool script_mapgen_context::set_furniture(
    const int x, const int y,
    const std::optional<script_game_id> &id )
{
    furn_id target = furn_str_id::NULL_ID().id();
    if( id ) {
        require_id_kind(
            *id, "furniture", "Lua mapgen set_furniture" );
        target = furn_str_id( id->value() ).id();
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position =
        bounded_position( state, point( x, y ) );
    consume( 1 );
    return state.data->m.furn_set( position, target );
}

bool script_mapgen_context::set_trap(
    const int x, const int y,
    const std::optional<script_game_id> &id )
{
    trap_id target = tr_null;
    if( id ) {
        require_id_kind(
            *id, "trap", "Lua mapgen set_trap" );
        target = trap_str_id( id->value() ).id();
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position =
        bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.trap_set( position, target );
    return state.data->m.tr_at( position ).id.id() == target;
}

bool script_mapgen_context::set_terrain_id(
    const int x, const int y, const std::string &id )
{
    require_mapgen_id( id, "Lua mapgen set_terrain_id" );
    const ter_str_id target( id );
    if( !target.is_valid() ) {
        throw std::invalid_argument(
            "Lua mapgen set_terrain_id received unknown terrain '" + id + "'" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    return state.data->m.ter_set( position, target.id() );
}

bool script_mapgen_context::set_furniture_id(
    const int x, const int y, const std::string &id )
{
    furn_id target = furn_str_id::NULL_ID().id();
    if( !id.empty() ) {
        require_mapgen_id( id, "Lua mapgen set_furniture_id" );
        const furn_str_id source( id );
        if( !source.is_valid() ) {
            throw std::invalid_argument(
                "Lua mapgen set_furniture_id received unknown furniture '" + id + "'" );
        }
        target = source.id();
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    return state.data->m.furn_set( position, target );
}

bool script_mapgen_context::set_trap_id(
    const int x, const int y, const std::string &id )
{
    trap_id target = tr_null;
    if( !id.empty() ) {
        require_mapgen_id( id, "Lua mapgen set_trap_id" );
        const trap_str_id source( id );
        if( !source.is_valid() ) {
            throw std::invalid_argument(
                "Lua mapgen set_trap_id received unknown trap '" + id + "'" );
        }
        target = source.id();
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.trap_set( position, target );
    return state.data->m.tr_at( position ).id.id() == target;
}

void script_mapgen_context::reset( const std::string &terrain_id )
{
    require_mapgen_id( terrain_id, "Lua mapgen reset" );
    const ter_str_id target( terrain_id );
    if( !target.is_valid() ) {
        throw std::invalid_argument(
            "Lua mapgen reset received unknown terrain '" + terrain_id + "'" );
    }
    context_state &state = require_write_state();
    consume( static_cast<std::size_t>( map_width ) * map_height );
    for( int y = 0; y < map_height; ++y ) {
        for( int x = 0; x < map_width; ++x ) {
            const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
            state.data->m.i_clear( position );
            state.data->m.clear_fields( position );
            state.data->m.trap_set( position, tr_null );
            state.data->m.furn_set( position, furn_str_id::NULL_ID().id() );
            state.data->m.ter_set( position, target.id() );
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
