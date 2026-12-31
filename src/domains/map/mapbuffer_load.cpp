#include "domains/map/mapbuffer.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/worldfactory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_storage_context.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/map/submap_prefetch.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/json_loader_buffer.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/profiling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/zzip.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

#define dbg(x) DebugLog((x),D_MAP) << __FILE__ << ":" << __LINE__ << ": "

namespace
{

std::string format_tripoint_coords( const int x, const int y, const int z,
                                    const std::string_view suffix )
{
    char buf[64];
    char *p = std::to_chars( buf, buf + 16, x ).ptr;
    *p++ = '.';
    p = std::to_chars( p, buf + 32, y ).ptr;
    *p++ = '.';
    p = std::to_chars( p, buf + 48, z ).ptr;
    std::string out;
    const std::size_t prefix_len = static_cast<std::size_t>( p - buf );
    out.reserve( prefix_len + suffix.size() );
    out.append( buf, prefix_len );
    if( !suffix.empty() ) {
        out.append( suffix.data(), suffix.size() );
    }
    return out;
}

std::string quad_file_name( const tripoint_abs_omt &om_addr )
{
    return format_tripoint_coords( om_addr.x(), om_addr.y(), om_addr.z(), ".map" );
}

struct quad_preload_task {
    tripoint_abs_omt om_addr;
    std::shared_ptr<const std::string> pending_payload;
    std::shared_ptr<const char[]> prefetched_bytes;
    const zzip *archive = nullptr;
    zzip::entry_range range{};
    std::filesystem::path uncompressed_path;
    std::shared_ptr<const parsed_flexbuffer> parsed;
};

void execute_quad_preload_task( quad_preload_task &task,
                                const std::filesystem::path &dict_path ) noexcept
{
    try {
        if( task.pending_payload ) {
            task.parsed = flexbuffer_cache::parse_buffer( *task.pending_payload );
            return;
        }
        if( task.prefetched_bytes ) {
            JsonValue jv = json_from_owned_buffer( std::move( task.prefetched_bytes ) );
            task.parsed = jv.get_shared_flexbuffer();
            return;
        }
        if( task.archive != nullptr ) {
            zzip::pooled_dctx dctx = zzip::checkout_dctx( dict_path );
            std::string raw;
            if( dctx && task.archive->extract_entry_range_to_string_with_dctx(
                    task.range, raw, dctx.get() ) ) {
                task.parsed = flexbuffer_cache::parse_buffer( std::move( raw ) );
            }
            return;
        }
        if( !task.uncompressed_path.empty() ) {
            task.parsed = flexbuffer_cache::parse( task.uncompressed_path, 0 );
        }
    } catch( ... ) {
        task.parsed.reset();
    }
}

struct quad_archive_pool {
    const map_storage_context &ctx;
    ccb::domains::savegame::async_save_writer *writer = nullptr;
    std::unordered_map<std::string, std::unique_ptr<zzip>> archives;

    const zzip *get_or_open( const cata_path &zzip_name ) {
        const std::filesystem::path zzip_path = zzip_name.get_unrelative_path();
        const std::string key = zzip_path.generic_u8string();
        if( const auto it = archives.find( key ); it != archives.end() ) {
            return it->second.get();
        }
        std::optional<zzip> z = zzip::load_readonly(
                                    zzip_path, ctx.dictionary().get_unrelative_path() );
        if( !z && writer != nullptr ) {
            ( void )writer->flush_path( zzip_path );
            z = zzip::load( zzip_path, ctx.dictionary().get_unrelative_path() );
        }
        std::unique_ptr<zzip> ptr = z ? std::make_unique<zzip>( std::move( *z ) ) : nullptr;
        const zzip *const raw = ptr.get();
        archives.emplace( key, std::move( ptr ) );
        return raw;
    }
};

void execute_pending_quad_preload_tasks( std::vector<quad_preload_task> &tasks,
        const std::filesystem::path &dict_path )
{
    if( tasks.size() == 1U ) {
        execute_quad_preload_task( tasks[0], dict_path );
    } else if( tasks.size() > 1U ) {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( tasks.size() ),
        [&tasks, &dict_path]( const int idx ) {
            execute_quad_preload_task( tasks[static_cast<std::size_t>( idx )], dict_path );
        } );
    }
}

