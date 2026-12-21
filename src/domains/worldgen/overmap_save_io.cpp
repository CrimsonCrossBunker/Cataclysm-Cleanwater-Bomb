#include "domains/worldgen/overmap_internal.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <zstd/common/xxhash.h>

#include "domains/camp/basecamp.h"
#include "domains/npc/npc.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/debug.h"
#include "domains/systems/json.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace
{

constexpr std::uint64_t kOvermapContentHashSeed = 0x4343424F4D484153ULL;

std::uint64_t hash_overmap_payload( const std::string &payload ) noexcept
{
    return XXH64( payload.data(), payload.size(), kOvermapContentHashSeed );
}

bool overmap_compression_enabled( const overmap &om )
{
    const ccb::sim::WorldRuntime *const rt = om.world();
    const WORLD *const cur_world = rt != nullptr ? rt->current_world() : nullptr;
    return cur_world != nullptr && cur_world->has_compression_enabled();
}

bool can_skip_clean_view_async( const overmap &om,
                                const ccb::domains::savegame::async_save_writer &writer,
                                const cata_path &plr_path,
                                const bool has_failed_entries,
                                const std::size_t failed_ops )
{
    const overmap_save_cache &cache = om.save_cache();
    if( cache.view_dirty || !cache.has_saved_view_hash || has_failed_entries ||
        cache.last_saved_view_failed_ops != failed_ops ) {
        return false;
    }
    const std::filesystem::path plr_fs_path = plr_path.get_unrelative_path();
    return cache.last_saved_view_path == plr_fs_path &&
           ( writer.has_pending_path( plr_fs_path ) || file_exist( plr_path ) );
}

cata_path resolve_overmap_ter_path( const overmap &om )
{
    ccb::sim::WorldRuntime *const wr = om.world();
    const std::string terfilename = overmapbuffer::terrain_filename( om.pos() );
    if( overmap_compression_enabled( om ) ) {
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        return PATH_INFO::current_dimension_save_path( wr ) /
               zzip_overmap_directory / terfilename_path + zzip_suffix;
    }
    return PATH_INFO::current_dimension_save_path( wr ) / terfilename;
}

bool can_skip_clean_ter_async( const overmap &om,
                               const ccb::domains::savegame::async_save_writer &writer,
                               const cata_path &target_ter_path,
                               const bool has_failed_entries,
                               const std::size_t failed_ops )
{
    const overmap_save_cache &cache = om.save_cache();
    if( has_failed_entries || !cache.has_saved_ter_hash || !cache.has_saved_dynamic_hash ||
        cache.last_saved_ter_failed_ops != failed_ops ||
        !cache.all_cached_sections_clean( om.hordes.mutation_version() ) ||
        cache.last_saved_static_version != cache.static_sections_version ) {
        return false;
    }
    const std::filesystem::path target_fs_path = target_ter_path.get_unrelative_path();
    if( cache.last_saved_ter_path != target_fs_path ||
        !( writer.has_pending_path( target_fs_path ) || file_exist( target_ter_path ) ) ) {
        return false;
    }
    std::string dyn_sig;
    om.serialize_dynamic_signature_to_string( dyn_sig );
    const std::uint64_t dyn_hash = hash_overmap_payload( dyn_sig );
    return dyn_hash == cache.last_saved_dynamic_hash &&
           dyn_sig.size() == cache.last_saved_dynamic_size;
}

void record_saved_dynamic_signature( const overmap &om )
{
    overmap_save_cache &cache = om.save_cache();
    std::string dyn_sig;
    om.serialize_dynamic_signature_to_string( dyn_sig );
    cache.has_saved_dynamic_hash = true;
    cache.last_saved_dynamic_hash = hash_overmap_payload( dyn_sig );
    cache.last_saved_dynamic_size = dyn_sig.size();
    cache.last_saved_static_version = cache.static_sections_version;
}

template<typename Callback>
bool load_pending_or_read_file( ccb::domains::savegame::async_save_writer *const writer,
                                const cata_path &file_path, Callback &&cb )
{
    if( writer != nullptr ) {
        std::shared_ptr<const std::string> pending;
        const ccb::domains::savegame::pending_lookup_status pstatus =
            writer->lookup_pending( file_path.get_unrelative_path(), {}, pending );
        if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ) {
            std::istringstream is{ *pending };
            cb( is );
            return true;
        }
        if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
            return false;
        }
    }
    return read_from_file_optional( file_path, std::forward<Callback>( cb ) );
}

