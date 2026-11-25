#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_HELPERS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_HELPERS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/world_content/types.h"

namespace cata::lua_platform::world_content_detail
{

template<typename T>
std::vector<T> read_dense_array( const sol::table &source, const char *description )
{
    if( source.size() > 8192 ) {
        throw std::invalid_argument( std::string( description ) + " is too large" );
    }
    std::vector<T> result;
    result.reserve( source.size() );
    for( std::size_t index = 1; index <= source.size(); ++index ) {
        const sol::object value = source.raw_get<sol::object>( index );
        if( !value.valid() || value.get_type() == sol::type::nil ) {
            throw std::invalid_argument( std::string( description ) + " must be a dense array" );
        }
        result.push_back( value.as<T>() );
    }
    return result;
}

template<typename T>
std::optional<T> read_optional( const sol::table &source, const char *key )
{
    const sol::optional<T> value = source.get<sol::optional<T>>( key );
    return value ? std::optional<T>( *value ) : std::nullopt;
}

std::set<std::string> read_string_set( const sol::optional<sol::table> &source,
                                       const char *description );
std::vector<std::string> read_string_vector( const sol::optional<sol::table> &source,
        const char *description );
void require_known_table_keys( const sol::table &source,
                               std::initializer_list<const char *> allowed,
                               const char *description );
price_rule_data read_price_rule( const sol::table &rule );
authored_text read_authored_text( const sol::table &source, const std::string &field,
                                  const authored_text &fallback );
std::optional<authored_text> read_optional_authored_text( const sol::table &source,
        const std::string &field );
std::array<int, 3> read_point( const sol::table &source, const char *description );
interval_data read_interval( const sol::optional<sol::table> &source,
                             const interval_data &fallback,
                             const char *description );
integer_distribution_data read_integer_distribution( const sol::object &source,
        const char *description );
int_distribution make_integer_distribution( const integer_distribution_data &source );
cube_direction read_cube_direction( const std::string &value );
om_direction::type read_rotation( const std::string &value );
distribution_data read_distribution_object( const sol::object &source,
        const char *description );
distribution_data read_distribution_member( const sol::table &source,
        const char *key,
        const distribution_data &fallback );
distribution make_distribution( const distribution_data &source );

void require_definition_id( const Definition &definition, const char *kind )
{
    if( definition.id.empty() || definition.id.size() > 256 ||
        definition.id.find( '#' ) != std::string::npos ) {
        throw std::runtime_error( std::string( "invalid " ) + kind + " id '" +
                                  definition.id + "'" );
    }
}

template<typename Definition, typename Exists>
void validate_registrations( const std::vector<registration<Definition>> &entries,
                             const char *kind, bool check_engine_state, Exists exists )
{
    std::set<std::string> ids;
    for( const registration<Definition> &entry : entries ) {
        require_definition_id( *entry.definition, kind );
        if( !ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( std::string( kind ) + " '" + entry.definition->id +
                                      "' is registered more than once" );
        }
        if( !check_engine_state ) {
            continue;
        }
        const bool present = exists( entry.definition->id );
        if( entry.op == operation::add && present ) {
            throw std::runtime_error( std::string( "add would overwrite existing " ) + kind +
                                      " '" + entry.definition->id + "'" );
        }
        if( entry.op == operation::replace && !present ) {
            throw std::runtime_error( std::string( "replace requires existing " ) + kind +
                                      " '" + entry.definition->id + "'" );
        }
    }
}

void hash_part( std::uint64_t &state, std::string_view value );
void hash_part( std::uint64_t &state, const authored_text &value );

template<typename Value>
void hash_number( std::uint64_t &state, const Value value )
{
    hash_part( state, std::to_string( value ) );
}

void hash_bool( std::uint64_t &state, bool value );

template<typename Value>
void hash_optional_number( std::uint64_t &state, const std::optional<Value> &value )
{
    hash_part( state, value ? "present" : "absent" );
    if( value ) {
        hash_number( state, *value );
    }
}

void hash_optional_string( std::uint64_t &state, const std::optional<std::string> &value );
void hash_optional_authored_text( std::uint64_t &state,
                                  const std::optional<authored_text> &value );

template<typename Collection>
void hash_strings( std::uint64_t &state, const Collection &values )
{
    hash_number( state, values.size() );
    for( const std::string &value : values ) {
        hash_part( state, value );
    }
}

void hash_distribution( std::uint64_t &state, const distribution_data &value );
void hash_integer_distribution( std::uint64_t &state,
                                const integer_distribution_data &value );
void hash_interval( std::uint64_t &state, const interval_data &value );
void hash_definition( std::uint64_t &state, const faction_data &value );
void hash_definition( std::uint64_t &state, const npc_class_data &value );
void hash_definition( std::uint64_t &state, const npc_data &value );
void hash_definition( std::uint64_t &state, const overmap_terrain_data &value );
void hash_definition( std::uint64_t &state, const overmap_special_data &value );
void hash_vpart_requirement( std::uint64_t &state, const vpart_requirement_data &value );


void hash_optional_strings( std::uint64_t &state,
                            const std::optional<std::set<std::string>> &value )
{
    hash_part( state, value ? "present" : "absent" );
    if( value ) {
        hash_strings( state, *value );
    }
}

void hash_definition( std::uint64_t &state, const vehicle_part_data &value );
void hash_definition( std::uint64_t &state, const vehicle_data &value );

template<typename Definition>
void hash_registrations( std::uint64_t &state, const char *kind,
                         const std::vector<registration<Definition>> &entries )
{
    for( const registration<Definition> &entry : entries ) {
        hash_part( state, kind );
        hash_part( state, std::to_string( static_cast<int>( entry.op ) ) );
        hash_definition( state, *entry.definition );
    }
}

std::array<char32_t, 8> read_variant_symbols( const std::string &source,
        const std::string &part_id );
bool same_vehicle_part_placement( const vehicle_part_placement_data &lhs,
                                  const vehicle_part_placement_data &rhs );
void set_npc_dialogue_topic( dialogue_chatbin &chat, const std::string &name,
                             const std::string &topic );
void set_npc_snippet( dialogue_chatbin_snippets &snippets,
                      const std::string &name, const authored_text &text );

} // namespace cata::lua_platform::world_content_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_HELPERS_H
