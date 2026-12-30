#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_renet_transport.h"
#include "session/multiplayer/mp_server.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

// json.cpp's diagnostic escaping depends on this UI string helper. Keep the
// diagnostic-only shim local to this standalone harness; networking and JSON
// parsing below use the production implementations.
void replace_substring( std::string &text, const std::string &pattern,
                        const std::string &replacement, bool all )
{
    size_t position = 0;
    while( ( position = text.find( pattern, position ) ) != std::string::npos ) {
        text.replace( position, pattern.size(), replacement );
        position += replacement.size();
        if( !all ) {
            break;
        }
    }
}

namespace cata_mp
{
// This standalone application's owner is the local object in main().
client_connection *harness_client = nullptr;
host_session *harness_host = nullptr;
client_connection *current_client_connection()
{
    return harness_client;
}

bool is_client_mode()
{
    return harness_client != nullptr && harness_client->enabled();
}

void set_client_mode( bool enabled )
{
    if( harness_client != nullptr ) {
        harness_client->set_enabled( enabled );
    }
}

bool client_connect( const std::string &host, uint16_t port, const std::string &name,
                     const std::string &password, const std::string &version )
{
    return harness_client != nullptr &&
           harness_client->connect( host, port, name, password, version );
}

std::string client_connect_error()
{
    return harness_client != nullptr ? harness_client->error() : std::string();
}

std::string client_identity_scope()
{
    return harness_client != nullptr ? harness_client->identity_scope() : std::string();
}

void client_send_join( const player_credentials &player )
{
    if( harness_client != nullptr ) {
        harness_client->send_join( player );
    }
}

bool client_join_is_sent()
{
    return harness_client != nullptr && harness_client->join_is_sent();
}

void client_send( const std::string &json )
{
    if( harness_client != nullptr ) {
        harness_client->send( json );
    }
}

bool client_recv_pop( std::string &out )
{
    return harness_client != nullptr && harness_client->recv_pop( out );
}

void mp_log( const std::string &msg )
{
    std::cerr << msg << '\n';
}
void mp_log_host( const std::string &msg )
{
    mp_log( msg );
}

std::shared_ptr<server> get_active_server()
{
    return harness_host ? harness_host->active_server() : nullptr;
}

event_queue &get_mp_queue()
{
    return harness_host->events();
}

server_welcome welcome_data()
{
    return { "测试世界\"\\\n", "主机角色", 12345, std::array<int, 3>{ 1, 2, 0 },
             world_id( std::string( 32, 'a' ) ) };
}
void mp_set_client_host_world_name( const std::string & ) {}
void mp_set_client_host_player_name( const std::string & ) {}
void mp_store_pending_welcome( const std::string & ) {}

// Full engine builds define player_credentials::valid() in mp_player_store.cpp;
// standalone network_harness links without filesystem/json_loader.
bool player_credentials::valid() const
{
    return id.valid() && resume_secret.size() == 64 &&
    std::all_of( resume_secret.begin(), resume_secret.end(), []( char c ) {
        return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' );
    } );
}
}

using namespace cata_mp;

void exercise_context_ownership( uint16_t first_port, uint16_t second_port );
void exercise_queue_limits();
void exercise_inbound_overload( uint16_t port );

static void require( bool condition, const char *message )
{
    if( !condition ) {
        throw std::runtime_error( message );
    }
}

