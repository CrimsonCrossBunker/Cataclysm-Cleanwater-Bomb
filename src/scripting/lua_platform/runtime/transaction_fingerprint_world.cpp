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

namespace
{

void fingerprint_map_and_vehicles(
    const std::vector<map_extra_collection_registration> &map_extra_collections,
    const std::vector<vehicle_group_registration> &vehicle_groups,
    const std::vector<vehicle_placement_registration> &vehicle_placements,
    const std::vector<vehicle_spawn_registration> &vehicle_spawns,
    std::uint64_t &state )
{
    for( const map_extra_collection_registration &entry : map_extra_collections ) {
        hash_part( state, "map_extra_collection" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->chance ) );
        for( const auto &[extra, weight] : entry.definition->entries ) {
            hash_part( state, extra );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const vehicle_group_registration &entry : vehicle_groups ) {
        hash_part( state, "vehicle_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const auto &[vehicle, weight] : entry.definition->entries ) {
            hash_part( state, vehicle );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const vehicle_placement_registration &entry : vehicle_placements ) {
        hash_part( state, "vehicle_placement" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const vehicle_placement_location_definition_data &location :
             entry.definition->locations ) {
            hash_part( state, std::to_string( location.x_min ) );
            hash_part( state, std::to_string( location.x_max ) );
            hash_part( state, std::to_string( location.y_min ) );
            hash_part( state, std::to_string( location.y_max ) );
            for( const std::int64_t facing : location.facings ) {
                hash_part( state, std::to_string( facing ) );
            }
        }
    }
    for( const vehicle_spawn_registration &entry : vehicle_spawns ) {
        hash_part( state, "vehicle_spawn" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const vehicle_spawn_entry_definition_data &spawn : entry.definition->entries ) {
            hash_part( state, spawn.builtin ? "builtin" : "vehicle" );
            hash_part( state, std::to_string( spawn.weight ) );
            hash_part( state, spawn.builtin_id );
            hash_part( state, spawn.vehicle_group );
            hash_part( state, std::to_string( spawn.number_min ) );
            hash_part( state, std::to_string( spawn.number_max ) );
            hash_part( state, std::to_string( spawn.fuel ) );
            hash_part( state, std::to_string( spawn.status ) );
            hash_part( state, spawn.placement );
            if( spawn.location ) {
                hash_part( state, std::to_string( spawn.location->x_min ) );
                hash_part( state, std::to_string( spawn.location->x_max ) );
                hash_part( state, std::to_string( spawn.location->y_min ) );
                hash_part( state, std::to_string( spawn.location->y_max ) );
                for( const std::int64_t facing : spawn.location->facings ) {
                    hash_part( state, std::to_string( facing ) );
                }
            }
        }
    }
}

void fingerprint_faults_and_lights(
    const std::vector<fault_group_registration> &fault_groups,
    const std::vector<explosion_light_registration> &explosion_lights,
    std::uint64_t &state )
{
    for( const fault_group_registration &entry : fault_groups ) {
        hash_part( state, "fault_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const auto &[fault, weight] : entry.definition->entries ) {
            hash_part( state, fault );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const explosion_light_registration &entry : explosion_lights ) {
        hash_part( state, "explosion_light" );
        hash_part( state, operation_name( entry.operation ) );
        const explosion_light_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        for( const light_stop &stop : value.stops ) {
            hash_part( state, std::to_string( stop.color[0] ) );
            hash_part( state, std::to_string( stop.color[1] ) );
            hash_part( state, std::to_string( stop.color[2] ) );
            hash_part( state, std::to_string( stop.alpha ) );
        }
        hash_part( state, value.easing );
        hash_part( state, std::to_string( value.wave_travel ) );
        hash_part( state, std::to_string( value.wave_gap ) );
        hash_part( state, std::to_string( value.rise ) );
        hash_part( state, std::to_string( value.fade ) );
        hash_part( state, std::to_string( value.blend ) );
        hash_part( state, std::to_string( value.spread_jitter ) );
        hash_part( state, std::to_string( value.color_jitter ) );
        hash_part( state, std::to_string( value.flicker ) );
        hash_part( state, std::to_string( value.duration_base_ms ) );
        hash_part( state, std::to_string( value.duration_per_tile_ms ) );
        hash_part( state, std::to_string( value.duration_min_ms ) );
        hash_part( state, std::to_string( value.duration_max_ms ) );
        hash_part( state, std::to_string( value.screen_shake_magnitude ) );
        hash_part( state, std::to_string( value.screen_shake_duration_ms ) );
        hash_part( state, value.shockwave ? "shockwave" : "no_shockwave" );
        hash_part( state, std::to_string( value.shockwave_strength ) );
        hash_part( state, std::to_string( value.shockwave_speed ) );
        hash_part( state, std::to_string( value.shockwave_thickness ) );
    }
}

void fingerprint_character_and_travel(
    const std::vector<addiction_type_registration> &addiction_types,
    const std::vector<character_modifier_registration> &character_modifiers,
    const std::vector<start_location_registration> &start_locations,
    const std::vector<climbing_aid_registration> &climbing_aids,
    std::uint64_t &state )
{
    for( const addiction_type_registration &entry : addiction_types ) {
        hash_part( state, "addiction_type" );
        hash_part( state, operation_name( entry.operation ) );
        const addiction_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.type_name );
        hash_part( state, value.description );
        hash_part( state, value.craving_morale );
        hash_part( state, value.tick_handler );
        if( value.sated_turns ) {
            hash_part( state, "sated_turns:" + std::to_string( *value.sated_turns ) );
        }
        for( const std::string &eff : value.satisfying_effects ) {
            hash_part( state, "satisfying_effect:" + eff );
        }
    }
    for( const character_modifier_registration &entry : character_modifiers ) {
        hash_part( state, "character_modifier" );
        hash_part( state, operation_name( entry.operation ) );
        const character_modifier_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.description );
        hash_part( state, value.operation );
        hash_part( state, value.evaluator_handler );
    }
    for( const start_location_registration &entry : start_locations ) {
        hash_part( state, "start_location" );
        hash_part( state, operation_name( entry.operation ) );
        const start_location_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name.raw );
        if( value.name.translated ) {
            hash_part( state, "translated_start_location_name" );
            hash_part( state, value.name.translated->context ? "context" : "no_context" );
            hash_part( state, value.name.translated->context.value_or( "" ) );
        }
        for( const start_location_target_definition_data &target : value.targets ) {
            hash_part( state, target.terrain );
            hash_part( state, target.match );
            for( const auto &[parameter, parameter_value] : target.parameters ) {
                hash_part( state, parameter );
                hash_part( state, parameter_value );
            }
        }
        for( const std::string &flag : value.flags ) {
            hash_part( state, flag );
        }
        hash_part( state, std::to_string( value.city_size_min ) );
        hash_part( state, std::to_string( value.city_size_max ) );
        hash_part( state, std::to_string( value.city_distance_min ) );
        hash_part( state, std::to_string( value.city_distance_max ) );
        hash_part( state, std::to_string( value.z_min ) );
        hash_part( state, std::to_string( value.z_max ) );
    }
    for( const climbing_aid_registration &entry : climbing_aids ) {
        hash_part( state, "climbing_aid" );
        hash_part( state, operation_name( entry.operation ) );
        const climbing_aid_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, std::to_string( value.slip_chance_modifier ) );
        hash_part( state, value.category );
        hash_part( state, value.flag );
        hash_part( state, std::to_string( value.uses ) );
        hash_part( state, std::to_string( value.range ) );
        hash_part( state, std::to_string( value.max_height ) );
        hash_part( state, std::to_string( value.easy_climb_back_up ) );
        hash_part( state, value.allow_remaining_height ? "remaining" : "full_height" );
        hash_part( state, value.menu_text );
        hash_part( state, value.unavailable_text );
        hash_part( state, value.hotkey );
        hash_part( state, value.confirm_text );
        hash_part( state, value.before_message );
        hash_part( state, value.after_message );
        hash_part( state, std::to_string( value.pain ) );
        hash_part( state, std::to_string( value.damage ) );
        hash_part( state, std::to_string( value.kilocalories ) );
        hash_part( state, std::to_string( value.thirst ) );
        hash_part( state, value.deploy_furniture );
    }
}

