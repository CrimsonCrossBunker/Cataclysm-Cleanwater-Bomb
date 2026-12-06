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
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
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
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/mapgen/mapgen_internal.h"

namespace cata::lua_platform
{
using namespace mapgen_detail;

mapgen_update_token::mapgen_update_token(
    const update_mapgen_id &id,
    const game_handle_runtime &runtime,
    const std::size_t world_generation ) :
    id_( id ),
    runtime_( runtime ),
    world_generation_( world_generation )
{
}

const update_mapgen_id &mapgen_update_token::native_id() const noexcept
{
    return id_;
}

script_game_id mapgen_update_token::id() const
{
    return script_game_id( "update_mapgen", id_.str() );
}

std::size_t mapgen_update_token::runtime_generation() const noexcept
{
    return runtime_.generation();
}

std::size_t mapgen_update_token::world_generation() const noexcept
{
    return world_generation_;
}

bool mapgen_update_token::owner_is_current() const noexcept
{
    return runtime_.has_live_owner();
}

bool mapgen_update_token::runtime_matches(
    const game_handle_runtime &runtime ) const noexcept
{
    return runtime_.is_active_match( runtime );
}

bool mapgen_update_token::world_matches(
    const std::size_t world_generation ) const noexcept
{
    return world_generation_ != 0 && world_generation != 0 &&
           world_generation_ == world_generation;
}

std::string mapgen_update_token::to_string() const
{
    return "MapgenUpdateToken<" + id_.str() + ":" +
           std::to_string( runtime_generation() ) + ":" +
           std::to_string( world_generation_ ) + ">";
}

bool operator==( const mapgen_update_token &lhs,
                 const mapgen_update_token &rhs ) noexcept
{
    return lhs.id_ == rhs.id_ &&
           lhs.world_generation_ == rhs.world_generation_ &&
           lhs.runtime_.same_identity( rhs.runtime_ );
}

namespace
{

void patch_add_terrain( mapgen_patch &patch, const sol::object &x, const sol::object &y,
                        const sol::object &id )
{
    const jmapgen_place where = patch_at( x, y );
    add_patch_tile<ter_str_id>( id, [&]( const auto & tile ) {
        patch.add_terrain( where, tile );
    } );
}

void patch_add_furniture( mapgen_patch &patch, const sol::object &x, const sol::object &y,
                          const sol::object &id )
{
    const jmapgen_place where = patch_at( x, y );
    add_patch_tile<furn_str_id>( id, [&]( const auto & tile ) {
        patch.add_furniture( where, tile );
    } );
}

void patch_spawn_monster( mapgen_patch &patch, const std::string &id, const sol::object &x,
                          const sol::object &y, const sol::optional<sol::table> &options )
{
    const mtype_id monster( id );
    if( !monster.is_valid() || monster.is_null() ) {
        throw std::invalid_argument( "Mapgen patch requires a valid monster type" );
    }
    jmapgen_place where = patch_at( x, y );
    jmapgen_int chance( 100 );
    bool one_or_none = true;
    if( options ) {
        const sol::object repeats = options->raw_get<sol::object>( "repetitions" );
        const sol::object odds = options->raw_get<sol::object>( "chance" );
        if( repeats.valid() ) {
            where.repeat = patch_range( repeats, 0, std::numeric_limits<std::int16_t>::max(),
                                        "repetitions" );
            one_or_none = false;
        }
        if( odds.valid() ) {
            chance = patch_range( odds, 1, 100, "monster spawn chance" );
        }
    }
    patch.add_monster( where, monster, chance, one_or_none );
}

void patch_spawn_npc( mapgen_patch &patch, const std::string &id, const sol::object &x,
                      const sol::object &y, const sol::optional<sol::table> &options )
{
    const npc_template_id npc( id );
    if( !npc.is_valid() ) {
        throw std::invalid_argument( "Mapgen patch requires a valid NPC template" );
    }
    jmapgen_place where = patch_at( x, y );
    bool target = false;
    std::string unique_id;
    if( options ) {
        const sol::object repetitions = options->raw_get<sol::object>( "repetitions" );
        if( repetitions.valid() ) {
            where.repeat = patch_range( repetitions, 0, std::numeric_limits<std::int16_t>::max(),
                                        "repetitions" );
        }
        target = options->get_or( "mission_target", false );
        unique_id = options->get_or( "unique_id", std::string() );
    }
    patch.add_npc( where, npc, target, unique_id );
}

void patch_remove_npc( mapgen_patch &patch, const std::string &id, const std::string &unique_id )
{
    const npc_template_id npc( id );
    if( !npc.is_valid() || unique_id.empty() ) {
        throw std::invalid_argument(
            "Mapgen patch removal requires a valid NPC template and unique id" );
    }
    patch.remove_npc( npc, unique_id );
}

void patch_clear_items( mapgen_patch &patch, const int x1, const int y1,
                        const int x2, const int y2 )
{
    patch.clear_items( point( x1, y1 ), point( x2, y2 ) );
}

void patch_set_faction_owner( mapgen_patch &patch, const std::string &faction,
                              const sol::object &x, const sol::object &y,
                              ccb::sim::WorldRuntime *const world )
{
    const faction_id owner( faction );
    const bool valid_fac = world != nullptr && world->factions() != nullptr ?
                           world->factions()->is_valid( owner ) :
                           npc_factions::is_valid( owner );
    if( !valid_fac ) {
        throw std::invalid_argument( "Mapgen patch requires a valid faction" );
    }
    patch.set_faction_owner( patch_at( x, y ), owner );
}

void patch_place_item_group( mapgen_patch &patch, const std::string &id, const sol::object &x,
                             const sol::object &y, const sol::optional<sol::table> &options )
{
    const item_group_id group( id );
    if( !item_group::group_is_defined( group ) ) {
        throw std::invalid_argument( "Mapgen patch requires a valid item group" );
    }
    jmapgen_place where = patch_at( x, y );
    jmapgen_int chance( 100 );
    if( options ) {
        const sol::object repetitions = options->raw_get<sol::object>( "repetitions" );
        const sol::object selected_chance = options->raw_get<sol::object>( "chance" );
        if( repetitions.valid() ) {
            where.repeat = patch_range( repetitions, 0, std::numeric_limits<std::int16_t>::max(),
                                        "repetitions" );
        }
        if( selected_chance.valid() ) {
            chance = patch_range( selected_chance, 1, 100, "item group chance" );
        }
    }
    patch.add_item_group( where, group, chance );
}

void patch_stamp_named( mapgen_patch &patch, const sol::object &layouts, const sol::object &x,
                        const sol::object &y, const sol::optional<sol::object> &z )
{
    const auto choices = layouts.get_type() == sol::type::table ?
                         patch_choices<nested_mapgen_id>( layouts.as<sol::table>() ) :
    std::vector<std::pair<nested_mapgen_id, int>> {
        { patch_placement_id<nested_mapgen_id>( layouts ), 100 }
    };
    jmapgen_place where = patch_at( x, y );
    if( z ) {
        where.z = patch_stamp_height( *z );
    }
    patch.add_named_stamp( where, choices );
}

void patch_add_stamp( mapgen_patch &patch, const mapgen_patch &layout, const sol::object &x,
                      const sol::object &y, const sol::optional<sol::table> &options )
{
    jmapgen_place where = patch_at( x, y );
    int chance = 100;
    if( options ) {
        const sol::object z = options->raw_get<sol::object>( "z" );
        const sol::object selected_chance = options->raw_get<sol::object>( "chance" );
        if( z.valid() ) {
            where.z = patch_stamp_height( z );
        }
        if( selected_chance.valid() ) {
            chance = patch_integer( selected_chance, 1, 100, "stamp chance" );
        }
    }
    patch.add_stamp( where, layout, chance );
}

void install_mapgen_service_functions(
    sol::table &mapgen,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    mapgen.set_function( "patch", [require_read]() {
        require_read();
        return mapgen_patch();
    } );
    mapgen.set_function(
        "update_token",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state state, const script_game_id & id ) {
        require_read();
        sol::state_view lua_state( state );
        if( id.kind() != "update_mapgen" || !id.is_valid() ||
            !has_update_mapgen_for( update_mapgen_id( id.value() ) ) ) {
            return make_game_error_result( lua_state, {
                "invalid_id",
                "services.mapgen.update_token requires an existing "
                "GameId<update_mapgen>"
            } );
        }
        const update_mapgen_id native_id( id.value() );
        return make_game_value_result(
                   lua_state,
                   sol::make_object(
                       lua_state,
                       mapgen_update_token(
                           native_id, current_runtime_generation(),
                           current_world_generation() ) ) );
    } );
    mapgen.set_function(
        "apply",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const sol::object & target,
    const sol::object & update, const sol::optional<sol::object> &options ) {
        return apply_mapgen_update(
                   state, target, update, options,
                   current_runtime_generation(),
                   current_world_generation(), require_write );
    } );
    mapgen.set_function(
        "run_update",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const sol::object & target, const sol::object & update,
    const sol::optional<sol::object> &options ) {
        return run_mapgen_update(
                   state, target, update, options,
                   current_runtime_generation(),
                   current_world_generation(), require_write );
    } );
    mapgen.set_function(
        "schedule_update",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const sol::object & target, const sol::object & update,
            const script_time_duration & delay,
    const sol::optional<std::string> &key ) {
        return schedule_mapgen_update(
                   state, target, update, delay, key,
                   current_runtime_generation(),
                   current_world_generation(), require_write );
    } );
}

} // namespace