[[nodiscard]] bool enqueue_overmap_async_payloads(
    const overmap &om,
    std::shared_ptr<const std::string> view_payload,
    const std::optional<std::uint64_t> precomputed_view_hash,
    std::shared_ptr<const std::string> ter_payload,
    const std::optional<std::uint64_t> precomputed_ter_hash )
{
    ccb::sim::WorldRuntime *const wr = om.world();
    if( wr == nullptr ) {
        return false;
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::get_async_save_writer_or_null( *wr );
    if( writer == nullptr ) {
        return false;
    }
    overmap_save_cache &cache = om.save_cache();
    const bool has_failed_entries = writer->has_failed_entries();
    const std::size_t failed_ops = writer->inspect().failed_ops;

    const point_abs_om loc = om.pos();
    if( view_payload != nullptr ) {
        const cata_path plr_path = overmapbuffer::player_filename( wr, loc );
        const std::filesystem::path plr_fs_path = plr_path.get_unrelative_path();
        const std::uint64_t view_hash =
            precomputed_view_hash ? *precomputed_view_hash : hash_overmap_payload( *view_payload );
        const bool view_unchanged =
            !has_failed_entries &&
            cache.has_saved_view_hash &&
            cache.last_saved_view_hash == view_hash &&
            cache.last_saved_view_size == view_payload->size() &&
            cache.last_saved_view_path == plr_fs_path &&
            cache.last_saved_view_failed_ops == failed_ops &&
            ( writer->has_pending_path( plr_fs_path ) || file_exist( plr_path ) );
        if( !view_unchanged ) {
            const std::size_t view_size = view_payload->size();
            if( !writer->enqueue_file_write( plr_fs_path, std::move( view_payload ), true ) ) {
                return false;
            }
            cache.has_saved_view_hash = true;
            cache.last_saved_view_hash = view_hash;
            cache.last_saved_view_size = view_size;
            cache.last_saved_view_path = plr_fs_path;
            cache.last_saved_view_failed_ops = failed_ops;
        }
    }

    if( ter_payload == nullptr ) {
        return true;
    }

    const std::string terfilename = overmapbuffer::terrain_filename( loc );
    const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
    const bool compressed = overmap_compression_enabled( om );
    const cata_path overmaps_folder =
        PATH_INFO::current_dimension_save_path( wr ) / zzip_overmap_directory;
    const cata_path zzip_path = overmaps_folder / terfilename_path + zzip_suffix;
    const cata_path uncompressed_ter =
        PATH_INFO::current_dimension_save_path( wr ) / terfilename;
    const cata_path &target_ter_path = compressed ? zzip_path : uncompressed_ter;
    const std::filesystem::path target_ter_fs_path = target_ter_path.get_unrelative_path();

    const std::uint64_t ter_hash =
        precomputed_ter_hash ? *precomputed_ter_hash : hash_overmap_payload( *ter_payload );
    const bool ter_unchanged =
        !has_failed_entries &&
        cache.has_saved_ter_hash &&
        cache.last_saved_ter_hash == ter_hash &&
        cache.last_saved_ter_size == ter_payload->size() &&
        cache.last_saved_ter_path == target_ter_fs_path &&
        cache.last_saved_ter_failed_ops == failed_ops &&
        ( writer->has_pending_path( target_ter_fs_path ) || file_exist( target_ter_path ) );
    if( ter_unchanged ) {
        record_saved_dynamic_signature( om );
        return true;
    }

    const std::size_t ter_size = ter_payload->size();
    bool enqueued = false;
    if( compressed ) {
        std::vector<ccb::domains::savegame::zzip_entry_op> ops;
        ops.push_back( { terfilename_path, std::move( ter_payload ), false, false } );
        enqueued = writer->enqueue_zzip_batch(
                       target_ter_fs_path,
                       ( PATH_INFO::world_base_save_path( wr ) / "overmaps.dict" ).get_unrelative_path(),
                       std::move( ops ), 2.0 );
    } else {
        enqueued = writer->enqueue_file_write(
                       target_ter_fs_path, std::move( ter_payload ), true );
    }
    if( !enqueued ) {
        return false;
    }
    cache.has_saved_ter_hash = true;
    cache.last_saved_ter_hash = ter_hash;
    cache.last_saved_ter_size = ter_size;
    cache.last_saved_ter_path = target_ter_fs_path;
    cache.last_saved_ter_failed_ops = failed_ops;
    record_saved_dynamic_signature( om );
    return true;
}

bool try_save_overmap_async(
    const overmap &om,
    const cata_path &plr_path,
    const cata_path &zzip_path,
    const cata_path &uncompressed_ter,
    const bool compressed )
{
    ccb::sim::WorldRuntime *const wr = om.world();
    if( wr == nullptr ) {
        return false;
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::get_async_save_writer_or_null( *wr );
    if( writer == nullptr ) {
        return false;
    }
    const bool has_failed_entries = writer->has_failed_entries();
    const std::size_t failed_ops = writer->inspect().failed_ops;
    const bool skip_view =
        can_skip_clean_view_async( om, *writer, plr_path, has_failed_entries, failed_ops );
    const cata_path &target_ter_path = compressed ? zzip_path : uncompressed_ter;
    const bool skip_ter =
        can_skip_clean_ter_async( om, *writer, target_ter_path, has_failed_entries, failed_ops );
    if( skip_view && skip_ter ) {
        return true;
    }
    std::shared_ptr<std::string> view_payload;
    if( !skip_view ) {
        view_payload = std::make_shared<std::string>();
        om.serialize_view_to_string( *view_payload );
    }
    std::shared_ptr<std::string> ter_payload;
    if( !skip_ter ) {
        ter_payload = std::make_shared<std::string>();
        om.serialize_to_string( *ter_payload );
    }
    return enqueue_overmap_async_payloads( om, std::move( view_payload ), std::nullopt,
                                           std::move( ter_payload ), std::nullopt );
}

void save_overmap_view_sync( const overmap &om, const cata_path &plr_path )
{
    overmap_save_cache &cache = om.save_cache();
    const std::filesystem::path plr_fs_path = plr_path.get_unrelative_path();
    const bool sync_skip_view =
        !cache.view_dirty &&
        cache.has_saved_view_hash &&
        cache.last_saved_view_path == plr_fs_path &&
        file_exist( plr_path );
    if( sync_skip_view ) {
        return;
    }
    std::string view_str;
    om.serialize_view_to_string( view_str );
    const std::uint64_t view_hash = hash_overmap_payload( view_str );
    const bool view_unchanged =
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
    if( ccb::domains::savegame::async_save_writer *const existing =
            ccb::domains::savegame::find_async_save_writer( om.world() ) ) {
        cache.last_saved_view_failed_ops = existing->inspect().failed_ops;
    }
}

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
    const bool sync_skip_ter =
        cache.has_saved_ter_hash &&
        cache.has_saved_dynamic_hash &&
        cache.all_cached_sections_clean( om.hordes.mutation_version() ) &&
        cache.last_saved_static_version == cache.static_sections_version &&
        cache.last_saved_ter_path == target_ter_fs_path &&
        file_exist( target_ter_path ) && [&]() {
            std::string dyn_sig;
            om.serialize_dynamic_signature_to_string( dyn_sig );
            return hash_overmap_payload( dyn_sig ) == cache.last_saved_dynamic_hash &&
                   dyn_sig.size() == cache.last_saved_dynamic_size;
        }();
    if( sync_skip_ter ) {
        return;
    }
    std::string s;
    om.serialize_to_string( s );
    const std::uint64_t ter_hash = hash_overmap_payload( s );
    const bool ter_unchanged =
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
    if( ccb::domains::savegame::async_save_writer *const existing =
            ccb::domains::savegame::find_async_save_writer( om.world() ) ) {
        cache.last_saved_ter_failed_ops = existing->inspect().failed_ops;
    }
    record_saved_dynamic_signature( om );
}

} // namespace

