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

static const furn_str_id furn_f_console( "f_console" );

namespace cata::lua_platform
{
using namespace mapgen_detail;

void script_mapgen_context::set_item_faction(
    const int x1, const int y1, const int x2, const int y2, const std::string &faction )
{
    context_state &state = require_write_state();
    require_rectangle( point( x1, y1 ), point( x2, y2 ), "Lua mapgen set_item_faction" );
    require_mapgen_id( faction, "Lua mapgen set_item_faction" );
    const faction_id owner( faction );
    ccb::sim::WorldRuntime *const world = state.data->m.world();
    const bool valid_fac = world != nullptr && world->factions() != nullptr ?
                           world->factions()->is_valid( owner ) :
                           npc_factions::is_valid( owner );
    if( !valid_fac ) {
        throw std::invalid_argument( "Lua mapgen set_item_faction requires an existing faction" );
    }
    // Reserve the whole operation before changing ownership. Only ground stacks are
    // touched: unlike map::apply_faction_ownership, this cannot mutate vehicles.
    std::size_t cost = 0;
    for( int y = y1; y <= y2; ++y ) {
        for( int x = x1; x <= x2; ++x ) {
            cost += 1 + state.data->m.i_at( bounded_position( state, point( x, y ) ) ).size();
        }
    }
    consume( cost );
    for( int y = y1; y <= y2; ++y ) {
        for( int x = x1; x <= x2; ++x ) {
            for( item &entry : state.data->m.i_at( bounded_position( state, point( x, y ) ) ) ) {
                entry.set_owner( owner );
            }
        }
    }
}

void script_mapgen_context::place_item(
    const int x, const int y, const std::string &item_id,
    const int quantity, const int charges, const std::string &faction_id )
{
    require_mapgen_id( item_id, "Lua mapgen place_item" );
    const itype_id type( item_id );
    if( !item::type_is_defined( type ) ) {
        throw std::invalid_argument(
            "Lua mapgen place_item received unknown item '" + item_id + "'" );
    }
    if( quantity <= 0 || quantity > 10000 || charges < 0 ) {
        throw std::invalid_argument(
            "Lua mapgen place_item quantity or charges are outside native limits" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( static_cast<std::size_t>( quantity ) );
    state.data->m.spawn_item(
        position, type, static_cast<unsigned>( quantity ), charges,
        calendar::start_of_cataclysm_for( state.data != nullptr ? state.data->m.world() : nullptr ),
        0, {}, "", faction_id );
}

void script_mapgen_context::place_item_group(
    const int x1, const int y1, const int x2, const int y2,
    const std::string &group_id, const int chance,
    const std::string &faction_id )
{
    require_rectangle( point( x1, y1 ), point( x2, y2 ), "Lua mapgen place_item_group" );
    require_mapgen_id( group_id, "Lua mapgen place_item_group" );
    const item_group_id group( group_id );
    if( !item_group::group_is_defined( group ) || chance <= 0 || chance > 100 ) {
        throw std::invalid_argument(
            "Lua mapgen place_item_group requires a known group and chance from 1 to 100" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms start = bounded_position( state, point( x1, y1 ) );
    const tripoint_bub_ms end = bounded_position( state, point( x2, y2 ) );
    consume( static_cast<std::size_t>( x2 - x1 + 1 ) *
             static_cast<std::size_t>( y2 - y1 + 1 ) );
    state.data->m.place_items( group, chance, start, end, true,
                               calendar::start_of_cataclysm_for(
                                   state.data != nullptr ? state.data->m.world() : nullptr ),
                               0, 0, faction_id );
}

void script_mapgen_context::place_liquid(
    const int x, const int y, const std::string &item_id, const int charges )
{
    if( charges <= 0 ) {
        throw std::invalid_argument( "Lua mapgen liquid charges must be positive" );
    }
    place_item( x, y, item_id, 1, charges, "" );
}

void script_mapgen_context::place_toilet(
    const int x, const int y, const int charges )
{
    if( charges < 0 ) {
        throw std::invalid_argument( "Lua mapgen toilet charges cannot be negative" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    if( charges == 0 ) {
        state.data->m.place_toilet( position );
    } else {
        state.data->m.place_toilet( position, charges );
    }
}

bool script_mapgen_context::add_field(
    const int x, const int y, const std::string &field_id,
    const int intensity, const std::int64_t age_turns )
{
    require_mapgen_id( field_id, "Lua mapgen add_field" );
    const field_type_str_id source( field_id );
    if( !source.is_valid() || intensity <= 0 || intensity > 100 ||
        age_turns < 0 || age_turns > INT64_C( 1000000000000 ) ) {
        throw std::invalid_argument(
            "Lua mapgen add_field received an unknown field or invalid intensity/age" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    return state.data->m.add_field(
               position, source.id(), intensity,
               time_duration::from_turns( age_turns ), false );
}

bool script_mapgen_context::remove_field(
    const int x, const int y, const std::string &field_id )
{
    require_mapgen_id( field_id, "Lua mapgen remove_field" );
    const field_type_str_id source( field_id );
    if( !source.is_valid() ) {
        throw std::invalid_argument(
            "Lua mapgen remove_field received unknown field '" + field_id + "'" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    const field_type_id type = source.id();
    const bool existed = state.data->m.get_field( position, type ) != nullptr;
    state.data->m.remove_field( position, type );
    return existed;
}

void script_mapgen_context::place_vending_machine(
    const int x, const int y, const std::string &item_group_name,
    const bool reinforced, const bool lootable,
    const bool powered, const bool networked )
{
    require_mapgen_id( item_group_name, "Lua mapgen place_vending_machine" );
    const item_group_id group( item_group_name );
    if( !item_group::group_is_defined( group ) ) {
        throw std::invalid_argument(
            "Lua mapgen place_vending_machine received unknown item group '" +
            item_group_name + "'" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.furn_set( position, furn_str_id::NULL_ID().id() );
    state.data->m.place_vending(
        position, group, reinforced, lootable, powered, networked );
}

void script_mapgen_context::place_gas_pump(
    const int x, const int y, const int charges,
    const std::string &fuel_id )
{
    if( charges <= 0 || charges > 1000000000 ) {
        throw std::invalid_argument(
            "Lua mapgen gas pump charges must be within 1..1000000000" );
    }
    std::optional<itype_id> fuel;
    if( !fuel_id.empty() ) {
        require_mapgen_id( fuel_id, "Lua mapgen place_gas_pump" );
        fuel.emplace( fuel_id );
        if( !item::type_is_defined( *fuel ) ) {
            throw std::invalid_argument(
                "Lua mapgen place_gas_pump received unknown fuel '" + fuel_id + "'" );
        }
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.furn_set( position, furn_str_id::NULL_ID().id() );
    if( fuel ) {
        state.data->m.place_gas_pump( position, charges, *fuel );
    } else {
        state.data->m.place_gas_pump( position, charges );
    }
}

void script_mapgen_context::place_monster_group(
    const int x1, const int y1, const int x2, const int y2,
    const std::string &group_id, const int chance, const double density,
    const bool individual, const bool friendly, const std::string &name,
    const bool mission_target )
{
    require_rectangle( point( x1, y1 ), point( x2, y2 ),
                       "Lua mapgen place_monster_group" );
    require_mapgen_id( group_id, "Lua mapgen place_monster_group" );
    const mongroup_id group( group_id );
    if( !group.is_valid() || chance <= 0 || chance > 1000000 ||
        !std::isfinite( density ) || density < -1.0 || density > 1000000.0 ||
        name.size() > 4096 || name.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "Lua mapgen place_monster_group received invalid group, chance, density, or name" );
    }
    context_state &state = require_write_state();
    consume( static_cast<std::size_t>( x2 - x1 + 1 ) *
             static_cast<std::size_t>( y2 - y1 + 1 ) );
    int mission_id = -1;
    if( mission_target && state.data->mission() != nullptr ) {
        mission_id = state.data->mission()->get_id();
    }
    const float selected_density = density < 0.0 ?
                                   state.data->monster_density() : static_cast<float>( density );
    state.data->m.place_spawns(
        group, chance, point_bub_ms( x1, y1 ), point_bub_ms( x2, y2 ),
        state.data->zlevel(), selected_density, individual, friendly,
        name.empty() ? std::nullopt : std::optional<std::string>( name ),
        mission_id );
}

void script_mapgen_context::place_monster(
    const int x, const int y, const std::string &monster_id,
    const int count, const bool friendly, const std::string &name,
    const bool mission_target )
{
    require_mapgen_id( monster_id, "Lua mapgen place_monster" );
    const mtype_id type( monster_id );
    if( !type.is_valid() || count <= 0 || count > 10000 ||
        name.size() > 4096 || name.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "Lua mapgen place_monster received invalid monster, count, or name" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( static_cast<std::size_t>( count ) );
    int mission_id = -1;
    if( mission_target && state.data->mission() != nullptr ) {
        mission_id = state.data->mission()->get_id();
    }
    state.data->m.add_spawn(
        type, count, position, friendly, -1, mission_id,
        name.empty() ? std::nullopt : std::optional<std::string>( name ) );
}

void script_mapgen_context::place_corpse(
    const int x, const int y, const std::string &monster_id,
    const int age_days )
{
    require_mapgen_id( monster_id, "Lua mapgen place_corpse" );
    const mtype_id type( monster_id );
    if( !type.is_valid() || age_days < 0 || age_days > 1000000 ) {
        throw std::invalid_argument(
            "Lua mapgen place_corpse received invalid monster or age" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    const ccb::sim::WorldRuntime *const wr = state.data != nullptr ? state.data->m.world() : nullptr;
    const std::int64_t corpse_turn =
        to_turn<std::int64_t>( calendar::now( wr ) ) -
        static_cast<std::int64_t>( age_days ) * to_turns<std::int64_t>( 1_days );
    const std::int64_t earliest_turn =
        to_turn<std::int64_t>( calendar::start_of_cataclysm_for( wr ) );
    const time_point corpse_time = time_point::from_turn(
                                       static_cast<int>( std::max( corpse_turn,
                                           earliest_turn ) ) );
    item corpse = item::make_corpse(
                      type, corpse_time );
    state.data->m.add_item_or_charges( position, corpse );
}

void script_mapgen_context::place_corpse_from_group(
    const int x, const int y, const std::string &group_id,
    const int age_days )
{
    require_mapgen_id( group_id, "Lua mapgen place_corpse_from_group" );
    const mongroup_id group( group_id );
    if( !group.is_valid() || age_days < 0 || age_days > 1000000 ) {
        throw std::invalid_argument(
            "Lua mapgen place_corpse_from_group received invalid group or age" );
    }
    const std::vector<mtype_id> types =
        MonsterGroupManager::GetMonstersFromGroup( group, true );
    if( types.empty() ) {
        return;
    }
    const int selected = random_int( 0, static_cast<int>( types.size() ) - 1 );
    place_corpse( x, y, types[static_cast<std::size_t>( selected )].str(), age_days );
}

void script_mapgen_context::make_rubble(
    const int x, const int y, const std::string &furniture_id,
    const bool items, const std::string &floor_terrain_id,
    const bool overwrite )
{
    const std::string rubble_name = furniture_id.empty() ? "f_rubble" : furniture_id;
    const std::string floor_name = floor_terrain_id.empty() ? "t_dirt" : floor_terrain_id;
    const furn_str_id rubble( rubble_name );
    const ter_str_id floor( floor_name );
    if( !rubble.is_valid() || !floor.is_valid() ) {
        throw std::invalid_argument(
            "Lua mapgen make_rubble received unknown furniture or terrain" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.make_rubble(
        position, rubble.id(), items, floor.id(), overwrite );
}

bool script_mapgen_context::place_computer(
    const int x, const int y, const std::string &name,
    const int security, const std::string &access_denied,
    const bool mission_target )
{
    if( name.empty() || name.size() > 4096 || name.find( '\0' ) != std::string::npos ||
        access_denied.size() > 4096 || access_denied.find( '\0' ) != std::string::npos ||
        security < -1000000 || security > 1000000 ) {
        throw std::invalid_argument(
            "Lua mapgen computer name, access message, or security is invalid" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.furn_set( position, furn_f_console.id() );
    computer *const placed = state.data->m.add_computer( position, name, security );
    if( placed == nullptr ) {
        return false;
    }
    if( !access_denied.empty() ) {
        placed->set_access_denied_msg( access_denied );
    }
    if( mission_target && state.data->mission() != nullptr ) {
        placed->set_mission( state.data->mission()->get_id() );
    }
    return true;
}

void script_mapgen_context::add_computer_option(
    const int x, const int y, const std::string &name,
    const std::string &action, const int security )
{
    const std::optional<computer_action> parsed =
        computer_action_from_ident( action );
    if( name.empty() || name.size() > 4096 || name.find( '\0' ) != std::string::npos ||
        !parsed || security < -1000000 || security > 1000000 ) {
        throw std::invalid_argument(
            "Lua mapgen computer option name, action, or security is invalid" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    computer *const target = state.data->m.computer_at( position );
    if( target == nullptr ) {
        throw std::runtime_error( "Lua mapgen computer option has no computer at target" );
    }
    target->add_option( name, *parsed, security );
}

void script_mapgen_context::add_computer_failure(
    const int x, const int y, const std::string &failure )
{
    const std::optional<computer_failure_type> parsed =
        computer_failure_from_ident( failure );
    if( !parsed ) {
        throw std::invalid_argument(
            "Lua mapgen computer failure id is invalid" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    computer *const target = state.data->m.computer_at( position );
    if( target == nullptr ) {
        throw std::runtime_error( "Lua mapgen computer failure has no computer at target" );
    }
    target->add_failure( *parsed );
}

void script_mapgen_context::add_computer_eoc(
    const int, const int, const std::string &eoc_id )
{
    require_mapgen_id( eoc_id, "Lua mapgen add_computer_eoc" );
    require_write_state();
}

void script_mapgen_context::set_computer_access_handler(
    const int x, const int y, const std::string &handler_id )
{
    require_mapgen_id( handler_id, "Lua mapgen set_computer_access_handler" );
    context_state &state = require_write_state();
    if( state.platform_mod_id.empty() ) {
        throw std::runtime_error(
            "Lua mapgen computer handlers require a Lua-first Platform owner" );
    }
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    computer *const target = state.data->m.computer_at( position );
    if( target == nullptr ) {
        throw std::runtime_error(
            "Lua mapgen computer handler has no computer at target" );
    }
    target->set_platform_access_handler( state.platform_mod_id, handler_id );
}

void script_mapgen_context::add_computer_chat_topic(
    const int x, const int y, const std::string &topic_id )
{
    require_mapgen_id( topic_id, "Lua mapgen add_computer_chat_topic" );
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    computer *const target = state.data->m.computer_at( position );
    if( target == nullptr ) {
        throw std::runtime_error( "Lua mapgen computer topic has no computer at target" );
    }
    target->add_chat_topic( topic_id );
}

void script_mapgen_context::place_sealed_item(
    const int x, const int y, const std::string &furniture_id,
    const std::string &item_id, const int quantity, const int charges,
    const std::string &item_group_name, const int item_group_chance,
    const std::string &faction_id )
{
    require_mapgen_id( furniture_id, "Lua mapgen place_sealed_item" );
    const furn_str_id furniture( furniture_id );
    if( !furniture.is_valid() || ( item_id.empty() && item_group_name.empty() ) ||
        quantity < 0 || quantity > 10000 || charges < 0 ||
        item_group_chance <= 0 || item_group_chance > 100 ) {
        throw std::invalid_argument(
            "Lua mapgen sealed item furniture, content, quantity, charges, or chance is invalid" );
    }
    std::optional<itype_id> item_type;
    if( !item_id.empty() ) {
        require_mapgen_id( item_id, "Lua mapgen place_sealed_item item" );
        item_type.emplace( item_id );
        if( !item::type_is_defined( *item_type ) || quantity == 0 ) {
            throw std::invalid_argument(
                "Lua mapgen sealed item received an unknown item or zero quantity" );
        }
    }
    std::optional<item_group_id> group;
    if( !item_group_name.empty() ) {
        require_mapgen_id( item_group_name, "Lua mapgen place_sealed_item group" );
        group.emplace( item_group_name );
        if( !item_group::group_is_defined( *group ) ) {
            throw std::invalid_argument(
                "Lua mapgen sealed item received an unknown item group" );
        }
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    const std::size_t cost = item_type ? static_cast<std::size_t>( quantity ) : 1;
    consume( cost + ( group ? 1 : 0 ) );
    state.data->m.furn_set( position, furn_str_id::NULL_ID().id() );
    const ccb::sim::WorldRuntime *const wr = state.data != nullptr ? state.data->m.world() : nullptr;
    if( item_type ) {
        state.data->m.spawn_item(
            position, *item_type, static_cast<unsigned>( quantity ), charges,
            calendar::start_of_cataclysm_for( wr ), 0, {}, "", faction_id );
    }
    if( group ) {
        state.data->m.place_items(
            *group, item_group_chance, position, position, true,
            calendar::start_of_cataclysm_for( wr ), 0, 0, faction_id );
    }
    state.data->m.furn_set( position, furniture.id() );
}

void script_mapgen_context::place_sign(
    const int x, const int y, const std::string &text,
    const std::string &furniture_id )
{
    if( text.empty() || text.size() > 4096 || text.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "Lua mapgen sign text is invalid" );
    }
    const std::string target_id = furniture_id.empty() ? "f_sign" : furniture_id;
    const furn_str_id target( target_id );
    if( !target.is_valid() ) {
        throw std::invalid_argument(
            "Lua mapgen place_sign received unknown furniture '" + target_id + "'" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    state.data->m.furn_set( position, target.id() );
    state.data->m.set_signage( position, text );
}

void script_mapgen_context::set_graffiti(
    const int x, const int y, const std::string &text )
{
    if( text.size() > 4096 || text.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "Lua mapgen graffiti text is invalid" );
    }
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    if( text.empty() ) {
        state.data->m.delete_graffiti( position );
    } else {
        state.data->m.set_graffiti( position, text );
    }
}

[[noreturn]] void script_mapgen_context::place_zone(
    const int, const int, const int, const int,
    const std::string_view, const std::string_view,
    const std::string_view, const std::string_view )
{
    reject_external_mutation();
}

[[noreturn]] std::int64_t script_mapgen_context::place_npc(
    const int, const int, const std::string_view,
    const std::string_view )
{
    reject_external_mutation();
}

[[noreturn]] std::int64_t script_mapgen_context::place_npc_configured(
    const int, const int, const std::string_view,
    const std::string_view, const std::vector<std::string> &, const bool )
{
    reject_external_mutation();
}

[[noreturn]] bool script_mapgen_context::place_vehicle(
    const int, const int, const std::string_view,
    const int, const int, const int, const std::string_view )
{
    reject_external_mutation();
}

[[noreturn]] void script_mapgen_context::apply_faction_ownership(
    const int, const int, const int, const int,
    const std::string_view )
{
    reject_external_mutation();
}

[[noreturn]] void script_mapgen_context::transform(
    const int, const int, const int, const int,
    const std::string_view )
{
    reject_external_mutation();
}

[[noreturn]] std::size_t script_mapgen_context::remove_vehicles(
    const int, const int, const int, const int,
    const std::vector<std::string> & )
{
    reject_external_mutation();
}

[[noreturn]] std::size_t script_mapgen_context::remove_npcs(
    const std::string_view, const std::string_view )
{
    reject_external_mutation();
}

[[noreturn]] void script_mapgen_context::remove_all(
    const int, const int, const int, const int )
{
    reject_external_mutation();
}

void script_mapgen_context::queue_point(
    const std::string &name, const int x, const int y )
{
    require_mapgen_id( name, "Lua mapgen queue_point" );
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    consume( 1 );
    queue_mapgen_point( name, state.data->m.get_abs( position ) );
}

void script_mapgen_context::queue_npc(
    const int x, const int y, const std::string &template_id, const std::string &unique_id )
{
    context_state &state = require_write_state();
    const tripoint_bub_ms position = bounded_position( state, point( x, y ) );
    require_mapgen_id( template_id, "Lua mapgen queue_npc" );
    if( !unique_id.empty() ) {
        require_mapgen_id( unique_id, "Lua mapgen queue_npc unique_id" );
    }
    const npc_template_id type( template_id );
    if( !type.is_valid() || state.npcs.size() >= 128 ) {
        throw std::invalid_argument( "Lua mapgen queue_npc requires a known template and at most 128 NPCs" );
    }
    consume( 1 );
    state.npcs.push_back( { position, type, unique_id } );
}

void script_mapgen_context::queue_zone(
    const int x1, const int y1, const int x2, const int y2,
    const std::string &zone_type, const std::string &faction,
    const std::string &name, const std::string &filter )
{
    context_state &state = require_write_state();
    require_rectangle( point( x1, y1 ), point( x2, y2 ), "Lua mapgen queue_zone" );
    const tripoint_bub_ms start = bounded_position( state, point( x1, y1 ) );
    const tripoint_bub_ms end = bounded_position( state, point( x2, y2 ) );
    const zone_type_id type( zone_type );
    const faction_id owner( faction );
    ccb::sim::WorldRuntime *const world = state.data->m.world();
    const bool valid_fac = world != nullptr && world->factions() != nullptr ?
                           world->factions()->is_valid( owner ) :
                           npc_factions::is_valid( owner );
    if( !type.is_valid() || !valid_fac || state.zones.size() >= 128 ||
        name.size() > 4096 || name.find( '\0' ) != std::string::npos ||
        filter.size() > 4096 || filter.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "Lua mapgen queue_zone has invalid type, faction, text or count" );
    }
    auto options = zone_options::create( type );
    if( !filter.empty() ) {
        if( options->options_kind() != zone_options_kind::loot ) {
            throw std::invalid_argument( "Lua mapgen queue_zone filter requires a custom loot zone" );
        }
        options->set_mark_value( filter );
    }
    consume( 1 );
    state.zones.push_back( { state.data->m.get_abs( start ), state.data->m.get_abs( end ),
                             type, owner, name, std::move( options ) } );
}

// NOLINTEND(cata-xy)

void script_mapgen_context::fill_groundcover()
{
    context_state &state = require_write_state();
    consume(
        static_cast<std::size_t>( map_width ) *
        static_cast<std::size_t>( map_height ) );
    state.data->fill_groundcover();
}

[[noreturn]] void script_mapgen_context::nest(
    const std::string_view, const int, const int )
{
    reject_external_mutation();
}

[[noreturn]] void script_mapgen_context::generate( const std::string_view )
{
    reject_external_mutation();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