void install_mapgen_service_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<mapgen_update_token>(
        "MapgenUpdateToken", sol::no_constructor,
        "id", sol::property( &mapgen_update_token::id ),
        "runtime_generation",
        sol::property( &mapgen_update_token::runtime_generation ),
        "world_generation",
        sol::property( &mapgen_update_token::world_generation ),
        "owner_is_current", &mapgen_update_token::owner_is_current,
        "is_valid",
        [current_runtime_generation, current_world_generation, require_read](
    const mapgen_update_token & token ) {
        require_read();
        return !validate_mapgen_update_token(
                   token, current_runtime_generation(),
                   current_world_generation() ).has_value();
    },
    sol::meta_function::to_string,
    &mapgen_update_token::to_string,
    sol::meta_function::equal_to,
    []( const mapgen_update_token & lhs, const mapgen_update_token & rhs ) {
        return lhs == rhs;
    } );

    sol::object existing_mapgen = services["mapgen"];
    sol::table mapgen = existing_mapgen.is<sol::table>() ?
                        existing_mapgen.as<sol::table>() :
                        lua.create_table();
    lua.new_usertype<mapgen_patch>(
        "MapgenPatch", sol::no_constructor,
        "keep_orientation", &mapgen_patch::keep_orientation,
        "preserve_tile_contents", &mapgen_patch::preserve_tile_contents,
        "erase_before_terrain", &mapgen_patch::erase_before_terrain,
        "terrain", &patch_add_terrain,
        "furniture", &patch_add_furniture,
        "spawn_group", &add_patch_monster_group,
        "spawn_monster", &patch_spawn_monster,
        "spawn_npc", &patch_spawn_npc,
        "remove_npc", &patch_remove_npc,
        "clear_items", &patch_clear_items,
        "set_faction_owner",
        [current_runtime_generation]( mapgen_patch & patch, const std::string & faction,
                                       const sol::object & x, const sol::object & y ) {
            patch_set_faction_owner(
                patch, faction, x, y,
                current_runtime_generation().world_runtime() );
        },
        "place_item_group", &patch_place_item_group,
        "stamp_named", &patch_stamp_named,
        "stamp", &patch_add_stamp );

    install_mapgen_service_functions(
        mapgen, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["mapgen"] = std::move( mapgen );
}