void overmap::serialize_dynamic_signature_to_string( std::string &out ) const
{
    out.clear();
    out.reserve( 4096U );
    JsonOut json( out, false );
    json.start_object();
    json.member( "region_id", settings->id );
    json.member( "cities" );
    json.start_array();
    for( const city &i : cities ) {
        json.start_object();
        json.member( "name", i.name );
        json.member( "id", i.id );
        json.member( "database_id", i.database_id );
        json.member( "pos_om", i.pos_om );
        json.member( "pos", i.pos );
        json.member( "population", i.population );
        json.member( "size", i.size );
        json.end_object();
    }
    json.end_array();
    json.member( "rivers" );
    json.start_array();
    for( const overmap_river_node &i : rivers ) {
        json.start_object();
        json.member( "entry", i.river_start );
        json.member( "exit", i.river_end );
        json.member( "size", i.size );
        if( !i.control_p1.is_invalid() ) {
            json.member( "control1", i.control_p1 );
        }
        if( !i.control_p2.is_invalid() ) {
            json.member( "control2", i.control_p2 );
        }
        json.end_object();
    }
    json.end_array();
    json.member( "highway_connections", highway_connections );
    json.member( "connections_out", connections_out );
    json.member( "radios" );
    json.start_array();
    for( const radio_tower &i : radios ) {
        json.start_object();
        json.member( "x", i.pos.x() );
        json.member( "y", i.pos.y() );
        json.member( "strength", i.strength );
        json.member( "type", radio_type_names[i.type] );
        json.member( "message", i.message );
        json.member( "frequency", i.frequency );
        json.end_object();
    }
    json.end_array();
    json.member( "tracked_vehicles" );
    json.start_array();
    for( const auto &i : vehicles ) {
        json.start_object();
        json.member( "id", i.first );
        json.member( "name", i.second.name );
        json.member( "x", i.second.p.x() );
        json.member( "y", i.second.p.y() );
        json.end_object();
    }
    json.end_array();
    json.member( "scent_traces" );
    json.start_array();
    for( const auto &scent : scents ) {
        json.start_object();
        json.member( "pos", scent.first );
        json.member( "time", scent.second.creation_time );
        json.member( "strength", scent.second.initial_strength );
        json.end_object();
    }
    json.end_array();
    json.member( "npcs" );
    json.start_array();
    for( const auto &i : npcs ) {
        if( !i->is_mp_player_proxy() ) {
            json.write( *i );
        }
    }
    json.end_array();
    json.member( "camps" );
    json.start_array();
    for( const auto &i : camps ) {
        json.write( i.second );
    }
    json.end_array();
    json.end_object();
}

