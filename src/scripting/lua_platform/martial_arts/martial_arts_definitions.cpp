#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_martial_arts.h"

#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/character/martialarts.h"
#include "domains/systems/ret_val.h"

#include "scripting/lua_platform/martial_arts/martial_arts_internal.h"

namespace cata::lua_platform::martial_arts_detail
{
namespace
{
constexpr int default_definition_limit = 64;
constexpr int maximum_definition_limit = 256;
constexpr int maximum_definition_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr std::size_t maximum_nested_ids = 256;
constexpr int default_state_limit = 64;
constexpr int maximum_state_limit = 256;
constexpr int maximum_state_offset = 1000000;

struct definition_options {
    int offset = 0;
    int limit = default_definition_limit;
    std::string query;
};

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

definition_options read_definition_options(
    const sol::optional<sol::table> &requested )
{
    definition_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.query = requested->get_or(
                           "query", result.query );
    }
    if( result.offset < 0 ||
        result.offset > maximum_definition_offset ) {
        throw std::invalid_argument(
            "services.martial_arts.definitions offset "
            "must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.martial_arts.definitions limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_definition_limit );
    if( result.query.size() > maximum_query_bytes ) {
        throw std::invalid_argument(
            "services.martial_arts.definitions query exceeds 128 bytes" );
    }
    return result;
}

sol::table snapshot_definition(
    sol::state_view lua, const martialart &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "martial_art", definition.id.str() );
    result["name"] = definition.name.translated();
    result["description"] =
        definition.description.translated();
    result["priority"] = definition.priority;
    result["teachable"] = definition.teachable;
    result["learn_difficulty"] =
        definition.learn_difficulty;
    result["arm_block"] = definition.arm_block;
    result["leg_block"] = definition.leg_block;
    result["nonstandard_block"] =
        definition.nonstandard_block;
    if( definition.primary_skill.is_null() ) {
        result["primary_skill"] = sol::nil;
    } else {
        result["primary_skill"] = script_game_id(
                                      "skill",
                                      definition.primary_skill.str() );
    }
    result["strictly_unarmed"] =
        definition.strictly_unarmed;
    result["strictly_melee"] =
        definition.strictly_melee;
    result["allow_all_weapons"] =
        definition.allow_all_weapons;
    result["force_unarmed"] =
        definition.force_unarmed;
    result["prevent_weapon_blocking"] =
        definition.prevent_weapon_blocking;
    result["techniques"] = detail::make_typed_id_page(
                               lua, maximum_nested_ids, definition.techniques, "martial_art_technique" );
    result["weapons"] = detail::make_typed_id_page(
                            lua, maximum_nested_ids, definition.weapons, "item" );
    result["weapon_categories"] = detail::make_typed_id_page(
                                      lua, maximum_nested_ids, definition.weapon_category, "weapon_category" );
    return result;
}

std::vector<matype_id> matching_definitions(
    const std::string &requested_query )
{
    const std::string query = lowercase_ascii( requested_query );
    const std::vector<matype_id> all =
        all_martialart_types();
    std::vector<matype_id> result;
    result.reserve( all.size() );
    for( const matype_id &id : all ) {
        const martialart &definition = id.obj();
        if( query.empty() ||
            lowercase_ascii( id.str() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii(
                definition.name.translated() ).find( query ) !=
            std::string::npos ) {
            result.push_back( id );
        }
    }
    std::sort( result.begin(), result.end(), matype_id::LexCmp{} );
    return result;
}

std::vector<matec_id> matching_technique_definitions(
    const std::string &requested_query )
{
    const std::string query = lowercase_ascii( requested_query );
    std::vector<matec_id> result;
    result.reserve( ma_technique::get_all().size() );
    for( const ma_technique &definition : ma_technique::get_all() ) {
        if( query.empty() ||
            lowercase_ascii( definition.id.str() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii( definition.name.translated() ).find( query ) !=
            std::string::npos ) {
            result.push_back( definition.id );
        }
    }
    std::sort( result.begin(), result.end(), matec_id::LexCmp{} );
    return result;
}

} // namespace

void require_style_id(
    const script_game_id &id, const std::string_view api_name )
{
    if( id.kind() != "martial_art" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<martial_art>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<martial_art>" );
    }
}

sol::table snapshot_technique_definition(
    sol::state_view lua, const ma_technique &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "martial_art_technique", definition.id.str() );
    result["name"] = definition.name.translated();
    result["description"] = definition.get_description();
    result["flavor_description"] = definition.description.translated();
    result["goal"] = definition.goal;
    result["avatar_message"] = definition.avatar_message.translated();
    result["npc_message"] = definition.npc_message.translated();
    result["defensive"] = definition.defensive;
    result["side_switch"] = definition.side_switch;
    result["dummy"] = definition.dummy;
    result["critical_only"] = definition.crit_tec;
    result["critical_compatible"] = definition.crit_ok;
    result["manual_activation"] = definition.can_activate();
    result["cooldown_seconds"] = to_seconds<double>( definition.cooldown );
    result["dynamic_cooldown"] = !definition.lua_platform_cooldown_handler.empty();
    result["target_mode"] = definition.targets_position() ? "position" : "creature";
    result["cooldown_turns"] = to_turns<int>( definition.cooldown );
    result["grapple_action"] = definition.grapple_action;
    result["grapple_power"] = definition.grapple_power;
    result["grapple_stamina"] = definition.grapple_stamina;
    result["grapple_cooldown_turns"] = to_turns<int>( definition.grapple_cooldown );
    result["scripted_grapple"] = !definition.lua_platform_grapple_handler.empty();
    result["conditional_activation"] =
        !definition.lua_platform_condition_handler.empty();
    result["reach_only"] = definition.reach_tec;
    result["reach_compatible"] = definition.reach_ok;
    result["dodge_counter"] = definition.dodge_counter;
    result["block_counter"] = definition.block_counter;
    result["miss_recovery"] = definition.miss_recovery;
    result["grab_break"] = definition.grab_break;
    result["disarms"] = definition.disarms;
    result["take_weapon"] = definition.take_weapon;
    result["needs_ammo"] = definition.needs_ammo;
    result["wall_adjacent"] = definition.wall_adjacent;
    result["weight"] = definition.weighting;
    result["repeat_min"] = definition.repeat_min;
    result["repeat_max"] = definition.repeat_max;
    result["down_duration"] = definition.down_dur;
    result["stun_duration"] = definition.stun_dur;
    result["knockback_distance"] = definition.knockback_dist;
    result["knockback_spread"] = definition.knockback_spread;
    result["knockback_follow"] = definition.knockback_follow;
    result["area"] = definition.aoe;
    result["flags"] = detail::make_string_page(
                          lua, maximum_nested_ids, definition.flags );
    result["attack_vectors"] = detail::make_typed_id_page(
                                   lua, maximum_nested_ids, definition.attack_vectors, "attack_vector" );
    result["eocs"] = detail::make_typed_id_page(
                         lua, maximum_nested_ids, std::vector<effect_on_condition_id> {}, "effect_on_condition" );
    return result;
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<matype_id> definitions =
        matching_definitions( options.query );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit, definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] =
            snapshot_definition(
                state, definitions[index].obj() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] = last < definitions.size();
    return result;
}

sol::table get_definition(
    sol::this_state lua, const script_game_id &id )
{
    require_style_id(
        id, "services.martial_arts.definition" );
    return snapshot_definition(
               sol::state_view( lua ),
               matype_id( id.value() ).obj() );
}

sol::table list_technique_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<matec_id> definitions =
        matching_technique_definitions( options.query );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit, definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] = snapshot_technique_definition(
                                       state, definitions[index].obj() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] = last < definitions.size();
    return result;
}

sol::table get_technique_definition(
    sol::this_state lua, const script_game_id &id )
{
    if( id.kind() != "martial_art_technique" || !id.is_valid() ) {
        throw std::invalid_argument(
            "services.martial_arts.technique_definition requires a valid "
            "GameId<martial_art_technique>" );
    }
    return snapshot_technique_definition(
               sol::state_view( lua ), matec_id( id.value() ).obj() );
}


} // namespace cata::lua_platform::martial_arts_detail

#endif // CATA_ENABLE_LUA_PLATFORM
