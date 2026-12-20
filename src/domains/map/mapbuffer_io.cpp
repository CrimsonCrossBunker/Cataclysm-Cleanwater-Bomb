#include "domains/map/mapbuffer.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/savegame/async_save_writer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/map.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_storage_context.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/std_hash_fs_path.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"

namespace
{
void inspect_quad_uniform_state( const tripoint_abs_omt &om_addr,
                                 const std::map<tripoint_abs_sm, std::unique_ptr<submap>> &submaps,
                                 std::vector<tripoint_abs_sm> &submap_addrs,
                                 bool &all_uniform, bool &reverted_to_uniform )
{
    static const std::array<point_rel_sm, 4> offsets = {{
            point_rel_sm::zero, point_rel_sm::south,
            point_rel_sm::east, point_rel_sm::south_east
        }
    };
    submap_addrs.reserve( 4 );
    for( const point_rel_sm &offset : offsets ) {
        const tripoint_abs_sm submap_addr = project_to<coords::sm>( om_addr ) + offset.raw();
        submap_addrs.push_back( submap_addr );
        const auto existing = submaps.find( submap_addr );
        submap *sm = existing == submaps.end() ? nullptr : existing->second.get();
        if( sm != nullptr ) {
            if( !sm->is_uniform() ) {
                all_uniform = false;
            } else if( sm->reverted ) {
                reverted_to_uniform = true;
            }
        }
    }
}

void collect_quad_deletions( const std::vector<tripoint_abs_sm> &submap_addrs,
                             const std::map<tripoint_abs_sm, std::unique_ptr<submap>> &submaps,
                             std::list<tripoint_abs_sm> &submaps_to_delete,
                             bool delete_after_save )
{
    if( !delete_after_save ) {
        return;
    }
    for( const tripoint_abs_sm &addr : submap_addrs ) {
        const auto existing = submaps.find( addr );
        if( existing != submaps.end() && existing->second ) {
            submaps_to_delete.push_back( addr );
        }
    }
}

bool open_quad_archive_for_write( const cata_path &dirname, const cata_path &filename,
                                  const map_storage_context &storage,
                                  cata_path &zzip_name, std::optional<zzip> &z )
{
    zzip_name = dirname;
    zzip_name += zzip_suffix;
    if( !storage.compressed() ) {
        return std::filesystem::exists( filename.get_unrelative_path() );
    }
    assure_dir_exist( zzip_name.parent_path() );
    z = zzip::load( zzip_name.get_unrelative_path(), storage.dictionary().get_unrelative_path() );
    if( !z ) {
        throw std::runtime_error( "Failed opening compressed save file " +
                                  zzip_name.get_unrelative_path().generic_u8string() );
    }
    return z->has_file( filename.get_relative_path().filename() );
}

std::string serialize_quad_submaps(
    const std::vector<tripoint_abs_sm> &submap_addrs,
    const std::map<tripoint_abs_sm, std::unique_ptr<submap>> &submaps,
    std::list<tripoint_abs_sm> &submaps_to_delete,
    bool delete_after_save )
{
    std::string out;
    out.reserve( 8192U );
    JsonOut jsout( out );
    jsout.start_array();
    for( const tripoint_abs_sm &submap_addr : submap_addrs ) {
        const auto existing = submaps.find( submap_addr );
        if( existing == submaps.end() || existing->second == nullptr ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "version", savegame_version );
        jsout.member( "coordinates" );
        jsout.start_array();
        jsout.write( submap_addr.x() );
        jsout.write( submap_addr.y() );
        jsout.write( submap_addr.z() );
        jsout.end_array();
        existing->second->store( jsout );
        jsout.end_object();
        if( delete_after_save ) {
            submaps_to_delete.push_back( submap_addr );
        }
    }
    jsout.end_array();
    return out;
}

void write_or_prune_quad_file( const cata_path &dirname, const cata_path &filename,
                               const cata_path &zzip_name, std::optional<zzip> &z,
                               const std::string &payload,
                               const bool remove_uniform_quad )
{
    if( z ) {
        if( !z->add_file( filename.get_relative_path().filename(), payload ) ) {
            throw std::runtime_error( "Failed writing map archive " + zzip_name.generic_u8string() );
        }
    } else {
        if( !assure_dir_exist( dirname ) ) {
            throw std::runtime_error( "Failed writing map quad " + filename.generic_u8string() );
        }
        write_to_file( filename, [&]( std::ostream & fout ) {
            fout << payload;
        } );
    }

    if( remove_uniform_quad ) {
        if( z ) {
            if( !z->delete_files( { filename.get_relative_path().filename() } ) ) {
                throw std::runtime_error( "Failed removing uniform quad from map archive" );
            }
        } else {
            std::filesystem::remove( filename.get_unrelative_path() );
        }
    }
    if( z ) {
        cata_path tmp_path = zzip_name + ".tmp";
        if( z->compact_to( tmp_path.get_unrelative_path(), 2.0 ) ) {
            z.reset();
            if( !rename_file( tmp_path, zzip_name ) ) {
                throw std::runtime_error( "Failed replacing compacted map archive" );
            }
        }
    }
}
} // namespace