void overmap::open( overmap_special_batch &enabled_specials )
{
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer( world() );
    const cata_path plrfilename = overmapbuffer::player_filename( world(), loc );
    auto load_view = [this, writer, &plrfilename]() {
        load_pending_or_read_file( writer, plrfilename, [this, &plrfilename]( std::istream & is ) {
            unserialize_view( plrfilename, is );
        } );
    };

    if( overmap_compression_enabled( *this ) ) {
        assure_dir_exist( PATH_INFO::current_dimension_save_path( world() ) /
                          zzip_overmap_directory );
        const std::string terfilename = overmapbuffer::terrain_filename( loc );
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        const cata_path zzip_path = PATH_INFO::current_dimension_save_path( world() ) /
                                    zzip_overmap_directory / terfilename_path + zzip_suffix;
        bool loaded_terrain = false;
        if( writer != nullptr ) {
            std::shared_ptr<const std::string> pending_ter;
            const ccb::domains::savegame::pending_lookup_status pstatus =
                writer->lookup_pending( zzip_path.get_unrelative_path(), terfilename_path, pending_ter );
            if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ) {
                std::istringstream is{ *pending_ter };
                unserialize( is );
                loaded_terrain = true;
            } else if( pstatus != ccb::domains::savegame::pending_lookup_status::pending_delete &&
                       writer->has_pending_path( zzip_path.get_unrelative_path() ) ) {
                if( !writer->flush_path( zzip_path.get_unrelative_path() ) ) {
                    debugmsg( "Failed to flush pending overmap archive %s before opening",
                              zzip_path.get_unrelative_path().generic_u8string() );
                }
            }
        }
        if( loaded_terrain ) {
            load_view();
            return;
        }
        if( file_exist( zzip_path ) ) {
            std::optional<zzip> z = zzip::load( zzip_path.get_unrelative_path(),
                                                ( PATH_INFO::world_base_save_path( world() ) / "overmaps.dict" ).get_unrelative_path()
                                              );

            if( z && read_from_zzip_optional( *z, terfilename_path, [this]( std::string_view sv ) {
            std::istringstream is{ std::string( sv ) };
            unserialize( is );
            } ) ) {
                load_view();
                return;
            }
        }
    } else {
        const cata_path terfilename = PATH_INFO::current_dimension_save_path( world() ) /
                                      overmapbuffer::terrain_filename( loc );

        if( load_pending_or_read_file( writer, terfilename, [this, &terfilename]( std::istream & is ) {
            unserialize( terfilename, is );
        } ) ) {
            load_view();
            return;
        }
    }

    // pointers look like (north, south, west, east)
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    std::vector<const overmap *> neighbors;
    neighbors.reserve( four_adjacent_offsets.size() );
    for( const point &adjacent : four_adjacent_offsets ) {
        neighbors.emplace_back( omb != nullptr ? omb->get_existing( loc + adjacent ) : nullptr );
    }
    generate( neighbors, enabled_specials );
}

