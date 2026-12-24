#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_needs.h"

extern "C" {
#include <lua.h>
}
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"

#include "scripting/lua_platform/needs/needs_internal.h"
#include "domains/character/char_health_ops.h"

namespace cata::lua_platform
{
using namespace needs_detail;

namespace needs_detail
{
sol::table snapshot_needs(
    sol::state_view lua, const Character &character )
{
    sol::table result = lua.create_table();
    result["hunger"] = character.get_hunger();
    result["starvation"] = character.get_starvation();
    result["thirst"] = character.get_thirst();
    result["instant_thirst"] =
        character.get_instant_thirst();
    result["sleepiness"] = character.get_sleepiness();
    result["sleep_deprivation"] =
        character.get_sleep_deprivation();
    result["stamina"] = character.get_stamina();
    result["stamina_max"] = character.get_stamina_max();
    result["focus"] = character.get_focus();
    result["effective_focus"] =
        character.get_effective_focus();
    result["radiation"] = character.get_rad();
    result["painkiller"] = character.get_painkiller();
    result["oxygen"] = character.metabolism().oxygen;
    result["oxygen_max"] = ccb::domains::character::get_oxygen_max( character );
    result["stimulant"] = character.get_stim();
    result["stored_kcal"] = character.get_stored_kcal();
    result["healthy_kcal"] = character.get_healthy_kcal();
    result["kcal_fraction"] = character.get_kcal_percent();
    result["kcal_speed_penalty"] =
        ccb::domains::character::kcal_speed_penalty( character );
    result["daily_sleep"] =
        script_time_duration::from_native(
            ccb::domains::character::get_daily_sleep( character ) );
    result["continuous_sleep"] =
        script_time_duration::from_native(
            ccb::domains::character::get_continuous_sleep( character ) );
    result["lifestyle"] = character.get_lifestyle();
    result["daily_health"] =
        ccb::domains::character::get_daily_health( character );
    result["health_tally"] =
        ccb::domains::character::get_health_tally( character );
    return result;
}
} // namespace needs_detail

namespace
{

sol::table get_needs(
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
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_needs(
                       state, *character ) ) );
}

struct need_adjustments {
    std::optional<int> hunger;
    std::optional<int> thirst;
    std::optional<int> sleepiness;
    std::optional<int> sleep_deprivation;
    std::optional<int> stamina;
    std::optional<int> focus;
    std::optional<int> radiation;
    std::optional<int> painkiller;
    std::optional<int> oxygen;
    std::optional<int> stimulant;
};

need_adjustments read_need_adjustments(
    const sol::table &requested, const std::string &api_name, const bool bounded = true )
{
    need_adjustments result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "hunger" && key != "thirst" &&
            key != "sleepiness" &&
            key != "sleep_deprivation" &&
            key != "stamina" && key != "focus" &&
            key != "radiation" && key != "painkiller" &&
            key != "oxygen" && key != "stimulant" ) {
            throw std::invalid_argument(
                api_name + " received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<int>() ) {
            throw std::invalid_argument(
                api_name + " option '" + key +
                "' must be an integer" );
        }
        const int value = entry.second.as<int>();
        if( ( bounded || key == "focus" ) && ( value < -maximum_need_magnitude ||
                                               value > maximum_need_magnitude ) ) {
            throw std::invalid_argument(
                api_name + " option '" + key +
                "' must be within -1000000..1000000" );
        }
        if( key == "hunger" ) {
            result.hunger = value;
        } else if( key == "thirst" ) {
            result.thirst = value;
        } else if( key == "sleepiness" ) {
            result.sleepiness = value;
        } else if( key == "sleep_deprivation" ) {
            result.sleep_deprivation = value;
        } else if( key == "stamina" ) {
            result.stamina = value;
        } else if( key == "focus" ) {
            result.focus = value;
        } else if( key == "radiation" ) {
            result.radiation = value;
        } else if( key == "painkiller" ) {
            result.painkiller = value;
        } else if( key == "oxygen" ) {
            result.oxygen = value;
        } else {
            result.stimulant = value;
        }
    }
    if( !result.hunger && !result.thirst &&
        !result.sleepiness && !result.sleep_deprivation &&
        !result.stamina && !result.focus &&
        !result.radiation && !result.painkiller &&
        !result.oxygen && !result.stimulant ) {
        throw std::invalid_argument(
            api_name + " requires at least one adjustment" );
    }
    return result;
}