static void protocol_tests()
{
    std::map<std::string, std::string> fields;
    require( read_handshake( R"({"type":"welcome","world_id":"11111111111111111111111111111111"})",
                             fields ) &&
             fields["world_id"] == std::string( 32, '1' ), "world identity survives handshake decoding" );
    require( !read_handshake( R"({"type":"welcome","world_id":42})", fields ),
             "world identity must be a string" );
    require( read_handshake( "{\"type\":\"join\",\"name\":\"\\u4e2d\\u6587😀\"}", fields ),
             "Unicode JSON" );
    require( fields["name"] == "中文😀", "Unicode preserved" );
    require( !read_handshake( "{\"type\":\"join\",\"type\":\"quit\"}", fields ),
             "duplicate keys rejected" );
    require( !read_handshake( "{\"type\":\"join\"} {}", fields ), "trailing JSON rejected" );
    require( !read_handshake( "{\"type\":5}", fields ), "wrong type rejected" );
    const std::string name = "名字\"\\\n\t";
    require( read_handshake( "{\"type\":\"join\",\"name\":" + wire_quote( name ) + "}", fields ) &&
             fields["name"] == name, "escaping roundtrip" );
    require( version_commit_id( "abc-dirty.120000+SDL3" ) == "abc", "build suffix normalization" );
    const std::string large = "{\"type\":\"state\",\"data\":\"" + std::string( 96 * 1024, 'x' ) + "\"}";
    std::string decoded;
    const std::string packet = encode_game_packet( large );
    require( packet.size() < 512, "compression used" );
    require( decode_game_packet( packet, decoded ) && decoded == large, "large roundtrip" );
    require( !decode_game_packet( packet.substr( 0, packet.size() - 1 ), decoded ),
             "truncated frame rejected" );
    require( encode_game_packet( std::string( 8 * 1024 * 1024 + 1, 'x' ) ).empty(), "outgoing limit" );
    require( renet_channel_for_payload( "{\"type\":\"state\"}" ) == renet_channel::reliable_ordered,
             "legacy state ordering" );
    require( renet_channel_for_payload( "{\"type\":\"chat\"}" ) == renet_channel::reliable_unordered,
             "chat channel" );
    require( renet_channel_for_payload( "{\"type\":\"ping\"}" ) == renet_channel::unreliable,
             "ping channel" );

    const std::string h1 = compute_content_hash( { "dda@1.0", "no_hope@2.1" } );
    const std::string h2 = compute_content_hash( { "no_hope@2.1", "dda@1.0" } );
    require( h1.size() == 64 && h2.size() == 64 && h1 != h2,
             "content_hash is 64 hex and load-order sensitive" );

    handshake_message hm;
    require( read_handshake_message(
                 R"({"type":"welcome","protocol_version":2,"host_has_avatar":false,"max_players":16,"resumed":true,"mods":["dda","mod_x"]})",
                 hm ) &&
             hm.protocol_version == 2 && hm.host_has_avatar == false && hm.max_players == 16 &&
             hm.resumed == true && hm.has_mods && hm.mods.size() == 2 && hm.mods[1] == "mod_x",
             "extended handshake fields parsed" );

    const std::string rej = build_reject_json( reject_code::mod_mismatch, "Mod mismatch" );
    require( read_handshake_message( rej, hm ) && hm.fields["type"] == "reject" &&
             parse_reject_code( hm.fields["code"] ) == reject_code::mod_mismatch &&
             hm.fields["reason"] == "Mod mismatch",
             "structured reject packet roundtrip" );

    require( format_socket_endpoint( "0.0.0.0", 8080 ) == "0.0.0.0:8080" &&
             format_socket_endpoint( "::1", 8080 ) == "[::1]:8080" &&
             format_socket_endpoint( "[::]", 8080 ) == "[::]:8080",
             "IPv4/IPv6 socket endpoint formatting" );

    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_one(
    "pick_target", "Pick a spot", {
        ccb::protocol::ChoiceOption{ "opt_a", "Spot A", true, "Safe", ccb::protocol::world_coord{ 1, 2, 0 } },
        ccb::protocol::ChoiceOption{ "opt_b", "Spot B", false, "", std::nullopt }
    }, true );
    spec.prompt_key = "mp.pick";
    spec.suggested_target = ccb::protocol::world_coord{ 5, 6, 0 };
    spec.default_int = 7;
    spec.default_text = "abc";
    uint64_t decoded_seq = 0;
    ccb::protocol::ChoiceSpec decoded_spec;
    const std::string req_json = serialize_choice_request( 42, spec );
    require( deserialize_choice_request( req_json, decoded_seq, decoded_spec ) &&
             decoded_seq == 42 && decoded_spec == spec,
             "ChoiceSpec wire roundtrip" );

    ccb::protocol::ChoiceAnswer ans;
    ans.choice_id = "pick_target";
    ans.confirmed = true;
    ans.selected_index = 0;
    ans.selected_id = "opt_a";
    ans.selected_indices = { 0, 2 };
    ans.target_coord = ccb::protocol::world_coord{ 1, 2, 0 };
    ans.int_value = 7;
    ans.text_value = "ok";
    ans.selected_items.push_back( ccb::protocol::ItemSourceRef{ "ground", { 1, 2, 0 }, { 3, 4 }, 0, 1 } );
    uint64_t decoded_ans_seq = 0;
    ccb::protocol::ChoiceAnswer decoded_ans;
    const std::string ans_json = serialize_choice_response( 42, ans );
    require( deserialize_choice_response( ans_json, decoded_ans_seq, decoded_ans ) &&
             decoded_ans_seq == 42 && decoded_ans == ans,
             "ChoiceAnswer wire roundtrip" );

    std::cout << "PASS protocol\n";
}

