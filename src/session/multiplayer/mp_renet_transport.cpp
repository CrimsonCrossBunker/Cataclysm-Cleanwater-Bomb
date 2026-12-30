#include "session/multiplayer/mp_renet_transport.h"
#include "session/multiplayer/mp_renet_transport_internal.h"

#include <algorithm>
#include <limits>
#include <mutex>
#include <utility>

namespace cata_mp
{
namespace
{
size_t skip_json_ws( const std::string &json, size_t pos )
{
    while( pos < json.size() && ( json[pos] == ' ' || json[pos] == '\n' ||
                                  json[pos] == '\r' || json[pos] == '\t' ) ) {
        ++pos;
    }
    return pos;
}

bool read_json_string( const std::string &json, size_t &pos, std::string &out )
{
    out.clear();
    while( pos < json.size() ) {
        const char ch = json[pos++];
        if( ch == '"' ) {
            return true;
        }
        if( ch != '\\' ) {
            out.push_back( ch );
            continue;
        }
        if( pos >= json.size() ) {
            return false;
        }
        const char esc = json[pos++];
        if( esc == 'b' ) {
            out.push_back( '\b' );
        } else if( esc == 'f' ) {
            out.push_back( '\f' );
        } else if( esc == 'n' ) {
            out.push_back( '\n' );
        } else if( esc == 'r' ) {
            out.push_back( '\r' );
        } else if( esc == 't' ) {
            out.push_back( '\t' );
        } else if( esc == 'u' ) {
            pos = std::min( json.size(), pos + 4 );
        } else {
            out.push_back( esc );
        }
    }
    return false;
}
} // namespace

namespace internal_renet_split
{
std::string json_get_str( const std::string &json, const std::string &key )
{
    size_t pos = 0;
    int depth = 0;
    while( pos < json.size() ) {
        const char ch = json[pos];
        if( ch == '"' ) {
            ++pos;
            std::string name;
            if( !read_json_string( json, pos, name ) ) {
                return {};
            }
            if( depth != 1 || name != key ) {
                continue;
            }
            pos = skip_json_ws( json, pos );
            if( pos >= json.size() || json[pos] != ':' ) {
                continue;
            }
            pos = skip_json_ws( json, pos + 1 );
            if( pos >= json.size() || json[pos] != '"' ) {
                return {};
            }
            ++pos;
            std::string value;
            return read_json_string( json, pos, value ) ? value : std::string();
        }
        depth += ( ch == '{' || ch == '[' ) ? 1 : ( ( ch == '}' || ch == ']' ) ? -1 : 0 );
        ++pos;
    }
    return {};
}
} // namespace internal_renet_split

bool renet_context::impl::start_host( const std::string &bind_addr )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( !ensure_loaded_locked() ) {
        return false;
    }
    if( api_.start_host( runtime_, bind_addr.c_str() ) == 0 ) {
        last_error_cache_ = fetch_last_error_locked();
        return false;
    }
    return true;
}

bool renet_context::impl::start_client( const std::string &server_addr, uint64_t client_id )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( !ensure_loaded_locked() ) {
        return false;
    }
    if( api_.start_client( runtime_, server_addr.c_str(), client_id ) == 0 ) {
        last_error_cache_ = fetch_last_error_locked();
        return false;
    }
    return true;
}

void renet_context::impl::stop()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ != nullptr && api_.stop != nullptr ) {
        api_.stop( runtime_ );
    }
}

void renet_context::impl::pump()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ != nullptr && api_.pump != nullptr ) {
        api_.pump( runtime_ );
    }
}

renet_status renet_context::impl::status()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    renet_status out;
    if( runtime_ == nullptr || api_.status == nullptr ) {
        return out;
    }
    const CcbCoopTransportStatus raw = api_.status( runtime_ );
    out.mode = raw.mode;
    out.running = raw.running != 0;
    out.connected = raw.connected != 0;
    out.peer_count = raw.peer_count;
    return out;
}

bool renet_context::impl::send( uint64_t peer_id, renet_channel channel,
                                const std::string &payload )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( payload.size() > std::numeric_limits<uint32_t>::max() || !ensure_loaded_locked() ) {
        return false;
    }
    const auto *data = reinterpret_cast<const uint8_t *>( payload.data() );
    const uint8_t ok = api_.send( runtime_, peer_id, static_cast<uint8_t>( channel ), data,
                                  static_cast<uint32_t>( payload.size() ) );
    if( ok == 0 ) {
        last_error_cache_ = fetch_last_error_locked();
    }
    return ok != 0;
}

renet_mutation_queue_status renet_context::impl::mutation_enqueue_batch( uint32_t seq,
        uint32_t grant_seq, const std::vector<std::string> &packets )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( packets.empty() || !ensure_loaded_locked() || api_.mutation_enqueue_batch == nullptr ) {
        return {};
    }
    std::vector<CcbCoopStringSlice> slices;
    slices.reserve( packets.size() );
    for( const std::string &packet : packets ) {
        slices.push_back( CcbCoopStringSlice {
            internal_renet_split::bytes_or_null( packet ),
            internal_renet_split::size32( packet )
        } );
    }
    return internal_renet_split::to_mutation_status( api_.mutation_enqueue_batch(
                runtime_, seq, grant_seq, slices.data(),
                static_cast<uint32_t>( slices.size() ) ) );
}

renet_mutation_queue_status renet_context::impl::mutation_ack( uint32_t seq )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( !ensure_loaded_locked() || api_.mutation_ack == nullptr ) {
        return {};
    }
    return internal_renet_split::to_mutation_status( api_.mutation_ack( runtime_, seq ) );
}

renet_mutation_queue_status renet_context::impl::mutation_status()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ == nullptr || api_.mutation_status == nullptr ) {
        return {};
    }
    return internal_renet_split::to_mutation_status( api_.mutation_status( runtime_ ) );
}

std::vector<renet_packet> renet_context::impl::drain( uint32_t max_packets )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    std::vector<renet_packet> out;
    if( runtime_ == nullptr || api_.drain == nullptr || api_.free_batch == nullptr ) {
        return out;
    }
    CcbCoopIncomingBatch batch = api_.drain( runtime_, max_packets );
    out.reserve( batch.count );
    for( uint32_t i = 0; i < batch.count; ++i ) {
        const CcbCoopIncomingPacket &packet = batch.packets[i];
        renet_packet converted;
        converted.peer_id = packet.peer_id;
        converted.channel = to_channel( packet.channel );
        if( packet.data != nullptr && packet.len != 0 ) {
            converted.payload.assign( reinterpret_cast<const char *>( packet.data ),
                                      packet.len );
        }
        out.push_back( std::move( converted ) );
    }
    api_.free_batch( batch );
    return out;
}

std::string renet_context::impl::last_error()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ == nullptr || api_.last_error == nullptr || api_.free_bytes == nullptr ) {
        return last_error_cache_;
    }
    last_error_cache_ = fetch_last_error_locked();
    return last_error_cache_;
}

std::vector<uint64_t> renet_context::impl::connected_peers()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ == nullptr ) {
        return {};
    }
    return internal_renet_split::parse_u64_json_list(
               consume_bytes_locked( api_.peers_json( runtime_ ) ) );
}

void renet_context::impl::disconnect_peer( uint64_t peer )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ != nullptr ) {
        api_.disconnect_peer( runtime_, peer );
    }
}

std::string renet_context::impl::stats_json()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ == nullptr || api_.stats_json == nullptr || api_.free_bytes == nullptr ) {
        return std::string();
    }
    return consume_bytes_locked( api_.stats_json( runtime_ ) );
}

std::vector<std::string> renet_context::impl::delta_packetize_object_array(
    const std::string &type, const std::string &array_member,
    const std::string &array_json, const std::string &common_fields,
    const std::string &extra_fields, uint32_t max_packet_bytes )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( !ensure_loaded_locked() || api_.delta_packetize_object_array == nullptr ||
        api_.free_bytes == nullptr ) {
        return {};
    }
    CcbCoopByteBuffer bytes = api_.delta_packetize_object_array(
                                  internal_renet_split::bytes_or_null( type ), internal_renet_split::size32( type ),
                                  internal_renet_split::bytes_or_null( array_member ), internal_renet_split::size32( array_member ),
                                  internal_renet_split::bytes_or_null( array_json ), internal_renet_split::size32( array_json ),
                                  internal_renet_split::bytes_or_null( common_fields ), internal_renet_split::size32( common_fields ),
                                  internal_renet_split::bytes_or_null( extra_fields ), internal_renet_split::size32( extra_fields ),
                                  max_packet_bytes );
    return internal_renet_split::split_newline_packets( consume_bytes_locked( bytes ) );
}

