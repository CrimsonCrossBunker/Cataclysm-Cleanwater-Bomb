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

void content_transaction::impl::apply_terrain_entries()
{
    auto &terrain_registry = detail::terrain_registry();
    const auto find_terrain_parent = [&terrain_registry]( const std::string & id ) -> const ter_t * {
        const ter_str_id native_id( id );
        return terrain_registry.is_valid( native_id ) ? &terrain_registry.obj( native_id ) :
               terrain_registry.find_abstract( id );
    };
    std::vector<std::size_t> terrain_order;
    std::string terrain_error;
    if( !detail::resolve_platform_inheritance_order( terrain,
    []( const terrain_registration & entry ) {
        return entry.definition->id;
    }, []( const terrain_registration & entry ) {
        return entry.definition->copy_from;
    }, [&find_terrain_parent]( const std::string & id ) {
        return find_terrain_parent( id ) != nullptr;
    }, terrain_order, terrain_error, "terrain" ) ) {
        throw std::runtime_error( terrain_error );
    }
    for( const std::size_t index : terrain_order ) {
        const terrain_definition_data &source = *terrain[index].definition;
        const ter_str_id id( source.id );
        terrain_undo.emplace_back(
            id, id.is_valid() ? std::optional<ter_t>( id.obj() ) : std::nullopt );
        ter_t native;
        if( !source.copy_from.empty() ) {
            native = *find_terrain_parent( source.copy_from );
        } else {
            native.max_volume = default_tile_volume;
            native.oxytorch = cata::make_value<activity_data_ter>();
            native.boltcut = cata::make_value<activity_data_ter>();
            native.hacksaw = cata::make_value<activity_data_ter>();
            native.prying = cata::make_value<activity_data_ter>();
        }
        native.id = id;
        mod_tracker::assign_src( native, owner );
        if( !source.name.empty() ) {
            native.name_ = source.name.native();
        }
        if( source.description ) {
            native.description = source.description->native();
        }
        if( !source.color.empty() ) {
            native.color_.fill( color_from_string( source.color, report_color_error::no ) );
        }
        native.color_grading = source.color_grading;
        if( !source.symbol.empty() ) {
            native.symbol_.fill( static_cast<int>( source.symbol[0] ) );
        }
        native.looks_like = source.looks_like.value_or( source.copy_from );
        native.coverage = static_cast<int>( source.coverage.value_or( native.coverage ) );
        native.movecost = static_cast<int>( source.movecost.value_or( native.movecost ) );
        native.light_emitted = static_cast<int>( source.light_emitted.value_or( native.light_emitted ) );
        native.comfort = static_cast<int>( source.comfort.value_or( native.comfort ) );
        if( source.max_volume_ml ) {
            native.max_volume = units::from_milliliter( static_cast<int>( *source.max_volume_ml ) );
        }
        native.heat_radiation = static_cast<int>( source.heat_radiation.value_or( native.heat_radiation ) );
        native.transparent = source.transparent.value_or( native.transparent );
        for( const std::string &flag : source.flags ) {
            native.set_flag( flag );
        }
        if( source.connect_groups ) {
            native.connect_groups.reset();
            native.set_connect_groups( *source.connect_groups );
        }
        if( source.connects_to ) {
            native.connect_to_groups.reset();
            native.set_connects_to( *source.connects_to );
        }
        if( source.light_color ) {
            native.light_color.r = ( *source.light_color )[0] / 255.0f;
            native.light_color.g = ( *source.light_color )[1] / 255.0f;
            native.light_color.b = ( *source.light_color )[2] / 255.0f;
        }
        if( source.shoot ) {
            native.shoot = cata::make_value<map_shoot_info>( *source.shoot );
        }
        if( source.bash ) {
            native.bash.emplace();
            apply_tile_bash( *native.bash, *source.bash );
            native.bash->ter_set = ter_str_id( source.bash->result );
            native.bash->ter_set_bashed_from_above = ter_str_id( source.bash->result_from_above );
        }
        native.open = source.open.empty() ? ter_str_id::NULL_ID() : ter_str_id( source.open );
        native.close = source.close.empty() ? ter_str_id::NULL_ID() : ter_str_id( source.close );
        native.transforms_into = source.transforms_into.empty() ?
                                 ter_str_id::NULL_ID() : ter_str_id( source.transforms_into );
        if( source.roof ) {
            native.roof = ter_str_id( *source.roof );
        }
        if( source.lockpick_result ) {
            native.lockpick_result = ter_str_id( *source.lockpick_result );
        }
        if( source.trap ) {
            native.trap_id_str = *source.trap;
            native.trap = trap_str_id( *source.trap );
        }
        if( !source.examine_handler.empty() ) {
            native.examine_func.clear();
            native.examine_actor.clear();
            native.examine_actor.emplace_back(
                make_lua_examine_actor(
                    "terrain", source.id, owner,
                    source.examine_handler, source.examine_name ) );
        }
        native.was_loaded = true;
        terrain_registry.restore( native );
    }
    if( !terrain_order.empty() ) {
        terrain_registry.resolve_deferred();
    }
}

