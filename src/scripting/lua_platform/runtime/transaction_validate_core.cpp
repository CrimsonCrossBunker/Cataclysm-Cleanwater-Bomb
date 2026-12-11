#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_field_transformations.h"
#include "domains/map/field_type.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/game/init.h"
#include "item.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_accessories.h"
#include "domains/map/map_scale_constants.h"
#include "domains/character/martialarts.h"
#include "domains/worldgen/mod_tileset.h"
#include "domains/systems/mod_tracker.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/profession.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/shop_cons_rate.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"

namespace cata::lua_platform
{

using namespace runtime_detail;

namespace
{

bool validate_item_content_domain(
    const items_content_transaction &item_content,
    const std::vector<furniture_registration> &furniture,
    const std::vector<explosion_light_registration> &explosion_lights,
    const creatures_content_transaction &creatures,
    const character_content_transaction &character,
    const std::vector<relic_procgen_registration> &relic_procgens,
    const runtime &owner_runtime, const bool check_engine_state,
    std::string &error )
{
    items_content_validation_context items_context;
    items_context.defines_furniture = [&furniture]( const std::string_view id ) {
        return is_id_staged( furniture, id );
    };
    items_context.defines_explosion_light = [&explosion_lights]( const std::string_view id ) {
        return std::any_of( explosion_lights.begin(), explosion_lights.end(),
        [id]( const explosion_light_registration & entry ) {
            return entry.definition->id == id;
        } );
    };
    items_context.defines_species = [&creatures]( const std::string_view id ) {
        return creatures.defines_species( id );
    };
    items_context.defines_effect_type = [&creatures]( const std::string_view id ) {
        return creatures.defines_effect_type( id );
    };
    items_context.defines_field_type = [&creatures]( const std::string_view id ) {
        return creatures.defines_field_type( id );
    };
    items_context.defines_spell = [&character]( const std::string_view id ) {
        return character.defines_spell( id );
    };
    items_context.defines_body_part = [&creatures]( const std::string_view id ) {
        return creatures.defines_body_part( id );
    };
    items_context.defines_sub_body_part = [&creatures]( const std::string_view id ) {
        return creatures.defines_sub_body_part( id );
    };
    items_context.defines_relic_procgen = [&relic_procgens]( const std::string_view id ) {
        return std::any_of( relic_procgens.begin(), relic_procgens.end(),
        [id]( const relic_procgen_registration & entry ) {
            return entry.definition->id == id;
        } );
    };
    return item_content.validate( owner_runtime, check_engine_state, items_context, error );
}

bool validate_creatures_content_domain(
    const creatures_content_transaction &creatures,
    const items_content_transaction &item_content,
    const std::vector<limb_score_registration> &limb_scores,
    const runtime &owner_runtime, const bool check_engine_state,
    std::string &error )
{
    creatures_content_validation_index creatures_index;
    creatures_index.defines_item = [&item_content]( const std::string_view id ) {
        return item_content.defines_item( id );
    };
    creatures_index.defines_material = [&item_content]( const std::string_view id ) {
        return item_content.defines_material( id );
    };
    creatures_index.defines_damage_type = [&item_content]( const std::string_view id ) {
        return item_content.defines_damage_type( id );
    };
    creatures_index.defines_skill = [&item_content]( const std::string_view id ) {
        return item_content.defines_skill( id );
    };
    creatures_index.defines_proficiency = [&item_content]( const std::string_view id ) {
        return item_content.defines_proficiency( id );
    };
    creatures_index.defines_vitamin = [&item_content]( const std::string_view id ) {
        return item_content.defines_vitamin( id );
    };
    creatures_index.defines_limb_score = [&limb_scores]( const std::string_view id ) {
        return std::any_of( limb_scores.begin(), limb_scores.end(),
        [id]( const limb_score_registration & entry ) {
            return entry.definition->id == id;
        } );
    };
    creatures_index.defines_trait = [&creatures]( const std::string_view id ) {
        return creatures.defines_mutation( id ) ||
               trait_id( std::string( id ) ).is_valid();
    };
    creatures_index.validate_scaled_requirements = [&item_content](
            const std::vector<std::pair<std::string, std::int64_t>> &requirements,
    std::string & requirement_error ) {
        return item_content.validate_scaled_requirement_set(
                   requirements, requirement_error );
    };
    return creatures.validate( owner_runtime, check_engine_state, creatures_index, error );
}

bool validate_character_content_domain(
    const character_content_transaction &character,
    const items_content_transaction &item_content,
    const creatures_content_transaction &creatures,
    const world_content_transaction &world,
    const std::vector<addiction_type_registration> &addiction_types,
    const std::vector<achievement_registration> &achievements,
    const std::vector<trait_group_registration> &trait_groups,
    const std::vector<attack_vector_registration> &attack_vectors,
    const std::vector<explosion_light_registration> &explosion_lights,
    const std::vector<limb_score_registration> &limb_scores,
    const runtime &owner_runtime, const transaction_validation_context &ctx,
    std::string &error )
{
    character_content_validation_index character_index;
    character_index.defines_item = [&item_content]( const std::string_view id ) {
        return item_content.defines_item( id );
    };
    character_index.defines_item_group = [&item_content]( const std::string_view id ) {
        return item_content.defines_item_group( id );
    };
    character_index.defines_skill = [&item_content]( const std::string_view id ) {
        return item_content.defines_skill( id );
    };
    character_index.defines_proficiency = [&item_content]( const std::string_view id ) {
        return item_content.defines_proficiency( id );
    };
    character_index.defines_recipe = [&item_content]( const std::string_view id ) {
        return item_content.defines_recipe( id );
    };
    character_index.defines_requirement = [&item_content]( const std::string_view id ) {
        return item_content.defines_requirement( id );
    };
    character_index.defines_material = [&item_content]( const std::string_view id ) {
        return item_content.defines_material( id );
    };
    character_index.defines_json_flag = [&item_content]( const std::string_view id ) {
        return item_content.defines_json_flag( id );
    };
    character_index.defines_damage_type = [&item_content]( const std::string_view id ) {
        return item_content.defines_damage_type( id );
    };
    character_index.defines_vitamin = [&item_content]( const std::string_view id ) {
        return item_content.defines_vitamin( id );
    };
    character_index.defines_weapon_category = [&ctx]( const std::string_view id ) {
        return ctx.staged_items.weapon_categories.count( std::string( id ) ) != 0;
    };
    character_index.defines_monster = [&creatures]( const std::string_view id ) {
        return creatures.defines_monster( id );
    };
    character_index.defines_species = [&creatures]( const std::string_view id ) {
        return creatures.defines_species( id );
    };
    character_index.defines_body_part = [&creatures]( const std::string_view id ) {
        return creatures.defines_body_part( id );
    };
    character_index.defines_body_graph = [&creatures]( const std::string_view id ) {
        return creatures.defines_body_graph( id );
    };
    character_index.defines_effect_type = [&creatures]( const std::string_view id ) {
        return creatures.defines_effect_type( id );
    };
    character_index.defines_emission = [&creatures]( const std::string_view id ) {
        return creatures.defines_emission( id );
    };
    character_index.defines_field_type = [&creatures]( const std::string_view id ) {
        return creatures.defines_field_type( id );
    };
    character_index.defines_trait = [&creatures]( const std::string_view id ) {
        return creatures.defines_mutation( id );
    };
    character_index.defines_addiction = [&addiction_types]( const std::string_view id ) {
        return is_id_staged( addiction_types, id );
    };
    character_index.defines_achievement = [&achievements]( const std::string_view id ) {
        return is_id_staged( achievements, id );
    };
    character_index.defines_trait_group = [&trait_groups]( const std::string_view id ) {
        return is_id_staged( trait_groups, id );
    };
    character_index.defines_attack_vector = [&attack_vectors]( const std::string_view id ) {
        return is_id_staged( attack_vectors, id );
    };
    character_index.defines_explosion_light = [&explosion_lights]( const std::string_view id ) {
        return is_id_staged( explosion_lights, id );
    };
    character_index.defines_limb_score = [&limb_scores]( const std::string_view id ) {
        return is_id_staged( limb_scores, id );
    };
    character_index.defines_math_function = [&item_content]( const std::string_view id ) {
        return item_content.defines_math_function( id );
    };
    character_index.defines_vehicle = [&world]( const std::string_view id ) {
        return world.defines_vehicle( std::string( id ) );
    };
    character_index.defines_npc_class = [&world]( const std::string_view id ) {
        return world.defines_npc_class( std::string( id ) );
    };
    character_index.defines_overmap_terrain_type = [&world]( const std::string_view id ) {
        return world.defines_overmap_terrain_type( std::string( id ) );
    };
    return character.validate( owner_runtime, ctx.check_engine_state, character_index, error );
}

void validate_bash_damage_profiles(
    const std::vector<bash_damage_profile_registration> &bash_damage_profiles,
    const transaction_validation_context &ctx )
{
    std::set<std::string> bash_damage_profile_ids;
    for( const bash_damage_profile_registration &entry : bash_damage_profiles ) {
        const bash_damage_profile_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "bash damage profile" );
        if( !bash_damage_profile_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "bash damage profile '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        for( const auto &[damage_id, multiplier] : definition.factors ) {
            if( damage_id.empty() || !std::isfinite( multiplier ) || multiplier < 0.0 ) {
                throw std::runtime_error( "bash damage profile '" + definition.id +
                                          "' has an invalid factor" );
            }
            if( ctx.check_engine_state && ctx.staged_items.damage_types.count( damage_id ) == 0 &&
                !damage_type_id( damage_id ).is_valid() ) {
                throw std::runtime_error( "bash damage profile '" + definition.id +
                                          "' references unknown damage type '" +
                                          damage_id + "'" );
            }
        }
        validate_definition_operation( entry.operation,
                                       bash_damage_profile_id( definition.id ).is_valid(),
                                       definition.id, "bash damage profile",
                                       ctx.check_engine_state );
    }
}

void validate_clothing_mods( const std::vector<clothing_mod_registration> &clothing_mods,
                             const transaction_validation_context &ctx )
{
    static const std::set<std::string> valid_stats = {
        "acid", "fire", "bash", "cut", "bullet", "encumbrance", "warmth"
    };
    std::set<std::string> clothing_mod_ids;
    for( const clothing_mod_registration &entry : clothing_mods ) {
        const clothing_mod_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "clothing modification" );
        if( definition.flag.empty() || definition.material_item.empty() ||
            definition.apply_prompt.empty() || definition.remove_prompt.empty() ||
            definition.modifiers.empty() ||
            !clothing_mod_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "clothing modification '" + definition.id +
                                      "' requires flag, material item, prompts, modifiers, and one registration" );
        }
        if( ctx.check_engine_state && ctx.staged_items.json_flags.count( definition.flag ) == 0 &&
            !flag_id( definition.flag ).is_valid() ) {
            throw std::runtime_error( "clothing modification '" + definition.id +
                                      "' references unknown flag '" + definition.flag + "'" );
        }
        if( ctx.check_engine_state && ctx.staged_items.items.count( definition.material_item ) == 0 &&
            !item::type_is_defined( itype_id( definition.material_item ) ) ) {
            throw std::runtime_error( "clothing modification '" + definition.id +
                                      "' references unknown material item '" +
                                      definition.material_item + "'" );
        }
        for( const clothing_modifier_definition_data &modifier : definition.modifiers ) {
            if( valid_stats.count( modifier.stat ) == 0 ||
                !std::isfinite( modifier.amount ) ) {
                throw std::runtime_error( "clothing modification '" + definition.id +
                                          "' has an invalid modifier" );
            }
        }
        validate_definition_operation( entry.operation,
                                       clothing_mod_id( definition.id ).is_valid(),
                                       definition.id, "clothing modification",
                                       ctx.check_engine_state );
    }
}

