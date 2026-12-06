#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_magic.h"

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_bitset.h"
extern "C" {
#include <lua.h>
}
#include "domains/systems/magic_type.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/enum_conversions.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/mod_manager.h"
#include "activities/player_activity.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/magic/magic_internal.h"

namespace cata::lua_platform
{
using namespace magic_detail;

namespace
{

void install_spell_lookup_api(
    sol::table &spells,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    spells.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    spells.set_function(
        "definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    spells.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_known(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "knows",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return knows_spell(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return get_known(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "effective_level",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & raw_spell_id ) {
        require_read();
        return effective_spell_level(
                   lua_state, handle, raw_spell_id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "can_learn",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return can_learn_spell(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void install_spell_learning_and_progression_api(
    sol::table &spells,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    spells.set_function(
        "learn",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_write();
        return learn_spell(
                   lua_state, handle, id, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "forget",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_write();
        return forget_spell(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_experience",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const int amount, const sol::optional<bool> &native_assignment ) {
        require_write();
        return adjust_spell(
                   lua_state, handle, id, amount,
                   spell_adjustment::set_experience,
                   current_runtime_generation(),
                   current_world_generation(), native_assignment.value_or( false ) );
    } );
    spells.set_function(
        "gain_experience",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const int amount ) {
        require_write();
        return adjust_spell(
                   lua_state, handle, id, amount,
                   spell_adjustment::gain_experience,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_level",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const int amount ) {
        require_write();
        return adjust_spell(
                   lua_state, handle, id, amount,
                   spell_adjustment::set_level,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "gain_levels",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const int amount ) {
        require_write();
        return adjust_spell(
                   lua_state, handle, id, amount,
                   spell_adjustment::gain_levels,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "adjust_school_levels",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & school, const int amount ) {
        require_write();
        return adjust_school_levels( lua_state, handle, school, amount,
                                     current_runtime_generation(),
                                     current_world_generation() );
    } );
}

void install_spell_stats_and_adjustments_api(
    sol::table &spells,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    spells.set_function(
        "count",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<script_game_id> &school ) {
        require_read();
        return spell_count(
                   lua_state, handle, school,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "level_sum",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const sol::optional<script_game_id> &school,
    const sol::optional<int> &minimum_level ) {
        require_read();
        return spell_level_sum(
                   lua_state, handle, school, minimum_level,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "school_level",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & school ) {
        require_read();
        return school_level(
                   lua_state, handle, school,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "difficulty",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const sol::optional<bool> &baseline ) {
        require_read();
        return spell_difficulty(
                   lua_state, handle, id, baseline,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "experience_for_level",
        [current_runtime_generation, require_read](
    const script_game_id & id, const int level ) {
        require_read();
        return spell_experience_for_level(
                   id, level, current_runtime_generation().world_runtime() );
    } );
    spells.set_function(
        "level_adjustment",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<script_game_id> &spell_id ) {
        require_read();
        return spell_level_adjustment(
                   lua_state, handle, spell_id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_level_adjustment",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const double amount,
    const sol::optional<script_game_id> &spell_id ) {
        require_write();
        return set_spell_level_adjustment(
                   lua_state, handle, amount, spell_id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "school_level_adjustment",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & school ) {
        require_read();
        return school_level_adjustment(
                   lua_state, handle, school,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_school_level_adjustment",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & school, const double amount ) {
        require_write();
        return set_school_level_adjustment(
                   lua_state, handle, school, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "adjust_casting",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & property, const double amount,
    const sol::optional<sol::table> &options ) {
        require_write();
        return adjust_spellcasting(
                   lua_state, handle, property, amount, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void install_spell_mana_and_casting_api(
    sol::table &spells,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    spells.set_function(
        "mana",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_mana(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_mana",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const int amount ) {
        require_write();
        return change_mana(
                   lua_state, handle, amount, mana_mutation::set,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_mana_raw",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::int64_t amount ) {
        require_write();
        return change_mana(
                   lua_state, handle, amount, mana_mutation::set_raw,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "modify_mana",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const int amount ) {
        require_write();
        return change_mana(
                   lua_state, handle, amount, mana_mutation::modify,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_casting_ignore",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const bool enabled ) {
        require_write();
        return set_casting_ignore(
                   lua_state, handle, enabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "set_favorite",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const bool favorite ) {
        require_write();
        return set_favorite(
                   lua_state, handle, id, favorite,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spells.set_function(
        "queue_cast",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const script_tripoint_coord & target ) {
        require_write();
        return queue_cast(
                   lua_state, handle, id, target,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void install_magic_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table spells = lua.create_table();
    install_spell_lookup_api(
        spells, current_runtime_generation, current_world_generation, require_read );
    install_spell_learning_and_progression_api(
        spells, current_runtime_generation, current_world_generation, require_write );
    install_spell_stats_and_adjustments_api(
        spells, current_runtime_generation, current_world_generation,
        require_read, require_write );
    install_spell_mana_and_casting_api(
        spells, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["spells"] = std::move( spells );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