// Note: this may throw io errors from std::ofstream
void overmap::save( const bool async_io ) const
{
    const cata_path plr_path = overmapbuffer::player_filename( world(), loc );
    const bool compressed = overmap_compression_enabled( *this );
    const std::string terfilename = overmapbuffer::terrain_filename( loc );
    const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
    const cata_path overmaps_folder = PATH_INFO::current_dimension_save_path( world() ) /
                                      zzip_overmap_directory;
    const cata_path zzip_path = overmaps_folder / terfilename_path + zzip_suffix;
    const cata_path uncompressed_ter = PATH_INFO::current_dimension_save_path( world() ) / terfilename;

    if( async_io &&
        try_save_overmap_async( *this, plr_path, zzip_path, uncompressed_ter, compressed ) ) {
        return;
    }

    if( ccb::domains::savegame::async_save_writer *const existing =
            ccb::domains::savegame::find_async_save_writer( world() ) ) {
        if( !existing->flush_path( plr_path.get_unrelative_path() ) ||
            !existing->flush_path( compressed ? zzip_path.get_unrelative_path()
                                   : uncompressed_ter.get_unrelative_path() ) ) {
            throw std::runtime_error( string_format(
                                          "Failed flushing pending async writes for overmap %d.%d",
                                          loc.x(), loc.y() ) );
        }
    }

    save_overmap_view_sync( *this, plr_path );
    save_overmap_terrain_sync(
        *this, overmaps_folder, zzip_path, terfilename_path, uncompressed_ter, compressed );
}