std::optional<zzip> open_readonly_or_flushed_quad_zzip(
    const cata_path &zzip_name, const cata_path &dict_path,
    ccb::domains::savegame::async_save_writer *const writer )
{
    const std::filesystem::path zpath = zzip_name.get_unrelative_path();
    const std::filesystem::path dpath = dict_path.get_unrelative_path();
    std::optional<zzip> z = zzip::load_readonly( zpath, dpath );
    if( !z ) {
        if( writer != nullptr ) {
            ( void )writer->flush_path( zpath );
        }
        z = zzip::load( zpath, dpath );
    }
    return z;
}

} // namespace

cata_path mapbuffer::find_dirname( const tripoint_abs_omt &om_addr )
{
    const tripoint_abs_seg segment_addr = project_to<coords::seg>( om_addr );
    std::string segment = format_tripoint_coords(
                              segment_addr.x(), segment_addr.y(), segment_addr.z(), {} );
    return storage().directory() / "maps" / segment;
}

void mapbuffer::clear_preparsed_quads() noexcept
{
    preparsed_quads_.clear();
}

void mapbuffer::preload_quads_batch( const tripoint_abs_sm &origin_sm, const int mapsize,
                                     const int zmin, const int zmax )
{
    if( mapsize <= 0 ) {
        return;
    }
    const map_storage_context &ctx = storage();
    const int z_lo = std::max( zmin, -OVERMAP_DEPTH );
    const int z_hi = std::min( zmax, OVERMAP_HEIGHT );
    if( z_lo > z_hi ) {
        return;
    }

    const point_abs_omt omt_min =
        project_to<coords::omt>( tripoint_abs_sm( origin_sm.xy(), z_lo ) ).xy();
    const point_abs_omt omt_max =
        project_to<coords::omt>(
            tripoint_abs_sm( origin_sm.xy() + point( mapsize - 1, mapsize - 1 ), z_lo ) ).xy();

    const bool compressed = ctx.compressed();
    ccb::domains::savegame::async_save_writer *const writer = find_async_writer();
    quad_archive_pool archive_pool{ ctx, writer, {} };
    std::vector<quad_preload_task> tasks;

    for( int z = z_lo; z <= z_hi; ++z ) {
        for( int oy = omt_min.y(); oy <= omt_max.y(); ++oy ) {
            for( int ox = omt_min.x(); ox <= omt_max.x(); ++ox ) {
                const tripoint_abs_omt om_addr( ox, oy, z );
                if( preparsed_quads_.find( om_addr ) != preparsed_quads_.end() ) {
                    continue;
                }
                const tripoint_abs_sm sm_base = project_to<coords::sm>( om_addr );
                if( submaps.find( sm_base ) != submaps.end() &&
                    submaps.find( sm_base + point( 1, 0 ) ) != submaps.end() &&
                    submaps.find( sm_base + point( 0, 1 ) ) != submaps.end() &&
                    submaps.find( sm_base + point( 1, 1 ) ) != submaps.end() ) {
                    continue;
                }

                const cata_path dirname = find_dirname( om_addr );
                const std::string file_name = quad_file_name( om_addr );
                cata_path zzip_name = dirname;
                zzip_name += zzip_suffix;
                const cata_path quad_path = dirname / file_name;
                bool bypass_listing = false;

                if( writer != nullptr ) {
                    const std::filesystem::path target_path =
                        compressed ? zzip_name.get_unrelative_path()
                        : quad_path.get_unrelative_path();
                    const std::filesystem::path entry_path =
                        compressed ? std::filesystem::u8path( file_name ) : std::filesystem::path();
                    std::shared_ptr<const std::string> pending;
                    const auto pstatus = writer->lookup_pending( target_path, entry_path, pending );
                    if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
                        ( void )prefetcher_.take( om_addr );
                        continue;
                    }
                    if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready &&
                        pending ) {
                        ( void )prefetcher_.take( om_addr );
                        tasks.push_back( quad_preload_task{
                            om_addr, std::move( pending ), nullptr, nullptr, {}, {}, nullptr } );
                        continue;
                    }
                    if( compressed && writer->has_pending_path( target_path ) ) {
#if defined(_WIN32)
                        if( writer->flush_path( target_path ) ) {
                            zzip_listing_cache.erase( target_path.generic_u8string() );
                        }
#else
                        bypass_listing = true;
#endif
                    }
                }
                if( auto prefetched = prefetcher_.take( om_addr ) ) {
                    tasks.push_back( quad_preload_task{
                        om_addr, nullptr, std::move( prefetched->bytes ), nullptr, {}, {}, nullptr } );
                    continue;
                }
                if( !compressed ) {
                    if( file_exist( quad_path ) ) {
                        tasks.push_back( quad_preload_task{
                            om_addr, nullptr, nullptr, nullptr, {},
                            quad_path.get_unrelative_path(), nullptr } );
                    }
                    continue;
                }
                const auto *const listing = bypass_listing ? nullptr : zzip_listing( zzip_name );
                if( bypass_listing ? !file_exist( zzip_name )
                    : ( listing == nullptr || listing->find( file_name ) == listing->end() ) ) {
                    continue;
                }
                const zzip *const arch = archive_pool.get_or_open( zzip_name );
                if( const auto range = arch ? arch->find_entry_range( file_name ) : std::nullopt ) {
                    tasks.push_back( quad_preload_task{
                        om_addr, nullptr, nullptr, arch, *range, {}, nullptr } );
                }
            }
        }
    }

    execute_pending_quad_preload_tasks(
        tasks, compressed ? ctx.dictionary().get_unrelative_path() : std::filesystem::path{} );
    preparsed_quads_.reserve( preparsed_quads_.size() + tasks.size() );
    for( quad_preload_task &task : tasks ) {
        if( task.parsed ) {
            preparsed_quads_.insert_or_assign(
                task.om_addr, preparsed_quad_entry{ std::move( task.parsed ), false } );
        }
    }
}

