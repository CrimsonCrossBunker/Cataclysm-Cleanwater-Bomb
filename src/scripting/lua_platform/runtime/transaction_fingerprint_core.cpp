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
#include "domains/systems/color_grading_mask.h"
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

void hash_blacklists( const std::vector<blacklist_registration> &blacklists,
                      std::uint64_t &state )
{
    for( const blacklist_registration &entry : blacklists ) {
        const detail::platform_blacklist_data &value = *entry.definition;
        if( value.kind == "scenario" ) {
            hash_part( state, "scenario_filter" );
            hash_part( state, operation_name( entry.operation ) );
            hash_part( state, value.whitelist ? "allow" : "block" );
            for( const std::string &id : value.entries ) {
                hash_part( state, "id" );
                hash_part( state, id );
            }
        }
        if( value.kind != "monster" ) {
            continue;
        }
        hash_part( state, "monster_filter" );
        hash_part( state, value.whitelist ? "allow" : "block" );
        hash_part( state, value.exclusive ? "exclusive" : "inclusive" );
        for( const std::string &id : value.entries ) {
            hash_part( state, "id" );
            hash_part( state, id );
        }
        for( const std::string &category : value.categories ) {
            hash_part( state, "category" );
            hash_part( state, category );
        }
        for( const std::string &species : value.species ) {
            hash_part( state, "species" );
            hash_part( state, species );
        }
    }
}

void hash_tile_bash( const tile_bash_definition_data &value, std::uint64_t &state )
{
    hash_part( state, "bash" );
    hash_part( state, std::to_string( value.minimum_strength ) );
    hash_part( state, std::to_string( value.maximum_strength ) );
    hash_part( state, value.sound );
    hash_part( state, value.failure_sound );
    hash_part( state, value.drops );
    hash_part( state, value.result );
    hash_part( state, value.result_from_above );
}

void hash_map_color_grading_mask(
    const std::optional<color_grading_mask> &mask, std::uint64_t &state )
{
    hash_part( state, mask ? "color_grading_mask" : "no_color_grading_mask" );
    if( mask ) {
        std::ostringstream value;
        value.imbue( std::locale::classic() );
        value.precision( std::numeric_limits<float>::max_digits10 );
        if( mask->color ) {
            value << mask->color->to_hex();
        }
        value << ':' << mask->intensity;
        hash_part( state, value.str() );
    }
}

void hash_furniture( const std::vector<furniture_registration> &furniture,
                     std::uint64_t &state )
{
    for( const furniture_registration &entry : furniture ) {
        hash_part( state, "furniture" );
        hash_part( state, operation_name( entry.operation ) );
        const furniture_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, value.color );
        hash_map_color_grading_mask( value.color_grading, state );
        hash_part( state, value.symbol );
        hash_part( state, std::to_string( value.movecost ) );
        hash_part( state, std::to_string( value.required_str ) );
        hash_part( state, value.looks_like );
        hash_part( state, std::to_string( value.coverage ) );
        hash_part( state, std::to_string( value.light_emitted ) );
        hash_part( state, std::to_string( value.comfort ) );
        hash_part( state, value.max_volume_ml ?
                   std::to_string( *value.max_volume_ml ) : "default_tile_volume" );
        hash_part( state, std::to_string( value.mass_grams ) );
        hash_part( state, std::to_string( value.keg_capacity_ml ) );
        hash_part( state, value.transparent ? "transparent" : "opaque" );
        hash_part( state, value.open );
        hash_part( state, value.close );
        hash_part( state, value.lockpick_result );
        hash_part( state, value.crafting_pseudo_item );
        hash_part( state, value.deployed_item );
        if( !value.builtin_examine.empty() ) {
            hash_part( state, "builtin_examine" );
            hash_part( state, value.builtin_examine );
        }
        if( value.surgery_skill_multiplier ) {
            hash_part( state, "surgery_skill_multiplier" );
            std::ostringstream number;
            number.imbue( std::locale::classic() );
            number << std::hexfloat << *value.surgery_skill_multiplier;
            hash_part( state, number.str() );
        }
        if( value.bash ) {
            hash_tile_bash( *value.bash, state );
        }
        if( value.deconstruct_drops ) {
            hash_part( state, "deconstruct_drops" );
            hash_part( state, *value.deconstruct_drops );
        }
        hash_part( state, value.examine_handler );
        hash_part( state, value.examine_name );
        for( const std::string &flag : value.flags ) {
            hash_part( state, flag );
        }
    }
}

