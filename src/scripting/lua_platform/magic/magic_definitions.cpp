#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_magic.h"

#include <coordinates.h>
#include <dialogue_helpers.h>
#include <enum_bitset.h>
extern "C" {
#include <lua.h>
}
#include <magic_type.h>
#include <pimpl.h>
#include <point.h>
#include <translation.h>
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

#include "calendar.h"
#include "character_action_guard.h"
#include "enum_conversions.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "lua_platform_relation_page.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "mod_manager.h"
#include "player_activity.h"
#include "type_id.h"

#include "scripting/lua_platform/magic/magic_internal.h"

namespace cata::lua_platform::magic_detail
{
void require_spell_id(
    const script_game_id &id, const std::string &api_name )
{
    if( id.kind() != "spell" ) {
        throw std::invalid_argument(
            api_name + " requires GameId<spell>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<spell>" );
    }
}

void require_spell_school_id(
    const script_game_id &id, const std::string &api_name )
{
    if( id.kind() != "mutation" ) {
        throw std::invalid_argument(
            api_name + " requires GameId<mutation> for the spell school" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid spell-school mutation id" );
    }
}

void require_mod_id(
    const script_game_id &id, const std::string &api_name )
{
    if( id.kind() != "mod" ) {
        throw std::invalid_argument(
            api_name + " requires GameId<mod> for the source mod" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid source mod id" );
    }
}

void require_finite_spell_adjustment(
    const double amount, const std::string &api_name )
{
    if( !std::isfinite( amount ) ||
        std::abs( amount ) > maximum_spell_adjustment ) {
        throw std::invalid_argument(
            api_name + " amount is outside its finite limit" );
    }
}

sol::table numeric_formula(
    sol::state_view lua, const dbl_or_var &formula )
{
    sol::table result = lua.create_table();
    const bool minimum_constant =
        formula.min.is_constant();
    const bool has_maximum = formula.max.has_value();
    const bool maximum_constant =
        !has_maximum || formula.max->is_constant();
    if( minimum_constant ) {
        result["minimum"] = formula.min.constant();
    } else {
        result["minimum"] = sol::nil;
    }
    if( has_maximum ) {
        if( maximum_constant ) {
            result["maximum"] =
                formula.max->constant();
        } else {
            result["maximum"] = sol::nil;
        }
    } else if( minimum_constant ) {
        result["maximum"] = formula.min.constant();
    } else {
        result["maximum"] = sol::nil;
    }
    result["random_range"] = has_maximum;
    result["dynamic"] =
        !minimum_constant || !maximum_constant;
    return result;
}

sol::table additional_spell_page(
    sol::state_view lua,
    const std::vector<fake_spell> &spells )
{
    return detail::make_bounded_relation_page( lua, spells, maximum_relation_values,
    [&lua]( const fake_spell & entry ) {
        sol::table item = lua.create_table();
        item["id"] = script_game_id(
                         "spell", entry.id.str() );
        item["level"] = entry.level;
        item["force_target_source"] = entry.self;
        item["trigger_once_in"] =
            entry.trigger_once_in;
        if( entry.max_level ) {
            item["maximum_level"] = *entry.max_level;
        } else {
            item["maximum_level"] = sol::nil;
        }
        return item;
    } );
}

sol::table learned_spell_page(
    sol::state_view lua,
    const std::map<std::string, int> &spells )
{
    return detail::make_bounded_relation_page( lua, spells, maximum_relation_values,
    [&lua]( const auto & entry ) {
        sol::table item = lua.create_table();
        item["id"] = script_game_id(
                         "spell", entry.first );
        item["level"] = entry.second;
        return item;
    } );
}

sol::table valid_target_page(
    sol::state_view lua,
    const enum_bitset<spell_target> &targets )
{
    std::vector<std::string> values;
    for( int raw = 0;
         raw < static_cast<int>(
             spell_target::num_spell_targets ); ++raw ) {
        const spell_target target =
            static_cast<spell_target>( raw );
        if( targets.test( target ) ) {
            values.push_back(
                io::enum_to_string( target ) );
        }
    }
    return detail::make_string_page(
               std::move( lua ), maximum_relation_values, values );
}

sol::table source_page(
    sol::state_view lua,
    const std::vector<std::pair<spell_id, mod_id>> &sources )
{
    return detail::make_bounded_relation_page( lua, sources, maximum_relation_values,
    [&lua]( const auto & entry ) {
        sol::table item = lua.create_table();
        item["spell"] = script_game_id(
                            "spell",
                            entry.first.str() );
        item["mod"] = script_game_id(
                          "mod",
                          entry.second.str() );
        return item;
    } );
}

sol::table snapshot_definition(
    sol::state_view lua, const spell_type &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "spell", definition.id.str() );
    result["name"] = definition.name.translated();
    result["description"] =
        definition.description.translated();
    result["message"] = definition.message.translated();
    result["teachable"] = definition.teachable;
    result["effect"] = definition.effect_name;
    result["effect_data"] = definition.effect_str;
    result["shape"] =
        io::enum_to_string( definition.spell_area );
    result["energy_source"] =
        io::enum_to_string(
            definition.get_energy_source() );

    set_optional_typed_id(
        result, "skill", definition.skill, "skill" );
    set_optional_typed_id(
        result, "spell_class",
        definition.spell_class, "mutation" );
    set_optional_typed_id(
        result, "damage_type",
        definition.dmg_type, "damage_type" );
    if( definition.field ) {
        result["field"] = script_game_id(
                              "field",
                              definition.field->id().str() );
    } else {
        result["field"] = sol::nil;
    }
    if( definition.magic_type ) {
        result["magic_type"] =
            definition.magic_type->str();
    } else {
        result["magic_type"] = sol::nil;
    }
    set_optional_string_id(
        result, "components",
        definition.spell_components );
    set_optional_string_id(
        result, "explosion_light",
        definition.explosion_light );
    if( definition.get_energy_source() ==
        magic_energy_type::vitamin ) {
        result["vitamin_energy_source"] =
            script_game_id(
                "vitamin",
                definition.vitamin_energy_source().str() );
    } else {
        result["vitamin_energy_source"] = sol::nil;
    }

    sol::table formulas = lua.create_table();
    formulas["field_chance"] = numeric_formula(
                                   lua,
                                   definition.field_chance );
    formulas["minimum_field_intensity"] = numeric_formula(
            lua, definition.min_field_intensity );
    formulas["field_intensity_increment"] = numeric_formula(
            lua, definition.field_intensity_increment );
    formulas["maximum_field_intensity"] = numeric_formula(
            lua, definition.max_field_intensity );
    formulas["field_intensity_variance"] = numeric_formula(
            lua, definition.field_intensity_variance );
    formulas["minimum_accuracy"] = numeric_formula(
                                       lua,
                                       definition.min_accuracy );
    formulas["accuracy_increment"] = numeric_formula(
                                         lua,
                                         definition.accuracy_increment );
    formulas["maximum_accuracy"] = numeric_formula(
                                       lua,
                                       definition.max_accuracy );
    formulas["minimum_damage"] = numeric_formula(
                                     lua,
                                     definition.min_damage );
    formulas["damage_increment"] = numeric_formula(
                                       lua,
                                       definition.damage_increment );
    formulas["maximum_damage"] = numeric_formula(
                                     lua,
                                     definition.max_damage );
    formulas["minimum_range"] = numeric_formula(
                                    lua,
                                    definition.min_range );
    formulas["range_increment"] = numeric_formula(
                                      lua,
                                      definition.range_increment );
    formulas["maximum_range"] = numeric_formula(
                                    lua,
                                    definition.max_range );
    formulas["minimum_area"] = numeric_formula(
                                   lua, definition.min_aoe );
    formulas["area_increment"] = numeric_formula(
                                     lua, definition.aoe_increment );
    formulas["maximum_area"] = numeric_formula(
                                   lua, definition.max_aoe );
    formulas["minimum_damage_over_time"] = numeric_formula(
            lua, definition.min_dot );
    formulas["damage_over_time_increment"] = numeric_formula(
            lua, definition.dot_increment );
    formulas["maximum_damage_over_time"] = numeric_formula(
            lua, definition.max_dot );
    formulas["minimum_duration_moves"] = numeric_formula(
            lua, definition.min_duration );
    formulas["duration_increment_moves"] = numeric_formula(
            lua, definition.duration_increment );
    formulas["maximum_duration_moves"] = numeric_formula(
            lua, definition.max_duration );
    formulas["minimum_pierce"] = numeric_formula(
                                     lua,
                                     definition.min_pierce );
    formulas["pierce_increment"] = numeric_formula(
                                       lua,
                                       definition.pierce_increment );
    formulas["maximum_pierce"] = numeric_formula(
                                     lua,
                                     definition.max_pierce );
    formulas["minimum_bash_scaling"] = numeric_formula(
                                           lua, definition.min_bash_scaling );
    formulas["bash_scaling_increment"] = numeric_formula(
            lua, definition.bash_scaling_increment );
    formulas["maximum_bash_scaling"] = numeric_formula(
                                           lua, definition.max_bash_scaling );
    formulas["base_energy_cost"] = numeric_formula(
                                       lua,
                                       definition.base_energy_cost );
    formulas["energy_increment"] = numeric_formula(
                                       lua,
                                       definition.energy_increment );
    formulas["final_energy_cost"] = numeric_formula(
                                        lua,
                                        definition.final_energy_cost );
    formulas["difficulty"] = numeric_formula(
                                 lua, definition.difficulty );
    formulas["projectiles"] = numeric_formula(
                                  lua,
                                  definition.multiple_projectiles );
    formulas["maximum_level"] = numeric_formula(
                                    lua,
                                    definition.max_level );
    formulas["base_casting_time_moves"] = numeric_formula(
            lua, definition.base_casting_time );
    formulas["casting_time_increment_moves"] = numeric_formula(
            lua, definition.casting_time_increment );
    formulas["final_casting_time_moves"] = numeric_formula(
            lua, definition.final_casting_time );
    result["formulas"] = std::move( formulas );

    sol::table channel = lua.create_table();
    channel["turns"] = definition.channelling_turns;
    channel["spell"] = definition.channel_spell;
    channel["end_spell"] = definition.channel_end_spell;
    channel["interrupt_spell"] =
        definition.channel_interrupt_spell;
    channel["uses_energy"] =
        definition.channel_uses_energy;
    result["channel"] = std::move( channel );

    sol::table sound = lua.create_table();
    sound["description"] =
        definition.sound_description.translated();
    sound["ambient"] = definition.sound_ambient;
    sound["id"] = definition.sound_id;
    sound["variant"] = definition.sound_variant;
    result["sound"] = std::move( sound );

    result["valid_targets"] = valid_target_page(
                                  lua,
                                  definition.valid_targets );
    result["flags"] = detail::make_string_page(
                          lua, maximum_relation_values, definition.flags );
    result["targeted_monsters"] = detail::make_typed_id_page(
                                      lua, maximum_relation_values, definition.targeted_monster_ids,
                                      "monster" );
    result["targeted_species"] = detail::make_typed_id_page(
                                     lua, maximum_relation_values, definition.targeted_species_ids,
                                     "species" );
    result["ignored_species"] = detail::make_typed_id_page(
                                    lua, maximum_relation_values, definition.ignored_species_ids,
                                    "species" );
    result["additional_spells"] = additional_spell_page(
                                      lua,
                                      definition.additional_spells );
    result["learned_spells"] = learned_spell_page(
                                   lua,
                                   definition.learn_spells );
    result["sources"] = source_page(
                            lua, definition.src );
    return result;
}

page_options read_page_options(
    const sol::optional<sol::table> &requested,
    const int default_limit, const int maximum_limit,
    const std::string &api_name )
{
    page_options result;
    result.limit = default_limit;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const sol::object value = entry.second;
        if( !value.is<lua_Integer>() ) {
            throw std::invalid_argument(
                api_name + " options must be integers" );
        }
        const lua_Integer number = value.as<lua_Integer>();
        if( number < 0 ) {
            throw std::invalid_argument(
                api_name + " options cannot be negative" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min<lua_Integer>(
                                    number, maximum_offset ) );
        } else if( key == "limit" ) {
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   number, maximum_limit ) );
        } else {
            std::string message = api_name;
            message += " received unknown option '";
            message += key;
            message += "'";
            throw std::invalid_argument( message );
        }
    }
    return result;
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options )
{
    const page_options options = read_page_options(
                                     requested_options,
                                     default_definition_limit,
                                     maximum_definition_limit,
                                     "services.spells.definitions" );
    std::vector<const spell_type *> definitions;
    const std::vector<spell_type> &all =
        spell_type::get_all();
    definitions.reserve( all.size() );
    for( const spell_type &definition : all ) {
        definitions.push_back( &definition );
    }
    std::sort(
        definitions.begin(), definitions.end(),
    []( const spell_type * lhs, const spell_type * rhs ) {
        // Stable API IDs must not depend on the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->id.str() < rhs->id.str();
    } );
    const std::size_t offset = std::min(
                                   options.offset,
                                   definitions.size() );
    const std::size_t returned = std::min(
                                     definitions.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_definition(
                               state,
                               *definitions[offset + index] );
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
    require_spell_id(
        requested_id, "services.spells.definition" );
    sol::state_view state( lua );
    return snapshot_definition(
               state, spell_id( requested_id.value() ).obj() );
}

} // namespace cata::lua_platform::magic_detail

#endif // CATA_ENABLE_LUA_PLATFORM
