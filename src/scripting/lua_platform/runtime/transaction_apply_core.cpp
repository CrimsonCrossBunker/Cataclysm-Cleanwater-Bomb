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
#include "domains/worldgen/omdata_specials.h"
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

VehicleFacings make_vehicle_facings( const std::vector<std::int64_t> &raw_facings )
{
    std::vector<units::angle> facings;
    facings.reserve( raw_facings.size() );
    for( const std::int64_t facing : raw_facings ) {
        facings.push_back( units::from_degrees( static_cast<int>( facing ) ) );
    }
    return VehicleFacings( std::move( facings ) );
}

} // namespace

void content_transaction::impl::apply_damage_metadata()
{
    for( const bash_damage_profile_registration &entry : bash_damage_profiles ) {
        const bash_damage_profile_id id( entry.definition->id );
        bash_damage_profile_undo.emplace_back(
            id, id.is_valid() ? std::optional<bash_damage_profile>( id.obj() ) :
            std::nullopt );
        bash_damage_profile native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        for( const auto &[damage_id, factor] : entry.definition->factors ) {
            native.profile[damage_type_id( damage_id )] = factor;
        }
        // Mirrors the legacy finalize fill-in: every damage type not
        // authored explicitly inherits its bash conversion factor.
        native.finalize();
        detail::bash_damage_profile_registry().restore( native );
    }

    for( const damage_info_order_registration &entry : damage_info_orders ) {
        const damage_info_order_id id( entry.definition->id );
        damage_info_order_undo.emplace_back(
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
    if( !damage_info_orders.empty() ) {
        detail::refresh_damage_info_order_registry();
    }
}

void content_transaction::impl::apply_construction_and_vehicle_parts()
{
    for( const construction_category_registration &entry : construction_categories ) {
        const construction_category_id id( entry.definition->id );
        construction_category_undo.emplace_back(
            id, id.is_valid() ? std::optional<construction_category>( id.obj() ) :
            std::nullopt );
        construction_category native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native._name = entry.definition->name.native();
        detail::construction_category_registry().restore( native );
    }

    for( const construction_group_registration &entry : construction_groups ) {
        const construction_group_str_id id( entry.definition->id );
        construction_group_undo.emplace_back(
            id, id.is_valid() ? std::optional<construction_group>( id.obj() ) : std::nullopt );
        construction_group native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native._name = entry.definition->name.native();
        detail::construction_group_registry().restore( native );
    }

    for( const vehicle_part_location_registration &entry : vehicle_part_locations ) {
        const vpart_location_id id( entry.definition->id );
        vehicle_part_location_undo.emplace_back(
            id, id.is_valid() ? std::optional<vpart_location>( id.obj() ) : std::nullopt );
        vpart_location native;
        native.id = id;
        native.was_loaded = true;
        native.name = to_translation( entry.definition->name );
        native.description = to_translation( entry.definition->description );
        native.z_order = static_cast<int>( entry.definition->z_order );
        native.list_order = static_cast<int>( entry.definition->list_order );
        detail::vehicle_part_location_registry().restore( native );
    }

    for( const vehicle_part_category_registration &entry : vehicle_part_categories ) {
        const std::string &id = entry.definition->id;
        const vpart_category *previous =
            detail::vehicle_part_category_registry_find( id );
        vehicle_part_category_undo.emplace_back(
            id, previous ? std::optional<vpart_category>( *previous ) : std::nullopt );
        vpart_category native;
        native.id_ = id;
        native.name_ = entry.definition->name.native();
        native.short_name_ = entry.definition->short_name.native();
        native.priority_ = static_cast<int>( entry.definition->priority );
        detail::vehicle_part_category_registry_set( native );
    }
    if( !vehicle_part_categories.empty() ) {
        detail::vehicle_part_category_registry_finalize();
    }
}

void content_transaction::impl::apply_visual_and_combat_metadata()
{
    for( const mood_face_registration &entry : mood_faces ) {
        const mood_face_id id( entry.definition->id );
        mood_face_undo.emplace_back(
            id, id.is_valid() ? std::optional<mood_face>( id.obj() ) : std::nullopt );
        mood_face native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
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

    if( !named_colors.empty() ) {
        named_color_undo = detail::named_color_registry_snapshot();
        for( const named_color_registration &entry : named_colors ) {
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

    if( !rotatable_symbols.empty() ) {
        rotatable_symbol_undo = detail::rotatable_symbol_registry_snapshot();
        for( const rotatable_symbol_registration &entry : rotatable_symbols ) {
            detail::rotatable_symbol_registry_set( entry.definition->symbols );
        }
    }

    for( const ascii_art_registration &entry : ascii_arts ) {
        const ascii_art_id id( entry.definition->id );
        ascii_art_undo.emplace_back(
            id, id.is_valid() ? std::optional<ascii_art>( id.obj() ) : std::nullopt );
        ascii_art native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.picture = entry.definition->lines;
        detail::ascii_art_registry().restore( native );
    }

    for( const limb_score_registration &entry : limb_scores ) {
        const limb_score_id id( entry.definition->id );
        limb_score_undo.emplace_back(
            id, id.is_valid() ? std::optional<limb_score>( id.obj() ) : std::nullopt );
        limb_score native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native._name = to_translation( entry.definition->name );
        native.wound_affect = entry.definition->affected_by_wounds;
        native.encumb_affect = entry.definition->affected_by_encumbrance;
        native.was_loaded = true;
        detail::limb_score_registry().restore( native );
    }

    if( !hit_ranges.empty() ) {
        auto &dispersion = Creature::even_good_hit_dispersion();
        hit_range_undo = dispersion;
        dispersion.clear();
        dispersion.reserve(
            hit_ranges.front().definition->even_good.size() );
        for( const std::int64_t value : hit_ranges.front().definition->even_good ) {
            dispersion.push_back(
                static_cast<int>( value ) );
        }
    }
}

void content_transaction::impl::apply_overmap_metadata()
{
    for( const overmap_land_use_code_registration &entry : overmap_land_use_codes ) {
        const overmap_land_use_code_id id( entry.definition->id );
        overmap_land_use_code_undo.emplace_back(
            id, id.is_valid() ? std::optional<overmap_land_use_code>( id.obj() ) :
            std::nullopt );
        const overmap_land_use_code_definition_data &source = *entry.definition;
        overmap_land_use_code native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.land_use_code = static_cast<int>( source.code );
        native.name = to_translation( source.name );
        native.detailed_definition = to_translation( source.description );
        native.symbol = source.symbol;
        native.color = color_from_string( source.color, report_color_error::no );
        detail::overmap_land_use_code_registry().restore( native );
    }

    for( const overmap_vision_registration &entry : overmap_visions ) {
        const oter_vision_id id( entry.definition->id );
        overmap_vision_undo.emplace_back(
            id, id.is_valid() ? std::optional<oter_vision>( id.obj() ) : std::nullopt );
        oter_vision native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        for( const overmap_vision_level_definition_data &source :
             entry.definition->levels ) {
            oter_vision::level level;
            level.blends_adjacent = source.blends_adjacent;
            if( !source.blends_adjacent ) {
                level.name = to_translation( source.name );
                level.symbol = source.symbol;
                level.color = color_from_string( source.color, report_color_error::no );
                level.looks_like = source.looks_like;
            }
            native.levels.push_back( std::move( level ) );
        }
        detail::overmap_vision_registry().restore( native );
    }
    if( !overmap_visions.empty() ) {
        detail::overmap_vision_registry().finalize();
    }

    for( const overmap_location_registration &entry : overmap_locations ) {
        const overmap_location_id id( entry.definition->id );
        overmap_location_undo.emplace_back(
            id, id.is_valid() ? std::optional<overmap_location>( id.obj() ) : std::nullopt );
        overmap_location native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        for( const std::string &terrain_id : entry.definition->terrains ) {
            native.terrains.insert( oter_type_str_id( terrain_id ) );
        }
        native.flags = entry.definition->terrain_flags;
        detail::overmap_location_registry().restore( native );
    }
    if( !overmap_locations.empty() ) {
        detail::overmap_location_registry().finalize();
        if( DynamicDataLoader::get_instance().is_data_finalized() ) {
            overmap_connections::finalize();
            overmap_specials::finalize_placement_caches();
        }
    }
}

void content_transaction::impl::apply_map_and_vehicle_spawns()
{
    for( const map_extra_collection_registration &entry : map_extra_collections ) {
        const map_extra_collection_id id( entry.definition->id );
        map_extra_collection_undo.emplace_back(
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
    if( !map_extra_collections.empty() ) {
        detail::map_extra_collection_registry().finalize();
    }

    for( const vehicle_group_registration &entry : vehicle_groups ) {
        const VehicleGroup *const previous =
            detail::vehicle_group_registry_find( entry.definition->id );
        vehicle_group_undo.emplace_back(
            entry.definition->id,
            previous ? std::optional<VehicleGroup>( *previous ) : std::nullopt );
        VehicleGroup native;
        for( const auto &[vehicle, weight] : entry.definition->entries ) {
            native.add_vehicle( vproto_id( vehicle ), static_cast<int>( weight ) );
        }
        detail::vehicle_group_registry_set( entry.definition->id, native );
    }

    for( const vehicle_placement_registration &entry : vehicle_placements ) {
        const VehiclePlacement *const previous =
            detail::vehicle_placement_registry_find( entry.definition->id );
        vehicle_placement_undo.emplace_back(
            entry.definition->id,
            previous ? std::optional<VehiclePlacement>( *previous ) : std::nullopt );
        VehiclePlacement native;
        for( const vehicle_placement_location_definition_data &location :
             entry.definition->locations ) {
            native.add(
                jmapgen_int( static_cast<int>( location.x_min ),
                             static_cast<int>( location.x_max ) ),
                jmapgen_int( static_cast<int>( location.y_min ),
                             static_cast<int>( location.y_max ) ),
                make_vehicle_facings( location.facings ) );
        }
        detail::vehicle_placement_registry_set( entry.definition->id, native );
    }

    for( const vehicle_spawn_registration &entry : vehicle_spawns ) {
        const VehicleSpawn *const previous =
            detail::vehicle_spawn_registry_find( entry.definition->id );
        vehicle_spawn_undo.emplace_back(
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
                native_location.emplace(
                    jmapgen_int( static_cast<int>( location.x_min ),
                                 static_cast<int>( location.x_max ) ),
                    jmapgen_int( static_cast<int>( location.y_min ),
                                 static_cast<int>( location.y_max ) ),
                    make_vehicle_facings( location.facings ) );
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
}

void content_transaction::impl::apply_fault_groups_and_explosion_lights()
{
    for( const fault_group_registration &entry : fault_groups ) {
        const fault_group_id id( entry.definition->id );
        fault_group_undo.emplace_back(
            id, id.is_valid() ? std::optional<fault_group>( id.obj() ) : std::nullopt );
        fault_group native;
        native.id = id;
        native.was_loaded = true;
        for( const auto &[fault, weight] : entry.definition->entries ) {
            native.fault_weighted_list.add( fault_id( fault ), static_cast<int>( weight ) );
        }
        detail::fault_group_registry().restore( native );
    }
    if( !fault_groups.empty() ) {
        detail::fault_group_registry().finalize();
    }

    for( const explosion_light_registration &entry : explosion_lights ) {
        const explosion_light_str_id id( entry.definition->id );
        explosion_light_undo.emplace_back(
            id, id.is_valid() ? std::optional<explosion_light>( id.obj() ) : std::nullopt );
        const explosion_light_definition_data &source = *entry.definition;
        explosion_light native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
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
    if( !explosion_lights.empty() ) {
        get_all_explosion_lights().finalize();
    }
}

void content_transaction::impl::apply_addictions_and_modifiers()
{
    for( const addiction_type_registration &entry : addiction_types ) {
        const addiction_id id( entry.definition->id );
        addiction_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<add_type>( id.obj() ) : std::nullopt );
        const addiction_type_definition_data &source = *entry.definition;
        add_type native;
        native.id = id;
        native.was_loaded = true;
        native._name = to_translation( source.name );
        native._type_name = to_translation( source.type_name );
        native._desc = to_translation( source.description );
        native._craving_morale = source.craving_morale.empty() ?
                                 morale_type::NULL_ID() : morale_type( source.craving_morale );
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
    if( !addiction_types.empty() ) {
        detail::addiction_type_registry().finalize();
    }

    for( const character_modifier_registration &entry : character_modifiers ) {
        const character_modifier_id id( entry.definition->id );
        character_modifier_undo.emplace_back(
            id, id.is_valid() ? std::optional<character_modifier>( id.obj() ) : std::nullopt );
        const character_modifier_definition_data &source = *entry.definition;
        character_modifier native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.desc = to_translation( source.description );
        native.modtype = source.operation == "add" ? character_modifier::ADD :
                         source.operation == "multiply" ? character_modifier::MULT :
                         character_modifier::NONE;
        native.builtin.clear();
        native.builtin_kind = character_modifier::builtin_fn::none;
        native.has_lua_evaluator = true;
        native.limbscores.clear();
        detail::character_modifier_registry().restore( native );
    }
    if( !character_modifiers.empty() ) {
        detail::character_modifier_registry().finalize();
    }
}

void content_transaction::impl::apply_core( std::string &error )
{
    if( !item_content.apply_phase(
            items_content_apply_phase::foundations, error ) ) {
        throw std::runtime_error( error );
    }
    apply_damage_metadata();
    if( !item_content.apply_phase(
            items_content_apply_phase::materials, error ) ) {
        throw std::runtime_error( error );
    }
    if( !item_content.apply_phase(
            items_content_apply_phase::catalogs, error ) ) {
        throw std::runtime_error( error );
    }
    if( !creatures.apply_phase(
            creatures_content_apply_phase::foundations, error ) ) {
        throw std::runtime_error( error );
    }
    apply_construction_and_vehicle_parts();
    apply_visual_and_combat_metadata();
    apply_overmap_metadata();

    apply_character_phase( character_content_apply_phase::profession, error );
    apply_character_phase( character_content_apply_phase::profession_group, error );
    apply_character_phase( character_content_apply_phase::widget, error );
    apply_character_phase( character_content_apply_phase::enchantment, error );
    apply_character_phase( character_content_apply_phase::bionic, error );
    apply_character_phase( character_content_apply_phase::spell, error );
    apply_character_phase( character_content_apply_phase::mission_definition, error );
    if( !creatures.apply_phase(
            creatures_content_apply_phase::mutation, error ) ) {
        throw std::runtime_error( error );
    }
    apply_character_phase( character_content_apply_phase::profession_item, error );

    apply_map_and_vehicle_spawns();
    apply_fault_groups_and_explosion_lights();
    if( !item_content.apply_phase(
            items_content_apply_phase::ammunition_effects, error ) ) {
        throw std::runtime_error( error );
    }
    apply_addictions_and_modifiers();
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
