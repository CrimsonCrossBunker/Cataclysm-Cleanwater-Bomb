#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/creatures/creature.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/wound.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform::rt_services_detail
{

namespace
{
template<typename RuntimeGenFn, typename WorldGenFn>
Character *resolve_character_target(
    sol::state_view lua_state,
    const cata::lua_platform::game_handle &handle,
    const RuntimeGenFn &runtime_generation,
    const WorldGenFn &world_generation,
    const char *method_name,
    sol::table &error_out )
{
    const cata::lua_platform::native_handle_result<Creature> resolved =
        handle.resolve_creature( runtime_generation(), world_generation() );
    if( !resolved ) {
        error_out = cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        return nullptr;
    }
    Character *character = resolved.value->as_character();
    if( character == nullptr ) {
        error_out = cata::lua_platform::make_game_error_result( lua_state, {
            "wrong_target", std::string( method_name ) + " requires a character handle"
        } );
        return nullptr;
    }
    return character;
}

bool same_wounds( const std::vector<wound> &lhs, const std::vector<wound> &rhs )
{
    if( lhs.size() != rhs.size() ) {
        return false;
    }
    for( std::size_t index = 0; index < lhs.size(); ++index ) {
        if( lhs[index].type != rhs[index].type ||
            lhs[index].get_base_pain() != rhs[index].get_base_pain() ||
            lhs[index].get_pain() != rhs[index].get_pain() ||
            lhs[index].get_healing_time() != rhs[index].get_healing_time() ||
            lhs[index].get_healing_progress() != rhs[index].get_healing_progress() ) {
            return false;
        }
    }
    return true;
}

void install_bionics_extras( sol::table &services, const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    sol::table bionics = services["bionics"];
    bionics.set_function( "summary", [require_read, runtime_generation, world_generation](
    sol::this_state state, const cata::lua_platform::game_handle & handle ) {
        require_read();
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.bionics.summary", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const auto energy_value = []( const units::energy & value ) {
            return cata::lua_platform::script_unit_value::from_canonical_integer(
                       "energy", "millijoule", value.value() );
        };
        sol::table value = lua_state.create_table();
        value["installed_count"] = character->num_bionics();
        value["power"] = energy_value( character->get_power_level() );
        value["maximum_power"] = energy_value( character->get_max_power_level() );
        value["has_capacity"] = ccb::domains::character::has_max_power( *character );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    bionics.set_function( "grant", [require_write, runtime_generation, world_generation](
                              sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "bionic" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.bionics.grant requires a valid GameId<bionic>" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.bionics.grant", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const int before = character->num_bionics();
        const bionic_uid uid = character->add_bionic( bionic_id( id.value() ) );
        sol::table value = lua_state.create_table();
        value["changed"] = character->num_bionics() != before;
        value["uid"] = static_cast<std::uint64_t>( uid );
        value["count"] = character->num_bionics();
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    bionics.set_function( "remove_type", [require_write, runtime_generation, world_generation](
                              sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "bionic" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.bionics.remove_type requires a valid GameId<bionic>" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.bionics.remove_type", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        bool changed = false;
        if( const std::optional<bionic *> installed =
                character->find_bionic_by_type( bionic_id( id.value() ) ) ) {
            character->remove_bionic( **installed );
            changed = true;
        }
        sol::table value = lua_state.create_table();
        value["changed"] = changed;
        value["count"] = character->num_bionics();
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    services["bionics"] = std::move( bionics );
}

void require_wound_body_part_id( const cata::lua_platform::script_game_id &body_part_id,
                                 const char *method_name )
{
    if( body_part_id.kind() != "body_part" || !body_part_id.is_valid() ) {
        throw std::invalid_argument(
            std::string( method_name ) + " requires a valid GameId<body_part>" );
    }
}

void require_wound_and_body_part_ids( const cata::lua_platform::script_game_id &body_part_id,
                                      const cata::lua_platform::script_game_id &wound_id,
                                      const char *method_name )
{
    require_wound_body_part_id( body_part_id, method_name );
    if( wound_id.kind() != "wound" || !wound_id.is_valid() ) {
        throw std::invalid_argument(
            std::string( method_name ) + " requires a valid GameId<wound>" );
    }
}

void install_wounds_strict_extras( sol::table &wounds, const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;
    wounds.set_function( "snapshot", [require_read, runtime_generation, world_generation](
                             sol::this_state state,
                             const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & body_part_id ) {
        require_read();
        require_wound_body_part_id( body_part_id, "services.wounds.snapshot" );
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.wounds.snapshot", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const bodypart_id native_part_id = bodypart_str_id( body_part_id.value() ).id();
        if( !character->has_part( native_part_id, body_part_filter::strict ) ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part", "services.wounds.snapshot requires an exact character body part"
            } );
        }
        const bodypart *part = character->get_part( native_part_id );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state,
                                                make_wound_snapshot( lua_state, *part ) ) );
    } );
    wounds.set_function( "add", [require_write, runtime_generation, world_generation](
                             sol::this_state state,
                             const cata::lua_platform::game_handle & handle,
                             const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        require_wound_and_body_part_ids( body_part_id, wound_id, "services.wounds.add" );
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.wounds.add", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const bodypart_id native_part_id = bodypart_str_id( body_part_id.value() ).id();
        if( !character->has_part( native_part_id, body_part_filter::strict ) ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part", "services.wounds.add requires an exact character body part"
            } );
        }
        bodypart *part = character->get_part( native_part_id );
        const wound_type_id native_wound_id( wound_id.value() );
        if( bodypart::is_thermal_wound( native_wound_id ) ) {
            return add_thermal_wound_result( lua_state, *character, *part, native_wound_id );
        }
        const std::vector<wound> before_native = part->get_wounds();
        sol::table before = make_wound_snapshot( lua_state, *part );
        const int limit = native_wound_id->get_limit();
        const std::size_t existing_count = std::count_if(
                                               before_native.begin(), before_native.end(),
        [&native_wound_id]( const wound & existing ) {
            return existing.type == native_wound_id;
        } );
        if( limit == 0 || existing_count < static_cast<std::size_t>( limit ) ) {
            ccb::domains::character::apply_wound( *character,  native_part_id, native_wound_id );
        }
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        value["changed"] = !same_wounds( before_native, part->get_wounds() );
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    wounds.set_function( "remove", [require_write, runtime_generation, world_generation](
                             sol::this_state state,
                             const cata::lua_platform::game_handle & handle,
                             const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        require_wound_and_body_part_ids( body_part_id, wound_id, "services.wounds.remove" );
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.wounds.remove", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const bodypart_id native_part_id = bodypart_str_id( body_part_id.value() ).id();
        if( !character->has_part( native_part_id, body_part_filter::strict ) ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part", "services.wounds.remove requires an exact character body part"
            } );
        }
        bodypart *part = character->get_part( native_part_id );
        sol::table before = make_wound_snapshot( lua_state, *part );
        const std::size_t count_before = part->get_wounds().size();
        part->remove_all_wounds_of_type( wound_type_id( wound_id.value() ) );
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        const bool changed = part->get_wounds().size() != count_before;
        if( changed ) {
            character->on_stat_change( "perceived_pain", character->get_perceived_pain() );
        }
        value["changed"] = changed;
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
}

void install_wounds_direct_extras( sol::table &wounds, const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_write = ctx.require_write;
    wounds.set_function( "add_unbounded", [require_write, runtime_generation, world_generation](
                             sol::this_state state,
                             const cata::lua_platform::game_handle & handle,
                             const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        require_wound_and_body_part_ids(
            body_part_id, wound_id, "services.wounds.add_unbounded" );
        const bodypart_str_id native_body_part_id( body_part_id.value() );
        if( !native_body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.add_unbounded requires a registered body part id" );
        }
        const wound_type_id native_wound_id( wound_id.value() );
        if( !native_wound_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.add_unbounded requires a registered wound id" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.wounds.add_unbounded", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        bodypart *part = character->get_part( native_body_part_id.id() );
        if( part == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part",
                "services.wounds.add_unbounded found no native next-best body part"
            } );
        }
        if( bodypart::is_thermal_wound( native_wound_id ) ) {
            return add_thermal_wound_result( lua_state, *character, *part, native_wound_id );
        }
        const std::vector<wound> before_native = part->get_wounds();
        sol::table before = make_wound_snapshot( lua_state, *part );
        part->add_or_worsen_wound( *character, native_wound_id );
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        value["changed"] = !same_wounds( before_native, part->get_wounds() );
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    wounds.set_function( "remove_all_direct", [require_write, runtime_generation, world_generation](
                             sol::this_state state,
                             const cata::lua_platform::game_handle & handle,
                             const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        require_wound_and_body_part_ids(
            body_part_id, wound_id, "services.wounds.remove_all_direct" );
        const bodypart_str_id native_body_part_id( body_part_id.value() );
        if( !native_body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.remove_all_direct requires a registered body part id" );
        }
        const wound_type_id native_wound_id( wound_id.value() );
        if( !native_wound_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.remove_all_direct requires a registered wound id" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.wounds.remove_all_direct", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        bodypart *part = character->get_part( native_body_part_id.id() );
        if( part == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part",
                "services.wounds.remove_all_direct found no native next-best body part"
            } );
        }
        sol::table before = make_wound_snapshot( lua_state, *part );
        const std::size_t count_before = part->get_wounds().size();
        part->remove_all_wounds_of_type( native_wound_id );
        const bool changed = part->get_wounds().size() != count_before;
        if( changed && bodypart::is_thermal_wound( native_wound_id ) ) {
            character->on_stat_change( "perceived_pain", character->get_perceived_pain() );
        }
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        value["changed"] = changed;
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
}

void install_morale_extras( sol::state &lua, sol::table &services,
                            const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_write = ctx.require_write;
    sol::table morale = lua.create_table();
    morale.set_function( "add", [require_write, runtime_generation, world_generation](
                             sol::this_state state, const cata::lua_platform::game_handle & handle,
                             const cata::lua_platform::script_game_id & id,
                             const std::int64_t bonus, const std::int64_t max_bonus,
    const sol::optional<sol::table> &options ) {
        require_write();
        if( id.kind() != "morale" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.morale.add requires a valid GameId<morale>" );
        }
        if( bonus < std::numeric_limits<int>::min() ||
            bonus > std::numeric_limits<int>::max() ||
            max_bonus < std::numeric_limits<int>::min() ||
            max_bonus > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "services.morale.add bonus values exceed native integer bounds" );
        }
        time_duration duration = 1_hours;
        time_duration decay_start = 30_minutes;
        bool capped = false;
        if( options ) {
            for( const auto &entry : *options ) {
                const sol::object key_object = entry.first;
                if( key_object.get_type() != sol::type::string ) {
                    throw std::invalid_argument(
                        "services.morale.add option keys must be strings" );
                }
                const std::string key = key_object.as<std::string>();
                const sol::object value = entry.second;
                if( key == "duration" || key == "decay_start" ) {
                    if( !value.is<cata::lua_platform::script_time_duration>() ) {
                        throw std::invalid_argument(
                            "services.morale.add time options must be TimeDuration values" );
                    }
                    const time_duration native =
                        value.as<cata::lua_platform::script_time_duration>().to_native();
                    if( native < 0_turns ) {
                        throw std::invalid_argument(
                            "services.morale.add time options cannot be negative" );
                    }
                    if( key == "duration" ) {
                        duration = native;
                    } else {
                        decay_start = native;
                    }
                } else if( key == "capped" ) {
                    if( !value.is<bool>() ) {
                        throw std::invalid_argument(
                            "services.morale.add capped must be a boolean" );
                    }
                    capped = value.as<bool>();
                } else {
                    throw std::invalid_argument(
                        "services.morale.add received unknown option '" + key + "'" );
                }
            }
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.morale.add", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const morale_type native_id( id.value() );
        const int before = character->has_morale( native_id );
        character->add_morale( native_id, static_cast<int>( bonus ),
                               static_cast<int>( max_bonus ), duration, decay_start, capped );
        const int after = character->has_morale( native_id );
        sol::table result = lua_state.create_table();
        result["changed"] = after != before;
        result["before"] = before;
        result["after"] = after;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( result ) ) );
    } );
    morale.set_function( "remove", [require_write, runtime_generation, world_generation](
                             sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "morale" || !id.is_valid() ) {
            throw std::invalid_argument(
                "services.morale.remove requires a valid GameId<morale>" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.morale.remove", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const morale_type native_id( id.value() );
        const int before = character->has_morale( native_id );
        ccb::domains::character::rem_morale( *character,  native_id );
        const int after = character->has_morale( native_id );
        sol::table result = lua_state.create_table();
        result["changed"] = after != before;
        result["before"] = before;
        result["after"] = after;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( result ) ) );
    } );
    services["morale"] = std::move( morale );
}

void install_martial_arts_extras( sol::table &services, const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_write = ctx.require_write;
    sol::table martial_arts = services["martial_arts"];
    martial_arts.set_function( "learn", [require_write, runtime_generation, world_generation](
                                   sol::this_state state,
                                   const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "martial_art" ) {
            throw std::invalid_argument(
                "services.martial_arts.learn requires GameId<martial_art>" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.martial_arts.learn", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const matype_id native_id( id.value() );
        const bool before = character->has_martialart( native_id );
        character->progression().martial_arts_data->add_martialart( native_id );
        const bool known = character->has_martialart( native_id );
        sol::table value = lua_state.create_table();
        value["changed"] = known != before;
        value["known"] = known;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    martial_arts.set_function( "forget", [require_write, runtime_generation, world_generation](
                                   sol::this_state state,
                                   const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "martial_art" ) {
            throw std::invalid_argument(
                "services.martial_arts.forget requires GameId<martial_art>" );
        }
        sol::state_view lua_state( state );
        sol::table target_error;
        Character *character = resolve_character_target(
                                   lua_state, handle, runtime_generation, world_generation,
                                   "services.martial_arts.forget", target_error );
        if( character == nullptr ) {
            return target_error;
        }
        const matype_id native_id( id.value() );
        const bool before = character->has_martialart( native_id );
        character->progression().martial_arts_data->clear_style( native_id );
        const bool known = character->has_martialart( native_id );
        sol::table value = lua_state.create_table();
        value["changed"] = known != before;
        value["known"] = known;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    services["martial_arts"] = std::move( martial_arts );
}

} // namespace

void install_services_character_extras( sol::state &lua, sol::table &services,
                                        const service_install_context &ctx )
{
    install_bionics_extras( services, ctx );
    sol::table wounds = lua.create_table();
    install_wounds_strict_extras( wounds, ctx );
    install_wounds_direct_extras( wounds, ctx );
    wounds.set_function( "count", [ctx]( sol::this_state state,
                                         const cata::lua_platform::game_handle & handle,
                                         const cata::lua_platform::script_game_id & wound_id,
    const sol::optional<cata::lua_platform::script_game_id> &body_part_id ) {
        ctx.require_read();
        return wound_count_service( state, handle, wound_id, body_part_id, ctx );
    } );
    wounds.set_function( "remove_all_parts", [ctx]( sol::this_state state,
                         const cata::lua_platform::game_handle & handle,
                         const cata::lua_platform::script_game_id & wound_id,
    const sol::optional<cata::lua_platform::script_game_id> &body_part_id ) {
        ctx.require_write();
        return wound_remove_all_parts_service( state, handle, wound_id, body_part_id, ctx );
    } );
    wounds.set_function( "save_thermal_snapshot", [ctx]( sol::this_state state,
                         const cata::lua_platform::game_handle & handle,
    const std::string & slot, const sol::optional<bool> &include_hp ) {
        ctx.require_write();
        return wound_save_thermal_snapshot_service( state, handle, slot, include_hp, ctx );
    } );
    wounds.set_function( "restore_thermal_snapshot", [ctx]( sol::this_state state,
                         const cata::lua_platform::game_handle & handle,
    const std::string & slot, const sol::optional<sol::table> &options ) {
        ctx.require_write();
        return wound_restore_thermal_snapshot_service( state, handle, slot, options, ctx );
    } );
    wounds.set_function( "record_last_damage", [ctx]( sol::this_state state,
                         const cata::lua_platform::game_handle & handle,
                         const cata::lua_platform::script_game_id & body_part_id,
    const int amount, const sol::optional<int> &pain ) {
        ctx.require_write();
        return wound_record_last_damage_service( state, handle, body_part_id, amount, pain, ctx );
    } );
    wounds.set_function( "revert_last_damage", [ctx]( sol::this_state state,
    const cata::lua_platform::game_handle & handle, const bool revert ) {
        ctx.require_write();
        return wound_revert_last_damage_service( state, handle, revert, ctx );
    } );
    services["wounds"] = std::move( wounds );
    install_morale_extras( lua, services, ctx );
    install_martial_arts_extras( services, ctx );
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
