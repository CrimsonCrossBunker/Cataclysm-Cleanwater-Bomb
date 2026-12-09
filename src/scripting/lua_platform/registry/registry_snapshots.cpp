#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "scripting/lua_platform/lua_platform_registry.h"

#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/flag.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/character/skill.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

#include "scripting/lua_platform/registry/registry_internal.h"

namespace cata::lua_platform::registry_detail
{
namespace
{
template<typename Range, typename Convert>
sol::table converted_array( sol::state_view lua, const Range &values, Convert convert )
{
    sol::table result = lua.create_table();
    std::size_t index = 1;
    for( const auto &value : values ) {
        result[index++] = convert( value );
    }
    return result;
}

sol::table item_snapshot( sol::state_view lua, const itype &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "item";
    result["id"] = definition.id.str();
    result["name"] = definition.nname( 1 );
    result["description"] = definition.description.translated();
    if( definition.book && !definition.book->skill.is_null() ) {
        result["book_skill"] = definition.book->skill.str();
    }
    result["weight_grams"] = units::to_gram( definition.weight );
    result["volume_ml"] = units::to_milliliter( definition.volume );
    result["stackable"] = definition.is_stackable();
    result["count_by_charges"] = definition.count_by_charges();
    result["flags"] = converted_array(
    lua, definition.get_flags(), []( const flag_id & flag ) {
        return flag.str();
    } );
    return result;
}

sol::table monster_snapshot( sol::state_view lua, const mtype &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "monster";
    result["id"] = definition.id.str();
    result["name"] = definition.nname();
    result["description"] = definition.get_description();
    result["difficulty"] = definition.get_total_difficulty();
    result["default_faction"] = script_game_id(
                                    "monster_faction",
                                    definition.default_faction.str() );
    result["hp"] = definition.hp;
    result["speed"] = definition.speed;
    result["weight_grams"] = units::to_gram( definition.weight );
    result["volume_ml"] = units::to_milliliter( definition.volume );
    return result;
}

sol::table terrain_snapshot( sol::state_view lua, const ter_t &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "terrain";
    result["id"] = definition.id.str();
    result["name"] = definition.name();
    result["description"] = definition.description.translated();
    result["move_cost"] = definition.movecost;
    result["coverage"] = definition.coverage;
    result["transparent"] = definition.transparent;
    result["flags"] = converted_array(
    lua, definition.get_flags(), []( const std::string & flag ) {
        return flag;
    } );
    return result;
}

sol::table furniture_snapshot( sol::state_view lua, const furn_t &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "furniture";
    result["id"] = definition.id.str();
    result["name"] = definition.name();
    result["description"] = definition.description.translated();
    result["move_cost"] = definition.movecost;
    result["coverage"] = definition.coverage;
    result["transparent"] = definition.transparent;
    result["movable"] = definition.is_movable();
    result["flags"] = converted_array(
    lua, definition.get_flags(), []( const std::string & flag ) {
        return flag;
    } );
    return result;
}

sol::table recipe_snapshot( sol::state_view lua, const recipe &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "recipe";
    result["id"] = definition.ident().str();
    result["name"] = definition.result_name();
    result["result"] = definition.result().str();
    result["description"] = definition.description.translated();
    result["difficulty"] = definition.difficulty;
    result["category"] = definition.category.str();
    result["subcategory"] = definition.subcategory;
    result["skill_used"] = definition.skill_used.str();
    result["obsolete"] = definition.obsolete;
    return result;
}

sol::table mutation_snapshot( sol::state_view lua, const mutation_branch &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "mutation";
    result["id"] = definition.id.str();
    result["name"] = definition.name();
    result["description"] = definition.desc();
    result["points"] = definition.points;
    result["activated"] = definition.activated;
    result["purifiable"] = definition.purifiable;
    result["threshold"] = definition.threshold;
    result["starting_trait"] = definition.startingtrait;
    return result;
}

sol::table bionic_snapshot( sol::state_view lua, const bionic_data &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "bionic";
    result["id"] = definition.id.str();
    result["name"] = definition.name.translated();
    result["description"] = definition.description.translated();
    result["activated"] = definition.activated;
    result["included"] = definition.included;
    result["duplicates_allowed"] = definition.dupes_allowed;
    return result;
}

sol::table body_part_snapshot( sol::state_view lua, const body_part_type &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "body_part";
    result["id"] = definition.id.str();
    result["name"] = definition.name.translated();
    result["name_multiple"] = definition.name_multiple.translated();
    result["legacy_id"] = definition.legacy_id;
    result["main_part"] = script_game_id( "body_part", definition.main_part.str() );
    result["connected_to"] = script_game_id( "body_part", definition.connected_to.str() );
    result["opposite_part"] = script_game_id( "body_part", definition.opposite_part.str() );
    result["side"] = io::enum_to_string( definition.part_side );
    result["hit_size"] = definition.hit_size;
    result["hit_difficulty"] = definition.hit_difficulty;
    result["base_hp"] = definition.base_hp;
    result["env_protection"] = definition.env_protection;
    result["heal_bonus"] = definition.heal_bonus;
    result["mend_rate"] = definition.mend_rate;
    result["drench_max"] = definition.drench_max;
    result["bionic_slots"] = definition.bionic_slots();
    result["is_vital"] = definition.is_vital;
    result["is_limb"] = definition.is_limb;
    result["flags"] = converted_array(
    lua, definition.flags, []( const json_character_flag & flag ) {
        return script_game_id( "json_flag", flag.str() );
    } );
    result["sub_parts"] = converted_array(
    lua, definition.sub_parts, []( const sub_bodypart_str_id & part ) {
        return script_game_id( "sub_body_part", part.str() );
    } );
    result["techniques"] = converted_array(
    lua, definition.techniques, []( const matec_id & technique ) {
        return script_game_id( "martial_art_technique", technique.str() );
    } );
    return result;
}

sol::table json_flag_snapshot( sol::state_view lua, const json_flag &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "json_flag";
    result["id"] = definition.id.str();
    result["name"] = definition.name();
    result["info"] = definition.info();
    result["restriction"] = definition.restriction();
    result["item_prefix"] = definition.item_prefix().translated();
    result["item_suffix"] = definition.item_suffix().translated();
    result["inherit"] = definition.inherit();
    result["craft_inherit"] = definition.craft_inherit();
    result["requires_flag"] = definition.requires_flag();
    result["taste_mod"] = definition.taste_mod();
    return result;
}

sol::table skill_snapshot( sol::state_view lua, const Skill &definition )
{
    sol::table result = lua.create_table();
    result["kind"] = "skill";
    result["id"] = definition.ident().str();
    result["name"] = definition.name();
    result["description"] = definition.description();
    result["teachable"] = definition.is_teachable();
    result["obsolete"] = definition.obsolete();
    result["combat"] = definition.is_combat_skill();
    return result;
}

} // namespace

const std::vector<std::string> &registry_kinds()
{
    static const std::vector<std::string> kinds = {
        "bionic", "body_part", "furniture", "item", "json_flag",
        "monster", "mutation", "recipe", "skill", "terrain"
    };
    return kinds;
}

const std::vector<std::string> &snapshot_fields( const std::string_view kind )
{
    static const std::vector<std::string> bionic = {
        "activated", "description", "duplicates_allowed", "included", "name"
    };
    static const std::vector<std::string> body_part = {
        "base_hp", "bionic_slots", "connected_to", "drench_max",
        "env_protection", "flags", "heal_bonus", "hit_difficulty",
        "hit_size", "is_limb", "is_vital", "legacy_id", "main_part",
        "mend_rate", "name", "name_multiple", "opposite_part", "side",
        "sub_parts", "techniques"
    };
    static const std::vector<std::string> furniture = {
        "coverage", "description", "flags", "movable", "move_cost", "name",
        "transparent"
    };
    static const std::vector<std::string> item = {
        "book_skill", "count_by_charges", "description", "flags", "name",
        "stackable", "volume_ml", "weight_grams"
    };
    static const std::vector<std::string> json_flag = {
        "craft_inherit", "info", "inherit", "item_prefix", "item_suffix",
        "name", "requires_flag", "restriction", "taste_mod"
    };
    static const std::vector<std::string> monster = {
        "default_faction", "description", "difficulty", "hp", "name",
        "speed", "volume_ml", "weight_grams"
    };
    static const std::vector<std::string> mutation = {
        "activated", "description", "name", "points", "purifiable",
        "starting_trait", "threshold"
    };
    static const std::vector<std::string> recipe = {
        "category", "description", "difficulty", "name", "obsolete", "result",
        "skill_used", "subcategory"
    };
    static const std::vector<std::string> skill = {
        "combat", "description", "name", "obsolete", "teachable"
    };
    static const std::vector<std::string> terrain = {
        "coverage", "description", "flags", "move_cost", "name", "transparent"
    };
    static const std::vector<std::string> identity;

    if( kind == "bionic" ) {
        return bionic;
    }
    if( kind == "body_part" ) {
        return body_part;
    }
    if( kind == "furniture" ) {
        return furniture;
    }
    if( kind == "item" ) {
        return item;
    }
    if( kind == "json_flag" ) {
        return json_flag;
    }
    if( kind == "monster" ) {
        return monster;
    }
    if( kind == "mutation" ) {
        return mutation;
    }
    if( kind == "recipe" ) {
        return recipe;
    }
    if( kind == "skill" ) {
        return skill;
    }
    if( kind == "terrain" ) {
        return terrain;
    }
    return identity;
}

bool valid_kind( const std::string_view kind )
{
    const std::vector<std::string> &kinds = registry_kinds();
    return std::find( kinds.begin(), kinds.end(), kind ) != kinds.end();
}

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

bool contains_query( const std::string &id, const std::string &name,
                     const std::string &query )
{
    if( query.empty() ) {
        return true;
    }
    const std::string lowered_query = lowercase_ascii( query );
    return lowercase_ascii( id ).find( lowered_query ) != std::string::npos ||
           lowercase_ascii( name ).find( lowered_query ) != std::string::npos;
}

struct registry_metadata {
    std::string id;
    std::string name;
};

sol::object definition_snapshot( const sol::state_view &lua, const std::string &kind,
                                 const std::string &id )
{
    if( kind == "item" ) {
        if( item_controller && item_controller->has_template( itype_id( id ) ) ) {
            return sol::make_object(
                       lua, item_snapshot( lua, *item_controller->find_template( itype_id( id ) ) ) );
        }
    } else if( kind == "monster" ) {
        const mtype_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, monster_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "terrain" ) {
        const ter_str_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, terrain_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "furniture" ) {
        const furn_str_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, furniture_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "recipe" ) {
        const recipe_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, recipe_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "mutation" ) {
        const trait_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, mutation_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "bionic" ) {
        const bionic_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, bionic_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "body_part" ) {
        const bodypart_str_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, body_part_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "json_flag" ) {
        const flag_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, json_flag_snapshot( lua, definition_id.obj() ) );
        }
    } else if( kind == "skill" ) {
        const skill_id definition_id( id );
        if( definition_id.is_valid() ) {
            return sol::make_object( lua, skill_snapshot( lua, definition_id.obj() ) );
        }
    }
    return sol::make_object( lua, sol::nil );
}

sol::object typed_definition_snapshot(
    sol::state_view lua, const script_game_id &id )
{
    if( !id.is_valid() ) {
        return sol::make_object( lua, sol::nil );
    }

    sol::object raw = definition_snapshot( lua, id.kind(), id.value() );
    sol::table result;
    std::string detail_level = "identity";
    if( raw.valid() && raw.get_type() == sol::type::table ) {
        result = raw.as<sol::table>();
        detail_level = "snapshot";
    } else {
        result = lua.create_table();
    }
    result["kind"] = id.kind();
    result["id"] = id;
    result["value"] = id.value();
    result["valid"] = true;
    result["detail_level"] = std::move( detail_level );
    return sol::make_object( lua, std::move( result ) );
}


} // namespace cata::lua_platform::registry_detail
#endif