void validate_overmap_metadata(
    const std::vector<overmap_land_use_code_registration> &overmap_land_use_codes,
    const std::vector<overmap_vision_registration> &overmap_visions,
    const std::vector<overmap_location_registration> &overmap_locations,
    const world_content_transaction &world,
    transaction_validation_context &ctx )
{
    std::set<std::string> land_use_code_ids;
    for( const overmap_land_use_code_registration &entry : overmap_land_use_codes ) {
        const overmap_land_use_code_definition_data &definition = *entry.definition;
        // The legacy registry holds a real null entry (empty id, code 0)
        // meaning "no land use"; it is migrated verbatim and must stay
        // valid rather than being rejected as an invalid id.
        const bool legacy_null_entry =
            definition.id.empty() && definition.code == 0;
        if( !legacy_null_entry ) {
            require_valid_definition_id( definition.id, "overmap land-use code" );
        }
        if( definition.code < std::numeric_limits<int>::min() ||
            definition.code > std::numeric_limits<int>::max() ||
            ( !legacy_null_entry && definition.name.empty() ) ||
            definition.symbol == 0 ||
            definition.color.empty() ||
            color_from_string( definition.color, report_color_error::no ) == c_unset ||
            !land_use_code_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "overmap land-use code '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        validate_definition_operation( entry.operation,
                                       overmap_land_use_code_id( definition.id ).is_valid(),
                                       definition.id, "overmap land-use code",
                                       ctx.check_engine_state );
    }

    std::set<std::string> overmap_vision_ids;
    for( const overmap_vision_registration &entry : overmap_visions ) {
        const overmap_vision_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "overmap vision" );
        if( definition.id.find( '$' ) != std::string::npos ||
            !overmap_vision_ids.insert( definition.id ).second ||
            definition.levels.size() > 3 ) {
            throw std::runtime_error( "overmap vision '" + definition.id +
                                      "' has an invalid id, too many levels, or a duplicate registration" );
        }
        for( const overmap_vision_level_definition_data &level : definition.levels ) {
            if( level.blends_adjacent ) {
                continue;
            }
            if( level.name.empty() || level.symbol == 0 || level.color.empty() ||
                color_from_string( level.color, report_color_error::no ) == c_unset ) {
                throw std::runtime_error( "overmap vision '" + definition.id +
                                          "' has an invalid appearance level" );
            }
        }
        validate_definition_operation( entry.operation,
                                       oter_vision_id( definition.id ).is_valid(),
                                       definition.id, "overmap vision",
                                       ctx.check_engine_state );
    }

    for( const overmap_location_registration &entry : overmap_locations ) {
        const overmap_location_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "overmap location" );
        if( !ctx.overmap_location_ids.insert( definition.id ).second ||
            ( definition.terrains.empty() && definition.terrain_flags.empty() ) ) {
            throw std::runtime_error( "overmap location '" + definition.id +
                                      "' needs a unique id and at least one terrain selector" );
        }
        std::set<std::string> selectors;
        for( const std::string &terrain : definition.terrains ) {
            if( !selectors.insert( "terrain:" + terrain ).second ||
                ( ctx.check_engine_state && !world.defines_overmap_terrain_type( terrain ) &&
                  !oter_type_str_id( terrain ).is_valid() &&
                  !detail::overmap_terrain_type_is_pending( terrain ) ) ) {
                throw std::runtime_error( "overmap location '" + definition.id +
                                          "' has an unknown or duplicate terrain '" + terrain + "'" );
            }
        }
        const std::unordered_map<std::string, oter_flags> &oter_flags_map =
            io::get_enum_lookup_map<oter_flags>();
        for( const std::string &flag : definition.terrain_flags ) {
            if( !selectors.insert( "flag:" + flag ).second ||
                oter_flags_map.count( flag ) == 0 ) {
                throw std::runtime_error( "overmap location '" + definition.id +
                                          "' has an unknown or duplicate terrain flag '" + flag + "'" );
            }
        }
        validate_definition_operation( entry.operation,
                                       overmap_location_id( definition.id ).is_valid(),
                                       definition.id, "overmap location",
                                       ctx.check_engine_state );
    }
}

