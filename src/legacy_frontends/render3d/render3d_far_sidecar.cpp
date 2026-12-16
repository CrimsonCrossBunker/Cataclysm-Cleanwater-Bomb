#include "legacy_frontends/render3d/render3d_far_sidecar.h"

#if defined(TILES)

#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include <zstd/zstd.h>

#include "domains/map/mapbuffer.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/filesystem.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace render3d::detail
{

static void far_sidecar_put_u16( std::vector<uint8_t> &out, const uint16_t value )
{
    out.push_back( static_cast<uint8_t>( value & 0xff ) );
    out.push_back( static_cast<uint8_t>( value >> 8 ) );
}

static void far_sidecar_put_u32( std::vector<uint8_t> &out, const uint32_t value )
{
    for( int shift = 0; shift < 32; shift += 8 ) {
        out.push_back( static_cast<uint8_t>( ( value >> shift ) & 0xff ) );
    }
}

bool far_sidecar_reader::u8( uint8_t &out )
{
    if( at >= end ) {
        return false;
    }
    out = *at++;
    return true;
}

bool far_sidecar_reader::u16( uint16_t &out )
{
    if( end - at < 2 ) {
        return false;
    }
    out = static_cast<uint16_t>( at[0] | ( static_cast<uint16_t>( at[1] ) << 8 ) );
    at += 2;
    return true;
}

bool far_sidecar_reader::u32( uint32_t &out )
{
    if( end - at < 4 ) {
        return false;
    }
    out = static_cast<uint32_t>( at[0] ) | ( static_cast<uint32_t>( at[1] ) << 8 ) |
          ( static_cast<uint32_t>( at[2] ) << 16 ) | ( static_cast<uint32_t>( at[3] ) << 24 );
    at += 4;
    return true;
}

bool far_sidecar_reader::i32( int32_t &out )
{
    uint32_t raw = 0;
    if( !u32( raw ) ) {
        return false;
    }
    out = static_cast<int32_t>( raw );
    return true;
}

uint64_t far_sidecar_hash( const std::vector<uint8_t> &payload )
{
    uint64_t hash = 1469598103934665603ULL;
    for( const uint8_t byte : payload ) {
        hash = ( hash ^ byte ) * 1099511628211ULL;
    }
    return hash;
}

// The submap at quad slot `slot` (dx = slot % 2, dy = slot / 2) of level `z`.
tripoint_abs_sm far_sidecar_submap( const tripoint_abs_omt &om_addr, const int z, const int slot )
{
    return project_to<coords::sm>( tripoint_abs_omt( om_addr.xy(), z ) ) +
           point_rel_sm( slot % 2, slot / 2 );
}

void far_sidecar_encode_submap( std::vector<uint8_t> &out,
                                const distant_terrain_snapshot &snapshot )
{
    if( snapshot.terrain.empty() ) {
        if( snapshot.uniform_terrain ) {
            out.push_back( 1 );
            far_sidecar_put_u32( out, static_cast<uint32_t>( snapshot.uniform_terrain.to_i() ) );
        } else {
            out.push_back( 0 );
        }
        return;
    }
    if( snapshot.terrain.size() != FAR_SIDECAR_TILES ) {
        out.push_back( 0 );
        return;
    }
    out.push_back( 2 );
    std::vector<ter_id> palette;
    std::array<uint8_t, FAR_SIDECAR_TILES> index {};
    for( size_t i = 0; i < FAR_SIDECAR_TILES; ++i ) {
        const ter_id terrain = snapshot.terrain[i];
        const auto found = std::find( palette.begin(), palette.end(), terrain );
        if( found == palette.end() ) {
            palette.push_back( terrain );
            index[i] = static_cast<uint8_t>( palette.size() - 1 );
        } else {
            index[i] = static_cast<uint8_t>( found - palette.begin() );
        }
    }
    far_sidecar_put_u16( out, static_cast<uint16_t>( palette.size() ) );
    for( const ter_id terrain : palette ) {
        far_sidecar_put_u32( out, static_cast<uint32_t>( terrain.to_i() ) );
    }
    out.insert( out.end(), index.begin(), index.end() );
    uint16_t grade_count = 0;
    for( const graded_surface &grade : snapshot.grades ) {
        grade_count += grade.centimetres == std::numeric_limits<int>::min() ? 0 : 1;
    }
    far_sidecar_put_u16( out, grade_count );
    for( size_t i = 0; i < snapshot.grades.size() && i < FAR_SIDECAR_TILES; ++i ) {
        const graded_surface &grade = snapshot.grades[i];
        if( grade.centimetres == std::numeric_limits<int>::min() ) {
            continue;
        }
        out.push_back( static_cast<uint8_t>( i ) );
        far_sidecar_put_u32( out, static_cast<uint32_t>( grade.centimetres ) );
        far_sidecar_put_u32( out, static_cast<uint32_t>( grade.built_at ) );
    }
}

// Terrain ids are dense indices into the terrain list; anything else in a
// sidecar is a corrupt file.
static bool far_sidecar_terrain( const int32_t id, ter_id &out )
{
    if( id < 0 || static_cast<size_t>( id ) >= ter_t::count() ) {
        return false;
    }
    out = ter_id( id );
    return true;
}

bool far_sidecar_decode_submap( far_sidecar_reader &in, distant_terrain_snapshot &out )
{
    uint8_t kind;
    if( !in.u8( kind ) ) {
        return false;
    }
    out.terrain.clear();
    out.grades.clear();
    out.uniform_terrain = ter_id();
    out.open_air = false;
    if( kind == 0 ) {
        return true;
    }
    if( kind == 1 ) {
        int32_t id;
        if( !in.i32( id ) || !far_sidecar_terrain( id, out.uniform_terrain ) ) {
            return false;
        }
        out.open_air = out.uniform_terrain->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
        return true;
    }
    if( kind != 2 ) {
        return false;
    }
    uint16_t palette_size;
    if( !in.u16( palette_size ) || palette_size == 0 || palette_size > FAR_SIDECAR_TILES ) {
        return false;
    }
    std::vector<ter_id> palette( palette_size );
    for( ter_id &terrain : palette ) {
        int32_t id;
        if( !in.i32( id ) || !far_sidecar_terrain( id, terrain ) ) {
            return false;
        }
    }
    if( static_cast<size_t>( in.end - in.at ) < FAR_SIDECAR_TILES ) {
        return false;
    }
    out.terrain.resize( FAR_SIDECAR_TILES );
    for( size_t i = 0; i < FAR_SIDECAR_TILES; ++i ) {
        const uint8_t index = *in.at++;
        if( index >= palette_size ) {
            return false;
        }
        out.terrain[i] = palette[index];
    }
    uint16_t grade_count;
    if( !in.u16( grade_count ) || grade_count > FAR_SIDECAR_TILES ) {
        return false;
    }
    if( grade_count > 0 ) {
        out.grades.assign( FAR_SIDECAR_TILES, graded_surface{ std::numeric_limits<int>::min(), 0 } );
        for( uint16_t i = 0; i < grade_count; ++i ) {
            uint8_t tile;
            int32_t centimetres;
            int32_t built_at;
            if( !in.u8( tile ) || !in.i32( centimetres ) || !in.i32( built_at ) ) {
                return false;
            }
            if( tile >= FAR_SIDECAR_TILES ) {
                return false;
            }
            out.grades[tile] = graded_surface{ centimetres, built_at };
        }
    }
    return true;
}

static std::filesystem::path far_sidecar_path( const tripoint_abs_omt &om_addr )
{
    try {
        // One file per column, so it lives with the column's ground level data
        // whichever level asked for it.
        const cata_path dirname = MAPBUFFER.find_dirname( tripoint_abs_omt( om_addr.xy(), 0 ) );
        return dirname.get_unrelative_path() / std::filesystem::u8path(
                   std::to_string( om_addr.x() ) + "." + std::to_string( om_addr.y() ) + ".far" );
    } catch( const std::exception & ) {
        // No bound map storage: the caller treats an empty path as "no sidecar".
        return {};
    }
}

// Reads a column's sidecar payload. False when there is none or it is unusable.
bool far_sidecar_read( const tripoint_abs_omt &om_addr, std::vector<uint8_t> &payload,
                       uint64_t &hash )
{
    const std::filesystem::path path = far_sidecar_path( om_addr );
    if( path.empty() ) {
        return false;
    }
    std::ifstream in( path, std::ios::binary );
    if( !in ) {
        return false;
    }
    const std::string file( ( std::istreambuf_iterator<char>( in ) ),
                            std::istreambuf_iterator<char>() );
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>( file.data() );
    if( file.size() <= FAR_SIDECAR_HEADER ||
        !std::equal( FAR_SIDECAR_MAGIC.begin(), FAR_SIDECAR_MAGIC.end(), bytes ) ) {
        return false;
    }
    far_sidecar_reader header{ bytes + FAR_SIDECAR_MAGIC.size(), bytes + file.size() };
    uint32_t x;
    uint32_t y;
    uint32_t raw_size;
    if( !header.u32( x ) || !header.u32( y ) || !header.u32( raw_size ) ) {
        return false;
    }
    if( x != static_cast<uint32_t>( om_addr.x() ) || y != static_cast<uint32_t>( om_addr.y() ) ||
        raw_size == 0 || raw_size > FAR_SIDECAR_MAX_RAW ) {
        return false;
    }
    payload.resize( raw_size );
    const size_t decoded = ZSTD_decompress( payload.data(), payload.size(), header.at,
                                            static_cast<size_t>( header.end - header.at ) );
    if( ZSTD_isError( decoded ) || decoded != raw_size ) {
        return false;
    }
    hash = far_sidecar_hash( payload );
    return true;
}

// Writes a column's sidecar through a temporary file, so a reader never sees a
// half-written one.
bool far_sidecar_write( const tripoint_abs_omt &om_addr, const std::vector<uint8_t> &payload )
{
    const std::filesystem::path path = far_sidecar_path( om_addr );
    if( path.empty() ) {
        return false;
    }
    std::vector<uint8_t> compressed( ZSTD_compressBound( payload.size() ) );
    const size_t size = ZSTD_compress( compressed.data(), compressed.size(), payload.data(),
                                       payload.size(), 3 );
    if( ZSTD_isError( size ) ) {
        return false;
    }
    std::vector<uint8_t> file;
    file.reserve( FAR_SIDECAR_HEADER + size );
    file.insert( file.end(), FAR_SIDECAR_MAGIC.begin(), FAR_SIDECAR_MAGIC.end() );
    far_sidecar_put_u32( file, static_cast<uint32_t>( om_addr.x() ) );
    far_sidecar_put_u32( file, static_cast<uint32_t>( om_addr.y() ) );
    far_sidecar_put_u32( file, static_cast<uint32_t>( payload.size() ) );
    file.insert( file.end(), compressed.begin(),
                 compressed.begin() + static_cast<std::ptrdiff_t>( size ) );
    std::error_code ec;
    std::filesystem::create_directories( path.parent_path(), ec );
    std::filesystem::path temp = path;
    temp += std::filesystem::u8path( ".tmp" );
    {
        std::ofstream out( temp, std::ios::binary | std::ios::trunc );
        if( !out ) {
            return false;
        }
        out.write( reinterpret_cast<const char *>( file.data() ),
                   static_cast<std::streamsize>( file.size() ) );
        if( !out ) {
            return false;
        }
    }
    std::filesystem::rename( temp, path, ec );
    if( ec ) {
        std::filesystem::remove( temp, ec );
        return false;
    }
    return true;
}
// ---- end far snapshot sidecar ---------------------------------------------


} // namespace render3d::detail

#endif // TILES
