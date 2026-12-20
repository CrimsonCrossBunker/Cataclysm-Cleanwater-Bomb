#include "domains/worldgen/overmap_internal.h"

#include <cstddef>
#include <exception>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/savegame/async_save_writer.h"
#include "domains/systems/debug.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace
{

bool overmap_compression_enabled( const overmap &om )
{
    const ccb::sim::WorldRuntime *const rt = om.world();
    const WORLD *const cur_world = rt != nullptr ? rt->current_world() : nullptr;
    return cur_world != nullptr && cur_world->has_compression_enabled();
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
    std::shared_ptr<const std::string> ter_payload )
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
    const point_abs_om loc = om.pos();
    const cata_path plr_path = overmapbuffer::player_filename( wr, loc );
    if( !writer->enqueue_file_write(
            plr_path.get_unrelative_path(), std::move( view_payload ), true ) ) {
        return false;
    }

    const std::string terfilename = overmapbuffer::terrain_filename( loc );
    const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
    if( overmap_compression_enabled( om ) ) {
        const cata_path overmaps_folder =
            PATH_INFO::current_dimension_save_path( wr ) / zzip_overmap_directory;
        const cata_path zzip_path = overmaps_folder / terfilename_path + zzip_suffix;
        std::vector<ccb::domains::savegame::zzip_entry_op> ops;
        ops.push_back( { terfilename_path, std::move( ter_payload ), false, false } );
        return writer->enqueue_zzip_batch(
                   zzip_path.get_unrelative_path(),
                   ( PATH_INFO::world_base_save_path( wr ) / "overmaps.dict" ).get_unrelative_path(),
                   std::move( ops ), 2.0 );
    }
    const cata_path uncompressed_ter =
        PATH_INFO::current_dimension_save_path( wr ) / terfilename;
    return writer->enqueue_file_write(
               uncompressed_ter.get_unrelative_path(), std::move( ter_payload ), true );
}

} // namespace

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

    if( async_io && world() != nullptr &&
        ccb::domains::savegame::get_async_save_writer_or_null( *world() ) != nullptr ) {
        auto view_payload = std::make_shared<std::string>();
        serialize_view_to_string( *view_payload );
        auto ter_payload = std::make_shared<std::string>();
        serialize_to_string( *ter_payload );
        if( enqueue_overmap_async_payloads( *this, std::move( view_payload ),
                                            std::move( ter_payload ) ) ) {
            return;
        }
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

    write_to_file( plr_path, [&]( std::ostream & stream ) {
        serialize_view( stream );
    } );

    if( compressed ) {
        assure_dir_exist( overmaps_folder );
        std::optional<zzip> z = zzip::load( zzip_path.get_unrelative_path(),
                                            ( PATH_INFO::world_base_save_path( world() ) / "overmaps.dict" ).get_unrelative_path()
                                          );
        if( !z ) {
            throw std::runtime_error(
                string_format(
                    "Failed to open %s",
                    zzip_path.get_unrelative_path().generic_u8string().c_str()
                )
            );
        }

        std::string s;
        serialize_to_string( s );

        if( !z->add_file( terfilename_path, s ) ) {
            throw std::runtime_error( string_format( "Failed to save omap %d.%d to %s", loc.x(),
                    loc.y(), zzip_path.get_unrelative_path().generic_u8string().c_str() ) );
        }
        const cata_path tmp_path = zzip_path + ".tmp";
        if( z->compact_to( tmp_path.get_unrelative_path(), 2.0 ) ) {
            z.reset();
            if( !rename_file( tmp_path, zzip_path ) ) {
                throw std::runtime_error( string_format( "Failed to replace compacted omap %s",
                                          zzip_path.get_unrelative_path().generic_u8string().c_str() ) );
            }
        }
    } else {
        write_to_file( uncompressed_ter, [&]( std::ostream & stream ) {
            serialize( stream );
        } );
    }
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
        bool parallel_safe = false;
        std::string worker_error;
    };
    std::vector<prepared_om_save> prepared;
    prepared.reserve( overmaps.size() );
    std::vector<std::size_t> parallel_indices;
    parallel_indices.reserve( overmaps.size() );
    for( const auto &omp : overmaps ) {
        const bool safe = is_parallel_safe( *omp.second );
        if( safe ) {
            parallel_indices.push_back( prepared.size() );
        }
        prepared.push_back( prepared_om_save{ omp.second.get(), nullptr, nullptr, safe, {} } );
    }

    if( parallel_indices.size() > 1 ) {
        ccb::sim::parallel_for_compute_indices(
            static_cast<int>( parallel_indices.size() ),
            [&]( const int idx ) {
            prepared_om_save &slot = prepared[parallel_indices[static_cast<std::size_t>( idx )]];
            try {
                slot.view = std::make_shared<std::string>();
                slot.om->serialize_view_to_string( *slot.view );
                slot.ter = std::make_shared<std::string>();
                slot.om->serialize_to_string( *slot.ter );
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
        if( slot.view && slot.ter ) {
            if( !enqueue_overmap_async_payloads( *slot.om, std::move( slot.view ),
                                                 std::move( slot.ter ) ) ) {
                slot.om->save( false );
            }
        } else {
            slot.om->save( true );
        }
    }
}