void overmapbuffer::save( const bool async_io )
{
    const bool has_async_writer = async_io && world() != nullptr &&
                                  ccb::domains::savegame::get_async_save_writer_or_null( *world() ) != nullptr;
    if( !has_async_writer || overmaps.size() <= 1 ) {
        for( auto &omp : overmaps ) {
            // Note: this may throw io errors from std::ofstream
            omp.second->save( has_async_writer );
        }
        return;
    }

    const auto is_parallel_safe = []( const overmap & om ) -> bool {
        if( !om.npcs.empty() ) {
            return false;
        }
        for( const auto &pos_group : om.zg ) {
            if( !pos_group.second.monsters.empty() ) {
                return false;
            }
        }
        for( const auto &monster_entry : om.hordes ) {
            if( monster_entry.second.monster_data != nullptr ) {
                return false;
            }
        }
        return true;
    };

    struct prepared_om_save {
        const overmap *om = nullptr;
        std::shared_ptr<std::string> view;
        std::shared_ptr<std::string> ter;
        std::optional<std::uint64_t> view_hash;
        std::optional<std::uint64_t> ter_hash;
        bool skip_view = false;
        bool skip_ter = false;
        bool parallel_safe = false;
        std::string worker_error;
    };
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::get_async_save_writer_or_null( *world() );
    const bool has_failed_entries = writer != nullptr && writer->has_failed_entries();
    const std::size_t failed_ops = writer != nullptr ? writer->inspect().failed_ops : 0U;

    std::vector<prepared_om_save> prepared;
    prepared.reserve( overmaps.size() );
    std::vector<std::size_t> parallel_indices;
    parallel_indices.reserve( overmaps.size() );
    for( const auto &omp : overmaps ) {
        const bool skip_view =
            writer != nullptr &&
            can_skip_clean_view_async( *omp.second, *writer,
                                       overmapbuffer::player_filename( world(), omp.second->pos() ),
                                       has_failed_entries, failed_ops );
        const bool skip_ter =
            writer != nullptr &&
            can_skip_clean_ter_async( *omp.second, *writer,
                                      resolve_overmap_ter_path( *omp.second ),
                                      has_failed_entries, failed_ops );
        if( skip_view && skip_ter ) {
            continue;
        }
        const bool safe = is_parallel_safe( *omp.second );
        if( safe && !skip_ter ) {
            parallel_indices.push_back( prepared.size() );
        }
        prepared.push_back( prepared_om_save{
            omp.second.get(), nullptr, nullptr, std::nullopt, std::nullopt,
            skip_view, skip_ter, safe, {}
        } );
    }

    if( parallel_indices.size() > 1 ) {
        ccb::sim::parallel_for_compute_indices(
            static_cast<int>( parallel_indices.size() ),
            [&]( const int idx ) {
            prepared_om_save &slot = prepared[parallel_indices[static_cast<std::size_t>( idx )]];
            try {
                if( !slot.skip_view ) {
                    slot.view = std::make_shared<std::string>();
                    slot.om->serialize_view_to_string( *slot.view );
                    slot.view_hash = hash_overmap_payload( *slot.view );
                }
                if( !slot.skip_ter ) {
                    slot.ter = std::make_shared<std::string>();
                    slot.om->serialize_to_string( *slot.ter );
                    slot.ter_hash = hash_overmap_payload( *slot.ter );
                }
            } catch( const std::exception &err ) {
                slot.view.reset();
                slot.ter.reset();
                slot.worker_error = err.what();
            } catch( ... ) {
                slot.view.reset();
                slot.ter.reset();
                slot.worker_error = "unknown serialization error";
            }
        } );
    }

    for( prepared_om_save &slot : prepared ) {
        if( !slot.worker_error.empty() ) {
            throw std::runtime_error( string_format(
                                          "Failed parallel serialization of overmap %d.%d: %s",
                                          slot.om->pos().x(), slot.om->pos().y(), slot.worker_error ) );
        }
        if( slot.ter ) {
            if( !enqueue_overmap_async_payloads( *slot.om, std::move( slot.view ), slot.view_hash,
                                                 std::move( slot.ter ), slot.ter_hash ) ) {
                slot.om->save( false );
            }
        } else {
            slot.om->save( true );
        }
    }
}