void fingerprint_weather(
    const std::vector<weather_generator_registration> &weather_generators,
    const std::vector<weather_type_registration> &weather_types,
    std::uint64_t &state )
{
    for( const weather_generator_registration &entry : weather_generators ) {
        const weather_generator_definition_data &value = *entry.definition;
        hash_part( state, "weather_generator" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.inherits );
        hash_part( state, value.climate_station ? "station" : "inherited_station" );
        if( value.climate_station ) {
            hash_part( state, *value.climate_station );
        }
        const auto hash_number = [&]( const auto & number ) {
            hash_part( state, number ? "specified" : "inherited" );
            if( number ) {
                hash_part( state, std::to_string( *number ) );
            }
        };
        hash_number( value.base_temperature );
        hash_number( value.base_humidity );
        hash_number( value.base_pressure );
        hash_number( value.base_wind );
        hash_number( value.base_wind_distrib_peaks );
        hash_number( value.base_wind_season_variation );
        hash_number( value.summer_temp_manual_mod );
        hash_number( value.spring_temp_manual_mod );
        hash_number( value.autumn_temp_manual_mod );
        hash_number( value.winter_temp_manual_mod );
        hash_number( value.spring_humidity_manual_mod );
        hash_number( value.summer_humidity_manual_mod );
        hash_number( value.autumn_humidity_manual_mod );
        hash_number( value.winter_humidity_manual_mod );
        hash_part( state, value.has_blacklist ? "blacklist" : "inherited_blacklist" );
        for( const std::string &weather : value.weather_black_list ) {
            hash_part( state, weather );
        }
        hash_part( state, value.has_whitelist ? "whitelist" : "inherited_whitelist" );
        for( const std::string &weather : value.weather_white_list ) {
            hash_part( state, weather );
        }
    }
    for( const weather_type_registration &entry : weather_types ) {
        hash_part( state, "weather_type" );
        hash_part( state, operation_name( entry.operation ) );
        const weather_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.color );
        hash_part( state, value.map_color );
        hash_part( state, value.symbol );
        hash_part( state, value.sun_symbol );
        hash_part( state, std::to_string( value.ranged_penalty ) );
        hash_part( state, std::to_string( value.sight_penalty ) );
        hash_part( state, std::to_string( value.light_modifier ) );
        hash_part( state, std::to_string( value.temperature_delta_kelvin ) );
        hash_part( state, std::to_string( value.light_multiplier ) );
        hash_part( state, std::to_string( value.sun_multiplier ) );
        for( const std::int64_t component : value.tint_color ) {
            hash_part( state, std::to_string( component ) );
        }
        hash_part( state, std::to_string( value.tint_strength ) );
        hash_part( state, std::to_string( value.sound_attenuation ) );
        hash_part( state, value.dangerous ? "dangerous" : "safe" );
        hash_part( state, value.precipitation );
        hash_part( state, value.rains ? "rain" : "not_rain" );
        hash_part( state, value.tiles_animation );
        hash_part( state, value.sound_category );
        hash_part( state, std::to_string( value.priority ) );
        hash_part( state, std::to_string( value.minimum_duration_turns ) );
        hash_part( state, std::to_string( value.maximum_duration_turns ) );
        hash_part( state, value.has_animation ? "animation" : "no_animation" );
        hash_part( state, std::to_string( value.animation_factor ) );
        hash_part( state, value.animation_color );
        hash_part( state, value.animation_symbol );
        for( const std::string &weather : value.required_weathers ) {
            hash_part( state, weather );
        }
        for( const weather_passive_effect_definition_data &effect : value.passive_effects ) {
            hash_part( state, effect.effect );
            hash_part( state, std::to_string( effect.minimum_duration_turns ) );
            hash_part( state, std::to_string( effect.maximum_duration_turns ) );
            hash_part( state, std::to_string( effect.intensity ) );
            hash_part( state, effect.body_part );
            hash_part( state, effect.environmental ? "environmental" : "internal" );
            hash_part( state, effect.immune_in_vehicle ? "immune_vehicle" : "not_immune_vehicle" );
            hash_part( state, effect.immune_inside_vehicle ? "immune_inside" : "not_immune_inside" );
            hash_part( state, effect.immune_outside_vehicle ? "immune_outside" : "not_immune_outside" );
            hash_part( state, std::to_string( effect.chance_in_vehicle ) );
            hash_part( state, std::to_string( effect.chance_inside_vehicle ) );
            hash_part( state, std::to_string( effect.chance_outside_vehicle ) );
            hash_part( state, effect.message );
            hash_part( state, effect.npc_message );
            for( const auto &[part, resistance] : effect.environmental_resistance ) {
                hash_part( state, io::enum_to_string( part ) );
                hash_part( state, std::to_string( resistance ) );
            }
        }
        hash_part( state, value.condition_handler );
        hash_part( state, value.debug_enter_handler );
        hash_part( state, value.debug_leave_handler );
    }
}