void hash_terrain( const std::vector<terrain_registration> &terrain, std::uint64_t &state )
{
    const auto hash_option = [&state]( std::string_view key,
    const std::optional<std::string> &option ) {
        if( option ) {
            hash_part( state, key );
            hash_part( state, *option );
        }
    };
    const auto hash_integer = [&state]( std::string_view key,
    const std::optional<std::int64_t> &option ) {
        if( option ) {
            hash_part( state, key );
            hash_part( state, std::to_string( *option ) );
        }
    };
    const auto hash_groups = [&state]( std::string_view key,
    const std::optional<std::vector<std::string>> &list ) {
        if( list ) {
            hash_part( state, key );
            hash_part( state, std::to_string( list->size() ) );
            for( const std::string &group : *list ) {
                hash_part( state, group );
            }
        }
    };
    for( const terrain_registration &entry : terrain ) {
        hash_part( state, "terrain" );
        hash_part( state, operation_name( entry.operation ) );
        const terrain_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.copy_from );
        hash_part( state, value.name );
        if( value.description ) {
            hash_part( state, "description" );
            hash_part( state, *value.description );
        }
        hash_part( state, value.color );
        hash_map_color_grading_mask( value.color_grading, state );
        hash_part( state, value.symbol );
        hash_option( "looks_like", value.looks_like );
        hash_integer( "coverage", value.coverage );
        hash_integer( "move_cost", value.movecost );
        hash_integer( "light_emitted", value.light_emitted );
        hash_integer( "comfort", value.comfort );
        hash_integer( "max_volume_ml", value.max_volume_ml );
        hash_integer( "heat_radiation", value.heat_radiation );
        if( value.transparent ) {
            hash_part( state, *value.transparent ? "transparent" : "opaque" );
        }
        hash_groups( "connect_groups", value.connect_groups );
        hash_groups( "connects_to", value.connects_to );
        if( value.light_color ) {
            hash_part( state, "light_color" );
            for( const int channel : *value.light_color ) {
                hash_part( state, std::to_string( channel ) );
            }
        }
        if( value.bash ) {
            hash_tile_bash( *value.bash, state );
        }
        if( value.shoot ) {
            const map_shoot_info &shoot = *value.shoot;
            hash_part( state, "shoot" );
            for( const int field : {
                     shoot.chance_to_hit, shoot.reduce_dmg_min,
                     shoot.reduce_dmg_max, shoot.reduce_dmg_min_laser,
                     shoot.reduce_dmg_max_laser, shoot.destroy_dmg_min,
                     shoot.destroy_dmg_max
                 } ) {
                hash_part( state, std::to_string( field ) );
            }
            hash_part( state, shoot.no_laser_destroy ? "no_laser_destroy" : "laser_destroy" );
        }
        hash_part( state, value.open );
        hash_part( state, value.close );
        hash_part( state, value.transforms_into );
        hash_option( "roof", value.roof );
        hash_option( "lockpick_result", value.lockpick_result );
        hash_option( "trap", value.trap );
        hash_part( state, value.examine_handler );
        hash_part( state, value.examine_name );
        for( const std::string &flag : value.flags ) {
            hash_part( state, flag );
        }
    }
}

