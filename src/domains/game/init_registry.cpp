#include "domains/game/init.h"

#include "domains/systems/cata_path.h"
#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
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
#include "domains/systems/cata_assert.h"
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
#include "domains/systems/filesystem.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/systems/get_version.h"
#include "domains/items/harvest.h"
#include "domains/systems/help.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/systems/json_loader.h"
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
#include "domains/npc/npc.h"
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

namespace
{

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

void unload_world_and_map_data()
{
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
}

void unload_items_vehicles_and_misc_data( ccb::sim::WorldRuntime *const rt )
{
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
    regional_climate::reset( rt );
    weather_types::reset();
    widget::reset();
    zone_type::reset();
}


} // namespace

void DynamicDataLoader::unload_gameplay_and_creature_data()
{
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
}

void DynamicDataLoader::unload_data()
{
    invalidate_reusable_setup_stamp();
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

    unload_gameplay_and_creature_data();
    unload_world_and_map_data();
    unload_items_vehicles_and_misc_data( runtime() );
    staged_mission_actions_.reset();
    std::apply( []( auto & ... ptrs ) {
        ( ptrs.reset(), ... );
    }, domain_catalog_states_ );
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

    const std::string err_source_label = get_mod_error_source( src, resolve_mod_manager() );
    std::vector<json_loader::preloaded_json_file> preloaded_batch;
    std::size_t idx = 0;
    while( idx < files.size() ) {
        if( load_ordered_lua && files[idx].get_relative_path().extension() == ".lua" ) {
            scoped_debug_error_source error_source( err_source_label );
            try {
                load_ordered_lua( src, files[idx] );
            } catch( const JsonError &err ) {
                throw std::runtime_error( add_debug_error_source( err.what() ) );
            } catch( const std::exception &err ) {
                throw std::runtime_error( add_debug_error_source( err.what() ) );
            }
            ++idx;
            continue;
        }
        std::size_t run_end = idx + 1;
        while( run_end < files.size() &&
               !( load_ordered_lua &&
                  files[run_end].get_relative_path().extension() == ".lua" ) ) {
            ++run_end;
        }
        if( run_end - idx < 4U ) {
            for( ; idx < run_end; ++idx ) {
                const cata_path &file = files[idx];
                scoped_debug_error_source error_source( err_source_label );
                try {
                    const std::filesystem::path disk_path =
                        native_file_path( file.get_unrelative_path() );
                    std::uint64_t file_size = 0;
                    std::int64_t file_mtime_ms = 0;
                    if( stat_content_file( disk_path, file_size, file_mtime_ms ) ) {
                        record_loaded_content_file( src, disk_path, file_size, file_mtime_ms );
                    }
                    JsonValue jsin = json_loader::from_path( file );
                    load_all_from_json( jsin, src, path, file );
                } catch( const JsonError &err ) {
                    throw std::runtime_error( add_debug_error_source( err.what() ) );
                } catch( const std::exception &err ) {
                    throw std::runtime_error( add_debug_error_source( err.what() ) );
                }
            }
            continue;
        }

        json_loader::preload_paths_batch( files, idx, run_end, preloaded_batch );
        for( std::size_t k = 0; k < preloaded_batch.size(); ++k ) {
            const cata_path &file = files[idx + k];
            json_loader::preloaded_json_file &slot = preloaded_batch[k];
            scoped_debug_error_source error_source( err_source_label );
            try {
                if( slot.stat_ok ) {
                    record_loaded_content_file(
                        src, slot.disk_path, slot.file_size, slot.file_mtime_ms );
                }
                if( slot.error ) {
                    std::rethrow_exception( slot.error );
                }
                if( !slot.value.has_value() ) {
                    throw JsonError( "Json file " +
                                     file.get_unrelative_path().generic_u8string() +
                                     " did not contain valid json" );
                }
                load_all_from_json( *slot.value, src, path, file );
            } catch( const JsonError &err ) {
                throw std::runtime_error( add_debug_error_source( err.what() ) );
            } catch( const std::exception &err ) {
                throw std::runtime_error( add_debug_error_source( err.what() ) );
            }
        }
        idx = run_end;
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

            if( !is_mod_loaded ) {
                continue;
            }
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
    options_manager *const opts = options_ != nullptr ? options_ : ( bound_runtime_ != nullptr ?
                                  bound_runtime_->options() : nullptr );
    const mod_manager *const resolved_mman = resolve_mod_manager();
    load_mod_interaction_files_from_path( loaded_mods, opts, resolved_mman, path, src,
                                          options, load_lua, load_ordered_lua );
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