void mapbuffer::save_quad(
    const cata_path &dirname, const cata_path &filename, const tripoint_abs_omt &om_addr,
    std::list<tripoint_abs_sm> &submaps_to_delete, bool delete_after_save )
{
    std::vector<tripoint_abs_sm> submap_addrs;
    bool all_uniform = true;
    bool reverted_to_uniform = false;
    inspect_quad_uniform_state( om_addr, submaps, submap_addrs, all_uniform, reverted_to_uniform );

    // An explicit storage owner may have no overmap terrain resolver. In that
    // case even uniform submaps must be persisted, because they cannot be
    // reconstructed after eviction or reload.
    const bool regenerable_uniform = all_uniform && static_cast<bool>( uniform_terrain_ );
    if( regenerable_uniform && !reverted_to_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        return;
    }

    std::optional<zzip> z;
    cata_path zzip_name;
    const bool file_exists = open_quad_archive_for_write(
                                 dirname, filename, storage(), zzip_name, z );

    reverted_to_uniform = reverted_to_uniform && file_exists;
    if( regenerable_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        if( !reverted_to_uniform ) {
            return;
        }
    }

    const std::string payload = serialize_quad_submaps(
                                    submap_addrs, submaps, submaps_to_delete, delete_after_save );
    write_or_prune_quad_file( dirname, filename, zzip_name, z, payload,
                              regenerable_uniform && reverted_to_uniform );
}

struct mapbuffer::prepared_quad_write {
    cata_path dirname;
    cata_path filename;
    std::string entry_name;
    std::string payload;
    bool remove = false;
};

ccb::domains::savegame::async_save_writer *mapbuffer::find_async_writer() const
{
    if( async_writer_override_ != nullptr ) {
        return async_writer_override_;
    }
    return ccb::domains::savegame::find_async_save_writer( world() );
}

ccb::domains::savegame::async_save_writer *mapbuffer::ensure_async_writer() const
{
    if( async_writer_override_ != nullptr ) {
        return async_writer_override_;
    }
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr ) {
        return nullptr;
    }
    return ccb::domains::savegame::get_async_save_writer_or_null( *wr );
}

void mapbuffer::flush_async_writes_before_teardown() noexcept
{
    try {
        if( ccb::domains::savegame::async_save_writer *const writer = find_async_writer() ) {
            ( void )writer->flush();
        }
    } catch( ... ) {
        // Teardown paths (destructor / world clear) must not propagate exceptions.
    }
}

std::optional<mapbuffer::prepared_quad_write> mapbuffer::prepare_quad_write(
    const cata_path &dirname, const cata_path &filename,
    const tripoint_abs_omt &om_addr, std::list<tripoint_abs_sm> &submaps_to_delete,
    bool delete_after_save )
{
    std::vector<tripoint_abs_sm> submap_addrs;
    bool all_uniform = true;
    bool reverted_to_uniform = false;
    inspect_quad_uniform_state( om_addr, submaps, submap_addrs, all_uniform, reverted_to_uniform );

    const bool regenerable_uniform = all_uniform && static_cast<bool>( uniform_terrain_ );
    if( regenerable_uniform && !reverted_to_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        return std::nullopt;
    }

    prepared_quad_write prepared;
    prepared.dirname = dirname;
    prepared.filename = filename;
    prepared.entry_name = filename.get_relative_path().filename().generic_u8string();
    if( regenerable_uniform && reverted_to_uniform ) {
        collect_quad_deletions( submap_addrs, submaps, submaps_to_delete, delete_after_save );
        prepared.remove = true;
        return prepared;
    }

    prepared.payload = serialize_quad_submaps(
                           submap_addrs, submaps, submaps_to_delete, delete_after_save );
    return prepared;
}