void hash_monster_groups( const std::vector<monster_group_registration> &monster_groups,
                          std::uint64_t &state )
{
    for( const monster_group_registration &entry : monster_groups ) {
        const monster_group_definition_data &value = *entry.definition;
        hash_part( state, "monster_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.default_monster );
        hash_part( state, value.is_animal ? "animal" : "mixed" );
        if( value.is_safe ) {
            hash_part( state, "safe" );
        }
        if( value.replace_layer.has_value() ) {
            hash_part( state, *value.replace_layer ? "replace_layer" : "append_layer" );
        }
        hash_part( state, std::to_string( value.entries.size() ) );
        for( const monster_group_entry_definition_data &spawn : value.entries ) {
            hash_part( state, spawn.monster );
            hash_part( state, spawn.group );
            hash_part( state, std::to_string( spawn.weight ) );
            hash_part( state, std::to_string( spawn.cost ) );
            hash_part( state, std::to_string( spawn.pack_minimum ) );
            hash_part( state, std::to_string( spawn.pack_maximum ) );
            if( spawn.starts != 0_turns || spawn.ends != 0_turns ) {
                hash_part( state, "spawn_window" );
                hash_part( state, std::to_string( to_turns<int>( spawn.starts ) ) );
                hash_part( state, std::to_string( to_turns<int>( spawn.ends ) ) );
            }
            if( spawn.event != holiday::none ) {
                hash_part( state, io::enum_to_string( spawn.event ) );
            }
            for( const std::string &condition : spawn.conditions ) {
                hash_part( state, "spawn_condition" );
                hash_part( state, condition );
            }
            for( const auto &[id, range] : spawn.data.ammo ) {
                hash_part( state, "spawn_ammo" );
                hash_part( state, id.str() );
                hash_part( state, std::to_string( range.val ) );
                hash_part( state, std::to_string( range.valmax ) );
            }
            if( spawn.resolve_after_finalization ) {
                hash_part( state, "resolve_after_finalization" );
            }
        }
    }
}

void hash_traps( const std::vector<trap_registration> &traps, std::uint64_t &state )
{
    for( const trap_registration &entry : traps ) {
        hash_part( state, "trap" );
        hash_part( state, operation_name( entry.operation ) );
        const trap_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.color );
        hash_part( state, value.symbol );
        hash_part( state, std::to_string( value.visibility ) );
        hash_part( state, std::to_string( value.avoidance ) );
        hash_part( state, std::to_string( value.difficulty ) );
        hash_part( state, value.action );
        if( !value.spell.empty() ) {
            hash_part( state, "spell" );
            hash_part( state, value.spell );
        }
        hash_part( state, value.memorial_male );
        hash_part( state, value.memorial_female );
        hash_part( state, value.trigger_message_u );
        hash_part( state, value.trigger_message_npc );
        hash_part( state, std::to_string( value.trap_radius ) );
        hash_part( state, value.benign ? "benign" : "dangerous" );
        hash_part( state, value.always_invisible ? "invisible" : "visible" );
        hash_part( state, std::to_string( value.funnel_radius ) );
        hash_part( state, std::to_string( value.comfort ) );
        hash_part( state, std::to_string( value.trigger_weight_grams ) );
        hash_part( state, std::to_string( value.sound_threshold_min ) );
        hash_part( state, std::to_string( value.sound_threshold_max ) );
        hash_part( state, value.trigger_handler );
        for( const std::string &flag : value.flags ) {
            hash_part( state, flag );
        }
        for( const auto &[item_id, quantity, charges] : value.drops ) {
            hash_part( state, item_id );
            hash_part( state, std::to_string( quantity ) );
            hash_part( state, std::to_string( charges ) );
        }
    }
}

