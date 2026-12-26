#include "domains/systems/cata_utility.h"

#include <zconf.h>
#include <array>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/ofstream_wrapper.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "zlib.h"
#include "domains/systems/zzip.h"
#include "domains/systems/zzip_stack.h"
#include "sim/session/save_writer_port.h"

void write_to_file( const std::string &path, const std::function<void( std::ostream & )> &writer )
{
    if( ccb::domains::savegame::ISaveWriterPort *const sink =
            ccb::domains::savegame::active_async_file_sink() ) {
        std::ostringstream ss;
        writer( ss );
        if( !sink->enqueue_file_write(
                std::filesystem::u8path( path ),
                std::make_shared<std::string>( std::move( ss ).str() ), true ) ) {
            throw std::runtime_error( "Failed to enqueue async write to \"" + path + "\"" );
        }
        return;
    }
    // Any of the below may throw. ofstream_wrapper will clean up the temporary path on its own.
    ofstream_wrapper fout( std::filesystem::u8path( path ), std::ios::binary );
    writer( fout.stream() );
    fout.close();
}

bool write_to_file( const std::string &path, const std::function<void( std::ostream & )> &writer,
                    const char *const fail_message )
{
    try {
        write_to_file( path, writer );
        return true;

    } catch( const std::exception &err ) {
        if( fail_message ) {
            const std::string msg =
                string_format( _( "Failed to write %1$s to \"%2$s\": %3$s" ),
                               fail_message, path, err.what() );
            if( test_mode ) {
                DebugLog( D_ERROR, DC_ALL ) << msg;
            } else {
                ccb::sim::prompts::notify_gameplay_popup( "cata_utility::write_to_file_str", msg );
            }
        }
        return false;
    }
}

void write_to_file( const cata_path &path, const std::function<void( std::ostream & )> &writer )
{
    if( ccb::domains::savegame::ISaveWriterPort *const sink =
            ccb::domains::savegame::active_async_file_sink() ) {
        std::ostringstream ss;
        writer( ss );
        if( !sink->enqueue_file_write(
                path.get_unrelative_path(),
                std::make_shared<std::string>( std::move( ss ).str() ), true ) ) {
            throw std::runtime_error( "Failed to enqueue async write to \"" +
                                      path.generic_u8string() + "\"" );
        }
        return;
    }
    // Any of the below may throw. ofstream_wrapper will clean up the temporary path on its own.
    ofstream_wrapper fout( path.get_unrelative_path(), std::ios::binary );
    writer( fout.stream() );
    fout.close();
}

bool write_to_file( const cata_path &path, const std::function<void( std::ostream & )> &writer,
                    const char *const fail_message )
{
    try {
        write_to_file( path, writer );
        return true;

    } catch( const std::exception &err ) {
        if( fail_message ) {
            const std::string msg =
                string_format( _( "Failed to write %1$s to \"%2$s\": %3$s" ),
                               fail_message, path.generic_u8string(), err.what() );
            if( test_mode ) {
                DebugLog( D_ERROR, DC_ALL ) << msg;
            } else {
                ccb::sim::prompts::notify_gameplay_popup( "cata_utility::write_to_file_str", msg );
            }
        }
        return false;
    }
}

ofstream_wrapper::ofstream_wrapper( const std::filesystem::path &path,
                                    const std::ios::openmode mode )
    : path( path )

{
    open( mode );
}

ofstream_wrapper::~ofstream_wrapper()
{
    if( !file_stream.is_open() ) {
        return;
    }
    try {
        file_stream.close();
    } catch( ... ) {
        // ignored in destructor
    }
    std::error_code error;
    std::filesystem::remove( temp_path, error );
}

std::istream &safe_getline( std::istream &ins, std::string &str )
{
    str.clear();
    std::istream::sentry se( ins, true );
    std::streambuf *sb = ins.rdbuf();

    while( true ) {
        int c = sb->sbumpc();
        switch( c ) {
            case '\n':
                return ins;
            case '\r':
                if( sb->sgetc() == '\n' ) {
                    sb->sbumpc();
                }
                return ins;
            case EOF:
                if( str.empty() ) {
                    ins.setstate( std::ios::eofbit );
                }
                return ins;
            default:
                str += static_cast<char>( c );
        }
    }
}

