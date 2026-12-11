#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_bionics.h"

#include "domains/systems/calendar.h"
extern "C" {
#include <lua.h>
}
#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_PARTIAL_BIONIC_LIMB( "PARTIAL_BIONIC_LIMB" );

#include "scripting/lua_platform/bionics/bionics_internal.h"

namespace cata::lua_platform
{
using namespace bionics_detail;

namespace
{
sol::table install_instance(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "bionic", "services.bionics.install" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( character->num_bionics() >= maximum_instance_limit ) {
        return make_game_error_result(
        state, {
            "limit_reached",
            "The character has reached the script bionic limit"
        } );
    }
    const bionic_id id( requested_id.value() );
    if( character->has_bionic( id ) &&
        !id->dupes_allowed ) {
        return make_game_error_result(
        state, {
            "duplicate",
            "The bionic does not allow duplicate installations"
        } );
    }
    const bionic_uid uid =
        character->add_bionic( id, 0, true );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bionic *> installed =
        character->find_bionic_by_uid( uid );
    if( uid == 0 || !installed ) {
        return make_game_error_result(
        state, {
            "rejected",
            "The character rejected the bionic installation"
        } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_instance( state, **installed ) ) );
}

sol::table remove_instance(
    sol::this_state lua, const game_handle &handle,
    const std::uint64_t uid,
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
    const std::optional<bionic *> installed =
        find_instance( *character, uid );
    if( !installed ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The character does not have a bionic with that uid"
        } );
    }
    if( ( *installed )->is_included() ) {
        return make_game_error_result(
        state, {
            "included_bionic",
            "Included bionics cannot be removed directly; remove their parent bionic instead"
        } );
    }
    sol::table removed = snapshot_instance(
                             state, **installed );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bionic *> current_instance =
        find_instance( *character, uid );
    if( !current_instance ) {
        return make_game_error_result( state, {
            "not_found", "The bionic was removed while its state was captured"
        } );
    }
    character->remove_bionic( **current_instance );
    Character *after_character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( after_character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int remaining_bionics = after_character->num_bionics();
    sol::table value = state.create_table();
    value["removed"] = std::move( removed );
    value["remaining"] = remaining_bionics;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_power(
    sol::this_state lua, const game_handle &handle,
    const script_unit_value &requested_power,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const units::energy power = native_energy(
                                    requested_power,
                                    "services.bionics.set_power" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const units::energy before =
        character->get_power_level();
    character->set_power_level( power );
    const units::energy after = character->get_power_level();
    const units::energy maximum = character->get_max_power_level();
    const bool clamped = after != power;
    sol::table value = state.create_table();
    value["before"] = energy_value( before );
    value["after"] = energy_value( after );
    value["maximum"] = energy_value( maximum );
    value["clamped"] = clamped;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_activation(
    sol::this_state lua, const game_handle &handle,
    const std::uint64_t uid, const bool active,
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
    const std::optional<bionic *> installed =
        find_instance( *character, uid );
    if( !installed ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The character does not have a bionic with that uid"
        } );
    }
    if( active && !( **installed ).info().activated ) {
        return make_game_error_result(
        state, {
            "not_activatable",
            "The requested bionic is passive"
        } );
    }
    if( active &&
        ( **installed ).info().activate_remove_cbm ) {
        return make_game_error_result(
        state, {
            "unsafe_activation",
            "Self-removing bionics cannot be activated through Lua"
        } );
    }
    const units::energy power_before =
        character->get_power_level();
    sol::table before = snapshot_instance(
                            state, **installed );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bionic *> current_instance =
        find_instance( *character, uid );
    if( !current_instance ) {
        return make_game_error_result( state, {
            "not_found", "The bionic was removed while its state was captured"
        } );
    }
    const bool accepted = active ?
                          character->activate_bionic( **current_instance ) :
                          character->deactivate_bionic( **current_instance );
    Character *after_character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( after_character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bionic *> after_instance =
        after_character->find_bionic_by_uid(
            static_cast<bionic_uid>( uid ) );
    std::optional<bionic_instance_snapshot> after_snapshot;
    if( after_instance ) {
        after_snapshot = capture_instance( **after_instance );
    }
    const units::energy power_after = after_character->get_power_level();

    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["before"] = std::move( before );
    if( after_snapshot ) {
        value["after"] = snapshot_instance(
                             state, *after_snapshot );
    } else {
        value["after"] = sol::nil;
    }
    value["power_before"] = energy_value( power_before );
    value["power_after"] = energy_value( power_after );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct configuration {
    std::optional<bool> auto_shutdown;
    std::optional<bool> show_sprite;
    std::optional<float> safe_fuel_threshold;
};

configuration read_configuration( const sol::table &requested )
{
    configuration result;
    for( const auto &entry : requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.bionics.configure option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "auto_shutdown" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    "services.bionics.configure auto_shutdown must be a boolean" );
            }
            result.auto_shutdown = value.as<bool>();
        } else if( key == "show_sprite" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    "services.bionics.configure show_sprite must be a boolean" );
            }
            result.show_sprite = value.as<bool>();
        } else if( key == "safe_fuel_threshold" ) {
            if( !value.is<double>() ) {
                throw std::invalid_argument(
                    "services.bionics.configure safe_fuel_threshold must be a number" );
            }
            const double threshold = value.as<double>();
            if( !std::isfinite( threshold ) ||
                threshold < -1.0 || threshold > 1.0 ) {
                throw std::invalid_argument(
                    "services.bionics.configure safe_fuel_threshold is outside [-1, 1]" );
            }
            result.safe_fuel_threshold =
                static_cast<float>( threshold );
        } else {
            throw std::invalid_argument(
                "services.bionics.configure received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

sol::table configure_instance(
    sol::this_state lua, const game_handle &handle,
    const std::uint64_t uid, const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const configuration options =
        read_configuration( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bionic *> installed =
        find_instance( *character, uid );
    if( !installed ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The character does not have a bionic with that uid"
        } );
    }
    sol::table before = snapshot_instance(
                            state, **installed );
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bionic *> current_instance =
        find_instance( *character, uid );
    if( !current_instance ) {
        return make_game_error_result( state, {
            "not_found", "The bionic was removed while its state was captured"
        } );
    }
    if( options.auto_shutdown ) {
        ( **current_instance ).auto_shutdown =
            *options.auto_shutdown;
    }
    if( options.show_sprite ) {
        ( **current_instance ).show_sprite =
            *options.show_sprite;
    }
    if( options.safe_fuel_threshold ) {
        ( **current_instance ).set_safe_fuel_thresh(
            *options.safe_fuel_threshold );
    }
    const bionic_instance_snapshot after_snapshot =
        capture_instance( **current_instance );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_instance( state, after_snapshot );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

bool is_bionic_limb( const bodypart_id &part )
{
    return part->has_flag( json_flag_BIONIC_LIMB ) ||
           part->has_flag( json_flag_PARTIAL_BIONIC_LIMB );
}

std::optional<sol::table> bionic_limb_repair_state(
    sol::state_view lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool apply,
    std::optional<game_handle_error> &error )
{
    struct limb_repair {
        bodypart_id part;
        int before = 0;
        int after = 0;
        int maximum = 0;
        bool bite = false;
        bool bleed = false;
    };
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return std::nullopt;
    }
    std::vector<limb_repair> limbs;
    int total_missing = 0;
    for( const bodypart_id &part : character->get_all_body_parts(
             get_body_part_flags::only_main ) ) {
        if( !is_bionic_limb( part ) ) {
            continue;
        }
        limb_repair entry;
        entry.part = part;
        entry.before = character->get_part_hp_cur( part );
        entry.after = entry.before;
        entry.maximum = character->get_part_hp_max( part );
        entry.bite = character->has_effect( effect_bite, part.id() );
        entry.bleed = character->has_effect( effect_bleed, part.id() );
        total_missing += std::max( 0, entry.maximum - entry.before );
        limbs.push_back( entry );
    }
    const bool needed = total_missing > 0;
    if( apply && needed ) {
        for( const limb_repair &entry : limbs ) {
            const int missing = std::max( 0, entry.maximum - entry.before );
            if( missing > 0 ) {
                character->heal( entry.part, missing );
                character = resolve_exact_character(
                                handle, runtime_generation,
                                world_generation, error );
                if( character == nullptr ) {
                    return std::nullopt;
                }
            }
            if( entry.bite ) {
                character->remove_effect( effect_bite, entry.part );
                character = resolve_exact_character(
                                handle, runtime_generation,
                                world_generation, error );
                if( character == nullptr ) {
                    return std::nullopt;
                }
            }
            if( entry.bleed ) {
                character->remove_effect( effect_bleed, entry.part );
                character = resolve_exact_character(
                                handle, runtime_generation,
                                world_generation, error );
                if( character == nullptr ) {
                    return std::nullopt;
                }
            }
        }
    }
    character = resolve_exact_character(
                    handle, runtime_generation,
                    world_generation, error );
    if( character == nullptr ) {
        return std::nullopt;
    }
    for( limb_repair &entry : limbs ) {
        entry.after = character->get_part_hp_cur( entry.part );
    }

    sol::table items = lua.create_table(
                           static_cast<int>( limbs.size() ), 0 );
    for( std::size_t index = 0; index < limbs.size(); ++index ) {
        const limb_repair &entry = limbs[index];
        sol::table item = lua.create_table();
        item["body_part"] = script_game_id(
                                "body_part", entry.part.id().str() );
        item["before"] = entry.before;
        item["after"] = entry.after;
        item["maximum"] = entry.maximum;
        item["missing"] = std::max( 0, entry.maximum - entry.before );
        item["had_bite"] = entry.bite;
        item["had_bleed"] = entry.bleed;
        items[index + 1] = std::move( item );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["limbs"] = limbs.size();
    result["missing_hp"] = total_missing;
    result["price"] = total_missing * 20;
    result["needed"] = needed;
    result["repaired"] = apply && needed;
    return result;
}

sol::table quote_bionic_limb_repairs(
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
    std::optional<sol::table> result = bionic_limb_repair_state(
                                           state, handle, runtime_generation, world_generation,
                                           false, error );
    if( !result ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( *result ) ) );
}

sol::table repair_bionic_limbs(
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
    std::optional<sol::table> result = bionic_limb_repair_state(
                                           state, handle, runtime_generation, world_generation,
                                           true, error );
    if( !result ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( *result ) ) );
}

} // namespace

void install_bionic_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table bionics = lua.create_table();
    bionics.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    bionics.set_function(
        "definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    bionics.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<int> &limit ) {
        require_read();
        return list_instances(
                   lua_state, handle, limit,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::uint64_t uid ) {
        require_read();
        return get_instance(
                   lua_state, handle, uid,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "has",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return has_instance(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "install",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_write();
        return install_instance(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "remove",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::uint64_t uid ) {
        require_write();
        return remove_instance(
                   lua_state, handle, uid,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "set_power",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_unit_value & power ) {
        require_write();
        return set_power(
                   lua_state, handle, power,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "activate",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::uint64_t uid ) {
        require_write();
        return set_activation(
                   lua_state, handle, uid, true,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "deactivate",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::uint64_t uid ) {
        require_write();
        return set_activation(
                   lua_state, handle, uid, false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "configure",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const std::uint64_t uid,
    const sol::table & options ) {
        require_write();
        return configure_instance(
                   lua_state, handle, uid, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    bionics.set_function(
        "quote_limb_repairs",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return quote_bionic_limb_repairs(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    bionics.set_function(
        "repair_limbs",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return repair_bionic_limbs(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    services["bionics"] = std::move( bionics );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