void fingerprint_events_and_relics(
    const std::vector<event_transformation_registration> &event_transformations,
    const std::vector<event_statistic_registration> &event_statistics,
    const std::vector<relic_procgen_registration> &relic_procgens,
    std::uint64_t &state )
{
    for( const event_transformation_registration &entry : event_transformations ) {
        hash_part( state, "event_transformation" );
        hash_part( state, operation_name( entry.operation ) );
        const event_transformation_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.source.kind );
        hash_part( state, value.source.id );
        for( const detail::event_new_field_native_definition &field : value.new_fields ) {
            hash_part( state, field.field );
            hash_part( state, field.transformation );
            hash_part( state, field.input_field );
        }
        for( const detail::event_value_constraint_native_definition &constraint :
             value.constraints ) {
            hash_part( state, constraint.field );
            hash_part( state, constraint.kind );
            hash_part( state, constraint.value_type );
            for( const std::string &constraint_value : constraint.values ) {
                hash_part( state, constraint_value );
            }
            hash_part( state, constraint.statistic );
        }
        for( const std::string &field : value.drop_fields ) {
            hash_part( state, "drop" );
            hash_part( state, field );
        }
    }
    for( const event_statistic_registration &entry : event_statistics ) {
        hash_part( state, "event_statistic" );
        hash_part( state, operation_name( entry.operation ) );
        const event_statistic_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.statistic_type );
        hash_part( state, value.source.kind );
        hash_part( state, value.source.id );
        hash_part( state, value.field );
        hash_part( state, value.description );
        hash_part( state, value.description_plural );
    }
    for( const relic_procgen_registration &entry : relic_procgens ) {
        hash_part( state, "relic_procgen" );
        hash_part( state, operation_name( entry.operation ) );
        const relic_procgen_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        for( const relic_procgen_passive_definition_data &passive : value.passive_values ) {
            hash_part( state, passive.kind );
            hash_part( state, passive.type );
            hash_part( state, std::to_string( passive.weight ) );
            hash_part( state, std::to_string( passive.power_per_increment ) );
            hash_part( state, std::to_string( passive.increment ) );
            hash_part( state, std::to_string( passive.minimum ) );
            hash_part( state, std::to_string( passive.maximum ) );
            hash_part( state, passive.has );
        }
        for( const relic_procgen_active_definition_data &active : value.active_values ) {
            hash_part( state, active.kind );
            hash_part( state, active.spell );
            hash_part( state, std::to_string( active.weight ) );
            hash_part( state, std::to_string( active.base_power ) );
            hash_part( state, std::to_string( active.power_per_increment ) );
            hash_part( state, std::to_string( active.increment ) );
            hash_part( state, std::to_string( active.minimum_level ) );
            hash_part( state, std::to_string( active.maximum_level ) );
            hash_part( state, active.has );
        }
        for( const auto &[kind, weight] : value.type_weights ) {
            hash_part( state, kind );
            hash_part( state, std::to_string( weight ) );
        }
        for( const auto &[item_id, weight] : value.item_weights ) {
            hash_part( state, item_id );
            hash_part( state, std::to_string( weight ) );
        }
        for( const relic_procgen_charge_definition_data &charge : value.charges ) {
            hash_part( state, std::to_string( charge.weight ) );
            hash_part( state, std::to_string( charge.initial_minimum ) );
            hash_part( state, std::to_string( charge.initial_maximum ) );
            hash_part( state, std::to_string( charge.use_minimum ) );
            hash_part( state, std::to_string( charge.use_maximum ) );
            hash_part( state, std::to_string( charge.maximum_minimum ) );
            hash_part( state, std::to_string( charge.maximum_maximum ) );
            hash_part( state, std::to_string( charge.time_minimum_turns ) );
            hash_part( state, std::to_string( charge.time_maximum_turns ) );
            hash_part( state, std::to_string( charge.power ) );
            hash_part( state, charge.recharge_type );
        }
    }
}

