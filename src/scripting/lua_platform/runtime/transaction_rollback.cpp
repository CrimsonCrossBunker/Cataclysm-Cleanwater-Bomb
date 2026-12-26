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

#include "domains/worldgen/omdata_specials.h"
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

void content_transaction::impl::rollback_world_and_creatures()
{
    creatures.prepare_rollback(
        item_content.has_requirement_changes() ||
        !construction_requirement_undo.empty() );
    world.rollback();
    rollback_registry_undo( post_process_generator_undo,
    detail::post_process_generator_registry(), []() {
        detail::post_process_generator_registry().finalize();
    } );
    rollback_registry_undo( terrain_transform_undo,
    detail::ter_furn_transform_registry(), []() {
        detail::ter_furn_transform_registry().finalize();
    } );
    creatures.rollback_phase( creatures_content_rollback_phase::monster );

    item_content.rollback_phase( items_content_rollback_phase::recipes );

    rollback_registry_undo( clothing_mod_undo, detail::clothing_mod_registry(), []() {
        detail::refresh_clothing_mod_registry_cache();
    } );

    item_content.rollback_phase( items_content_rollback_phase::definitions );
    item_content.rollback_phase( items_content_rollback_phase::recipe_groups );
    creatures.rollback_phase( creatures_content_rollback_phase::wound_fix );

    for( auto it = construction_requirement_undo.rbegin();
         it != construction_requirement_undo.rend(); ++it ) {
        requirement_data::registry().erase( it->first );
        if( it->second ) {
            requirement_data::registry()[it->first] = *it->second;
        }
    }
    construction_requirement_undo.clear();
    item_content.rollback_phase( items_content_rollback_phase::requirements );

    creatures.rollback_phase( creatures_content_rollback_phase::disease_type );
    creatures.rollback_phase( creatures_content_rollback_phase::morale_type );
    creatures.rollback_phase( creatures_content_rollback_phase::weakpoint_set );
    creatures.rollback_phase( creatures_content_rollback_phase::monster_attack );
    creatures.rollback_phase( creatures_content_rollback_phase::field_type );
    creatures.rollback_phase( creatures_content_rollback_phase::body_graph );
    creatures.rollback_phase( creatures_content_rollback_phase::anatomy );

    rollback_registry_undo( attack_vector_undo, detail::attack_vector_registry(), []() {
        detail::refresh_attack_vector_registry();
    } );

    creatures.rollback_phase( creatures_content_rollback_phase::body_part );
    creatures.rollback_phase( creatures_content_rollback_phase::wound_type );
    creatures.rollback_phase( creatures_content_rollback_phase::sub_body_part );
    creatures.rollback_phase( creatures_content_rollback_phase::effect_type );
    creatures.rollback_phase( creatures_content_rollback_phase::behavior );

    rollback_registry_undo( harvest_undo, detail::harvest_list_registry() );
    rollback_registry_undo( harvest_drop_type_undo, detail::harvest_drop_type_registry() );
    item_content.rollback_phase( items_content_rollback_phase::item_groups );
    rollback_registry_undo( speed_description_undo, detail::speed_description_registry() );
    item_content.rollback_phase( items_content_rollback_phase::metadata );

    rollback_registry_undo( scenario_undo, detail::scenario_registry(), []() {
        detail::scenario_registry().finalize();
    } );
}

