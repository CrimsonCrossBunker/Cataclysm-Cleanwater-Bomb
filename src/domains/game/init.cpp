#include "domains/game/init.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/systems/cata_path.h"
#include "domains/systems/memory_fast.h"
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#if !defined(_WIN32)
    #include <sys/stat.h>
#endif

#include "domains/systems/achievement.h"
#include "activities/activity_type.h"
#include "domains/character/addiction.h"
#include "domains/items/ammo.h"
#include "domains/items/ammo_effect.h"
#include "domains/character/anatomy.h"
#include "domains/worldgen/ascii_art.h"
#include "domains/creatures/behavior.h"
#include "domains/character/bionics.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_modifier.h"
#include "domains/worldgen/city.h"
#include "domains/movement/climbing.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/disease.h"
#include "domains/character/effect.h"
#include "domains/map/emit.h"
#include "domains/systems/end_screen.h"
#include "domains/systems/event_statistics.h"
#include "domains/combat/explosion_light.h"
#include "domains/npc/faction.h"
#include "domains/camp/faction_camp.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/systems/filesystem.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/systems/get_version.h"
#include "domains/systems/global_vars.h"
#include "domains/items/harvest.h"
#include "domains/systems/help.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/lru_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_accessories.h"
#include "domains/map/map_extras.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_jmath.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"
#include "domains/worldgen/mod_tileset.h"
#include "domains/creatures/monfaction.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/character/mood_face.h"
#include "domains/character/morale_types.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/native_file_path.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/worldgen/overmap_worldgen.h"
#include "domains/systems/path_info.h"
#include "domains/creatures/pet_slot.h"
#include "domains/systems/profession.h"
#include "domains/systems/profession_group.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/systems/rotatable_symbols.h"
#include "domains/systems/scenario.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/shop_cons_rate.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/systems/speed_description.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/test_data.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/character/vitamin.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/regional_climate.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/widget.h"
#include "domains/game/worldfactory.h"
#include "domains/character/wound.h"


#include "domains/game/init_split_internal.h"

namespace
{

void mix_fingerprint_bytes( std::uint64_t &h1, std::uint64_t &h2, const void *data,
                            std::size_t size )
{
    const auto *bytes = static_cast<const unsigned char *>( data );
    for( std::size_t i = 0; i < size; ++i ) {
        const std::uint64_t b = bytes[i];
        h1 ^= b;
        h1 *= 0x100000001b3ULL;
        h2 = ( h2 * 0x9e3779b97f4a7c15ULL ) ^
             ( b + 0x517cc1b727220a95ULL + ( h2 << 6 ) + ( h2 >> 2 ) );
    }
}

static void load_ignored_type( const JsonObject &jo )
{
    jo.allow_omitted_members();
}

} // namespace

void ccb::internal::init_split::mix_fingerprint_str(
    std::uint64_t &h1, std::uint64_t &h2, std::string_view tag, std::string_view value )
{
    mix_fingerprint_bytes( h1, h2, tag.data(), tag.size() );
    const unsigned char sep = 0x1f;
    mix_fingerprint_bytes( h1, h2, &sep, 1 );
    mix_fingerprint_bytes( h1, h2, value.data(), value.size() );
    const unsigned char end = 0x1e;
    mix_fingerprint_bytes( h1, h2, &end, 1 );
}

DynamicDataLoader::scoped_force_verification::scoped_force_verification()
    : previous_( DynamicDataLoader::get_instance().force_verification )
{
    DynamicDataLoader::get_instance().force_verification = true;
}

DynamicDataLoader::scoped_force_verification::~scoped_force_verification()
{
    DynamicDataLoader::get_instance().force_verification = previous_;
}

void DynamicDataLoader::record_loaded_content_token( std::string_view tag, std::string_view value )
{
    ccb::internal::init_split::mix_fingerprint_str( fingerprint_h1, fingerprint_h2, tag, value );
}

void DynamicDataLoader::record_loaded_content_file( std::string_view tag,
        const std::filesystem::path &path,
        std::uint64_t size, std::int64_t mtime_ms )
{
    ccb::internal::init_split::mix_fingerprint_str( fingerprint_h1, fingerprint_h2, tag, path.generic_u8string() );
    mix_fingerprint_bytes( fingerprint_h1, fingerprint_h2, &size, sizeof( size ) );
    mix_fingerprint_bytes( fingerprint_h1, fingerprint_h2, &mtime_ms, sizeof( mtime_ms ) );
}

DynamicDataLoader::DynamicDataLoader()
{
    initialize();
}

DynamicDataLoader::~DynamicDataLoader() = default;

