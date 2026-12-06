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
#include "domains/systems/mod_manager.h"
#include "activities/player_activity.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/magic/magic_internal.h"

static const trait_id trait_NONE( "NONE" );

namespace cata::lua_platform::magic_detail
{
sol::table snapshot_known_spell(
    sol::state_view lua, Character &character,
    const spell_id &id )
{
    known_magic &magic = *character.progression().magic;
    spell &known = magic.get_spell( id );
    sol::table result = lua.create_table();
    result["id"] = script_game_id( "spell", id.str() );
    result["name"] = known.name();
    result["description"] = known.description();
    result["experience"] = known.xp();
    result["level"] = known.get_level( character.world() );
    result["effective_level"] =
        known.get_effective_level( character.world() );
    result["temporary_level_adjustment"] =
        known.get_temp_level_adjustment();
    result["maximum_level"] =
        known.get_max_level( character );
    result["difficulty"] =
        known.get_difficulty( character );
    result["baseline_difficulty"] =
        id->get_difficulty( character );
    result["experience_to_next_level"] =
        known.exp_to_next_level( character.world() );
    result["experience_progress"] =
        known.exp_progress( character.world() );
    result["maximum_book_level"] =
        known.max_book_level().value_or( 0 );
    result["favorite"] = magic.is_favorite( id );
    result["can_cast"] = known.can_cast( character );
    result["has_enough_energy"] =
        magic.has_enough_energy( character, known );
    result["energy_source"] =
        io::enum_to_string( known.energy_source() );
    result["energy_cost"] =
        known.energy_cost( character );
    result["failure_probability"] =
        known.spell_fail( character );
    result["casting_time_moves"] =
        known.casting_time( character );
    result["damage"] = known.damage( character );
    result["range"] = known.range( character );
    result["area"] = known.aoe( character );
    result["duration_moves"] =
        known.duration( character );
    result["duration"] =
        script_time_duration::from_native(
            known.duration_turns( character ) );
    set_optional_typed_id(
        result, "spell_class",
        known.spell_class(), "mutation" );
    set_optional_typed_id(
        result, "skill", known.skill(), "skill" );
    set_optional_typed_id(
        result, "damage_type",
        known.id()->dmg_type, "damage_type" );
    return result;
}

sol::table list_known(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const page_options options = read_page_options(
                                     requested_options,
                                     default_known_limit,
                                     maximum_known_limit,
                                     "services.spells.list" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::vector<spell_id> spells =
        character->progression().magic->spells();
    std::sort(
        spells.begin(), spells.end(),
    []( const spell_id & lhs, const spell_id & rhs ) {
        // Stable API IDs must not depend on the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs.str() < rhs.str();
    } );
    const std::size_t offset = std::min(
                                   options.offset, spells.size() );
    const std::size_t returned = std::min(
                                     spells.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_known_spell(
                               state, *character,
                               spells[offset + index] );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = spells.size();
    value["offset"] = offset;
    value["limit"] = options.limit;
    value["returned"] = returned;
    value["has_more"] =
        offset + returned < spells.size();
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table knows_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.knows" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool known = character->progression().magic->knows_spell(
                           spell_id( requested_id.value() ) );
    return make_game_value_result(
               state, sol::make_object( state, known ) );
}

sol::table get_known(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.get" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const spell_id id( requested_id.value() );
    if( !character->progression().magic->knows_spell( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_known",
            "The character does not know spell '" +
            id.str() + "'"
        } );
    }
    sol::table value = snapshot_known_spell(
                           state, *character, id );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table effective_spell_level(
    sol::this_state lua, const game_handle &handle,
    const std::string &raw_spell_id,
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

    const spell_id id( raw_spell_id );
    int level = -1;
    if( id == spell_id::NULL_ID() ) {
        for( const spell *known : character->progression().magic->get_spells() ) {
            level = std::max( known->get_effective_level( character->world() ), level );
        }
    } else if( character->progression().magic->knows_spell( id ) ) {
        level = character->progression().magic->get_spell( id ).get_effective_level(
                    character->world() );
    }
    return make_game_value_result(
               state, sol::make_object( state, level ) );
}

sol::table can_learn_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.can_learn" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const spell_id id( requested_id.value() );
    sol::table value = state.create_table();
    value["known"] =
        character->progression().magic->knows_spell( id );
    value["can_learn"] =
        character->progression().magic->can_learn_spell(
            *character, id );
    value["time"] =
        script_time_duration::from_native(
            character->progression().magic->time_to_learn_spell(
                *character, id ) );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

learn_options read_learn_options(
    const sol::optional<sol::table> &requested )
{
    learn_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.spells.learn option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "force" ) {
            if( value.get_type() != sol::type::boolean ) {
                throw std::invalid_argument(
                    "services.spells.learn force must be a boolean" );
            }
            result.force = value.as<bool>();
        } else if( key == "level" ||
                   key == "experience" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.spells.learn level and experience must be integers" );
            }
            const lua_Integer number =
                value.as<lua_Integer>();
            const int maximum = key == "level" ?
                                maximum_spell_level :
                                maximum_spell_experience;
            if( number < 0 || number > maximum ) {
                throw std::invalid_argument(
                    "services.spells.learn " + key +
                    " is outside its limit" );
            }
            if( key == "level" ) {
                result.level = static_cast<int>( number );
            } else {
                result.experience =
                    static_cast<int>( number );
            }
        } else {
            throw std::invalid_argument(
                "services.spells.learn received unknown option '" +
                key + "'" );
        }
    }
    if( result.level && result.experience ) {
        throw std::invalid_argument(
            "services.spells.learn accepts either level or experience, not both" );
    }
    return result;
}