bool mapbuffer::dispatch_prepared_quads_async(
    ccb::domains::savegame::async_save_writer &writer,
    std::vector<prepared_quad_write> &prepared )
{
    if( prepared.empty() ) {
        return true;
    }
    bool all_queued = true;
    if( !storage().compressed() ) {
        for( prepared_quad_write &quad : prepared ) {
            const std::filesystem::path target = quad.filename.get_unrelative_path();
            std::function<void()> on_drained = prefetcher_.block_archive_path( target );
            bool queued = false;
            if( quad.remove ) {
                queued = writer.enqueue_file_delete( target, on_drained );
            } else {
                queued = writer.enqueue_file_write(
                             target, std::make_shared<std::string>( std::move( quad.payload ) ), true,
                             on_drained );
            }
            if( !queued ) {
                all_queued = false;
                if( on_drained ) {
                    on_drained();
                }
            }
        }
        return all_queued;
    }

    struct archive_group {
        std::filesystem::path zzip_path;
        std::string cache_key;
        std::vector<ccb::domains::savegame::zzip_entry_op> ops;
    };
    std::vector<archive_group> groups;
    std::unordered_map<std::string, std::size_t> group_idx;

    for( prepared_quad_write &quad : prepared ) {
        cata_path zzip_name = quad.dirname;
        zzip_name += zzip_suffix;
        const std::filesystem::path zzip_fs_path = zzip_name.get_unrelative_path();
        const std::string key = zzip_fs_path.generic_u8string();
        auto [it, inserted] = group_idx.emplace( key, groups.size() );
        if( inserted ) {
            groups.push_back( archive_group{ zzip_fs_path, key, {} } );
        }
        ccb::domains::savegame::zzip_entry_op op;
        op.entry_name = std::filesystem::u8path( quad.entry_name );
        if( quad.remove ) {
            op.remove = true;
            op.remove_only_if_exists = true;
        } else {
            op.payload = std::make_shared<std::string>( std::move( quad.payload ) );
        }
        groups[it->second].ops.push_back( std::move( op ) );
    }

    const std::filesystem::path dict_path = storage().dictionary().get_unrelative_path();
    for( archive_group &grp : groups ) {
        zzip_listing_cache.erase( grp.cache_key );
        std::function<void()> on_drained = prefetcher_.block_archive_path( grp.zzip_path );
        if( !writer.enqueue_zzip_batch(
                grp.zzip_path, dict_path, std::move( grp.ops ), 2.0, on_drained ) ) {
            all_queued = false;
            if( on_drained ) {
                on_drained();
            }
        }
    }
    return all_queued;
}

