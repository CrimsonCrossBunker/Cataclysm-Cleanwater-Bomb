#include "scripting/lua_platform/loader/loader_internal.h"

#include <stdexcept>
#include <string>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/items/ammo.h"
#include "domains/worldgen/ascii_art.h"
#include "domains/character/character_modifier.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/harvest.h"
#include "domains/items/item_action.h"
#include "domains/items/item_factory.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_extras.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/character/martialarts.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/mod_tracker.h"
#include "domains/creatures/monfaction.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/worldgen/regional_climate.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/scenario.h"
#include "domains/worldgen/start_location.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/game/worldfactory.h"
#include "domains/creatures/pet_slot.h"

namespace cata::lua_platform::loader_detail
{

namespace
{

bool try_dispatch_world_and_region_loader( static_fb_loader kind, const JsonObject &definition,
        const std::string &source )
{
    switch( kind ) {
        case static_fb_loader::mapgen:
            load_mapgen( definition );
            return true;
        case static_fb_loader::mapgen_palette:
            mapgen_palette::load( definition, source );
            return true;
        case static_fb_loader::item:
            invoke_static_fb_loader( &items::load, definition, source );
            return true;
        case static_fb_loader::mutation:
            invoke_static_fb_loader( &mutation_branch::load_trait, definition, source );
            return true;
        case static_fb_loader::monster:
            invoke_static_fb_loader( []( const JsonObject & def, const std::string & src ) {
                MonsterGenerator::generator().load_monster( def, src );
            }, definition, source );
            return true;
        case static_fb_loader::overmap_terrain:
            invoke_static_fb_loader( &overmap_terrains::load, definition, source );
            return true;
        case static_fb_loader::external_option:
            invoke_static_fb_loader( &load_external_option, definition, source );
            return true;
        case static_fb_loader::character_modifier:
            invoke_static_fb_loader( &character_modifier::load_character_modifiers, definition, source );
            return true;
        case static_fb_loader::ammunition_type:
            invoke_static_fb_loader( &ammunition_type::load_ammunition_type, definition, source );
            return true;
        case static_fb_loader::vehicle_part_location:
            invoke_static_fb_loader( &vpart_location::load_vehicle_part_locations, definition, source );
            return true;
        case static_fb_loader::region_settings_river:
            invoke_static_fb_loader( &region_settings_river::load_region_settings_river, definition, source );
            return true;
        case static_fb_loader::region_settings_lake:
            invoke_static_fb_loader( &region_settings_lake::load_region_settings_lake, definition, source );
            return true;
        case static_fb_loader::region_settings_ocean:
            invoke_static_fb_loader( &region_settings_ocean::load_region_settings_ocean, definition, source );
            return true;
        case static_fb_loader::region_settings_ravine:
            invoke_static_fb_loader( &region_settings_ravine::load_region_settings_ravine, definition, source );
            return true;
        case static_fb_loader::region_settings_forest:
            invoke_static_fb_loader( &region_settings_forest::load_region_settings_forest, definition, source );
            return true;
        case static_fb_loader::region_settings_forest_trail:
            invoke_static_fb_loader( &region_settings_forest_trail::load_region_settings_forest_trail,
                                     definition, source );
            return true;
        case static_fb_loader::region_settings_forest_mapgen:
            invoke_static_fb_loader( &region_settings_forest_mapgen::load_region_settings_forest_mapgen,
                                     definition, source );
            return true;
        case static_fb_loader::region_settings_terrain_furniture:
            invoke_static_fb_loader(
                &region_settings_terrain_furniture::load_region_settings_terrain_furniture,
                definition, source );
            return true;
        case static_fb_loader::region_terrain_furniture:
            invoke_static_fb_loader( &region_terrain_furniture::load_region_terrain_furniture,
                                     definition, source );
            return true;
        case static_fb_loader::region_settings_map_extras:
            invoke_static_fb_loader( &region_settings_map_extras::load_region_settings_map_extras,
                                     definition, source );
            return true;
        case static_fb_loader::monster_attack:
            invoke_static_fb_loader( []( const JsonObject & def, const std::string & src ) {
                MonsterGenerator::generator().load_monster_attack( def, src );
            }, definition, source );
            return true;
        case static_fb_loader::magic_type:
            invoke_static_fb_loader( &magic_type::load_magic_type, definition, source );
            return true;
        case static_fb_loader::forest_biome_component:
            invoke_static_fb_loader( &forest_biome_component::load_forest_biome_feature, definition, source );
            return true;
        case static_fb_loader::forest_biome_mapgen:
            invoke_static_fb_loader( &forest_biome_mapgen::load_forest_biome_mapgen, definition, source );
            return true;
        case static_fb_loader::map_extra:
            invoke_static_fb_loader( &MapExtras::load, definition, source );
            return true;
        case static_fb_loader::map_extra_collection:
            invoke_static_fb_loader( &map_extra_collection::load_map_extra_collection, definition, source );
            return true;
        case static_fb_loader::trait_migration:
            invoke_static_fb_loader( &mutation_branch::load_trait_migration, definition, source );
            return true;
        case static_fb_loader::camp_migration:
            invoke_static_fb_loader( &overmap::load_oter_id_camp_migration, definition, source );
            return true;
        case static_fb_loader::mod_migration:
            invoke_static_fb_loader( &mod_migrations::load, definition, source );
            return true;
        case static_fb_loader::climate_station:
            invoke_static_fb_loader( &regional_climate::load_station, definition, source );
            return true;
        case static_fb_loader::ascii_art:
            invoke_static_fb_loader( &ascii_art::load_ascii_art, definition, source );
            return true;
        default:
            return false;
    }
}

bool try_dispatch_content_and_character_loader( static_fb_loader kind, const JsonObject &definition,
        const std::string &source )
{
    switch( kind ) {
        case static_fb_loader::city_building:
            invoke_static_fb_loader( &city_buildings::load, definition, source );
            return true;
        case static_fb_loader::overmap_special:
            invoke_static_fb_loader( &overmap_specials::load, definition, source );
            return true;
        case static_fb_loader::pet_slot:
            invoke_static_fb_loader( &load_pet_slots, definition, source );
            return true;
        case static_fb_loader::riding_config:
            invoke_static_fb_loader( &load_riding_config, definition, source );
            return true;
        case static_fb_loader::ter_furn_migration:
            invoke_static_fb_loader( &ter_furn_migrations::load, definition, source );
            return true;
        case static_fb_loader::recipe_category:
            invoke_static_fb_loader( &load_recipe_category, definition, source );
            return true;
        case static_fb_loader::addiction_type:
            invoke_static_fb_loader( &add_type::load_add_types, definition, source );
            return true;
        case static_fb_loader::monster_faction:
            invoke_static_fb_loader( &monfactions::load_monster_faction, definition, source );
            return true;
        case static_fb_loader::mutation_type:
            invoke_static_fb_loader( &load_mutation_type, definition, source );
            return true;
        case static_fb_loader::trait_group:
            invoke_static_fb_loader(
                static_cast<void ( * )( const JsonObject & )>( &mutation_branch::load_trait_group ),
                definition, source );
            return true;
        case static_fb_loader::fault:
            invoke_static_fb_loader( &faults::load_fault, definition, source );
            return true;
        case static_fb_loader::fault_fix:
            invoke_static_fb_loader( &faults::load_fix, definition, source );
            return true;
        case static_fb_loader::vehicle_group:
            invoke_static_fb_loader( &VehicleGroup::load, definition, source );
            return true;
        case static_fb_loader::construction:
            invoke_static_fb_loader( &load_construction, definition, source );
            return true;
        case static_fb_loader::harvest:
            invoke_static_fb_loader( &harvest_list::load_harvest_list, definition, source );
            return true;
        case static_fb_loader::field_type:
            invoke_static_fb_loader( &field_types::load, definition, source );
            return true;
        case static_fb_loader::terrain:
            invoke_static_fb_loader( &load_terrain, definition, source );
            return true;
        case static_fb_loader::furniture:
            invoke_static_fb_loader( &load_furniture, definition, source );
            return true;
        case static_fb_loader::trap:
            invoke_static_fb_loader( &trap::load_trap, definition, source );
            return true;
        case static_fb_loader::proficiency_category:
            invoke_static_fb_loader( &proficiency_category::load_proficiency_categories, definition, source );
            return true;
        case static_fb_loader::proficiency:
            invoke_static_fb_loader( &proficiency::load_proficiencies, definition, source );
            return true;
        case static_fb_loader::item_action:
            invoke_static_fb_loader( []( const JsonObject & jo ) {
                item_action_generator::generator().load_item_action( jo );
            }, definition, source );
            return true;
        case static_fb_loader::start_location:
            invoke_static_fb_loader( &start_locations::load, definition, source );
            return true;
        case static_fb_loader::scenario:
            invoke_static_fb_loader( &scenario::load_scenario, definition, source );
            return true;
        case static_fb_loader::profession:
            invoke_static_fb_loader( &profession::load_profession, definition, source );
            return true;
        case static_fb_loader::vehicle_part:
            invoke_static_fb_loader( &vehicles::parts::load, definition, source );
            return true;
        case static_fb_loader::vehicle:
            invoke_static_fb_loader( &vehicles::load_prototype, definition, source );
            return true;
        case static_fb_loader::spell:
            invoke_static_fb_loader( &spell_type::load_spell, definition, source );
            return true;
        case static_fb_loader::technique:
            invoke_static_fb_loader( &load_technique, definition, source );
            return true;
        case static_fb_loader::martial_art:
            invoke_static_fb_loader( &load_martial_art, definition, source );
            return true;
        case static_fb_loader::achievement:
            invoke_static_fb_loader( &achievement::load_achievement, definition, source );
            return true;
        case static_fb_loader::npc:
            invoke_static_fb_loader( &npc_template::load, definition, source );
            return true;
        default:
            return false;
    }
}

} // namespace

void dispatch_static_fb_loader( static_fb_loader kind, const JsonObject &definition,
                                const std::string &source )
{
    if( try_dispatch_world_and_region_loader( kind, definition, source ) ||
        try_dispatch_content_and_character_loader( kind, definition, source ) ) {
        return;
    }
    throw std::runtime_error( "Invalid static FlexBuffer loader kind" );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