submap *mapbuffer::lookup_submap( const tripoint_abs_sm &p )
{
    return lookup_submap( p, true );
}

const submap *mapbuffer::lookup_saved_submap( const tripoint_abs_sm &p )
{
    return lookup_submap( p, false );
}

submap *mapbuffer::lookup_submap( const tripoint_abs_sm &p, bool restore_uniform )
{
    storage();
    dbg( D_INFO ) << "mapbuffer::lookup_submap( x[" << p.x() << "], y[" << p.y() << "], z["
                  << p.z() << "])";

    const auto iter = submaps.find( p );
    if( iter == submaps.end() ) {
        try {
            return unserialize_submaps( p, restore_uniform );
        } catch( const std::exception &err ) {
            debugmsg( "Failed to load submap %s: %s", p.to_string(), err.what() );
        }
        return nullptr;
    }

    return iter->second.get();
}

bool mapbuffer::submap_exists( const tripoint_abs_sm &p )
{
    storage();
    const auto iter = submaps.find( p );
    if( iter == submaps.end() ) {
        try {
            return unserialize_submaps( p );
        } catch( const std::exception &err ) {
            debugmsg( "Failed to load submap %s: %s", p.to_string(), err.what() );
        }
        return false;
    }

    return true;
}

mapbuffer::pending_submap_check mapbuffer::check_pending_async_submap_exists(
    const cata_path &dirname, const std::string &file_name,
    const bool compressed, bool &bypass_listing_cache )
{
    ccb::domains::savegame::async_save_writer *const writer = find_async_writer();
    if( writer == nullptr ) {
        return pending_submap_check::not_pending;
    }
    cata_path zzip_name = dirname;
    zzip_name += zzip_suffix;
    const std::filesystem::path target_path =
        compressed ? zzip_name.get_unrelative_path()
        : ( dirname / file_name ).get_unrelative_path();
    const std::filesystem::path entry_path =
        compressed ? std::filesystem::u8path( file_name ) : std::filesystem::path();
    std::shared_ptr<const std::string> pending_payload;
    const ccb::domains::savegame::pending_lookup_status pstatus =
        writer->lookup_pending( target_path, entry_path, pending_payload );
    if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ) {
        return pending_submap_check::exists;
    }
    if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
        return pending_submap_check::missing;
    }
    if( compressed && writer->has_pending_path( target_path ) ) {
#if defined(_WIN32)
        static_cast<void>( bypass_listing_cache );
        if( !writer->flush_path( target_path ) ) {
            debugmsg( "Failed to flush pending archive %s before submap existence check",
                      target_path.generic_u8string() );
        }
        zzip_listing_cache.erase( target_path.generic_u8string() );
#else
        bypass_listing_cache = true;
#endif
    }
    return pending_submap_check::not_pending;
}

