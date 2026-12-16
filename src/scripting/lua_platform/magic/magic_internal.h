#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_MAGIC_MAGIC_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_MAGIC_MAGIC_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class Character;
class spell;
class spell_type;
enum class spell_adjustment : int;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
class script_tripoint_coord;
namespace magic_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_definition_limit = 64;

constexpr int maximum_definition_limit = 256;

constexpr int default_known_limit = 64;

constexpr int maximum_known_limit = 256;

constexpr std::size_t maximum_offset = 1000000;

constexpr std::size_t maximum_relation_values = 128;

constexpr int maximum_spell_experience = 1000000000;

constexpr int maximum_spell_level = 10000;

constexpr int maximum_spell_gain = 1000000;

constexpr int maximum_mana_value = 1000000000;

constexpr double maximum_spell_adjustment = 1000000000.0;

template<typename Id>
void set_optional_typed_id(
    sol::table &table, const std::string &field,
    const Id &id, const std::string &kind )
{
    if( id.is_null() ) {
        table[field] = sol::nil;
    } else {
        table[field] = script_game_id( kind, id.str() );
    }
}

template<typename Id>
void set_optional_string_id(
    sol::table &table, const std::string &field,
    const Id &id )
{
    if( id.is_empty() ) {
        table[field] = sol::nil;
    } else {
        table[field] = id.str();
    }
}

struct page_options {
    std::size_t offset = 0;
    int limit = 0;
};

struct learn_options {
    bool force = false;
    std::optional<int> level;
    std::optional<int> experience;
};

enum class spell_adjustment : int {
    set_experience,
    gain_experience,
    set_level,
    gain_levels
};

enum class spell_filter_scope : int {
    all,
    spell,
    school,
    mod
};

struct spellcasting_adjustment_options {
    spell_filter_scope scope = spell_filter_scope::all;
    std::optional<spell_id> spell_filter;
    std::optional<trait_id> school_filter;
    std::optional<mod_id> mod_filter;
    std::string flag_whitelist;
    std::string flag_blacklist;
};

enum class mana_mutation : std::uint8_t {
    set, modify, set_raw
};

void require_spell_id(
    const script_game_id &id, const std::string &api_name );
void require_spell_school_id(
    const script_game_id &id, const std::string &api_name );
void require_mod_id(
    const script_game_id &id,
    const ccb::sim::WorldRuntime *world,
    const std::string &api_name );
void require_finite_spell_adjustment(
    const double amount, const std::string &api_name );
sol::table numeric_formula(
    sol::state_view lua, const dbl_or_var &formula );
sol::table additional_spell_page(
    sol::state_view lua,
    const std::vector<fake_spell> &spells );
sol::table learned_spell_page(
    sol::state_view lua,
    const std::map<std::string, int> &spells );
sol::table valid_target_page(
    sol::state_view lua,
    const enum_bitset<spell_target> &targets );
sol::table source_page(
    sol::state_view lua,
    const std::vector<std::pair<spell_id, mod_id>> &sources );
sol::table snapshot_definition(
    sol::state_view lua, const spell_type &definition );
page_options read_page_options(
    const sol::optional<sol::table> &requested,
    const int default_limit, const int maximum_limit,
    const std::string &api_name );
sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options );
sol::table get_definition(
    sol::this_state lua, const script_game_id &requested_id );
sol::table snapshot_known_spell(
    sol::state_view lua, Character &character,
    const spell_id &id );
sol::table list_known(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table knows_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_known(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table effective_spell_level(
    sol::this_state lua, const game_handle &handle,
    const std::string &raw_spell_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table can_learn_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
learn_options read_learn_options(
    const sol::optional<sol::table> &requested );
sol::table learn_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table forget_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table adjust_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const int amount,
    const spell_adjustment adjustment,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool native_experience = false );
std::optional<trait_id> optional_spell_school(
    const sol::optional<script_game_id> &requested,
    const std::string &api_name );
sol::table adjust_school_levels(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school, int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table spell_count(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_school,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table spell_level_sum(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_school,
    const sol::optional<int> &requested_minimum_level,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table school_level(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table spell_difficulty(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::optional<bool> &requested_baseline,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
int spell_experience_for_level(
    const script_game_id &requested_id, int level,
    const ccb::sim::WorldRuntime *world = nullptr );
sol::table spell_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_spell_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const double amount,
    const sol::optional<script_game_id> &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table school_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_school_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school,
    const double amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
spellcasting_adjustment_options read_spellcasting_adjustment_options(
    const sol::optional<sol::table> &requested,
    const ccb::sim::WorldRuntime *world );
bool valid_spellcasting_adjustment_property(
    const std::string &property );
sol::table adjust_spellcasting(
    sol::this_state lua, const game_handle &handle,
    const std::string &property, const double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table mana_snapshot(
    sol::state_view state, Character &character );
sol::table get_mana(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table change_mana(
    sol::this_state lua, const game_handle &handle,
    const std::int64_t amount, const mana_mutation mutation,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_casting_ignore(
    sol::this_state lua, const game_handle &handle,
    const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_favorite(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const bool favorite,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
void require_absolute_map_square(
    const script_tripoint_coord &target,
    const std::string &api_name );
sol::table queue_cast(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const script_tripoint_coord &requested_target,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
#endif
} // namespace magic_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_MAGIC_MAGIC_INTERNAL_H
