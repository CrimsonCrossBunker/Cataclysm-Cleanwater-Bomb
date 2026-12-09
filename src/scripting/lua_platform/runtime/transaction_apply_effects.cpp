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

void content_transaction::impl::apply_start_locations_and_climbing_aids()
{
    for( const start_location_registration &entry : start_locations ) {
        const start_location_id id( entry.definition->id );
        start_location_undo.emplace_back(
            id, id.is_valid() ? std::optional<start_location>( id.obj() ) : std::nullopt );
        const start_location_definition_data &source = *entry.definition;
        start_location native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native._name = source.name.native();
        native._flags = source.flags;
        native.constraints_.city_size = {
            static_cast<int>( source.city_size_min ),
            static_cast<int>( source.city_size_max )
        };
        native.constraints_.city_distance = {
            static_cast<int>( source.city_distance_min ),
            static_cast<int>( source.city_distance_max )
        };
        native.constraints_.allowed_z_levels = {
            static_cast<int>( source.z_min ), static_cast<int>( source.z_max )
        };
        for( const start_location_target_definition_data &target : source.targets ) {
            omt_types_parameters value;
            value.omt = target.terrain;
            value.omt_type = *platform_ot_match_type( target.match );
            value.parameters = target.parameters;
            native._locations.push_back( std::move( value ) );
        }
        detail::start_location_registry().restore( native );
    }
    if( !start_locations.empty() ) {
        detail::start_location_registry().finalize();
    }

    for( const climbing_aid_registration &entry : climbing_aids ) {
        const climbing_aid_id id( entry.definition->id );
        climbing_aid_undo.emplace_back(
            id, id.is_valid() ? std::optional<climbing_aid>( id.obj() ) : std::nullopt );
        const climbing_aid_definition_data &source = *entry.definition;
        climbing_aid native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.slip_chance_mod = static_cast<int>( source.slip_chance_modifier );
        native.base_condition.cat = *platform_climbing_category( source.category );
        native.base_condition.flag = source.flag;
        native.base_condition.uses_item = static_cast<int>( source.uses );
        native.base_condition.range = static_cast<int>( source.range );
        native.down.was_loaded = true;
        native.down.max_height = static_cast<int>( source.max_height );
        native.down.easy_climb_back_up = static_cast<int>( source.easy_climb_back_up );
        native.down.allow_remaining_height = source.allow_remaining_height;
        native.down.menu_text = source.menu_text.native();
        native.down.menu_cant = source.unavailable_text.empty() ? translation() :
                                source.unavailable_text.native();
        native.down.menu_hotkey = source.hotkey.empty() ? 0 :
                                  static_cast<unsigned char>( source.hotkey.front() );
        native.down.confirm_text = source.confirm_text.native();
        native.down.msg_before = source.before_message.empty() ? translation() :
                                 source.before_message.native();
        native.down.msg_after = source.after_message.empty() ? translation() :
                                source.after_message.native();
        native.down.cost.pain = static_cast<int>( source.pain );
        native.down.cost.damage = static_cast<int>( source.damage );
        native.down.cost.kcal = static_cast<int>( source.kilocalories );
        native.down.cost.thirst = static_cast<int>( source.thirst );
        native.down.deploy_furn = furn_str_id( source.deploy_furniture );
        detail::climbing_aid_registry().restore( native );
    }
    if( !climbing_aids.empty() ) {
        detail::refresh_climbing_aid_registry();
    }
}