bool mapbuffer::submap_exists_approx( const tripoint_abs_sm &p )
{
    storage();
    if( submaps.find( p ) != submaps.end() ) {
        return true;
    }
    try {
        const tripoint_abs_omt om_addr = project_to<coords::omt>( p );
        if( preparsed_quads_.find( om_addr ) != preparsed_quads_.end() ) {
            return true;
        }
        const cata_path dirname = find_dirname( om_addr );
        const std::string file_name = quad_file_name( om_addr );
        const bool compressed = storage().compressed();
        bool bypass_listing_cache = false;
        const pending_submap_check pcheck = check_pending_async_submap_exists(
                                                dirname, file_name, compressed, bypass_listing_cache );
        if( pcheck != pending_submap_check::not_pending ) {
            return pcheck == pending_submap_check::exists;
        }
        if( !compressed ) {
            return file_exist( dirname / file_name );
        }
        cata_path zzip_name = dirname;
        zzip_name += zzip_suffix;
        if( bypass_listing_cache ) {
            if( !file_exist( zzip_name ) ) {
                return false;
            }
            std::optional<zzip> z = zzip::load_readonly_unshared( zzip_name.get_unrelative_path() );
            if( !z ) {
                if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
                    ( void )writer->flush_path( zzip_name.get_unrelative_path() );
                }
                z = zzip::load( zzip_name.get_unrelative_path(),
                                storage().dictionary().get_unrelative_path() );
            }
            return z && z->has_file( std::filesystem::u8path( file_name ) );
        }
        const std::unordered_set<std::string> *listing = zzip_listing( zzip_name );
        return listing && listing->find( file_name ) != listing->end();
    } catch( const std::exception &err ) {
        debugmsg( "Failed to load submap %s: %s", p.to_string(), err.what() );
    }
    return false;
}

void mapbuffer::prefetch_quad( const tripoint_abs_omt &om_addr, int priority )
{
    storage();
    const tripoint_abs_sm sm_base = project_to<coords::sm>( om_addr );
    bool any_missing = false;
    for( int dx = 0; dx <= 1 && !any_missing; dx++ ) {
        for( int dy = 0; dy <= 1 && !any_missing; dy++ ) {
            if( submaps.find( sm_base + point( dx, dy ) ) == submaps.end() ) {
                any_missing = true;
            }
        }
    }
    if( !any_missing ) {
        return;
    }

    const cata_path dirname = find_dirname( om_addr );
    const std::string file_name = quad_file_name( om_addr );

    submap_prefetcher::request_t req;
    req.om = om_addr;
    req.entry_name = std::filesystem::u8path( file_name );

    if( storage().compressed() ) {
        cata_path zzip_name = dirname;
        zzip_name += zzip_suffix;
        req.compressed = true;
        req.zzip_path = zzip_name.get_unrelative_path();
        req.dict_path = storage().dictionary().get_unrelative_path();
    } else {
        req.compressed = false;
        req.quad_path = ( dirname / file_name ).get_unrelative_path();
    }

    prefetcher_.request( req, priority );
}

void mapbuffer::prefetch_evict_beyond( const tripoint_abs_omt &center, int max_dist )
{
    prefetcher_.evict_beyond( center, max_dist );
}

