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

#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_martial_arts.h"
#include "creature.h"
#include "lua_platform_handle.h"
#include "lua_platform_values.h"
#include "type_id.h"
#include "units.h"
#include "wound.h"

namespace cata::lua_platform::rt_services_detail
{

void install_services_character_extras( sol::state &lua, sol::table &services,
                                        const service_install_context &ctx )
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.bionics.summary requires a character handle"
            } );
        }
        const auto energy_value = []( const units::energy & value ) {
            return cata::lua_platform::script_unit_value::from_canonical_integer(
                       "energy", "millijoule", value.value() );
        };
        sol::table value = lua_state.create_table();
        value["installed_count"] = character->num_bionics();
        value["power"] = energy_value( character->get_power_level() );
        value["maximum_power"] = energy_value( character->get_max_power_level() );
        value["has_capacity"] = character->has_max_power();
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.bionics.grant requires a character handle"
            } );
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.bionics.remove_type requires a character handle"
            } );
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
    const auto make_wound_snapshot = []( sol::state_view lua_state,
    const bodypart & part ) {
        sol::table snapshot = lua_state.create_table();
        const std::vector<wound> &native_wounds = part.get_wounds();
        for( std::size_t index = 0; index < native_wounds.size(); ++index ) {
            const wound &entry = native_wounds[index];
            double healing_fraction = static_cast<double>( entry.healing_percentage() );
            if( !std::isfinite( healing_fraction ) ) {
                healing_fraction = 0.0;
            }
            healing_fraction = std::clamp( healing_fraction, 0.0, 1.0 );
            sol::table value = lua_state.create_table();
            value["id"] = cata::lua_platform::script_game_id( "wound", entry.type.str() );
            value["base_pain"] = entry.get_base_pain();
            value["current_pain"] = entry.get_pain();
            value["healing_time"] =
                cata::lua_platform::script_time_duration::from_native( entry.get_healing_time() );
            value["healing_progress"] =
                cata::lua_platform::script_time_duration::from_native( entry.get_healing_progress() );
            value["healing_fraction"] = healing_fraction;
            snapshot[index + 1] = std::move( value );
        }
        return snapshot;
    };
    const auto same_wounds = []( const std::vector<wound> &lhs,
    const std::vector<wound> &rhs ) {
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
    };
    sol::table wounds = lua.create_table();
    wounds.set_function( "snapshot", [require_read, runtime_generation, world_generation,
                                      make_wound_snapshot]( sol::this_state state,
                                              const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & body_part_id ) {
        require_read();
        if( body_part_id.kind() != "body_part" || !body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.snapshot requires a valid GameId<body_part>" );
        }
        sol::state_view lua_state( state );
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.wounds.snapshot requires a character handle"
            } );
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
    wounds.set_function( "add", [require_write, runtime_generation, world_generation,
                                 make_wound_snapshot, same_wounds]( sol::this_state state,
                                         const cata::lua_platform::game_handle & handle,
                                         const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        if( body_part_id.kind() != "body_part" || !body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.add requires a valid GameId<body_part>" );
        }
        if( wound_id.kind() != "wound" || !wound_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.add requires a valid GameId<wound>" );
        }
        sol::state_view lua_state( state );
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.wounds.add requires a character handle"
            } );
        }
        const bodypart_id native_part_id = bodypart_str_id( body_part_id.value() ).id();
        if( !character->has_part( native_part_id, body_part_filter::strict ) ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part", "services.wounds.add requires an exact character body part"
            } );
        }
        bodypart *part = character->get_part( native_part_id );
        const std::vector<wound> before_native = part->get_wounds();
        sol::table before = make_wound_snapshot( lua_state, *part );
        const wound_type_id native_wound_id( wound_id.value() );
        const int limit = native_wound_id->get_limit();
        const std::size_t existing_count = std::count_if(
                                               before_native.begin(), before_native.end(),
        [&native_wound_id]( const wound & existing ) {
            return existing.type == native_wound_id;
        } );
        if( limit == 0 || existing_count < static_cast<std::size_t>( limit ) ) {
            character->apply_wound( native_part_id, native_wound_id );
        }
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        value["changed"] = !same_wounds( before_native, part->get_wounds() );
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    wounds.set_function( "remove", [require_write, runtime_generation, world_generation,
                                    make_wound_snapshot]( sol::this_state state,
                                            const cata::lua_platform::game_handle & handle,
                                            const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        if( body_part_id.kind() != "body_part" || !body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.remove requires a valid GameId<body_part>" );
        }
        if( wound_id.kind() != "wound" || !wound_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.remove requires a valid GameId<wound>" );
        }
        sol::state_view lua_state( state );
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.wounds.remove requires a character handle"
            } );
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
            character->on_stat_change(
                "perceived_pain", character->get_perceived_pain() );
        }
        value["changed"] = changed;
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    wounds.set_function( "add_unbounded", [require_write, runtime_generation, world_generation,
                                           make_wound_snapshot, same_wounds]( sol::this_state state,
                                                   const cata::lua_platform::game_handle & handle,
                                                   const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        if( body_part_id.kind() != "body_part" || !body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.add_unbounded requires a valid GameId<body_part>" );
        }
        if( wound_id.kind() != "wound" || !wound_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.add_unbounded requires a valid GameId<wound>" );
        }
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.wounds.add_unbounded requires a character handle"
            } );
        }
        const bodypart_id native_part_id = native_body_part_id.id();
        bodypart *part = character->get_part( native_part_id );
        if( part == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part", "services.wounds.add_unbounded found no native next-best body part"
            } );
        }
        const std::vector<wound> before_native = part->get_wounds();
        sol::table before = make_wound_snapshot( lua_state, *part );
        part->add_or_worsen_wound( native_wound_id );
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        value["changed"] = !same_wounds( before_native, part->get_wounds() );
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    wounds.set_function( "remove_all_direct", [require_write, runtime_generation, world_generation,
            make_wound_snapshot]( sol::this_state state,
                                  const cata::lua_platform::game_handle & handle,
                                  const cata::lua_platform::script_game_id & body_part_id,
    const cata::lua_platform::script_game_id & wound_id ) {
        require_write();
        if( body_part_id.kind() != "body_part" || !body_part_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.remove_all_direct requires a valid GameId<body_part>" );
        }
        if( wound_id.kind() != "wound" || !wound_id.is_valid() ) {
            throw std::invalid_argument(
                "services.wounds.remove_all_direct requires a valid GameId<wound>" );
        }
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.wounds.remove_all_direct requires a character handle"
            } );
        }
        const bodypart_id native_part_id = native_body_part_id.id();
        bodypart *part = character->get_part( native_part_id );
        if( part == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "missing_part", "services.wounds.remove_all_direct found no native next-best body part"
            } );
        }
        sol::table before = make_wound_snapshot( lua_state, *part );
        const std::size_t count_before = part->get_wounds().size();
        part->remove_all_wounds_of_type( native_wound_id );
        sol::table after = make_wound_snapshot( lua_state, *part );
        sol::table value = lua_state.create_table();
        value["changed"] = part->get_wounds().size() != count_before;
        value["before"] = std::move( before );
        value["after"] = std::move( after );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( value ) ) );
    } );
    services["wounds"] = std::move( wounds );
    sol::table morale = lua.create_table();
    morale.set_function( "add", [require_write, runtime_generation, world_generation](
                             sol::this_state state, const cata::lua_platform::game_handle & handle,
                             const cata::lua_platform::script_game_id & id, const std::int64_t bonus,
    const std::int64_t max_bonus, const sol::optional<sol::table> &options ) {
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.morale.add requires a character handle"
            } );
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
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.morale.remove requires a character handle"
            } );
        }
        const morale_type native_id( id.value() );
        const int before = character->has_morale( native_id );
        character->rem_morale( native_id );
        const int after = character->has_morale( native_id );
        sol::table result = lua_state.create_table();
        result["changed"] = after != before;
        result["before"] = before;
        result["after"] = after;
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( result ) ) );
    } );
    services["morale"] = std::move( morale );
    sol::table martial_arts = services["martial_arts"];
    martial_arts.set_function( "learn", [require_write, runtime_generation, world_generation](
                                   sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "martial_art" ) {
            throw std::invalid_argument(
                "services.martial_arts.learn requires GameId<martial_art>" );
        }
        sol::state_view lua_state( state );
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.martial_arts.learn requires a character handle"
            } );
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
                                   sol::this_state state, const cata::lua_platform::game_handle & handle,
    const cata::lua_platform::script_game_id & id ) {
        require_write();
        if( id.kind() != "martial_art" ) {
            throw std::invalid_argument(
                "services.martial_arts.forget requires GameId<martial_art>" );
        }
        sol::state_view lua_state( state );
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = dynamic_cast<Character *>( resolved.value );
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.martial_arts.forget requires a character handle"
            } );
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

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