void content_transaction::impl::rollback_groups_and_structures()
{
    for( auto it = vehicle_color_palette_undo.rbegin();
         it != vehicle_color_palette_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_color_palette_registry_set( *it->second );
        } else {
            detail::vehicle_color_palette_registry_erase( it->first );
        }
    }
    vehicle_color_palette_undo.clear();

    for( auto it = monster_group_undo.rbegin();
         it != monster_group_undo.rend(); ++it ) {
        MonsterGroupManager::RemovePlatformMonsterGroupLayer( it->first );
        auto &groups = MonsterGroupManager::Get_all_Groups();
        if( it->second ) {
            groups[it->first] = *it->second;
        } else {
            groups.erase( it->first );
        }
    }
    monster_group_undo.clear();

    rollback_registry_undo( overmap_connection_undo,
    detail::overmap_connection_registry(), []() {
        detail::overmap_connection_registry().finalize();
    } );

    character.rollback_phase( character_content_rollback_phase::movement_mode );
    character.rollback_phase( character_content_rollback_phase::magic_type );
    character.rollback_phase( character_content_rollback_phase::technique );
    character.rollback_phase( character_content_rollback_phase::martial_art );

    rollback_registry_undo( trap_undo, detail::trap_registry(), []() {
        detail::trap_registry().finalize();
    } );
    rollback_registry_undo( construction_undo, detail::construction_registry() );
    rollback_registry_undo( furniture_undo, detail::furniture_registry(), []() {
        detail::furniture_registry().finalize();
    } );
    rollback_registry_undo( terrain_undo, detail::terrain_registry() );
    rollback_registry_undo( gate_undo, detail::gate_registry(), []() {
        detail::gate_registry().finalize();
    } );
    rollback_registry_undo( fault_undo, detail::fault_registry(), []() {
        detail::fault_registry().finalize();
    } );
    rollback_registry_undo( fault_fix_undo, detail::fault_fix_registry(), []() {
        detail::fault_fix_registry().finalize();
    } );

    if( dream_undo != 0 ) {
        detail::truncate_dreams( dream_undo );
    }
    dream_undo = 0;

    for( auto it = achievement_undo.rbegin();
         it != achievement_undo.rend(); ++it ) {
        detail::erase_platform_achievement( it->str() );
    }
    if( !achievement_undo.empty() ) {
        detail::finalize_platform_achievements();
    }
    achievement_undo.clear();

    for( auto it = blacklist_undo.rbegin();
         it != blacklist_undo.rend(); ++it ) {
        if( it->kind == "trait" ) {
            detail::erase_platform_trait_blacklist( it->entries );
        } else if( it->kind == "profession" ) {
            detail::erase_platform_profession_blacklist( *it );
        } else {
            detail::erase_platform_savegame_blacklist( *it );
        }
    }
    blacklist_undo.clear();

    if( monster_filter_undo ) {
        detail::restore_platform_monster_filter( std::move( *monster_filter_undo ) );
        monster_filter_undo.reset();
    }
    if( item_blacklist_undo ) {
        detail::truncate_platform_item_blacklist( *item_blacklist_undo );
    }
    item_blacklist_undo.reset();
    if( scenario_blacklist_undo ) {
        detail::truncate_platform_scenario_blacklist( *scenario_blacklist_undo );
    }
    scenario_blacklist_undo.reset();
}