void validate_map_extras(
    const std::vector<map_extra_registration> &map_extras,
    const std::vector<map_extra_collection_registration> &map_extra_collections,
    transaction_validation_context &ctx )
{
    for( const map_extra_registration &entry : map_extras ) {
        const map_extra_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "map extra" );
        if( definition.name.empty() ||
            !ctx.map_extra_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "map extra '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_definition_operation( entry.operation,
                                       map_extra_id( definition.id ).is_valid(),
                                       definition.id, "map extra", ctx.check_engine_state );
    }

    for( const map_extra_collection_registration &entry : map_extra_collections ) {
        const map_extra_collection_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "map-extra collection" );
        if( !ctx.map_extra_collection_ids.insert( definition.id ).second ||
            definition.chance < 0 ||
            static_cast<std::uint64_t>( definition.chance ) >
            std::numeric_limits<unsigned int>::max() || definition.entries.empty() ) {
            throw std::runtime_error( "map-extra collection '" + definition.id +
                                      "' has an invalid chance, no entries, or a duplicate id" );
        }
        std::set<std::string> extras;
        for( const auto &[extra, weight] : definition.entries ) {
            if( !extras.insert( extra ).second || weight <= 0 ||
                weight > std::numeric_limits<int>::max() ||
                ( ctx.check_engine_state && ctx.map_extra_ids.count( extra ) == 0 &&
                  !map_extra_id( extra ).is_valid() ) ) {
                throw std::runtime_error( "map-extra collection '" + definition.id +
                                          "' has an unknown, duplicate, or invalidly weighted entry '" +
                                          extra + "'" );
            }
        }
        validate_definition_operation( entry.operation,
                                       map_extra_collection_id( definition.id ).is_valid(),
                                       definition.id, "map-extra collection",
                                       ctx.check_engine_state );
    }
}