void content_transaction::impl::apply_gate_and_fault_entries()
{
    for( const gate_registration &entry : gates ) {
        const gate_id id( entry.definition->id );
        gate_undo.emplace_back(
            id, id.is_valid() ? std::optional<gate_data>( id.obj() ) :
            std::nullopt );
        const gate_definition_data &source = *entry.definition;
        gate_data native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.door = ter_str_id( source.door );
        native.floor = ter_str_id( source.floor );
        for( const std::string &wall : source.walls ) {
            native.walls.emplace_back( wall );
        }
        if( !source.pull_message.empty() ) {
            native.pull_message = no_translation( source.pull_message );
        }
        if( !source.open_message.empty() ) {
            native.open_message = no_translation( source.open_message );
        }
        if( !source.close_message.empty() ) {
            native.close_message = no_translation( source.close_message );
        }
        if( !source.fail_message.empty() ) {
            native.fail_message = no_translation( source.fail_message );
        }
        native.moves = static_cast<int>( source.moves );
        native.bash_dmg = static_cast<int>( source.bashing_damage );
        native.was_loaded = true;
        detail::gate_registry().restore( native );
    }
    if( !gates.empty() ) {
        detail::gate_registry().finalize();
    }

    for( const fault_registration &entry : faults ) {
        const fault_id id( entry.definition->id );
        fault_undo.emplace_back(
            id, id.is_valid() ? std::optional<fault>( id.obj() ) :
            std::nullopt );
        const fault_definition_data &source = *entry.definition;
        fault native;
        native.id = id;
        native.type_ = source.fault_type;
        native.name_ = no_translation( source.name );
        native.description_ = no_translation( source.description );
        if( !source.item_prefix.empty() ) {
            native.item_prefix_ = no_translation( source.item_prefix );
        }
        if( !source.item_suffix.empty() ) {
            native.item_suffix_ = no_translation( source.item_suffix );
        }
        if( !source.message.empty() ) {
            native.message_ = no_translation( source.message );
        }
        native.color_ = source.color;
        native.price_modifier = source.price_modifier;
        native.degradation_mod_ = static_cast<int>( source.degradation_mod );
        native.instant_damage_ = static_cast<int>( source.instant_damage );
        native.contact_area_mod_ = static_cast<float>( source.contact_area_mod );
        native.rolling_resistance_mod_ =
            static_cast<float>( source.rolling_resistance_mod );
        native.vehicle_move_penalty_mod_ =
            static_cast<int>( source.vehicle_move_penalty_mod );
        native.encumbrance_mod_flat_ =
            static_cast<int>( source.encumbrance_mod_flat );
        native.encumbrance_mod_mult_ =
            static_cast<float>( source.encumbrance_mod_mult );
        native.affected_by_degradation_ = source.affected_by_degradation;
        native.flags = source.flags;
        for( const std::string &blocked : source.block_faults ) {
            native.block_faults.insert( fault_id( blocked ) );
        }
        for( const std::string &fix : source.fixes ) {
            native.fixes.insert( fault_fix_id( fix ) );
        }
        // Legacy derives each fault's fix links at fault-fix finalize
        // time (faults_removed reverse-links into the fault), so a
        // replaced fault must re-derive them from the fault-fix registry
        // or the set would silently drop every linked fix.
        for( const fault_fix &fix :
             detail::fault_fix_registry().get_all() ) {
            if( fix.faults_removed.count( id ) != 0 ) {
                native.fixes.insert( fix.id );
            }
        }
        native.was_loaded = true;
        detail::fault_registry().restore( native );
    }
    if( !faults.empty() ) {
        detail::fault_registry().finalize();
    }
}