void install_script_mapgen_context_api( sol::state &lua )
{
    lua.new_usertype<script_mapgen_context>(
        "ScriptMapgenContext", sol::no_constructor,
        "valid", &script_mapgen_context::valid,
        "operations_used", &script_mapgen_context::operations_used,
        "operations_remaining", &script_mapgen_context::operations_remaining,
        "id", &script_mapgen_context::id,
        "north", &script_mapgen_context::north,
        "east", &script_mapgen_context::east,
        "south", &script_mapgen_context::south,
        "west", &script_mapgen_context::west,
        "neast", &script_mapgen_context::neast,
        "seast", &script_mapgen_context::seast,
        "swest", &script_mapgen_context::swest,
        "nwest", &script_mapgen_context::nwest,
        "above", &script_mapgen_context::above,
        "below", &script_mapgen_context::below,
        "get_nesw", &script_mapgen_context::get_nesw,
        "zlevel", &script_mapgen_context::zlevel,
        "get_direction", &script_mapgen_context::get_direction,
        "set_dir", &script_mapgen_context::set_dir,
        "get_rotation", &script_mapgen_context::get_rotation,
        "get_rot_suffix", &script_mapgen_context::get_rot_suffix,
        "random_int", &script_mapgen_context::random_int,
        "random_chance", &script_mapgen_context::random_chance,
        "terrain_at", &script_mapgen_context::terrain_at,
        "furniture_at", &script_mapgen_context::furniture_at,
        "trap_at", &script_mapgen_context::trap_at,
        "set_terrain", &script_mapgen_context::set_terrain,
        "set_furniture", &script_mapgen_context::set_furniture,
        "set_trap", &script_mapgen_context::set_trap,
        "set_terrain_id", &script_mapgen_context::set_terrain_id,
        "set_furniture_id", &script_mapgen_context::set_furniture_id,
        "set_trap_id", &script_mapgen_context::set_trap_id,
        "reset", &script_mapgen_context::reset,
        "set_item_faction", &script_mapgen_context::set_item_faction,
        "place_item", &script_mapgen_context::place_item,
        "place_item_group", &script_mapgen_context::place_item_group,
        "place_liquid", &script_mapgen_context::place_liquid,
        "place_toilet", &script_mapgen_context::place_toilet,
        "add_field", &script_mapgen_context::add_field,
        "remove_field", &script_mapgen_context::remove_field,
        "place_vending_machine", &script_mapgen_context::place_vending_machine,
        "place_gas_pump", &script_mapgen_context::place_gas_pump,
        "place_monster_group", &script_mapgen_context::place_monster_group,
        "place_monster", &script_mapgen_context::place_monster,
        "place_corpse", &script_mapgen_context::place_corpse,
        "place_corpse_from_group", &script_mapgen_context::place_corpse_from_group,
        "make_rubble", &script_mapgen_context::make_rubble,
        "place_computer", &script_mapgen_context::place_computer,
        "add_computer_option", &script_mapgen_context::add_computer_option,
        "add_computer_failure", &script_mapgen_context::add_computer_failure,
        "add_computer_eoc", &script_mapgen_context::add_computer_eoc,
        "set_computer_access_handler",
        &script_mapgen_context::set_computer_access_handler,
        "add_computer_chat_topic", &script_mapgen_context::add_computer_chat_topic,
        "place_sealed_item", &script_mapgen_context::place_sealed_item,
        "place_sign", &script_mapgen_context::place_sign,
        "set_graffiti", &script_mapgen_context::set_graffiti,
        "queue_point", &script_mapgen_context::queue_point,
        "queue_npc", &script_mapgen_context::queue_npc,
        "queue_zone", &script_mapgen_context::queue_zone,
        "fill_groundcover", &script_mapgen_context::fill_groundcover );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