bool is_valid_vehicle_placement_location(
    const vehicle_placement_location_definition_data &location )
{
    const auto valid_coordinate = []( const std::int64_t value ) {
        return value >= std::numeric_limits<std::int16_t>::min() &&
               value <= std::numeric_limits<std::int16_t>::max();
    };
    return valid_coordinate( location.x_min ) &&
           valid_coordinate( location.x_max ) &&
           valid_coordinate( location.y_min ) &&
           valid_coordinate( location.y_max ) &&
           location.x_min <= location.x_max &&
           location.y_min <= location.y_max &&
           !location.facings.empty() && location.facings.size() <= 64 &&
           !std::any_of( location.facings.begin(), location.facings.end(),
    []( const std::int64_t facing ) {
        return facing < std::numeric_limits<int>::min() ||
               facing > std::numeric_limits<int>::max();
    } );
}

void validate_vehicle_groups_and_placements(
    const std::vector<vehicle_group_registration> &vehicle_groups,
    const std::vector<vehicle_placement_registration> &vehicle_placements,
    const world_content_transaction &world, const bool check_engine_state,
    std::set<std::string> &vehicle_group_ids,
    std::set<std::string> &vehicle_placement_ids )
{
    for( const vehicle_group_registration &entry : vehicle_groups ) {
        const vehicle_group_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "vehicle group" );
        if( !vehicle_group_ids.insert( definition.id ).second || definition.entries.empty() ) {
            throw std::runtime_error( "vehicle group '" + definition.id +
                                      "' needs a unique id and at least one vehicle" );
        }
        // Duplicate entries are legal legacy weighted-list semantics:
        // each entry contributes its own weight to the accumulated total.
        for( const auto &[vehicle, weight] : definition.entries ) {
            if( weight <= 0 ||
                weight > std::numeric_limits<int>::max() ||
                ( check_engine_state && !world.defines_vehicle( vehicle ) &&
                  !vproto_id( vehicle ).is_valid() ) ) {
                throw std::runtime_error( "vehicle group '" + definition.id +
                                          "' has an unknown or invalidly weighted vehicle '" +
                                          vehicle + "'" );
            }
        }
        validate_definition_operation(
            entry.operation,
            detail::vehicle_group_registry_find( definition.id ) != nullptr,
            definition.id, "vehicle group", check_engine_state );
    }

    for( const vehicle_placement_registration &entry : vehicle_placements ) {
        const vehicle_placement_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "vehicle placement" );
        if( !vehicle_placement_ids.insert( definition.id ).second ||
            definition.locations.empty() ) {
            throw std::runtime_error( "vehicle placement '" + definition.id +
                                      "' needs a unique id and at least one location" );
        }
        for( const vehicle_placement_location_definition_data &location :
             definition.locations ) {
            if( !is_valid_vehicle_placement_location( location ) ) {
                throw std::runtime_error( "vehicle placement '" + definition.id +
                                          "' has an invalid location" );
            }
        }
        validate_definition_operation(
            entry.operation,
            detail::vehicle_placement_registry_find( definition.id ) != nullptr,
            definition.id, "vehicle placement", check_engine_state );
    }
}

