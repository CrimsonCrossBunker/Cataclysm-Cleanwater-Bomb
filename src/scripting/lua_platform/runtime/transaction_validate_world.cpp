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

std::map<std::string, bool> validate_harvest_drop_types(
    const std::vector<harvest_drop_type_registration> &harvest_drop_types,
    const transaction_validation_context &ctx )
{
    std::set<std::string> harvest_drop_type_ids;
    std::map<std::string, bool> harvest_drop_type_item_groups;
    for( const harvest_drop_type_registration &entry : harvest_drop_types ) {
        const harvest_drop_type_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "harvest drop type" );
        if( !harvest_drop_type_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "harvest drop type '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        const std::vector<std::string> skills = definition.skills.empty() ?
                                                std::vector<std::string> { "survival" } :
                                                definition.skills;
        for( const std::string &skill : skills ) {
            if( skill.empty() ||
                ( ctx.check_engine_state && ctx.staged_items.skills.count( skill ) == 0 &&
                  !skill_id( skill ).is_valid() ) ) {
                throw std::runtime_error( "harvest drop type '" + definition.id +
                                          "' references unknown skill '" + skill + "'" );
            }
        }
        validate_definition_operation( entry.operation,
                                       harvest_drop_type_id( definition.id ).is_valid(),
                                       definition.id, "harvest drop type",
                                       ctx.check_engine_state );
        harvest_drop_type_item_groups[definition.id] = definition.item_group;
    }
    return harvest_drop_type_item_groups;
}

void validate_harvest_definitions(
    const std::vector<harvest_registration> &harvests,
    const std::map<std::string, bool> &harvest_drop_type_item_groups,
    const transaction_validation_context &ctx )
{
    const auto finite_native_float = []( const double value ) {
        return std::isfinite( value ) &&
               std::abs( value ) <= std::numeric_limits<float>::max();
    };
    std::set<std::string> harvest_ids;
    for( const harvest_registration &entry : harvests ) {
        const harvest_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "harvest" );
        if( definition.leftovers.empty() || definition.butchery_requirements.empty() ||
            !harvest_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "harvest '" + definition.id +
                                      "' requires leftovers, butchery requirements, and one registration" );
        }
        if( ctx.check_engine_state && ctx.staged_items.items.count( definition.leftovers ) == 0 &&
            !item::type_is_defined( itype_id( definition.leftovers ) ) ) {
            throw std::runtime_error( "harvest '" + definition.id +
                                      "' references unknown leftovers item '" +
                                      definition.leftovers + "'" );
        }
        if( ctx.check_engine_state &&
            ctx.staged_items.butchery_requirements.count( definition.butchery_requirements ) == 0 &&
            !butchery_requirements_id( definition.butchery_requirements ).is_valid() ) {
            throw std::runtime_error( "harvest '" + definition.id +
                                      "' references unknown butchery requirements '" +
                                      definition.butchery_requirements + "'" );
        }
        std::set<std::string> outputs;
        for( const harvest_entry_definition_data &drop : definition.entries ) {
            if( drop.output.empty() || !outputs.insert( drop.output ).second ||
                !finite_native_float( drop.base_minimum ) ||
                !finite_native_float( drop.base_maximum ) ||
                drop.base_maximum < drop.base_minimum ||
                !finite_native_float( drop.skill_minimum ) ||
                !finite_native_float( drop.skill_maximum ) ||
                drop.skill_maximum < drop.skill_minimum ||
                drop.maximum <= 0 ||
                drop.maximum > std::numeric_limits<int>::max() ||
                !std::isfinite( drop.mass_ratio ) || drop.mass_ratio < 0.0 ||
                drop.mass_ratio > 1.0 ) {
                throw std::runtime_error( "harvest '" + definition.id +
                                          "' has an invalid drop for '" + drop.output + "'" );
            }

            bool category_resolved = true;
            bool output_is_item_group = false;
            if( !drop.category.empty() ) {
                const auto staged_category =
                    harvest_drop_type_item_groups.find( drop.category );
                if( staged_category != harvest_drop_type_item_groups.end() ) {
                    output_is_item_group = staged_category->second;
                } else if( ctx.check_engine_state ) {
                    const harvest_drop_type_id category( drop.category );
                    if( !category.is_valid() ) {
                        throw std::runtime_error( "harvest '" + definition.id +
                                                  "' references unknown drop category '" +
                                                  drop.category + "'" );
                    }
                    output_is_item_group = category->is_item_group();
                } else {
                    category_resolved = false;
                }
            }
            if( ctx.check_engine_state && category_resolved ) {
                if( output_is_item_group ) {
                    if( ctx.staged_items.item_groups.count( drop.output ) == 0 &&
                        !item_group::group_is_defined( item_group_id( drop.output ) ) ) {
                        throw std::runtime_error( "harvest '" + definition.id +
                                                  "' references unknown item group '" +
                                                  drop.output + "'" );
                    }
                } else if( ctx.staged_items.items.count( drop.output ) == 0 &&
                           !item::type_is_defined( itype_id( drop.output ) ) ) {
                    throw std::runtime_error( "harvest '" + definition.id +
                                              "' references unknown item '" + drop.output + "'" );
                }
            }
            for( const std::string &flag : drop.flags ) {
                if( flag.empty() ||
                    ( ctx.check_engine_state && ctx.staged_items.json_flags.count( flag ) == 0 &&
                      !flag_id( flag ).is_valid() ) ) {
                    throw std::runtime_error( "harvest '" + definition.id +
                                              "' references unknown item flag '" + flag + "'" );
                }
            }
            for( const std::string &fault : drop.faults ) {
                if( ctx.check_engine_state && ctx.fault_ids.count( fault ) == 0 &&
                    !fault_id( fault ).is_valid() ) {
                    throw std::runtime_error( "harvest '" + definition.id +
                                              "' references unknown item fault '" + fault + "'" );
                }
            }
        }
        validate_definition_operation( entry.operation, harvest_id( definition.id ).is_valid(),
                                       definition.id, "harvest", ctx.check_engine_state );
    }
}