void hash_damage_catalogs(
    const std::vector<bash_damage_profile_registration> &bash_damage_profiles,
    const std::vector<damage_info_order_registration> &damage_info_orders,
    const items_content_transaction &item_content,
    std::uint64_t &state )
{
    for( const bash_damage_profile_registration &entry :
         bash_damage_profiles ) {
        hash_part( state, "bash_damage_profile" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const auto &[damage_id, factor] : entry.definition->factors ) {
            hash_part( state, damage_id );
            hash_part( state, std::to_string( factor ) );
        }
    }
    item_content.append_fingerprint(
        items_content_fingerprint_phase::damage_types, state );
    for( const damage_info_order_registration &entry : damage_info_orders ) {
        hash_part( state, "damage_info_order" );
        hash_part( state, operation_name( entry.operation ) );
        const damage_info_order_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.display );
        hash_part( state, value.verb );
        for( const damage_info_order_section_definition_data &section : value.sections ) {
            hash_part( state, section.section );
            hash_part( state, std::to_string( section.order ) );
            hash_part( state, section.show_type ? "shown" : "hidden" );
        }
    }
}

void hash_constructions(
    const std::vector<construction_category_registration> &construction_categories,
    const std::vector<construction_group_registration> &construction_groups,
    const std::vector<construction_registration> &constructions,
    std::uint64_t &state )
{
    for( const construction_category_registration &entry :
         construction_categories ) {
        hash_part( state, "construction_category" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->name );
    }
    for( const construction_group_registration &entry : construction_groups ) {
        hash_part( state, "construction_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->name );
    }
    for( const construction_registration &entry : constructions ) {
        hash_part( state, "construction" );
        hash_part( state, operation_name( entry.operation ) );
        const construction_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.group );
        hash_part( state, value.category );
        hash_part( state, value.pre_note );
        hash_part( state, value.post_terrain );
        hash_part( state, value.byproducts );
        hash_part( state, std::to_string( value.time_moves ) );
        hash_part( state, std::to_string( value.activity_level ) );
        for( const auto &[skill, level] : value.required_skills ) {
            hash_part( state, "skill" );
            hash_part( state, skill );
            hash_part( state, std::to_string( level ) );
        }
        for( const auto &[id, multiplier] : value.reqs_using ) {
            hash_part( state, "requirement" );
            hash_part( state, id );
            hash_part( state, std::to_string( multiplier ) );
        }
        for( const std::string &name : value.preconditions ) {
            hash_part( state, "precheck" );
            hash_part( state, name );
        }
        for( const std::string &terrain : value.pre_terrain ) {
            hash_part( state, "pre_terrain" );
            hash_part( state, terrain );
        }
        for( const auto &[flag, force] : value.pre_flags ) {
            hash_part( state, "pre_flag" );
            hash_part( state, flag );
            hash_part( state, force ? "terrain" : "surface" );
        }
        for( const std::string &flag : value.post_flags ) {
            hash_part( state, "post_flag" );
            hash_part( state, flag );
        }
        std::ostringstream requirements;
        JsonOut writer( requirements );
        value.inline_requirements.dump( writer );
        hash_part( state, requirements.str() );
    }
}