namespace
{

std::string read_compressed_file_to_string( std::istream &fin )
{
    std::string outstring;

    std::ostringstream deflated_contents_stream;
    std::string str;

    deflated_contents_stream << fin.rdbuf();
    str = deflated_contents_stream.str();

    z_stream zs;
    memset( &zs, 0, sizeof( zs ) );

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
    if( inflateInit2( &zs, MAX_WBITS | 16 ) != Z_OK ) {
#pragma GCC diagnostic pop
        throw std::runtime_error( "inflateInit failed while decompressing." );
    }

    zs.next_in = reinterpret_cast<unsigned char *>( const_cast<char *>( str.data() ) );
    zs.avail_in = str.size();

    int ret;
    std::array<char, 32768> outbuffer;

    // get the decompressed bytes blockwise using repeated calls to inflate
    do {
        zs.next_out = reinterpret_cast<Bytef *>( outbuffer.data() );
        zs.avail_out = sizeof( outbuffer );

        ret = inflate( &zs, 0 );

        if( outstring.size() < static_cast<size_t>( zs.total_out ) ) {
            outstring.append( outbuffer.data(),
                              zs.total_out - outstring.size() );
        }

    } while( ret == Z_OK );

    const std::string error_message = zs.msg ? zs.msg : "incomplete compressed data";
    inflateEnd( &zs );

    if( ret != Z_STREAM_END ) { // an error occurred that was not EOF
        std::ostringstream oss;
        oss << "Exception during zlib decompression: (" << ret << ") "
            << error_message;
        throw std::runtime_error( oss.str() );
    }
    return outstring;
}

} // namespace

bool read_from_file( const cata_path &path, const std::function<void( std::istream & )> &reader )
{
    return read_from_file( path.get_unrelative_path(), reader );
}

bool read_from_file( const std::filesystem::path &path,
                     const std::function<void( std::istream & )> &reader )
{
    std::unique_ptr<std::istream> finp = read_maybe_compressed_file( path );
    if( !finp ) {
        return false;
    }
    try {
        reader( *finp );
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), path.generic_u8string().c_str(), err.what() );
        return false;
    }
    return true;
}

bool read_from_file( const std::string &path, const std::function<void( std::istream & )> &reader )
{
    return read_from_file( std::filesystem::u8path( path ), reader );
}

std::unique_ptr<std::istream> read_maybe_compressed_file( const std::string &path )
{
    return read_maybe_compressed_file( std::filesystem::u8path( path ) );
}

static bool is_gzipped( std::ifstream &fin )
{
    // (byte1 == 0x1f) && (byte2 == 0x8b)
    std::array<char, 2> header{};
    fin.read( header.data(), 2 );
    const bool gzipped = fin.gcount() == 2 && header[0] == '\x1f' && header[1] == '\x8b';
    fin.clear();
    fin.seekg( 0, std::ios::beg ); // reset read position
    if( !fin ) {
        throw std::runtime_error( "seeking file failed" );
    }

    return gzipped;
}

std::unique_ptr<std::istream> read_maybe_compressed_file( const std::filesystem::path &path )
{
    try {
        std::ifstream fin( native_file_path( path ), std::ios::binary );
        if( !fin ) {
            throw std::runtime_error( "opening file failed" );
        }

        if( is_gzipped( fin ) ) {
            std::string outstring = read_compressed_file_to_string( fin );
            std::stringstream inflated_contents_stream;
            inflated_contents_stream.write( outstring.data(), outstring.size() );
            return std::make_unique<std::stringstream>( std::move( inflated_contents_stream ) );
        } else {
            return std::make_unique<std::ifstream>( std::move( fin ) );
        }
        if( fin.bad() ) {
            throw std::runtime_error( "reading file failed" );
        }

    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), path.generic_u8string().c_str(), err.what() );
    }
    return nullptr;
}