void validate_terrain_transforms(
    const std::vector<terrain_transform_registration> &terrain_transforms,
    const creatures_content_transaction &creatures,
    const transaction_validation_context &ctx )
{
    std::set<std::string> terrain_transform_ids;
    for( const terrain_transform_registration &entry : terrain_transforms ) {
        const terrain_transform_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "terrain transform" );
        if( !terrain_transform_ids.insert( definition.id ).second ||
            definition.rules.empty() || definition.rules.size() > 4096 ) {
            throw std::runtime_error( "terrain transform '" + definition.id +
                                      "' needs a unique id and bounded rules" );
        }
        std::set<std::string> input_keys;
        for( const terrain_transform_rule_definition_data &rule : definition.rules ) {
            if( ( rule.kind != "terrain" && rule.kind != "furniture" &&
                  rule.kind != "field" && rule.kind != "trap" ) ||
                ( rule.inputs.empty() && rule.flags.empty() ) || rule.results.empty() ||
                rule.results.size() > 1024 || rule.inputs.size() > 1024 ||
                rule.flags.size() > 1024 ||
                rule.message.raw.size() > 16384 ||
                rule.message.raw.find( '\0' ) != std::string::npos ||
                ( rule.kind == "field" && !rule.flags.empty() ) ) {
                throw std::runtime_error( "terrain transform '" + definition.id +
                                          "' has an invalid " + rule.kind + " rule" );
            }
            const auto valid_native_id = [&]( const std::string & id ) {
                if( rule.optional_ids.count( id ) != 0 ) {
                    return true;
                }
                if( rule.kind == "terrain" ) {
                    return ctx.terrain_ids.count( id ) != 0 || ter_str_id( id ).is_valid();
                }
                if( rule.kind == "furniture" ) {
                    return ctx.furniture_ids.count( id ) != 0 || furn_str_id( id ).is_valid();
                }
                if( rule.kind == "field" ) {
                    return creatures.defines_field_type( id ) ||
                           field_type_str_id( id ).is_valid();
                }
                return ctx.trap_ids.count( id ) != 0 || trap_str_id( id ).is_valid();
            };
            for( const std::string &input : rule.inputs ) {
                require_valid_definition_id( input, "terrain transform input" );
                if( !input_keys.insert( rule.kind + ":id:" + input ).second ||
                    ( ctx.check_engine_state && !valid_native_id( input ) ) ) {
                    throw std::runtime_error( "terrain transform '" + definition.id +
                                              "' has an unknown or duplicate input '" +
                                              input + "'" );
                }
            }
            for( const std::string &flag : rule.flags ) {
                require_valid_definition_id( flag, "terrain transform flag" );
                if( !input_keys.insert( rule.kind + ":flag:" + flag ).second ) {
                    throw std::runtime_error( "terrain transform '" + definition.id +
                                              "' has duplicate flag input '" + flag + "'" );
                }
            }
            std::set<std::string> results;
            for( const auto &[result, weight] : rule.results ) {
                require_valid_definition_id( result, "terrain transform result" );
                if( !results.insert( result ).second || weight <= 0 ||
                    weight > std::numeric_limits<int>::max() ||
                    ( ctx.check_engine_state && !valid_native_id( result ) ) ) {
                    throw std::runtime_error( "terrain transform '" + definition.id +
                                              "' has an unknown, duplicate, or invalid result '" +
                                              result + "'" );
                }
            }
            for( const std::string &id : rule.optional_ids ) {
                if( results.count( id ) == 0 &&
                    std::find( rule.inputs.begin(), rule.inputs.end(), id ) == rule.inputs.end() ) {
                    throw std::runtime_error( "terrain transform '" + definition.id +
                                              "' has an optional id that is neither an input nor a result: '" +
                                              id + "'" );
                }
            }
        }
        validate_definition_operation(
            entry.operation, ter_furn_transform_id( definition.id ).is_valid(),
            definition.id, "terrain transform", ctx.check_engine_state );
    }
}

