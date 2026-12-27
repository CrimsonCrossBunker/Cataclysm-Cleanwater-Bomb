#include "legacy_frontends/mp_cli_startup.h"

#include <charconv>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>

#include "session/multiplayer/mp_server.h"

namespace ccb::legacy_frontends::mp_cli
{
namespace
{

struct cli_launch_slot {
    std::optional<mp_cli_launch_config> pending;
    bool launch_failed = false;
};

cli_launch_slot &launch_slot()
{
    static cli_launch_slot slot;
    return slot;
}

} // namespace

int reject_tiles_server_flag()
{
    std::cerr << "Use ccb_server or ccb_headless --server for headless dedicated servers.\n";
    return 2;
}

bool parse_mp_port( const char *const raw, std::uint16_t &out_port )
{
    if( raw == nullptr || *raw == '\0' ) {
        return false;
    }
    const char *const end = raw + std::strlen( raw );
    int value = 0;
    const std::from_chars_result parsed = std::from_chars( raw, end, value );
    if( parsed.ec != std::errc() || parsed.ptr != end || value < 1 || value > 65535 ) {
        return false;
    }
    out_port = static_cast<std::uint16_t>( value );
    return true;
}

bool parse_client_endpoint( const char *const raw, std::string &out_host,
                            std::uint16_t &in_out_port, bool &port_explicit )
{
    if( raw == nullptr || *raw == '\0' ) {
        return false;
    }
    const std::string arg( raw );
    if( arg.front() == '[' ) {
        const std::string::size_type close = arg.find( ']' );
        if( close == std::string::npos || close <= 1 ) {
            return false;
        }
        out_host = arg.substr( 1, close - 1 );
        if( close + 1 == arg.size() ) {
            return true;
        }
        if( arg[close + 1] != ':' ) {
            return false;
        }
        if( !parse_mp_port( arg.c_str() + close + 2, in_out_port ) ) {
            return false;
        }
        port_explicit = true;
        return true;
    }
    const std::string::size_type first_colon = arg.find( ':' );
    const std::string::size_type last_colon = arg.rfind( ':' );
    if( first_colon != std::string::npos && first_colon == last_colon ) {
        out_host = arg.substr( 0, last_colon );
        if( out_host.empty() || !parse_mp_port( arg.c_str() + last_colon + 1, in_out_port ) ) {
            return false;
        }
        port_explicit = true;
        return true;
    }
    out_host = arg;
    return !out_host.empty();
}

bool validate_mp_cli_launch( const mp_cli_launch_config &cfg )
{
    if( cfg.host_mode && cfg.client_mode ) {
        std::cerr << "--host and --client/--connect are mutually exclusive.\n";
        return false;
    }
    if( cfg.host_players && ( !cfg.host_mode || cfg.client_mode || cfg.server_mode ) ) {
        std::cerr << "--host-players requires --host.\n";
        return false;
    }
    if( cfg.host_players && !cata_mp::valid_room_size( *cfg.host_players ) ) {
        std::cerr << "--host-players must be between 2 and "
                  << cata_mp::maximum_room_players << ".\n";
        return false;
    }
    if( cfg.client_mode && cfg.client_host.empty() ) {
        std::cerr << "--client/--connect requires a non-empty host.\n";
        return false;
    }
    return true;
}

void set_pending_cli_launch( const mp_cli_launch_config &cfg )
{
    cli_launch_slot &slot = launch_slot();
    slot.pending = cfg;
    slot.launch_failed = false;
}

std::optional<mp_cli_launch_config> consume_pending_cli_launch()
{
    cli_launch_slot &slot = launch_slot();
    std::optional<mp_cli_launch_config> out = std::move( slot.pending );
    slot.pending.reset();
    return out;
}

void mark_cli_launch_failed()
{
    launch_slot().launch_failed = true;
}

bool take_cli_launch_failed()
{
    cli_launch_slot &slot = launch_slot();
    const bool failed = slot.launch_failed;
    slot.launch_failed = false;
    return failed;
}

} // namespace ccb::legacy_frontends::mp_cli