void validate_vehicle_spawns(
    const std::vector<vehicle_spawn_registration> &vehicle_spawns,
    const std::set<std::string> &vehicle_group_ids,
    const std::set<std::string> &vehicle_placement_ids,
    const bool check_engine_state )
{
    std::set<std::string> vehicle_spawn_ids;
    for( const vehicle_spawn_registration &entry : vehicle_spawns ) {
        const vehicle_spawn_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "vehicle spawn" );
        if( !vehicle_spawn_ids.insert( definition.id ).second ||
            definition.entries.empty() || definition.entries.size() > 1024 ) {
            throw std::runtime_error( "vehicle spawn '" + definition.id +
                                      "' needs a unique id and bounded entries" );
        }
        for( const vehicle_spawn_entry_definition_data &spawn : definition.entries ) {
            if( !std::isfinite( spawn.weight ) || spawn.weight <= 0.0 ) {
                throw std::runtime_error( "vehicle spawn '" + definition.id +
                                          "' has an invalid weight" );
            }
            if( spawn.builtin ) {
                if( spawn.builtin_id.empty() ||
                    !VehicleSpawn::has_builtin( spawn.builtin_id ) ) {
                    throw std::runtime_error( "vehicle spawn '" + definition.id +
                                              "' references an unknown builtin" );
                }
                continue;
            }
            if( spawn.vehicle_group.empty() ||
                ( check_engine_state &&
                  vehicle_group_ids.count( spawn.vehicle_group ) == 0 &&
                  detail::vehicle_group_registry_find( spawn.vehicle_group ) == nullptr ) ||
                spawn.number_min < 0 || spawn.number_max < spawn.number_min ||
                spawn.number_max > std::numeric_limits<std::int16_t>::max() ||
                spawn.fuel < std::numeric_limits<int>::min() ||
                spawn.fuel > std::numeric_limits<int>::max() ||
                spawn.status < std::numeric_limits<int>::min() ||
                spawn.status > std::numeric_limits<int>::max() ||
                ( spawn.placement.empty() == !spawn.location.has_value() ) ) {
                throw std::runtime_error( "vehicle spawn '" + definition.id +
                                          "' has an invalid vehicle entry" );
            }
            if( !spawn.placement.empty() &&
                spawn.placement.find( "%t" ) == std::string::npos &&
                check_engine_state &&
                vehicle_placement_ids.count( spawn.placement ) == 0 &&
                detail::vehicle_placement_registry_find( spawn.placement ) == nullptr ) {
                throw std::runtime_error( "vehicle spawn '" + definition.id +
                                          "' references unknown placement '" +
                                          spawn.placement + "'" );
            }
            if( spawn.location && !is_valid_vehicle_placement_location( *spawn.location ) ) {
                throw std::runtime_error( "vehicle spawn '" + definition.id +
                                          "' has an invalid explicit location" );
            }
        }
        validate_definition_operation(
            entry.operation,
            detail::vehicle_spawn_registry_find( definition.id ) != nullptr,
            definition.id, "vehicle spawn", check_engine_state );
    }
}

} // namespace

