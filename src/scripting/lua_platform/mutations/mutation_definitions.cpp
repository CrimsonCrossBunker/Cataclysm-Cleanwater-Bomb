#if CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/calendar.h"
#include "domains/systems/enums.h"
#include <set>

#include "scripting/lua_platform/lua_platform_mutations.h"

extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_relation_page.h"
#include "domains/character/mutation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

static const mutation_category_id mutation_category_ANY( "ANY" );

#include "scripting/lua_platform/mutations/mutations_internal.h"
#include "domains/character/char_mutations_ops.h"

namespace cata::lua_platform::mutations_detail
{
namespace
{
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

sol::table variant_page(
    sol::state_view lua,
    const std::map<std::string, mutation_variant> &variants )
{
    return detail::make_bounded_relation_page( lua, variants, maximum_relation_values,
    [&lua]( const auto & entry ) {
        const mutation_variant &variant = entry.second;
        sol::table item = lua.create_table();
        item["id"] = variant.id;
        item["name"] = variant.alt_name.translated();
        item["description"] =
            variant.alt_description.translated();
        item["append_description"] = variant.append_desc;
        item["weight"] = variant.weight;
        return item;
    } );
}

sol::table learned_spell_page(
    sol::state_view lua,
    const std::map<spell_id, int> &spells )
{
    return detail::make_bounded_relation_page( lua, spells, maximum_relation_values,
    [&lua]( const auto & entry ) {
        sol::table item = lua.create_table();
        item["id"] = script_game_id(
                         "spell", entry.first.str() );
        item["level"] = entry.second;
        return item;
    } );
}

sol::table quality_page(
    sol::state_view lua,
    const std::map<quality_id, int> &qualities )
{
    return detail::make_bounded_relation_page( lua, qualities, maximum_relation_values,
    [&lua]( const auto & entry ) {
        sol::table item = lua.create_table();
        item["id"] = script_game_id(
                         "quality", entry.first.str() );
        item["level"] = entry.second;
        return item;
    } );
}

sol::table snapshot_definition(
    sol::state_view lua, const mutation_branch &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "mutation", definition.id.str() );
    result["name"] = definition.name();
    result["description"] = definition.desc();

    sol::table availability = lua.create_table();
    availability["valid"] = definition.valid;
    availability["purifiable"] = definition.purifiable;
    availability["threshold"] = definition.threshold;
    availability["strict_threshold_requirement"] =
        definition.strict_threshreq;
    availability["profession"] = definition.profession;
    availability["debug"] = definition.debug;
    availability["player_display"] = definition.player_display;
    availability["vanity"] = definition.vanity;
    availability["dummy"] = definition.dummy;
    availability["mixed_effect"] = definition.mixed_effect;
    availability["starting_trait"] = definition.startingtrait;
    availability["chargen_allows_npc"] =
        definition.chargen_allow_npc;
    availability["random_start_allowed"] =
        definition.random_start_allowed;
    result["availability"] = std::move( availability );

    sol::table activation = lua.create_table();
    activation["activated"] = definition.activated;
    activation["starts_active"] = definition.starts_active;
    activation["cost"] = definition.cost;
    activation["cooldown"] =
        script_time_duration::from_native(
            definition.cooldown );
    activation["uses_sleepiness"] = definition.sleepiness;
    activation["uses_hunger"] = definition.hunger;
    activation["uses_thirst"] = definition.thirst;
    activation["uses_mana"] = definition.mana;
    activation["uses_stamina"] = definition.stamina;
    result["activation"] = std::move( activation );

    sol::table statistics = lua.create_table();
    statistics["points"] = definition.points;
    statistics["vitamin_cost"] = definition.vitamin_cost;
    statistics["visibility"] = definition.visibility;
    statistics["ugliness"] = definition.ugliness;
    statistics["body_temperature_minimum_celsius_delta"] =
        units::to_celsius_delta( definition.bodytemp_min );
    statistics["body_temperature_maximum_celsius_delta"] =
        units::to_celsius_delta( definition.bodytemp_max );
    if( definition.scent_intensity ) {
        statistics["scent_intensity"] =
            *definition.scent_intensity;
    } else {
        statistics["scent_intensity"] = sol::nil;
    }
    result["statistics"] = std::move( statistics );

    sol::table equipment = lua.create_table();
    equipment["destroys_gear"] = definition.destroys_gear;
    equipment["allows_soft_gear"] =
        definition.allow_soft_gear;
    equipment["restricted_body_parts"] = detail::make_typed_id_page(
            lua, maximum_relation_values, definition.restricts_gear, "body_part" );
    equipment["integrated_armor"] = detail::make_typed_id_page(
                                        lua, maximum_relation_values, definition.integrated_armor,
                                        "item" );
    equipment["provided_qualities"] = quality_page(
                                          lua,
                                          definition.provided_qualities );
    result["equipment"] = std::move( equipment );

    set_optional_id(
        result, "spawn_item", definition.spawn_item, "item" );
    set_optional_id(
        result, "ranged_mutation_item",
        definition.ranged_mutation, "item" );

