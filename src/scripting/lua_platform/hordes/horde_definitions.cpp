#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_hordes.h"

#include "domains/systems/enums.h"
extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/horde_map.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/hordes/hordes_internal.h"

namespace cata::lua_platform::hordes_detail
{
std::string legacy_behavior_name(
    const mongroup::horde_behaviour behavior )
{
    switch( behavior ) {
        case mongroup::horde_behaviour::none:
            return "none";
        case mongroup::horde_behaviour::city:
            return "city";
        case mongroup::horde_behaviour::roam:
            return "roam";
        case mongroup::horde_behaviour::nemesis:
            return "nemesis";
        case mongroup::horde_behaviour::last:
            break;
    }
    throw std::invalid_argument( "unknown legacy horde behavior" );
}

mongroup::horde_behaviour require_legacy_behavior(
    const std::string &requested,
    const std::string &api_name )
{
    for( const mongroup::horde_behaviour behavior : {
             mongroup::horde_behaviour::none,
             mongroup::horde_behaviour::city,
             mongroup::horde_behaviour::roam,
             mongroup::horde_behaviour::nemesis
         } ) {
        if( legacy_behavior_name( behavior ) == requested ) {
            return behavior;
        }
    }
    throw std::invalid_argument(
        api_name + " received unknown behavior '" + requested + "'" );
}

std::string holiday_name( const holiday event )
{
    switch( event ) {
        case holiday::none:
            return "none";
        case holiday::new_year:
            return "new_year";
        case holiday::easter:
            return "easter";
        case holiday::independence_day:
            return "independence_day";
        case holiday::halloween:
            return "halloween";
        case holiday::thanksgiving:
            return "thanksgiving";
        case holiday::christmas:
            return "christmas";
        case holiday::num_holiday:
            return "any";
    }
    return "unknown";
}

sol::table string_page(
    sol::state_view lua,
    const std::vector<std::string> &values,
    const std::size_t limit )
{
    const std::size_t returned =
        std::min( values.size(), limit );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] = values[index];
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = values.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < values.size();
    return result;
}

sol::table snapshot_group_entry(
    sol::state_view lua,
    const MonsterGroupEntry &entry )
{
    sol::table result = lua.create_table();
    result["kind"] = entry.is_group() ?
                     "group" : "monster";
    if( entry.is_group() ) {
        result["id"] = script_game_id(
                           "monster_group",
                           entry.group.str() );
    } else {
        result["id"] = script_game_id(
                           "monster",
                           entry.mtype.str() );
    }
    result["frequency"] = entry.frequency;
    result["cost_multiplier"] =
        entry.cost_multiplier;
    result["pack_minimum"] =
        entry.pack_minimum;
    result["pack_maximum"] =
        entry.pack_maximum;
    result["starts"] =
        script_time_duration::from_native(
            entry.starts );
    result["ends"] =
        script_time_duration::from_native(
            entry.ends );
    result["lasts_forever"] =
        entry.lasts_forever();
    result["event"] =
        holiday_name( entry.event );
    result["conditions"] = string_page(
                               lua, entry.conditions,
                               maximum_conditions );
    return result;
}

sol::table snapshot_group_definition(
    sol::state_view lua,
    const MonsterGroup &definition,
    const page_options &options )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "monster_group",
                       definition.id.str() );
    if( definition.defaultMonster.is_null() ) {
        result["default_monster"] = sol::nil;
    } else {
        result["default_monster"] =
            script_game_id(
                "monster",
                definition.defaultMonster.str() );
    }
    result["is_animal"] = definition.is_animal;
    result["replace_monster_group"] =
        definition.replace_monster_group;
    if( definition.new_monster_group.is_null() ) {
        result["new_monster_group"] = sol::nil;
    } else {
        result["new_monster_group"] =
            script_game_id(
                "monster_group",
                definition.new_monster_group.str() );
    }
    result["replacement_time"] =
        script_time_duration::from_native(
            definition.monster_group_time );
    result["safe"] = definition.is_safe;
    result["frequency_total"] =
        definition.freq_total;

    const std::size_t offset =
        std::min(
            options.offset,
            definition.monsters.size() );
    const std::size_t returned =
        std::min<std::size_t>(
            definition.monsters.size() - offset,
            static_cast<std::size_t>(
                options.limit ) );
    sol::table entries = lua.create_table(
                             static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        entries[index + 1] =
            snapshot_group_entry(
                lua,
                definition.monsters[
                    offset + index] );
    }
    sol::table page = lua.create_table();
    page["items"] = std::move( entries );
    page["total"] =
        definition.monsters.size();
    page["offset"] = offset;
    page["limit"] = options.limit;
    page["returned"] = returned;
    page["has_more"] =
        offset + returned <
        definition.monsters.size();
    result["entries"] = std::move( page );
    return result;
}