void content_transaction::impl::apply_weather_types()
{
    for( const weather_type_registration &entry : weather_types ) {
        const weather_type_id id( entry.definition->id );
        weather_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<weather_type>( id.obj() ) : std::nullopt );
        const weather_type_definition_data &source = *entry.definition;
        weather_type native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.name = source.name.native();
        native.color = color_from_string( source.color, report_color_error::no );
        native.map_color = color_from_string( source.map_color, report_color_error::no );
        native.symbol = UTF8_getch( source.symbol );
        native.sun_symbol = UTF8_getch( source.sun_symbol );
        native.ranged_penalty = static_cast<int>( source.ranged_penalty );
        native.sight_penalty = static_cast<float>( source.sight_penalty );
        native.light_modifier = static_cast<int>( source.light_modifier );
        native.temperature_modifier = units::from_kelvin_delta( source.temperature_delta_kelvin );
        native.light_multiplier = static_cast<float>( source.light_multiplier );
        native.sun_multiplier = static_cast<float>( source.sun_multiplier );
        native.tint_color.r = source.tint_color[0] / 255.0f;
        native.tint_color.g = source.tint_color[1] / 255.0f;
        native.tint_color.b = source.tint_color[2] / 255.0f;
        native.tint_strength = static_cast<float>( source.tint_strength );
        native.sound_attn = static_cast<int>( source.sound_attenuation );
        native.dangerous = source.dangerous;
        native.precip = *platform_precipitation( source.precipitation );
        native.rains = source.rains;
        native.tiles_animation = source.tiles_animation;
        native.sound_category = *platform_weather_sound_category( source.sound_category );
        native.priority = static_cast<int>( source.priority );
        native.duration_min = time_duration::from_turns(
                                  static_cast<int>( source.minimum_duration_turns ) );
        native.duration_max = time_duration::from_turns(
                                  static_cast<int>( source.maximum_duration_turns ) );
        if( source.has_animation ) {
            native.weather_animation.factor = static_cast<float>( source.animation_factor );
            native.weather_animation.color = color_from_string(
                                                 source.animation_color, report_color_error::no );
            native.weather_animation.symbol = UTF8_getch( source.animation_symbol );
        }
        for( const std::string &weather : source.required_weathers ) {
            native.required_weathers.emplace_back( weather );
        }
        for( const weather_passive_effect_definition_data &effect_source :
             source.passive_effects ) {
            field_effect effect;
            effect.id = efftype_id( effect_source.effect );
            effect.min_duration = time_duration::from_turns(
                                      static_cast<int>( effect_source.minimum_duration_turns ) );
            effect.max_duration = time_duration::from_turns(
                                      static_cast<int>( effect_source.maximum_duration_turns ) );
            effect.intensity = static_cast<int>( effect_source.intensity );
            effect.bp = effect_source.body_part.empty() ?
                        bodypart_str_id::NULL_ID() :
                        bodypart_str_id( effect_source.body_part );
            effect.is_environmental = effect_source.environmental;
            effect.immune_in_vehicle = effect_source.immune_in_vehicle;
            effect.immune_inside_vehicle = effect_source.immune_inside_vehicle;
            effect.immune_outside_vehicle = effect_source.immune_outside_vehicle;
            effect.chance_in_vehicle = static_cast<int>( effect_source.chance_in_vehicle );
            effect.chance_inside_vehicle = static_cast<int>(
                                               effect_source.chance_inside_vehicle );
            effect.chance_outside_vehicle = static_cast<int>(
                                                effect_source.chance_outside_vehicle );
            effect.message = effect_source.message.native();
            effect.message_npc = effect_source.npc_message.native();
            effect.immunity_data.immunity_data_body_part_env_resistance =
                effect_source.environmental_resistance;
            native.passive_effect.push_back( std::move( effect ) );
        }
        native.condition = [unconditional = source.condition_handler.empty()]( const const_dialogue & ) {
            return unconditional;
        };
        native.debug_cause_eoc.reset();
        native.debug_leave_eoc.reset();
        detail::weather_type_registry().restore( native );
    }
    if( !weather_types.empty() ) {
        detail::weather_type_registry().finalize();
    }
}

