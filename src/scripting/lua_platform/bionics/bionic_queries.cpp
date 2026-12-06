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

#include "scripting/lua_platform/bionics/bionics_internal.h"

namespace cata::lua_platform::bionics_detail
{
namespace
{
template<typename Value>
sol::table body_part_value_page(
    sol::state_view lua,
    const std::map<bodypart_str_id, Value> &values )
{
    return detail::make_bounded_relation_page( lua, values, maximum_body_part_values,
    [&lua]( const auto & entry ) {
        sol::table item = lua.create_table();
        item["body_part"] = script_game_id(
                                "body_part", entry.first.str() );
        item["value"] = entry.second;
        return item;
    } );
}

sol::table protection_page(
    sol::state_view lua,
    const std::map<bodypart_str_id, resistances> &values )
{
    std::size_t total = 0;
    for( const auto &body_part : values ) {
        total += body_part.second.resist_vals.size();
    }
    const std::size_t returned = std::min(
                                     total, maximum_protection_values );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( const auto &body_part : values ) {
        for( const auto &resistance : body_part.second.resist_vals ) {
            if( index >= returned ) {
                break;
            }
            sol::table item = lua.create_table();
            item["body_part"] = script_game_id(
                                    "body_part",
                                    body_part.first.str() );
            item["damage_type"] = script_game_id(
                                      "damage_type",
                                      resistance.first.str() );
            item["resistance"] = resistance.second;
            items[index + 1] = std::move( item );
            ++index;
        }
        if( index >= returned ) {
            break;
        }
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = returned;
    result["truncated"] = returned < total;
    return result;
}

template<typename Id>
void set_optional_id(
    sol::table &table, const std::string &field,
    const Id &id, const std::string &kind )
{
    if( id.is_null() ) {
        table[field] = sol::nil;
    } else {
        table[field] = script_game_id( kind, id.str() );
    }
}

void populate_definition_relations(
    sol::state_view lua, sol::table &result, const bionic_data &definition )
{
    result["flags"] = detail::make_typed_id_page(
                          lua, maximum_relation_values, definition.flags, "json_flag" );
    result["active_flags"] = detail::make_typed_id_page(
                                 lua, maximum_relation_values, definition.active_flags,
                                 "json_flag" );
    result["inactive_flags"] = detail::make_typed_id_page(
                                   lua, maximum_relation_values, definition.inactive_flags,
                                   "json_flag" );
    result["fuel_options"] = detail::make_typed_id_page(
                                 lua, maximum_relation_values, definition.fuel_opts,
                                 "material" );
    result["included_bionics"] = detail::make_typed_id_page(
                                     lua, maximum_relation_values, definition.included_bionics,
                                     "bionic" );
    result["auto_deactivated_bionics"] = detail::make_typed_id_page(
            lua, maximum_relation_values, definition.autodeactivated_bionics,
            "bionic" );
    result["available_upgrades"] = detail::make_typed_id_page(
                                       lua, maximum_relation_values, definition.available_upgrades,
                                       "bionic" );
    result["canceled_mutations"] = detail::make_typed_id_page(
                                       lua, maximum_relation_values, definition.canceled_mutations,
                                       "mutation" );
    result["mutation_conflicts"] = detail::make_typed_id_page(
                                       lua, maximum_relation_values, definition.mutation_conflicts,
                                       "mutation" );
    result["mutations_on_removal"] = detail::make_typed_id_page(
                                         lua, maximum_relation_values, definition.give_mut_on_removal,
                                         "mutation" );
    result["martial_arts"] = detail::make_typed_id_page(
                                 lua, maximum_relation_values, definition.ma_styles,
                                 "martial_art" );
    result["passive_pseudo_items"] = detail::make_typed_id_page(
                                         lua, maximum_relation_values, definition.passive_pseudo_items,
                                         "item" );
    result["toggled_pseudo_items"] = detail::make_typed_id_page(
                                         lua, maximum_relation_values, definition.toggled_pseudo_items,
                                         "item" );
    result["enchantments"] = detail::make_string_id_page(
                                 lua, maximum_relation_values, definition.enchantments );
    result["proficiencies"] = detail::make_string_id_page(
                                  lua, maximum_relation_values, definition.proficiencies );
    const std::vector<effect_on_condition_id> empty_eocs;
    result["activation_eocs"] = detail::make_string_id_page(
                                    lua, maximum_relation_values, empty_eocs );
    result["processing_eocs"] = detail::make_string_id_page(
                                    lua, maximum_relation_values, empty_eocs );
    result["deactivation_eocs"] = detail::make_string_id_page(
                                      lua, maximum_relation_values, empty_eocs );
}

sol::table learned_spells_page(
    sol::state_view lua, const bionic_data &definition )
{
    const std::size_t spell_count = std::min(
                                        definition.learned_spells.size(),
                                        maximum_relation_values );
    sol::table spell_items = lua.create_table(
                                 static_cast<int>( spell_count ), 0 );
    std::size_t spell_index = 0;
    for( const auto &spell : definition.learned_spells ) {
        if( spell_index >= spell_count ) {
            break;
        }
        sol::table item = lua.create_table();
        item["id"] = script_game_id(
                         "spell", spell.first.str() );
        item["level"] = spell.second;
        spell_items[spell_index + 1] = std::move( item );
        ++spell_index;
    }
    sol::table learned_spells = lua.create_table();
    learned_spells["items"] = std::move( spell_items );
    learned_spells["total"] =
        definition.learned_spells.size();
    learned_spells["returned"] = spell_count;
    learned_spells["truncated"] =
        spell_count < definition.learned_spells.size();
    return learned_spells;
}

sol::table snapshot_definition(
    sol::state_view lua, const bionic_data &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "bionic", definition.id.str() );
    result["name"] = definition.name.translated();
    result["description"] =
        definition.description.translated();

    sol::table power = lua.create_table();
    power["activation"] =
        energy_value( definition.power_activate );
    power["deactivation"] =
        energy_value( definition.power_deactivate );
    power["over_time"] =
        energy_value( definition.power_over_time );
    power["trigger"] =
        energy_value( definition.power_trigger );
    power["capacity"] = energy_value( definition.capacity );
    power["charge_time"] =
        script_time_duration::from_native(
            definition.charge_time );
    result["power"] = std::move( power );

    result["activated"] = definition.activated;
    result["activated_on_install"] =
        definition.activated_on_install;
    result["included"] = definition.included;
    result["duplicates_allowed"] =
        definition.dupes_allowed;
    result["removes_on_activation"] =
        definition.activate_remove_cbm;
    result["remote_fueled"] =
        definition.is_remote_fueled;
    result["exothermic_power_generation"] =
        definition.exothermic_power_gen;
    result["fuel_efficiency"] =
        definition.fuel_efficiency;
    result["passive_fuel_efficiency"] =
        definition.passive_fuel_efficiency;
    if( definition.coverage_power_gen_penalty ) {
        result["coverage_power_generation_penalty"] =
            *definition.coverage_power_gen_penalty;
    } else {
        result["coverage_power_generation_penalty"] = sol::nil;
    }

    populate_definition_relations( lua, result, definition );

    set_optional_id(
        result, "upgraded_bionic",
        definition.upgraded_bionic, "bionic" );
    set_optional_id(
        result, "required_bionic",
        definition.required_bionic, "bionic" );
    set_optional_id(
        result, "fake_weapon",
        definition.fake_weapon, "item" );
    set_optional_id(
        result, "power_generation_emission",
        definition.power_gen_emission, "emit" );
    result["installation_requirement"] =
        definition.installation_requirement.str();
    if( definition.cant_remove_reason ) {
        result["cannot_remove_reason"] =
            definition.cant_remove_reason->translated();
    } else {
        result["cannot_remove_reason"] = sol::nil;
    }
    result["environmental_protection"] =
        body_part_value_page( lua, definition.env_protec );
    result["occupied_body_parts"] =
        body_part_value_page(
            lua, definition.occupied_bodyparts );
    result["encumbrance"] =
        body_part_value_page(
            lua, definition.encumbrance );
    result["damage_protection"] =
        protection_page( lua, definition.protec );
    result["learned_spells"] = learned_spells_page( lua, definition );
    return result;
}

struct definition_options {
    std::size_t offset = 0;
    int limit = default_definition_limit;
};

definition_options read_definition_options(
    const sol::optional<sol::table> &requested )
{
    definition_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.bionics.definitions option keys must be strings" );
        }
        const sol::object value = entry.second;
        if( !value.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.bionics.definitions options must be integers" );
        }
        const lua_Integer number = value.as<lua_Integer>();
        if( number < 0 ) {
            throw std::invalid_argument(
                "services.bionics.definitions options cannot be negative" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min<lua_Integer>(
                                    number,
                                    maximum_definition_offset ) );
        } else if( key == "limit" ) {
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   number, maximum_definition_limit ) );
        } else {
            throw std::invalid_argument(
                "services.bionics.definitions received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

int instance_limit( const sol::optional<int> &requested )
{
    const int value = requested.value_or(
                          default_instance_limit );
    if( value < 0 ) {
        throw std::invalid_argument(
            "services.bionics.list limit cannot be negative" );
    }
    return std::min( value, maximum_instance_limit );
}

} // namespace

void require_id_kind( const script_game_id &id, const std::string &kind,
                      const std::string &api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" + kind + ">" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<" + kind + ">" );
    }
}