    sol::table relations = lua.create_table();
    relations["prerequisites"] = detail::make_typed_id_page(
                                     lua, maximum_relation_values, definition.prereqs,
                                     "mutation" );
    relations["other_prerequisites"] = detail::make_typed_id_page(
                                           lua, maximum_relation_values, definition.prereqs2,
                                           "mutation" );
    relations["threshold_requirements"] = detail::make_typed_id_page(
            lua, maximum_relation_values, definition.threshreq, "mutation" );
    relations["threshold_substitutes"] = detail::make_typed_id_page(
            lua, maximum_relation_values, definition.threshold_substitutes, "mutation" );
    relations["conflicts_with"] = detail::make_typed_id_page(
                                      lua, maximum_relation_values, definition.cancels,
                                      "mutation" );
    relations["replaced_by"] = detail::make_typed_id_page(
                                   lua, maximum_relation_values, definition.replacements,
                                   "mutation" );
    relations["addition_mutations"] = detail::make_typed_id_page(
                                          lua, maximum_relation_values, definition.additions, "mutation" );
    relations["categories"] = detail::make_typed_id_page(
                                  lua, maximum_relation_values, definition.category,
                                  "mutation_category" );
    relations["types"] = detail::make_string_page(
                             lua, maximum_relation_values, definition.types );
    relations["flags"] = detail::make_typed_id_page(
                             lua, maximum_relation_values, definition.flags,
                             "trait_flag" );
    relations["active_flags"] = detail::make_typed_id_page(
                                    lua, maximum_relation_values, definition.active_flags,
                                    "trait_flag" );
    relations["inactive_flags"] = detail::make_typed_id_page(
                                      lua, maximum_relation_values, definition.inactive_flags,
                                      "trait_flag" );
    result["relations"] = std::move( relations );

    result["variants"] = variant_page(
                             lua, definition.variants );
    result["learned_spells"] = learned_spell_page(
                                   lua, definition.spells_learned );
    result["enchantments"] = detail::make_string_id_page(
                                 lua, maximum_relation_values, definition.enchantments );
    return result;
}

struct definition_options {
    bool native_order = false;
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
                "services.mutations.definitions option keys must be strings" );
        }
        const sol::object value = entry.second;
        const std::string key = key_object.as<std::string>();
        if( key == "order" ) {
            if( value.get_type() != sol::type::string ) {
                throw std::invalid_argument( "services.mutations.definitions order must be id or native" );
            }
            const std::string order = value.as<std::string>();
            if( order != "id" && order != "native" ) {
                throw std::invalid_argument( "services.mutations.definitions order must be id or native" );
            }
            result.native_order = order == "native";
            continue;
        }
        if( !value.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.mutations.definitions options must be integers" );
        }
        const lua_Integer number = value.as<lua_Integer>();
        if( number < 0 ) {
            throw std::invalid_argument(
                "services.mutations.definitions options cannot be negative" );
        }
        if( key == "offset" ) {
            result.offset = static_cast<std::size_t>(
                                std::min<lua_Integer>(
                                    number,
                                    maximum_definition_offset ) );
        } else if( key == "limit" ) {
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   number,
                                   maximum_definition_limit ) );
        } else {
            throw std::invalid_argument(
                "services.mutations.definitions received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

} // namespace

void require_mutation_id(
    const script_game_id &id, const std::string &api_name )
{
    if( id.kind() != "mutation" ) {
        throw std::invalid_argument(
            api_name + " requires GameId<mutation>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<mutation>" );
    }
}

mutation_category_id resolve_mutation_category(
    const sol::optional<script_game_id> &requested,
    const std::string &api_name )
{
    // The native mutation API uses the private ANY sentinel for an omitted
    // category.  Lua represents that sentinel as nil (and accepts the
    // explicit string ID only for migration ergonomics).
    if( !requested || requested->is_null() ) {
        return mutation_category_ANY;
    }
    if( requested->kind() != "mutation_category" ) {
        throw std::invalid_argument(
            api_name + " requires GameId<mutation_category> or nil" );
    }
    if( requested->value() == "ANY" ) {
        return mutation_category_ANY;
    }
    if( !requested->is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<mutation_category>" );
    }
    return mutation_category_id( requested->value() );
}

std::vector<trait_and_var> mutation_state( const Character &character )
{
    std::vector<trait_and_var> result = ccb::domains::character::get_mutations_variants( character, 
                                            true, false );
    std::sort(
        result.begin(), result.end(),
    []( const trait_and_var & lhs, const trait_and_var & rhs ) {
        if( lhs.trait.str() != rhs.trait.str() ) {
            // Stable API identifiers must not depend on the UI locale.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs.trait.str() <
                   rhs.trait.str();
        }
        // Stable API identifiers must not depend on the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs.variant <
               rhs.variant;
    } );
    return result;
}

sol::table mutation_operation_result(
    sol::state_view lua, const std::vector<trait_and_var> &before,
    const std::vector<trait_and_var> &after,
    const std::optional<bool> &accepted )
{
    sol::table value = lua.create_table();
    value["changed"] = before != after;
    value["before_count"] = before.size();
    value["after_count"] = after.size();
    if( accepted ) {
        value["accepted"] = *accepted;
    }
    return value;
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options )
{
    const definition_options options =
        read_definition_options( requested_options );
    std::vector<const mutation_branch *> definitions;
    const std::vector<mutation_branch> &all =
        mutation_branch::get_all();
    definitions.reserve( all.size() );
    for( const mutation_branch &definition : all ) {
        definitions.push_back( &definition );
    }
    if( !options.native_order ) {
        std::sort(
            definitions.begin(), definitions.end(),
            []( const mutation_branch * lhs,
        const mutation_branch * rhs ) {
            // Stable API identifiers must not depend on the UI locale.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs->id.str() <
                   rhs->id.str();
        } );
    }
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
    require_mutation_id(
        requested_id, "services.mutations.definition" );
    sol::state_view state( lua );
    return snapshot_definition(
               state, trait_id( requested_id.value() ).obj() );
}


} // namespace cata::lua_platform::mutations_detail

#endif // CATA_ENABLE_LUA_PLATFORM