void validate_post_process_generators(
    const std::vector<post_process_generator_registration> &post_process_generators,
    const bool check_engine_state )
{
    const auto native_int = []( const std::int64_t value ) {
        return value >= std::numeric_limits<int>::min() &&
               value <= std::numeric_limits<int>::max();
    };
    std::set<std::string> post_process_generator_ids;
    for( const post_process_generator_registration &entry : post_process_generators ) {
        const post_process_generator_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "post-process generator" );
        if( !post_process_generator_ids.insert( definition.id ).second ||
            definition.stages.size() > 1024 ) {
            throw std::runtime_error( "post-process generator '" + definition.id +
                                      "' has a duplicate id or too many stages" );
        }
        std::map<std::string, std::size_t> kind_counts;
        std::set<std::string> special_kinds;
        for( const post_process_stage_definition_data &stage : definition.stages ) {
            const bool known_kind = stage.kind == "bash_damage" ||
                                    stage.kind == "move_items" ||
                                    stage.kind == "add_fire" ||
                                    stage.kind == "pre_burn" ||
                                    stage.kind == "place_blood" ||
                                    stage.kind == "aftershock_ruin";
            if( !known_kind || ( stage.scope != "omt" &&
                                 stage.scope != "overmap_special" ) ||
                !native_int( stage.attempts ) || !native_int( stage.chance ) ||
                !native_int( stage.min_intensity ) ||
                !native_int( stage.max_intensity ) ||
                !native_int( stage.scaling_days_start ) ||
                !native_int( stage.scaling_days_end ) || stage.attempts < 0 ||
                stage.min_intensity < 0 || stage.max_intensity < 0 ||
                ( stage.max_intensity != 0 &&
                  stage.min_intensity > stage.max_intensity ) ) {
                throw std::runtime_error( "post-process generator '" + definition.id +
                                          "' has an invalid stage" );
            }
            ++kind_counts[stage.kind];
            if( stage.scope == "overmap_special" ) {
                if( ( stage.kind != "pre_burn" &&
                      stage.kind != "aftershock_ruin" ) ||
                    ( stage.kind == "pre_burn" && stage.attempts > 1 ) ) {
                    throw std::runtime_error( "post-process generator '" + definition.id +
                                              "' has an unsupported special scope" );
                }
                special_kinds.insert( stage.kind );
            }
            const bool invalid_for_kind =
                ( stage.kind == "bash_damage" &&
                  ( stage.chance < 0 || stage.chance > 100 ||
                    stage.scaling_days_start != 0 || stage.scaling_days_end != 0 ) ) ||
                ( stage.kind == "move_items" &&
                  ( stage.chance < 0 || stage.chance > 100 ||
                    stage.min_intensity != 0 || stage.scaling_days_start != 0 ||
                    stage.scaling_days_end != 0 ) ) ||
                ( stage.kind == "add_fire" &&
                  ( stage.chance != 0 || stage.scaling_days_start != 0 ||
                    stage.scaling_days_end <= 0 ) ) ||
                ( stage.kind == "pre_burn" &&
                  ( stage.chance != 0 || stage.scaling_days_end <= 0 ||
                    stage.scaling_days_start > stage.scaling_days_end ) ) ||
                ( stage.kind == "place_blood" &&
                  ( stage.chance < 0 || stage.chance > 1000 ||
                    stage.min_intensity != 0 || stage.max_intensity != 0 ||
                    stage.scaling_days_start != 0 || stage.scaling_days_end != 0 ) ) ||
                ( stage.kind == "aftershock_ruin" &&
                  ( stage.attempts != 0 || stage.chance != 0 ||
                    stage.min_intensity != 0 || stage.max_intensity != 0 ||
                    stage.scaling_days_start != 0 || stage.scaling_days_end != 0 ) );
            if( invalid_for_kind ) {
                throw std::runtime_error( "post-process generator '" + definition.id +
                                          "' has values unsupported by stage '" +
                                          stage.kind + "'" );
            }
        }
        for( const std::string &kind : special_kinds ) {
            if( kind_counts[kind] != 1 ) {
                throw std::runtime_error( "post-process generator '" + definition.id +
                                          "' repeats a special-scoped stage kind" );
            }
        }
        validate_definition_operation(
            entry.operation, pp_generator_id( definition.id ).is_valid(),
            definition.id, "post-process generator", check_engine_state );
    }
}