static std::vector<std::string> split_csv( const std::string &csv )
{
    std::vector<std::string> out;
    std::stringstream ss( csv );
    std::string item;
    while( std::getline( ss, item, ',' ) ) {
        if( !item.empty() ) {
            out.push_back( item );
        }
    }
    return out;
}

struct harness_state {
    std::string mode;
    uint16_t port = 0;
    std::vector<std::string> args;
    host_session host;
    std::map<uint64_t, peer_admission> admissions;
    renet_context raw;
    client_connection &owned_client;
};

static bool init_harness_mode( harness_state &st )
{
    if( st.mode == "host" ) {
        require( st.args.size() <= 4, "host port [room players]" );
        const int players = st.args.size() == 4 ? std::stoi( st.args[3] ) : default_room_players;
        if( !st.host.start( st.port, "口令\"\\", "abc", welcome_data(), players ) ) {
            std::cout << "ERROR " << wire_quote( st.host.error() ) << std::endl;
            return false;
        }
    } else if( st.mode == "host-opts" ) {
        require( st.args.size() >= 6 && st.args.size() <= 7,
                 "host-opts port bind_ip room_players host_has_avatar [mods_csv]" );
        const std::string bind_ip = st.args[3];
        const int players = std::stoi( st.args[4] );
        const bool host_has_avatar = st.args[5] != "0";
        const std::vector<std::string> mods = st.args.size() == 7
                                              ? split_csv( st.args[6] ) : std::vector<std::string> {};
        if( !st.host.start( st.port, "口令\"\\", "abc", welcome_data(), players, bind_ip,
                            host_has_avatar, mods ) ) {
            std::cout << "ERROR " << wire_quote( st.host.error() ) << std::endl;
            return false;
        }
    } else if( st.mode == "client" ) {
        require( st.args.size() >= 6 && st.args.size() <= 8,
                 "client port name password version [mods_csv] [host]" );
        set_client_mode( true );
        const std::vector<std::string> mods = st.args.size() >= 7 && st.args[6] != "-"
                                              ? split_csv( st.args[6] ) : std::vector<std::string> {};
        const std::string connect_host = st.args.size() >= 8 ? st.args[7] : "localhost";
        st.owned_client.set_enabled( true );
        if( !st.owned_client.connect( connect_host, st.port, st.args[3], st.args[4],
                                      st.args[5], mods ) ) {
            std::cout << "ERROR " << wire_quote( st.owned_client.error() ) << " CODE "
                      << wire_quote( st.owned_client.reject_code() ) << std::endl;
            return false;
        }
        if( connect_host == "localhost" ) {
            require( st.owned_client.identity_scope() == "127.0.0.1:" + std::to_string( st.port ),
                     "identity scope comes from the resolved local request" );
        }
    } else if( st.mode == "raw" ) {
        const std::string raw_host = st.args.size() >= 4 ? st.args[3] : "127.0.0.1";
        require( st.raw.start_client( format_socket_endpoint( raw_host, st.port ), 0 ), "raw start" );
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 5 );
        while( !st.raw.status().connected && std::chrono::steady_clock::now() < deadline ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
        require( st.raw.status().connected, "raw connect" );
    } else {
        throw std::runtime_error( "unknown mode" );
    }
    return true;
}

static void print_pings_line()
{
    const auto pings = get_active_server()->peer_pings();
    std::cout << "PINGS " << pings.size();
    for( const auto &entry : pings ) {
        std::cout << ' ' << entry.first << ':' << entry.second;
    }
    std::cout << std::endl;
}

