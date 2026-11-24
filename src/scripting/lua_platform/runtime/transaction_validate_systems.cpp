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

bool validate_transaction_systems( const content_transaction::impl &impl,
                                   const runtime &owner_runtime,
                                   transaction_validation_context &ctx,
                                   std::string &error )
{
    const auto validate_operation = [&ctx]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_definition_operation( operation, exists, id, kind, ctx.check_engine_state );
    };

    static_cast<void>( owner_runtime );
    static_cast<void>( error );
    std::set<std::string> attack_vector_ids;
    for( const attack_vector_registration &entry : impl.attack_vectors ) {
        const attack_vector_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "attack vector" );
        if( !attack_vector_ids.insert( definition.id ).second ||
            definition.encumbrance_limit < 0 ||
            definition.encumbrance_limit > std::numeric_limits<int>::max() ||
            definition.health_percent_limit < 0 ||
            definition.health_percent_limit > 100 ||
            ( !definition.weapon && definition.limbs.empty() ) ) {
            throw std::runtime_error( "attack vector '" + definition.id +
                                      "' has invalid limits, anatomy, or a duplicate registration" );
        }
        std::set<std::string> limbs;
        for( const std::string &limb : definition.limbs ) {
            if( limb.empty() || !limbs.insert( limb ).second ||
                ( ctx.check_engine_state &&
                  !impl.creatures.defines_body_part( limb ) &&
                  !bodypart_str_id( limb ).is_valid() ) ) {
                throw std::runtime_error( "attack vector '" + definition.id +
                                          "' references an invalid or duplicate limb '" +
                                          limb + "'" );
            }
        }
        std::set<std::string> contacts;
        for( const std::string &contact : definition.contacts ) {
            if( contact.empty() || !contacts.insert( contact ).second ||
                ( ctx.check_engine_state &&
                  !impl.creatures.defines_sub_body_part( contact ) &&
                  !sub_bodypart_str_id( contact ).is_valid() ) ) {
                throw std::runtime_error( "attack vector '" + definition.id +
                                          "' references an invalid or duplicate contact '" +
                                          contact + "'" );
            }
        }
        for( const auto &[kind, count] : definition.limb_requirements ) {
            if( !io::enum_is_valid<bp_type>( kind ) || count <= 0 ||
                count > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "attack vector '" + definition.id +
                                          "' has an invalid limb requirement" );
            }
        }
        for( const std::string &flag : definition.required_flags ) {
            if( definition.forbidden_flags.count( flag ) != 0 ) {
                throw std::runtime_error( "attack vector '" + definition.id +
                                          "' both requires and forbids flag '" + flag + "'" );
            }
        }
        if( ctx.check_engine_state ) {
            const auto validate_flag = [&ctx, &definition](
            const std::string & flag ) {
                if( ctx.staged_items.json_flags.count( flag ) == 0 && !flag_id( flag ).is_valid() ) {
                    throw std::runtime_error( "attack vector '" + definition.id +
                                              "' references unknown limb flag '" + flag + "'" );
                }
            };
            for( const std::string &flag : definition.required_flags ) {
                validate_flag( flag );
            }
            for( const std::string &flag : definition.forbidden_flags ) {
                validate_flag( flag );
            }
        }
        validate_operation( entry.operation, attack_vector_id( definition.id ).is_valid(),
                            definition.id, "attack vector" );
    }

    for( const trap_registration &entry : impl.traps ) {
        const trap_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "trap" );
        if( definition.color.empty() ||
            definition.symbol.empty() || definition.action.empty() ||
            !ctx.trap_ids.insert( definition.id ).second ||
            definition.visibility < std::numeric_limits<int>::min() ||
            definition.visibility > std::numeric_limits<int>::max() ||
            definition.avoidance < 0 ||
            definition.difficulty < 0 || definition.difficulty > 99 ||
            definition.trap_radius < 0 ||
            definition.funnel_radius < 0 ||
            definition.comfort < 0 ||
            definition.trigger_weight_grams < 0 ||
            definition.sound_threshold_min < 0 ||
            definition.sound_threshold_max < definition.sound_threshold_min ) {
            throw std::runtime_error( "trap '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        if( !definition.spell.empty() && definition.action != "spell" ) {
            throw std::runtime_error( "trap '" + definition.id +
                                      "' requires the spell action to specify a spell" );
        }
        if( definition.action == "spell" && definition.trigger_handler.empty() &&
            definition.spell.empty() ) {
            throw std::runtime_error( "trap '" + definition.id + "' needs a spell to cast" );
        }
        for( const auto &[item, quantity, charges] : definition.drops ) {
            if( item.empty() || quantity <= 0 || charges <= 0 ||
                ( ctx.check_engine_state && ctx.staged_items.items.count( item ) == 0 &&
                  !itype_id( item ).is_valid() ) ) {
                throw std::runtime_error( "trap '" + definition.id +
                                          "' references an invalid drop item" );
            }
        }
        if( !definition.trigger_handler.empty() &&
            owner_runtime.handlers.count( definition.trigger_handler ) == 0 ) {
            throw std::runtime_error( "trap '" + definition.id +
                                      "' references missing trigger handler '" +
                                      definition.trigger_handler + "'" );
        }
        validate_operation( entry.operation, trap_str_id( definition.id ).is_valid(),
                            definition.id, "trap" );
    }

    std::set<std::string> construction_ids;
    for( const construction_registration &entry : impl.constructions ) {
        const construction_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "construction" );
        if( definition.group.empty() || definition.category.empty() ||
            !construction_ids.insert( definition.id ).second ||
            definition.time_moves < 0 ||
            definition.time_moves > std::numeric_limits<int>::max() ||
            !std::isfinite( definition.activity_level ) ||
            definition.activity_level < 0.0 ) {
            throw std::runtime_error( "construction '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        for( const auto &[skill, level] : definition.required_skills ) {
            if( skill.empty() || level < 0 || level > std::numeric_limits<int>::max() ||
                ( ctx.check_engine_state && ctx.staged_items.skills.count( skill ) == 0 &&
                  !skill_id( skill ).is_valid() ) ) {
                throw std::runtime_error( "construction '" + definition.id +
                                          "' references an invalid skill requirement" );
            }
        }
        for( const auto &[requirement, multiplier] : definition.reqs_using ) {
            if( requirement.empty() || multiplier <= 0 ||
                multiplier > std::numeric_limits<int>::max() ||
                ( ctx.check_engine_state && ctx.staged_items.requirements.count( requirement ) == 0 &&
                  !requirement_id( requirement ).is_valid() ) ) {
                throw std::runtime_error( "construction '" + definition.id +
                                          "' references an invalid requirement" );
            }
        }
        if( ctx.check_engine_state && !definition.byproducts.empty() &&
            ctx.staged_items.item_groups.count( definition.byproducts ) == 0 &&
            !item_group::group_is_defined( item_group_id( definition.byproducts ) ) ) {
            throw std::runtime_error( "construction '" + definition.id +
                                      "' references unknown byproduct item group '" +
                                      definition.byproducts + "'" );
        }
        validate_operation( entry.operation,
                            construction_str_id( definition.id ).is_valid(),
                            definition.id, "construction" );
    }

    const auto valid_tile_drops = [&ctx]( const std::string & id ) {
        return !id.empty() && ( !ctx.check_engine_state || id == "EMPTY_GROUP" ||
                                ctx.staged_items.item_groups.count( id ) != 0 ||
                                item_group::group_is_defined( item_group_id( id ) ) );
    };
    for( const furniture_registration &entry : impl.furniture ) {
        const furniture_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "furniture" );
        if( definition.name.empty() || definition.color.empty() ||
            definition.symbol.empty() ||
            !ctx.furniture_ids.insert( definition.id ).second ||
            // Native furniture uses negative movement cost for impassable tiles.
            definition.movecost < std::numeric_limits<int>::min() ||
            definition.movecost > std::numeric_limits<int>::max() ||
            definition.coverage < std::numeric_limits<int>::min() ||
            definition.coverage > std::numeric_limits<int>::max() ||
            definition.light_emitted < 0 ||
            ( definition.max_volume_ml &&
              ( *definition.max_volume_ml < 0 ||
                *definition.max_volume_ml > std::numeric_limits<int>::max() ) ) ||
            definition.mass_grams < 0 ||
            definition.keg_capacity_ml < 0 ) {
            throw std::runtime_error( "furniture '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        if( ctx.check_engine_state ) {
            for( const std::string &target : {
                     definition.open, definition.close, definition.lockpick_result
                 } ) {
                if( !target.empty() && !is_id_staged( impl.furniture,  target ) &&
                    !furn_str_id( target ).is_valid() ) {
                    throw std::runtime_error( "furniture '" + definition.id +
                                              "' references an invalid furniture id '" +
                                              target + "'" );
                }
            }
            if( !definition.crafting_pseudo_item.empty() &&
                ctx.staged_items.items.count( definition.crafting_pseudo_item ) == 0 &&
                !itype_id( definition.crafting_pseudo_item ).is_valid() ) {
                throw std::runtime_error( "furniture '" + definition.id +
                                          "' references an invalid pseudo item" );
            }
            if( !definition.deployed_item.empty() &&
                ctx.staged_items.items.count( definition.deployed_item ) == 0 &&
                !itype_id( definition.deployed_item ).is_valid() ) {
                throw std::runtime_error( "furniture '" + definition.id +
                                          "' references an invalid deployed item" );
            }
        }
        if( ( definition.bash && !valid_tile_drops( definition.bash->drops ) ) ||
            ( definition.deconstruct_drops && !valid_tile_drops( *definition.deconstruct_drops ) ) ) {
            throw std::runtime_error( "furniture '" + definition.id + "' references unknown drops" );
        }
        if( ctx.check_engine_state && definition.bash && !definition.bash->result.empty() &&
            !furn_str_id( definition.bash->result ).is_valid() &&
            std::none_of( impl.furniture.begin(), impl.furniture.end(),
        [&definition]( const furniture_registration & candidate ) {
        return candidate.definition->id == definition.bash->result;
    } ) ) {
            throw std::runtime_error( "furniture '" + definition.id + "' references an invalid bash result" );
        }
        if( !definition.builtin_examine.empty() &&
            !find_iexamine_functions( definition.builtin_examine ) ) {
            throw std::runtime_error( "furniture '" + definition.id +
                                      "' references unknown built-in examine action '" +
                                      definition.builtin_examine + "'" );
        }
        if( !definition.examine_handler.empty() &&
            owner_runtime.handlers.count( definition.examine_handler ) == 0 ) {
            throw std::runtime_error( "furniture '" + definition.id +
                                      "' references missing examine handler '" +
                                      definition.examine_handler + "'" );
        }
        validate_operation( entry.operation, furn_str_id( definition.id ).is_valid(),
                            definition.id, "furniture" );
    }

    const auto terrain_is_staged = [&impl]( const std::string & id ) {
        return std::any_of( impl.terrain.begin(), impl.terrain.end(),
        [&id]( const terrain_registration & candidate ) {
            return candidate.definition->id == id;
        } );
    };
    for( const terrain_registration &entry : impl.terrain ) {
        const terrain_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "terrain" );
        const auto in_native_range = []( const std::optional<std::int64_t> &value,
        const int minimum ) {
            return !value || ( *value >= minimum && *value <= std::numeric_limits<int>::max() );
        };
        if( ( definition.copy_from.empty() &&
              ( definition.name.empty() || definition.color.empty() || definition.symbol.empty() ) ) ||
            definition.symbol.size() > 1 || !ctx.terrain_ids.insert( definition.id ).second ||
            !in_native_range( definition.movecost, 0 ) ||
            !in_native_range( definition.light_emitted, 0 ) ||
            !in_native_range( definition.comfort, 0 ) ||
            !in_native_range( definition.heat_radiation, 0 ) ||
            !in_native_range( definition.coverage, std::numeric_limits<int>::min() ) ||
            !in_native_range( definition.max_volume_ml, 0 ) ) {
            throw std::runtime_error( "terrain '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        if( definition.bash && ( definition.bash->result.empty() ||
                                 !valid_tile_drops( definition.bash->drops ) ) ) {
            throw std::runtime_error( "terrain '" + definition.id + "' needs a bash result and valid drops" );
        }
        if( ctx.check_engine_state ) {
            for( const std::string &target : {
                     definition.open, definition.close, definition.transforms_into,
                     definition.roof.value_or( "" ), definition.lockpick_result.value_or( "" ),
                     definition.bash ? definition.bash->result : "",
                     definition.bash ? definition.bash->result_from_above : ""
                 } ) {
                if( !target.empty() && !terrain_is_staged( target ) &&
                    !ter_str_id( target ).is_valid() ) {
                    throw std::runtime_error( "terrain '" + definition.id +
                                              "' references an invalid terrain id '" +
                                              target + "'" );
                }
            }
            if( definition.trap && !definition.trap->empty() &&
                ctx.trap_ids.count( *definition.trap ) == 0 &&
                !trap_str_id( *definition.trap ).is_valid() ) {
                throw std::runtime_error( "terrain '" + definition.id +
                                          "' references an invalid trap id '" +
                                          *definition.trap + "'" );
            }
        }
        if( !definition.examine_handler.empty() &&
            owner_runtime.handlers.count( definition.examine_handler ) == 0 ) {
            throw std::runtime_error( "terrain '" + definition.id +
                                      "' references missing examine handler '" +
                                      definition.examine_handler + "'" );
        }
        validate_operation( entry.operation, ter_str_id( definition.id ).is_valid(),
                            definition.id, "terrain" );
    }

    std::set<std::string> gate_ids;
    for( const gate_registration &entry : impl.gates ) {
        const gate_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "gate" );
        // An empty walls list is a deliberate legacy value: it matches
        // any terrain with the WALL flag.
        if( definition.door.empty() || definition.floor.empty() ||
            !gate_ids.insert( definition.id ).second ||
            definition.moves < 0 || definition.bashing_damage < 0 ) {
            throw std::runtime_error( "gate '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        if( ctx.check_engine_state ) {
            for( const std::string &wall : definition.walls ) {
                if( wall.empty() || ( !terrain_is_staged( wall ) &&
                                      !ter_str_id( wall ).is_valid() ) ) {
                    throw std::runtime_error( "gate '" + definition.id +
                                              "' references an invalid wall '" +
                                              wall + "'" );
                }
            }
        }
        validate_operation( entry.operation, gate_id( definition.id ).is_valid(),
                            definition.id, "gate" );
    }

    for( const fault_registration &entry : impl.faults ) {
        const fault_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "fault" );
        // Legacy faults may omit fault_type (empty string default).
        if( definition.name.empty() ||
            !ctx.fault_ids.insert( definition.id ).second ||
            !std::isfinite( definition.price_modifier ) ||
            !std::isfinite( definition.contact_area_mod ) ||
            !std::isfinite( definition.rolling_resistance_mod ) ||
            !std::isfinite( definition.encumbrance_mod_mult ) ) {
            throw std::runtime_error( "fault '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        validate_operation( entry.operation, fault_id( definition.id ).is_valid(),
                            definition.id, "fault" );
    }

    std::set<std::string> fault_fix_ids;
    for( const fault_fix_registration &entry : impl.fault_fixes ) {
        const fault_fix_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "fault fix" );
        if( definition.name.empty() ||
            !fault_fix_ids.insert( definition.id ).second ||
            definition.time_seconds < 0 ) {
            throw std::runtime_error( "fault fix '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        for( const auto &[skill, level] : definition.skills ) {
            if( skill.empty() || level < 0 ||
                ( ctx.check_engine_state && ctx.staged_items.skills.count( skill ) == 0 &&
                  !skill_id( skill ).is_valid() ) ) {
                throw std::runtime_error( "fault fix '" + definition.id +
                                          "' references an invalid skill requirement" );
            }
        }
        validate_operation( entry.operation,
                            fault_fix_id( definition.id ).is_valid(),
                            definition.id, "fault fix" );
    }

    for( const dream_registration &entry : impl.dreams ) {
        const dream_definition_data &definition = *entry.definition;
        if( definition.category.empty() || definition.strength < 0 ||
            definition.messages.empty() ) {
            throw std::runtime_error( "dream has invalid category, strength, or empty messages" );
        }
        // Dream categories are matched against trait categories at
        // runtime; legacy loading does not validate them eagerly and
        // unknown categories simply never trigger.
    }

    std::set<std::string> achievement_ids;
    for( const achievement_registration &entry : impl.achievements ) {
        const achievement_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "achievement" );
        if( definition.name.empty() ||
            !achievement_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "achievement '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_operation( entry.operation,
                            detail::platform_achievement_is_valid( definition.id ),
                            definition.id, "achievement" );
    }

    for( const blacklist_registration &entry : impl.blacklists ) {
        const detail::platform_blacklist_data &definition = *entry.definition;
        if( definition.kind.empty() ||
            ( definition.kind != "item" && definition.kind != "trait" &&
              definition.kind != "monster" && definition.kind != "scenario" &&
              definition.kind != "profession" &&
              definition.kind != "charge_removal" &&
              definition.kind != "temperature_removal" ) ) {
            // An empty entry list is a deliberate legacy value (the core
            // MONSTER_BLACKLIST starts empty) and must stay valid.
            throw std::runtime_error( "blacklist has an invalid kind" );
        }
    }

    for( const weather_generator_registration &entry : impl.weather_generators ) {
        const weather_generator_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "weather generator" );
        const auto finite = []( const std::optional<double> &value ) {
            return !value || std::isfinite( *value );
        };
        const auto native_int = []( const std::optional<std::int64_t> &value ) {
            return !value || ( *value >= std::numeric_limits<int>::min() &&
                               *value <= std::numeric_limits<int>::max() );
        };
        if( !finite( definition.base_temperature ) ||
            !finite( definition.base_humidity ) ||
            !finite( definition.base_pressure ) ||
            !finite( definition.base_wind ) ||
            !native_int( definition.base_wind_distrib_peaks ) ||
            !native_int( definition.base_wind_season_variation ) ||
            !native_int( definition.summer_temp_manual_mod ) ||
            !native_int( definition.spring_temp_manual_mod ) ||
            !native_int( definition.autumn_temp_manual_mod ) ||
            !native_int( definition.winter_temp_manual_mod ) ||
            !native_int( definition.spring_humidity_manual_mod ) ||
            !native_int( definition.summer_humidity_manual_mod ) ||
            !native_int( definition.autumn_humidity_manual_mod ) ||
            !native_int( definition.winter_humidity_manual_mod ) ||
            definition.base_wind_distrib_peaks.value_or( 0 ) < 0 ||
            ( !definition.weather_black_list.empty() && !definition.weather_white_list.empty() ) ) {
            throw std::runtime_error( "weather generator '" + definition.id +
                                      "' has invalid ranges or conflicting weather lists" );
        }
        if( !definition.inherits.empty() && ctx.check_engine_state &&
            ctx.weather_generator_ids.count( definition.inherits ) == 0 &&
            !weather_generator_id( definition.inherits ).is_valid() ) {
            throw std::runtime_error( "weather generator '" + definition.id +
                                      "' inherits an unavailable generator '" + definition.inherits + "'" );
        }
        if( !ctx.weather_generator_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "weather generator '" + definition.id +
                                      "' is registered more than once" );
        }
        validate_operation( entry.operation, weather_generator_id( definition.id ).is_valid(),
                            definition.id, "weather generator" );
    }

    const std::set<std::string> migration_kinds = {
        "bionic", "effect", "field_type", "furniture", "oter",
        "overmap_special", "proficiency", "terrain", "trap",
        "var", "vehicle_part",
    };
    for( const migration_registration &entry : impl.migrations ) {
        const detail::platform_migration_data &definition = *entry.definition;
        if( migration_kinds.count( definition.kind ) == 0 ||
            definition.from_id.empty() ) {
            throw std::runtime_error( "migration has an invalid kind or empty from id" );
        }
    }

    for( const monster_adjustment_registration &entry :
         impl.monster_adjustments ) {
        const monster_adjustment_definition_data &definition =
            *entry.definition;
        if( definition.species.empty() ||
            ( definition.stat.empty() && definition.flag.empty() &&
              definition.special.empty() ) ||
            !std::isfinite( definition.stat_adjust ) ) {
            throw std::runtime_error( "monster adjustment has an invalid profile" );
        }
    }

    std::set<std::string> trait_group_ids;
    for( const trait_group_registration &entry : impl.trait_groups ) {
        const trait_group_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "trait group" );
        if( definition.entries.empty() ||
            !trait_group_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "trait group '" + definition.id +
                                      "' has empty entries or a duplicate registration" );
        }
    }

    std::set<std::string> shopkeeper_ids;
    for( const trait_group_registration &entry : impl.trait_groups ) {
        const trait_group_definition_data &source = *entry.definition;
        impl.trait_group_undo.push_back( source.id );
        detail::insert_platform_trait_group( source.id, source.entries );
    }

    if( !impl.monster_adjustments.empty() ) {
        impl.monster_adjustment_undo =
            detail::platform_monster_adjustment_count();
    }
    for( const monster_adjustment_registration &entry :
         impl.monster_adjustments ) {
        const monster_adjustment_definition_data &source = *entry.definition;
        detail::append_platform_monster_adjustment(
            source.species, source.stat, source.stat_adjust,
            source.flag, source.flag_val, source.special );
    }

    for( const shopkeeper_registration &entry : impl.shopkeeper_rules ) {
        const shopkeeper_blacklist_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "shopkeeper rule" );
        if( !definition.predicate.empty() &&
            ( definition.kind != "whitelist" ||
              owner_runtime.handlers.count( definition.predicate ) == 0 ) ) {
            throw std::runtime_error( "shopkeeper whitelist '" + definition.id +
                                      "' requires a registered predicate handler" );
        }
        if( !shopkeeper_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                      "' has a duplicate registration" );
        }
        if( definition.default_rate < std::numeric_limits<int>::min() ||
            definition.default_rate > std::numeric_limits<int>::max() ||
            definition.junk_threshold_cents < 0 ||
            definition.junk_threshold_cents > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                      "' has an out-of-range consumption rate or junk threshold" );
        }
        for( const shopkeeper_entry_definition_data &rule : definition.entries ) {
            if( rule.rate < std::numeric_limits<int>::min() ||
                rule.rate > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                          "' entry has an out-of-range rate" );
            }
        }
    }

    return true;
}

} // namespace runtime_detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