DynamicDataLoader &DynamicDataLoader::get_instance()
{
    static DynamicDataLoader theDynamicDataLoader;
    return theDynamicDataLoader;
}

void DynamicDataLoader::load_object( const JsonObject &jo, const std::string &src,
                                     const cata_path &base_path,
                                     const cata_path &full_path )
{
    const std::string type = jo.get_string( "type" );
    const t_type_function_map::iterator it = type_function_map.find( type );
    if( it == type_function_map.end() ) {
        jo.throw_error_at( "type", "unrecognized JSON object" );
    }
    it->second( jo, src, base_path, full_path );
}

struct DynamicDataLoader::cached_streams {
    lru_cache<std::string, shared_ptr_fast<std::istringstream>> cache;
};

shared_ptr_fast<std::istream> DynamicDataLoader::get_cached_stream( const std::string &path )
{
    cata_assert( !finalized &&
                 "Cannot open data file after finalization." );
    cata_assert( stream_cache &&
                 "Stream cache is only available during finalization" );
    shared_ptr_fast<std::istringstream> cached = stream_cache->cache.get( path, nullptr );
    // Create a new stream if the file is not opened yet, or if some code is still
    // using the previous stream (in such case, `cached` and `stream_cache` have
    // two references to the stream, hence the test for > 2).
    if( !cached ) {
        cached = make_shared_fast<std::istringstream>( read_entire_file( path ) );
    } else if( cached.use_count() > 2 ) {
        cached = make_shared_fast<std::istringstream>( cached->str() );
    }
    stream_cache->cache.insert( 8, path, cached );
    return cached;
}

const mod_manager *DynamicDataLoader::resolve_mod_manager( const mod_manager *explicit_mman ) const
noexcept
{
    if( explicit_mman != nullptr || mod_manager_ != nullptr ) {
        return explicit_mman != nullptr ? explicit_mman : mod_manager_;
    }
    return bound_runtime_ != nullptr && bound_runtime_->worlds() != nullptr ?
           &bound_runtime_->worlds()->get_mod_manager() : nullptr;
}

void DynamicDataLoader::load_deferred( deferred_json &data, bool final_pass )
{
    while( !data.empty() ) {
        const size_t n = data.size();
        auto it = data.begin();
        for( size_t idx = 0; idx != n; ++idx ) {
            scoped_debug_error_source error_source(
                get_mod_error_source( it->second, resolve_mod_manager() ) );
            try {
                const JsonObject &jo = it->first;
                load_object( jo, it->second );
            } catch( const JsonError &err ) {
                debugmsg( "(json-error)\n%s", err.what() );
            }
            ++it;
            ccb::sim::session::pump_input_events();
        }
        data.erase( data.begin(), it );
        if( data.size() == n ) {
            if( !final_pass ) {
                return;
            }
            for( const auto &elem : data ) {
                scoped_debug_error_source error_source(
                    get_mod_error_source( elem.second, resolve_mod_manager() ) );
                try {
                    elem.first.throw_error( "JSON contains circular dependency, this object is discarded" );
                } catch( const JsonError &err ) {
                    debugmsg( "(json-error)\n%s", err.what() );
                }
                ccb::sim::session::pump_input_events();
            }
            data.clear();
            return; // made no progress on this cycle so abort
        }
    }
}

void DynamicDataLoader::add( const std::string &type,
                             const std::function<void( const JsonObject &, const std::string &, const cata_path &, const cata_path & )>
                             &f )
{
    const auto pair = type_function_map.emplace( type, f );
    if( !pair.second ) {
        debugmsg( "tried to insert a second handler for type %s into the DynamicDataLoader", type.c_str() );
    }
}

void DynamicDataLoader::add( const std::string &type,
                             const std::function<void( const JsonObject &, const std::string &, const std::string &, const std::string & )>
                             &f )
{
    add( type, [f]( const JsonObject & obj, const std::string & src, const cata_path & base_path,
    const cata_path & full_path ) {
        f( obj, src, base_path.generic_u8string(), full_path.generic_u8string() );
    } );
}

void DynamicDataLoader::add( const std::string &type,
                             const std::function<void( const JsonObject &, const std::string & )> &f )
{
    add( type, [f]( const JsonObject & obj, const std::string & src, const cata_path &,
    const cata_path & ) {
        f( obj, src );
    } );
}

void DynamicDataLoader::add( const std::string &type,
                             const std::function<void( const JsonObject & )> &f )
{
    add( type, [f]( const JsonObject & obj, std::string_view,  const cata_path &,
    const cata_path & ) {
        f( obj );
    } );
}