void content_transaction::impl::rollback_filters_migrations_and_events()
{
    rollback_registry_undo( map_extra_undo, detail::map_extra_registry(), []() {
        detail::map_extra_registry().finalize();
    } );
    rollback_registry_undo( weather_generator_undo, detail::weather_generator_registry(), []() {
        detail::weather_generator_registry().finalize();
    } );

    for( auto it = trait_group_undo.rbegin();
         it != trait_group_undo.rend(); ++it ) {
        detail::erase_platform_trait_group( *it );
    }
    trait_group_undo.clear();

    if( monster_adjustment_undo != 0 ) {
        detail::truncate_platform_monster_adjustments(
            monster_adjustment_undo );
    }
    monster_adjustment_undo = 0;

    for( auto it = shopkeeper_undo.rbegin();
         it != shopkeeper_undo.rend(); ++it ) {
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
    shopkeeper_undo.clear();

    for( auto it = migration_undo.rbegin();
         it != migration_undo.rend(); ++it ) {
        if( it->kind == "bionic" ) {
            detail::erase_platform_bionic_migration( *it );
        } else if( it->kind == "effect" ) {
            detail::erase_platform_effect_migration( *it );
        } else if( it->kind == "proficiency" ) {
            detail::erase_platform_proficiency_migration( *it );
        } else if( it->kind == "vehicle_part" ) {
            detail::erase_platform_vpart_migration( *it );
        } else if( it->kind == "var" ) {
            detail::erase_platform_var_migration( applied_var_world_, *it );
        } else if( it->kind == "oter" ) {
            detail::erase_platform_oter_migration( *it );
        } else if( it->kind == "overmap_special" ) {
            detail::overmap_special_migration_registry().erase(
                overmap_special_migration_id( it->from_id ) );
        } else {
            detail::erase_platform_savegame_migration( *it );
        }
    }
    migration_undo.clear();
    applied_var_world_ = nullptr;

    presentation.rollback();

    rollback_registry_undo( relic_procgen_undo, detail::relic_procgen_registry(), []() {
        detail::relic_procgen_registry().finalize();
    } );

    for( auto it = event_statistic_undo.rbegin();
         it != event_statistic_undo.rend(); ++it ) {
        detail::restore_event_statistic( it->first, it->second );
    }
    if( !event_statistic_undo.empty() ) {
        detail::finalize_event_statistics();
    }
    event_statistic_undo.clear();

    for( auto it = event_transformation_undo.rbegin();
         it != event_transformation_undo.rend(); ++it ) {
        detail::restore_event_transformation( it->first, it->second );
    }
    if( !event_transformation_undo.empty() ) {
        detail::finalize_event_transformations();
    }
    event_transformation_undo.clear();

    rollback_registry_undo( weather_type_undo, detail::weather_type_registry(), []() {
        detail::weather_type_registry().finalize();
    } );
    rollback_registry_undo( climbing_aid_undo, detail::climbing_aid_registry(), []() {
        detail::refresh_climbing_aid_registry();
    } );
    rollback_registry_undo( start_location_undo, detail::start_location_registry(), []() {
        detail::start_location_registry().finalize();
    } );
    rollback_registry_undo( character_modifier_undo,
    detail::character_modifier_registry(), []() {
        detail::character_modifier_registry().finalize();
    } );
    rollback_registry_undo( addiction_type_undo, detail::addiction_type_registry(), []() {
        detail::addiction_type_registry().finalize();
    } );
}

void content_transaction::impl::rollback_vehicles_and_worldgen()
{
    item_content.rollback_phase(
        items_content_rollback_phase::ammunition_effects );

    rollback_registry_undo( explosion_light_undo, get_all_explosion_lights(), []() {
        get_all_explosion_lights().finalize();
    } );
    rollback_registry_undo( fault_group_undo, detail::fault_group_registry(), []() {
        detail::fault_group_registry().finalize();
    } );

    for( auto it = vehicle_spawn_undo.rbegin();
         it != vehicle_spawn_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_spawn_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_spawn_registry_erase( it->first );
        }
    }
    vehicle_spawn_undo.clear();

    for( auto it = vehicle_placement_undo.rbegin();
         it != vehicle_placement_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_placement_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_placement_registry_erase( it->first );
        }
    }
    vehicle_placement_undo.clear();

    for( auto it = vehicle_group_undo.rbegin();
         it != vehicle_group_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_group_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_group_registry_erase( it->first );
        }
    }
    vehicle_group_undo.clear();

    rollback_registry_undo( map_extra_collection_undo,
    detail::map_extra_collection_registry(), []() {
        detail::map_extra_collection_registry().finalize();
    } );

    worldgen.rollback();
    creatures.rollback_phase( creatures_content_rollback_phase::mutation );

    character.rollback_phase( character_content_rollback_phase::mission_definition );
    character.rollback_phase( character_content_rollback_phase::spell );
    character.rollback_phase( character_content_rollback_phase::bionic );
    character.rollback_phase( character_content_rollback_phase::enchantment );
    character.rollback_phase( character_content_rollback_phase::widget );
    character.rollback_phase( character_content_rollback_phase::profession_group );
    character.rollback_phase( character_content_rollback_phase::profession );
    character.rollback_phase( character_content_rollback_phase::profession_item );

    const bool rebuilt_locations = !overmap_location_undo.empty();
    rollback_registry_undo( overmap_location_undo, detail::overmap_location_registry(), []() {
        detail::overmap_location_registry().finalize();
    } );
    if( rebuilt_locations && DynamicDataLoader::get_instance().is_data_finalized() ) {
        overmap_connections::finalize();
        overmap_specials::finalize_placement_caches();
    }
    rollback_registry_undo( overmap_vision_undo, detail::overmap_vision_registry(), []() {
        detail::overmap_vision_registry().finalize();
    } );
    rollback_registry_undo( overmap_land_use_code_undo,
                            detail::overmap_land_use_code_registry() );

    if( hit_range_undo ) {
        Creature::even_good_hit_dispersion() = *hit_range_undo;
        hit_range_undo.reset();
    }
    rollback_registry_undo( limb_score_undo, detail::limb_score_registry() );
    rollback_registry_undo( ascii_art_undo, detail::ascii_art_registry() );

    if( rotatable_symbol_undo ) {
        detail::rotatable_symbol_registry_restore( *rotatable_symbol_undo );
        rotatable_symbol_undo.reset();
    }
    if( named_color_undo ) {
        detail::named_color_registry_restore( *named_color_undo );
        named_color_undo.reset();
    }
    rollback_registry_undo( mood_face_undo, detail::mood_face_registry() );
}