void fingerprint_shopkeeper_rules(
    const std::vector<shopkeeper_registration> &shopkeeper_rules,
    std::uint64_t &state )
{
    for( const shopkeeper_registration &entry : shopkeeper_rules ) {
        hash_part( state, "shopkeeper_rule" );
        hash_part( state, operation_name( entry.operation ) );
        const shopkeeper_blacklist_definition_data &value = *entry.definition;
        hash_part( state, value.kind );
        hash_part( state, value.id );
        hash_part( state, value.message );
        hash_part( state, value.predicate );
        hash_part( state, std::to_string( value.default_rate ) );
        hash_part( state, std::to_string( value.junk_threshold_cents ) );
        for( const shopkeeper_entry_definition_data &rule : value.entries ) {
            hash_part( state, rule.item );
            hash_part( state, rule.category );
            hash_part( state, rule.item_group );
            hash_part( state, rule.message );
            hash_part( state, std::to_string( rule.rate ) );
        }
    }
}

void fingerprint_attack_vectors(
    const std::vector<attack_vector_registration> &attack_vectors,
    std::uint64_t &state )
{
    for( const attack_vector_registration &entry : attack_vectors ) {
        hash_part( state, "attack_vector" );
        hash_part( state, operation_name( entry.operation ) );
        const attack_vector_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.weapon ? "weapon" : "unarmed" );
        hash_part( state, value.strict_limbs ? "strict" : "substitutions" );
        hash_part( state, value.armor_bonus ? "armor_bonus" : "natural_only" );
        hash_part( state, std::to_string( value.encumbrance_limit ) );
        hash_part( state, std::to_string( value.health_percent_limit ) );
        for( const std::string &limb : value.limbs ) {
            hash_part( state, limb );
        }
        for( const std::string &contact : value.contacts ) {
            hash_part( state, contact );
        }
        for( const auto &[kind, count] : value.limb_requirements ) {
            hash_part( state, kind );
            hash_part( state, std::to_string( count ) );
        }
        for( const std::string &flag : value.required_flags ) {
            hash_part( state, "requires" );
            hash_part( state, flag );
        }
        for( const std::string &flag : value.forbidden_flags ) {
            hash_part( state, "forbids" );
            hash_part( state, flag );
        }
    }
}

