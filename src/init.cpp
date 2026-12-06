#include "init.h"
#include "sim/session/viewport_presentation_port.h"

#include <cata_path.h>
#include <memory_fast.h>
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

#include "achievement.h"
#include "activity_type.h"
#include "addiction.h"
#include "ammo.h"
#include "ammo_effect.h"
#include "anatomy.h"
#include "ascii_art.h"
#include "behavior.h"
#include "bionics.h"
#include "bodygraph.h"
#include "bodypart.h"
#include "butchery_requirements.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_scope_helpers.h"
#include "character_modifier.h"
#include "city.h"
#include "climbing.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "construction.h"
#include "construction_category.h"
#include "construction_group.h"
#include "recipe_categories.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "disease.h"
#include "effect.h"
#include "emit.h"
#include "end_screen.h"
#include "event_statistics.h"
#include "explosion_light.h"
#include "faction.h"
#include "faction_camp.h"
#include "fault.h"
#include "field_type.h"
#include "filesystem.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "gates.h"
#include "get_version.h"
#include "global_vars.h"
#include "harvest.h"
#include "help.h"
#include "hsv_color.h"
#include "item_action.h"
#include "item_category.h"
#include "item_factory.h"
#include "itype.h"
#include "json_loader.h"
#include "loading_ui.h"
#include "lru_cache.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_ter_furn_transform.h"
#include "magic_type.h"
#include "map_accessories.h"
#include "map_extras.h"
#include "mapdata.h"
#include "mapgen.h"
#include "mapgen_post_process.h"
#include "martialarts.h"
#include "material.h"
#include "math_parser_jmath.h"
#include "mission.h"
#include "mod_id_compat.h"
#include "mod_manager.h"
#include "mod_tileset.h"
#include "monfaction.h"
#include "mongroup.h"
#include "monstergenerator.h"
#include "mood_face.h"
#include "morale_types.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "native_file_path.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "overlay_ordering.h"
#include "overmap.h"
#include "overmap_connection.h"
#include "overmap_location.h"
#include "overmap_map_data_cache.h"
#include "overmap_worldgen.h"
#include "path_info.h"
#include "pet_slot.h"
#include "profession.h"
#include "profession_group.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "recipe_groups.h"
#include "regional_settings.h"
#include "relic.h"
#include "requirements.h"
#include "riding_config.h"
#include "rng.h"
#include "rotatable_symbols.h"
#include "scenario.h"
#include "scent_map.h"
#include "shop_cons_rate.h"
#include "sim/world/world_runtime.h"
#include "skill.h"
#include "sounds.h"
#include "speech.h"
#include "speed_description.h"
#include "start_location.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "test_data.h"
#include "text_snippets.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "veh_type.h"
#include "vehicle_group.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vitamin.h"
#include "weakpoint.h"
#include "weather_gen.h"
#include "regional_climate.h"
#include "weather_type.h"
#include "widget.h"
#include "worldfactory.h"
#include "wound.h"


#include "init_split_internal.h"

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

    add( "sound_effect", &sfx::load_sound_effects );
    add( "sound_effect_preload", &sfx::load_sound_effect_preload );
    add( "playlist", &sfx::load_playlist );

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
