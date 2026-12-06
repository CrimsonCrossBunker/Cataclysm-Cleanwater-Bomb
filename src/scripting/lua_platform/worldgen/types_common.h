#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_TYPES_COMMON_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_TYPES_COMMON_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

extern "C" {
#include <lua.h>
}

#include "domains/worldgen/city.h"
#include "domains/camp/faction_camp.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "domains/map/mapdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/worldgen/overmap_worldgen.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/translation.h"

#include "scripting/lua_platform/lua_platform_content_worldgen.h"

namespace cata::lua_platform::worldgen_detail
{

enum class definition_operation : int {
    add,
    replace,
    edit,
    upsert
};

enum class handle_lifecycle : int {
    building,
    committed,
    discarded
};

struct owner_token {
    std::string mod_id;
    std::size_t generation = 0;
    handle_lifecycle lifecycle = handle_lifecycle::building;
};

std::string operation_name( definition_operation operation );
void hash_part( std::uint64_t &state, std::string_view value );
void hash_part( std::uint64_t &state, const detail::authored_text &value );

template<typename Definition>
void require_building_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &definition,
                              const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( "stale " ) + kind +
                                  " definition handle" );
    }
    if( definition.registered ) {
        throw std::runtime_error( std::string( kind ) +
                                  " definition is already registered" );
    }
}

template<typename Definition>
void require_readable_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &, const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( "stale " ) + kind +
                                  " definition handle" );
    }
}

std::size_t require_dense_array( const sol::table &values,
                                 std::string_view description,
                                 std::size_t minimum,
                                 std::size_t maximum );
std::vector<detail::authored_text> read_authored_text_array( const sol::table &table,
        const std::string &description );
detail::authored_text read_required_authored_text( const sol::object &value,
        const std::string &field );
translation faction_mission_text( const detail::authored_text &text );
bool fits_native_int( std::int64_t value );
std::pair<std::int64_t, std::int64_t> read_exact_coordinate_table(
    const sol::table &table, std::string_view description );
void add_or_replace_weighted_entry(
    std::vector<std::pair<std::string, std::int64_t>> &entries,
    const std::string &id,
    std::int64_t weight );
void parse_weighted_table_entries(
    const sol::table &table,
    const std::string &label,
    std::vector<std::pair<std::string, std::int64_t>> &out_entries );
std::optional<ot_match_type> platform_ot_match_type( std::string value );
std::optional<std::string> read_region_profile_id( const sol::object &value, const char *field );
detail::option_slider_native_level read_option_slider_level( const sol::table &value );

void require_valid_id( const std::string &id, const char *kind );
void validate_operation( bool check_engine_state, definition_operation operation,
                         bool exists, const std::string &id, const char *kind );
bool native_int( std::int64_t value );
bool staged_oter_type( const worldgen_validation_index &index, const std::string &id );
bool staged_special( const worldgen_validation_index &index, const std::string &id );

template<typename Target, typename Source>
void assign_region_setting( Target &destination, const std::optional<Source> &value )
{
    if( value ) {
        destination = static_cast<Target>( *value );
    }
}

template<typename Definition>
struct catalog_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<Definition> definition;
};

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_TYPES_COMMON_H
