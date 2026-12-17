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
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/enum_conversions.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/systems/mod_manager.h"
#include "activities/player_activity.h"
#include "domains/systems/type_id.h"

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/magic/magic_internal.h"

namespace cata::lua_platform::magic_detail
{
sol::table spell_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_id ) {
        require_spell_id(
            *requested_id, "services.spells.level_adjustment" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    double value = character->progression().magic->caster_level_adjustment;
    if( requested_id ) {
        const spell_id id( requested_id->value() );
        const auto found =
            character->progression().magic->caster_level_adjustment_by_spell.find( id );
        value = found ==
                character->progression().magic->caster_level_adjustment_by_spell.end() ?
                0.0 : found->second;
    }
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

sol::table set_spell_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const double amount,
    const sol::optional<script_game_id> &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name =
        "services.spells.set_level_adjustment";
    require_finite_spell_adjustment( amount, api_name );
    if( requested_id ) {
        require_spell_id( *requested_id, api_name );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    double before = character->progression().magic->caster_level_adjustment;
    if( requested_id ) {
        const spell_id id( requested_id->value() );
        auto &adjustments =
            character->progression().magic->caster_level_adjustment_by_spell;
        const auto found = adjustments.find( id );
        before = found == adjustments.end() ? 0.0 : found->second;
        adjustments[id] = amount;
    } else {
        character->progression().magic->caster_level_adjustment = amount;
    }
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = amount;
    if( requested_id ) {
        value["spell"] = *requested_id;
    } else {
        value["spell"] = sol::nil;
    }
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table school_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_school_id(
        requested_school,
        "services.spells.school_level_adjustment" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id school( requested_school.value() );
    const auto &adjustments =
        character->progression().magic->caster_level_adjustment_by_school;
    const auto found = adjustments.find( school );
    const double value = found == adjustments.end() ?
                         0.0 : found->second;
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

sol::table set_school_level_adjustment(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school,
    const double amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name =
        "services.spells.set_school_level_adjustment";
    require_spell_school_id( requested_school, api_name );
    require_finite_spell_adjustment( amount, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id school( requested_school.value() );
    auto &adjustments =
        character->progression().magic->caster_level_adjustment_by_school;
    const auto found = adjustments.find( school );
    const double before = found == adjustments.end() ?
                          0.0 : found->second;
    adjustments[school] = amount;
    sol::table value = state.create_table();
    value["school"] = requested_school;
    value["before"] = before;
    value["after"] = amount;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

spellcasting_adjustment_options read_spellcasting_adjustment_options(
    const sol::optional<sol::table> &requested,
    const ccb::sim::WorldRuntime *const world )
{
    spellcasting_adjustment_options result;
    if( !requested ) {
        return result;
    }
    int scope_filters = 0;
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.spells.adjust_casting option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "spell" || key == "school" || key == "mod" ) {
            if( !value.is<script_game_id>() ) {
                throw std::invalid_argument(
                    "services.spells.adjust_casting filters must be typed GameIds" );
            }
            const script_game_id &id = value.as<script_game_id>();
            if( key == "spell" ) {
                require_spell_id( id, "services.spells.adjust_casting" );
                result.scope = spell_filter_scope::spell;
                result.spell_filter = spell_id( id.value() );
            } else if( key == "school" ) {
                require_spell_school_id(
                    id, "services.spells.adjust_casting" );
                result.scope = spell_filter_scope::school;
                result.school_filter = trait_id( id.value() );
            } else {
                require_mod_id( id, world, "services.spells.adjust_casting" );
                result.scope = spell_filter_scope::mod;
                result.mod_filter = get_mod_base_id_from_src( mod_id( id.value() ) );
            }
            ++scope_filters;
        } else if( key == "flag_whitelist" ||
                   key == "flag_blacklist" ) {
            if( value.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "services.spells.adjust_casting flag filters must be strings" );
            }
            if( key == "flag_whitelist" ) {
                result.flag_whitelist = value.as<std::string>();
            } else {
                result.flag_blacklist = value.as<std::string>();
            }
        } else {
            throw std::invalid_argument(
                "services.spells.adjust_casting received unknown option '" +
                key + "'" );
        }
    }
    if( scope_filters > 1 ) {
        throw std::invalid_argument(
            "services.spells.adjust_casting accepts only one of spell, school, or mod" );
    }
    return result;
}

bool valid_spellcasting_adjustment_property(
    const std::string &property )
{
    static const std::set<std::string> properties = {
        "caster_level", "casting_time", "damage", "cost", "aoe",
        "range", "duration", "difficulty", "somatic_difficulty",
        "sound", "concentration"
    };
    return properties.count( property ) != 0;
}

sol::table adjust_spellcasting(
    sol::this_state lua, const game_handle &handle,
    const std::string &property, const double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name = "services.spells.adjust_casting";
    if( !valid_spellcasting_adjustment_property( property ) ) {
        throw std::invalid_argument(
            api_name + " received unknown property '" + property + "'" );
    }
    require_finite_spell_adjustment( amount, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    const ccb::sim::WorldRuntime *const world =
        ( character != nullptr && character->world() != nullptr )
        ? character->world()
        : runtime_generation.world_runtime();
    const spellcasting_adjustment_options options =
        read_spellcasting_adjustment_options( requested_options, world );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    int matched = 0;
    for( spell *known : character->progression().magic->get_spells() ) {
        bool selected = false;
        switch( options.scope ) {
            case spell_filter_scope::all:
                selected = true;
                break;
            case spell_filter_scope::spell:
                selected = known->id() == *options.spell_filter;
                break;
            case spell_filter_scope::school:
                selected = known->spell_class() == *options.school_filter;
                break;
            case spell_filter_scope::mod:
                selected = get_mod_base_id_from_src( known->get_src() ) ==
                           *options.mod_filter;
                break;
        }
        if( !selected ) {
            continue;
        }
        if( options.scope != spell_filter_scope::spell &&
            ( ( !options.flag_whitelist.empty() &&
                !known->has_flag( options.flag_whitelist ) ) ||
              ( !options.flag_blacklist.empty() &&
                known->has_flag( options.flag_blacklist ) ) ) ) {
            continue;
        }
        known->set_temp_adjustment(
            property, static_cast<float>( amount ) );
        ++matched;
    }
    sol::table value = state.create_table();
    value["property"] = property;
    value["amount"] = amount;
    value["matched"] = matched;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table mana_snapshot(
    sol::state_view state, Character &character )
{
    known_magic &magic = *character.progression().magic;
    const int maximum = magic.max_mana( character );
    const double regenerated_pool =
        std::max(
            0.0,
            character.calculate_by_enchantment(
                static_cast<double>( maximum ),
                enchant_vals::mod::REGEN_MANA ) );
    sol::table value = state.create_table();
    value["current"] = magic.available_mana();
    value["maximum"] = maximum;
    value["regeneration_per_turn"] =
        regenerated_pool /
        to_turns<double>( 8_hours );
    value["casting_ignore"] = magic.casting_ignore;
    if( magic.last_spell.is_null() ) {
        value["last_spell"] = sol::nil;
    } else {
        value["last_spell"] = script_game_id(
                                  "spell",
                                  magic.last_spell.str() );
    }
    return value;
}

sol::table get_mana(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = mana_snapshot(
                           state, *character );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table change_mana(
    sol::this_state lua, const game_handle &handle,
    const std::int64_t amount, const mana_mutation mutation,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const bool relative = mutation == mana_mutation::modify;
    if( mutation == mana_mutation::set_raw ) {
        if( amount < std::numeric_limits<int>::min() || amount > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "services.spells.set_mana_raw requires a native signed-int amount" );
        }
    } else {
        if( amount < ( relative ? -maximum_mana_value : 0 ) || amount > maximum_mana_value ) {
            const char *const api_name = relative ? "services.spells.modify_mana" : "services.spells.set_mana";
            throw std::invalid_argument( std::string( api_name ) + " amount is outside its limit" );
        }
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    known_magic &magic = *character->progression().magic;
    sol::table before = mana_snapshot(
                            state, *character );
    const int native_amount = static_cast<int>( amount );
    switch( mutation ) {
        case mana_mutation::set:
            magic.set_mana( std::clamp( native_amount, 0, magic.max_mana( *character ) ) );
            break;
        case mana_mutation::modify:
            magic.mod_mana( *character, native_amount );
            break;
        case mana_mutation::set_raw:
            magic.set_mana( native_amount );
            break;
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = mana_snapshot(
                         state, *character );
    value["requested"] = amount;
    value["relative"] = relative;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table set_casting_ignore(
    sol::this_state lua, const game_handle &handle,
    const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool before =
        character->progression().magic->casting_ignore;
    character->progression().magic->casting_ignore = enabled;
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] =
        character->progression().magic->casting_ignore;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table set_favorite(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const bool favorite,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.set_favorite" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const spell_id id( requested_id.value() );
    known_magic &magic = *character->progression().magic;
    if( !magic.knows_spell( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_known",
            "The character does not know spell '" +
            id.str() + "'"
        } );
    }
    const bool before = magic.is_favorite( id );
    if( before != favorite ) {
        magic.toggle_favorite( id );
    }
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = magic.is_favorite( id );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

void require_absolute_map_square(
    const script_tripoint_coord &target,
    const std::string &api_name )
{
    if( target.native_origin() != coords::origin::abs ||
        target.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name +
            " requires an absolute map-square Tripoint" );
    }
}

sol::table queue_cast(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const script_tripoint_coord &requested_target,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.queue_cast" );
    require_absolute_map_square(
        requested_target, "services.spells.queue_cast" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const spell_id id( requested_id.value() );
    known_magic &magic = *character->progression().magic;
    if( !magic.knows_spell( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_known",
            "The character does not know spell '" +
            id.str() + "'"
        } );
    }
    if( !character->mind().activity.is_null() ) {
        return make_game_error_result(
        state, game_handle_error{
            "busy",
            "The character already has an activity"
        } );
    }
    spell &known = magic.get_spell( id );
    if( known.energy_source() == magic_energy_type::hp ) {
        return make_game_error_result(
        state, game_handle_error{
            "interactive_energy_source",
            "Blood magic requires an interactive body-part choice "
            "and cannot be queued by this API"
        } );
    }
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result(
        state, game_handle_error{
            "unavailable",
            "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    const tripoint_bub_ms target = here.get_bub(
                                       tripoint_abs_ms(
                                           requested_target.to_native() ) );
    if( !here.inbounds( target ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "outside_active_map",
            "The requested spell target is outside the active map"
        } );
    }
    if( !known.is_target_in_range( *character, target ) ||
        !known.is_valid_target( *character, target ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "invalid_target",
            "The requested point is not a valid target for this spell"
        } );
    }
    if( !known.can_cast( *character ) ||
        !magic.has_enough_energy( *character, known ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "cannot_cast",
            "The character cannot currently cast this spell"
        } );
    }
    const bool accepted = character->cast_spell(
                              known, false, target );
    if( accepted ) {
        magic.last_spell = id;
    }
    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["spell"] = snapshot_known_spell(
                         state, *character, id );
    value["target"] = requested_target;
    if( accepted ) {
        value["activity"] = script_game_id(
                                "activity",
                                character->mind().activity.id().str() );
    } else {
        value["activity"] = sol::nil;
    }
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::magic_detail

#endif // CATA_ENABLE_LUA_PLATFORM