namespace
{
constexpr std::chrono::milliseconds kTrimBudget( 8 );

std::string quad_entry_name( const tripoint_abs_omt &om_addr )
{
    return string_format( "%d.%d.%d.map", om_addr.x(), om_addr.y(), om_addr.z() );
}

template<typename SubmapMap>
bool any_submap_loaded_in_quad( const SubmapMap &submaps, const tripoint_abs_omt &om_addr )
{
    const tripoint_abs_sm base = project_to<coords::sm>( om_addr );
    for( int dx = 0; dx <= 1; ++dx ) {
        for( int dy = 0; dy <= 1; ++dy ) {
            if( submaps.count( base + point_rel_sm( dx, dy ) ) != 0 ) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

bool mapbuffer::save_and_evict_omt_column( const tripoint_abs_omt &p, const map &resident )
{
    ccb::domains::savegame::async_save_writer *const writer = ensure_async_writer();
    const bool use_async = writer != nullptr && !writer->has_error() && !writer->has_failed_entries();
    std::optional<scoped_prefetch_pause> prefetch_pause;
    if( !use_async ) {
        prefetch_pause.emplace( prefetcher_ );
    }
    ccb::sim::OpaqueLock lk( submaps_mutex_ );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        const tripoint_abs_sm base = project_to<coords::sm>( tripoint_abs_omt( p.xy(), z ) );
        for( int dx = 0; dx <= 1; ++dx ) {
            for( int dy = 0; dy <= 1; ++dy ) {
                if( resident.has_loaded_submap( base + point_rel_sm( dx, dy ) ) ) {
                    return false;
                }
            }
        }
    }

    std::list<tripoint_abs_sm> submaps_to_delete;
    if( use_async ) {
        storage();
        std::vector<prepared_quad_write> prepared;
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            const tripoint_abs_omt om_addr( p.xy(), z );
            if( any_submap_loaded_in_quad( submaps, om_addr ) ) {
                const cata_path dirname = find_dirname( om_addr );
                if( auto item = prepare_quad_write( dirname, dirname / quad_entry_name( om_addr ),
                                                    om_addr, submaps_to_delete, true ) ) {
                    prepared.push_back( std::move( *item ) );
                }
            }
        }
        if( !dispatch_prepared_quads_async( *writer, prepared ) ) {
            return false;
        }
    } else {
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            const tripoint_abs_omt om_addr( p.xy(), z );
            if( any_submap_loaded_in_quad( submaps, om_addr ) ) {
                const cata_path dirname = find_dirname( om_addr );
                save_quad( dirname, dirname / quad_entry_name( om_addr ),
                           om_addr, submaps_to_delete, true );
                if( storage().compressed() ) {
                    cata_path zzip_name = dirname;
                    zzip_name += zzip_suffix;
                    zzip_listing_cache.erase( zzip_name.get_unrelative_path().generic_u8string() );
                }
            }
        }
    }
    for( const tripoint_abs_sm &addr : submaps_to_delete ) {
        remove_submap( addr );
    }
    return true;
}

void mapbuffer::save( bool delete_after_save,
                      const std::vector<std::reference_wrapper<const map>> &resident_maps )
{
    save_internal( delete_after_save, resident_maps, true, true );
}

void mapbuffer::save_async( bool delete_after_save,
                            const std::vector<std::reference_wrapper<const map>> &resident_maps )
{
    save_internal( delete_after_save, resident_maps, false, false );
}

void mapbuffer::save_internal( bool delete_after_save,
                               const std::vector<std::reference_wrapper<const map>> &resident_maps,
                               const bool flush_and_throw, const bool show_progress_popup )
{
    storage();
    on_out_of_scope invalidate_listings( [this]() {
        zzip_listing_cache.clear();
    } );

    if( !assure_dir_exist( storage().directory() / "maps" ) ) {
        throw std::runtime_error( "Cannot create map storage directory" );
    }

    ccb::domains::savegame::async_save_writer *const writer = ensure_async_writer();
    std::optional<scoped_prefetch_pause> prefetch_pause;
    if( writer == nullptr ) {
        prefetch_pause.emplace( prefetcher_ );
    }

    int num_saved_submaps = 0;
    const int num_total_submaps = submaps.size();
    std::optional<ccb::sim::prompts::ScopedGameplayStatusPopup> status_popup;
    if( show_progress_popup && flush_and_throw ) {
        status_popup.emplace();
    }

    std::set<tripoint_abs_omt> saved_submaps;
    std::list<tripoint_abs_sm> submaps_to_delete;
    std::vector<prepared_quad_write> prepared;
    static constexpr std::chrono::milliseconds update_interval( 500 );
    std::chrono::steady_clock::time_point last_update = std::chrono::steady_clock::now();

    for( auto &elem : submaps ) {
        if( status_popup ) {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            if( last_update + update_interval < now ) {
                status_popup->update(
                    string_format( _( "Please wait as the map saves [%d/%d]" ),
                                   num_saved_submaps, num_total_submaps ),
                    true );
                last_update = now;
            }
        }
        const tripoint_abs_omt om_addr = project_to<coords::omt>( elem.first );
        if( saved_submaps.count( om_addr ) != 0 ) {
            continue;
        }
        saved_submaps.insert( om_addr );

        const cata_path dirname = find_dirname( om_addr );
        const cata_path quad_path = dirname / quad_entry_name( om_addr );
        const bool outside_resident_maps = !resident_maps.empty() &&
                                           std::none_of( resident_maps.begin(), resident_maps.end(),
                                               [&]( const map & resident ) {
            return ccb::domains::maps::inbounds( resident, om_addr );
        } );
        const bool evict = delete_after_save || outside_resident_maps;
        if( writer != nullptr ) {
            if( auto item = prepare_quad_write( dirname, quad_path, om_addr, submaps_to_delete, evict ) ) {
                prepared.push_back( std::move( *item ) );
            }
        } else {
            save_quad( dirname, quad_path, om_addr, submaps_to_delete, evict );
        }
        num_saved_submaps += 4;
    }

    if( writer != nullptr ) {
        const bool all_queued = dispatch_prepared_quads_async( *writer, prepared );
        if( flush_and_throw ) {
            if( !all_queued || !writer->flush() ) {
                const std::string err = writer->take_last_error();
                throw std::runtime_error( err.empty() ? "Failed saving map data" : err );
            }
        } else if( !all_queued ) {
            // Do not evict submaps whose save payload failed to enqueue.
            return;
        }
    }
    for( auto &elem : submaps_to_delete ) {
        remove_submap( elem );
    }
}

std::size_t mapbuffer::trim(
    const std::vector<std::reference_wrapper<const map>> &resident_maps,
    const std::size_t max_quads )
{
    if( resident_maps.empty() || max_quads == 0 ) {
        return 0;
    }
    std::set<tripoint_abs_omt> candidates;
    for( const auto &entry : submaps ) {
        const tripoint_abs_omt quad = project_to<coords::omt>( entry.first );
        const tripoint_abs_sm base = project_to<coords::sm>( quad );
        const bool retained = std::any_of( resident_maps.begin(), resident_maps.end(),
                                           [&]( const map & resident ) {
            const tripoint_abs_sm origin = resident.get_abs_sub();
            const int width = resident.getmapsize();
            return base.x() + 1 >= origin.x() - 2 && base.x() < origin.x() + width + 2 &&
                   base.y() + 1 >= origin.y() - 2 && base.y() < origin.y() + width + 2;
        } );
        if( !retained ) {
            candidates.insert( quad );
            if( candidates.size() >= max_quads ) {
                break;
            }
        }
    }
    if( candidates.empty() ) {
        return 0;
    }
    if( !assure_dir_exist( storage().directory() / "maps" ) ) {
        throw std::runtime_error( "Cannot create map storage directory" );
    }
    const auto deadline = std::chrono::steady_clock::now() + kTrimBudget;
    std::size_t removed = 0;
    if( ccb::domains::savegame::async_save_writer *const writer = ensure_async_writer() ) {
        // Refuse async eviction while the background save writer is in an error state
        // so resident submaps stay in RAM until disk errors are resolved.
        if( writer->has_error() || writer->has_failed_entries() ) {
            return 0;
        }
        std::vector<prepared_quad_write> prepared;
        std::list<tripoint_abs_sm> pending_to_delete;
        for( const tripoint_abs_omt &quad : candidates ) {
            const cata_path dirname = find_dirname( quad );
            if( auto item = prepare_quad_write( dirname, dirname / quad_entry_name( quad ),
                                                quad, pending_to_delete, true ) ) {
                prepared.push_back( std::move( *item ) );
            }
            if( std::chrono::steady_clock::now() >= deadline ) {
                break;
            }
        }
        if( !dispatch_prepared_quads_async( *writer, prepared ) ) {
            return 0;
        }
        for( const tripoint_abs_sm &pos : pending_to_delete ) {
            remove_submap( pos );
            ++removed;
        }
        return removed;
    }
    scoped_prefetch_pause prefetch_pause( prefetcher_ );
    on_out_of_scope invalidate_listings( [this]() {
        zzip_listing_cache.clear();
    } );
    for( const tripoint_abs_omt &quad : candidates ) {
        const cata_path dirname = find_dirname( quad );
        std::list<tripoint_abs_sm> pending;
        save_quad( dirname, dirname / quad_entry_name( quad ), quad, pending, true );
        for( const tripoint_abs_sm &pos : pending ) {
            remove_submap( pos );
            ++removed;
        }
        if( std::chrono::steady_clock::now() >= deadline ) {
            break;
        }
    }
    return removed;
}