submap_prefetcher::status mapbuffer::prefetch_status() const
{
    return prefetcher_.inspect();
}

const std::unordered_set<std::string> *mapbuffer::zzip_listing( const cata_path &zzip_path )
{
    const std::string key = zzip_path.get_unrelative_path().generic_u8string();
    const auto it = zzip_listing_cache.find( key );
    if( it != zzip_listing_cache.end() ) {
        return &it->second;
    }
    if( !file_exist( zzip_path ) ) {
        return &zzip_listing_cache.try_emplace( key ).first->second;
    }
    std::optional<zzip> z = zzip::load_readonly_unshared( zzip_path.get_unrelative_path() );
    if( !z ) {
        if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
            ( void )writer->flush_path( zzip_path.get_unrelative_path() );
        }
        z = zzip::load( zzip_path.get_unrelative_path(),
                        storage().dictionary().get_unrelative_path() );
    }
    if( !z ) {
        return nullptr;
    }
    std::unordered_set<std::string> listing;
    for( const std::filesystem::path &entry : z->get_entries() ) {
        listing.insert( entry.generic_u8string() );
    }
    return &zzip_listing_cache.emplace( key, std::move( listing ) ).first->second;
}

bool mapbuffer::try_read_submap_quad( const tripoint_abs_omt &om_addr )
{
    if( const auto prep_it = preparsed_quads_.find( om_addr );
        prep_it != preparsed_quads_.end() ) {
        if( prep_it->second.deserialized ) {
            return true;
        }
        if( prep_it->second.parsed ) {
            std::shared_ptr<const parsed_flexbuffer> parsed = std::move( prep_it->second.parsed );
            try {
                const flexbuffers::Reference root =
                    flexbuffer_root_from_storage( parsed->get_storage() );
                JsonValue jsin( parsed, root, nullptr, 0 );
                deserialize( jsin );
                prep_it->second.deserialized = true;
                return true;
            } catch( std::exception &err ) {
                preparsed_quads_.erase( prep_it );
                debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                          ( find_dirname( om_addr ) / quad_file_name( om_addr ) ).generic_u8string(),
                          err.what() );
                return false;
            }
        }
    }

    const cata_path dirname = find_dirname( om_addr );
    const std::string file_name = quad_file_name( om_addr );
    const std::filesystem::path file_name_path = std::filesystem::u8path( file_name );
    const cata_path quad_path = dirname / file_name;
    const bool compressed = storage().compressed();
    cata_path zzip_name = dirname;
    zzip_name += zzip_suffix;
    const std::filesystem::path target_path =
        compressed ? zzip_name.get_unrelative_path() : quad_path.get_unrelative_path();
    const std::filesystem::path entry_path =
        compressed ? file_name_path : std::filesystem::path();
    bool bypass_listing_cache = false;
    if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
        std::shared_ptr<const std::string> pending_payload;
        const ccb::domains::savegame::pending_lookup_status pstatus =
            writer->lookup_pending( target_path, entry_path, pending_payload );
        if( pstatus == ccb::domains::savegame::pending_lookup_status::pending_delete ) {
            ( void )prefetcher_.take( om_addr );
            return false;
        }
        if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ) {
            ( void )prefetcher_.take( om_addr );
            try {
                JsonValue jsin = json_loader::from_string( *pending_payload );
                deserialize( jsin );
                return true;
            } catch( std::exception &err ) {
                debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                          target_path.generic_u8string() + ":" + file_name, err.what() );
                return false;
            }
        }
        if( compressed && writer->has_pending_path( target_path ) ) {
#if defined(_WIN32)
            if( !writer->flush_path( target_path ) ) {
                debugmsg( "Failed to flush pending archive %s before loading submap %s",
                          target_path.generic_u8string(), file_name );
                return false;
            }
            zzip_listing_cache.erase( target_path.generic_u8string() );
#else
            bypass_listing_cache = true;
#endif
        }
    }

    if( auto prefetched = prefetcher_.take( om_addr ) ) {
        try {
            JsonValue jsin = json_from_owned_buffer( std::move( prefetched->bytes ) );
            deserialize( jsin );
            return true;
        } catch( std::exception &err ) {
            debugmsg( _( "Failed to parse prefetched submap %1$s: %2$s" ),
                      om_addr.to_string(), err.what() );
        }
    }

    if( !compressed ) {
        return read_from_file_optional_json( quad_path, [this]( const JsonValue & jsin ) {
            deserialize( jsin );
        } );
    }

    if( bypass_listing_cache ) {
        if( !file_exist( zzip_name ) ) {
            return false;
        }
    } else {
        const std::unordered_set<std::string> *listing = zzip_listing( zzip_name );
        if( !listing || listing->find( file_name ) == listing->end() ) {
            return false;
        }
    }

    std::optional<zzip> z = open_readonly_or_flushed_quad_zzip(
                                zzip_name, storage().dictionary(), find_async_writer() );
    if( !z ) {
        debugmsg( _fmt( "Failed to load submaps from {0}, could not open zzip.", zzip_name ) );
        return false;
    }
    std::string contents;
    if( !z->get_file_string( file_name, contents ) ) {
        return false;
    }
    JsonValue jsin = json_loader::from_string( std::move( contents ) );
    try {
        deserialize( jsin );
    } catch( std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ),
                  zzip_name.generic_u8string() + ":" + file_name, err.what() );
        return false;
    }
    return true;
}