void content_transaction::impl::apply_events_and_relic_procgens()
{
    for( const event_transformation_registration &entry : event_transformations ) {
        event_transformation_undo.emplace_back(
            entry.definition->id,
            detail::snapshot_event_transformation( entry.definition->id ) );
        detail::register_event_transformation( *entry.definition, owner );
    }
    if( !event_transformations.empty() ) {
        detail::finalize_event_transformations();
    }

    for( const event_statistic_registration &entry : event_statistics ) {
        event_statistic_undo.emplace_back(
            entry.definition->id,
            detail::snapshot_event_statistic( entry.definition->id ) );
        detail::register_event_statistic( *entry.definition, owner );
    }
    if( !event_statistics.empty() ) {
        detail::finalize_event_statistics();
    }

    for( const relic_procgen_registration &entry : relic_procgens ) {
        const relic_procgen_id id( entry.definition->id );
        relic_procgen_undo.emplace_back(
            id, id.is_valid() ? std::optional<relic_procgen_data>( id.obj() ) : std::nullopt );
        relic_procgen_data native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        for( const relic_procgen_passive_definition_data &source :
             entry.definition->passive_values ) {
            relic_procgen_data::enchantment_value_passive<float> value;
            value.type = io::string_to_enum<enchant_vals::mod>( source.type );
            value.power_per_increment = static_cast<int>( source.power_per_increment );
            value.increment = static_cast<float>( source.increment );
            value.min_value = static_cast<float>( source.minimum );
            value.max_value = static_cast<float>( source.maximum );
            value.ench_has = io::string_to_enum<enchantment::has>( source.has );
            value.was_loaded = true;
            if( source.kind == "passive_enchantment_add" ) {
                native.passive_add_procgen_values.add( value, static_cast<int>( source.weight ) );
            } else {
                native.passive_mult_procgen_values.add( value, static_cast<int>( source.weight ) );
            }
        }
        for( const relic_procgen_active_definition_data &source :
             entry.definition->active_values ) {
            relic_procgen_data::enchantment_active value;
            value.activated_spell = spell_id( source.spell );
            value.base_power = static_cast<int>( source.base_power );
            value.power_per_increment = static_cast<int>( source.power_per_increment );
            value.increment = static_cast<int>( source.increment );
            value.min_level = static_cast<int>( source.minimum_level );
            value.max_level = static_cast<int>( source.maximum_level );
            value.ench_has = io::string_to_enum<enchantment::has>( source.has );
            value.was_loaded = true;
            if( source.kind == "hit_you" ) {
                native.passive_hit_you.add( value, static_cast<int>( source.weight ) );
            } else if( source.kind == "hit_me" ) {
                native.passive_hit_me.add( value, static_cast<int>( source.weight ) );
            } else {
                native.active_procgen_values.add( value, static_cast<int>( source.weight ) );
            }
        }
        for( const auto &[kind, weight] : entry.definition->type_weights ) {
            native.type_weights.add(
                io::string_to_enum<relic_procgen_data::type>( kind ), static_cast<int>( weight ) );
        }
        for( const auto &[item_id, weight] : entry.definition->item_weights ) {
            native.item_weights.add( itype_id( item_id ), static_cast<int>( weight ) );
        }
        for( const relic_procgen_charge_definition_data &source : entry.definition->charges ) {
            relic_charge_template value;
            value.init_charges = { static_cast<int>( source.initial_minimum ),
                                   static_cast<int>( source.initial_maximum )
                                 };
            value.charges_per_use = { static_cast<int>( source.use_minimum ),
                                      static_cast<int>( source.use_maximum )
                                    };
            value.max_charges = { static_cast<int>( source.maximum_minimum ),
                                  static_cast<int>( source.maximum_maximum )
                                };
            value.time = {
                time_duration::from_turns( static_cast<int>( source.time_minimum_turns ) ),
                time_duration::from_turns( static_cast<int>( source.time_maximum_turns ) )
            };
            value.power_level = static_cast<int>( source.power );
            value.type = io::string_to_enum<relic_recharge_type>( source.recharge_type );
            native.charge_values.add( value, static_cast<int>( source.weight ) );
        }
        detail::relic_procgen_registry().restore( native );
    }
    if( !relic_procgens.empty() ) {
        detail::relic_procgen_registry().finalize();
    }
}

void content_transaction::impl::apply_attack_vectors()
{
    for( const attack_vector_registration &entry : attack_vectors ) {
        const attack_vector_id id( entry.definition->id );
        attack_vector_undo.emplace_back(
            id, id.is_valid() ? std::optional<attack_vector>( id.obj() ) : std::nullopt );
        const attack_vector_definition_data &source = *entry.definition;
        attack_vector native;
        native.id = id;
        native.weapon = source.weapon;
        native.strict_limb_definition = source.strict_limbs;
        native.armor_bonus = source.armor_bonus;
        native.encumbrance_limit = static_cast<int>( source.encumbrance_limit );
        native.bp_hp_limit = static_cast<int>( source.health_percent_limit );
        for( const std::string &limb : source.limbs ) {
            native.authored_limbs.emplace_back( limb );
        }
        for( const std::string &contact : source.contacts ) {
            native.authored_contact_area.emplace_back( contact );
        }
        native.limbs = native.authored_limbs;
        native.contact_area = native.authored_contact_area;
        for( const auto &[kind, count] : source.limb_requirements ) {
            native.limb_req.emplace_back( io::string_to_enum<bp_type>( kind ),
                                          static_cast<int>( count ) );
        }
        for( const std::string &flag : source.required_flags ) {
            native.required_limb_flags.insert( flag_id( flag ) );
        }
        for( const std::string &flag : source.forbidden_flags ) {
            native.forbidden_limb_flags.insert( flag_id( flag ) );
        }
        native.was_loaded = true;
        detail::attack_vector_registry().restore( native );
    }
}