void fingerprint_terrain_and_post_process(
    const std::vector<terrain_transform_registration> &terrain_transforms,
    const std::vector<post_process_generator_registration> &post_process_generators,
    std::uint64_t &state )
{
    for( const terrain_transform_registration &entry : terrain_transforms ) {
        hash_part( state, "terrain_transform" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const terrain_transform_rule_definition_data &rule : entry.definition->rules ) {
            hash_part( state, rule.kind );
            for( const std::string &input : rule.inputs ) {
                hash_part( state, "input" );
                hash_part( state, input );
            }
            for( const std::string &flag : rule.flags ) {
                hash_part( state, "flag" );
                hash_part( state, flag );
            }
            for( const auto &[result, weight] : rule.results ) {
                hash_part( state, result );
                hash_part( state, std::to_string( weight ) );
            }
            for( const std::string &id : rule.optional_ids ) {
                hash_part( state, "optional_id" );
                hash_part( state, id );
            }
            hash_part( state, rule.message.raw );
            hash_part( state, rule.message.translated ? "translated" : "literal" );
            if( rule.message.translated && rule.message.translated->context ) {
                hash_part( state, "message_context" );
                hash_part( state, *rule.message.translated->context );
            }
            hash_part( state, rule.message_good ? "good" : "bad" );
        }
    }
    for( const post_process_generator_registration &entry : post_process_generators ) {
        hash_part( state, "post_process_generator" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const post_process_stage_definition_data &stage : entry.definition->stages ) {
            hash_part( state, stage.kind );
            hash_part( state, std::to_string( stage.attempts ) );
            hash_part( state, std::to_string( stage.chance ) );
            hash_part( state, std::to_string( stage.min_intensity ) );
            hash_part( state, std::to_string( stage.max_intensity ) );
            hash_part( state, std::to_string( stage.scaling_days_start ) );
            hash_part( state, std::to_string( stage.scaling_days_end ) );
            hash_part( state, stage.scope );
        }
    }
}

void fingerprint_speed_descriptions(
    const std::vector<speed_description_registration> &speed_descriptions,
    std::uint64_t &state )
{
    for( const speed_description_registration &entry : speed_descriptions ) {
        hash_part( state, "speed_description" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const speed_description_value_data &value : entry.definition->values ) {
            hash_part( state, std::to_string( value.threshold ) );
            for( const std::string &description : value.descriptions ) {
                hash_part( state, description );
            }
        }
    }
}