static bool handle_host_command( harness_state &st, const std::string &command )
{
    if( st.mode != "host" ) {
        return false;
    }
    if( command == "stop-session" ) {
        st.host.stop();
        require( !st.host.running() && !get_active_server(), "host fully stopped" );
        require( get_mp_queue().empty(), "old session events discarded" );
        std::cout << "STOPPED" << std::endl;
    } else if( command == "restart" ) {
        require( st.host.start( st.port, "口令\"\\", "abc", welcome_data() ), "same port restart" );
        std::cout << "READY" << std::endl;
    } else if( command == "competing-owner" ) {
        const auto original = get_active_server();
        host_session other;
        require( other.start( 0, "", "abc", welcome_data() ), "independent host owns another context" );
        other.stop();
        require( st.host.running() && get_active_server() == original, "first owner preserved" );
        std::cout << "OK" << std::endl;
    } else if( command == "destructor-restart" ) {
        st.host.stop();
        std::shared_ptr<server> retained;
        {
            host_session temporary;
            require( temporary.start( st.port, "口令\"\\", "abc", welcome_data() ), "temporary owner start" );
            retained = temporary.active_server();
            require( retained != nullptr, "temporary owner's server lease" );
        }
        require( !get_active_server() && !retained->running(),
                 "destruction joins even with retained server lease" );
        require( st.host.start( st.port, "口令\"\\", "abc", welcome_data() ),
                 "restart after destructor" );
        retained->post_broadcast( "{\"type\":\"old_session\"}" );
        require( st.host.running(), "old server lease cannot stop replacement" );
        std::cout << "READY" << std::endl;
    } else if( command == "await-queued" ) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 3 );
        while( get_mp_queue().empty() && std::chrono::steady_clock::now() < deadline ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
        require( !get_mp_queue().empty(), "actual transport event queued" );
        std::cout << "QUEUED" << std::endl;
    } else if( command.compare( 0, 11, "start-port " ) == 0 ) {
        const auto requested = static_cast<uint16_t>( std::stoi( command.substr( 11 ) ) );
        const bool started = st.host.start( requested, "口令\"\\", "abc", welcome_data() );
        std::cout << ( started ? "READY" : "ERROR " + wire_quote( st.host.error() ) ) << std::endl;
    } else if( command == "worker-failure" ) {
        get_active_server()->post_broadcast( std::string( 8 * 1024 * 1024 + 1, 'x' ) );
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 3 );
        while( st.host.running() && std::chrono::steady_clock::now() < deadline ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
        require( !st.host.running(), "invalid packet ends worker" );
        require( st.host.start( st.port, "口令\"\\", "abc", welcome_data() ),
                 "recover after worker exit" );
        std::cout << "READY" << std::endl;
    } else if( command.compare( 0, 7, "reject " ) == 0 ) {
        get_active_server()->post_reject( st.admissions.at( std::stoull( command.substr( 7 ) ) ),
                                          "Owner rejected player identity" );
        std::cout << "OK" << std::endl;
    } else if( command.compare( 0, 9, "shutdown " ) == 0 ) {
        st.host.shutdown_gracefully( command.substr( 9 ), 100 );
        std::cout << "STOPPED" << std::endl;
    } else if( command == "pings" ) {
        print_pings_line();
    } else {
        return false;
    }
    return true;
}

static bool handle_client_command( harness_state &st, const std::string &command )
{
    if( st.mode != "client" ) {
        return false;
    }
    if( command == "pending-setup" ) {
        const std::string welcome = st.owned_client.welcome();
        const std::string scope = st.owned_client.identity_scope();
        require( st.owned_client.pending_admission(), "menu probe is pending admission" );
        st.owned_client.prepare_for_world_load();
        require( st.owned_client.pending_admission() && st.owned_client.connected(),
                 "initial setup preserves the pending probe" );
        require( st.owned_client.welcome() == welcome && st.owned_client.identity_scope() == scope,
                 "pending metadata survives initial setup" );
        std::cout << "OK" << std::endl;
    } else if( command == "world-reset" ) {
        require( st.owned_client.join_is_sent(), "live client before world replacement" );
        st.owned_client.prepare_for_world_load();
        std::string message;
        require( !is_client_mode() && !st.owned_client.join_is_sent() &&
                 !st.owned_client.pending_admission() && !st.owned_client.recv_pop( message ),
                 "world replacement retires joined state and queues" );
        require( st.owned_client.identity_scope().empty() && st.owned_client.welcome().empty() &&
                 st.owned_client.error().empty() && !st.owned_client.transport_running(),
                 "world replacement releases transport and private metadata" );
        std::cout << "STOPPED" << std::endl;
    } else if( command == "reconnect-client" ) {
        set_client_mode( true );
        require( client_connect( "localhost", st.port, st.args[3], st.args[4], st.args[5] ),
                 "same process starts a fresh client attempt" );
        require( !client_join_is_sent(), "new connection cannot inherit old join" );
        std::cout << "READY" << std::endl;
    } else if( command == "destructor-client" ) {
        require( !st.owned_client.transport_running(), "no live owner before destructor case" );
        {
            client_connection temporary;
            temporary.set_enabled( true );
            require( temporary.connect( "localhost", st.port, st.args[3], st.args[4], st.args[5] ),
                     "temporary client probes host" );
            require( temporary.pending_admission(), "temporary pending admission" );
        }
        require( !st.owned_client.transport_running() && !st.owned_client.pending_admission(),
                 "client destruction releases pending transport" );
        std::cout << "OK" << std::endl;
    } else {
        return false;
    }
    return true;
}