sol::table set_needs(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_adjustments,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const need_adjustments adjustments =
        read_need_adjustments(
            requested_adjustments, "services.needs.set", false );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before =
        snapshot_needs( state, *character );
    if( adjustments.hunger ) {
        character->set_hunger( *adjustments.hunger );
    }
    if( adjustments.thirst ) {
        character->set_thirst( *adjustments.thirst );
    }
    if( adjustments.sleepiness ) {
        character->set_sleepiness( *adjustments.sleepiness );
    }
    if( adjustments.sleep_deprivation ) {
        character->set_sleep_deprivation(
            *adjustments.sleep_deprivation );
    }
    if( adjustments.stamina ) {
        character->set_stamina( *adjustments.stamina );
    }
    if( adjustments.focus ) {
        character->mod_focus(
            *adjustments.focus - character->get_focus() );
    }
    if( adjustments.radiation ) {
        character->set_rad( *adjustments.radiation );
    }
    if( adjustments.painkiller ) {
        character->set_painkiller( *adjustments.painkiller );
    }
    if( adjustments.oxygen ) {
        character->metabolism().oxygen = std::clamp(
                                             *adjustments.oxygen, 0,
                                             ccb::domains::character::get_oxygen_max( *character ) );
    }
    if( adjustments.stimulant ) {
        character->set_stim( *adjustments.stimulant );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table modify_needs(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_deltas,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const need_adjustments deltas =
        read_need_adjustments(
            requested_deltas, "services.needs.modify" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before =
        snapshot_needs( state, *character );
    if( deltas.hunger ) {
        character->mod_hunger( *deltas.hunger );
    }
    if( deltas.thirst ) {
        character->mod_thirst( *deltas.thirst );
    }
    if( deltas.sleepiness ) {
        character->mod_sleepiness( *deltas.sleepiness );
    }
    if( deltas.sleep_deprivation ) {
        ccb::domains::character::mod_sleep_deprivation( *character,
                *deltas.sleep_deprivation );
    }
    if( deltas.stamina ) {
        character->mod_stamina( *deltas.stamina );
    }
    if( deltas.focus ) {
        character->mod_focus( *deltas.focus );
    }
    if( deltas.radiation ) {
        character->mod_rad( *deltas.radiation );
    }
    if( deltas.painkiller ) {
        character->mod_painkiller( *deltas.painkiller );
    }
    if( deltas.oxygen ) {
        character->metabolism().oxygen = std::clamp(
                                             character->metabolism().oxygen + *deltas.oxygen,
                                             0, ccb::domains::character::get_oxygen_max( *character ) );
    }
    if( deltas.stimulant ) {
        character->mod_stim( *deltas.stimulant );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table fill_stomach_needs(
    sol::this_state lua_state, const game_handle &handle, const double capacity_fraction,
    const double calories_per_ml, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const double volume = units::to_milliliter( character->metabolism().stomach.capacity(
                              *character ) ) *
                          capacity_fraction;
    if( !std::isfinite( volume ) || volume < 0 ||
        volume > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "services.needs.fill_stomach target volume is outside its native range" );
    }
    const int amount_ml = std::max( static_cast<int>( volume ) -
                                    units::to_milliliter( character->metabolism().stomach.contains() ), 0 );
    const double calories = amount_ml * calories_per_ml;
    if( !std::isfinite( calories ) || calories < 0 ||
        calories > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "services.needs.fill_stomach calories are outside the native range" );
    }
    if( amount_ml > 0 ) {
        character->metabolism().stomach.mod_calories( static_cast<int>( calories ) );
        character->metabolism().stomach.mod_contents( units::from_milliliter( amount_ml ) );
    }
    return make_game_value_result( state, sol::make_object( state, amount_ml ) );
}

sol::table vomit_character(
    sol::this_state lua_state, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    character->vomit();
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table fall_asleep_character(
    sol::this_state lua_state, const game_handle &handle, const script_time_duration &duration,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    character->fall_asleep( duration.to_native() );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

void register_core_and_stomach_needs(
    sol::table &needs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    needs.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_needs(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & adjustments ) {
        require_write();
        return set_needs(
                   lua_state, handle, adjustments,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & deltas ) {
        require_write();
        return modify_needs(
                   lua_state, handle, deltas,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set_calories",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const int kcal ) {
        require_write();
        return set_calories(
                   lua_state, handle, kcal,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_calories",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const int delta,
    const sol::optional<bool> &ignore_weariness ) {
        require_write();
        return modify_calories(
                   lua_state, handle, delta,
                   ignore_weariness.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "fill_stomach",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle, const double capacity_fraction,
    const double calories_per_ml ) {
        require_write();
        return fill_stomach_needs(
                   lua_state, handle, capacity_fraction, calories_per_ml,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "vomit",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return vomit_character(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "fall_asleep",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const script_time_duration & duration ) {
        require_write();
        return fall_asleep_character(
                   lua_state, handle, duration,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_gut_and_vitamin_needs(
    sol::table &needs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    needs.set_function(
        "get_gut_calories",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_gut_calories(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set_gut_calories",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const int kcal ) {
        require_write();
        return set_gut_calories(
                   lua_state, handle, kcal,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_gut_calories",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const int delta ) {
        require_write();
        return modify_gut_calories(
                   lua_state, handle, delta,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "get_gut_vitamin",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle, const script_game_id & id ) {
        require_read();
        return get_gut_vitamin(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set_gut_vitamin",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle, const script_game_id & id,
    const int amount ) {
        require_write();
        return set_gut_vitamin(
                   lua_state, handle, id, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_gut_vitamin",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle, const script_game_id & id,
    const int delta ) {
        require_write();
        return modify_gut_vitamin(
                   lua_state, handle, id, delta,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "get_vitamin",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return get_vitamin(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set_vitamin",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const int amount ) {
        require_write();
        return set_vitamin(
                   lua_state, handle, id, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_vitamin",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id, const int delta ) {
        require_write();
        return modify_vitamin(
                   lua_state, handle, id, delta,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "daily_calories",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const sol::optional<int> &day,
    const sol::optional<std::string> &type ) {
        require_read();
        return get_daily_calories(
                   lua_state, handle, day, type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_morale_sleep_health_and_pain_needs(
    sol::table &needs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    needs.set_function(
        "modify_raw_pain",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, int delta ) {
        require_write();
        return modify_raw_pain_character(
                   lua_state, handle, delta,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "morale",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<script_game_id> &type ) {
        require_read();
        return get_morale(
                   lua_state, handle, type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "add_morale",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & type, const int bonus,
    const sol::optional<sol::table> &options ) {
        require_write();
        return add_morale(
                   lua_state, handle, type, bonus, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "remove_morale",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & type ) {
        require_write();
        return remove_morale(
                   lua_state, handle, type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "clear_morale",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return clear_morale(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_sleep",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & adjustments ) {
        require_write();
        return modify_sleep(
                   lua_state, handle, adjustments,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "reset_sleep",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & scope ) {
        require_write();
        return reset_sleep(
                   lua_state, handle, scope,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set_health",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & adjustments ) {
        require_write();
        return set_health(
                   lua_state, handle, adjustments,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_health",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & deltas ) {
        require_write();
        return modify_health(
                   lua_state, handle, deltas,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_pain",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, int delta ) {
        require_write();
        return modify_pain_character(
                   lua_state, handle, delta,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_base_pain_and_relief_needs(
    sol::table &needs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    needs.set_function(
        "get_base_pain",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_base_pain_creature(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "set_base_pain",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, int amount ) {
        require_write();
        return set_base_pain_creature(
                   lua_state, handle, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "modify_base_pain",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, int delta ) {
        require_write();
        return modify_base_pain_creature(
                   lua_state, handle, delta,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    needs.set_function(
        "relieve_pain",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle, int amount,
    const script_game_id & thermal_relief, const script_time_duration & duration ) {
        require_write();
        return relieve_pain_character(
                   lua_state, handle, amount, thermal_relief, duration,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void install_need_api(
    sol::table &services,
    std::function<game_handle_runtime()> current_runtime_generation,
    std::function<std::size_t()> current_world_generation,
    std::function<void()> require_read,
    std::function<void()> require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table needs = lua.create_table();
    register_core_and_stomach_needs(
        needs, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_gut_and_vitamin_needs(
        needs, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_morale_sleep_health_and_pain_needs(
        needs, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_base_pain_and_relief_needs(
        needs, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["needs"] = std::move( needs );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
