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

#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "enum_conversions.h"
#include "enums.h"
#include "event.h"
#include "event_field_transformations.h"
#include "field_type.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine_actors.h"
#include "init.h"
#include "item.h"
#include "item_group.h"
#include "json.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "lua_platform_state.h"
#include "magic_enchantment.h"
#include "map_accessories.h"
#include "map_scale_constants.h"
#include "martialarts.h"
#include "mod_tileset.h"
#include "mod_tracker.h"
#include "mutation.h"
#include "output.h"
#include "overmap_ui.h"
#include "profession.h"
#include "regional_settings.h"
#include "shop_cons_rate.h"
#include "translation.h"
#include "units.h"

namespace cata::lua_platform
{

using namespace runtime_detail;

namespace runtime_detail
{

void apply_transaction_world( content_transaction::impl &impl, std::string &error )
{
    for( const scenario_registration &entry : impl.scenarios ) {
        const string_id<scenario> id( entry.definition->id );
        impl.scenario_undo.emplace_back(
            id, id.is_valid() ? std::optional<scenario>( id.obj() ) :
            std::nullopt );
        const scenario_definition_data &source = *entry.definition;
        scenario native = source.inherits.empty() ? scenario() :
                          string_id<scenario>( source.inherits ).obj();
        if( source.inherits.empty() ) {
            native.initialize_default_calendar();
            native._name_male = no_translation( source.id );
            native._name_female = native._name_male;
            native.distance_initial_visibility = 15;
            native._map_extra = map_extra_id::NULL_ID();
        }
        if( !native._eoc.empty() && !source.start_handler ) {
            throw std::runtime_error( "scenario '" + source.id +
                                      "' must replace inherited legacy startup behavior with on_start" );
        }
        native._eoc.clear();
        native.id = id;
        if( source.inherits != source.id ) {
            native.src.clear();
        }
        const std::pair<string_id<scenario>, mod_id> source_entry( id, mod_id( impl.owner ) );
        if( native.src.empty() || native.src.back() != source_entry ) {
            native.src.emplace_back( source_entry );
        }
        native.was_loaded = true;
        if( source.name ) {
            native._name_male = source.name->native();
            native._name_female = native._name_male;
        }
        if( source.female_name ) {
            native._name_female = source.female_name->native();
        }
        if( source.description ) {
            native._description_male = source.description->native();
            native._description_female = native._description_male;
        }
        if( source.female_description ) {
            native._description_female = source.female_description->native();
        }
        if( source.start_name ) {
            native._start_name = source.start_name->native();
        }
        const auto assign = []( auto & target, const auto & value ) {
            if( value ) {
                target = static_cast<std::decay_t<decltype( target )>>( *value );
            }
        };
        assign( native._point_cost, source.points );
        assign( native.blacklist, source.blacklist );
        assign( native.extra_professions, source.extra_professions );
        assign( native.hobbies_whitelist, source.hobbies_whitelist );
        assign( native.reveal_locale, source.reveal_locale );
        assign( native.hard_requirement, source.hard_requirement );
        assign( native.distance_initial_visibility, source.distance_initial_visibility );
        if( source.map_extra ) {
            native._map_extra = source.map_extra->empty() ?
                                map_extra_id::NULL_ID() : map_extra_id( *source.map_extra );
        }
        if( source.has_locations ) {
            native._allowed_locs.clear();
        }
        for( const std::string &location : source.locations ) {
            native._allowed_locs.push_back( start_location_id( location ) );
        }
        if( source.has_professions ) {
            native.professions.clear();
        }
        for( const std::string &profession : source.professions ) {
            native.professions.push_back( profession_id( profession ) );
        }
        if( source.has_hobbies ) {
            native.hobby_exclusion.clear();
            for( const std::string &hobby : source.hobbies ) {
                native.hobby_exclusion.emplace( hobby );
            }
        }
        if( source.has_allowed_traits ) {
            native._allowed_traits.clear();
        }
        for( const std::string &trait : source.allowed_traits ) {
            native._allowed_traits.insert( trait_id( trait ) );
        }
        if( source.has_forced_traits ) {
            native._forced_traits.clear();
        }
        for( const std::string &trait : source.forced_traits ) {
            native._forced_traits.insert( trait_id( trait ) );
        }
        if( source.has_forbidden_traits ) {
            native._forbidden_traits.clear();
        }
        for( const std::string &trait : source.forbidden_traits ) {
            native._forbidden_traits.insert( trait_id( trait ) );
        }
        if( source.has_flags ) {
            native.flags.clear();
        }
        for( const std::string &flag : source.flags ) {
            native.flags.insert( flag );
        }
        if( source.requirement ) {
            native._requirement = source.requirement->empty() ? std::nullopt :
                                  std::optional<achievement_id>( achievement_id( *source.requirement ) );
        }
        if( source.start_handler ) {
            native.lua_platform_mod = source.start_handler->empty() ? std::string() : impl.owner;
            native.lua_platform_start_handler = *source.start_handler;
        }
        if( native._allowed_locs.empty() ||
            ( native.hard_requirement && !native._requirement ) ) {
            throw std::runtime_error( "scenario '" + source.id +
                                      "' requires starting locations and a requirement for hard_requirement" );
        }
        native.cached_permitted_professions.clear();
        native.cached_permitted_hobbies.clear();
        detail::scenario_registry().restore( native );
    }
    if( !impl.scenarios.empty() ) {
        detail::scenario_registry().finalize();
    }

    for( const vehicle_color_palette_registration &entry :
         impl.vehicle_color_palettes ) {
        const vpalette_id id( entry.definition->id );
        const VehiclePalette *previous =
            detail::vehicle_color_palette_registry_find( id );
        impl.vehicle_color_palette_undo.emplace_back(
            id, previous == nullptr ? std::optional<VehiclePalette>() :
            std::optional<VehiclePalette>( *previous ) );
        VehiclePalette native;
        native.id = id;
        for( const vehicle_color_palette_group_data &group :
             entry.definition->groups ) {
            for( const std::string &fuzzy : group.fuzzy_ids ) {
                native.fuzzy_color_match[fuzzy] =
                    static_cast<int>( native.colors.size() );
            }
            weighted_int_list<std::string> weights;
            for( const auto &[name, weight] : group.colors ) {
                weights.add( name, static_cast<int>( weight ) );
            }
            native.colors.push_back( std::move( weights ) );
        }
        detail::vehicle_color_palette_registry_set( native );
    }

    for( const monster_group_registration &entry : impl.monster_groups ) {
        const monster_group_definition_data &source = *entry.definition;
        const mongroup_id id( source.id );
        MonsterGroup native;
        native.id = id;
        native.is_animal = source.is_animal;
        native.is_safe = source.is_safe;
        for( const monster_group_entry_definition_data &monster_entry : source.entries ) {
            const int weight = static_cast<int>( monster_entry.weight );
            const int cost = static_cast<int>( monster_entry.cost );
            const int pack_min = static_cast<int>( monster_entry.pack_minimum );
            const int pack_max = static_cast<int>( monster_entry.pack_maximum );
            if( !monster_entry.monster.empty() ) {
                native.monsters.emplace_back( mtype_id( monster_entry.monster ), weight, cost,
                                              pack_min, pack_max, monster_entry.data, monster_entry.starts,
                                              monster_entry.ends, monster_entry.event );
            } else {
                native.monsters.emplace_back( mongroup_id( monster_entry.group ), weight, cost,
                                              pack_min, pack_max, monster_entry.data, monster_entry.starts,
                                              monster_entry.ends, monster_entry.event );
            }
            native.monsters.back().conditions = monster_entry.conditions;
        }

        const auto &groups = MonsterGroupManager::Get_all_Groups();
        const auto previous = groups.find( id );
        impl.monster_group_undo.emplace_back(
            id, previous == groups.end() ? std::nullopt : std::optional<MonsterGroup>( previous->second ) );
        try {
            const bool replace = source.replace_layer.value_or( entry.operation !=
                definition_operation::extend );
            MonsterGroupManager::AddPlatformMonsterGroup( std::move( native ), impl.owner,
                    !replace,
                    source.default_monster.empty() ? std::nullopt :
                    std::optional<mtype_id>( mtype_id( source.default_monster ) ) );
        } catch( ... ) {
            impl.monster_group_undo.pop_back();
            throw;
        }
    }
    // The global data finalizer filters groups after all Mods have
    // registered their monster lists. Filtering here could erase a
    // monster before a later Lua Mod's whitelist is installed.

    for( const overmap_connection_registration &entry :
         impl.overmap_connections ) {
        const string_id<overmap_connection> id( entry.definition->id );
        impl.overmap_connection_undo.emplace_back(
            id, id.is_valid() ?
            std::optional<overmap_connection>( id.obj() ) : std::nullopt );
        overmap_connection native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        for( const overmap_connection_subtype_definition_data &source :
             entry.definition->subtypes ) {
            overmap_connection::subtype subtype;
            subtype.terrain = string_id<oter_type_t>( source.terrain );
            subtype.basic_cost = static_cast<int>( source.basic_cost );
            for( const std::string &location : source.locations ) {
                subtype.locations.insert(
                    string_id<overmap_location>( location ) );
            }
            if( source.orthogonal ) {
                subtype.flags.insert(
                    overmap_connection::subtype::flag::orthogonal );
            }
            if( source.perpendicular_crossing ) {
                subtype.flags.insert(
                    overmap_connection::subtype::flag::perpendicular_crossing );
            }
            native.subtypes.push_back( std::move( subtype ) );
        }
        detail::overmap_connection_registry().restore( native );
    }
    if( !impl.overmap_connections.empty() ) {
        detail::overmap_connection_registry().finalize();
    }

    for( const speed_description_registration &entry : impl.speed_descriptions ) {
        const speed_description_id id( entry.definition->id );
        impl.speed_description_undo.emplace_back(
            id, id.is_valid() ? std::optional<speed_description>( id.obj() ) : std::nullopt );
        speed_description native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        for( const speed_description_value_data &source_value : entry.definition->values ) {
            speed_description_value value;
            value.was_loaded = true;
            value.value_ = source_value.threshold;
            for( const std::string &description : source_value.descriptions ) {
                value.descriptions_.push_back( no_translation( description ) );
            }
            native.values_.push_back( std::move( value ) );
        }
        std::sort( native.values_.begin(), native.values_.end(),
        []( const speed_description_value & lhs, const speed_description_value & rhs ) {
            return lhs.value() > rhs.value();
        } );
        detail::speed_description_registry().restore( native );
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::item_groups, error ) ) {
        throw std::runtime_error( error );
    }