bool content_transaction::impl::validate_core( const runtime &owner_runtime,
        runtime_detail::transaction_validation_context &ctx,
        std::string &error ) const
{
    if( !validate_item_content_domain( item_content, furniture, explosion_lights, creatures,
                                       character, relic_procgens, owner_runtime,
                                       ctx.check_engine_state, error ) ) {
        return false;
    }
    if( !validate_creatures_content_domain( creatures, item_content, limb_scores, owner_runtime,
                                            ctx.check_engine_state, error ) ) {
        return false;
    }
    if( !validate_character_content_domain( character, item_content, creatures, world,
                                            addiction_types, achievements, trait_groups,
                                            attack_vectors, explosion_lights, limb_scores,
                                            owner_runtime, ctx, error ) ) {
        return false;
    }

    validate_bash_damage_profiles( bash_damage_profiles, ctx );
    validate_clothing_mods( clothing_mods, ctx );
    validate_overmap_metadata( overmap_land_use_codes, overmap_visions, overmap_locations,
                               world, ctx );
    validate_map_extras( map_extras, map_extra_collections, ctx );

    std::set<std::string> vehicle_group_ids;
    std::set<std::string> vehicle_placement_ids;
    validate_vehicle_groups_and_placements( vehicle_groups, vehicle_placements, world,
                                            ctx.check_engine_state, vehicle_group_ids,
                                            vehicle_placement_ids );
    validate_vehicle_spawns( vehicle_spawns, vehicle_group_ids, vehicle_placement_ids,
                             ctx.check_engine_state );

    return true;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