script_unit_value energy_value( const units::energy &value )
{
    return script_unit_value::from_canonical_integer(
               "energy", "millijoule", value.value() );
}

units::energy native_energy(
    const script_unit_value &value, const std::string &api_name )
{
    if( value.kind() != "energy" ) {
        throw std::invalid_argument(
            api_name + " requires an energy UnitValue" );
    }
    const std::int64_t millijoule = value.canonical_integer();
    if( millijoule < 0 ||
        millijoule > maximum_power_millijoule ) {
        throw std::invalid_argument(
            api_name + " energy is outside its limit" );
    }
    return units::energy(
               millijoule, units::energy::unit_type{} );
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options )
{
    const definition_options options =
        read_definition_options( requested_options );
    std::vector<const bionic_data *> definitions;
    const std::vector<bionic_data> &all =
        bionic_data::get_all();
    definitions.reserve( all.size() );
    for( const bionic_data &definition : all ) {
        definitions.push_back( &definition );
    }
    std::sort(
        definitions.begin(), definitions.end(),
    []( const bionic_data * lhs, const bionic_data * rhs ) {
        // Stable API IDs must not depend on the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->id.str() < rhs->id.str();
    } );
    const std::size_t offset = std::min(
                                   options.offset,
                                   definitions.size() );
    const std::size_t returned = std::min(
                                     definitions.size() - offset,
                                     static_cast<std::size_t>( options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_definition(
                               state, *definitions[offset + index] );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = definitions.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < definitions.size();
    return result;
}

sol::table get_definition(
    sol::this_state lua, const script_game_id &requested_id )
{
    require_id_kind(
        requested_id, "bionic", "services.bionics.definition" );
    sol::state_view state( lua );
    return snapshot_definition(
               state, bionic_id( requested_id.value() ).obj() );
}

bionic_instance_snapshot capture_instance( const bionic &installed )
{
    return {
        installed.get_uid(),
        installed.get_parent_uid(),
        installed.id.str(),
        installed.info().name.translated(),
        installed.info().description.translated(),
        installed.invlet,
        installed.powered,
        installed.powered &&installed.incapacitated_time <= 0_turns,
        installed.info().activated,
        installed.is_included(),
        installed.show_sprite,
        installed.auto_shutdown,
        installed.charge_timer,
        installed.incapacitated_time,
        installed.get_safe_fuel_thresh(),
        installed.is_safe_fuel_on(),
        installed.has_weapon()
    };
}

sol::table snapshot_instance(
    sol::state_view lua, const bionic_instance_snapshot &installed )
{
    sol::table result = lua.create_table();
    result["uid"] = installed.uid;
    result["parent_uid"] = installed.parent_uid;
    result["id"] = script_game_id(
                       "bionic", installed.id );
    result["name"] = installed.name;
    result["description"] = installed.description;
    result["invlet"] = std::string( 1, installed.invlet );
    result["powered"] = installed.powered;
    result["active"] = installed.active;
    result["activatable"] = installed.activatable;
    result["included"] = installed.included;
    result["show_sprite"] = installed.show_sprite;
    result["auto_shutdown"] = installed.auto_shutdown;
    result["charge_timer"] =
        script_time_duration::from_native(
            installed.charge_timer );
    result["incapacitated_time"] =
        script_time_duration::from_native(
            installed.incapacitated_time );
    result["safe_fuel_threshold"] =
        installed.safe_fuel_threshold;
    result["safe_fuel_enabled"] =
        installed.safe_fuel_enabled;
    result["has_weapon"] = installed.has_weapon;
    return result;
}

sol::table snapshot_instance(
    sol::state_view lua, const bionic &installed )
{
    return snapshot_instance( std::move( lua ), capture_instance( installed ) );
}

sol::table list_instances(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_limit,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const int limit = instance_limit( requested_limit );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bionic_collection &installed = *character->body_state().my_bionics;
    const std::size_t total = installed.size();
    const std::size_t returned = std::min(
                                     total,
                                     static_cast<std::size_t>( limit ) );
    std::vector<bionic_instance_snapshot> snapshots;
    snapshots.reserve( returned );
    for( std::size_t index = 0; index < returned; ++index ) {
        snapshots.push_back( capture_instance( installed[index] ) );
    }
    const units::energy power = character->get_power_level();
    const units::energy maximum_power = character->get_max_power_level();
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_instance(
                               state, snapshots[index] );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = total;
    value["returned"] = returned;
    value["limit"] = limit;
    value["truncated"] = returned < total;
    value["power"] = energy_value( power );
    value["maximum_power"] = energy_value( maximum_power );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

std::optional<bionic *> find_instance(
    Character &character, const std::uint64_t requested_uid )
{
    if( requested_uid == 0 ||
        requested_uid >
        std::numeric_limits<bionic_uid>::max() ) {
        return std::nullopt;
    }
    return character.find_bionic_by_uid(
               static_cast<bionic_uid>( requested_uid ) );
}

sol::table get_instance(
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
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_instance( state, **installed ) ) );
}

sol::table has_instance(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "bionic", "services.bionics.has" );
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
                   state, character->has_bionic(
                       bionic_id( requested_id.value() ) ) ) );
}


} // namespace cata::lua_platform::bionics_detail

#endif // CATA_ENABLE_LUA_PLATFORM