void content_transaction::impl::apply_traps()
{
    for( const trap_registration &entry : traps ) {
        const trap_str_id id( entry.definition->id );
        trap_undo.emplace_back(
            id, id.is_valid() ? std::optional<trap>( id.obj() ) : std::nullopt );
        const trap_definition_data &source = *entry.definition;
        trap native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.name_ = source.name.native();
        native.color = color_from_string( source.color, report_color_error::no );
        native.sym = static_cast<int>( source.symbol[0] );
        native.visibility = static_cast<int>( source.visibility );
        native.avoidance = static_cast<int>( source.avoidance );
        native.difficulty = static_cast<int>( source.difficulty );
        native.act = trap_function_from_string( source.action );
        if( !source.spell.empty() ) {
            native.spell_data.id = spell_id( source.spell );
        }
        native.lua_platform_mod = owner;
        native.lua_platform_trigger_handler = source.trigger_handler;
        if( !source.memorial_male.empty() && !source.memorial_female.empty() ) {
            native.memorial_male = source.memorial_male.native();
            native.memorial_female = source.memorial_female.native();
        }
        if( !source.trigger_message_u.empty() ) {
            native.trigger_message_u = source.trigger_message_u.native();
        }
        if( !source.trigger_message_npc.empty() ) {
            native.trigger_message_npc = source.trigger_message_npc.native();
        }
        for( const std::string &flag : source.flags ) {
            native._flags.insert( flag_id( flag ) );
        }
        native.trap_radius = static_cast<int>( source.trap_radius );
        native.benign = source.benign;
        native.always_invisible = source.always_invisible;
        native.funnel_radius_mm = static_cast<int>( source.funnel_radius );
        native.comfort = static_cast<int>( source.comfort );
        native.trigger_weight = units::from_gram( static_cast<int>( source.trigger_weight_grams ) );
        native.sound_threshold = {
            static_cast<int>( source.sound_threshold_min ),
            static_cast<int>( source.sound_threshold_max )
        };
        for( const auto &[item, quantity, charges] : source.drops ) {
            native.components.push_back( trap::comp{
                itype_id( item ), static_cast<int>( quantity ), static_cast<int>( charges )
            } );
        }
        native.was_loaded = true;
        detail::trap_registry().restore( native );
    }
    if( !traps.empty() ) {
        detail::trap_registry().finalize();
    }
}

void content_transaction::impl::apply_constructions()
{
    // The global finalizer combines requirements after Mods and vehicle frames are loaded.
    for( const construction_registration &entry : constructions ) {
        const construction_str_id id( entry.definition->id );
        construction_undo.emplace_back(
            id, id.is_valid() ? std::optional<construction>( id.obj() ) : std::nullopt );
        const construction_definition_data &source = *entry.definition;
        const requirement_id inline_requirement( "inline_construction_" + source.id );
        const auto previous_requirement = requirement_data::registry().find( inline_requirement );
        construction_requirement_undo.emplace_back(
            inline_requirement,
            previous_requirement == requirement_data::registry().end() ?
            std::optional<requirement_data>() :
            std::optional<requirement_data>( previous_requirement->second ) );
        requirement_data requirements = source.inline_requirements;
        requirements.id_ = inline_requirement;
        requirement_data::registry()[inline_requirement] = std::move( requirements );
        construction native;
        native.id = id;
        native.group = construction_group_str_id( source.group );
        native.category = construction_category_id( source.category );
        native.time = static_cast<int>( source.time_moves );
        native.activity_level = static_cast<float>( source.activity_level );
        if( !source.pre_note.empty() ) {
            native.pre_note = no_translation( source.pre_note );
        }
        native.post_terrain = source.post_terrain;
        native.post_is_furniture = native.post_terrain.rfind( "f_", 0 ) == 0;
        native.pre_terrain.insert( source.pre_terrain.begin(), source.pre_terrain.end() );
        native.pre_is_furniture = !native.pre_terrain.empty() &&
                                  native.pre_terrain.begin()->rfind( "f_", 0 ) == 0;
        if( !source.preconditions.empty() ) {
            native.set_builtin_preconditions( source.preconditions );
        }
        if( !source.byproducts.empty() ) {
            native.byproduct_item_group = item_group_id( source.byproducts );
        }
        for( const std::string &flag : source.post_flags ) {
            native.post_flags.insert( flag );
        }
        for( const auto &[flag, force] : source.pre_flags ) {
            native.pre_flags.emplace( flag, force );
        }
        for( const auto &[skill, level] : source.required_skills ) {
            native.required_skills[skill_id( skill )] = static_cast<int>( level );
        }
        for( const auto &[requirement, multiplier] : source.reqs_using ) {
            native.reqs_using.emplace_back( requirement_id( requirement ),
                                            static_cast<int>( multiplier ) );
        }
        native.requirements = inline_requirement;
        native.was_loaded = true;
        detail::construction_registry().restore( native );
    }
}