void content_transaction::impl::apply_fault_fix_dream_achievement_entries()
{
    for( const fault_fix_registration &entry : fault_fixes ) {
        const fault_fix_id id( entry.definition->id );
        fault_fix_undo.emplace_back(
            id, id.is_valid() ? std::optional<fault_fix>( id.obj() ) :
            std::nullopt );
        const fault_fix_definition_data &source = *entry.definition;
        fault_fix native;
        native.id = id;
        native.name = no_translation( source.name );
        if( !source.success_msg.empty() ) {
            native.success_msg = no_translation( source.success_msg );
        }
        native.time = time_duration::from_seconds(
                          static_cast<int>( source.time_seconds ) );
        native.mod_damage = static_cast<int>( source.mod_damage );
        native.mod_degradation = static_cast<int>( source.mod_degradation );
        for( const auto &[skill, level] : source.skills ) {
            native.skills[skill_id( skill )] = static_cast<int>( level );
        }
        for( const std::string &removed : source.faults_removed ) {
            native.faults_removed.insert( fault_id( removed ) );
        }
        for( const std::string &added : source.faults_added ) {
            native.faults_added.insert( fault_id( added ) );
        }
        native.was_loaded = true;
        detail::fault_fix_registry().restore( native );
    }
    if( !fault_fixes.empty() ) {
        // Finalize only the staged fixes: fault_fix::finalize accumulates
        // requirement data, so re-running it over the whole registry
        // would double every legacy fix's requirement set.
        for( const fault_fix_registration &entry : fault_fixes ) {
            for( fault_fix &fix : detail::fault_fix_registry().get_all_mod() ) {
                if( fix.id == fault_fix_id( entry.definition->id ) ) {
                    fix.finalize();
                }
            }
        }
    }

    if( !dreams.empty() ) {
        dream_undo = detail::dream_count();
    }
    for( const dream_registration &entry : dreams ) {
        const dream_definition_data &source = *entry.definition;
        dream native;
        native.category = mutation_category_id( source.category );
        native.strength = static_cast<int>( source.strength );
        for( const std::string &message : source.messages ) {
            native.raw_messages.emplace_back( no_translation( message ) );
        }
        detail::append_dream( native );
    }

    for( const achievement_registration &entry : achievements ) {
        const achievement_id id( entry.definition->id );
        achievement_undo.push_back( id );
        const achievement_definition_data &source = *entry.definition;
        detail::insert_platform_achievement( detail::platform_achievement_data{
            source.id, source.name, source.description,
            source.is_conduct, source.hidden_by
        } );
    }
    if( !achievements.empty() ) {
        detail::finalize_platform_achievements();
    }
}

void content_transaction::impl::apply_blacklist_and_map_extra_entries()
{
    for( const blacklist_registration &entry : blacklists ) {
        const detail::platform_blacklist_data &source = *entry.definition;
        if( source.kind == "item" ) {
            if( !item_blacklist_undo ) {
                item_blacklist_undo =
                    detail::platform_item_blacklist_count();
            }
            detail::insert_platform_item_blacklist( source );
        } else if( source.kind == "monster" ) {
            if( !monster_filter_undo ) {
                monster_filter_undo = detail::capture_platform_monster_filter();
            }
            detail::insert_platform_monster_blacklist( source );
        } else if( source.kind == "scenario" ) {
            if( !scenario_blacklist_undo ) {
                scenario_blacklist_undo = detail::platform_scenario_blacklist_count();
            }
            detail::insert_platform_scenario_blacklist( source, owner,
                    entry.operation == definition_operation::replace );
        } else {
            blacklist_undo.push_back( source );
            if( source.kind == "trait" ) {
                detail::insert_platform_trait_blacklist( source.entries );
            } else if( source.kind == "profession" ) {
                detail::insert_platform_profession_blacklist( source );
            } else {
                detail::insert_platform_savegame_blacklist( source );
            }
        }
    }

    for( const map_extra_registration &entry : map_extras ) {
        const map_extra_id id( entry.definition->id );
        map_extra_undo.emplace_back(
            id, id.is_valid() ? std::optional<map_extra>( id.obj() ) :
            std::nullopt );
        const map_extra_definition_data &source = *entry.definition;
        map_extra native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.name_ = source.name.native();
        native.description_ = source.description.native();
        native.generator_id = source.generator_id;
        native.generator_method = source.generator_method;
        native.visibility = source.visibility;
        native.min_max_zlevel_ = source.z_levels;
        native.symbol = source.symbol.empty() ? NULL_UNICODE : UTF8_getch( source.symbol );
        native.color = source.color.empty()
                       ? c_white
                       : color_from_string( source.color, report_color_error::no );
        for( const std::string &flag : source.flags ) {
            native.flags_.insert( flag );
        }
        native.was_loaded = true;
        detail::map_extra_registry().restore( native );
    }
    if( !map_extras.empty() ) {
        detail::map_extra_registry().finalize();
    }
}

