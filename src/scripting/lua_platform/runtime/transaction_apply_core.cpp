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

void apply_transaction_core( content_transaction::impl &impl, std::string &error )
{
    if( !impl.item_content.apply_phase(
            items_content_apply_phase::foundations, error ) ) {
        throw std::runtime_error( error );
    }

    for( const bash_damage_profile_registration &entry :
         impl.bash_damage_profiles ) {
        const bash_damage_profile_id id( entry.definition->id );
        impl.bash_damage_profile_undo.emplace_back(
            id, id.is_valid() ? std::optional<bash_damage_profile>( id.obj() ) :
            std::nullopt );
        bash_damage_profile native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        for( const auto &[damage_id, factor] : entry.definition->factors ) {
            native.profile[damage_type_id( damage_id )] = factor;
        }
        // Mirrors the legacy finalize fill-in: every damage type not
        // authored explicitly inherits its bash conversion factor.
        native.finalize();
        detail::bash_damage_profile_registry().restore( native );
    }

    for( const damage_info_order_registration &entry : impl.damage_info_orders ) {
        const damage_info_order_id id( entry.definition->id );
        impl.damage_info_order_undo.emplace_back(
            id, id.is_valid() ? std::optional<damage_info_order>( id.obj() ) :
            std::nullopt );
        const damage_info_order_definition_data &source = *entry.definition;
        damage_info_order native;
        native.id = id;
        native.dmg_type = damage_type_id( source.id );
        native.verb = source.verb.empty() ? translation() : source.verb.native();
        native.info_display = source.display == "none" ?
                              damage_info_order::info_disp::NONE :
                              source.display == "basic" ?
                              damage_info_order::info_disp::BASIC :
                              damage_info_order::info_disp::DETAILED;
        const auto assign_section = []( damage_info_order::damage_info_order_entry & target,
        const damage_info_order_section_definition_data & value ) {
            target.order = static_cast<int>( value.order );
            target.show_type = value.show_type;
        };
        for( const damage_info_order_section_definition_data &value : source.sections ) {
            if( value.section == "bionic" ) {
                assign_section( native.bionic_info, value );
            } else if( value.section == "protection" ) {
                assign_section( native.protection_info, value );
            } else if( value.section == "pet_protection" ) {
                assign_section( native.pet_prot_info, value );
            } else if( value.section == "melee" ) {
                assign_section( native.melee_combat_info, value );
            } else {
                assign_section( native.ablative_info, value );
            }
        }
        native.was_loaded = true;
        detail::damage_info_order_registry().restore( native );
    }
    if( !impl.damage_info_orders.empty() ) {
        detail::refresh_damage_info_order_registry();
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::materials, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::catalogs, error ) ) {
        throw std::runtime_error( error );
    }

    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::foundations, error ) ) {
        throw std::runtime_error( error );
    }

    for( const construction_category_registration &entry :
         impl.construction_categories ) {
        const construction_category_id id( entry.definition->id );
        impl.construction_category_undo.emplace_back(
            id, id.is_valid() ? std::optional<construction_category>( id.obj() ) :
            std::nullopt );
        construction_category native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native._name = entry.definition->name.native();
        detail::construction_category_registry().restore( native );
    }

    for( const construction_group_registration &entry : impl.construction_groups ) {
        const construction_group_str_id id( entry.definition->id );
        impl.construction_group_undo.emplace_back(
            id, id.is_valid() ? std::optional<construction_group>( id.obj() ) : std::nullopt );
        construction_group native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native._name = entry.definition->name.native();
        detail::construction_group_registry().restore( native );
    }

    for( const vehicle_part_location_registration &entry :
         impl.vehicle_part_locations ) {
        const vpart_location_id id( entry.definition->id );
        impl.vehicle_part_location_undo.emplace_back(
            id, id.is_valid() ? std::optional<vpart_location>( id.obj() ) : std::nullopt );
        vpart_location native;
        native.id = id;
        native.was_loaded = true;
        native.name = no_translation( entry.definition->name );
        native.description = no_translation( entry.definition->description );
        native.z_order = static_cast<int>( entry.definition->z_order );
        native.list_order = static_cast<int>( entry.definition->list_order );
        detail::vehicle_part_location_registry().restore( native );
    }

    for( const vehicle_part_category_registration &entry :
         impl.vehicle_part_categories ) {
        const std::string &id = entry.definition->id;
        const vpart_category *previous =
            detail::vehicle_part_category_registry_find( id );
        impl.vehicle_part_category_undo.emplace_back(
            id, previous ? std::optional<vpart_category>( *previous ) : std::nullopt );
        vpart_category native;
        native.id_ = id;
        native.name_ = entry.definition->name.native();
        native.short_name_ = entry.definition->short_name.native();
        native.priority_ = static_cast<int>( entry.definition->priority );
        detail::vehicle_part_category_registry_set( native );
    }
    if( !impl.vehicle_part_categories.empty() ) {
        detail::vehicle_part_category_registry_finalize();
    }

    for( const mood_face_registration &entry : impl.mood_faces ) {
        const mood_face_id id( entry.definition->id );
        impl.mood_face_undo.emplace_back(
            id, id.is_valid() ? std::optional<mood_face>( id.obj() ) : std::nullopt );
        mood_face native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        for( const mood_face_value_definition_data &source : entry.definition->values ) {
            mood_face_value value;
            value.was_loaded = true;
            value.value_ = static_cast<int>( source.score );
            value.face_ = source.face;
            native.values_.push_back( std::move( value ) );
        }
        std::sort( native.values_.begin(), native.values_.end(),
        []( const mood_face_value & left, const mood_face_value & right ) {
            return left.value() > right.value();
        } );
        detail::mood_face_registry().restore( native );
    }

    if( !impl.named_colors.empty() ) {
        impl.named_color_undo = detail::named_color_registry_snapshot();
        for( const named_color_registration &entry : impl.named_colors ) {
            const named_color_definition_data &source = *entry.definition;
            detail::named_color_registry_set( {
                source.name,
                static_cast<std::uint8_t>( source.red ),
                static_cast<std::uint8_t>( source.green ),
                static_cast<std::uint8_t>( source.blue ),
                static_cast<std::uint8_t>( source.alpha )
            } );
        }
    }

    if( !impl.rotatable_symbols.empty() ) {
        impl.rotatable_symbol_undo = detail::rotatable_symbol_registry_snapshot();
        for( const rotatable_symbol_registration &entry : impl.rotatable_symbols ) {
            detail::rotatable_symbol_registry_set( entry.definition->symbols );
        }
    }

    for( const ascii_art_registration &entry : impl.ascii_arts ) {
        const ascii_art_id id( entry.definition->id );
        impl.ascii_art_undo.emplace_back(
            id, id.is_valid() ? std::optional<ascii_art>( id.obj() ) : std::nullopt );
        ascii_art native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native.picture = entry.definition->lines;
        detail::ascii_art_registry().restore( native );
    }

    for( const limb_score_registration &entry : impl.limb_scores ) {
        const limb_score_id id( entry.definition->id );
        impl.limb_score_undo.emplace_back(
            id, id.is_valid() ? std::optional<limb_score>( id.obj() ) : std::nullopt );
        limb_score native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native._name = no_translation( entry.definition->name );
        native.wound_affect = entry.definition->affected_by_wounds;
        native.encumb_affect = entry.definition->affected_by_encumbrance;
        native.was_loaded = true;
        detail::limb_score_registry().restore( native );
    }

    if( !impl.hit_ranges.empty() ) {
        impl.hit_range_undo = Creature::dispersion_for_even_chance_of_good_hit;
        Creature::dispersion_for_even_chance_of_good_hit.clear();
        Creature::dispersion_for_even_chance_of_good_hit.reserve(
            impl.hit_ranges.front().definition->even_good.size() );
        for( const std::int64_t value :
             impl.hit_ranges.front().definition->even_good ) {
            Creature::dispersion_for_even_chance_of_good_hit.push_back(
                static_cast<int>( value ) );
        }
    }

    for( const overmap_land_use_code_registration &entry :
         impl.overmap_land_use_codes ) {
        const overmap_land_use_code_id id( entry.definition->id );
        impl.overmap_land_use_code_undo.emplace_back(
            id, id.is_valid() ? std::optional<overmap_land_use_code>( id.obj() ) :
            std::nullopt );
        const overmap_land_use_code_definition_data &source = *entry.definition;
        overmap_land_use_code native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native.land_use_code = static_cast<int>( source.code );
        native.name = no_translation( source.name );
        native.detailed_definition = no_translation( source.description );
        native.symbol = source.symbol;
        native.color = color_from_string( source.color, report_color_error::no );
        detail::overmap_land_use_code_registry().restore( native );
    }

    for( const overmap_vision_registration &entry : impl.overmap_visions ) {
        const oter_vision_id id( entry.definition->id );
        impl.overmap_vision_undo.emplace_back(
            id, id.is_valid() ? std::optional<oter_vision>( id.obj() ) : std::nullopt );
        oter_vision native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        for( const overmap_vision_level_definition_data &source :
             entry.definition->levels ) {
            oter_vision::level level;
            level.blends_adjacent = source.blends_adjacent;
            if( !source.blends_adjacent ) {
                level.name = no_translation( source.name );
                level.symbol = source.symbol;
                level.color = color_from_string(
                                  source.color, report_color_error::no );
                level.looks_like = source.looks_like;
            }
            native.levels.push_back( std::move( level ) );
        }
        detail::overmap_vision_registry().restore( native );
    }
    if( !impl.overmap_visions.empty() ) {
        detail::overmap_vision_registry().finalize();
    }

    for( const overmap_location_registration &entry : impl.overmap_locations ) {
        const overmap_location_id id( entry.definition->id );
        impl.overmap_location_undo.emplace_back(
            id, id.is_valid() ? std::optional<overmap_location>( id.obj() ) : std::nullopt );
        overmap_location native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        for( const std::string &terrain : entry.definition->terrains ) {
            native.terrains.insert( oter_type_str_id( terrain ) );
        }
        native.flags = entry.definition->terrain_flags;
        detail::overmap_location_registry().restore( native );
    }
    if( !impl.overmap_locations.empty() ) {
        detail::overmap_location_registry().finalize();
    }

    apply_character_phase( impl,  character_content_apply_phase::profession );
    apply_character_phase( impl,  character_content_apply_phase::profession_group );
    apply_character_phase( impl,  character_content_apply_phase::widget );
    apply_character_phase( impl,  character_content_apply_phase::enchantment );
    apply_character_phase( impl,  character_content_apply_phase::bionic );
    apply_character_phase( impl,  character_content_apply_phase::spell );
    apply_character_phase( impl,  character_content_apply_phase::mission_definition );
    if( !impl.creatures.apply_phase(
            creatures_content_apply_phase::mutation, error ) ) {
        rollback();
        return false;
    }
    apply_character_phase( impl,  character_content_apply_phase::profession_item );

    for( const map_extra_collection_registration &entry : impl.map_extra_collections ) {
        const map_extra_collection_id id( entry.definition->id );
        impl.map_extra_collection_undo.emplace_back(
            id, id.is_valid() ? std::optional<map_extra_collection>( id.obj() ) : std::nullopt );
        map_extra_collection native;
        native.id = id;
        native.chance = static_cast<unsigned int>( entry.definition->chance );
        native.was_loaded = true;
        for( const auto &[extra, weight] : entry.definition->entries ) {
            native.values.add( map_extra_id( extra ), static_cast<int>( weight ) );
        }
        detail::map_extra_collection_registry().restore( native );
    }
    if( !impl.map_extra_collections.empty() ) {
        detail::map_extra_collection_registry().finalize();
    }

    for( const vehicle_group_registration &entry : impl.vehicle_groups ) {
        const VehicleGroup *const previous =
            detail::vehicle_group_registry_find( entry.definition->id );
        impl.vehicle_group_undo.emplace_back(
            entry.definition->id,
            previous ? std::optional<VehicleGroup>( *previous ) : std::nullopt );
        VehicleGroup native;
        for( const auto &[vehicle, weight] : entry.definition->entries ) {
            native.add_vehicle( vproto_id( vehicle ), static_cast<int>( weight ) );
        }
        detail::vehicle_group_registry_set( entry.definition->id, native );
    }

    for( const vehicle_placement_registration &entry : impl.vehicle_placements ) {
        const VehiclePlacement *const previous =
            detail::vehicle_placement_registry_find( entry.definition->id );
        impl.vehicle_placement_undo.emplace_back(
            entry.definition->id,
            previous ? std::optional<VehiclePlacement>( *previous ) : std::nullopt );
        VehiclePlacement native;
        for( const vehicle_placement_location_definition_data &location :
             entry.definition->locations ) {
            std::vector<units::angle> facings;
            facings.reserve( location.facings.size() );
            for( const std::int64_t facing : location.facings ) {
                facings.push_back( units::from_degrees( static_cast<int>( facing ) ) );
            }
            native.add(
                jmapgen_int( static_cast<int>( location.x_min ),
                             static_cast<int>( location.x_max ) ),
                jmapgen_int( static_cast<int>( location.y_min ),
                             static_cast<int>( location.y_max ) ),
                VehicleFacings( std::move( facings ) ) );
        }
        detail::vehicle_placement_registry_set( entry.definition->id, native );
    }

    for( const vehicle_spawn_registration &entry : impl.vehicle_spawns ) {
        const VehicleSpawn *const previous =
            detail::vehicle_spawn_registry_find( entry.definition->id );
        impl.vehicle_spawn_undo.emplace_back(
            entry.definition->id,
            previous ? std::optional<VehicleSpawn>( *previous ) : std::nullopt );
        VehicleSpawn native;
        for( const vehicle_spawn_entry_definition_data &spawn : entry.definition->entries ) {
            if( spawn.builtin ) {
                native.add( spawn.weight, VehicleSpawn::make_builtin( spawn.builtin_id ) );
                continue;
            }
            std::optional<VehicleLocation> native_location;
            if( spawn.location ) {
                const vehicle_placement_location_definition_data &location = *spawn.location;
                std::vector<units::angle> facings;
                facings.reserve( location.facings.size() );
                for( const std::int64_t facing : location.facings ) {
                    facings.push_back( units::from_degrees( static_cast<int>( facing ) ) );
                }
                native_location.emplace(
                    jmapgen_int( static_cast<int>( location.x_min ),
                                 static_cast<int>( location.x_max ) ),
                    jmapgen_int( static_cast<int>( location.y_min ),
                                 static_cast<int>( location.y_max ) ),
                    VehicleFacings( std::move( facings ) ) );
            }
            native.add(
                spawn.weight,
                std::make_shared<VehicleFunction_json>(
                    vgroup_id( spawn.vehicle_group ),
                    jmapgen_int( static_cast<int>( spawn.number_min ),
                                 static_cast<int>( spawn.number_max ) ),
                    static_cast<int>( spawn.fuel ), static_cast<int>( spawn.status ),
                    spawn.placement, std::move( native_location ) ) );
        }
        detail::vehicle_spawn_registry_set( entry.definition->id, native );
    }

    for( const fault_group_registration &entry : impl.fault_groups ) {
        const fault_group_id id( entry.definition->id );
        impl.fault_group_undo.emplace_back(
            id, id.is_valid() ? std::optional<fault_group>( id.obj() ) : std::nullopt );
        fault_group native;
        native.id = id;
        native.was_loaded = true;
        for( const auto &[fault, weight] : entry.definition->entries ) {
            native.fault_weighted_list.add( fault_id( fault ), static_cast<int>( weight ) );
        }
        detail::fault_group_registry().restore( native );
    }
    if( !impl.fault_groups.empty() ) {
        detail::fault_group_registry().finalize();
    }

    for( const explosion_light_registration &entry : impl.explosion_lights ) {
        const explosion_light_str_id id( entry.definition->id );
        impl.explosion_light_undo.emplace_back(
            id, id.is_valid() ? std::optional<explosion_light>( id.obj() ) : std::nullopt );
        const explosion_light_definition_data &source = *entry.definition;
        explosion_light native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native.stops = source.stops;
        native.easing = *platform_vfx_easing( source.easing );
        native.wave_travel = static_cast<float>( source.wave_travel );
        native.wave_gap = static_cast<float>( source.wave_gap );
        native.rise = static_cast<float>( source.rise );
        native.fade = static_cast<float>( source.fade );
        native.blend = static_cast<float>( source.blend );
        native.spread_jitter = static_cast<float>( source.spread_jitter );
        native.color_jitter = static_cast<float>( source.color_jitter );
        native.flicker = static_cast<float>( source.flicker );
        native.duration_base_ms = static_cast<float>( source.duration_base_ms );
        native.duration_per_tile_ms = static_cast<float>( source.duration_per_tile_ms );
        native.duration_min_ms = static_cast<float>( source.duration_min_ms );
        native.duration_max_ms = static_cast<float>( source.duration_max_ms );
        native.screen_shake_magnitude =
            static_cast<float>( source.screen_shake_magnitude );
        native.screen_shake_duration_ms =
            static_cast<float>( source.screen_shake_duration_ms );
        native.shockwave = source.shockwave;
        native.shockwave_strength = static_cast<float>( source.shockwave_strength );
        native.shockwave_speed = static_cast<float>( source.shockwave_speed );
        native.shockwave_thickness = static_cast<float>( source.shockwave_thickness );
        get_all_explosion_lights().restore( native );
    }
    if( !impl.explosion_lights.empty() ) {
        get_all_explosion_lights().finalize();
    }

    if( !impl.item_content.apply_phase(
            items_content_apply_phase::ammunition_effects, error ) ) {
        throw std::runtime_error( error );
    }

    for( const addiction_type_registration &entry : impl.addiction_types ) {
        const addiction_id id( entry.definition->id );
        impl.addiction_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<add_type>( id.obj() ) : std::nullopt );
        const addiction_type_definition_data &source = *entry.definition;
        add_type native;
        native.id = id;
        native.was_loaded = true;
        native._name = no_translation( source.name );
        native._type_name = no_translation( source.type_name );
        native._desc = no_translation( source.description );
        native._craving_morale = source.craving_morale.empty() ?
                                 morale_type::NULL_ID() : morale_type( source.craving_morale );
        native._effect = effect_on_condition_id::NULL_ID();
        native._builtin.clear();
        if( source.sated_turns ) {
            native._sated = time_duration::from_turns( *source.sated_turns );
        }
        native._satisfying_effects.clear();
        native._satisfying_effects.reserve( source.satisfying_effects.size() );
        for( const std::string &eff : source.satisfying_effects ) {
            native._satisfying_effects.emplace_back( eff );
        }
        native._lua_policy = true;
        detail::addiction_type_registry().restore( native );
    }
    if( !impl.addiction_types.empty() ) {
        detail::addiction_type_registry().finalize();
    }

    for( const character_modifier_registration &entry : impl.character_modifiers ) {
        const character_modifier_id id( entry.definition->id );
        impl.character_modifier_undo.emplace_back(
            id, id.is_valid() ? std::optional<character_modifier>( id.obj() ) : std::nullopt );
        const character_modifier_definition_data &source = *entry.definition;
        character_modifier native;
        native.id = id;
        native.src.emplace_back( id, mod_id( impl.owner ) );
        native.was_loaded = true;
        native.desc = no_translation( source.description );
        native.modtype = source.operation == "add" ? character_modifier::ADD :
                         source.operation == "multiply" ? character_modifier::MULT :
                         character_modifier::NONE;
        native.builtin.clear();
        native.limbscores.clear();
        detail::character_modifier_registry().restore( native );
    }
    if( !impl.character_modifiers.empty() ) {
        detail::character_modifier_registry().finalize();
    }

}

} // namespace runtime_detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