void hash_visual_and_vehicle_catalogs(
    const std::vector<vehicle_part_location_registration> &vehicle_part_locations,
    const std::vector<vehicle_part_category_registration> &vehicle_part_categories,
    const std::vector<mood_face_registration> &mood_faces,
    const std::vector<named_color_registration> &named_colors,
    const std::vector<rotatable_symbol_registration> &rotatable_symbols,
    const std::vector<ascii_art_registration> &ascii_arts,
    const std::vector<limb_score_registration> &limb_scores,
    const std::vector<hit_range_registration> &hit_ranges,
    std::uint64_t &state )
{
    for( const vehicle_part_location_registration &entry :
         vehicle_part_locations ) {
        hash_part( state, "vehicle_part_location" );
        hash_part( state, operation_name( entry.operation ) );
        const vehicle_part_location_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, std::to_string( value.z_order ) );
        hash_part( state, std::to_string( value.list_order ) );
    }
    for( const vehicle_part_category_registration &entry :
         vehicle_part_categories ) {
        hash_part( state, "vehicle_part_category" );
        hash_part( state, operation_name( entry.operation ) );
        const vehicle_part_category_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.short_name );
        hash_part( state, std::to_string( value.priority ) );
    }
    for( const mood_face_registration &entry : mood_faces ) {
        hash_part( state, "mood_face" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const mood_face_value_definition_data &value : entry.definition->values ) {
            hash_part( state, std::to_string( value.score ) );
            hash_part( state, value.face );
        }
    }
    for( const named_color_registration &entry : named_colors ) {
        hash_part( state, "named_color" );
        hash_part( state, operation_name( entry.operation ) );
        const named_color_definition_data &value = *entry.definition;
        hash_part( state, value.name );
        hash_part( state, std::to_string( value.red ) );
        hash_part( state, std::to_string( value.green ) );
        hash_part( state, std::to_string( value.blue ) );
        hash_part( state, std::to_string( value.alpha ) );
    }
    for( const rotatable_symbol_registration &entry : rotatable_symbols ) {
        hash_part( state, "rotatable_symbol" );
        hash_part( state, operation_name( entry.operation ) );
        for( const std::uint32_t symbol : entry.definition->symbols ) {
            hash_part( state, std::to_string( symbol ) );
        }
    }
    for( const ascii_art_registration &entry : ascii_arts ) {
        hash_part( state, "ascii_art" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const std::string &line : entry.definition->lines ) {
            hash_part( state, line );
        }
    }
    for( const limb_score_registration &entry : limb_scores ) {
        hash_part( state, "limb_score" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->name );
        hash_part( state, entry.definition->affected_by_wounds ? "wounds" : "no_wounds" );
        hash_part( state, entry.definition->affected_by_encumbrance ?
                   "encumbrance" : "no_encumbrance" );
    }
    for( const hit_range_registration &entry : hit_ranges ) {
        hash_part( state, "hit_range" );
        hash_part( state, operation_name( entry.operation ) );
        for( const std::int64_t value : entry.definition->even_good ) {
            hash_part( state, std::to_string( value ) );
        }
    }
}

void hash_overmap_catalogs(
    const std::vector<overmap_land_use_code_registration> &overmap_land_use_codes,
    const std::vector<overmap_vision_registration> &overmap_visions,
    const std::vector<overmap_location_registration> &overmap_locations,
    std::uint64_t &state )
{
    for( const overmap_land_use_code_registration &entry :
         overmap_land_use_codes ) {
        hash_part( state, "overmap_land_use_code" );
        hash_part( state, operation_name( entry.operation ) );
        const overmap_land_use_code_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, std::to_string( value.code ) );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, std::to_string( value.symbol ) );
        hash_part( state, value.color );
    }
    for( const overmap_vision_registration &entry : overmap_visions ) {
        hash_part( state, "overmap_vision" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const overmap_vision_level_definition_data &level :
             entry.definition->levels ) {
            hash_part( state, level.blends_adjacent ? "blend" : "appearance" );
            hash_part( state, level.name );
            hash_part( state, std::to_string( level.symbol ) );
            hash_part( state, level.color );
            hash_part( state, level.looks_like );
        }
    }
    for( const overmap_location_registration &entry : overmap_locations ) {
        hash_part( state, "overmap_location" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const std::string &terrain : entry.definition->terrains ) {
            hash_part( state, "terrain" );
            hash_part( state, terrain );
        }
        for( const std::string &flag : entry.definition->terrain_flags ) {
            hash_part( state, "flag" );
            hash_part( state, flag );
        }
    }
}

