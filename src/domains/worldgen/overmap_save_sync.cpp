#include "domains/worldgen/overmap_internal.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <stdexcept>
#include <string>

#include <zstd/common/xxhash.h>

#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame_overmap_internal.h"

namespace ccb::internal::overmap_split
{

namespace
{

void write_overmap_terrain_sync_payload(
    const overmap &om,
    const cata_path &overmaps_folder,
    const cata_path &zzip_path,
    const std::filesystem::path &terfilename_path,
    const cata_path &uncompressed_ter,
    const bool compressed,
    const std::string &payload )
{
    if( !compressed ) {
        write_to_file( uncompressed_ter, [&]( std::ostream & stream ) {
            stream.write( payload.data(), static_cast<std::streamsize>( payload.size() ) );
        } );
        return;
    }
    assure_dir_exist( overmaps_folder );
    std::optional<zzip> z = zzip::load(
                                zzip_path.get_unrelative_path(),
                                ( PATH_INFO::world_base_save_path( om.world() ) / "overmaps.dict" ).get_unrelative_path() );
    if( !z ) {
        throw std::runtime_error( string_format(
                                      "Failed to open %s",
                                      zzip_path.get_unrelative_path().generic_u8string().c_str() ) );
    }
    if( !z->add_file( terfilename_path, payload ) ) {
        throw std::runtime_error( string_format(
                                      "Failed to save omap %d.%d to %s", om.pos().x(), om.pos().y(),
                                      zzip_path.get_unrelative_path().generic_u8string().c_str() ) );
    }
    const cata_path tmp_path = zzip_path + ".tmp";
    if( z->compact_to( tmp_path.get_unrelative_path(), 2.0 ) ) {
        z.reset();
        if( !rename_file( tmp_path, zzip_path ) ) {
            throw std::runtime_error( string_format(
                                          "Failed to replace compacted omap %s",
                                          zzip_path.get_unrelative_path().generic_u8string().c_str() ) );
        }
    }
}

} // namespace

std::uint64_t hash_overmap_payload( const std::string &payload ) noexcept
{
    return XXH64( payload.data(), payload.size(),
                  ccb::internal::overmap_save_split::kOvermapContentHashSeed );
}

bool is_static_ter_cache_clean( const overmap &om, const overmap_save_cache &cache ) noexcept
{
    const std::uint64_t horde_ver = om.hordes.mutation_version();
    return ( cache.clean_loaded_ter_on_disk && cache.clean_loaded_horde_version == horde_ver ) ||
           ( cache.has_saved_ter_hash && cache.all_cached_sections_clean( horde_ver ) );
}

void record_saved_dynamic_signature( const overmap &om )
{
    overmap_save_cache &cache = om.save_cache();
    if( cache.has_serialized_dynamic_hash ) {
        cache.has_saved_dynamic_hash = true;
        cache.last_saved_dynamic_hash = cache.last_serialized_dynamic_hash;
        cache.last_saved_dynamic_size = cache.last_serialized_dynamic_size;
        cache.last_saved_static_version = cache.static_sections_version;
        cache.has_serialized_dynamic_hash = false;
        return;
    }
    std::uint64_t dyn_hash = 0;
    std::size_t dyn_size = 0;
    om.compute_dynamic_digest( dyn_hash, dyn_size );
    cache.has_saved_dynamic_hash = true;
    cache.last_saved_dynamic_hash = dyn_hash;
    cache.last_saved_dynamic_size = dyn_size;
    cache.last_saved_static_version = cache.static_sections_version;
}

void save_overmap_view_sync( const overmap &om, const cata_path &plr_path )
{
    overmap_save_cache &cache = om.save_cache();
    const std::filesystem::path plr_fs_path = plr_path.get_unrelative_path();
    ccb::domains::savegame::async_save_writer *const existing =
        ccb::domains::savegame::find_async_save_writer( om.world() );
    const bool allow_clean_skip = existing == nullptr ||
                                  ( !existing->has_failed_entries() &&
                                    existing->inspect().failed_ops == cache.last_saved_view_failed_ops );
    const bool view_clean = cache.clean_loaded_view_on_disk ||
                            ( !cache.view_dirty && cache.has_saved_view_hash );
    if( allow_clean_skip && view_clean &&
        cache.last_saved_view_path == plr_fs_path && file_exist( plr_path ) ) {
        return;
    }
    std::string view_str;
    om.serialize_view_to_string( view_str );
    const std::uint64_t view_hash = hash_overmap_payload( view_str );
    const bool view_unchanged =
        allow_clean_skip &&
        cache.has_saved_view_hash &&
        cache.last_saved_view_hash == view_hash &&
        cache.last_saved_view_size == view_str.size() &&
        cache.last_saved_view_path == plr_fs_path &&
        file_exist( plr_path );
    if( view_unchanged ) {
        return;
    }
    write_to_file( plr_path, [&]( std::ostream & stream ) {
        stream.write( view_str.data(), static_cast<std::streamsize>( view_str.size() ) );
    } );
    cache.has_saved_view_hash = true;
    cache.last_saved_view_hash = view_hash;
    cache.last_saved_view_size = view_str.size();
    cache.last_saved_view_path = plr_fs_path;
    if( existing != nullptr ) {
        cache.last_saved_view_failed_ops = existing->inspect().failed_ops;
    }
}

void save_overmap_terrain_sync(
    const overmap &om,
    const cata_path &overmaps_folder,
    const cata_path &zzip_path,
    const std::filesystem::path &terfilename_path,
    const cata_path &uncompressed_ter,
    const bool compressed )
{
    overmap_save_cache &cache = om.save_cache();
    const cata_path &target_ter_path = compressed ? zzip_path : uncompressed_ter;
    const std::filesystem::path target_ter_fs_path = target_ter_path.get_unrelative_path();
    ccb::domains::savegame::async_save_writer *const existing =
        ccb::domains::savegame::find_async_save_writer( om.world() );
    const bool allow_clean_skip = existing == nullptr ||
                                  ( !existing->has_failed_entries() &&
                                    existing->inspect().failed_ops == cache.last_saved_ter_failed_ops );
    bool sync_skip_ter = false;
    if( allow_clean_skip && is_static_ter_cache_clean( om, cache ) &&
        cache.has_saved_dynamic_hash &&
        cache.last_saved_static_version == cache.static_sections_version &&
        cache.last_saved_ter_path == target_ter_fs_path &&
        file_exist( target_ter_path ) ) {
        std::uint64_t dyn_hash = 0;
        std::size_t dyn_size = 0;
        om.compute_dynamic_digest( dyn_hash, dyn_size );
        sync_skip_ter = dyn_hash == cache.last_saved_dynamic_hash &&
                        dyn_size == cache.last_saved_dynamic_size;
    }
    if( sync_skip_ter ) {
        return;
    }
    std::string s;
    om.serialize_to_string( s );
    const std::uint64_t ter_hash = hash_overmap_payload( s );
    const bool ter_unchanged =
        allow_clean_skip &&
        cache.has_saved_ter_hash &&
        cache.last_saved_ter_hash == ter_hash &&
        cache.last_saved_ter_size == s.size() &&
        cache.last_saved_ter_path == target_ter_fs_path &&
        file_exist( target_ter_path );
    if( ter_unchanged ) {
        record_saved_dynamic_signature( om );
        return;
    }
    write_overmap_terrain_sync_payload(
        om, overmaps_folder, zzip_path, terfilename_path, uncompressed_ter, compressed, s );
    cache.has_saved_ter_hash = true;
    cache.last_saved_ter_hash = ter_hash;
    cache.last_saved_ter_size = s.size();
    cache.last_saved_ter_path = target_ter_fs_path;
    if( existing != nullptr ) {
        cache.last_saved_ter_failed_ops = existing->inspect().failed_ops;
    }
    record_saved_dynamic_signature( om );
}

} // namespace ccb::internal::overmap_split