sol::table learn_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.learn" );
    const learn_options options =
        read_learn_options( requested_options );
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
    if( magic.knows_spell( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "already_known",
            "The character already knows spell '" +
            id.str() + "'"
        } );
    }
    const trait_id spell_class = id->spell_class;
    if( !options.force && spell_class != trait_NONE &&
        !character->has_trait( spell_class ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "confirmation_required",
            "Learning this spell can change the character's spell class; "
            "use force=true for a non-interactive decision"
        } );
    }
    magic.learn_spell( id, *character, options.force );
    if( !magic.knows_spell( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "rejected",
            "The engine rejected learning spell '" +
            id.str() + "'"
        } );
    }
    if( options.level ) {
        magic.set_spell_level(
            id, *options.level, character );
    } else if( options.experience ) {
        magic.set_spell_exp(
            id, *options.experience, character );
    }
    sol::table value = snapshot_known_spell(
                           state, *character, id );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table forget_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.forget" );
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
    sol::table before = snapshot_known_spell(
                            state, *character, id );
    magic.set_spell_level( id, -1, character );
    sol::table value = state.create_table();
    value["forgotten"] = std::move( before );
    value["known"] = magic.knows_spell( id );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table adjust_spell(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const int amount,
    const spell_adjustment adjustment,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool native_experience )
{
    const std::string api_name =
        adjustment == spell_adjustment::set_experience ?
        "services.spells.set_experience" :
        adjustment == spell_adjustment::gain_experience ?
        "services.spells.gain_experience" :
        adjustment == spell_adjustment::set_level ?
        "services.spells.set_level" :
        "services.spells.gain_levels";
    require_spell_id( requested_id, api_name );
    const bool setting_experience =
        adjustment == spell_adjustment::set_experience;
    const bool setting_level =
        adjustment == spell_adjustment::set_level;
    const int maximum =
        setting_experience ? maximum_spell_experience :
        setting_level ? maximum_spell_level :
        maximum_spell_gain;
    const int minimum =
        setting_experience || setting_level ? 0 : 1;
    const bool native_assignment = setting_level || ( setting_experience && native_experience );
    if( !native_assignment && ( amount < minimum || amount > maximum ) ) {
        throw std::invalid_argument(
            api_name + " amount is outside its limit" );
    }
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
    if( !native_assignment && !magic.knows_spell( id ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_known",
            "The character does not know spell '" +
            id.str() + "'"
        } );
    }
    sol::object before = magic.knows_spell( id ) ?
                         sol::make_object( state, snapshot_known_spell( state, *character, id ) ) :
                         sol::make_object( state, sol::nil );
    switch( adjustment ) {
        case spell_adjustment::set_experience:
            magic.set_spell_exp( id, amount, character );
            break;
        case spell_adjustment::gain_experience:
            magic.get_spell( id ).gain_exp( *character, amount );
            break;
        case spell_adjustment::set_level:
            magic.set_spell_level( id, amount, character );
            break;
        case spell_adjustment::gain_levels:
            magic.get_spell( id ).gain_levels( *character, amount );
            break;
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = magic.knows_spell( id ) ?
                     sol::make_object( state, snapshot_known_spell( state, *character, id ) ) :
                     sol::make_object( state, sol::nil );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

std::optional<trait_id> optional_spell_school(
    const sol::optional<script_game_id> &requested,
    const std::string &api_name )
{
    if( !requested ) {
        return std::nullopt;
    }
    require_spell_school_id( *requested, api_name );
    return trait_id( requested->value() );
}

sol::table adjust_school_levels(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school, int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_school_id( requested_school, "services.spells.adjust_school_levels" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( handle, runtime_generation, world_generation,
        error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id school( requested_school.value() );
    const character_action_guard lifetime( *character );
    known_magic &magic = *character->progression().magic;
    int adjusted = 0;
    for( const spell_id &id : magic.spells() ) {
        if( !lifetime ) {
            break;
        }
        if( id->spell_class == school ) {
            const int current = magic.knows_spell( id ) ?
                                magic.get_spell( id ).get_effective_level( character->world() ) : -1;
            const std::int64_t target = static_cast<std::int64_t>( current ) + amount;
            const int level = static_cast<int>( std::clamp<std::int64_t>( target,
                std::numeric_limits<int>::min(), std::numeric_limits<int>::max() ) );
            magic.set_spell_level( id, level, character );
            ++adjusted;
        }
    }
    return make_game_value_result( state, sol::make_object( state, adjusted ) );
}

sol::table spell_count(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_school,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::optional<trait_id> school =
        optional_spell_school(
            requested_school, "services.spells.count" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    int count = 0;
    for( const spell *known : character->progression().magic->get_spells() ) {
        if( !school || known->spell_class() == *school ) {
            ++count;
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, count ) );
}

sol::table spell_level_sum(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_school,
    const sol::optional<int> &requested_minimum_level,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::optional<trait_id> school =
        optional_spell_school(
            requested_school, "services.spells.level_sum" );
    const int minimum_level =
        requested_minimum_level.value_or( 0 );
    if( minimum_level < 0 ||
        minimum_level > maximum_spell_level ) {
        throw std::invalid_argument(
            "services.spells.level_sum minimum_level is outside its limit" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::int64_t sum = 0;
    for( const spell *known : character->progression().magic->get_spells() ) {
        const int level = known->get_effective_level( character->world() );
        if( ( !school || known->spell_class() == *school ) &&
            level >= minimum_level ) {
            sum += level;
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, sum ) );
}

sol::table school_level(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_school,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_school_id(
        requested_school, "services.spells.school_level" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const trait_id school( requested_school.value() );
    int level = -1;
    for( const spell *known : character->progression().magic->get_spells() ) {
        if( known->spell_class() == school ) {
            level = std::max(
                        level, known->get_effective_level( character->world() ) );
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, level ) );
}

sol::table spell_difficulty(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::optional<bool> &requested_baseline,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_spell_id(
        requested_id, "services.spells.difficulty" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const spell_id id( requested_id.value() );
    const bool baseline = requested_baseline.value_or( false );
    const int value = baseline ||
                      !character->progression().magic->knows_spell( id ) ?
                      id->get_difficulty( *character ) :
                      character->progression().magic->get_spell( id ).get_difficulty(
                          *character );
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

int spell_experience_for_level(
    const script_game_id &requested_id, const int level,
    const ccb::sim::WorldRuntime *const world )
{
    require_spell_id(
        requested_id, "services.spells.experience_for_level" );
    return spell_id( requested_id.value() )->exp_for_level( level, world );
}

} // namespace cata::lua_platform::magic_detail

#endif // CATA_ENABLE_LUA_PLATFORM
