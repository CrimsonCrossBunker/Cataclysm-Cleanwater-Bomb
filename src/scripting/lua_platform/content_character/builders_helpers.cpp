#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::character_detail
{

std::optional<magic_energy_type> platform_magic_energy_type( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "hp" ) {
        return magic_energy_type::hp;
    }
    if( value == "mana" ) {
        return magic_energy_type::mana;
    }
    if( value == "stamina" ) {
        return magic_energy_type::stamina;
    }
    if( value == "bionic" ) {
        return magic_energy_type::bionic;
    }
    if( value == "vitamin" ) {
        return magic_energy_type::vitamin;
    }
    if( value == "none" ) {
        return magic_energy_type::none;
    }
    return std::nullopt;
}

std::optional<move_mode_type> platform_movement_mode_type( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "prone" ) {
        return move_mode_type::PRONE;
    }
    if( value == "crouching" ) {
        return move_mode_type::CROUCHING;
    }
    if( value == "walking" ) {
        return move_mode_type::WALKING;
    }
    if( value == "running" ) {
        return move_mode_type::RUNNING;
    }
    return std::nullopt;
}

std::optional<steed_type> platform_steed_type( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "none" ) {
        return steed_type::NONE;
    }
    if( value == "animal" ) {
        return steed_type::ANIMAL;
    }
    if( value == "mech" ) {
        return steed_type::MECH;
    }
    return std::nullopt;
}

std::vector<std::string> read_enchantment_id_array( const sol::table &list,
        const char *field )
{
    const std::size_t count = require_dense_array( list, field, 0, 256 );
    std::vector<std::string> result;
    result.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        result.push_back( list.raw_get<std::string>( i ) );
    }
    return result;
}

std::vector<std::string> read_enchantment_ids( const sol::table &table, const char *field )
{
    if( const auto list = table.get<sol::optional<sol::table>>( field ) ) {
        return read_enchantment_id_array( *list, field );
    }
    return {};
}

std::optional<enchantment_vision_target_inputs> read_enchantment_vision_target_inputs(
    const sol::table &table )
{
    const auto request = table.get<sol::optional<sol::table>>( "target_inputs" );
    if( !request ) {
        return std::nullopt;
    }
    enchantment_vision_target_inputs inputs;
    inputs.species = read_enchantment_ids( *request, "species" );
    inputs.flags = read_enchantment_ids( *request, "flags" );
    inputs.traits = read_enchantment_ids( *request, "traits" );
    inputs.effects = read_enchantment_ids( *request, "effects" );
    inputs.line_of_sight = request->get_or( "line_of_sight", false );
    inputs.warm = request->get_or( "warm", false );
    inputs.size = request->get_or( "size", false );
    inputs.npc = request->get_or( "npc", false );
    inputs.character = request->get_or( "character", false );
    inputs.hostile = request->get_or( "hostile", false );
    inputs.anger = request->get_or( "anger", false );
    inputs.spell_count = request->get_or( "spell_count", false );
    inputs.divable = request->get_or( "divable", false );
    if( const auto parts = request->get<sol::optional<sol::table>>( "body_part_effects" ) ) {
        for( const auto &[part, effects] : *parts ) {
            if( !part.is<std::string>() || !effects.is<sol::table>() ) {
                throw std::runtime_error( "vision body_part_effects requires body part IDs and effect arrays" );
            }
            inputs.body_part_effects.emplace( part.as<std::string>(),
                                              read_enchantment_id_array( effects.as<sol::table>(), "vision body part effects" ) );
        }
    }
    return inputs;
}

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM
