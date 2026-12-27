#include "session/multiplayer/mp_protocol.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <set>
#include <sstream>
#include <zstd/zstd.h>

#include "domains/systems/json.h"

namespace cata_mp
{
namespace
{
constexpr size_t max_packet_bytes = 8 * 1024 * 1024;
constexpr size_t max_handshake_bytes = 65536;

uint32_t rotr32( uint32_t v, unsigned n ) noexcept
{
    return ( v >> n ) | ( v << ( 32 - n ) );
}

void sha256_transform( std::array<uint32_t, 8> &state, const uint8_t block[64] ) noexcept
{
    static constexpr std::array<uint32_t, 64> k = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    uint32_t w[64];
    for( int i = 0; i < 16; ++i ) {
        w[i] = ( static_cast<uint32_t>( block[i * 4] ) << 24 ) |
               ( static_cast<uint32_t>( block[i * 4 + 1] ) << 16 ) |
               ( static_cast<uint32_t>( block[i * 4 + 2] ) << 8 ) |
               static_cast<uint32_t>( block[i * 4 + 3] );
    }
    for( int i = 16; i < 64; ++i ) {
        const uint32_t s0 = rotr32( w[i - 15], 7 ) ^ rotr32( w[i - 15], 18 ) ^ ( w[i - 15] >> 3 );
        const uint32_t s1 = rotr32( w[i - 2], 17 ) ^ rotr32( w[i - 2], 19 ) ^ ( w[i - 2] >> 10 );
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for( int i = 0; i < 64; ++i ) {
        const uint32_t S1 = rotr32( e, 6 ) ^ rotr32( e, 11 ) ^ rotr32( e, 25 );
        const uint32_t ch = ( e & f ) ^ ( ( ~e ) & g );
        const uint32_t t1 = h + S1 + ch + k[i] + w[i];
        const uint32_t S0 = rotr32( a, 2 ) ^ rotr32( a, 13 ) ^ rotr32( a, 22 );
        const uint32_t maj = ( a & b ) ^ ( a & c ) ^ ( b & c );
        const uint32_t t2 = S0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

std::string sha256_hex( const std::vector<uint8_t> &bytes )
{
    std::array<uint32_t, 8> state = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    std::vector<uint8_t> padded = bytes;
    const uint64_t bit_len = static_cast<uint64_t>( bytes.size() ) * 8ULL;
    padded.push_back( 0x80 );
    while( padded.size() % 64 != 56 ) {
        padded.push_back( 0 );
    }
    for( int shift = 56; shift >= 0; shift -= 8 ) {
        padded.push_back( static_cast<uint8_t>( ( bit_len >> shift ) & 0xffu ) );
    }
    for( size_t offset = 0; offset < padded.size(); offset += 64 ) {
        sha256_transform( state, padded.data() + offset );
    }
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve( 64 );
    for( const uint32_t word : state ) {
        for( int shift = 28; shift >= 0; shift -= 4 ) {
            out.push_back( hex[( word >> shift ) & 0xfu] );
        }
    }
    return out;
}

bool parse_handshake_member( TextJsonIn &reader, const std::string &name, handshake_message &out )
{
    static const std::set<std::string> string_fields = {
        "type", "name", "password", "version", "world", "host_name", "message",
        "transport", "player_id", "resume_secret", "world_id", "content_hash",
        "code", "reason"
    };
    if( string_fields.count( name ) ) {
        out.fields.emplace( name, reader.get_string() );
        return true;
    }
    if( name == "protocol_version" || name == "max_players" ) {
        if( !reader.test_int() ) {
            return false;
        }
        const int val = reader.get_int();
        if( name == "protocol_version" ) {
            out.protocol_version = val;
        } else {
            out.max_players = val;
        }
        return true;
    }
    if( name == "host_has_avatar" || name == "resumed" ) {
        if( !reader.test_bool() ) {
            return false;
        }
        const bool val = reader.get_bool();
        if( name == "host_has_avatar" ) {
            out.host_has_avatar = val;
        } else {
            out.resumed = val;
        }
        return true;
    }
    if( name == "seq" || name == "host_ms" ) {
        if( !reader.test_int() ) {
            return false;
        }
        const uint64_t val = reader.get_uint64();
        if( name == "seq" ) {
            out.seq = val;
        } else {
            out.host_ms = val;
        }
        return true;
    }
    if( name == "mods" ) {
        if( !reader.test_array() ) {
            return false;
        }
        out.has_mods = true;
        out.mods.clear();
        reader.start_array();
        while( !reader.end_array() ) {
            out.mods.push_back( reader.get_string() );
        }
        return true;
    }
    reader.skip_value();
    return true;
}
} // namespace

const char *reject_code_str( reject_code code ) noexcept
{
    switch( code ) {
        case reject_code::protocol_mismatch:
            return "protocol_mismatch";
        case reject_code::version_mismatch:
            return "version_mismatch";
        case reject_code::mod_mismatch:
            return "mod_mismatch";
        case reject_code::wrong_password:
            return "wrong_password";
        case reject_code::world_mismatch:
            return "world_mismatch";
        case reject_code::server_full:
            return "server_full";
        case reject_code::invalid_credentials:
            return "invalid_credentials";
        case reject_code::duplicate_session:
            return "duplicate_session";
    }
    return "protocol_mismatch";
}

std::optional<reject_code> parse_reject_code( const std::string &code ) noexcept
{
    if( code == "protocol_mismatch" ) {
        return reject_code::protocol_mismatch;
    } else if( code == "version_mismatch" ) {
        return reject_code::version_mismatch;
    } else if( code == "mod_mismatch" ) {
        return reject_code::mod_mismatch;
    } else if( code == "wrong_password" ) {
        return reject_code::wrong_password;
    } else if( code == "world_mismatch" ) {
        return reject_code::world_mismatch;
    } else if( code == "server_full" ) {
        return reject_code::server_full;
    } else if( code == "invalid_credentials" ) {
        return reject_code::invalid_credentials;
    } else if( code == "duplicate_session" ) {
        return reject_code::duplicate_session;
    }
    return std::nullopt;
}

std::string build_reject_json( reject_code code, const std::string &reason )
{
    std::string out;
    JsonOut writer( out );
    writer.start_object();
    writer.member( "type", "reject" );
    writer.member( "code", reject_code_str( code ) );
    writer.member( "reason", reason );
    writer.end_object();
    return out;
}

std::string compute_content_hash( const std::vector<std::string> &ordered_mods )
{
    std::vector<uint8_t> buf;
    static constexpr char prefix[] = "ccb-mods-v1";
    buf.insert( buf.end(), prefix, prefix + sizeof( prefix ) );
    for( const std::string &mod : ordered_mods ) {
        const uint32_t len = static_cast<uint32_t>( mod.size() );
        buf.push_back( static_cast<uint8_t>( ( len >> 24 ) & 0xffu ) );
        buf.push_back( static_cast<uint8_t>( ( len >> 16 ) & 0xffu ) );
        buf.push_back( static_cast<uint8_t>( ( len >> 8 ) & 0xffu ) );
        buf.push_back( static_cast<uint8_t>( len & 0xffu ) );
        buf.insert( buf.end(), mod.begin(), mod.end() );
    }
    return sha256_hex( buf );
}

bool read_handshake_message( const std::string &wire, handshake_message &out )
{
    out = {};
    if( wire.size() > max_handshake_bytes ) {
        return false;
    }
    try {
        std::istringstream input( wire );
        TextJsonIn reader( input );
        std::set<std::string> seen;
        reader.start_object();
        while( !reader.end_object() ) {
            const std::string name = reader.get_member_name();
            if( !seen.insert( name ).second || !parse_handshake_member( reader, name, out ) ) {
                out = {};
                return false;
            }
        }
        input >> std::ws;
        if( !input.eof() || out.fields["type"].empty() ) {
            out = {};
            return false;
        }
        return true;
    } catch( const JsonError & ) {
        out = {};
        return false;
    }
}

bool read_handshake( const std::string &wire, std::map<std::string, std::string> &fields )
{
    fields.clear();
    handshake_message msg;
    if( !read_handshake_message( wire, msg ) ) {
        return false;
    }
    fields = std::move( msg.fields );
    return true;
}

bool is_state_sync_message( const std::string &wire )
{
    if( wire.size() > max_packet_bytes ) {
        return false;
    }
    try {
        std::istringstream input( wire );
        TextJsonIn reader( input );
        std::string type;
        std::string action;
        std::set<std::string> seen;
        reader.start_object();
        while( !reader.end_object() ) {
            const std::string name = reader.get_member_name();
            if( !seen.insert( name ).second ) {
                return false;
            }
            if( name == "type" ) {
                type = reader.get_string();
            } else if( name == "action" ) {
                action = reader.get_string();
            } else {
                reader.skip_value();
            }
        }
        input >> std::ws;
        if( !input.eof() ) {
            return false;
        }
        if( !action.empty() ) {
            return ( type.empty() || type == "action" ) &&
                   ( action == "activity_start" || action == "activity_end" ||
                     action == "save_request" || action == "session_ending" );
        }
        return type == "note_sync" || type == "chat" || type == "templates_list";
    } catch( const JsonError & ) {
        return false;
    }
}

std::string wire_quote( const std::string &text )
{
    std::string output;
    JsonOut writer( output );
    writer.write( text );
    return output;
}

std::string version_commit_id( const std::string &version )
{
    return version.substr( 0, std::min( version.find( "-dirty" ), version.find( '+' ) ) );
}

std::string encode_game_packet( const std::string &json )
{
    if( json.empty() || json.size() > max_packet_bytes ) {
        return {};
    }
    if( json.size() < 512 ) {
        return json;
    }
    std::string compressed( ZSTD_compressBound( json.size() ), '\0' );
    const size_t size = ZSTD_compress( compressed.data(), compressed.size(),
                                       json.data(), json.size(), 3 );
    if( ZSTD_isError( size ) || size >= json.size() ) {
        return json;
    }
    compressed.resize( size );
    return compressed;
}

bool decode_game_packet( const std::string &packet, std::string &json )
{
    json.clear();
    if( packet.empty() || packet.size() > max_packet_bytes ) {
        return false;
    }
    if( packet.compare( 0, 4, "\x28\xb5\x2f\xfd", 4 ) != 0 ) {
        json = packet;
        return true;
    }
    const auto size = ZSTD_getFrameContentSize( packet.data(), packet.size() );
    if( size == ZSTD_CONTENTSIZE_UNKNOWN || size == ZSTD_CONTENTSIZE_ERROR ||
        size > max_packet_bytes ) {
        return false;
    }
    json.resize( size );
    const size_t decoded = ZSTD_decompress( json.data(), json.size(), packet.data(), packet.size() );
    if( ZSTD_isError( decoded ) || decoded != size ) {
        json.clear();
        return false;
    }
    return true;
}
} // namespace cata_mp