bool validate_worldgen_and_mapgens(
    const worldgen_content_transaction &worldgen,
    const world_content_transaction &world,
    const runtime &owner_runtime,
    const transaction_validation_context &ctx,
    std::string &error )
{
    worldgen_validation_index worldgen_index;
    worldgen_index.skill_ids = ctx.staged_items.skills;
    worldgen_index.map_extra_collection_ids = ctx.map_extra_collection_ids;
    worldgen_index.furniture_ids = ctx.furniture_ids;
    worldgen_index.terrain_ids = ctx.terrain_ids;
    worldgen_index.weather_generator_ids = ctx.weather_generator_ids;
    worldgen_index.item_group_ids = ctx.staged_items.item_groups;
    worldgen_index.overmap_connection_ids = ctx.overmap_connection_ids;
    worldgen_index.defines_overmap_terrain_type = [&world]( const std::string_view id ) {
        return world.defines_overmap_terrain_type( std::string( id ) );
    };
    worldgen_index.defines_overmap_special = [&world]( const std::string_view id ) {
        return world.defines_overmap_special( std::string( id ) );
    };
    if( !worldgen.validate( worldgen_index, ctx.check_engine_state, error ) ) {
        return false;
    }
    if( ctx.check_engine_state ) {
        const auto oter_pending = []( const std::string & id ) {
            if( detail::overmap_terrain_type_is_pending( id ) ) {
                return true;
            }
            for( const std::string_view suffix : {
                     "_north", "_east", "_south", "_west"
                 } ) {
                if( id.size() > suffix.size() &&
                    id.compare( id.size() - suffix.size(), suffix.size(), suffix ) == 0 &&
                    detail::overmap_terrain_type_is_pending( id.substr( 0, id.size() - suffix.size() ) ) ) {
                    return true;
                }
            }
            return false;
        };
        for( const runtime::declarative_mapgen_definition &definition :
             owner_runtime.declarative_mapgens ) {
            for( const std::string &terrain : definition.terrain_ids ) {
                if( !world.defines_overmap_terrain_exact( terrain ) &&
                    !oter_str_id( terrain ).is_valid() && !oter_pending( terrain ) ) {
                    error = "Lua-first Mod '" + owner_runtime.mod_id +
                            "' mapgen definition '" + definition.id +
                            "' references unknown overmap terrain '" + terrain + "'";
                    return false;
                }
            }
        }
    }
    return true;
}

} // namespace

bool content_transaction::impl::validate_world( const runtime &owner_runtime,
        runtime_detail::transaction_validation_context &ctx,
        std::string &error ) const
{
    const std::map<std::string, bool> harvest_drop_type_item_groups =
        validate_harvest_drop_types( harvest_drop_types, ctx );
    validate_harvest_definitions( harvests, harvest_drop_type_item_groups, ctx );

    if( !world.validate( owner_runtime, ctx.check_engine_state, error ) ) {
        return false;
    }

    validate_terrain_transforms( terrain_transforms, creatures, ctx );
    validate_post_process_generators( post_process_generators, ctx.check_engine_state );

    if( !validate_worldgen_and_mapgens( worldgen, world, owner_runtime, ctx, error ) ) {
        return false;
    }

    error.clear();
    return true;
}


bool content_transaction::validate( const runtime &owner_runtime,
                                    bool check_engine_state,
                                    std::string &error ) const
{
    try {
        runtime_detail::transaction_validation_context ctx( pimpl_->item_content.staged_ids(),
                check_engine_state );
        return pimpl_->validate_core( owner_runtime, ctx, error ) &&
               pimpl_->validate_effects( owner_runtime, ctx, error ) &&
               pimpl_->validate_systems( owner_runtime, ctx, error ) &&
               pimpl_->validate_catalogs( owner_runtime, ctx, error ) &&
               pimpl_->validate_world( owner_runtime, ctx, error );
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