    for( const harvest_drop_type_registration &entry : impl.harvest_drop_types ) {
        const harvest_drop_type_id id( entry.definition->id );
        impl.harvest_drop_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<harvest_drop_type>( id.obj() ) : std::nullopt );
        const harvest_drop_type_definition_data &source = *entry.definition;
        harvest_drop_type native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.is_group_ = source.item_group;
        native.dissect_only_ = source.dissect_only;
        native.msg_fielddress_success = source.field_dress_success;
        native.msg_fielddress_fail = source.field_dress_failure;
        native.msg_butcher_success = source.butcher_success;
        native.msg_butcher_fail = source.butcher_failure;
        native.msg_dissect_success = source.dissect_success;
        native.msg_dissect_fail = source.dissect_failure;
        const std::vector<std::string> skills = source.skills.empty() ?
                                                std::vector<std::string> { "survival" } :
                                                source.skills;
        for( const std::string &skill : skills ) {
            native.harvest_skills.emplace_back( skill );
        }
        detail::harvest_drop_type_registry().restore( native );
    }

    for( const harvest_registration &entry : impl.harvests ) {
        const harvest_id id( entry.definition->id );
        impl.harvest_undo.emplace_back(
            id, id.is_valid() ? std::optional<harvest_list>( id.obj() ) : std::nullopt );
        const harvest_definition_data &source = *entry.definition;
        harvest_list native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native.message_ = source.message.empty() ? translation() :
                          no_translation( source.message );
        native.leftovers = itype_id( source.leftovers );
        native.butchery_requirements_ = butchery_requirements_id(
                                            source.butchery_requirements );
        for( const harvest_entry_definition_data &source_drop : source.entries ) {
            harvest_entry drop;
            drop.drop = source_drop.output;
            drop.base_num = {
                static_cast<float>( source_drop.base_minimum ),
                static_cast<float>( source_drop.base_maximum )
            };
            drop.scale_num = {
                static_cast<float>( source_drop.skill_minimum ),
                static_cast<float>( source_drop.skill_maximum )
            };
            drop.max = static_cast<int>( source_drop.maximum );
            drop.type = source_drop.category.empty() ?
                        harvest_drop_type_id::NULL_ID() :
                        harvest_drop_type_id( source_drop.category );
            drop.mass_ratio = static_cast<float>( source_drop.mass_ratio );
            for( const std::string &flag : source_drop.flags ) {
                drop.flags.emplace_back( flag );
            }
            for( const std::string &fault : source_drop.faults ) {
                drop.faults.emplace_back( fault );
            }
            drop.was_loaded = true;
            native.entries_.push_back( std::move( drop ) );
        }
        detail::harvest_list_registry().restore( native );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::behavior, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::effect_type, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::sub_body_part, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::wound_type, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::body_part, error ) ) {
        throw std::runtime_error( error );
    }
    if( !impl.attack_vectors.empty() ) {
        detail::refresh_attack_vector_registry();
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::anatomy, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::body_graph, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::field_type, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::monster_attack, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::weakpoint_set, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::morale_type, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::disease_type, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::requirements, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::wound_fix, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::recipe_groups, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::definitions, error ) ) {
        throw std::runtime_error( error );
    }

    for( const clothing_mod_registration &entry : impl.clothing_mods ) {
        const clothing_mod_id id( entry.definition->id );
        impl.clothing_mod_undo.emplace_back(
            id, id.is_valid() ? std::optional<clothing_mod>( id.obj() ) : std::nullopt );
        const clothing_mod_definition_data &source = *entry.definition;
        clothing_mod native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native.flag = flag_id( source.flag );
        native.item_string = itype_id( source.material_item );
        native.implement_prompt = no_translation( source.apply_prompt );
        native.destroy_prompt = no_translation( source.remove_prompt );
        native.restricted = source.restricted;
        for( const clothing_modifier_definition_data &source_modifier : source.modifiers ) {
            mod_value modifier;
            modifier.type = io::string_to_enum<clothing_mod_type>( source_modifier.stat );
            modifier.value = static_cast<float>( source_modifier.amount );
            modifier.round_up = source_modifier.round_up;
            modifier.thickness_proportion = source_modifier.per_thickness;
            modifier.coverage_proportion = source_modifier.per_coverage;
            native.mod_values.push_back( modifier );
        }
        detail::clothing_mod_registry().restore( native );
    }
    if( !impl.clothing_mods.empty() ) {
        detail::refresh_clothing_mod_registry_cache();
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::recipes, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::monster, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::finalize, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.world.apply( error ) ) {
        throw std::runtime_error( error );
    }

    for( const terrain_transform_registration &entry : impl.terrain_transforms ) {
        const ter_furn_transform_id id( entry.definition->id );
        impl.terrain_transform_undo.emplace_back(
            id, id.is_valid() ? std::optional<ter_furn_transform>( id.obj() ) : std::nullopt );
        ter_furn_transform native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        for( const terrain_transform_rule_definition_data &rule : entry.definition->rules ) {
            if( rule.kind == "terrain" ) {
                ter_furn_data<ter_str_id> result;
                result.message = rule.message.native();
                result.message_good = rule.message_good;
                for( const auto &[result_id, weight] : rule.results ) {
                    result.list.add( ter_str_id( result_id ), static_cast<int>( weight ) );
                }
                for( const std::string &input : rule.inputs ) {
                    native.ter_transform.emplace( ter_str_id( input ), result );
                }
                for( const std::string &flag : rule.flags ) {
                    native.ter_flag_transform.emplace( flag, result );
                }
            } else if( rule.kind == "furniture" ) {
                ter_furn_data<furn_str_id> result;
                result.message = rule.message.native();
                result.message_good = rule.message_good;
                for( const auto &[result_id, weight] : rule.results ) {
                    result.list.add( furn_str_id( result_id ), static_cast<int>( weight ) );
                }
                for( const std::string &input : rule.inputs ) {
                    native.furn_transform.emplace( furn_str_id( input ), result );
                }
                for( const std::string &flag : rule.flags ) {
                    native.furn_flag_transform.emplace( flag, result );
                }
            } else if( rule.kind == "field" ) {
                ter_furn_data<field_type_id> result;
                result.message = rule.message.native();
                result.message_good = rule.message_good;
                for( const auto &[result_id, weight] : rule.results ) {
                    result.list.add( field_type_id( result_id ), static_cast<int>( weight ) );
                }
                for( const std::string &input : rule.inputs ) {
                    native.field_transform.emplace( field_type_id( input ), result );
                }
            } else {
                ter_furn_data<trap_str_id> result;
                result.message = rule.message.native();
                result.message_good = rule.message_good;
                for( const auto &[result_id, weight] : rule.results ) {
                    result.list.add( trap_str_id( result_id ), static_cast<int>( weight ) );
                }
                for( const std::string &input : rule.inputs ) {
                    native.trap_transform.emplace( trap_str_id( input ), result );
                }
                for( const std::string &flag : rule.flags ) {
                    native.trap_flag_transform.emplace( flag, result );
                }
            }
        }
        detail::ter_furn_transform_registry().restore( native );
    }
    if( !impl.terrain_transforms.empty() ) {
        detail::ter_furn_transform_registry().finalize();
    }

    for( const post_process_generator_registration &entry :
         impl.post_process_generators ) {
        const pp_generator_id id( entry.definition->id );
        impl.post_process_generator_undo.emplace_back(
            id, id.is_valid() ? std::optional<pp_generator>( id.obj() ) : std::nullopt );
        pp_generator native;
        native.id = id;
        native.was_loaded = true;
        const auto stage_type = []( const std::string & kind ) {
            if( kind == "bash_damage" ) {
                return sub_generator_type::bash_damage;
            }
            if( kind == "move_items" ) {
                return sub_generator_type::move_items;
            }
            if( kind == "add_fire" ) {
                return sub_generator_type::add_fire;
            }
            if( kind == "pre_burn" ) {
                return sub_generator_type::pre_burn;
            }
            if( kind == "place_blood" ) {
                return sub_generator_type::place_blood;
            }
            if( kind == "aftershock_ruin" ) {
                return sub_generator_type::aftershock_ruin;
            }
            throw std::runtime_error( "unknown post-process stage '" + kind + "'" );
        };
        for( const post_process_stage_definition_data &source : entry.definition->stages ) {
            pp_sub_generator stage;
            stage.type = stage_type( source.kind );
            stage.attempts = static_cast<int>( source.attempts );
            stage.chance = static_cast<int>( source.chance );
            stage.min_intensity = static_cast<int>( source.min_intensity );
            stage.max_intensity = static_cast<int>( source.max_intensity );
            stage.scaling_days_start = static_cast<int>( source.scaling_days_start );
            stage.scaling_days_end = static_cast<int>( source.scaling_days_end );
            stage.scope = source.scope == "overmap_special" ?
                          pp_sub_generator_scope::overmap_special :
                          pp_sub_generator_scope::omt;
            native.sub_generators_.push_back( stage );
        }
        detail::post_process_generator_registry().restore( native );
    }
    if( !impl.post_process_generators.empty() ) {
        detail::post_process_generator_registry().finalize();
    }

    if( !impl.worldgen.apply( error ) ) {
        throw std::runtime_error( error );
    }

    impl.applied = true;
    error.clear();
    return true;
}

} // namespace runtime_detail

bool content_transaction::apply( std::string &error )
{
    if( pimpl_->applied ) {
        error = "content transaction for '" + pimpl_->owner + "' was already applied";
        return false;
    }
    if( pimpl_->token->lifecycle != runtime_detail::handle_lifecycle::building ) {
        error = "content transaction for '" + pimpl_->owner +
                "' is no longer building";
        return false;
    }
    try {
        runtime_detail::apply_transaction_core( *pimpl_, error );
        runtime_detail::apply_transaction_effects( *pimpl_, error );
        runtime_detail::apply_transaction_systems( *pimpl_, error );
        runtime_detail::apply_transaction_world( *pimpl_, error );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