std::unique_ptr<std::istream> read_maybe_compressed_file( const cata_path &path )
{
    return read_maybe_compressed_file( path.get_unrelative_path() );
}

std::optional<std::string> read_whole_file( const std::string &path )
{
    return read_whole_file( std::filesystem::u8path( path ) );
}

std::optional<std::string> read_whole_file( const std::filesystem::path &path )
{
    std::string outstring;
    try {
        std::ifstream fin( native_file_path( path ), std::ios::binary );
        if( !fin ) {
            throw std::runtime_error( "opening file failed" );
        }

        if( is_gzipped( fin ) ) {
            outstring = read_compressed_file_to_string( fin );
        } else {
            fin.seekg( 0, std::ios_base::end );
            const std::streamoff size = fin.tellg();
            if( size < 0 ) {
                throw std::runtime_error( "determining file size failed" );
            }
            fin.seekg( 0 );
            if( !fin ) {
                throw std::runtime_error( "seeking file failed" );
            }

            outstring.resize( size );
            fin.read( outstring.data(), size );
            if( !fin || fin.gcount() != size ) {
                throw std::runtime_error( "reading file failed" );
            }
        }
        if( fin.bad() ) {
            throw std::runtime_error( "reading file failed" );
        }

        return std::optional<std::string>( std::move( outstring ) );
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), path.generic_u8string().c_str(), err.what() );
    }
    return std::nullopt;
}

std::optional<std::string> read_whole_file( const cata_path &path )
{
    return read_whole_file( path.get_unrelative_path() );
}

bool read_from_file_json( const cata_path &path,
                          const std::function<void( const JsonValue & )> &reader )
{
    try {
        JsonValue jo = json_loader::from_path( path );
        reader( jo );
        return true;
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), path.generic_u8string().c_str(),
                  err.what() );
        return false;
    }
}

bool read_from_file_optional( const std::string &path,
                              const std::function<void( std::istream & )> &reader )
{
    // Note: slight race condition here, but we'll ignore it. Worst case: the file
    // exists and got removed before reading it -> reading fails with a message
    // Or file does not exists, than everything works fine because it's optional anyway.
    return file_exist( path ) && read_from_file( path, reader );
}

bool read_from_file_optional( const std::filesystem::path &path,
                              const std::function<void( std::istream & )> &reader )
{
    // Note: slight race condition here, but we'll ignore it. Worst case: the file
    // exists and got removed before reading it -> reading fails with a message
    // Or file does not exists, than everything works fine because it's optional anyway.
    return file_exist( path ) && read_from_file( path, reader );
}

bool read_from_file_optional( const cata_path &path,
                              const std::function<void( std::istream & )> &reader )
{
    return read_from_file_optional( path.get_unrelative_path(), reader );
}

bool read_from_file_optional_json( const cata_path &path,
                                   const std::function<void( const JsonValue & )> &reader )
{
    return file_exist( path.get_unrelative_path() ) && read_from_file_json( path, reader );
}

bool read_from_zzip_optional( const zzip &z,
                              const std::filesystem::path &file,
                              const std::function<void( std::string_view )> &reader )
{
    try {
        if( !z.has_file( file ) ) {
            return false;
        }
        std::vector<std::byte> file_data = z.get_file( file );
        std::string_view sv{ reinterpret_cast<const char *>( file_data.data() ), file_data.size() };
        reader( sv );
        return true;
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), file.generic_u8string().c_str(),
                  err.what() );
        return false;
    }
}

bool read_from_zzip_optional( const std::shared_ptr<zzip_stack> &z,
                              const std::filesystem::path &file,
                              const std::function<void( std::string_view )> &reader )
{
    try {
        if( !z || !z->has_file( file ) ) {
            return false;
        }
        std::vector<std::byte> file_data = z->get_file( file );
        std::string_view sv{ reinterpret_cast<const char *>( file_data.data() ), file_data.size() };
        reader( sv );
        return true;
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), file.generic_u8string().c_str(),
                  err.what() );
        return false;
    }
}