void content_transaction::impl::apply_furniture()
{
    for( const furniture_registration &entry : furniture ) {
        const furn_str_id id( entry.definition->id );
        furniture_undo.emplace_back(
            id, id.is_valid() ? std::optional<furn_t>( id.obj() ) : std::nullopt );
        const furniture_definition_data &source = *entry.definition;
        furn_t native;
        native.id = id;
        native.name_ = source.name.native();
        native.description = source.description.native();
        native.color_.fill( color_from_string( source.color, report_color_error::no ) );
        native.color_grading = source.color_grading;
        native.symbol_.fill( static_cast<int>( source.symbol[0] ) );
        native.looks_like = source.looks_like;
        native.coverage = static_cast<int>( source.coverage );
        native.movecost = static_cast<int>( source.movecost );
        native.move_str_req = static_cast<int>( source.required_str );
        native.light_emitted = static_cast<int>( source.light_emitted );
        native.comfort = static_cast<int>( source.comfort );
        native.max_volume = source.max_volume_ml ?
                            units::from_milliliter( static_cast<int>( *source.max_volume_ml ) ) :
                            default_tile_volume;
        native.mass = units::from_gram( static_cast<int>( source.mass_grams ) );
        native.keg_capacity = units::from_milliliter( static_cast<int>( source.keg_capacity_ml ) );
        native.transparent = source.transparent;
        for( const std::string &flag : source.flags ) {
            native.set_flag( flag );
        }
        if( !source.open.empty() ) {
            native.open = furn_str_id( source.open );
        }
        if( !source.close.empty() ) {
            native.close = furn_str_id( source.close );
        }
        if( !source.lockpick_result.empty() ) {
            native.lockpick_result = furn_str_id( source.lockpick_result );
        }
        native.crafting_pseudo_item = itype_id( source.crafting_pseudo_item );
        native.deployed_item = itype_id( source.deployed_item );
        native.oxytorch = cata::make_value<activity_data_furn>();
        native.boltcut = cata::make_value<activity_data_furn>();
        native.hacksaw = cata::make_value<activity_data_furn>();
        native.prying = cata::make_value<activity_data_furn>();
        if( source.surgery_skill_multiplier ) {
            native.surgery_skill_multiplier =
                cata::make_value<float>( *source.surgery_skill_multiplier );
        }
        if( source.bash ) {
            native.bash.emplace();
            apply_tile_bash( *native.bash, *source.bash );
            if( !source.bash->result.empty() ) {
                native.bash->furn_set = furn_str_id( source.bash->result );
            }
        }
        if( source.deconstruct_drops ) {
            native.deconstruct.emplace();
            native.deconstruct->drop_group = item_group_id( *source.deconstruct_drops );
        }
        if( !source.builtin_examine.empty() ) {
            native.set_examine( iexamine_functions_from_string( source.builtin_examine ) );
        }
        if( !source.examine_handler.empty() ) {
            native.examine_actor.emplace_back(
                make_lua_examine_actor(
                    "furniture", source.id, owner, source.examine_handler, source.examine_name ) );
        }
        native.was_loaded = true;
        detail::furniture_registry().restore( native );
    }
    if( !furniture.empty() ) {
        detail::furniture_registry().finalize();
    }
}

void content_transaction::impl::apply_effects( std::string &error )
{
    apply_start_locations_and_climbing_aids();
    apply_weather_types();
    apply_events_and_relic_procgens();
    if( !presentation.apply( error ) ) {
        throw std::runtime_error( error );
    }
    apply_attack_vectors();
    apply_character_phase( character_content_apply_phase::technique, error );
    apply_character_phase( character_content_apply_phase::martial_art, error );
    apply_traps();
    apply_constructions();
    apply_furniture();
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
