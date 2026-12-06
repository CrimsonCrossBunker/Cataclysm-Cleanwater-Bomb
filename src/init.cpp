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
#include "npc.h"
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

void mix_fingerprint_str( std::uint64_t &h1, std::uint64_t &h2, std::string_view tag,
                          std::string_view value )
{
    mix_fingerprint_bytes( h1, h2, tag.data(), tag.size() );
    const unsigned char sep = 0x1f;
    mix_fingerprint_bytes( h1, h2, &sep, 1 );
    mix_fingerprint_bytes( h1, h2, value.data(), value.size() );
    const unsigned char end = 0x1e;
    mix_fingerprint_bytes( h1, h2, &end, 1 );
}

bool stat_content_file( const std::filesystem::path &disk_path, std::uint64_t &size_out,
                        std::int64_t &mtime_ms_out )
{
#if !defined(_WIN32)
    struct stat st {};
    if( ::stat( disk_path.c_str(), &st ) != 0 || !S_ISREG( st.st_mode ) ) {
        return false;
    }
    size_out = static_cast<std::uint64_t>( st.st_size );
#if defined(__APPLE__)
    const std::int64_t sec = static_cast<std::int64_t>( st.st_mtimespec.tv_sec );
    const std::int64_t nsec = static_cast<std::int64_t>( st.st_mtimespec.tv_nsec );
#else
    const std::int64_t sec = static_cast<std::int64_t>( st.st_mtim.tv_sec );
    const std::int64_t nsec = static_cast<std::int64_t>( st.st_mtim.tv_nsec );
#endif
    mtime_ms_out = sec * 1000LL + nsec / 1000000LL;
    return true;
#else
    std::error_code ec;
    if( !std::filesystem::is_regular_file( disk_path, ec ) || ec ) {
        return false;
    }
    const std::uintmax_t raw_size = std::filesystem::file_size( disk_path, ec );
    const std::filesystem::file_time_type raw_mtime = ec ? std::filesystem::file_time_type{} :
        std::filesystem::last_write_time( disk_path, ec );
    if( ec ) {
        return false;
    }
    size_out = static_cast<std::uint64_t>( raw_size );
    mtime_ms_out = static_cast<std::int64_t>(
                       std::chrono::duration_cast<std::chrono::milliseconds>(
                           raw_mtime.time_since_epoch() ).count() );
    return true;
#endif
}

std::filesystem::path verified_signature_cache_path()
{
    const std::filesystem::path user_dir = PATH_INFO::user_dir_path().get_unrelative_path();
    if( user_dir.empty() ) {
        return {};
    }
    return user_dir / std::filesystem::u8path( "cache" ) /
           std::filesystem::u8path( "verified_content.sig" );
}

std::string format_fingerprint_hex( std::uint64_t h1, std::uint64_t h2 )
{
    constexpr char hex[] = "0123456789abcdef";
    std::string out( 32, '0' );
    for( int i = 0; i < 16; ++i ) {
        out[i] = hex[( h1 >> ( ( 15 - i ) * 4 ) ) & 0xfU];
        out[16 + i] = hex[( h2 >> ( ( 15 - i ) * 4 ) ) & 0xfU];
    }
    return out;
}

std::vector<std::string> read_verified_signatures( const std::filesystem::path &disk_path )
{
    std::vector<std::string> sigs;
    std::ifstream in( disk_path, std::ios::binary );
    if( !in ) {
        return sigs;
    }
    std::string line;
    while( std::getline( in, line ) ) {
        if( !line.empty() && line.back() == '\r' ) {
            line.pop_back();
        }
        if( line.size() == 32 ) {
            sigs.push_back( std::move( line ) );
        }
    }
    return sigs;
}

bool is_verified_signature_cached( const std::string &sig )
{
    const std::filesystem::path sig_path = verified_signature_cache_path();
    if( sig_path.empty() || sig.size() != 32 ) {
        return false;
    }
    const std::vector<std::string> sigs = read_verified_signatures( native_file_path( sig_path ) );
    return std::find( sigs.begin(), sigs.end(), sig ) != sigs.end();
}

void store_verified_signature( const std::string &sig )
{
    const std::filesystem::path sig_path = verified_signature_cache_path();
    if( sig_path.empty() || sig.size() != 32 ) {
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories( native_file_path( sig_path.parent_path() ), ec );
    if( ec ) {
        return;
    }
    const std::filesystem::path disk_path = native_file_path( sig_path );
    std::vector<std::string> sigs = read_verified_signatures( disk_path );
    sigs.erase( std::remove( sigs.begin(), sigs.end(), sig ), sigs.end() );
    sigs.insert( sigs.begin(), sig );
    constexpr std::size_t max_verified_signatures = 64;
    if( sigs.size() > max_verified_signatures ) {
        sigs.resize( max_verified_signatures );
    }
    std::filesystem::path tmp_path = disk_path;
    tmp_path += std::filesystem::u8path( ".tmp" );
    std::ofstream out( tmp_path, std::ios::binary | std::ios::trunc );
    if( !out ) {
        return;
    }
    for( const std::string &entry : sigs ) {
        out << entry << '\n';
    }
    out.close();
    if( !out ) {
        std::filesystem::remove( tmp_path, ec );
        return;
    }
    std::filesystem::rename( tmp_path, disk_path, ec );
    if( ec ) {
        std::filesystem::remove( tmp_path, ec );
    }
}

} // namespace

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
    mix_fingerprint_str( fingerprint_h1, fingerprint_h2, tag, value );
}

