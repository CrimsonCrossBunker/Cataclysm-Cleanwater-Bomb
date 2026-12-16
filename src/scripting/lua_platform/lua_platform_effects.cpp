#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_effects.h"

extern "C" {
#include <lua.h>
}
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/creatures/creature.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/effects/effects_internal.h"

namespace cata::lua_platform
{
using namespace effects_detail;

namespace
{
const efftype_id effect_onfire( "onfire" );

struct effect_add_options {
    std::optional<script_game_id> body_part;
    bool permanent = false;
    int intensity = 0;
    bool force = false;
};

effect_add_options read_add_options(
    const sol::optional<sol::table> &requested )
{
    effect_add_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.effects.add option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "body_part" ) {
            if( !value.is<script_game_id>() ) {
                throw std::invalid_argument(
                    "services.effects.add body_part must be a GameId" );
            }
            result.body_part = value.as<script_game_id>();
        } else if( key == "permanent" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    "services.effects.add permanent must be a boolean" );
            }
            result.permanent = value.as<bool>();
        } else if( key == "intensity" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.effects.add intensity must be an integer" );
            }
            const lua_Integer intensity = value.as<lua_Integer>();
            if( intensity < std::numeric_limits<int>::min() ||
                intensity > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument(
                    "services.effects.add intensity must fit a native int" );
            }
            result.intensity = static_cast<int>( intensity );
        } else if( key == "force" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    "services.effects.add force must be a boolean" );
            }
            result.force = value.as<bool>();
        } else {
            throw std::invalid_argument(
                "services.effects.add received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

void validate_effect_duration(
    const script_time_duration &duration,
    const std::string &api_name, const bool allow_zero = false )
{
    const std::int64_t maximum =
        to_turns<std::int64_t>( 365_days );
    if( duration.turns() < ( allow_zero ? 0 : 1 ) ||
        duration.turns() > maximum ) {
        throw std::invalid_argument(
            api_name + ( allow_zero ?
                         " duration must be between zero turns and 365 days" :
                         " duration must be between one turn and 365 days" ) );
    }
}

sol::table add_effect(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const script_time_duration &duration,
    const sol::optional<sol::table> &requested_options,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.add" );
    const std::int64_t duration_turns = duration.turns();
    if( duration_turns < std::numeric_limits<int>::min() ||
        duration_turns > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.effects.add duration must fit native signed int turns" );
    }
    // Preserve negative and long durations within the native signed turn
    // range; Creature/effect owns expiry and clamping.
    const effect_add_options options =
        read_add_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, current_runtime_generation(),
                             current_world_generation(), error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bodypart_id> body_part =
        effect_body_part(
            options.body_part,
            "services.effects.add" );
    const efftype_id id( requested_id.value() );
    const bool targeted_fire = id == effect_onfire && creature->as_character() && body_part &&
                               *body_part != bodypart_str_id::NULL_ID();
    effect written_fire;
    const std::optional<bodypart_id> applied_part = creature->add_effect(
                effect_source::empty(), id, duration.to_native(),
                body_part.value_or( bodypart_str_id::NULL_ID().id() ),
                options.permanent, options.intensity, options.force, false,
                targeted_fire ? &written_fire : nullptr );
    const native_handle_result<Creature> after_add =
        handle.resolve_creature( current_runtime_generation(), current_world_generation() );
    if( !after_add ) {
        return make_game_error_result( state, *after_add.error );
    }
    const time_point now = calendar::now( after_add.value->world() );
    if( !targeted_fire && ( id != effect_onfire || applied_part ) ) {
        if( const effect *entry = find_effect( *after_add.value, id, body_part ) ) {
            return make_game_value_result(
                       state, sol::make_object( state, snapshot_effect( state, *entry, now ) ) );
        }
    } else if( targeted_fire && applied_part && *applied_part != bodypart_str_id::NULL_ID() ) {
        written_fire.set_bp( applied_part->id() );
        return make_game_value_result(
                   state, sol::make_object( state, snapshot_effect_record( state, written_fire, now ) ) );
    }
    return make_game_error_result(
    state, {
        "rejected",
        "The creature rejected the requested effect"
    } );
}

sol::table remove_effect(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const std::optional<script_game_id> &requested_body_part,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.remove" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bodypart_id> body_part =
        effect_body_part(
            requested_body_part,
            "services.effects.remove" );
    const efftype_id id( requested_id.value() );
    const bool removed = body_part ?
                         creature->remove_effect( id, *body_part ) :
                         creature->remove_effect( id );
    return make_game_value_result(
               state, sol::make_object( state, removed ) );
}

sol::table remove_effect_with_pain_delta(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const int delta,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.remove_with_pain_delta" );
    std::string target_part = "bp_null";
    bool exact_base = false;
    if( requested_options ) {
        for( const auto &entry : *requested_options ) {
            if( entry.first.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "services.effects.remove_with_pain_delta option keys must be strings" );
            }
            const std::string key = entry.first.as<std::string>();
            const sol::object value = entry.second;
            if( key == "body_part" ) {
                if( value.is<script_game_id>() ) {
                    const script_game_id bp = value.as<script_game_id>();
                    require_id_kind( bp, "body_part", "services.effects.remove_with_pain_delta" );
                    target_part = bp.value();
                } else if( value.is<std::string>() && value.as<std::string>() == "ALL" ) {
                    target_part = "ALL";
                } else {
                    throw std::invalid_argument(
                        "services.effects.remove_with_pain_delta body_part must be a GameId<body_part> or \"ALL\"" );
                }
            } else if( key == "exact_base" ) {
                if( !value.is<bool>() ) {
                    throw std::invalid_argument(
                        "services.effects.remove_with_pain_delta exact_base must be a boolean" );
                }
                exact_base = value.as<bool>();
            } else {
                throw std::invalid_argument(
                    "services.effects.remove_with_pain_delta received unknown option '" + key + "'" );
            }
        }
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *character = creature->as_character();
    if( character == nullptr ) {
        return make_game_error_result( state, {
            "wrong_target", "services.effects.remove_with_pain_delta requires a character handle"
        } );
    }
    const efftype_id id( requested_id.value() );
    ccb::domains::character::remove_effect_with_pain_delta(
        *character, id, target_part, delta, exact_base );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table adjust_effect_intensity(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const std::int64_t requested_delta,
    const std::optional<script_game_id> &requested_body_part,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.adjust_intensity" );
    if( requested_delta < -maximum_effect_intensity_delta ||
        requested_delta > maximum_effect_intensity_delta ) {
        throw std::invalid_argument(
            "services.effects.adjust_intensity delta must be within -1000..1000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bodypart_id> body_part =
        effect_body_part(
            requested_body_part,
            "services.effects.adjust_intensity" );
    const efftype_id id( requested_id.value() );
    effect *entry = find_effect( *creature, id, body_part );
    int before = 0;
    int after = 0;
    bool changed = false;
    bool removed = false;
    if( entry != nullptr ) {
        if( id == effect_onfire && creature->is_pending_fire_removal( *entry ) ) {
            return make_game_error_result( state, { "rejected", "The fire is already being removed" } );
        }
        before = entry->get_intensity();
        const std::int64_t requested_after =
            static_cast<std::int64_t>( before ) + requested_delta;
        if( requested_after <= 0 ) {
            const bodypart_id selected_body_part = entry->get_bp();
            removed = creature->remove_effect( id, selected_body_part );
            changed = removed;
        } else {
            std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
            if( Character *ch = creature->as_character();
                ch && requested_delta != 0 &&
                ccb::domains::character::is_pain_relief_effect( id, entry->get_bp() ) ) {
                pain_reaction.emplace( *ch );
            }
            entry->set_intensity( static_cast<int>( requested_after ) );
            after = entry->get_intensity();
            changed = after != before;
            if( changed ) {
                const efftype_id changed_id = entry->get_id();
                const bodypart_id changed_body_part = entry->get_bp();
                creature->notify_effect_int_change(
                    changed_id, after, changed_body_part );
            }
        }
        creature = resolve_exact_creature(
                       handle, runtime_generation,
                       world_generation, error );
        if( creature == nullptr ) {
            return make_game_error_result( state, *error );
        }
    }
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = after;
    value["changed"] = changed;
    value["removed"] = removed;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct effect_update_options {
    std::optional<script_game_id> body_part;
    std::optional<script_time_duration> duration;
    std::optional<int> intensity;
    std::optional<bool> permanent;
};

effect_update_options read_update_options(
    const sol::table &requested )
{
    effect_update_options result;
    for( const auto &entry : requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.effects.update option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "body_part" ) {
            if( !value.is<script_game_id>() ) {
                throw std::invalid_argument(
                    "services.effects.update body_part must be a GameId" );
            }
            result.body_part = value.as<script_game_id>();
        } else if( key == "duration" ) {
            if( !value.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    "services.effects.update duration must be a TimeDuration" );
            }
            const script_time_duration duration =
                value.as<script_time_duration>();
            validate_effect_duration(
                duration, "services.effects.update" );
            result.duration = duration;
        } else if( key == "intensity" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.effects.update intensity must be an integer" );
            }
            const lua_Integer intensity = value.as<lua_Integer>();
            if( intensity < 1 ||
                intensity > maximum_effect_assignment_intensity ) {
                throw std::invalid_argument(
                    "services.effects.update intensity is outside its limit" );
            }
            result.intensity = static_cast<int>( intensity );
        } else if( key == "permanent" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    "services.effects.update permanent must be a boolean" );
            }
            result.permanent = value.as<bool>();
        } else {
            throw std::invalid_argument(
                "services.effects.update received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

sol::table update_effect(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::table &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.update" );
    const effect_update_options options =
        read_update_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bodypart_id> body_part =
        effect_body_part(
            options.body_part,
            "services.effects.update" );
    effect *entry = find_effect(
                        *creature,
                        efftype_id( requested_id.value() ),
                        body_part );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The creature does not have the requested effect"
        } );
    }
    if( entry->get_id() == effect_onfire && creature->is_pending_fire_removal( *entry ) ) {
        return make_game_error_result( state, { "rejected", "The fire is already being removed" } );
    }
    const time_point now = calendar::now( creature->world() );
    sol::table before = snapshot_effect( state, *entry, now );
    creature = resolve_exact_creature(
                   handle, runtime_generation,
                   world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    entry = find_effect(
                *creature,
                efftype_id( requested_id.value() ),
                body_part );
    if( entry == nullptr ) {
        return make_game_error_result( state, {
            "not_found", "The effect was removed while its state was captured"
        } );
    }
    if( entry->get_id() == effect_onfire && creature->is_pending_fire_removal( *entry ) ) {
        return make_game_error_result( state, { "rejected", "The fire is already being removed" } );
    }
    const efftype_id changed_id = entry->get_id();
    const bodypart_id changed_body_part = entry->get_bp();
    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    if( Character *ch = creature->as_character();
        ch && ( options.duration || options.intensity ) &&
        ccb::domains::character::is_pain_relief_effect( changed_id, changed_body_part ) ) {
        pain_reaction.emplace( *ch );
    }
    const int previous_intensity = entry->get_intensity();
    if( options.duration ) {
        entry->set_duration( options.duration->to_native() );
    }
    if( options.intensity ) {
        entry->set_intensity( *options.intensity );
    }
    if( options.permanent ) {
        if( *options.permanent ) {
            entry->pause_effect();
        } else {
            entry->unpause_effect();
        }
    }
    const int changed_intensity = entry->get_intensity();
    const bool intensity_changed = changed_intensity != previous_intensity;
    if( intensity_changed ) {
        creature->notify_effect_int_change(
            changed_id, changed_intensity, changed_body_part );
    }
    if( intensity_changed || pain_reaction ) {
        pain_reaction.reset();
        creature = resolve_exact_creature(
                       handle, runtime_generation,
                       world_generation, error );
        if( creature == nullptr ) {
            return make_game_error_result( state, *error );
        }
        entry = find_effect(
                    *creature, changed_id,
                    std::optional<bodypart_id>( changed_body_part ) );
    }
    std::optional<effect> after_snapshot;
    if( entry != nullptr ) {
        after_snapshot = *entry;
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    if( after_snapshot ) {
        value["after"] = snapshot_effect( state, *after_snapshot, now );
    } else {
        value["after"] = sol::nil;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void register_effect_query_api(
    sol::table &effects,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    effects.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<int> &limit ) {
        require_read();
        return list_effects(
                   lua_state, handle, limit,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    effects.set_function(
        "has",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
            const std::optional<script_game_id> &body_part,
    const std::optional<double> &intensity ) {
        require_read();
        return has_effect(
                   lua_state, handle, id, body_part, intensity,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    effects.set_function(
        "exact_intensity",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const std::optional<script_game_id> &body_part ) {
        require_read();
        if( id.kind() != "effect" ) {
            throw std::invalid_argument( "services.effects.exact_intensity requires GameId<effect>" );
        }
        const std::optional<bodypart_id> requested = effect_body_part(
                    body_part, "services.effects.exact_intensity" );
        const bodypart_id part = requested.value_or( bodypart_str_id::NULL_ID().id() );
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Creature *const creature = resolve_exact_creature(
                                             handle, current_runtime_generation(), current_world_generation(), error );
        if( creature == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const effect &entry = creature->get_effect( efftype_id( id.value() ), part );
        return make_game_value_result( state, entry.is_null() ?
                                       sol::make_object( state, sol::nil ) :
                                       sol::make_object( state, entry.get_intensity() ) );
    } );
    effects.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const std::optional<script_game_id> &body_part ) {
        require_read();
        return get_effect(
                   lua_state, handle, id, body_part,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_effect_mutation_api(
    sol::table &effects,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    effects.set_function(
        "add",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
            const script_time_duration & duration,
    const sol::optional<sol::table> &options ) {
        require_write();
        return add_effect(
                   lua_state, handle, id, duration, options,
                   current_runtime_generation, current_world_generation );
    } );
    effects.set_function(
        "remove",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const std::optional<script_game_id> &body_part ) {
        require_write();
        return remove_effect(
                   lua_state, handle, id, body_part,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    effects.set_function(
        "remove_with_pain_delta",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id, const int delta,
    const sol::optional<sol::table> &options ) {
        require_write();
        return remove_effect_with_pain_delta(
                   lua_state, handle, id, delta, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    effects.set_function(
        "adjust_intensity",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id, const std::int64_t delta,
    const std::optional<script_game_id> &body_part ) {
        require_write();
        return adjust_effect_intensity(
                   lua_state, handle, id, delta, body_part,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    effects.set_function(
        "update",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const sol::table & options ) {
        require_write();
        return update_effect(
                   lua_state, handle, id, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void install_effect_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table effects = lua.create_table();
    register_effect_query_api(
        effects, current_runtime_generation, current_world_generation, require_read );
    register_effect_mutation_api(
        effects, current_runtime_generation, current_world_generation, require_write );
    services["effects"] = std::move( effects );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