void hash_scenarios( const std::vector<scenario_registration> &scenarios,
                     std::uint64_t &state )
{
    const auto hash_text = [&state]( const auto & text ) {
        hash_part( state, text ? "set" : "inherit" );
        if( text ) {
            hash_part( state, *text );
        }
    };
    const auto hash_number = [&state]( const auto & number ) {
        hash_part( state, number ? "set" : "inherit" );
        if( number ) {
            hash_part( state, std::to_string( *number ) );
        }
    };
    for( const scenario_registration &entry : scenarios ) {
        hash_part( state, "scenario" );
        hash_part( state, operation_name( entry.operation ) );
        const scenario_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.inherits );
        hash_text( value.name );
        hash_text( value.female_name );
        hash_text( value.description );
        hash_text( value.female_description );
        hash_text( value.start_name );
        hash_number( value.points );
        hash_number( value.blacklist );
        hash_number( value.extra_professions );
        hash_number( value.reveal_locale );
        hash_number( value.hard_requirement );
        hash_number( value.distance_initial_visibility );
        hash_part( state, value.has_locations ? "set_locations" : "inherit_locations" );
        for( const std::string &location : value.locations ) {
            hash_part( state, "location" );
            hash_part( state, location );
        }
        hash_part( state, value.has_professions ? "set_professions" : "inherit_professions" );
        for( const std::string &profession : value.professions ) {
            hash_part( state, "profession" );
            hash_part( state, profession );
        }
        if( value.hobbies_whitelist ) {
            hash_part( state, *value.hobbies_whitelist ? "hobby_whitelist" : "hobby_blacklist" );
        }
        if( value.has_hobbies ) {
            hash_part( state, "set_hobbies" );
            for( const std::string &hobby : value.hobbies ) {
                hash_part( state, "hobby" );
                hash_part( state, hobby );
            }
        }
        hash_part( state, value.has_allowed_traits ? "set_allowed_traits" : "inherit_allowed_traits" );
        for( const std::string &trait : value.allowed_traits ) {
            hash_part( state, "allowed_trait" );
            hash_part( state, trait );
        }
        hash_part( state, value.has_forced_traits ? "set_forced_traits" : "inherit_forced_traits" );
        for( const std::string &trait : value.forced_traits ) {
            hash_part( state, "forced_trait" );
            hash_part( state, trait );
        }
        hash_part( state, value.has_forbidden_traits ? "set_forbidden_traits" :
                   "inherit_forbidden_traits" );
        for( const std::string &trait : value.forbidden_traits ) {
            hash_part( state, "forbidden_trait" );
            hash_part( state, trait );
        }
        hash_part( state, value.has_flags ? "set_flags" : "inherit_flags" );
        for( const std::string &flag : value.flags ) {
            hash_part( state, "flag" );
            hash_part( state, flag );
        }
        hash_text( value.map_extra );
        hash_text( value.requirement );
        hash_text( value.start_handler );
    }
}

} // namespace

void content_transaction::impl::fingerprint_core( std::uint64_t &state ) const
{
    world.append_fingerprint( state );
    hash_blacklists( blacklists, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::technique, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::martial_art, state );
    hash_furniture( furniture, state );
    hash_terrain( terrain, state );
    hash_monster_groups( monster_groups, state );
    hash_traps( traps, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::foundations, state );
    hash_damage_catalogs( bash_damage_profiles, damage_info_orders, item_content, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::materials, state );
    item_content.append_fingerprint(
        items_content_fingerprint_phase::catalogs, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::foundations, state );
    hash_constructions( construction_categories, construction_groups, constructions, state );
    hash_visual_and_vehicle_catalogs( vehicle_part_locations, vehicle_part_categories,
                                      mood_faces, named_colors, rotatable_symbols, ascii_arts,
                                      limb_scores, hit_ranges, state );
    hash_overmap_catalogs( overmap_land_use_codes, overmap_visions, overmap_locations, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::profession, state );
    hash_scenarios( scenarios, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::profession_group, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::widget, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::enchantment, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::bionic, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::spell, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::mission_definition, state );
    creatures.append_fingerprint(
        creatures_content_fingerprint_phase::mutation, state );
    character.append_fingerprint(
        character_content_fingerprint_phase::profession_item, state );
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
