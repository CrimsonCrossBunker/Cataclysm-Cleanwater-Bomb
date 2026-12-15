#include "domains/map/mapbuffer.h"

#include <array>
#include <filesystem>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/map_storage_context.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/std_hash_fs_path.h"
#include "domains/map/submap.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"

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
    std::stringstream stringout;
    JsonOut jsout( stringout );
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
    return std::move( stringout ).str();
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
