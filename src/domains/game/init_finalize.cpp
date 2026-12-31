#include "domains/game/init.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/systems/cata_path.h"
#include "domains/systems/memory_fast.h"
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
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
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/crafting/recipe_categories.h"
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
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/items/harvest.h"
#include "domains/systems/help.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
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
#include "domains/missions/mission.h"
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


#include "domains/game/init_internal.h"
#include "domains/npc/npc.h"

namespace
{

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

using named_entry = std::pair<std::string, std::function<void()>>;

void run_named_entries( const std::string &phase, const std::vector<named_entry> &entries )
{
    static const bool profile_startup = std::getenv( "CCB_STARTUP_PROFILE" ) != nullptr;
    using clock = std::chrono::steady_clock;
    const clock::time_point phase_t0 = profile_startup ? clock::now() : clock::time_point{};
    for( const named_entry &e : entries ) {
        ccb::sim::session::loading_ui_show( phase, e.first );
        if( !profile_startup ) {
            e.second();
            continue;
        }
        const clock::time_point t0 = clock::now();
        e.second();
        const double elapsed_ms = std::chrono::duration<double, std::milli>( clock::now() - t0 ).count();
        if( elapsed_ms >= 10.0 ) {
            DebugLog( D_INFO, D_MAIN )
                    << "[startup_profile] " << phase << "/" << e.first
                    << ": " << elapsed_ms << " ms";
        }
    }
    if( profile_startup ) {
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    clock::now() - phase_t0 ).count();
        DebugLog( D_INFO, D_MAIN )
                << "[startup_profile] " << phase << " total: " << total_ms << " ms";
    }
}

void run_finalization_batch_2( ccb::sim::WorldRuntime *const rt )
{
    const std::vector<named_entry> entries = {{
            { _( "Traps" ), &trap::finalize_all },
            { _( "Terrain" ), &set_ter_ids },
            { _( "Furniture" ), &set_furn_ids },
            { _( "Overmap land use codes" ), &overmap_land_use_codes::finalize },
            { _( "Overmap terrain" ), &overmap_terrains::finalize },
            { _( "Overmap locations" ), &overmap_locations::finalize },
            { _( "Overmap connections" ), &overmap_connections::finalize },
            { _( "Overmap specials" ), &overmap_specials::finalize },
            { _( "Cities" ), &city::finalize_all },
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
            {
                _( "Factions" ), [rt]()
                {
                    if( rt != nullptr ) {
                        npc_factions::finalize( *rt );
                    }
                }
            },
            { _( "Move modes" ), &move_mode::finalize_all },
            { _( "Constructions" ), &finalize_constructions },
            { _( "Crafting recipes" ), &recipe_dictionary::finalize },
            { _( "Recipe groups" ), &recipe_group::check },
            { _( "Martial arts" ), &finalize_martial_arts },
            { _( "Scenarios" ), &scenario::finalize_all },
            { _( "Spells" ), &spell_type::finalize_all },
            { _( "Climbing aids" ), &climbing_aid::finalize_all },
        }
    };
    run_named_entries( _( "Finalizing" ), entries );
}

void run_finalization_batch_3()
{
    const std::vector<named_entry> entries = {{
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
        }
    };
    run_named_entries( _( "Finalizing" ), entries );
}

std::string build_content_signature(
    const options_manager *const opts, const WORLD *const cur,
    std::uint64_t sig_h1, std::uint64_t sig_h2 )
{
    const options_manager::options_container *world_opts =
        opts != nullptr ? opts->get_world_options() : nullptr;
    if( world_opts == nullptr && cur != nullptr ) {
        world_opts = &cur->WORLD_OPTIONS;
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
            ccb::internal::init_split::mix_fingerprint_str( sig_h1, sig_h2, "wopt_key", opt_name );
            if( opts != nullptr && opts->has_option( opt_name ) ) {
                ccb::internal::init_split::mix_fingerprint_str(
                    sig_h1, sig_h2, "wopt_val", opts->get_option( opt_name ).getValue( true ) );
            }
        }
    }
    if( opts != nullptr && opts->has_option( "USE_TILES" ) ) {
        ccb::internal::init_split::mix_fingerprint_str(
            sig_h1, sig_h2, "use_tiles", opts->get_option( "USE_TILES" ).getValue( true ) );
    }
    if( opts != nullptr && opts->has_option( "TILES" ) ) {
        ccb::internal::init_split::mix_fingerprint_str(
            sig_h1, sig_h2, "tileset", opts->get_option( "TILES" ).getValue( true ) );
    }
    return format_fingerprint_hex( sig_h1, sig_h2 );
}

} // namespace

void DynamicDataLoader::run_finalization_batch_1()
{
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
        }
    };
    run_named_entries( _( "Finalizing" ), entries );
}