void DynamicDataLoader::record_loaded_content_file( std::string_view tag,
        const std::filesystem::path &path,
        std::uint64_t size, std::int64_t mtime_ms )
{
    mix_fingerprint_str( fingerprint_h1, fingerprint_h2, tag, path.generic_u8string() );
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

static void load_ignored_type( const JsonObject &jo )
{
    // This does nothing!
    // This function is used for types that are to be ignored
    // (for example for testing or for unimplemented types)
    jo.allow_omitted_members();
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

void DynamicDataLoader::load_data_from_path( const cata_path &path, const std::string &src,
        const lua_data_loader &load_ordered_lua )
{
    load_data_files( path, src, load_ordered_lua, false );
}

void DynamicDataLoader::load_mod_data_from_path( const cata_path &path, const std::string &src,
        const lua_data_loader &load_ordered_lua )
{
    MonsterGroupManager::RecordPlatformMonsterGroupSource( src );
    load_data_files( path, src, load_ordered_lua, true );
}

void DynamicDataLoader::load_data_files( const cata_path &path, const std::string &src,
        const lua_data_loader &load_ordered_lua, bool exclude_interactions )
{
    cata_assert( !finalized &&
                 "Can't load additional data after finalization.  Must be unloaded first." );

    std::vector<cata_path> files;
    if( dir_exist( path.get_unrelative_path() ) ) {
        if( load_ordered_lua ) {
            files = get_ordered_mod_data_files( path, exclude_interactions );
        } else if( exclude_interactions ) {
            files = get_files_from_path_with_path_exclusion( ".json", "mod_interactions", path, true, true );
        } else {
            files = get_files_from_path( ".json", path, true, true );
        }
    } else if( file_exist( path.get_unrelative_path() ) ) {
        files.emplace_back( path );
    }

    // iterate over each file
    for( const cata_path &file : files ) {
        scoped_debug_error_source error_source(
            get_mod_error_source( src, resolve_mod_manager() ) );
        try {
            if( load_ordered_lua && file.get_relative_path().extension() == ".lua" ) {
                load_ordered_lua( src, file );
            } else {
                const std::filesystem::path disk_path = native_file_path( file.get_unrelative_path() );
                std::uint64_t file_size = 0;
                std::int64_t file_mtime_ms = 0;
                if( stat_content_file( disk_path, file_size, file_mtime_ms ) ) {
                    record_loaded_content_file( src, disk_path, file_size, file_mtime_ms );
                }
                JsonValue jsin = json_loader::from_path( file );
                load_all_from_json( jsin, src, path, file );
            }
        } catch( const JsonError &err ) {
            throw std::runtime_error( add_debug_error_source( err.what() ) );
        } catch( const std::exception &err ) {
            throw std::runtime_error( add_debug_error_source( err.what() ) );
        }
    }
}

void DynamicDataLoader::load_mod_interaction_files_from_path(
    const std::vector<mod_id> &loaded_mods,
    options_manager *const opts,
    const mod_manager *const mman,
    const cata_path &path,
    const std::string &src, const mod_interaction_world_options &options,
    const lua_data_loader &load_lua,
    const lua_data_loader &load_ordered_lua )
{
    cata_assert( !finalized &&
                 "Can't load additional data after finalization.  Must be unloaded first." );

    struct interaction_lua_entry {
        cata_path path;
        bool ordered;
    };
    std::multimap<mod_id, std::variant<cata_path, const mod_world_options *, interaction_lua_entry>>
    entries;

    if( dir_exist( path.get_unrelative_path() ) ) {

        // obtain folders within mod_interactions to see if they match loaded mod ids
        const std::vector<cata_path> interaction_folders = get_directories( path, false );

        for( const cata_path &f : interaction_folders ) {
            const mod_id associated_mod = canonical_mod_id( mod_id(
                    f.get_unrelative_path().filename().string() ) );
            bool is_mod_loaded = std::find( loaded_mods.begin(), loaded_mods.end(),
                                            associated_mod ) != loaded_mods.end();

            if( is_mod_loaded ) {
                const std::vector<cata_path> interaction_files = load_ordered_lua
                    ? get_ordered_mod_data_files( f, false )
                    : get_files_from_path( ".json", f, true, true );
                for( const cata_path &file : interaction_files ) {
                    if( load_ordered_lua && file.get_relative_path().extension() == ".lua" ) {
                        entries.emplace( associated_mod, interaction_lua_entry{ file, true } );
                    } else {
                        entries.emplace( associated_mod, file );
                    }
                }
                const cata_path lua_entry = f / "main.lua";
                if( file_exist( lua_entry.get_unrelative_path() ) ) {
                    entries.emplace( associated_mod, interaction_lua_entry{ lua_entry, false } );
                }
            }
        }
    }
    for( const auto &[companion, overrides] : options ) {
        const mod_id associated_mod = canonical_mod_id( mod_id( companion ) );
        if( std::find( loaded_mods.begin(), loaded_mods.end(), associated_mod ) != loaded_mods.end() ) {
            entries.emplace( associated_mod, &overrides );
        }
    }
    const mod_manager *const effective_mman = resolve_mod_manager( mman );
    // Lua options follow the JSON for the same companion, before the next one.
    for( const auto &[companion, entry] : entries ) {
        const std::string interaction_src = string_format( "%s#%s", src, companion.str() );
        MonsterGroupManager::RecordPlatformMonsterGroupSource( interaction_src );
        scoped_debug_error_source error_source(
            get_mod_error_source( interaction_src, effective_mman ) );
        try {
            if( const cata_path *file = std::get_if<cata_path>( &entry ) ) {
                const std::filesystem::path disk_path = native_file_path( file->get_unrelative_path() );
                std::uint64_t file_size = 0;
                std::int64_t file_mtime_ms = 0;
                if( stat_content_file( disk_path, file_size, file_mtime_ms ) ) {
                    record_loaded_content_file( interaction_src, disk_path, file_size, file_mtime_ms );
                }
                JsonValue jsin = json_loader::from_path( *file );
                load_all_from_json( jsin, interaction_src, path, *file );
            } else if( const auto *overrides = std::get_if<const mod_world_options *>( &entry ) ) {
                record_loaded_content_token( "mod_interaction_world_options", interaction_src );
                for( const auto &[opt_key, opt_val] : **overrides ) {
                    record_loaded_content_token( "mod_opt_key", opt_key );
                    std::visit( [this]( const auto & v ) {
                        std::ostringstream oss;
                        oss << v;
                        record_loaded_content_token( "mod_opt_val", oss.str() );
                    }, opt_val );
                }
                if( opts != nullptr ) {
                    opts->apply_mod_world_options( interaction_src, **overrides );
                }
            } else {
                const auto &lua = std::get<interaction_lua_entry>( entry );
                const auto &loader = lua.ordered ? load_ordered_lua : load_lua;
                if( loader ) {
                    loader( interaction_src, lua.path );
                }
            }
        } catch( const JsonError &err ) {
            throw std::runtime_error( add_debug_error_source( err.what() ) );
        } catch( const std::exception &err ) {
            throw std::runtime_error( add_debug_error_source( err.what() ) );
        }
    }
}

void DynamicDataLoader::load_mod_interaction_files_from_path( const cata_path &path,
        const std::string &src, const mod_interaction_world_options &options,
        const lua_data_loader &load_lua,
        const lua_data_loader &load_ordered_lua )
{
    const WORLD *cur = bound_world_ != nullptr ? bound_world_ :
                       ( bound_runtime_ != nullptr ? bound_runtime_->current_world() : nullptr );
    static const std::vector<mod_id> empty_mods;
    const std::vector<mod_id> &loaded_mods = cur != nullptr ? cur->active_mod_order : empty_mods;
    options_manager *const opts = options_ != nullptr ? options_ : ( bound_runtime_ != nullptr ? bound_runtime_->options() : nullptr );
    const mod_manager *const resolved_mman = resolve_mod_manager();
    load_mod_interaction_files_from_path( loaded_mods, opts, resolved_mman, path, src,
                                          options, load_lua, load_ordered_lua );
}

void DynamicDataLoader::load_all_from_json( const JsonValue &jsin, const std::string &src,
        const cata_path &base_path, const cata_path &full_path )
{
    if( jsin.test_object() ) {
        // find type and dispatch single object
        JsonObject jo = jsin.get_object();
        load_object( jo, src, base_path, full_path );
    } else if( jsin.test_array() ) {
        JsonArray ja = jsin.get_array();
        // find type and dispatch each object until array close
        for( JsonObject jo : ja ) {
            load_object( jo, src, base_path, full_path );
        }
    } else {
        // not an object or an array?
        jsin.throw_error( "expected object or array" );
    }
    ccb::sim::session::pump_input_events();
}

void DynamicDataLoader::set_mod_load_order( const std::vector<mod_id> &mods )
{
    mod_load_order = mods;
    record_loaded_content_token( "mod_order_count", std::to_string( mods.size() ) );
    for( const mod_id &mod : mods ) {
        record_loaded_content_token( "mod_order", mod.str() );
    }
}

std::tuple<int, std::size_t, std::string_view> DynamicDataLoader::source_load_order(
    const std::string_view source ) const
{
    if( source == "core" ) {
        return { 0, 0, {} };
    }
    const std::size_t separator = source.find( '#' );
    const std::string_view owner = source.substr( 0, separator );
    const auto found = std::find_if( mod_load_order.begin(), mod_load_order.end(),
    [owner]( const mod_id & id ) {
        return id.str() == owner;
    } );
    if( found == mod_load_order.end() ) {
        return { 3, 0, {} };
    }
    const auto index = static_cast<std::size_t>( found - mod_load_order.begin() );
    if( separator == std::string_view::npos ) {
        return { 1, index, {} };
    }
    return { 2, index, source.substr( separator + 1 ) };
}

void DynamicDataLoader::unload_data()
{
    mod_load_order.clear();
    finalized = false;
    fingerprint_h1 = 0xcbf29ce484222325ULL;
    fingerprint_h2 = 0x100000001b3f5a79ULL;
    errors_at_load_start = debugmsg_count();
    record_loaded_content_token( "verify_fmt", "CCBV01" );
    const char *ver = getVersionString();
    record_loaded_content_token( "version",
                                 ver != nullptr ? std::string_view( ver ) : std::string_view( "" ) );
    record_loaded_content_token( "build_date", __DATE__ );
    record_loaded_content_token( "build_time", __TIME__ );
    record_loaded_content_token( "ptr_size", std::to_string( sizeof( void * ) ) );
#if defined(TILES)
    record_loaded_content_token( "tiles_build", "1" );
#else
    record_loaded_content_token( "tiles_build", "0" );
#endif

    achievement::reset();
    activity_type::reset();
    add_type::reset();
    ammo_effects::reset();
    explosion_lights::reset();
    ammunition_type::reset();
    anatomy::reset();
    ascii_art::reset();
    bash_damage_profile::reset();
    behavior::reset();
    body_part_type::reset();
    butchery_requirements::reset();
    sub_body_part_type::reset();
    bodygraph::reset();
    climbing_aid::reset();
    weapon_category::reset();
    clear_techniques_and_martial_arts();
    character_modifier::reset();
    clothing_mods::reset();
    construction_categories::reset();
    construction_groups::reset();
    damage_type::reset();
    damage_info_order::reset();
    dimension_world::reset_all();
    disease_type::reset();
    dreams.clear();
    emit::reset();
    help::reset();
    enchantment::reset();
    end_screen::reset();
    event_statistic::reset();
    event_transformation::reset();
    faction_mission::reset();
    faction_template::reset();
    faults::reset();
    pp_generators::reset();
    field_types::reset();
    field_type_migrations::reset();
    gates::reset();
    harvest_drop_type::reset();
    harvest_list::reset();
    item_action_generator::generator().reset();
    item_category::reset();
    items::reset();
    jmath_func::reset();
    json_flag::reset();
    connect_group::reset();
    limb_score::reset();
    mapgen_palette::reset();
    materials::reset();
    mission_type::reset();
    mod_migrations::reset();
    move_mode::reset();
    monfactions::reset();
    mon_flag::reset();
    MonsterGenerator::generator().reset();
    MonsterGroupManager::ClearMonsterGroups();
    morale_type_data::reset();
    mutation_branch::reset_all();
    mutation_category_trait::reset();
    reset_mutation_types();
    mutations_category.clear();
    npc_class::reset_npc_classes();
    npc_template::reset();
    option_slider::reset();
    overmap_connections::reset();
    overmap_land_use_codes::reset();
    overmap_locations::reset();
    oter_vision::reset();
    city::reset();
    overmap_specials::reset();
    overmap_special_migration::reset();
    overmap_terrains::reset();
    overmap::reset_oter_id_migrations();
    overmap::reset_oter_id_camp_migrations();
    map_data_placeholders::reset();
    profession::reset();
    profession_blacklist::reset();
    profession_group::reset();
    proficiency::reset();
    proficiency_category::reset();
    proficiency_migration::reset();
    reset_pet_slots();
    reset_riding_config();
    mood_face::reset();
    speed_description::reset();
    quality::reset();
    region_settings_river::reset();
    region_settings_lake::reset();
    region_settings_ocean::reset();
    region_settings_ravine::reset();
    region_settings_forest::reset();
    region_settings_highway::reset();
    region_settings_forest_trail::reset();
    region_settings_city::reset();
    region_settings_terrain_furniture::reset();
    region_terrain_furniture::reset();
    region_settings_forest_mapgen::reset();
    region_settings_map_extras::reset();
    forest_biome_component::reset();
    forest_biome_mapgen::reset();
    map_extra_collection::reset();
    region_settings::reset();
    reset_monster_adjustment();
    recipe_dictionary::reset();
    recipe_group::reset();
    relic_procgen_data::reset();
    requirement_data::reset();
    reset_bionics();
    reset_constructions();
    reset_effect_types();
    effect_migration::reset();
    reset_furn_ter();
    reset_mapgens();
    MapExtras::clear();
    reset_mod_tileset();
    reset_overlay_ordering();
    reset_recipe_categories();
    reset_scenarios_blacklist();
    reset_speech();
    rotatable_symbols::reset();
    scenario::reset();
    scent_type::reset();
    score::reset();
    shopkeeper_blacklist::reset();
    shopkeeper_whitelist::reset();
    shopkeeper_cons_rates::reset();
    Skill::reset();
    SkillDisplayType::reset();
    SNIPPET.clear_snippets();
    magic_type::reset_all();
    spell_type::reset_all();
    spell_migration::reset();
    start_locations::reset();
    ter_furn_migrations::reset();
    ter_furn_transform::reset();
    trap::reset();
    trap_migrations::reset();
    unload_talk_topics();
    RGBColor::unload_names();
    VehiclePalette::reset();
    VehicleGroup::reset();
    VehiclePlacement::reset();
    VehicleSpawn::reset();
    vehicles::reset_prototypes();
    vitamins::reset();
    vehicles::parts::reset();
    vpart_category::reset();
    vpart_location::reset();
    vpart_migration::reset();
    wound_type::reset();
    wound_fix::reset();
    weakpoints::reset();
    weather_generator::reset();
    regional_climate::reset( runtime() );
    weather_types::reset();
    widget::reset();
    zone_type::reset();
}

// void DynamicDataLoader::finalize_loaded_data()
// {
//     // Create a dummy that will not display anything
//     // TODO: Make it print to stdout?
//     background_pane bg;
//     finalize_loaded_data( );
// }

void DynamicDataLoader::finalize_loaded_data()
{
    finalize_loaded_data( nullptr );
}

void DynamicDataLoader::finalize_loaded_data( const WORLD *const world )
{
    cata_assert( !finalized && "Can't finalize the data twice." );
    cata_assert( !stream_cache && "Expected stream cache to be null before finalization" );

    on_out_of_scope reset_stream_cache( [this]() {
        stream_cache.reset();
    } );
    stream_cache = std::make_unique<cached_streams>();

    using named_entry = std::pair<std::string, std::function<void()>>;
    const std::vector<named_entry> entries = {{
            { _( "Flags" ), &json_flag::finalize_all },
            { _( "Option sliders" ), &option_slider::finalize_all },
            { _( "Addictions" ), &add_type::finalize_all },
            { _( "ASCII Art" ), &ascii_art::finalize_all },
            { _( "Bash damage profiles" ), &bash_damage_profile::finalize_all },
            { _( "Body parts" ), &body_part_type::finalize_all },
            { _( "Sub body parts" ), &sub_body_part_type::finalize_all },
            { _( "Body graphs" ), &bodygraph::finalize_all },
            { _( "Bionics" ), &bionic_data::finalize_bionic },
            { _( "Butchery Requirements" ), &butchery_requirements::finalize_all },
            { _( "Character Modifiers" ), &character_modifier::finalize_all },
            { _( "Clothing Mods" ), &clothing_mod::finalize_all },
            { _( "Construction Categories" ), &construction_categories::finalize },
            { _( "Construction Groups" ), &construction_groups::finalize },
            { _( "Crafting Categories" ), &crafting_category::finalize_all },
            { _( "Damage Types" ), &damage_type::finalize_all },
            { _( "Damage info orders" ), &damage_info_order::finalize_all },
            { _( "Dimensions" ), &dimension_world::finalize_all },
            { _( "Diseases" ), &disease_type::finalize_all },
            { _( "Weather types" ), &weather_types::finalize_all },
            { _( "Weather generators" ), &weather_generator::finalize_all },
            { _( "Field types" ), &field_types::finalize_all },
            { _( "Ammo effects" ), &ammo_effects::finalize_all },
            { _( "Emissions" ), &emit::finalize },
            { _( "Enchantments" ), &enchantment::finalize_all },
            { _( "Event Statistics" ), &event_statistic::finalize_all },
            { _( "Event Transformations" ), &event_transformation::finalize_all },
            { _( "Faults" ), &faults::finalize },
            { _( "Post-process generators" ), &pp_generators::finalize },
            { _( "Furniture" ), &finalize_furniture },
            { _( "Gates" ), &gates::finalize },
            { _( "Harvest Drop Types" ), &harvest_drop_type::finalize_all },
            { _( "Item Categories" ), &item_category::finalize_all },
            { _( "Materials" ), &material_type::finalize_all },
            { _( "Items" ), &items::finalize_all },
            { _( "Limb Scores" ), &limb_score::finalize_all },
            {
                _( "Crafting requirements" ), []()
                {
                    requirement_data::finalize();
                }
            },
            { _( "Vehicle part categories" ), &vpart_category::finalize_all },
            { _( "Vehicle parts" ), &vehicles::parts::finalize },
            { _( "Traps" ), &trap::finalize_all },
            { _( "Terrain" ), &set_ter_ids },
            { _( "Furniture" ), &set_furn_ids },
            { _( "Overmap land use codes" ), &overmap_land_use_codes::finalize },
            { _( "Overmap terrain" ), &overmap_terrains::finalize },
            { _( "Overmap connections" ), &overmap_connections::finalize },
            { _( "Overmap specials" ), &overmap_specials::finalize },
            { _( "Overmap locations" ), &overmap_locations::finalize },
            { _( "Cities" ), &city::finalize_all },
            { _( "Math functions" ), &jmath_func::finalize_all },
            { _( "Start locations" ), &start_locations::finalize_all },
            { _( "Vehicle part locations" ), &vpart_location::finalize_all },
            { _( "Vehicle part migrations" ), &vpart_migration::finalize },
            { _( "Vehicle prototypes" ), &vehicles::finalize_prototypes },
            { _( "Map Extras" ), &map_extra::finalize_all },
            { _( "Magic Types" ), &magic_type::finalize_all },
            { _( "Martial Arts" ), &martialart::finalize_all },
            { _( "Martial Art Techniques" ), &ma_technique::finalize_all },
            { _( "Monster Flags" ), &mon_flag::finalize_all },
            { _( "Mood Faces" ), &mood_face::finalize_all },
            { _( "Morale Types" ), &morale_type_data::finalize_all },
            { _( "Mapgen weights" ), &calculate_mapgen_weights },
            { _( "Mapgen parameters" ), &overmap_specials::finalize_mapgen_parameters },
            { _( "Behaviors" ), &behavior::finalize },
            {
                _( "Monster types" ), []()
                {
                    set_mon_flag_ids();
                    MonsterGenerator::generator().finalize_mtypes();
                }
            },
            { _( "Monster groups" ), &MonsterGroupManager::FinalizeMonsterGroups },
            { _( "Monster factions" ), &monfactions::finalize },
            { _( "Factions" ), [this]() { if( bound_runtime_ != nullptr ) { npc_factions::finalize( *bound_runtime_ ); } } },
            { _( "Move modes" ), &move_mode::finalize_all },
            { _( "Constructions" ), &finalize_constructions },
            { _( "Crafting recipes" ), &recipe_dictionary::finalize },
            { _( "Recipe groups" ), &recipe_group::check },
            { _( "Martial arts" ), &finalize_martial_arts },
            { _( "Scenarios" ), &scenario::finalize_all },
            { _( "Spells" ), &spell_type::finalize_all },
            { _( "Climbing aids" ), &climbing_aid::finalize_all },
            { _( "NPC classes" ), &npc_class::finalize_all },
            { _( "Overmap Vision Levels" ), &oter_vision::finalize_all },
            { _( "Overmap Special Migrations" ), &overmap_special_migration::finalize_all },
            { _( "Overmap placeholders" ), &map_data_placeholders::finalize },
            { _( "Professions" ), &profession::finalize_all },
            { _( "Proficiencies" ), &proficiency::finalize_all },
            { _( "Proficiency Categories" ), &proficiency_category::finalize_all },
            { _( "Pet slots" ), &pet_slot::finalize_all },
            { _( "Qualities" ), &quality::finalize_all },
            { _( "Recipe Groups" ), &recipe_group::finalize },
            { _( "Region Settings" ), &region_settings::finalize_all },
            { _( "Relic Procedural Generations" ), &relic_procgen_data::finalize_all },
            { _( "Speed Descriptions" ), &speed_description::finalize_all },
            { _( "Species" ), &species_type::finalize_all },
            { _( "Scent Types" ), &scent_type::finalize_all },
            { _( "Scores" ), &score::finalize_all },
            { _( "Shopkeeper Blacklists" ), &shopkeeper_blacklist::finalize_all },
            { _( "Shopkeeper Whitelists" ), &shopkeeper_whitelist::finalize_all },
            { _( "Shopkeeper Consumption Rates" ), &shopkeeper_cons_rates::finalize_all },
            { _( "Terrain" ), &finalize_terrain },
            { _( "Terrain/Furniture Transforms" ), &ter_furn_transform::finalize_all },
            { _( "Missions" ), &mission_type::finalize_all },
            { _( "Harvest lists" ), &harvest_list::finalize_all },
            { _( "Anatomies" ), &anatomy::finalize_all },
            { _( "Mutations" ), &mutation_branch::finalize_all },
            { _( "Achievements" ), &achievement::finalize_all },
            { _( "Widgets" ), &widget::finalize_all },
            { _( "Weakpoint Families" ), &weakpoints::finalize_all },
            { _( "Weapon Categories" ), &weapon_category::finalize_all },
            { _( "Wounds" ), &wound_type::finalize_all },
            { _( "Wound Fixes" ), &wound_fix::finalize_all },
            { _( "Zone Types" ), &zone_type::finalize_all },
#if defined(TILES)
            { _( "Tileset" ), &ccb::sim::session::load_tileset },
#endif
            { _( "Math expressions" ), &finalize_conditions },
        }
    };

    for( const named_entry &e : entries ) {
        ccb::sim::session::loading_ui_show( _( "Finalizing" ), e.first );
        e.second();
    }

    options_manager *const opts = options_ != nullptr ? options_ : ( bound_runtime_ != nullptr ? bound_runtime_->options() : nullptr );
    const bool skip_verification = opts != nullptr && opts->has_option( "SKIP_VERIFICATION" ) &&
                                   opts->get_option( "SKIP_VERIFICATION" ).value_as<bool>();
    if( !skip_verification ) {
        std::uint64_t sig_h1 = fingerprint_h1;
        std::uint64_t sig_h2 = fingerprint_h2;
        const options_manager::options_container *world_opts =
            opts != nullptr ? opts->get_world_options() : nullptr;
        if( world_opts == nullptr ) {
            const WORLD *const cur = world != nullptr ? world :
                                     ( bound_world_ != nullptr ? bound_world_ :
                                       ( bound_runtime_ != nullptr ? bound_runtime_->current_world() : nullptr ) );
            world_opts = cur != nullptr ? &cur->WORLD_OPTIONS : nullptr;
        }
        if( world_opts != nullptr ) {
            std::vector<std::string> opt_keys;
            opt_keys.reserve( world_opts->size() );
            for( const auto &[opt_name, opt_val] : *world_opts ) {
                ( void )opt_val;
                opt_keys.push_back( opt_name );
            }
            std::sort( opt_keys.begin(), opt_keys.end() );
            for( const std::string &opt_name : opt_keys ) {
                mix_fingerprint_str( sig_h1, sig_h2, "wopt_key", opt_name );
                if( opts != nullptr && opts->has_option( opt_name ) ) {
                    mix_fingerprint_str( sig_h1, sig_h2, "wopt_val",
                                         opts->get_option( opt_name ).getValue( true ) );
                }
            }
        }
        if( opts != nullptr && opts->has_option( "USE_TILES" ) ) {
            mix_fingerprint_str( sig_h1, sig_h2, "use_tiles",
                                 opts->get_option( "USE_TILES" ).getValue( true ) );
        }
        if( opts != nullptr && opts->has_option( "TILES" ) ) {
            mix_fingerprint_str( sig_h1, sig_h2, "tileset",
                                 opts->get_option( "TILES" ).getValue( true ) );
        }
        const std::string content_sig = format_fingerprint_hex( sig_h1, sig_h2 );
        const bool can_skip = !test_mode && !force_verification &&
                              debugmsg_count() == errors_at_load_start &&
                              is_verified_signature_cached( content_sig );
        if( can_skip ) {
            DebugLog( D_INFO, D_MAIN )
                    << "Skipping redundant data verification (cached content signature "
                    << content_sig << ")";
        } else {
            check_consistency();
            if( !test_mode && debugmsg_count() == errors_at_load_start ) {
                store_verified_signature( content_sig );
            }
        }
    }
    finalized = true;
}

void DynamicDataLoader::check_consistency()
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( nullptr ) );
    using named_entry = std::pair<std::string, std::function<void()>>;
    const std::vector<named_entry> entries = {{
            { _( "Flags" ), &json_flag::check_consistency },
            { _( "Option sliders" ), &option_slider::check_consistency },
            {
                _( "Crafting requirements" ), []()
                {
                    requirement_data::check_consistency();
                }
            },
            { _( "Vitamins" ), &vitamins::check },
            { _( "Weather types" ), &weather_types::check_consistency },
            { _( "Weapon categories" ), &weapon_category::verify_weapon_categories },
            { _( "Field types" ), &field_types::check_consistency },
            { _( "Field type migrations" ), &field_type_migrations::check },
            { _( "Ammo effects" ), &ammo_effects::check_consistency },
            { _( "Explosion lights" ), &explosion_lights::check_consistency },
            { _( "Emissions" ), &emit::check_consistency },
            { _( "Effect types" ), &effect_type::check_consistency },
            { _( "Effect migration" ), &effect_migration::check },
            { _( "Activities" ), &activity_type::check_consistency },
            { _( "Addiction types" ), &add_type::check_add_types },
            { _( "Bash damage profiles" ), &bash_damage_profile::check_all },
            { _( "Items" ), &items::check_consistency },
            { _( "Materials" ), &materials::check },
            { _( "Faults" ), &faults::check_consistency },
            { _( "Post-process generators" ), &pp_generators::check_consistency },
            { _( "Proficiency migration" ), &proficiency_migration::check },
            { _( "Pet slots" ), &pet_slot::check_consistency },
            { _( "Vehicle parts" ), &vehicles::parts::check },
            { _( "Vehicle part locations" ), &vpart_location::check_all },
            { _( "Vehicle part migrations" ), &vpart_migration::check },
            { _( "Vehicle color palettes" ), &VehiclePalette::check },
            { _( "Mapgen definitions" ), [this]() { check_mapgen_definitions( bound_runtime_ ); } },
            { _( "Mapgen palettes" ), &mapgen_palette::check_definitions },
            {
                _( "Monster types" ), []()
                {
                    MonsterGenerator::generator().check_monster_definitions();
                }
            },
            { _( "Monster groups" ), &MonsterGroupManager::check_group_definitions },
            { _( "Furniture and terrain" ), &check_furniture_and_terrain },
            { _( "Furniture and terrain migrations" ), &ter_furn_migrations::check },
            { _( "Constructions" ), &check_constructions },
            { _( "Crafting recipes" ), &recipe_dictionary::check_consistency },
            { _( "Professions" ), &profession::check_definitions },
            { _( "Profession groups" ), &profession_group::check_profession_group_consistency },
            { _( "Martial arts" ), &check_martialarts },
            { _( "Climbing aid" ), &climbing_aid::check_consistency },
            { _( "Mutations" ), &mutation_branch::check_consistency },
            { _( "Mutation categories" ), &mutation_category_trait::check_consistency },
            {
                _( "Mod migrations" ), [this]()
                {
                    const mod_manager *const mman = bound_runtime_ != nullptr && bound_runtime_->worlds() != nullptr ?
                                                    &bound_runtime_->worlds()->get_mod_manager() : nullptr;
                    mod_migrations::check( mman );
                }
            },
            { _( "Overmap land use codes" ), &overmap_land_use_codes::check_consistency },
            { _( "Overmap connections" ), &overmap_connections::check_consistency },
            { _( "Overmap terrain" ), &overmap_terrains::check_consistency },
            { _( "Overmap terrain vision" ), &oter_vision::check_oter_vision },
            { _( "Overmap locations" ), &overmap_locations::check_consistency },
            { _( "Cities" ), &city::check_consistency },
            { _( "Overmap specials" ), &overmap_specials::check_consistency },
            { _( "Map extras" ), &MapExtras::check_consistency },
            { _( "Scenarios" ), &scenario::check_all },
            { _( "Shop rates" ), &shopkeeper_cons_rates::check_all },
            { _( "Start locations" ), &start_locations::check_consistency },
            { _( "Ammunition types" ), &ammunition_type::check_consistency },
            { _( "Traps" ), &trap::check_consistency },
            { _( "Trap migrations" ), &trap_migrations::check },
            { _( "Bionics" ), &bionic_data::check_bionic_consistency },
            { _( "Gates" ), &gates::check },
            { _( "NPC classes" ), &npc_class::check_consistency },
            { _( "Behaviors" ), &behavior::check_consistency },
            { _( "Mission types" ), &mission_type::check_consistency },
            {
                _( "Item actions" ), []()
                {
                    item_action_generator::generator().check_consistency();
                }
            },
            { _( "Harvest lists" ), &harvest_list::check_consistency },
            { _( "NPC templates" ), &npc_template::check_consistency },
            { _( "Body parts" ), &body_part_type::check_consistency },
            { _( "Body graphs" ), &bodygraph::check_all },
            { _( "Anatomies" ), &anatomy::check_consistency },
            { _( "Spells" ), &spell_type::check_consistency },
            { _( "Spell migration" ), &spell_migration::check },
            { _( "Transformations" ), &event_transformation::check_consistency },
            { _( "Statistics" ), &event_statistic::check_consistency },
            { _( "Scent types" ), &scent_type::check_scent_consistency },
            { _( "Scores" ), &score::check_consistency },
            { _( "Achievements" ), &achievement::check_consistency },
            { _( "Disease types" ), &disease_type::check_disease_consistency },
            { _( "Factions" ), &faction_template::check_consistency },
            { _( "Damage types" ), &damage_type::check },
            { _( "Wounds" ), &wound_type::check_consistency },
            { _( "Wound fixes" ), &wound_fix::check_consistency },
            { _( "Faction missions" ), &faction_mission::check_consistency },
            { _( "Relic Procedural Generations" ), &relic_procgen_data::check_consistency },
            { _( "Skills" ), &Skill::check_consistency }
        }
    };

    for( const named_entry &e : entries ) {
        ccb::sim::session::loading_ui_show( _( "Verifying" ), e.first );
        e.second();
    }
}