void content_transaction::impl::apply_weather_generator_entries()
{
    for( const weather_generator_registration &entry :
         weather_generators ) {
        const weather_generator_id id( entry.definition->id );
        weather_generator_undo.emplace_back(
            id, id.is_valid() ?
            std::optional<weather_generator>( id.obj() ) : std::nullopt );
        const weather_generator_definition_data &source = *entry.definition;
        weather_generator native = source.inherits.empty() ? weather_generator() :
                                   weather_generator_id( source.inherits ).obj();
        native.id = id;
        const auto assign = []( auto & target, const auto & value ) {
            if( value ) {
                target = static_cast<std::decay_t<decltype( target )>>( *value );
            }
        };
        assign( native.climate_station, source.climate_station );
        assign( native.base_temperature, source.base_temperature );
        assign( native.base_humidity, source.base_humidity );
        assign( native.base_pressure, source.base_pressure );
        assign( native.base_wind, source.base_wind );
        assign( native.base_wind_distrib_peaks, source.base_wind_distrib_peaks );
        assign( native.base_wind_season_variation, source.base_wind_season_variation );
        assign( native.summer_temp_manual_mod, source.summer_temp_manual_mod );
        assign( native.spring_temp_manual_mod, source.spring_temp_manual_mod );
        assign( native.autumn_temp_manual_mod, source.autumn_temp_manual_mod );
        assign( native.winter_temp_manual_mod, source.winter_temp_manual_mod );
        assign( native.spring_humidity_manual_mod, source.spring_humidity_manual_mod );
        assign( native.summer_humidity_manual_mod, source.summer_humidity_manual_mod );
        assign( native.autumn_humidity_manual_mod, source.autumn_humidity_manual_mod );
        assign( native.winter_humidity_manual_mod, source.winter_humidity_manual_mod );
        if( source.has_blacklist ) {
            native.weather_black_list = source.weather_black_list;
        }
        if( source.has_whitelist ) {
            native.weather_white_list = source.weather_white_list;
        }
        if( !native.weather_black_list.empty() && !native.weather_white_list.empty() ) {
            throw std::runtime_error( "weather generator '" + source.id +
                                      "' inherits conflicting weather lists" );
        }
        native.was_loaded = true;
        detail::weather_generator_registry().restore( native );
    }
    if( !weather_generators.empty() ) {
        detail::weather_generator_registry().finalize();
    }
}

namespace
{
void apply_shopkeeper_entry_fields(
    icg_entry &native_entry, const runtime_detail::shopkeeper_entry_definition_data &entry_data,
    const std::string &mod_id, const std::string &owner_id,
    const std::string &policy_kind )
{
    if( !entry_data.item.empty() ) {
        native_entry.itype = itype_id( entry_data.item );
    }
    if( !entry_data.category.empty() ) {
        native_entry.category = item_category_id( entry_data.category );
    }
    if( !entry_data.item_group.empty() ) {
        native_entry.item_group = item_group_id( entry_data.item_group );
    }
    if( !entry_data.message.empty() ) {
        native_entry.message = entry_data.message.native();
    }
    if( !entry_data.condition_handler.empty() ) {
        const std::string selector_kind = !entry_data.item.empty() ? "item" :
                                          !entry_data.item_group.empty() ? "group" :
                                          !entry_data.category.empty() ? "category" : "all";
        const std::string selector_id = !entry_data.item.empty() ? entry_data.item :
                                        !entry_data.item_group.empty() ? entry_data.item_group :
                                        entry_data.category;
        const std::string handler = entry_data.condition_handler;
        native_entry.platform_condition = [mod_id, owner_id, policy_kind, selector_kind,
                                           selector_id, handler](
                                              const item * candidate,
        const npc & shopkeeper, const Character & customer ) {
            return invoke_shop_condition_handler(
                       mod_id, owner_id, policy_kind, selector_kind,
                       selector_id, handler, candidate, shopkeeper, customer ).value_or( false );
        };
    }
}
} // namespace