void content_transaction::impl::rollback_catalogs_and_foundations()
{
    for( auto it = vehicle_part_category_undo.rbegin();
         it != vehicle_part_category_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_part_category_registry_set( *it->second );
        } else {
            detail::vehicle_part_category_registry_erase( it->first );
        }
    }
    if( !vehicle_part_category_undo.empty() ) {
        detail::vehicle_part_category_registry_finalize();
    }
    vehicle_part_category_undo.clear();

    rollback_registry_undo( vehicle_part_location_undo,
                            detail::vehicle_part_location_registry() );
    rollback_registry_undo( construction_group_undo, detail::construction_group_registry() );
    rollback_registry_undo( construction_category_undo,
                            detail::construction_category_registry() );

    creatures.rollback_phase( creatures_content_rollback_phase::mutation_category );
    creatures.rollback_phase( creatures_content_rollback_phase::connect_group );
    creatures.rollback_phase( creatures_content_rollback_phase::mutation_type );
    creatures.rollback_phase( creatures_content_rollback_phase::monster_faction );
    creatures.rollback_phase( creatures_content_rollback_phase::emission );
    creatures.rollback_phase( creatures_content_rollback_phase::species );
    creatures.rollback_phase( creatures_content_rollback_phase::monster_flag );

    item_content.rollback_phase( items_content_rollback_phase::catalogs );
    item_content.rollback_phase( items_content_rollback_phase::materials );

    rollback_registry_undo( damage_info_order_undo, detail::damage_info_order_registry(), []() {
        detail::refresh_damage_info_order_registry();
    } );
    rollback_registry_undo( bash_damage_profile_undo, detail::bash_damage_profile_registry() );

    item_content.rollback_phase( items_content_rollback_phase::foundations );
    creatures.rollback_phase( creatures_content_rollback_phase::finalize );
    applied = false;
    finalization_validated = false;
    token->lifecycle = runtime_detail::handle_lifecycle::discarded;
}

void content_transaction::rollback()
{
    pimpl_->rollback_world_and_creatures();
    pimpl_->rollback_groups_and_structures();
    pimpl_->rollback_filters_migrations_and_events();
    pimpl_->rollback_vehicles_and_worldgen();
    pimpl_->rollback_catalogs_and_foundations();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