std::string renet_context::impl::consume_bytes_locked( CcbCoopByteBuffer bytes )
{
    std::string out;
    if( bytes.data != nullptr && bytes.len != 0 ) {
        out.assign( reinterpret_cast<const char *>( bytes.data ), bytes.len );
    }
    api_.free_bytes( bytes );
    return out;
}

std::string renet_context::impl::fetch_last_error_locked()
{
    if( runtime_ == nullptr || api_.last_error == nullptr || api_.free_bytes == nullptr ) {
        return last_error_cache_;
    }
    std::string out = consume_bytes_locked( api_.last_error( runtime_ ) );
    return out.empty() ? last_error_cache_ : out;
}

renet_channel renet_context::impl::to_channel( uint8_t channel )
{
    switch( channel ) {
        case 0:
            return renet_channel::unreliable;
        case 1:
            return renet_channel::reliable_unordered;
        case 3:
            return renet_channel::reliable_bulk;
        case 2:
        default:
            return renet_channel::reliable_ordered;
    }
}

renet_context::renet_context() : impl_( std::make_unique<impl>() ) {}
renet_context::~renet_context() = default;

renet_context::impl &renet_context::state()
{
    return *impl_;
}

void renet_context::reset()
{
    impl_->reset();
}

bool renet_context::available()
{
    return state().available();
}

std::vector<uint64_t> renet_context::connected_peers()
{
    return state().connected_peers();
}

void renet_context::disconnect_peer( uint64_t peer )
{
    state().disconnect_peer( peer );
}

bool renet_context::start_host( const std::string &bind_addr )
{
    return state().start_host( bind_addr );
}

bool renet_context::start_client( const std::string &server_addr, uint64_t client_id )
{
    return state().start_client( server_addr, client_id );
}

void renet_context::stop()
{
    state().stop();
}

void renet_context::pump()
{
    state().pump();
}

renet_status renet_context::status()
{
    return state().status();
}

bool renet_context::send( uint64_t peer_id, renet_channel channel, const std::string &payload )
{
    return state().send( peer_id, channel, payload );
}

renet_mutation_queue_status renet_context::mutation_enqueue_batch( uint32_t seq, uint32_t grant_seq,
        const std::vector<std::string> &packets )
{
    return state().mutation_enqueue_batch( seq, grant_seq, packets );
}

renet_mutation_queue_status renet_context::mutation_ack( uint32_t seq )
{
    return state().mutation_ack( seq );
}

renet_mutation_queue_status renet_context::mutation_status()
{
    return state().mutation_status();
}

std::vector<renet_packet> renet_context::drain( uint32_t max_packets )
{
    return state().drain( max_packets );
}

std::string renet_context::last_error()
{
    return state().last_error();
}

std::string renet_context::stats_json()
{
    return state().stats_json();
}

std::vector<std::string> renet_context::delta_packetize_object_array( const std::string &type,
        const std::string &array_member, const std::string &array_json,
        const std::string &common_fields, const std::string &extra_fields,
        uint32_t max_packet_bytes )
{
    return state().delta_packetize_object_array( type, array_member, array_json,
            common_fields, extra_fields, max_packet_bytes );
}

renet_channel renet_channel_for_payload( const std::string &payload )
{
    const std::string type = internal_renet_split::json_get_str( payload, "type" );
    const std::string action = internal_renet_split::json_get_str( payload, "action" );
    if( type == "ping" || type == "pong" ) {
        return renet_channel::unreliable;
    }
    if( type == "chat" || type == "visual_event" || type == "sfx" ||
        type == "activity_progress" || type == "debug" || type == "stats" ||
        action == "chat" || action == "visual_event" || action == "sfx" ||
        action == "shout" || action == "high_five" ) {
        return renet_channel::reliable_unordered;
    }
    return renet_channel::reliable_ordered;
}

} // namespace cata_mp