void DynamicDataLoader::run_consistency_batch_1( ccb::sim::WorldRuntime *const rt )
{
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
            {
                _( "Mapgen definitions" ), [rt]()
                {
                    check_mapgen_definitions( rt );
                }
            },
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
                _( "Mod migrations" ), [rt]()
                {
                    const mod_manager *const mman = rt != nullptr && rt->worlds() != nullptr ?
                    &rt->worlds()->get_mod_manager() : nullptr;
                    mod_migrations::check( mman );
                }
            },
        }
    };
    run_named_entries( _( "Verifying" ), entries );
}

void DynamicDataLoader::run_consistency_batch_2()
{
    const std::vector<named_entry> entries = {{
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
    run_named_entries( _( "Verifying" ), entries );
}

struct DynamicDataLoader::cached_streams {
    lru_cache<std::string, shared_ptr_fast<std::istringstream>> cache;
};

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


    run_finalization_batch_1();
    run_finalization_batch_2( bound_runtime_ );
    run_finalization_batch_3();

    options_manager *const opts = options_ != nullptr ? options_ :
                                  ( bound_runtime_ != nullptr ? bound_runtime_->options() : nullptr );
    const bool skip_verification = opts != nullptr && opts->has_option( "SKIP_VERIFICATION" ) &&
                                   opts->get_option( "SKIP_VERIFICATION" ).value_as<bool>();
    if( !skip_verification ) {
        const WORLD *const cur = world != nullptr ? world :
                                 ( bound_world_ != nullptr ? bound_world_ :
                                   ( bound_runtime_ != nullptr ? bound_runtime_->current_world() : nullptr ) );
        const std::string content_sig = build_content_signature( opts, cur, fingerprint_h1,
                                        fingerprint_h2 );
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
    run_consistency_batch_1( bound_runtime_ );
    run_consistency_batch_2();
}

std::string DynamicDataLoader::compute_setup_options_signature(
    const options_manager *const opts, const WORLD *const cur )
{
    std::uint64_t h1 = 0xcbf29ce484222325ULL;
    std::uint64_t h2 = 0x100000001b3f5a79ULL;
    const options_manager::options_container *world_opts =
        cur != nullptr ? &cur->WORLD_OPTIONS :
        ( opts != nullptr ? opts->get_world_options() : nullptr );
    if( world_opts != nullptr ) {
        std::vector<std::string> opt_keys;
        opt_keys.reserve( world_opts->size() );
        for( const auto &[opt_name, opt_val] : *world_opts ) {
            ( void )opt_val;
            opt_keys.push_back( opt_name );
        }
        std::sort( opt_keys.begin(), opt_keys.end() );
        for( const std::string &opt_name : opt_keys ) {
            ccb::internal::init_split::mix_fingerprint_str( h1, h2, "wopt_key", opt_name );
            const auto it = world_opts->find( opt_name );
            if( it != world_opts->end() ) {
                ccb::internal::init_split::mix_fingerprint_str(
                    h1, h2, "wopt_val", it->second.getValue( true ) );
            }
        }
    }
    if( opts != nullptr && opts->has_option( "USE_TILES" ) ) {
        ccb::internal::init_split::mix_fingerprint_str(
            h1, h2, "use_tiles", opts->get_option( "USE_TILES" ).getValue( true ) );
    }
    if( opts != nullptr && opts->has_option( "TILES" ) ) {
        ccb::internal::init_split::mix_fingerprint_str(
            h1, h2, "tileset", opts->get_option( "TILES" ).getValue( true ) );
    }
    return format_fingerprint_hex( h1, h2 );
}

void DynamicDataLoader::record_reusable_setup_stamp(
    std::vector<mod_id> canonical_mods, const bool has_custom_world_mods,
    std::string language, std::string options_signature )
{
    reusable_setup_stamp_.valid = finalized;
    reusable_setup_stamp_.has_custom_world_mods = has_custom_world_mods;
    reusable_setup_stamp_.canonical_mods = std::move( canonical_mods );
    reusable_setup_stamp_.language = std::move( language );
    reusable_setup_stamp_.options_signature = std::move( options_signature );
}

bool DynamicDataLoader::can_reuse_finalized_setup(
    const std::vector<mod_id> &canonical_mods, const bool has_custom_world_mods,
    const std::string_view language, const std::string_view options_signature ) const noexcept
{
    return finalized &&
           reusable_setup_stamp_.valid &&
           !has_custom_world_mods &&
           !reusable_setup_stamp_.has_custom_world_mods &&
           reusable_setup_stamp_.canonical_mods == canonical_mods &&
           reusable_setup_stamp_.language == language &&
           reusable_setup_stamp_.options_signature == options_signature;
}

void DynamicDataLoader::invalidate_reusable_setup_stamp() noexcept
{
    reusable_setup_stamp_ = reusable_setup_stamp{};
}