void mapbuffer::restore_missing_uniform_submaps( const tripoint_abs_omt &om_addr )
{
    const std::optional<ter_str_id> terrain = uniform_terrain_( om_addr )->get_uniform_terrain();
    if( !terrain ) {
        return;
    }
    for( int x = 0; x <= 1; ++x ) {
        for( int y = 0; y <= 1; ++y ) {
            const tripoint_abs_sm missing = project_to<coords::sm>( om_addr ) + point_rel_sm( x, y );
            if( submaps.count( missing ) == 0 ) {
                add_uniform_submap( missing, *terrain );
            }
        }
    }
}

submap *mapbuffer::unserialize_submaps( const tripoint_abs_sm &p, bool restore_uniform )
{
    CATA_PROFILE_SCOPE();
    const tripoint_abs_omt om_addr = project_to<coords::omt>( p );
    if( !try_read_submap_quad( om_addr ) ) {
        return nullptr;
    }

    if( restore_uniform && uniform_terrain_ ) {
        restore_missing_uniform_submaps( om_addr );
    }
    if( submaps.count( p ) == 0 ) {
        if( restore_uniform ) {
            const cata_path quad_path = find_dirname( om_addr ) / quad_file_name( om_addr );
            debugmsg( "file %s did not contain the expected submap %s",
                      quad_path.generic_u8string(), p.to_string() );
        }
        return nullptr;
    }

    return submaps[ p ].get();
}

bool mapbuffer::generate_uniform( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    if( submap_exists( p ) ) {
        return false;
    }

    return add_uniform_submap( p, ter );
}

bool mapbuffer::generate_uniform_known_missing( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    storage();
    if( submaps.find( p ) != submaps.end() ) {
        return false;
    }
    return add_uniform_submap( p, ter );
}

bool mapbuffer::add_uniform_submap( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    std::unique_ptr<submap> sm = std::make_unique<submap>();
    sm->set_all_ter( ter, true );
    sm->last_touched = calendar::now( world() );
    return add_submap( p, sm );
}

bool mapbuffer::generate_uniform_omt( const tripoint_abs_sm &p, const oter_id &terrain_type )
{
    dbg( D_INFO ) << "generate_uniform p: " << p
                  << "  terrain_type: " << terrain_type.id().str();

    const std::optional<ter_str_id> ter = terrain_type->get_uniform_terrain();

    if( !ter ) {
        return false;
    }

    bool ret = true;
    for( int xd = 0; xd <= 1; xd++ ) {
        for( int yd = 0; yd <= 1; yd++ ) {
            ret &= generate_uniform( p + point_rel_sm( xd, yd ), *ter );
        }
    }
    return ret;
}