static void handle_next_command( harness_state &st )
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 3 );
    bool found = false;
    do {
        if( st.mode == "host" || st.mode == "host-opts" ) {
            mp_event event;
            if( get_mp_queue().pop( event ) ) {
                require( event.evt_type != mp_event::type::connect || event.player.valid(),
                         "connect event owns validated credentials" );
                st.admissions[event.admission.peer_id()] = event.admission;
                std::cout << "EVENT " << static_cast<int>( event.evt_type ) << ' ' <<
                          event.admission.peer_id() << ' ' << wire_quote( event.display_name ) <<
                          ' ' << wire_quote( event.data ) << std::endl;
                found = true;
            }
        } else if( st.mode == "raw" ) {
            const auto packets = st.raw.drain( 1 );
            if( !packets.empty() ) {
                std::string message;
                require( decode_game_packet( packets[0].payload, message ), "raw decode" );
                std::cout << "MESSAGE " << message << std::endl;
                found = true;
            }
        } else {
            std::string message;
            if( client_recv_pop( message ) ) {
                std::cout << "MESSAGE " << message << std::endl;
                found = true;
            }
        }
        if( !found ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
    } while( !found && std::chrono::steady_clock::now() < deadline );
    if( !found ) {
        std::cout << "EMPTY" << std::endl;
    }
}

static void dispatch_harness_command( harness_state &st, const std::string &command )
{
    if( handle_host_command( st, command ) || handle_client_command( st, command ) ) {
        return;
    }
    if( command.compare( 0, 9, "shutdown " ) == 0 && st.mode == "host-opts" ) {
        st.host.shutdown_gracefully( command.substr( 9 ), 100 );
        std::cout << "STOPPED" << std::endl;
    } else if( command == "pings" && st.mode == "host-opts" ) {
        print_pings_line();
    } else if( command == "competing-client" ) {
        const std::string scope = st.owned_client.identity_scope();
        const std::string error = st.owned_client.error();
        {
            client_connection other;
            other.set_enabled( true );
            require( other.connect( "127.0.0.1", st.port, "other", "口令\"\\", "abc" ),
                     "independent connection owns its own transport" );
            require( other.pending_admission() && other.connected(), "independent probe succeeds" );
        }
        require( st.mode == "host" ? st.host.running() : st.owned_client.connected(),
                 "destroying another connection preserves original transport" );
        require( st.owned_client.identity_scope() == scope && st.owned_client.error() == error,
                 "other connection state stays private" );
        std::cout << "OK" << std::endl;
    } else if( command == "join-invalid" ) {
        client_send_join( {} );
        require( !client_join_is_sent(), "invalid profile must not join" );
        std::cout << "OK" << std::endl;
    } else if( command == "join" ) {
        client_send_join( { player_id( std::string( 32, '1' ) ), std::string( 64, 'a' ) } );
        std::cout << "OK" << std::endl;
    } else if( command.compare( 0, 5, "send " ) == 0 ) {
        if( st.mode == "host" || st.mode == "host-opts" ) {
            get_active_server()->post_broadcast( command.substr( 5 ) );
        } else if( st.mode == "raw" ) {
            st.raw.send( 0, renet_channel::reliable_ordered, command.substr( 5 ) );
        } else {
            client_send( command.substr( 5 ) );
        }
        std::cout << "OK" << std::endl;
    } else if( command == "next" ) {
        handle_next_command( st );
    }
}

int main( int argc, char **argv )
{
    try {
        client_connection owned_client;
        harness_client = &owned_client;
        if( argc == 2 && std::string( argv[1] ) == "unit" ) {
            protocol_tests();
            exercise_queue_limits();
            return 0;
        }
        require( argc >= 3, "mode port required" );
        harness_state st{ argv[1], static_cast<uint16_t>( std::stoi( argv[2] ) ),
                          std::vector<std::string>( argv, argv + argc ), {}, {}, {}, owned_client };
        if( st.mode == "contexts" ) {
            require( argc == 4, "two context ports required" );
            exercise_context_ownership( st.port, static_cast<uint16_t>( std::stoi( argv[3] ) ) );
            exercise_inbound_overload( st.port );
            std::cout << "PASS contexts" << std::endl;
            return 0;
        }
        harness_host = &st.host;
        if( !init_harness_mode( st ) ) {
            return 0;
        }
        std::cout << "READY" << std::endl;
        std::string command;
        while( std::getline( std::cin, command ) && command != "stop" ) {
            dispatch_harness_command( st, command );
        }
        if( st.mode == "host" || st.mode == "host-opts" ) {
            st.host.stop();
        } else {
            set_client_mode( false );
            st.raw.reset();
        }
        return 0;
    } catch( const std::exception &error ) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
