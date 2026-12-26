#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/dialogue/dialogue.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/scenario.h"
#include "domains/systems/shop_cons_rate.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/character/skill.h"
#include "domains/dialogue/speech.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/translation.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_palette.h"

namespace cata::lua_platform::detail
{

namespace
{

ccb::domains::registries::PlatformMigrationData to_domain_migration(
    const platform_migration_data &value )
{
    return ccb::domains::registries::PlatformMigrationData{
        value.kind, value.from_id, value.to_id, value.registered
    };
}

ccb::domains::registries::PlatformBlacklistData to_domain_blacklist(
    const platform_blacklist_data &value )
{
    return ccb::domains::registries::PlatformBlacklistData{
        value.kind, value.whitelist, value.entries, value.registered,
        value.exclusive, value.categories, value.species
    };
}

ccb::domains::registries::NamedColorNativeDefinition to_domain_color(
    const named_color_native_definition &value )
{
    return ccb::domains::registries::NamedColorNativeDefinition{
        value.name, value.red, value.green, value.blue, value.alpha
    };
}

ccb::domains::registries::ProfessionItemSubstitutionNativeRequirement to_domain_sub_req(
    const profession_item_substitution_native_requirement &req )
{
    return ccb::domains::registries::ProfessionItemSubstitutionNativeRequirement{
        req.present, req.absent
    };
}

profession_item_substitution_native_requirement from_domain_sub_req(
    const ccb::domains::registries::ProfessionItemSubstitutionNativeRequirement &req )
{
    return profession_item_substitution_native_requirement{ req.present, req.absent };
}

ccb::domains::registries::ProfessionItemSubstitutionNativeEntry to_domain_sub_entry(
    const profession_item_substitution_native_entry &entry )
{
    ccb::domains::registries::ProfessionItemSubstitutionNativeEntry out;
    out.item = entry.item;
    out.rules.reserve( entry.rules.size() );
    for( const profession_item_substitution_native_rule &rule : entry.rules ) {
        ccb::domains::registries::ProfessionItemSubstitutionNativeRule dst_rule;
        dst_rule.requirements = to_domain_sub_req( rule.requirements );
        dst_rule.replacements.reserve( rule.replacements.size() );
        for( const profession_item_substitution_native_replacement &rep : rule.replacements ) {
            dst_rule.replacements.push_back(
            ccb::domains::registries::ProfessionItemSubstitutionNativeReplacement{
                rep.item, rep.ratio
            } );
        }
        out.rules.push_back( std::move( dst_rule ) );
    }
    return out;
}

ccb::domains::registries::ProfessionItemBonusNativeEntry to_domain_bonus_entry(
    const profession_item_bonus_native_entry &entry )
{
    ccb::domains::registries::ProfessionItemBonusNativeEntry out;
    out.group = entry.group;
    out.requirements.reserve( entry.requirements.size() );
    for( const auto &req : entry.requirements ) {
        out.requirements.push_back( to_domain_sub_req( req ) );
    }
    return out;
}

recipe_group_native_definition from_domain_recipe_group(
    const ccb::domains::registries::RecipeGroupNativeDefinition &src )
{
    recipe_group_native_definition out;
    out.id = src.id;
    out.building_type = src.building_type;
    out.sources.reserve( src.sources.size() );
    for( const auto &[source_id, source_mod] : src.sources ) {
        out.sources.emplace_back( source_id, mod_id( source_mod ) );
    }
    out.recipes.reserve( src.recipes.size() );
    for( const ccb::domains::registries::RecipeGroupRecipeDefinition &rec : src.recipes ) {
        recipe_group_recipe_definition dst_rec;
        dst_rec.id = rec.id;
        dst_rec.description = rec.description ? *rec.description : translation();
        dst_rec.overmap_terrains.reserve( rec.overmap_terrains.size() );
        for( const ccb::domains::registries::RecipeGroupTerrainDefinition &ter : rec.overmap_terrains ) {
            dst_rec.overmap_terrains.push_back( recipe_group_terrain_definition{
                ter.overmap_terrain, ter.match_type, ter.parameters
            } );
        }
        out.recipes.push_back( std::move( dst_rec ) );
    }
    return out;
}

ccb::domains::registries::RecipeGroupNativeDefinition to_domain_recipe_group(
    const recipe_group_native_definition &src )
{
    ccb::domains::registries::RecipeGroupNativeDefinition out;
    out.id = src.id;
    out.building_type = src.building_type;
    out.sources.reserve( src.sources.size() );
    for( const auto &[source_id, source_mod] : src.sources ) {
        out.sources.emplace_back( source_id, source_mod.str() );
    }
    out.recipes.reserve( src.recipes.size() );
    for( const recipe_group_recipe_definition &rec : src.recipes ) {
        ccb::domains::registries::RecipeGroupRecipeDefinition dst_rec;
        dst_rec.id = rec.id;
        dst_rec.description = std::make_shared<translation>( rec.description );
        dst_rec.overmap_terrains.reserve( rec.overmap_terrains.size() );
        for( const recipe_group_terrain_definition &ter : rec.overmap_terrains ) {
            dst_rec.overmap_terrains.push_back( ccb::domains::registries::RecipeGroupTerrainDefinition{
                ter.overmap_terrain, ter.match_type, ter.parameters
            } );
        }
        out.recipes.push_back( std::move( dst_rec ) );
    }
    return out;
}

} // namespace

std::vector<named_color_native_definition> named_color_registry_snapshot()
{
    const std::vector<ccb::domains::registries::NamedColorNativeDefinition> src =
        ccb::domains::registries::named_color_registry_snapshot();
    std::vector<named_color_native_definition> out;
    out.reserve( src.size() );
    for( const ccb::domains::registries::NamedColorNativeDefinition &c : src ) {
        out.push_back( named_color_native_definition{
            c.name, c.red, c.green, c.blue, c.alpha
        } );
    }
    return out;
}

bool named_color_registry_contains( const std::string &name )
{
    return ccb::domains::registries::named_color_registry_contains( name );
}
bool named_color_registry_color_in_use( const named_color_native_definition &value,
                                        const std::string &except_name )
{
    return ccb::domains::registries::named_color_registry_color_in_use(
               to_domain_color( value ), except_name );
}

void named_color_registry_set( const named_color_native_definition &value )
{
    ccb::domains::registries::named_color_registry_set( to_domain_color( value ) );
}
void named_color_registry_restore( const std::vector<named_color_native_definition> &snapshot )
{
    std::vector<ccb::domains::registries::NamedColorNativeDefinition> dst;
    dst.reserve( snapshot.size() );
    for( const named_color_native_definition &c : snapshot ) {
        dst.push_back( to_domain_color( c ) );
    }
    ccb::domains::registries::named_color_registry_restore( dst );
}

generic_factory<npc_class> &npc_class_registry()
{
    return ccb::domains::registries::npc_class_registry();
}
generic_factory<map_data_summary> &omt_placeholder_registry()
{
    return ccb::domains::registries::omt_placeholder_registry();
}

generic_factory<overmap_connection> &overmap_connection_registry()
{
    return ccb::domains::registries::overmap_connection_registry();
}
generic_factory<overmap_land_use_code> &overmap_land_use_code_registry()
{
    return ccb::domains::registries::overmap_land_use_code_registry();
}

generic_factory<overmap_location> &overmap_location_registry()
{
    return ccb::domains::registries::overmap_location_registry();
}
generic_factory<overmap_special_migration> &overmap_special_migration_registry()
{
    return ccb::domains::registries::overmap_special_migration_registry();
}

std::vector<std::pair<std::string, std::string>> overmap_special_migration_snapshot()
{
    return ccb::domains::registries::overmap_special_migration_snapshot();
}
generic_factory<overmap_special> &overmap_special_registry()
{
    return ccb::domains::registries::overmap_special_registry();
}

generic_factory<oter_t> &overmap_terrain_registry()
{
    return ccb::domains::registries::overmap_terrain_registry();
}
bool overmap_terrain_type_is_pending( const std::string_view id )
{
    return ccb::domains::registries::overmap_terrain_type_is_pending( id );
}

generic_factory<oter_type_t> &overmap_terrain_type_registry()
{
    return ccb::domains::registries::overmap_terrain_type_registry();
}
generic_factory<oter_vision> &overmap_vision_registry()
{
    return ccb::domains::registries::overmap_vision_registry();
}

generic_factory<pp_generator> &post_process_generator_registry()
{
    return ccb::domains::registries::post_process_generator_registry();
}
generic_factory<profession_group> &profession_group_registry()
{
    return ccb::domains::registries::profession_group_registry();
}

generic_factory<profession> &profession_registry()
{
    return ccb::domains::registries::profession_registry();
}
void insert_platform_profession_blacklist( const platform_blacklist_data &value )
{
    ccb::domains::registries::insert_platform_profession_blacklist( to_domain_blacklist( value ) );
}

void erase_platform_profession_blacklist( const platform_blacklist_data &value )
{
    ccb::domains::registries::erase_platform_profession_blacklist( to_domain_blacklist( value ) );
}
profession_item_substitution_native_snapshot profession_item_substitution_registry_snapshot()
{
    const ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot src =
        ccb::domains::registries::profession_item_substitution_registry_snapshot();
    profession_item_substitution_native_snapshot out;
    out.substitutions.reserve( src.substitutions.size() );
    for( const auto &entry : src.substitutions ) {
        profession_item_substitution_native_entry dst_entry;
        dst_entry.item = entry.item;
        dst_entry.rules.reserve( entry.rules.size() );
        for( const auto &rule : entry.rules ) {
            profession_item_substitution_native_rule dst_rule;
            dst_rule.requirements = from_domain_sub_req( rule.requirements );
            dst_rule.replacements.reserve( rule.replacements.size() );
            for( const auto &rep : rule.replacements ) {
                dst_rule.replacements.push_back(
                    profession_item_substitution_native_replacement{ rep.item, rep.ratio } );
            }
            dst_entry.rules.push_back( std::move( dst_rule ) );
        }
        out.substitutions.push_back( std::move( dst_entry ) );
    }
    out.bonuses.reserve( src.bonuses.size() );
    for( const auto &bonus : src.bonuses ) {
        profession_item_bonus_native_entry dst_bonus;
        dst_bonus.group = bonus.group;
        dst_bonus.requirements.reserve( bonus.requirements.size() );
        for( const auto &req : bonus.requirements ) {
            dst_bonus.requirements.push_back( from_domain_sub_req( req ) );
        }
        out.bonuses.push_back( std::move( dst_bonus ) );
    }
    return out;
}

bool profession_item_substitution_registry_contains( const std::string &item )
{
    return ccb::domains::registries::profession_item_substitution_registry_contains( item );
}
bool profession_item_bonus_registry_contains( const std::string &group )
{
    return ccb::domains::registries::profession_item_bonus_registry_contains( group );
}

void profession_item_substitution_registry_set(
    const profession_item_substitution_native_entry &entry )
{
    ccb::domains::registries::profession_item_substitution_registry_set(
        to_domain_sub_entry( entry ) );
}

void profession_item_bonus_registry_set( const profession_item_bonus_native_entry &entry )
{
    ccb::domains::registries::profession_item_bonus_registry_set( to_domain_bonus_entry( entry ) );
}
void profession_item_substitution_registry_restore(
    const profession_item_substitution_native_snapshot &snapshot )
{
    ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot dst;
    dst.substitutions.reserve( snapshot.substitutions.size() );
    for( const auto &entry : snapshot.substitutions ) {
        dst.substitutions.push_back( to_domain_sub_entry( entry ) );
    }
    dst.bonuses.reserve( snapshot.bonuses.size() );
    for( const auto &bonus : snapshot.bonuses ) {
        dst.bonuses.push_back( to_domain_bonus_entry( bonus ) );
    }
    ccb::domains::registries::profession_item_substitution_registry_restore( dst );
}

generic_factory<proficiency_category> &proficiency_category_registry()
{
    return ccb::domains::registries::proficiency_category_registry();
}
generic_factory<proficiency> &proficiency_registry()
{
    return ccb::domains::registries::proficiency_registry();
}

std::vector<std::pair<std::string, std::string>> proficiency_migration_snapshot()
{
    return ccb::domains::registries::proficiency_migration_snapshot();
}
void insert_platform_proficiency_migration( const platform_migration_data &value )
{
    ccb::domains::registries::insert_platform_proficiency_migration( to_domain_migration( value ) );
}

void erase_platform_proficiency_migration( const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_proficiency_migration( to_domain_migration( value ) );
}
shop_condition_predicate read_ordered_shop_condition(
    const JsonObject &jo, const std::string_view policy,
    const std::string_view selector_kind, const std::string_view selector_id )
{
    return ccb::domains::registries::read_ordered_shop_condition(
               jo, policy, selector_kind, selector_id );
}

bool recipe_group_exists( const std::string_view id )
{
    return ccb::domains::registries::recipe_group_exists( id );
}
std::optional<recipe_group_native_definition> recipe_group_get( const std::string_view id )
{
    const std::optional<ccb::domains::registries::RecipeGroupNativeDefinition> src =
        ccb::domains::registries::recipe_group_get( id );
    if( !src ) {
        return std::nullopt;
    }
    return from_domain_recipe_group( *src );
}

std::vector<recipe_group_native_definition> recipe_group_snapshot()
{
    const std::vector<ccb::domains::registries::RecipeGroupNativeDefinition> src =
        ccb::domains::registries::recipe_group_snapshot();
    std::vector<recipe_group_native_definition> out;
    out.reserve( src.size() );
    for( const auto &e : src ) {
        out.push_back( from_domain_recipe_group( e ) );
    }
    return out;
}

void recipe_group_set( const recipe_group_native_definition &definition )
{
    ccb::domains::registries::recipe_group_set( to_domain_recipe_group( definition ) );
}
void recipe_group_erase( const std::string_view id )
{
    ccb::domains::registries::recipe_group_erase( id );
}

generic_factory<region_settings_city> &region_settings_city_registry()
{
    return ccb::domains::registries::region_settings_city_registry();
}
generic_factory<region_settings_forest_mapgen> &region_settings_forest_mapgen_registry()
{
    return ccb::domains::registries::region_settings_forest_mapgen_registry();
}

generic_factory<region_settings_forest> &region_settings_forest_registry()
{
    return ccb::domains::registries::region_settings_forest_registry();
}
generic_factory<region_settings_forest_trail> &region_settings_forest_trail_registry()
{
    return ccb::domains::registries::region_settings_forest_trail_registry();
}

generic_factory<region_settings_highway> &region_settings_highway_registry()
{
    return ccb::domains::registries::region_settings_highway_registry();
}
generic_factory<region_settings_lake> &region_settings_lake_registry()
{
    return ccb::domains::registries::region_settings_lake_registry();
}

generic_factory<region_settings_map_extras> &region_settings_map_extras_registry()
{
    return ccb::domains::registries::region_settings_map_extras_registry();
}
generic_factory<region_settings_ocean> &region_settings_ocean_registry()
{
    return ccb::domains::registries::region_settings_ocean_registry();
}

generic_factory<region_settings_ravine> &region_settings_ravine_registry()
{
    return ccb::domains::registries::region_settings_ravine_registry();
}
generic_factory<region_settings> &region_settings_registry()
{
    return ccb::domains::registries::region_settings_registry();
}

generic_factory<region_settings_river> &region_settings_river_registry()
{
    return ccb::domains::registries::region_settings_river_registry();
}
generic_factory<region_settings_terrain_furniture> &region_settings_terrain_furniture_registry()
{
    return ccb::domains::registries::region_settings_terrain_furniture_registry();
}

generic_factory<region_terrain_furniture> &region_terrain_furniture_registry()
{
    return ccb::domains::registries::region_terrain_furniture_registry();
}
generic_factory<relic_procgen_data> &relic_procgen_registry()
{
    return ccb::domains::registries::relic_procgen_registry();
}

std::vector<rotatable_symbol_native_entry> rotatable_symbol_registry_snapshot()
{
    const std::vector<ccb::domains::registries::RotatableSymbolNativeEntry> src =
        ccb::domains::registries::rotatable_symbol_registry_snapshot();
    std::vector<rotatable_symbol_native_entry> out;
    out.reserve( src.size() );
    for( const auto &e : src ) {
        out.push_back( rotatable_symbol_native_entry{ e.symbol, e.rotations } );
    }
    return out;
}

std::vector<std::uint32_t> rotatable_symbol_registry_group( const std::uint32_t symbol )
{
    return ccb::domains::registries::rotatable_symbol_registry_group( symbol );
}
void rotatable_symbol_registry_set( const std::vector<std::uint32_t> &symbols )
{
    ccb::domains::registries::rotatable_symbol_registry_set( symbols );
}

void rotatable_symbol_registry_restore( const std::vector<rotatable_symbol_native_entry> &snapshot )
{
    std::vector<ccb::domains::registries::RotatableSymbolNativeEntry> dst;
    dst.reserve( snapshot.size() );
    for( const auto &e : snapshot ) {
        dst.push_back( ccb::domains::registries::RotatableSymbolNativeEntry{ e.symbol, e.rotations } );
    }
    ccb::domains::registries::rotatable_symbol_registry_restore( dst );
}

void insert_platform_scenario_blacklist( const platform_blacklist_data &value,
        const std::string &source, const bool replace )
{
    ccb::domains::registries::insert_platform_scenario_blacklist(
        to_domain_blacklist( value ), source, replace );
}

std::size_t platform_scenario_blacklist_count()
{
    return ccb::domains::registries::platform_scenario_blacklist_count();
}
void truncate_platform_scenario_blacklist( const std::size_t count )
{
    ccb::domains::registries::truncate_platform_scenario_blacklist( count );
}

scen_blacklist scenario_blacklist_snapshot()
{
    return ccb::domains::registries::scenario_blacklist_snapshot();
}
generic_factory<scenario> &scenario_registry()
{
    return ccb::domains::registries::scenario_registry();
}

std::vector<scenario_snapshot_entry> scenario_registry_snapshot()
{
    const std::vector<ccb::domains::registries::ScenarioSnapshotEntry> src =
        ccb::domains::registries::scenario_registry_snapshot();
    std::vector<scenario_snapshot_entry> out;
    out.reserve( src.size() );
    for( const auto &e : src ) {
        out.push_back( scenario_snapshot_entry{
            e.id, e.name, e.description, e.start_name, e.points, e.blacklist,
            e.extra_professions, e.professions, e.allowed_traits, e.forced_traits,
            e.forbidden_traits, e.locations, e.flags, e.requirement,
            e.hard_requirement, e.reveal_locale, e.distance_initial_visibility
        } );
    }
    return out;
}

generic_factory<scent_type> &scent_type_registry()
{
    return ccb::domains::registries::scent_type_registry();
}
generic_factory<score> &score_registry()
{
    return ccb::domains::registries::score_registry();
}

generic_factory<shopkeeper_blacklist> &shopkeeper_blacklist_registry()
{
    return ccb::domains::registries::shopkeeper_blacklist_registry();
}
generic_factory<shopkeeper_cons_rates> &shopkeeper_cons_rates_registry()
{
    return ccb::domains::registries::shopkeeper_cons_rates_registry();
}

generic_factory<shopkeeper_whitelist> &shopkeeper_whitelist_registry()
{
    return ccb::domains::registries::shopkeeper_whitelist_registry();
}
std::vector<skill_snapshot_entry> skill_registry_snapshot()
{
    const std::vector<ccb::domains::registries::SkillSnapshotEntry> src =
        ccb::domains::registries::skill_registry_snapshot();
    std::vector<skill_snapshot_entry> out;
    out.reserve( src.size() );
    for( const auto &e : src ) {
        out.push_back( skill_snapshot_entry{
            e.id, e.name, e.description, e.tags, e.display_category, e.sort_rank,
            e.companion_practice, e.theory_descriptions, e.practice_descriptions,
            e.teachable, e.obsolete, e.consumes_focus,
            time_info_t{
                e.attack_times.min_time, e.attack_times.base_time,
                e.attack_times.time_reduction_per_level
            },
            e.combat_rank, e.survival_rank, e.industry_rank,
            e.requires_all, e.requires_any
        } );
    }
    return out;
}

generic_factory<species_type> &species_registry()
{
    return ccb::domains::registries::species_registry();
}
const std::vector<SpeechBubble> *speech_registry_find( const std::string_view label )
{
    return ccb::domains::registries::speech_registry_find( label );
}

std::vector<std::pair<std::string, std::vector<SpeechBubble>>> speech_registry_snapshot()
{
    return ccb::domains::registries::speech_registry_snapshot();
}
void speech_registry_set( const std::string &label, std::vector<SpeechBubble> lines )
{
    ccb::domains::registries::speech_registry_set( label, std::move( lines ) );
}

void speech_registry_erase( const std::string_view label )
{
    ccb::domains::registries::speech_registry_erase( label );
}
generic_factory<speed_description> &speed_description_registry()
{
    return ccb::domains::registries::speed_description_registry();
}

std::size_t stage_mission_actions( talk_effect_t actions, mission_phase_handlers handlers )
{
    return ccb::domains::registries::stage_mission_actions(
               std::move( actions ), std::move( handlers ) );
}

void clear_staged_mission_actions()
{
    ccb::domains::registries::clear_staged_mission_actions();
}
generic_factory<start_location> &start_location_registry()
{
    return ccb::domains::registries::start_location_registry();
}

std::vector<start_location_snapshot_entry> start_location_snapshot()
{
    const std::vector<ccb::domains::registries::StartLocationSnapshotEntry> src =
        ccb::domains::registries::start_location_snapshot();
    std::vector<start_location_snapshot_entry> out;
    out.reserve( src.size() );
    for( const auto &e : src ) {
        start_location_snapshot_entry dst;
        dst.id = e.id;
        dst.name = e.name;
        dst.flags = e.flags;
        dst.city_size_min = e.city_size_min;
        dst.city_size_max = e.city_size_max;
        dst.city_distance_min = e.city_distance_min;
        dst.city_distance_max = e.city_distance_max;
        dst.z_min = e.z_min;
        dst.z_max = e.z_max;
        dst.owner = mod_id( e.owner );
        dst.targets.reserve( e.targets.size() );
        for( const auto &t : e.targets ) {
            dst.targets.push_back( start_location_snapshot_entry::target{
                t.overmap_terrain, t.match_type, t.parameters
            } );
        }
        out.push_back( std::move( dst ) );
    }
    return out;
}

generic_factory<sub_body_part_type> &sub_body_part_registry()
{
    return ccb::domains::registries::sub_body_part_registry();
}
void refresh_sub_body_part_similarity_cache()
{
    ccb::domains::registries::refresh_sub_body_part_similarity_cache();
}

generic_factory<ter_furn_transform> &ter_furn_transform_registry()
{
    return ccb::domains::registries::ter_furn_transform_registry();
}
generic_factory<ter_t> &terrain_registry()
{
    return ccb::domains::registries::terrain_registry();
}

generic_factory<quality> &tool_quality_registry()
{
    return ccb::domains::registries::tool_quality_registry();
}
generic_factory<trap> &trap_registry()
{
    return ccb::domains::registries::trap_registry();
}

const VehiclePalette *vehicle_color_palette_registry_find( const vpalette_id &id )
{
    return ccb::domains::registries::vehicle_color_palette_registry_find( id );
}
void vehicle_color_palette_registry_set( const VehiclePalette &value )
{
    ccb::domains::registries::vehicle_color_palette_registry_set( value );
}

void vehicle_color_palette_registry_erase( const vpalette_id &id )
{
    ccb::domains::registries::vehicle_color_palette_registry_erase( id );
}
const VehicleGroup *vehicle_group_registry_find( const std::string &id )
{
    return ccb::domains::registries::vehicle_group_registry_find( id );
}

void vehicle_group_registry_set( const std::string &id, const VehicleGroup &value )
{
    ccb::domains::registries::vehicle_group_registry_set( id, value );
}
void vehicle_group_registry_erase( const std::string &id )
{
    ccb::domains::registries::vehicle_group_registry_erase( id );
}

std::vector<std::pair<std::string, int>> vehicle_group_weighted_entries( const vgroup_id &id )
{
    return ccb::domains::registries::vehicle_group_weighted_entries( id );
}
int vehicle_part_category_priority( const vpart_category &category )
{
    return ccb::domains::registries::vehicle_part_category_priority( category );
}

const vpart_category *vehicle_part_category_registry_find( const std::string &id )
{
    return ccb::domains::registries::vehicle_part_category_registry_find( id );
}
void vehicle_part_category_registry_set( const vpart_category &value )
{
    ccb::domains::registries::vehicle_part_category_registry_set( value );
}

void vehicle_part_category_registry_erase( const std::string &id )
{
    ccb::domains::registries::vehicle_part_category_registry_erase( id );
}
void vehicle_part_category_registry_finalize()
{
    ccb::domains::registries::vehicle_part_category_registry_finalize();
}

generic_factory<vpart_location> &vehicle_part_location_registry()
{
    return ccb::domains::registries::vehicle_part_location_registry();
}
void insert_platform_vpart_migration( const platform_migration_data &value )
{
    ccb::domains::registries::insert_platform_vpart_migration( to_domain_migration( value ) );
}

void erase_platform_vpart_migration( const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_vpart_migration( to_domain_migration( value ) );
}
std::vector<std::pair<std::string, std::string>> vehicle_part_migration_snapshot()
{
    return ccb::domains::registries::vehicle_part_migration_snapshot();
}

generic_factory<vpart_info> &vehicle_part_registry()
{
    return ccb::domains::registries::vehicle_part_registry();
}
const VehiclePlacement *vehicle_placement_registry_find( const std::string &id )
{
    return ccb::domains::registries::vehicle_placement_registry_find( id );
}

void vehicle_placement_registry_set( const std::string &id, const VehiclePlacement &value )
{
    ccb::domains::registries::vehicle_placement_registry_set( id, value );
}
void vehicle_placement_registry_erase( const std::string &id )
{
    ccb::domains::registries::vehicle_placement_registry_erase( id );
}

generic_factory<vehicle_prototype> &vehicle_prototype_registry()
{
    return ccb::domains::registries::vehicle_prototype_registry();
}
const VehicleSpawn *vehicle_spawn_registry_find( const std::string &id )
{
    return ccb::domains::registries::vehicle_spawn_registry_find( id );
}

void vehicle_spawn_registry_set( const std::string &id, const VehicleSpawn &value )
{
    ccb::domains::registries::vehicle_spawn_registry_set( id, value );
}
void vehicle_spawn_registry_erase( const std::string &id )
{
    ccb::domains::registries::vehicle_spawn_registry_erase( id );
}

generic_factory<vitamin> &vitamin_registry()
{
    return ccb::domains::registries::vitamin_registry();
}
generic_factory<weakpoints> &weakpoint_set_registry()
{
    return ccb::domains::registries::weakpoint_set_registry();
}

generic_factory<weapon_category> &weapon_category_registry()
{
    return ccb::domains::registries::weapon_category_registry();
}
generic_factory<weather_generator> &weather_generator_registry()
{
    return ccb::domains::registries::weather_generator_registry();
}

generic_factory<weather_type> &weather_type_registry()
{
    return ccb::domains::registries::weather_type_registry();
}
generic_factory<wound_fix> &wound_fix_registry()
{
    return ccb::domains::registries::wound_fix_registry();
}

generic_factory<wound_type> &wound_type_registry()
{
    return ccb::domains::registries::wound_type_registry();
}
void refresh_wound_fix_links()
{
    ccb::domains::registries::refresh_wound_fix_links();
}

generic_factory<zone_type> &zone_type_registry()
{
    return ccb::domains::registries::zone_type_registry();
}
} // namespace cata::lua_platform::detail
