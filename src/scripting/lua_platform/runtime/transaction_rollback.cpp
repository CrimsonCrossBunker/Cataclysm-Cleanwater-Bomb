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

void content_transaction::rollback()
{
    pimpl_->creatures.prepare_rollback(
        pimpl_->item_content.has_requirement_changes() ||
        !pimpl_->construction_requirement_undo.empty() );
    pimpl_->world.rollback();
    rollback_registry_undo( pimpl_->post_process_generator_undo,
    detail::post_process_generator_registry(), []() {
        detail::post_process_generator_registry().finalize();
    } );
    rollback_registry_undo( pimpl_->terrain_transform_undo,
    detail::ter_furn_transform_registry(), []() {
        detail::ter_furn_transform_registry().finalize();
    } );
    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::monster );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::recipes );

    rollback_registry_undo( pimpl_->clothing_mod_undo, detail::clothing_mod_registry(), []() {
        detail::refresh_clothing_mod_registry_cache();
    } );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::definitions );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::recipe_groups );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::wound_fix );

    for( auto it = pimpl_->construction_requirement_undo.rbegin();
         it != pimpl_->construction_requirement_undo.rend(); ++it ) {
        requirement_data::registry().erase( it->first );
        if( it->second ) {
            requirement_data::registry()[it->first] = *it->second;
        }
    }
    pimpl_->construction_requirement_undo.clear();
    pimpl_->item_content.rollback_phase( items_content_rollback_phase::requirements );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::disease_type );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::morale_type );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::weakpoint_set );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::monster_attack );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::field_type );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::body_graph );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::anatomy );

    rollback_registry_undo( pimpl_->attack_vector_undo, detail::attack_vector_registry(), []() {
        detail::refresh_attack_vector_registry();
    } );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::body_part );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::wound_type );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::sub_body_part );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::effect_type );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::behavior );

    rollback_registry_undo( pimpl_->harvest_undo, detail::harvest_list_registry() );

    rollback_registry_undo( pimpl_->harvest_drop_type_undo, detail::harvest_drop_type_registry() );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::item_groups );

    rollback_registry_undo( pimpl_->speed_description_undo, detail::speed_description_registry() );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::metadata );

    rollback_registry_undo( pimpl_->scenario_undo, detail::scenario_registry(), []() {
        detail::scenario_registry().finalize();
    } );

    for( auto it = pimpl_->vehicle_color_palette_undo.rbegin();
         it != pimpl_->vehicle_color_palette_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_color_palette_registry_set( *it->second );
        } else {
            detail::vehicle_color_palette_registry_erase( it->first );
        }
    }
    pimpl_->vehicle_color_palette_undo.clear();

    for( auto it = pimpl_->monster_group_undo.rbegin();
         it != pimpl_->monster_group_undo.rend(); ++it ) {
        MonsterGroupManager::RemovePlatformMonsterGroupLayer( it->first );
        auto &groups = MonsterGroupManager::Get_all_Groups();
        if( it->second ) {
            groups[it->first] = *it->second;
        } else {
            groups.erase( it->first );
        }
    }
    pimpl_->monster_group_undo.clear();

    rollback_registry_undo( pimpl_->overmap_connection_undo,
    detail::overmap_connection_registry(), []() {
        detail::overmap_connection_registry().finalize();
    } );

    pimpl_->character.rollback_phase( character_content_rollback_phase::movement_mode );
    pimpl_->character.rollback_phase( character_content_rollback_phase::magic_type );

    pimpl_->character.rollback_phase( character_content_rollback_phase::technique );
    pimpl_->character.rollback_phase( character_content_rollback_phase::martial_art );

    rollback_registry_undo( pimpl_->trap_undo, detail::trap_registry(), []() {
        detail::trap_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->construction_undo, detail::construction_registry() );

    rollback_registry_undo( pimpl_->furniture_undo, detail::furniture_registry(), []() {
        detail::furniture_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->terrain_undo, detail::terrain_registry() );

    rollback_registry_undo( pimpl_->gate_undo, detail::gate_registry(), []() {
        detail::gate_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->fault_undo, detail::fault_registry(), []() {
        detail::fault_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->fault_fix_undo, detail::fault_fix_registry(), []() {
        detail::fault_fix_registry().finalize();
    } );

    if( pimpl_->dream_undo != 0 ) {
        detail::truncate_dreams( pimpl_->dream_undo );
    }
    pimpl_->dream_undo = 0;

    for( auto it = pimpl_->achievement_undo.rbegin();
         it != pimpl_->achievement_undo.rend(); ++it ) {
        detail::erase_platform_achievement( it->str() );
    }
    if( !pimpl_->achievement_undo.empty() ) {
        detail::finalize_platform_achievements();
    }
    pimpl_->achievement_undo.clear();

    for( auto it = pimpl_->blacklist_undo.rbegin();
         it != pimpl_->blacklist_undo.rend(); ++it ) {
        if( it->kind == "trait" ) {
            detail::erase_platform_trait_blacklist( it->entries );
        } else if( it->kind == "profession" ) {
            detail::erase_platform_profession_blacklist( *it );
        } else {
            detail::erase_platform_savegame_blacklist( *it );
        }
    }
    pimpl_->blacklist_undo.clear();

    if( pimpl_->monster_filter_undo ) {
        detail::restore_platform_monster_filter( std::move( *pimpl_->monster_filter_undo ) );
        pimpl_->monster_filter_undo.reset();
    }

    if( pimpl_->item_blacklist_undo ) {
        detail::truncate_platform_item_blacklist( *pimpl_->item_blacklist_undo );
    }
    pimpl_->item_blacklist_undo.reset();
    if( pimpl_->scenario_blacklist_undo ) {
        detail::truncate_platform_scenario_blacklist( *pimpl_->scenario_blacklist_undo );
    }
    pimpl_->scenario_blacklist_undo.reset();

    rollback_registry_undo( pimpl_->map_extra_undo, detail::map_extra_registry(), []() {
        detail::map_extra_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->weather_generator_undo, detail::weather_generator_registry(), []() {
        detail::weather_generator_registry().finalize();
    } );

    for( auto it = pimpl_->trait_group_undo.rbegin();
         it != pimpl_->trait_group_undo.rend(); ++it ) {
        detail::erase_platform_trait_group( *it );
    }
    pimpl_->trait_group_undo.clear();

    if( pimpl_->monster_adjustment_undo != 0 ) {
        detail::truncate_platform_monster_adjustments(
            pimpl_->monster_adjustment_undo );
    }
    pimpl_->monster_adjustment_undo = 0;

    for( auto it = pimpl_->shopkeeper_undo.rbegin();
         it != pimpl_->shopkeeper_undo.rend(); ++it ) {
        if( it->first == "blacklist" ) {
            detail::shopkeeper_blacklist_registry().erase(
                shopkeeper_blacklist_id( it->second.value_or( "" ) ) );
        } else if( it->first == "whitelist" ) {
            detail::shopkeeper_whitelist_registry().erase(
                shopkeeper_whitelist_id( it->second.value_or( "" ) ) );
        } else {
            detail::shopkeeper_cons_rates_registry().erase(
                shopkeeper_cons_rates_id( it->second.value_or( "" ) ) );
        }
    }
    pimpl_->shopkeeper_undo.clear();

    for( auto it = pimpl_->migration_undo.rbegin();
         it != pimpl_->migration_undo.rend(); ++it ) {
        if( it->kind == "bionic" ) {
            detail::erase_platform_bionic_migration( *it );
        } else if( it->kind == "effect" ) {
            detail::erase_platform_effect_migration( *it );
        } else if( it->kind == "proficiency" ) {
            detail::erase_platform_proficiency_migration( *it );
        } else if( it->kind == "vehicle_part" ) {
            detail::erase_platform_vpart_migration( *it );
        } else if( it->kind == "var" ) {
            detail::erase_platform_var_migration( *it );
        } else if( it->kind == "oter" ) {
            detail::erase_platform_oter_migration( *it );
        } else if( it->kind == "overmap_special" ) {
            detail::overmap_special_migration_registry().erase(
                overmap_special_migration_id( it->from_id ) );
        } else {
            detail::erase_platform_savegame_migration( *it );
        }
    }
    pimpl_->migration_undo.clear();


    pimpl_->presentation.rollback();

    rollback_registry_undo( pimpl_->relic_procgen_undo, detail::relic_procgen_registry(), []() {
        detail::relic_procgen_registry().finalize();
    } );

    for( auto it = pimpl_->event_statistic_undo.rbegin();
         it != pimpl_->event_statistic_undo.rend(); ++it ) {
        detail::restore_event_statistic( it->first, it->second );
    }
    if( !pimpl_->event_statistic_undo.empty() ) {
        detail::finalize_event_statistics();
    }
    pimpl_->event_statistic_undo.clear();

    for( auto it = pimpl_->event_transformation_undo.rbegin();
         it != pimpl_->event_transformation_undo.rend(); ++it ) {
        detail::restore_event_transformation( it->first, it->second );
    }
    if( !pimpl_->event_transformation_undo.empty() ) {
        detail::finalize_event_transformations();
    }
    pimpl_->event_transformation_undo.clear();

    rollback_registry_undo( pimpl_->weather_type_undo, detail::weather_type_registry(), []() {
        detail::weather_type_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->climbing_aid_undo, detail::climbing_aid_registry(), []() {
        detail::refresh_climbing_aid_registry();
    } );

    rollback_registry_undo( pimpl_->start_location_undo, detail::start_location_registry(), []() {
        detail::start_location_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->character_modifier_undo,
    detail::character_modifier_registry(), []() {
        detail::character_modifier_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->addiction_type_undo, detail::addiction_type_registry(), []() {
        detail::addiction_type_registry().finalize();
    } );

    pimpl_->item_content.rollback_phase(
        items_content_rollback_phase::ammunition_effects );

    rollback_registry_undo( pimpl_->explosion_light_undo, get_all_explosion_lights(), []() {
        get_all_explosion_lights().finalize();
    } );

    rollback_registry_undo( pimpl_->fault_group_undo, detail::fault_group_registry(), []() {
        detail::fault_group_registry().finalize();
    } );

    for( auto it = pimpl_->vehicle_spawn_undo.rbegin();
         it != pimpl_->vehicle_spawn_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_spawn_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_spawn_registry_erase( it->first );
        }
    }
    pimpl_->vehicle_spawn_undo.clear();

    for( auto it = pimpl_->vehicle_placement_undo.rbegin();
         it != pimpl_->vehicle_placement_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_placement_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_placement_registry_erase( it->first );
        }
    }
    pimpl_->vehicle_placement_undo.clear();

    for( auto it = pimpl_->vehicle_group_undo.rbegin();
         it != pimpl_->vehicle_group_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_group_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_group_registry_erase( it->first );
        }
    }
    pimpl_->vehicle_group_undo.clear();

    rollback_registry_undo( pimpl_->map_extra_collection_undo,
    detail::map_extra_collection_registry(), []() {
        detail::map_extra_collection_registry().finalize();
    } );

    pimpl_->worldgen.rollback();

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::mutation );

    pimpl_->character.rollback_phase( character_content_rollback_phase::mission_definition );
    pimpl_->character.rollback_phase( character_content_rollback_phase::spell );
    pimpl_->character.rollback_phase( character_content_rollback_phase::bionic );
    pimpl_->character.rollback_phase( character_content_rollback_phase::enchantment );
    pimpl_->character.rollback_phase( character_content_rollback_phase::widget );
    pimpl_->character.rollback_phase( character_content_rollback_phase::profession_group );
    pimpl_->character.rollback_phase( character_content_rollback_phase::profession );
    pimpl_->character.rollback_phase( character_content_rollback_phase::profession_item );

    rollback_registry_undo( pimpl_->overmap_location_undo, detail::overmap_location_registry(), []() {
        detail::overmap_location_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->overmap_vision_undo, detail::overmap_vision_registry(), []() {
        detail::overmap_vision_registry().finalize();
    } );

    rollback_registry_undo( pimpl_->overmap_land_use_code_undo,
                            detail::overmap_land_use_code_registry() );

    if( pimpl_->hit_range_undo ) {
        Creature::dispersion_for_even_chance_of_good_hit = *pimpl_->hit_range_undo;
        pimpl_->hit_range_undo.reset();
    }

    rollback_registry_undo( pimpl_->limb_score_undo, detail::limb_score_registry() );

    rollback_registry_undo( pimpl_->ascii_art_undo, detail::ascii_art_registry() );

    if( pimpl_->rotatable_symbol_undo ) {
        detail::rotatable_symbol_registry_restore( *pimpl_->rotatable_symbol_undo );
        pimpl_->rotatable_symbol_undo.reset();
    }

    if( pimpl_->named_color_undo ) {
        detail::named_color_registry_restore( *pimpl_->named_color_undo );
        pimpl_->named_color_undo.reset();
    }

    rollback_registry_undo( pimpl_->mood_face_undo, detail::mood_face_registry() );

    for( auto it = pimpl_->vehicle_part_category_undo.rbegin();
         it != pimpl_->vehicle_part_category_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_part_category_registry_set( *it->second );
        } else {
            detail::vehicle_part_category_registry_erase( it->first );
        }
    }
    if( !pimpl_->vehicle_part_category_undo.empty() ) {
        detail::vehicle_part_category_registry_finalize();
    }
    pimpl_->vehicle_part_category_undo.clear();

    rollback_registry_undo( pimpl_->vehicle_part_location_undo,
                            detail::vehicle_part_location_registry() );

    rollback_registry_undo( pimpl_->construction_group_undo, detail::construction_group_registry() );

    rollback_registry_undo( pimpl_->construction_category_undo,
                            detail::construction_category_registry() );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::mutation_category );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::connect_group );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::mutation_type );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::monster_faction );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::emission );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::species );

    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::monster_flag );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::catalogs );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::materials );

    rollback_registry_undo( pimpl_->damage_info_order_undo, detail::damage_info_order_registry(), []() {
        detail::refresh_damage_info_order_registry();
    } );

    rollback_registry_undo( pimpl_->bash_damage_profile_undo, detail::bash_damage_profile_registry() );

    pimpl_->item_content.rollback_phase( items_content_rollback_phase::foundations );
    pimpl_->creatures.rollback_phase( creatures_content_rollback_phase::finalize );
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    pimpl_->token->lifecycle = runtime_detail::handle_lifecycle::discarded;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
