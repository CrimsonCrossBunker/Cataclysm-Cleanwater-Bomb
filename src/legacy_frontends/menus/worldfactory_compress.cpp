#include "domains/game/worldfactory.h"

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "domains/systems/filesystem.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/zzip.h"
#include "domains/systems/zzip_stack.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"

namespace
{

void pump_compression_popup( static_popup &popup, const char *fmt,
                             const size_t done, const size_t total )
{
    popup.message( fmt, done, total );
    ui_manager::redraw();
    refresh_display();
    inp_mngr.pump_events();
}

std::string convert_legacy_save_header( std::string savefile_contents )
{
    if( savefile_contents.empty() || savefile_contents[0] != '#' ) {
        return savefile_contents;
    }
    const std::string temp_savefile_contents = std::move( savefile_contents );
    const size_t newline = temp_savefile_contents.find( '\n' );
    const size_t char_after_open_brace = temp_savefile_contents.find_first_not_of( '{', newline + 1 );
    const std::string_view header{ temp_savefile_contents.data(), newline };
    const std::string_view savefile_json{
        temp_savefile_contents.data() + char_after_open_brace,
        temp_savefile_contents.size() - char_after_open_brace };
    const int temp_savefile_version = std::strtol(
                                          header.data() + header.find_last_of( ' ' ), nullptr, 10 );
    std::string converted;
    converted.reserve( savefile_json.size() + 32 );
    converted.append( "{\"savegame_loading_version\":" );
    converted.append( std::to_string( temp_savefile_version ) );
    converted.append( ",\n" );
    converted.append( savefile_json );
    return converted;
}

bool compress_dimension_maps( const cata_path &dimension_folder, const cata_path &maps_dict,
                              std::vector<cata_path> &folders_to_clean, static_popup &popup )
{
    std::vector<cata_path> maps_folders = get_directories( dimension_folder / "maps" );
    const std::filesystem::path maps_dict_path = maps_dict.get_unrelative_path();
    size_t done = 0;
    for( const cata_path &map_folder : maps_folders ) {
        pump_compression_popup( popup, _( "Compressing maps [%d/%d]" ), done++, maps_folders.size() );
        if( !zzip::create_from_folder( ( map_folder + zzip_suffix ).get_unrelative_path(),
                                       map_folder.get_unrelative_path(), maps_dict_path ) ) {
            return false;
        }
    }
    folders_to_clean = std::move( maps_folders );
    return true;
}

bool compress_dimension_overmaps( const cata_path &dimension_folder,
                                  const cata_path &overmaps_dict,
                                  std::vector<cata_path> &files_to_clean, static_popup &popup )
{
    const std::vector<cata_path> overmaps = get_files_from_path( "o.", dimension_folder );
    files_to_clean.reserve( files_to_clean.size() + overmaps.size() );
    size_t done = 0;
    assure_dir_exist( dimension_folder / zzip_overmap_directory );
    const std::filesystem::path world_folder_unrelative_path =
        dimension_folder.get_unrelative_path();
    for( const cata_path &overmap : overmaps ) {
        const std::filesystem::path overmap_file_path = overmap.get_unrelative_path();
        const std::filesystem::path overmap_file_name = overmap_file_path.filename();
        if( overmap_file_name.generic_u8string().find( "o." ) != 0 ) {
            continue;
        }
        pump_compression_popup( popup, _( "Compressing overmaps [%d/%d]" ), done++, overmaps.size() );
        const std::optional<zzip> overmap_zzip = zzip::create_from_folder_with_files( (
                    dimension_folder / zzip_overmap_directory / overmap_file_name +
                    zzip_suffix ).get_unrelative_path(),
                world_folder_unrelative_path, { overmap_file_path }, 0,
                overmaps_dict.get_unrelative_path() );
        if( !overmap_zzip ) {
            return false;
        }
        files_to_clean.push_back( overmap );
    }
    return true;
}

bool compress_dimension_mmr( const cata_path &dimension_folder, const cata_path &mmr_dict,
                             std::vector<cata_path> &files_to_clean, static_popup &popup )
{
    const std::vector<cata_path> character_map_memories = get_files_from_path(
                ".mm1", dimension_folder, false, true );
    size_t done = 0;
    for( const cata_path &character_map_memory_folder : character_map_memories ) {
        pump_compression_popup( popup, _( "Compressing map memory [%d/%d]" ), done++,
                                character_map_memories.size() );
        const std::vector<cata_path> character_map_memory_files = get_files_from_path(
                    ".mmr", character_map_memory_folder, false, true );
        const std::filesystem::path mmr_path = character_map_memory_folder.get_unrelative_path();
        for( const cata_path &map_memory : character_map_memory_files ) {
            const std::filesystem::path map_memory_filename =
                map_memory.get_unrelative_path().filename();
            const std::shared_ptr<zzip_stack> map_memory_zzip =
                zzip_stack::create_from_folder_with_files(
                    character_map_memory_folder.get_unrelative_path(),
                    mmr_path, { mmr_path / map_memory_filename }, 0,
                    mmr_dict.get_unrelative_path() );
            if( !map_memory_zzip ) {
                return false;
            }
        }
        files_to_clean.insert( files_to_clean.end(), character_map_memory_files.begin(),
                               character_map_memory_files.end() );
    }
    return true;
}

bool compress_dimension_saves( const cata_path &dimension_folder,
                               std::vector<cata_path> &files_to_clean, static_popup &popup )
{
    const std::vector<cata_path> saves = get_files_from_path( ".sav", dimension_folder );
    size_t done = 0;
    for( const cata_path &save : saves ) {
        pump_compression_popup( popup, _( "Compressing main save files [%d/%d]" ), done++,
                                saves.size() );
        const std::filesystem::path save_file_path = save.get_unrelative_path();
        const std::filesystem::path save_file_name = save_file_path.filename();
        std::string savefile_contents = read_entire_file( save_file_path );
        if( savefile_contents.empty() ) {
            continue;
        }
        savefile_contents = convert_legacy_save_header( std::move( savefile_contents ) );
        std::optional<zzip> save_zzip = zzip::load(
                                            ( dimension_folder / save_file_name + zzip_suffix ).get_unrelative_path() );
        if( !save_zzip ) {
            return false;
        }
        if( !save_zzip->add_file( save_file_name, savefile_contents ) ) {
            return false;
        }
        files_to_clean.push_back( save );
    }
    return true;
}

bool decompress_dimension_maps( const std::vector<cata_path> &maps_zzips,
                                const cata_path &maps_dict,
                                std::vector<cata_path> &zzips_to_clean, static_popup &popup )
{
    const std::filesystem::path maps_dict_path = maps_dict.get_unrelative_path();
    size_t done = 0;
    for( const cata_path &map_zzip : maps_zzips ) {
        pump_compression_popup( popup, _( "Decompressing maps [%d/%d]" ), done++, maps_zzips.size() );
        const std::filesystem::path zzip_path = map_zzip.get_unrelative_path();
        const std::filesystem::path dest_folder_name = zzip_path.parent_path() / zzip_path.stem();
        if( !zzip::extract_to_folder( zzip_path, dest_folder_name, maps_dict_path ) ) {
            return false;
        }
    }
    zzips_to_clean.insert( zzips_to_clean.end(), maps_zzips.begin(), maps_zzips.end() );
    return true;
}

bool decompress_dimension_overmaps( const cata_path &dimension_folder,
                                    std::vector<cata_path> &overmap_zzips,
                                    const cata_path &overmaps_dict,
                                    std::vector<cata_path> &zzips_to_clean, static_popup &popup )
{
    const std::filesystem::path overmaps_dict_path = overmaps_dict.get_unrelative_path();
    const std::filesystem::path dest_folder_name = dimension_folder.get_unrelative_path();
    zzips_to_clean.reserve( zzips_to_clean.size() + overmap_zzips.size() );
    size_t done = 0;
    for( cata_path &overmap_zzip : overmap_zzips ) {
        pump_compression_popup( popup, _( "Decompressing overmaps [%d/%d]" ), done++,
                                overmap_zzips.size() );
        if( !zzip::extract_to_folder( overmap_zzip.get_unrelative_path(), dest_folder_name,
                                      overmaps_dict_path ) ) {
            return false;
        }
        zzips_to_clean.push_back( std::move( overmap_zzip ) );
    }
    zzips_to_clean.push_back( dimension_folder / zzip_overmap_directory );
    return true;
}

bool decompress_dimension_mmr( const std::vector<cata_path> &character_map_memory_folders,
                               const cata_path &mmr_dict,
                               std::vector<cata_path> &zzips_to_clean, static_popup &popup )
{
    const std::filesystem::path mmr_dict_path = mmr_dict.get_unrelative_path();
    std::vector<cata_path> character_map_memory_zzips;
    size_t done = 0;
    for( const cata_path &character_map_memory_zzip : character_map_memory_folders ) {
        pump_compression_popup( popup, _( "Decompressing map memory [%d/%d]" ), done++,
                                character_map_memory_folders.size() );
        const std::filesystem::path zzip_path = character_map_memory_zzip.get_unrelative_path();
        if( !zzip_stack::extract_to_folder( zzip_path, zzip_path, mmr_dict_path ) ) {
            return false;
        }
        const std::filesystem::path stem_name = zzip_path.filename();
        character_map_memory_zzips.emplace_back( character_map_memory_zzip /
                std::filesystem::path( stem_name ).concat( ".cold" + std::string( // NOLINT(cata-u8-path)
                            zzip_suffix ) ) ); // NOLINT(cata-u8-path)
        character_map_memory_zzips.emplace_back( character_map_memory_zzip /
                std::filesystem::path( stem_name ).concat( ".warm" + std::string( // NOLINT(cata-u8-path)
                            zzip_suffix ) ) ); // NOLINT(cata-u8-path)
        character_map_memory_zzips.emplace_back( character_map_memory_zzip /
                std::filesystem::path( stem_name ).concat( ".hot" + std::string( zzip_suffix ) ) ); // NOLINT(cata-u8-path)
    }
    zzips_to_clean.insert( zzips_to_clean.end(), character_map_memory_zzips.begin(),
                           character_map_memory_zzips.end() );
    return true;
}

bool decompress_dimension_saves( const cata_path &dimension_folder,
                                 std::vector<cata_path> &save_zzips,
                                 const size_t overmap_count,
                                 std::vector<cata_path> &zzips_to_clean, static_popup &popup )
{
    const std::filesystem::path dest_folder_name = dimension_folder.get_unrelative_path();
    size_t done = 0;
    for( cata_path &save_zzip : save_zzips ) {
        pump_compression_popup( popup, _( "Decompressing main save files [%d/%d]" ), done++,
                                overmap_count );
        if( !zzip::extract_to_folder( save_zzip.get_unrelative_path(), dest_folder_name ) ) {
            return false;
        }
        zzips_to_clean.push_back( std::move( save_zzip ) );
    }
    return true;
}

bool compress_world_folder( const cata_path &world_folder_path, static_popup &popup )
{
    const cata_path dictionary_folder = PATH_INFO::compression_folder_path();
    const cata_path maps_dict = dictionary_folder / "maps.dict";
    const cata_path mmr_dict = dictionary_folder / "mmr.dict";
    const cata_path overmaps_dict = dictionary_folder / "overmaps.dict";

    std::vector<cata_path> folders_to_clean;
    std::vector<cata_path> files_to_clean;
    std::vector<cata_path> dimension_folders = get_directories( world_folder_path / "dimensions" );
    dimension_folders.push_back( world_folder_path );

    copy_file( maps_dict, world_folder_path / "maps.dict" );
    copy_file( overmaps_dict, world_folder_path / "overmaps.dict" );
    copy_file( mmr_dict, world_folder_path / "mmr.dict" );

    for( const cata_path &dimension_folder : dimension_folders ) {
        if( !compress_dimension_maps( dimension_folder, maps_dict, folders_to_clean, popup ) ||
            !compress_dimension_overmaps( dimension_folder, overmaps_dict, files_to_clean, popup ) ||
            !compress_dimension_mmr( dimension_folder, mmr_dict, files_to_clean, popup ) ||
            !compress_dimension_saves( dimension_folder, files_to_clean, popup ) ) {
            return false;
        }
        size_t done = 0;
        const size_t to_do = folders_to_clean.size() + files_to_clean.size();
        for( const cata_path &folder : folders_to_clean ) {
            pump_compression_popup( popup, _( "Cleaning up [%d/%d]" ), done++, to_do );
            std::error_code ec;
            std::filesystem::remove_all( folder.get_unrelative_path(), ec );
        }
        for( const cata_path &file : files_to_clean ) {
            pump_compression_popup( popup, _( "Cleaning up [%d/%d]" ), done++, to_do );
            std::error_code ec;
            std::filesystem::remove( file.get_unrelative_path(), ec );
        }
    }
    return true;
}

bool decompress_world_folder( const cata_path &world_folder_path, static_popup &popup )
{
    std::vector<cata_path> dimension_folders = get_directories( world_folder_path / "dimensions" );
    dimension_folders.push_back( world_folder_path );
    const cata_path maps_dict = world_folder_path / "maps.dict";
    const cata_path overmaps_dict = world_folder_path / "overmaps.dict";
    const cata_path mmr_dict = world_folder_path / "mmr.dict";

    for( const cata_path &dimension_folder : dimension_folders ) {
        std::vector<cata_path> zzips_to_clean;
        const std::vector<cata_path> maps_zzips = get_files_from_path(
                    "zzip", dimension_folder / "maps", false, true );
        std::vector<cata_path> overmap_zzips = get_files_from_path(
                "zzip", dimension_folder / zzip_overmap_directory, false, true );
        const std::vector<cata_path> character_map_memory_folders = get_files_from_path(
                    ".mm1", dimension_folder, false, true );
        std::vector<cata_path> save_zzips = get_files_from_path(
                                                ".sav" + std::string( zzip_suffix ), dimension_folder, false, true );
        zzips_to_clean.reserve( maps_zzips.size() + overmap_zzips.size() +
                                character_map_memory_folders.size() * 3 );
        const size_t overmap_count = overmap_zzips.size();
        if( !decompress_dimension_maps( maps_zzips, maps_dict, zzips_to_clean, popup ) ||
            !decompress_dimension_overmaps( dimension_folder, overmap_zzips, overmaps_dict,
                                           zzips_to_clean, popup ) ||
            !decompress_dimension_mmr( character_map_memory_folders, mmr_dict, zzips_to_clean, popup ) ||
            !decompress_dimension_saves( dimension_folder, save_zzips, overmap_count,
                                         zzips_to_clean, popup ) ) {
            return false;
        }
        remove_file( maps_dict );
        remove_file( overmaps_dict );
        remove_file( mmr_dict );
        size_t done = 0;
        for( const cata_path &zzip_to_clean : zzips_to_clean ) {
            pump_compression_popup( popup, _( "Cleaning up [%d/%d]" ), done++, zzips_to_clean.size() );
            std::error_code ec;
            std::filesystem::remove( zzip_to_clean.get_unrelative_path(), ec );
        }
    }
    return true;
}

} // namespace

bool WORLD::set_compression_enabled( bool enabled )
{
    if( enabled == is_compressed ) {
        return true;
    }
    static_popup popup;
    const cata_path world_folder_path = folder_path();
    const bool ok = enabled ? compress_world_folder( world_folder_path, popup ) :
                    decompress_world_folder( world_folder_path, popup );
    if( !ok ) {
        return false;
    }
    is_compressed = enabled;
    return true;
}