void content_transaction::impl::apply_shopkeeper_entries()
{
    for( const shopkeeper_registration &entry : shopkeeper_rules ) {
        const shopkeeper_blacklist_definition_data &source = *entry.definition;
        shopkeeper_undo.emplace_back( source.kind, source.id );
        if( source.kind == "blacklist" ) {
            shopkeeper_blacklist native;
            native.id = shopkeeper_blacklist_id( source.id );
            for( const shopkeeper_entry_definition_data &entry_data :
                 source.entries ) {
                icg_entry native_entry;
                apply_shopkeeper_entry_fields(
                    native_entry, entry_data, owner, source.id, "shopkeeper_blacklist" );
                native.entries.push_back( native_entry );
            }
            native.was_loaded = true;
            detail::shopkeeper_blacklist_registry().restore( native );
        } else if( source.kind == "whitelist" ) {
            shopkeeper_whitelist native;
            native.id = shopkeeper_whitelist_id( source.id );
            if( !source.message.empty() ) {
                native.message = source.message.native();
            }
            native.lua_mod_id = owner;
            native.lua_predicate = source.predicate;
            for( const shopkeeper_entry_definition_data &entry_data :
                 source.entries ) {
                icg_entry native_entry;
                apply_shopkeeper_entry_fields(
                    native_entry, entry_data, owner, source.id, "shopkeeper_whitelist" );
                native.entries.push_back( native_entry );
            }
            native.was_loaded = true;
            detail::shopkeeper_whitelist_registry().restore( native );
        } else {
            shopkeeper_cons_rates native;
            native.id = shopkeeper_cons_rates_id( source.id );
            native.default_rate = static_cast<int>( source.default_rate );
            native.junk_threshold = units::from_cent<std::int64_t>(
                                        source.junk_threshold_cents );
            for( const shopkeeper_entry_definition_data &entry_data :
                 source.entries ) {
                shopkeeper_cons_rate_entry native_entry;
                apply_shopkeeper_entry_fields(
                    native_entry, entry_data, owner, source.id, "shopkeeper_consumption_rate" );
                native_entry.rate = static_cast<int>( entry_data.rate );
                native.rates.push_back( native_entry );
            }
            native.was_loaded = true;
            detail::shopkeeper_cons_rates_registry().restore( native );
        }
    }
    if( !shopkeeper_rules.empty() ) {
        detail::shopkeeper_blacklist_registry().finalize();
        detail::shopkeeper_whitelist_registry().finalize();
        detail::shopkeeper_cons_rates_registry().finalize();
    }
}

void content_transaction::impl::apply_migration_entries( ccb::sim::WorldRuntime *const world )
{
    applied_var_world_ = world;
    for( const migration_registration &entry : migrations ) {
        const detail::platform_migration_data &source = *entry.definition;
        migration_undo.push_back( source );
        if( source.kind == "bionic" ) {
            detail::insert_platform_bionic_migration( source );
        } else if( source.kind == "effect" ) {
            detail::insert_platform_effect_migration( source );
        } else if( source.kind == "proficiency" ) {
            detail::insert_platform_proficiency_migration( source );
        } else if( source.kind == "vehicle_part" ) {
            detail::insert_platform_vpart_migration( source );
        } else if( source.kind == "var" ) {
            detail::insert_platform_var_migration( world, source );
        } else if( source.kind == "oter" ) {
            detail::insert_platform_oter_migration( source );
        } else if( source.kind == "overmap_special" ) {
            overmap_special_migration native;
            native.id = overmap_special_migration_id( source.from_id );
            native.new_id = overmap_special_id( source.to_id );
            native.src.emplace_back( native.id, mod_id( owner ) );
            native.was_loaded = true;
            detail::overmap_special_migration_registry().restore( native );
        } else {
            detail::insert_platform_savegame_migration( source );
        }
    }
}

void content_transaction::impl::apply_systems( std::string &error,
        ccb::sim::WorldRuntime *const world )
{
    apply_terrain_entries();
    apply_gate_and_fault_entries();
    apply_fault_fix_dream_achievement_entries();
    apply_blacklist_and_map_extra_entries();
    apply_weather_generator_entries();
    apply_shopkeeper_entries();
    apply_migration_entries( world );

    apply_character_phase( character_content_apply_phase::magic_type, error );
    apply_character_phase( character_content_apply_phase::movement_mode, error );

    if( !item_content.apply_phase(
            items_content_apply_phase::metadata, error ) ) {
        throw std::runtime_error( error );
    }
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