void fingerprint_harvests(
    const std::vector<harvest_drop_type_registration> &harvest_drop_types,
    const std::vector<harvest_registration> &harvests,
    std::uint64_t &state )
{
    for( const harvest_drop_type_registration &entry : harvest_drop_types ) {
        hash_part( state, "harvest_drop_type" );
        hash_part( state, operation_name( entry.operation ) );
        const harvest_drop_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.item_group ? "item_group" : "item" );
        hash_part( state, value.dissect_only ? "dissect_only" : "all_butchery" );
        hash_part( state, value.field_dress_success );
        hash_part( state, value.field_dress_failure );
        hash_part( state, value.butcher_success );
        hash_part( state, value.butcher_failure );
        hash_part( state, value.dissect_success );
        hash_part( state, value.dissect_failure );
        for( const std::string &skill : value.skills ) {
            hash_part( state, skill );
        }
    }
    for( const harvest_registration &entry : harvests ) {
        hash_part( state, "harvest" );
        hash_part( state, operation_name( entry.operation ) );
        const harvest_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.message );
        hash_part( state, value.leftovers );
        hash_part( state, value.butchery_requirements );
        for( const harvest_entry_definition_data &drop : value.entries ) {
            hash_part( state, drop.output );
            hash_part( state, drop.category );
            hash_part( state, std::to_string( drop.base_minimum ) );
            hash_part( state, std::to_string( drop.base_maximum ) );
            hash_part( state, std::to_string( drop.skill_minimum ) );
            hash_part( state, std::to_string( drop.skill_maximum ) );
            hash_part( state, std::to_string( drop.maximum ) );
            hash_part( state, std::to_string( drop.mass_ratio ) );
            for( const std::string &flag : drop.flags ) {
                hash_part( state, "flag" );
                hash_part( state, flag );
            }
            for( const std::string &fault : drop.faults ) {
                hash_part( state, "fault" );
                hash_part( state, fault );
            }
        }
    }
}

void fingerprint_clothing_mods(
    const std::vector<clothing_mod_registration> &clothing_mods,
    std::uint64_t &state )
{
    for( const clothing_mod_registration &entry : clothing_mods ) {
        hash_part( state, "clothing_mod" );
        hash_part( state, operation_name( entry.operation ) );
        const clothing_mod_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.flag );
        hash_part( state, value.material_item );
        hash_part( state, value.apply_prompt );
        hash_part( state, value.remove_prompt );
        hash_part( state, value.restricted ? "restricted" : "unrestricted" );
        for( const clothing_modifier_definition_data &modifier : value.modifiers ) {
            hash_part( state, modifier.stat );
            hash_part( state, std::to_string( modifier.amount ) );
            hash_part( state, modifier.round_up ? "round_up" : "exact" );
            hash_part( state, modifier.per_thickness ? "thickness" : "no_thickness" );
            hash_part( state, modifier.per_coverage ? "coverage" : "no_coverage" );
        }
    }
}

} // namespace

void content_transaction::impl::fingerprint_world( std::uint64_t &state ) const
{
    fingerprint_map_and_vehicles( map_extra_collections, vehicle_groups,
                                  vehicle_placements, vehicle_spawns, state );
    fingerprint_faults_and_lights( fault_groups, explosion_lights, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::ammunition_effects, state );
    fingerprint_character_and_travel( addiction_types, character_modifiers,
                                      start_locations, climbing_aids, state );
    fingerprint_weather( weather_generators, weather_types, state );
    fingerprint_events_and_relics( event_transformations, event_statistics,
                                   relic_procgens, state );
    fingerprint_shopkeeper_rules( shopkeeper_rules, state );
    presentation.append_fingerprint( state );
    fingerprint_attack_vectors( attack_vectors, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::magic_type, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::movement_mode, state );
    fingerprint_terrain_and_post_process( terrain_transforms,
                                          post_process_generators, state );
    worldgen.append_fingerprint( state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::metadata, state );
    fingerprint_speed_descriptions( speed_descriptions, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::item_groups, state );
    fingerprint_harvests( harvest_drop_types, harvests, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::behavior, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::effect_type, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::sub_body_part, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::wound_type, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::body_part, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::anatomy, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::monster, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::field_type, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::monster_attack, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::weakpoint_set, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::morale_type, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::disease_type, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::requirements, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::wound_fix, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::recipe_groups, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::definitions, state );
    fingerprint_clothing_mods( clothing_mods, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::recipes, state );
}


std::string content_transaction::fingerprint() const
{
    std::uint64_t state = 1469598103934665603ULL;
    runtime_detail::hash_part( state, pimpl_->owner );
    pimpl_->fingerprint_core( state );
    pimpl_->fingerprint_world( state );
    std::ostringstream result;
    result << std::hex << state;
    return result.str();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