void DynamicDataLoader::initialize()
{
    // Initialize loading data that must be in place before any loading functions are called
    init_mapdata();

    // all of the applicable types that can be loaded, along with their loading functions
    // Add to this as needed with new StaticFunctionAccessors or new ClassFunctionAccessors for new applicable types
    // Static Function Access
    add( "WORLD_OPTION", &load_world_option );
    add( "EXTERNAL_OPTION", &load_external_option );
    add( "option_slider", &option_slider::load_option_sliders );
    add( "json_flag", &json_flag::load_all );
    add( "jmath_function", &jmath_func::load_func );
    add( "var_migration", [this]( const JsonObject & jo, std::string_view src ) { global_variables::load_migrations( bound_runtime_, jo, src ); } );
    add( "connect_group", &connect_group::load );
    add( "fault", &faults::load_fault );
    add( "pp_generator", &pp_generators::load );
    add( "fault_fix", &faults::load_fix );
    add( "fault_group", &faults::load_group );
    add( "relic_procgen_data", &relic_procgen_data::load_relic_procgen_data );
    add( "field_type", &field_types::load );
    add( "field_type_migration", &field_type_migrations::load );
    add( "weather_type", &weather_types::load );
    add( "weather_generator", &weather_generator::load_weather_generator );
    add( "regional_climate_station", &regional_climate::load_station );
    add( "ammo_effect", &ammo_effects::load );
    add( "explosion_light", &explosion_lights::load );
    add( "emit", &emit::load_emit );
    add( "help", &help::load );
    add( "activity_type", &activity_type::load_all );
    add( "addiction_type", &add_type::load_add_types );
    add( "movement_mode", &move_mode::load_move_mode );
    add( "vitamin", &vitamins::load );
    add( "material", &materials::load );
    add( "bash_damage_profile", &bash_damage_profile::load_all );
    add( "bionic", &bionic_data::load_bionic );
    add( "bionic_migration", &bionic_data::load_bionic_migration );
    add( "profession", &profession::load_profession );
    add( "profession_blacklist", &profession_blacklist::load_profession_blacklist );
    add( "profession_group", &profession_group::load_profession_group );
    add( "profession_item_substitutions", &profession::load_item_substitutions );
    add( "proficiency", &proficiency::load_proficiencies );
    add( "proficiency_category", &proficiency_category::load_proficiency_categories );
    add( "proficiency_migration", &proficiency_migration::load );
    add( "pet_slot", &load_pet_slots );
    add( "riding_config", &load_riding_config );
    add( "speed_description", &speed_description::load_speed_descriptions );
    add( "mood_face", &mood_face::load_mood_faces );
    add( "skill", &Skill::load_skill );
    add( "skill_display_type", &SkillDisplayType::load );
    add( "dream", &dream::load );
    add( "mutation_category", &mutation_category_trait::load );
    add( "mutation_type", &load_mutation_type );
    add( "mutation", &mutation_branch::load_trait );
    add( "furniture", &load_furniture );
    add( "terrain", &load_terrain );
    add( "ter_furn_migration", &ter_furn_migrations::load );
    add( "monstergroup", &MonsterGroupManager::LoadMonsterGroup );
    add( "MONSTER_BLACKLIST", &MonsterGroupManager::LoadMonsterBlacklist );
    add( "MONSTER_WHITELIST", &MonsterGroupManager::LoadMonsterWhitelist );
    add( "speech", &load_speech );
    add( "ammunition_type", &ammunition_type::load_ammunition_type );
    add( "start_location", &start_locations::load );
    add( "scenario", &scenario::load_scenario );
    add( "SCENARIO_BLACKLIST", &scen_blacklist::load_scen_blacklist );
    add( "shopkeeper_blacklist", &shopkeeper_blacklist::load_blacklist );
    add( "shopkeeper_whitelist", &shopkeeper_whitelist::load_whitelist );
    add( "shopkeeper_consumption_rates", &shopkeeper_cons_rates::load_rate );
    add( "enchantment", &enchantment::load_enchantment );
    add( "hit_range", &Creature::load_hit_range );
    add( "scent_type", &scent_type::load_scent_type );
    add( "disease_type", &disease_type::load_disease_type );
    add( "ascii_art", &ascii_art::load_ascii_art );
    add( "end_screen", &end_screen::load_end_screen );

    // json/colors.json would be listed here, but it's loaded before the others (see init_colors())
    // Non Static Function Access
    add( "snippet", []( const JsonObject & jo, const std::string & src ) {
        SNIPPET.load_snippet( jo, src );
    } );
    add( "item_group", []( const JsonObject & jo ) {
        item_controller->load_item_group( jo );
    } );
    add( "trait_group", []( const JsonObject & jo ) {
        mutation_branch::load_trait_group( jo );
    } );
    add( "item_action", []( const JsonObject & jo ) {
        item_action_generator::generator().load_item_action( jo );
    } );

    add( "vehicle_part",  &vehicles::parts::load );
    add( "vehicle_part_category",  &vpart_category::load_all );
    add( "vehicle_part_location",  &vpart_location::load_vehicle_part_locations );
    add( "vehicle_part_migration", &vpart_migration::load );
    add( "vehicle", &vehicles::load_prototype );
    add( "vehicle_group",  &VehicleGroup::load );
    add( "vehicle_placement",  &VehiclePlacement::load );
    add( "vehicle_spawn",  &VehicleSpawn::load );
    // Vehicle part coloring (see hsv_color.h / vehicle_palette.h).
    add( "vehicle_color_palette", &VehiclePalette::load );
    add( "named_color", &RGBColor::load_named_color );

    add( "requirement", []( const JsonObject & jo, const std::string & src ) {
        requirement_data::load_requirement( jo, requirement_id::NULL_ID(), true, false, src );
    } );
    add( "trap", &trap::load_trap );
    add( "trap_migration", &trap_migrations::load );

    add( "ITEM", &items::load );
    add( "ITEM_CATEGORY", &item_category::load_item_cat );

    add( "MIGRATION", []( const JsonObject & jo, const std::string & src ) {
        item_controller->load_migration( jo, src );
    } );

    add( "charge_removal_blacklist", load_charge_removal_blacklist );
    add( "temperature_removal_blacklist", load_temperature_removal_blacklist );
    add( "test_data", &test_data::load );

    add( "MONSTER", []( const JsonObject & jo, const std::string & src ) {
        MonsterGenerator::generator().load_monster( jo, src );
    } );
    add( "SPECIES", []( const JsonObject & jo, const std::string & src ) {
        MonsterGenerator::generator().load_species( jo, src );
    } );
    add( "monster_flag", &mon_flag::load_mon_flags );

    add( "LOOT_ZONE", &zone_type::load_zones );
    add( "monster_adjustment", &load_monster_adjustment );
    add( "recipe_category", &load_recipe_category );
    add( "recipe",  &recipe_dictionary::load_recipe );
    add( "uncraft", &recipe_dictionary::load_uncraft );
    add( "practice", &recipe_dictionary::load_practice );
    add( "nested_category", &recipe_dictionary::load_nested_category );
    add( "recipe_group",  &recipe_group::load );

    add( "tool_quality", &quality::load_static );
    add( "technique", &load_technique );
    add( "weapon_category", &weapon_category::load_weapon_categories );
    add( "martial_art", &load_martial_art );
    add( "climbing_aid", &climbing_aid::load_climbing_aid );
    add( "attack_vector", &attack_vector::load_attack_vectors );
    add( "effect_type", &load_effect_type );
    add( "effect_migration", &effect_migration::load );
    add( "oter_id_migration", &overmap::load_oter_id_migration );
    add( "camp_migration", &overmap::load_oter_id_camp_migration );
    add( "overmap_terrain", &overmap_terrains::load );
    add( "oter_vision", &oter_vision::load_oter_vision );
    add( "construction_category", &construction_categories::load );
    add( "construction_group", &construction_groups::load );
    add( "construction", &load_construction );
    add( "mapgen", &load_mapgen );
    add( "overmap_land_use_code", &overmap_land_use_codes::load );
    add( "overmap_connection", &overmap_connections::load );
    add( "overmap_location", &overmap_locations::load );
    add( "city", &city::load_city );
    add( "overmap_special", &overmap_specials::load );
    add( "overmap_special_migration", &overmap_special_migration::load_migrations );
    add( "city_building", &city_buildings::load );
    add( "map_extra", &MapExtras::load );
    add( "omt_placeholder", &map_data_placeholders::load );

    add( "region_settings_river", &region_settings_river::load_region_settings_river );
    add( "region_settings_lake", &region_settings_lake::load_region_settings_lake );
    add( "region_settings_ocean", &region_settings_ocean::load_region_settings_ocean );
    add( "region_settings_ravine", &region_settings_ravine::load_region_settings_ravine );
    add( "region_settings_forest", &region_settings_forest::load_region_settings_forest );
    add( "region_settings_highway", &region_settings_highway::load_region_settings_highway );
    add( "region_settings_forest_trail",
         &region_settings_forest_trail::load_region_settings_forest_trail );
    add( "region_settings_city",
         &region_settings_city::load_region_settings_city );
    add( "region_settings_terrain_furniture",
         &region_settings_terrain_furniture::load_region_settings_terrain_furniture );
    add( "region_terrain_furniture",
         &region_terrain_furniture::load_region_terrain_furniture );
    add( "region_settings_forest_mapgen",
         &region_settings_forest_mapgen::load_region_settings_forest_mapgen );
    add( "region_settings_map_extras",
         &region_settings_map_extras::load_region_settings_map_extras );
    add( "forest_biome_component",
         &forest_biome_component::load_forest_biome_feature );
    add( "forest_biome_mapgen",
         &forest_biome_mapgen::load_forest_biome_mapgen );
    add( "map_extra_collection",
         &map_extra_collection::load_map_extra_collection );
    add( "region_settings", &region_settings::load_region_settings );
    add( "dimension", &dimension_world::load_dimensions );
    add( "dimension_region_layout", &dimension_region_layout::load_dimension_regions );

    add( "ITEM_BLACKLIST", []( const JsonObject & jo ) {
        item_controller->load_item_blacklist( jo );
    } );
    add( "TRAIT_BLACKLIST", []( const JsonObject & jo ) {
        mutation_branch::load_trait_blacklist( jo );
    } );

    add( "TRAIT_MIGRATION", []( const JsonObject & jo ) {
        mutation_branch::load_trait_migration( jo );
    } );

    // loaded earlier.
    add( "colordef", &load_ignored_type );
    // mod information, ignored, handled by the mod manager
    add( "MOD_INFO", &load_ignored_type );

    add( "faction", &faction_template::load );
    add( "npc", &npc_template::load );
    add( "npc_class", &npc_class::load_npc_class );
    add( "talk_topic", &load_talk_topic );
    add( "behavior", &behavior::load_behavior );

    add( "MONSTER_FACTION", &monfactions::load_monster_faction );

    add( "sound_effect", []( const JsonObject & jo ) {
        ccb::sim::session::load_sound_effects( jo );
    } );
    add( "sound_effect_preload", []( const JsonObject & jo ) {
        ccb::sim::session::load_sound_effect_preload( jo );
    } );
    add( "playlist", []( const JsonObject & jo ) {
        ccb::sim::session::load_playlist( jo );
    } );

    add( "gate", &gates::load );
    add( "overlay_order", &load_overlay_ordering );
    add( "mission_definition", []( const JsonObject & jo, const std::string & src ) {
        mission_type::load_mission_type( jo, src );
    } );
    add( "butchery_requirement", &butchery_requirements::load_butchery_req );
    add( "harvest_drop_type", &harvest_drop_type::load_harvest_drop_types );
    add( "harvest", &harvest_list::load_harvest_list );
    add( "monster_attack", []( const JsonObject & jo, const std::string & src ) {
        MonsterGenerator::generator().load_monster_attack( jo, src );
    } );
    add( "palette", mapgen_palette::load );
    add( "rotatable_symbol", &rotatable_symbols::load );
    add( "limb_score", &limb_score::load_limb_scores );
    add( "character_mod", &character_modifier::load_character_modifiers );
    add( "body_part", &body_part_type::load_bp );
    add( "sub_body_part", &sub_body_part_type::load_bp );
    add( "body_graph", &bodygraph::load_bodygraphs );
    add( "anatomy", &anatomy::load_anatomy );
    add( "morale_type", &morale_type_data::load_type );
    add( "SPELL", &spell_type::load_spell );
    add( "spell_migration", &spell_migration::load );
    add( "magic_type", &magic_type::load_magic_type );
    add( "clothing_mod", &clothing_mods::load );
    add( "ter_furn_transform", &ter_furn_transform::load_transform );
    add( "event_transformation", &event_transformation::load_transformation );
    add( "event_statistic", &event_statistic::load_statistic );
    add( "score", &score::load_score );
    add( "achievement", &achievement::load_achievement );
    add( "conduct", &achievement::load_achievement );
    add( "widget", &widget::load_widget );
    add( "weakpoint_set", &weakpoints::load_weakpoint_sets );
    add( "damage_type", &damage_type::load_damage_types );
    add( "damage_info_order", &damage_info_order::load_damage_info_orders );
    add( "wound", &wound_type::load_wounds );
    add( "wound_fix", &wound_fix::load_wound_fixes );
    add( "mod_migration", &mod_migrations::load );
    add( "faction_mission", &faction_mission::load_faction_missions );
#if defined(TILES)
    add( "mod_tileset", &load_mod_tileset );
#else
    // Dummy function
    add( "mod_tileset", load_ignored_type );
#endif
}
