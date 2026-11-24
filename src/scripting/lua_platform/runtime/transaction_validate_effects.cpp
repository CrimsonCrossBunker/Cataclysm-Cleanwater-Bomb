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

namespace runtime_detail
{

bool validate_transaction_effects( const content_transaction::impl &impl,
                                   const runtime &owner_runtime,
                                   transaction_validation_context &ctx,
                                   std::string &error )
{
    const auto validate_operation = [&ctx]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_definition_operation( operation, exists, id, kind, ctx.check_engine_state );
    };

    std::set<std::string> fault_group_ids;
    for( const fault_group_registration &entry : impl.fault_groups ) {
        const fault_group_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "fault group" );
        if( !fault_group_ids.insert( definition.id ).second || definition.entries.empty() ) {
            throw std::runtime_error( "fault group '" + definition.id +
                                      "' needs a unique id and at least one fault" );
        }
        // Duplicate entries are legal legacy weighted-list semantics:
        // each entry contributes its own weight to the accumulated total.
        for( const auto &[fault, weight] : definition.entries ) {
            if( weight <= 0 ||
                weight > std::numeric_limits<int>::max() ||
                ( ctx.check_engine_state && !is_id_staged( impl.faults,  fault ) &&
                  !fault_id( fault ).is_valid() ) ) {
                throw std::runtime_error( "fault group '" + definition.id +
                                          "' has an unknown or invalidly weighted fault '" +
                                          fault + "'" );
            }
        }
        validate_operation( entry.operation, fault_group_id( definition.id ).is_valid(),
                            definition.id, "fault group" );
    }

    std::set<std::string> explosion_light_ids;
    for( const explosion_light_registration &entry : impl.explosion_lights ) {
        const explosion_light_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "explosion light" );
        const auto finite_non_negative = []( const double value ) {
            return std::isfinite( value ) && value >= 0.0 &&
                   value <= std::numeric_limits<float>::max();
        };
        if( !explosion_light_ids.insert( definition.id ).second ||
            definition.stops.empty() || !platform_vfx_easing( definition.easing ) ||
            !finite_non_negative( definition.wave_travel ) ||
            !finite_non_negative( definition.wave_gap ) ||
            !finite_non_negative( definition.rise ) ||
            !finite_non_negative( definition.fade ) ||
            !finite_non_negative( definition.blend ) ||
            !finite_non_negative( definition.spread_jitter ) ||
            !finite_non_negative( definition.color_jitter ) ||
            !finite_non_negative( definition.flicker ) ||
            !finite_non_negative( definition.duration_base_ms ) ||
            !finite_non_negative( definition.duration_per_tile_ms ) ||
            !finite_non_negative( definition.duration_min_ms ) ||
            definition.duration_min_ms <= 0.0 ||
            !finite_non_negative( definition.duration_max_ms ) ||
            definition.duration_max_ms < definition.duration_min_ms ||
            !finite_non_negative( definition.screen_shake_magnitude ) ||
            !finite_non_negative( definition.screen_shake_duration_ms ) ||
            !finite_non_negative( definition.shockwave_strength ) ||
            !std::isfinite( definition.shockwave_speed ) ||
            definition.shockwave_speed <= 0.0 ||
            definition.shockwave_speed > std::numeric_limits<float>::max() ||
            !finite_non_negative( definition.shockwave_thickness ) ) {
            throw std::runtime_error( "explosion light '" + definition.id +
                                      "' has invalid stops, timing, easing, shake, or shockwave values" );
        }
        validate_operation( entry.operation,
                            explosion_light_str_id( definition.id ).is_valid(),
                            definition.id, "explosion light" );
    }


    std::set<std::string> addiction_type_ids;
    for( const addiction_type_registration &entry : impl.addiction_types ) {
        const addiction_type_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "addiction type" );
        if( !addiction_type_ids.insert( definition.id ).second ||
            definition.name.empty() || definition.type_name.empty() ||
            definition.description.empty() || definition.tick_handler.empty() ||
            ( ctx.check_engine_state && !definition.craving_morale.empty() &&
              !impl.creatures.defines_morale_type( definition.craving_morale ) &&
              !morale_type( definition.craving_morale ).is_valid() ) ) {
            throw std::runtime_error( "addiction type '" + definition.id +
                                      "' needs unique text, an optional valid craving morale, and a tick policy" );
        }
        if( owner_runtime.handlers.count( definition.tick_handler ) == 0 ) {
            throw std::runtime_error( "addiction type '" + definition.id +
                                      "' references missing tick handler '" +
                                      definition.tick_handler + "'" );
        }
        for( const std::string &eff : definition.satisfying_effects ) {
            if( eff.empty() ||
                ( ctx.check_engine_state && !impl.creatures.defines_effect_type( eff ) &&
                  !efftype_id( eff ).is_valid() ) ) {
                throw std::runtime_error( "addiction type '" + definition.id +
                                          "' references invalid satisfying effect '" + eff + "'" );
            }
        }
        validate_operation( entry.operation, addiction_id( definition.id ).is_valid(),
                            definition.id, "addiction type" );
    }

    std::set<std::string> character_modifier_ids;
    for( const character_modifier_registration &entry : impl.character_modifiers ) {
        const character_modifier_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "character modifier" );
        if( !character_modifier_ids.insert( definition.id ).second ||
            definition.description.empty() ||
            ( definition.operation != "add" && definition.operation != "multiply" &&
              definition.operation != "none" ) ||
            definition.evaluator_handler.empty() ) {
            throw std::runtime_error( "character modifier '" + definition.id +
                                      "' needs a unique id, description, operation, and evaluator" );
        }
        if( owner_runtime.handlers.count( definition.evaluator_handler ) == 0 ) {
            throw std::runtime_error( "character modifier '" + definition.id +
                                      "' references missing evaluator '" +
                                      definition.evaluator_handler + "'" );
        }
        validate_operation( entry.operation,
                            character_modifier_id( definition.id ).is_valid(),
                            definition.id, "character modifier" );
    }

    for( const start_location_registration &entry : impl.start_locations ) {
        const start_location_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "start location" );
        const auto native_bound = []( const std::int64_t value ) {
            return value >= std::numeric_limits<int>::min() &&
                   value <= std::numeric_limits<int>::max();
        };
        if( !ctx.start_location_ids.insert( definition.id ).second ||
            definition.name.empty() ||
            // Legacy allows an empty target set (matches everything via
            // other constraints) and any [min, max] interval pair
            // verbatim (sloc_road uses [10, -1] for "no upper bound").
            !native_bound( definition.city_size_min ) ||
            !native_bound( definition.city_size_max ) ||
            definition.city_size_min < 0 ||
            !native_bound( definition.city_distance_min ) ||
            !native_bound( definition.city_distance_max ) ||
            definition.city_distance_min < 0 ||
            !native_bound( definition.z_min ) || !native_bound( definition.z_max ) ||
            definition.z_min < -OVERMAP_DEPTH || definition.z_max > OVERMAP_HEIGHT ) {
            throw std::runtime_error( "start location '" + definition.id +
                                      "' has invalid text, targets, or placement bounds" );
        }
        std::set<std::string> target_keys;
        for( const start_location_target_definition_data &target : definition.targets ) {
            const std::optional<ot_match_type> match = platform_ot_match_type( target.match );
            std::string key = target.terrain + "\x1f" + target.match;
            for( const auto &[parameter, value] : target.parameters ) {
                key += "\x1f" + parameter + "=" + value;
                if( parameter.empty() || value.empty() || parameter.size() > 128 ||
                    value.size() > 512 ) {
                    throw std::runtime_error( "start location '" + definition.id +
                                              "' has an invalid mapgen parameter" );
                }
            }
            if( target.terrain.empty() || !match || target.parameters.size() > 64 ||
                !target_keys.insert( key ).second ||
                ( ctx.check_engine_state && *match == ot_match_type::exact &&
                  !impl.world.defines_overmap_terrain_exact( target.terrain ) &&
                  !oter_str_id( target.terrain ).is_valid() ) ||
                ( ctx.check_engine_state && *match == ot_match_type::type &&
                  !impl.world.defines_overmap_terrain_type( target.terrain ) &&
                  !oter_type_str_id( target.terrain ).is_valid() &&
                  !detail::overmap_terrain_type_is_pending( target.terrain ) ) ) {
                throw std::runtime_error( "start location '" + definition.id +
                                          "' has an invalid or duplicate terrain selector" );
            }
        }
        validate_operation( entry.operation, start_location_id( definition.id ).is_valid(),
                            definition.id, "start location" );
    }

    std::set<std::string> climbing_aid_ids;
    for( const climbing_aid_registration &entry : impl.climbing_aids ) {
        const climbing_aid_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "climbing aid" );
        const auto native_non_negative = []( const std::int64_t value ) {
            return value >= 0 && value <= std::numeric_limits<int>::max();
        };
        const bool deploys = !definition.deploy_furniture.empty();
        const std::optional<climbing_aid::category> category =
            platform_climbing_category( definition.category );
        if( !climbing_aid_ids.insert( definition.id ).second || !category ||
            definition.slip_chance_modifier < std::numeric_limits<int>::min() ||
            definition.slip_chance_modifier > std::numeric_limits<int>::max() ||
            ( *category != climbing_aid::category::special && definition.flag.empty() ) ||
            !native_non_negative( definition.uses ) ||
            !native_non_negative( definition.range ) ||
            definition.max_height < -1 ||
            definition.max_height > std::numeric_limits<int>::max() ||
            !native_non_negative( definition.easy_climb_back_up ) ||
            ( definition.max_height >= 0 &&
              ( definition.menu_text.empty() || definition.confirm_text.empty() ) ) ||
            definition.hotkey.size() > 1 ||
            !native_non_negative( definition.pain ) ||
            !native_non_negative( definition.damage ) ||
            !native_non_negative( definition.kilocalories ) ||
            !native_non_negative( definition.thirst ) ||
            ( deploys && ( definition.unavailable_text.empty() ||
                           definition.hotkey.size() != 1 ) ) ||
            ( ctx.check_engine_state && deploys &&
              !is_id_staged( impl.furniture,  definition.deploy_furniture ) &&
              !furn_str_id( definition.deploy_furniture ).is_valid() ) ) {
            throw std::runtime_error( "climbing aid '" + definition.id +
                                      "' has invalid availability, descent, cost, or deployment data" );
        }
        validate_operation( entry.operation, climbing_aid_id( definition.id ).is_valid(),
                            definition.id, "climbing aid" );
    }

    std::set<std::string> weather_type_ids;
    for( const weather_type_registration &entry : impl.weather_types ) {
        require_valid_definition_id( entry.definition->id, "weather type" );
        if( !weather_type_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "weather type '" + entry.definition->id +
                                      "' is registered more than once" );
        }
    }
    for( const weather_type_registration &entry : impl.weather_types ) {
        const weather_type_definition_data &definition = *entry.definition;
        const auto native_int = []( const std::int64_t value ) {
            return value >= std::numeric_limits<int>::min() &&
                   value <= std::numeric_limits<int>::max();
        };
        const auto finite_float = []( const double value ) {
            return std::isfinite( value ) &&
                   std::abs( value ) <= std::numeric_limits<float>::max();
        };
        const auto single_codepoint = []( const std::string & symbol ) {
            if( symbol.empty() ) {
                return false;
            }
            const std::uint32_t codepoint = UTF8_getch( symbol );
            return codepoint != UNKNOWN_UNICODE && utf32_to_utf8( codepoint ) == symbol;
        };
        if( definition.name.empty() ||
            color_from_string( definition.color, report_color_error::no ) == c_unset ||
            color_from_string( definition.map_color, report_color_error::no ) == c_unset ||
            !single_codepoint( definition.symbol ) ||
            !single_codepoint( definition.sun_symbol ) ||
            !native_int( definition.ranged_penalty ) ||
            !finite_float( definition.sight_penalty ) || definition.sight_penalty < 0.0 ||
            !native_int( definition.light_modifier ) ||
            !finite_float( definition.temperature_delta_kelvin ) ||
            !finite_float( definition.light_multiplier ) ||
            definition.light_multiplier < 0.0 ||
            !finite_float( definition.sun_multiplier ) ||
            definition.sun_multiplier < 0.0 ||
            !std::isfinite( definition.tint_strength ) || definition.tint_strength < 0.0 ||
            definition.tint_strength > 1.0 ||
            std::any_of( definition.tint_color.begin(), definition.tint_color.end(),
        []( const std::int64_t value ) {
        return value < 0 || value > 255;
    } ) ||
    !native_int( definition.sound_attenuation ) ||
    !platform_precipitation( definition.precipitation ) ||
    !platform_weather_sound_category( definition.sound_category ) ||
    !native_int( definition.priority ) ||
    definition.minimum_duration_turns <= 0 ||
    definition.minimum_duration_turns > std::numeric_limits<int>::max() ||
    definition.maximum_duration_turns < definition.minimum_duration_turns ||
    definition.maximum_duration_turns > std::numeric_limits<int>::max() ||
    ( definition.has_animation &&
      ( !finite_float( definition.animation_factor ) ||
        definition.animation_factor < 0.0 ||
        color_from_string( definition.animation_color,
                           report_color_error::no ) == c_unset ||
        !single_codepoint( definition.animation_symbol ) ) ) ) {
            throw std::runtime_error( "weather type '" + definition.id +
                                      "' has invalid presentation, physics, timing, or condition data" );
        }
        if( !definition.condition_handler.empty() &&
            owner_runtime.handlers.count( definition.condition_handler ) == 0 ) {
            throw std::runtime_error( "weather type '" + definition.id +
                                      "' references missing condition handler '" +
                                      definition.condition_handler + "'" );
        }
        for( const std::string *handler : {
                 &definition.debug_enter_handler,
                 &definition.debug_leave_handler
             } ) {
            if( !handler->empty() && owner_runtime.handlers.count( *handler ) == 0 ) {
                throw std::runtime_error( "weather type '" + definition.id +
                                          "' references missing debug action handler '" + *handler + "'" );
            }
        }
        std::set<std::string> required;
        for( const std::string &weather : definition.required_weathers ) {
            if( weather.empty() || !required.insert( weather ).second ||
                ( ctx.check_engine_state && weather_type_ids.count( weather ) == 0 &&
                  !weather_type_id( weather ).is_valid() ) ) {
                throw std::runtime_error( "weather type '" + definition.id +
                                          "' has an unknown or duplicate prerequisite" );
            }
        }
        for( const weather_passive_effect_definition_data &effect : definition.passive_effects ) {
            const auto chance = []( const std::int64_t value ) {
                return value >= 0 && value <= 100;
            };
            if( effect.effect.empty() || effect.minimum_duration_turns <= 0 ||
                effect.minimum_duration_turns > std::numeric_limits<int>::max() ||
                effect.maximum_duration_turns < effect.minimum_duration_turns ||
                effect.maximum_duration_turns > std::numeric_limits<int>::max() ||
                effect.intensity <= 0 ||
                effect.intensity > std::numeric_limits<int>::max() ||
                !chance( effect.chance_in_vehicle ) ||
                !chance( effect.chance_inside_vehicle ) ||
                !chance( effect.chance_outside_vehicle ) ||
                ( ctx.check_engine_state &&
                  !impl.creatures.defines_effect_type( effect.effect ) &&
                  !efftype_id( effect.effect ).is_valid() ) ||
                ( ctx.check_engine_state && !effect.body_part.empty() &&
                  !impl.creatures.defines_body_part( effect.body_part ) &&
                  !bodypart_str_id( effect.body_part ).is_valid() ) ) {
                throw std::runtime_error( "weather type '" + definition.id +
                                          "' has an invalid passive character effect" );
            }
        }
        validate_operation( entry.operation, weather_type_id( definition.id ).is_valid(),
                            definition.id, "weather type" );
    }

    std::set<std::string> event_transformation_ids;
    for( const event_transformation_registration &entry : impl.event_transformations ) {
        require_valid_definition_id( entry.definition->id, "event transformation" );
        if( !event_transformation_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "event transformation '" + entry.definition->id +
                                      "' is registered more than once" );
        }
    }
    std::set<std::string> event_statistic_ids;
    for( const event_statistic_registration &entry : impl.event_statistics ) {
        require_valid_definition_id( entry.definition->id, "event statistic" );
        if( !event_statistic_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "event statistic '" + entry.definition->id +
                                      "' is registered more than once" );
        }
    }
    const auto validate_event_source =
        [&]( const detail::event_source_native_definition & source,
    const std::string & owner ) {
        require_valid_definition_id( source.id, "event source" );
        if( source.kind == "event_type" ) {
            if( !io::enum_is_valid<event_type>( source.id ) ) {
                throw std::runtime_error( owner + " references unknown event type '" +
                                          source.id + "'" );
            }
            return;
        }
        if( source.kind != "event_transformation" ||
            ( ctx.check_engine_state && event_transformation_ids.count( source.id ) == 0 &&
              !string_id<event_transformation>( source.id ).is_valid() ) ) {
            throw std::runtime_error( owner + " references unknown event transformation '" +
                                      source.id + "'" );
        }
    };

    for( const event_transformation_registration &entry : impl.event_transformations ) {
        const event_transformation_definition_data &definition = *entry.definition;
        const std::string owner = "event transformation '" + definition.id + "'";
        validate_event_source( definition.source, owner );
        if( definition.new_fields.empty() && definition.constraints.empty() &&
            definition.drop_fields.empty() ) {
            throw std::runtime_error( owner + " cannot be a no-op" );
        }
        if( definition.new_fields.size() > 128 || definition.constraints.size() > 256 ||
            definition.drop_fields.size() > 128 ) {
            throw std::runtime_error( owner + " exceeds the Platform field limit" );
        }
        std::set<std::string> output_fields;
        for( const detail::event_new_field_native_definition &field :
             definition.new_fields ) {
            require_valid_definition_id( field.field, "derived event field" );
            require_valid_definition_id( field.input_field, "source event field" );
            if( !output_fields.insert( field.field ).second ||
                event_field_transformations.count( field.transformation ) == 0 ) {
                throw std::runtime_error( owner +
                                          " has a duplicate field or unknown field transformation" );
            }
        }
        std::set<std::string> constrained_fields;
        for( const detail::event_value_constraint_native_definition &constraint :
             definition.constraints ) {
            require_valid_definition_id( constraint.field, "constrained event field" );
            if( !constrained_fields.insert( constraint.field ).second ) {
                throw std::runtime_error( owner +
                                          " constrains the same field more than once" );
            }
            if( constraint.kind == "equals_statistic" ) {
                require_valid_definition_id( constraint.statistic, "event statistic reference" );
                if( !constraint.values.empty() || !constraint.value_type.empty() ||
                    ( ctx.check_engine_state &&
                      event_statistic_ids.count( constraint.statistic ) == 0 &&
                      !event_statistic_id( constraint.statistic ).is_valid() ) ) {
                    throw std::runtime_error( owner +
                                              " has an invalid statistic constraint" );
                }
                continue;
            }
            const bool equality = constraint.kind == "equals" ||
                                  constraint.kind == "equals_any";
            const bool ordered = constraint.kind == "lt" || constraint.kind == "lteq" ||
                                 constraint.kind == "gteq" || constraint.kind == "gt";
            if( ( !equality && !ordered ) || constraint.values.empty() ||
                constraint.values.size() > 256 ||
                ( constraint.kind == "equals" && constraint.values.size() != 1 ) ||
                ( ordered && ( constraint.values.size() != 1 ||
                               constraint.value_type != "int" ) ) ||
                ( equality && !io::enum_is_valid<cata_variant_type>(
                      constraint.value_type ) ) ) {
                throw std::runtime_error( owner + " has an invalid value constraint" );
            }
            for( const std::string &value : constraint.values ) {
                if( value.size() > 4096 || value.find( '\0' ) != std::string::npos ) {
                    throw std::runtime_error( owner +
                                              " has an oversized constraint value" );
                }
            }
        }
        std::set<std::string> dropped_fields;
        for( const std::string &field : definition.drop_fields ) {
            require_valid_definition_id( field, "dropped event field" );
            if( !dropped_fields.insert( field ).second ) {
                throw std::runtime_error( owner + " drops the same field more than once" );
            }
        }
        validate_operation(
            entry.operation,
            string_id<event_transformation>( definition.id ).is_valid(),
            definition.id, "event transformation" );
    }

    static const std::set<std::string> event_statistic_types = {
        "count", "total", "minimum", "maximum", "unique_value",
        "first_value", "last_value"
    };
    for( const event_statistic_registration &entry : impl.event_statistics ) {
        const event_statistic_definition_data &definition = *entry.definition;
        const std::string owner = "event statistic '" + definition.id + "'";
        validate_event_source( definition.source, owner );
        const bool count = definition.statistic_type == "count";
        if( event_statistic_types.count( definition.statistic_type ) == 0 ||
            ( count && !definition.field.empty() ) ||
            ( !count && definition.field.empty() ) ||
            definition.field.size() > 256 || definition.description.size() > 4096 ||
            definition.description_plural.size() > 4096 ) {
            throw std::runtime_error( owner + " has invalid summary or description data" );
        }
        validate_operation( entry.operation,
                            event_statistic_id( definition.id ).is_valid(),
                            definition.id, "event statistic" );
    }

    std::set<std::string> relic_procgen_ids;
    for( const relic_procgen_registration &entry : impl.relic_procgens ) {
        const relic_procgen_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "relic procgen" );
        if( !relic_procgen_ids.insert( definition.id ).second ||
            definition.type_weights.empty() || definition.item_weights.empty() ) {
            throw std::runtime_error( "relic procgen '" + definition.id +
                                      "' requires unique id, type weights, and items" );
        }
        const auto native_int = []( const std::int64_t value ) {
            return value >= std::numeric_limits<int>::min() &&
                   value <= std::numeric_limits<int>::max();
        };
        const auto positive_weight = [&native_int]( const std::int64_t value ) {
            return native_int( value ) && value > 0;
        };
        const auto native_float = []( const double value ) {
            return std::isfinite( value ) &&
                   std::abs( value ) <= std::numeric_limits<float>::max();
        };
        for( const relic_procgen_passive_definition_data &value :
             definition.passive_values ) {
            if( ( value.kind != "passive_enchantment_add" &&
                  value.kind != "passive_enchantment_mult" ) ||
                !io::enum_is_valid<enchant_vals::mod>( value.type ) ||
                !positive_weight( value.weight ) ||
                !native_int( value.power_per_increment ) ||
                value.power_per_increment == 0 || !native_float( value.increment ) ||
                value.increment == 0.0 || !native_float( value.minimum ) ||
                !native_float( value.maximum ) ||
                !io::enum_is_valid<enchantment::has>( value.has ) ) {
                throw std::runtime_error( "relic procgen '" + definition.id +
                                          "' has an invalid passive value" );
            }
        }
        for( const relic_procgen_active_definition_data &value :
             definition.active_values ) {
            require_valid_definition_id( value.spell, "relic procgen spell" );
            if( ( value.kind != "active_enchantment" && value.kind != "hit_you" &&
                  value.kind != "hit_me" ) || !positive_weight( value.weight ) ||
                !native_int( value.base_power ) ||
                !native_int( value.power_per_increment ) ||
                !native_int( value.increment ) || value.increment == 0 ||
                !native_int( value.minimum_level ) || !native_int( value.maximum_level ) ||
                value.minimum_level > value.maximum_level ||
                !io::enum_is_valid<enchantment::has>( value.has ) ||
                ( ctx.check_engine_state && !impl.character.defines_spell( value.spell ) &&
                  !spell_id( value.spell ).is_valid() ) ) {
                throw std::runtime_error( "relic procgen '" + definition.id +
                                          "' has an invalid active spell value" );
            }
        }
        for( const auto &[kind, weight] : definition.type_weights ) {
            if( !io::enum_is_valid<relic_procgen_data::type>( kind ) ||
                !positive_weight( weight ) ) {
                throw std::runtime_error( "relic procgen '" + definition.id +
                                          "' has an invalid type weight" );
            }
        }
        for( const auto &[item_id, weight] : definition.item_weights ) {
            require_valid_definition_id( item_id, "relic procgen item" );
            if( !positive_weight( weight ) ||
                ( ctx.check_engine_state && ctx.staged_items.items.count( item_id ) == 0 &&
                  !item::type_is_defined( itype_id( item_id ) ) ) ) {
                throw std::runtime_error( "relic procgen '" + definition.id +
                                          "' has an invalid item weight" );
            }
        }
        for( const relic_procgen_charge_definition_data &value : definition.charges ) {
            if( !positive_weight( value.weight ) ||
                !native_int( value.initial_minimum ) ||
                !native_int( value.initial_maximum ) ||
                value.initial_minimum > value.initial_maximum ||
                !native_int( value.use_minimum ) || !native_int( value.use_maximum ) ||
                value.use_minimum > value.use_maximum ||
                !native_int( value.maximum_minimum ) ||
                !native_int( value.maximum_maximum ) ||
                value.maximum_minimum > value.maximum_maximum ||
                !native_int( value.time_minimum_turns ) ||
                !native_int( value.time_maximum_turns ) ||
                value.time_minimum_turns < 0 ||
                value.time_minimum_turns > value.time_maximum_turns ||
                !native_int( value.power ) ||
                !io::enum_is_valid<relic_recharge_type>( value.recharge_type ) ) {
                throw std::runtime_error( "relic procgen '" + definition.id +
                                          "' has an invalid charge template" );
            }
        }
        validate_operation( entry.operation,
                            relic_procgen_id( definition.id ).is_valid(),
                            definition.id, "relic procgen" );
    }

    const std::set<std::string> presentation_field_type_ids =
        impl.creatures.staged_field_type_ids();
    std::set<std::string> presentation_ascii_art_ids;
    for( const ascii_art_registration &entry : impl.ascii_arts ) {
        presentation_ascii_art_ids.insert( entry.definition->id );
    }
    if( !impl.presentation.validate(
            owner_runtime, ctx.check_engine_state, event_statistic_ids,
            presentation_field_type_ids, presentation_ascii_art_ids, error ) ) {
        return false;
    }

    return true;
}

} // namespace runtime_detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