sol::table list_group_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.hordes.definitions";
    const page_options options =
        read_page_options(
            requested, std::string( api_name ) );
    const std::map<mongroup_id, MonsterGroup> &definitions =
        MonsterGroupManager::Get_all_Groups();
    const std::size_t offset =
        std::min( options.offset, definitions.size() );
    const std::size_t returned =
        std::min<std::size_t>(
            definitions.size() - offset,
            static_cast<std::size_t>(
                options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    auto entry = definitions.begin();
    std::advance(
        entry,
        static_cast<std::ptrdiff_t>( offset ) );
    for( std::size_t index = 0;
         index < returned; ++index, ++entry ) {
        sol::table value = state.create_table();
        value["id"] = script_game_id(
                          "monster_group",
                          entry->first.str() );
        value["default_monster"] =
            entry->second.defaultMonster.is_null() ?
            sol::make_object( state, sol::nil ) :
            sol::make_object(
                state,
                script_game_id(
                    "monster",
                    entry->second.defaultMonster.str() ) );
        value["entries"] =
            entry->second.monsters.size();
        value["is_animal"] =
            entry->second.is_animal;
        value["safe"] =
            entry->second.is_safe;
        items[index + 1] = std::move( value );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = definitions.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < definitions.size();
    return result;
}

sol::table get_group_definition(
    sol::this_state lua,
    const script_game_id &requested_id,
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.hordes.definition";
    if( requested_id.kind() != "monster_group" ||
        !requested_id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<monster_group>" );
    }
    const page_options options =
        read_page_options(
            requested, std::string( api_name ) );
    sol::state_view state( lua );
    return snapshot_group_definition(
               state,
               MonsterGroupManager::GetMonsterGroup(
                   mongroup_id(
                       requested_id.value() ) ),
               options );
}

sol::table group_monsters(
    sol::this_state lua,
    const script_game_id &requested_group,
    const bool recursive,
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.hordes.monsters";
    if( requested_group.kind() != "monster_group" ||
        !requested_group.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<monster_group>" );
    }
    const page_options options =
        read_page_options(
            requested, std::string( api_name ), true );
    std::vector<mtype_id> monsters =
        MonsterGroupManager::GetMonstersFromGroup(
            mongroup_id( requested_group.value() ),
            recursive );
    if( !options.native_order ) {
        std::sort(
            monsters.begin(), monsters.end(),
        []( const mtype_id & lhs, const mtype_id & rhs ) {
            // IDs retain byte order independently of the UI locale.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs.str() < rhs.str();
        } );
        monsters.erase(
            std::unique(
                monsters.begin(), monsters.end() ),
            monsters.end() );
    }
    const std::size_t offset =
        std::min( options.offset, monsters.size() );
    const std::size_t returned =
        std::min<std::size_t>(
            monsters.size() - offset,
            static_cast<std::size_t>(
                options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] =
            script_game_id(
                "monster",
                monsters[offset + index].str() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["group"] = requested_group;
    result["recursive"] = recursive;
    result["total"] = monsters.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < monsters.size();
    return result;
}

bool group_contains(
    const script_game_id &requested_group,
    const script_game_id &requested_monster )
{
    constexpr std::string_view api_name =
        "services.hordes.contains";
    if( requested_group.kind() != "monster_group" ||
        !requested_group.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<monster_group>" );
    }
    if( requested_monster.kind() != "monster" ||
        !requested_monster.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<monster>" );
    }
    return MonsterGroupManager::IsMonsterInGroup(
               mongroup_id( requested_group.value() ),
               mtype_id( requested_monster.value() ) );
}

sol::table snapshot_entity(
    sol::state_view lua,
    const entity_match &match,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const horde_entity &entry = *match.entry;
    sol::table result = lua.create_table();
    result["token"] = horde_entity_token(
                          match.position, entry,
                          runtime_generation,
                          world_generation );
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            match.position.raw() );
    result["overmap_position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::overmap_terrain,
            project_to<coords::omt>(
                match.position ).raw() );
    result["monster"] = script_game_id(
                            "monster",
                            entry.get_type()->id.str() );
    result["name"] =
        entry.get_type()->nname();
    result["flavor"] =
        horde_flavor_name( match.flavor );
    result["active"] = entry.is_active();
    result["heavy"] =
        entry.monster_data != nullptr;
    result["destination"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            entry.destination.raw() );
    result["tracking_intensity"] =
        entry.tracking_intensity;
    result["moves"] = entry.moves;
    result["last_processed"] =
        script_time_point::from_native(
            entry.last_processed );
    return result;
}

sol::table snapshot_legacy_group(
    sol::state_view lua,
    const mongroup &group,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table result = lua.create_table();
    result["token"] = legacy_horde_token(
                          group,
                          runtime_generation,
                          world_generation );
    result["group"] = script_game_id(
                          "monster_group",
                          group.type.str() );
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::submap,
            group.abs_pos.raw() );
    result["overmap_position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::overmap_terrain,
            project_to<coords::omt>(
                group.abs_pos ).raw() );
    result["target"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::submap,
            tripoint_abs_sm(
                group.target,
                group.abs_pos.z() ).raw() );
    result["nemesis_target"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::submap,
            tripoint_abs_sm(
                group.nemesis_target,
                group.abs_pos.z() ).raw() );
    result["population"] = group.population;
    result["tracked_monsters"] =
        group.monsters.size();
    result["interest"] = group.interest;
    result["dying"] = group.dying;
    result["horde"] = group.horde;
    result["behavior"] =
        legacy_behavior_name( group.behaviour );
    result["empty"] = group.empty();
    result["safe"] = group.is_safe();
    result["average_speed"] = group.avg_speed();

    const std::size_t returned =
        std::min(
            group.monsters.size(),
            maximum_legacy_monsters );
    sol::table monsters = lua.create_table(
                              static_cast<int>( returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        const monster &entry =
            group.monsters[index];
        sol::table value = lua.create_table();
        value["id"] = script_game_id(
                          "monster",
                          entry.type->id.str() );
        value["name"] = entry.name();
        value["position"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                entry.pos_abs().raw() );
        monsters[index + 1] =
            std::move( value );
    }
    sol::table monster_page = lua.create_table();
    monster_page["items"] =
        std::move( monsters );
    monster_page["total"] =
        group.monsters.size();
    monster_page["limit"] =
        maximum_legacy_monsters;
    monster_page["returned"] = returned;
    monster_page["truncated"] =
        returned < group.monsters.size();
    result["monsters"] =
        std::move( monster_page );
    return result;
}

} // namespace cata::lua_platform::hordes_detail

#endif // CATA_ENABLE_LUA_PLATFORM
