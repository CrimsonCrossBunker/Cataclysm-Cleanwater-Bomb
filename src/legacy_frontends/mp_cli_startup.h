#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MP_CLI_STARTUP_H
#define CATA_SRC_LEGACY_FRONTENDS_MP_CLI_STARTUP_H

#include <cstdint>
#include <optional>
#include <string>

namespace ccb::legacy_frontends::mp_cli
{

struct mp_cli_launch_config {
    bool server_mode = false;
    bool host_mode = false;
    bool client_mode = false;
    std::optional<int> host_players;
    std::string world_name;
    std::string client_host;
    std::uint16_t port = 8080;
    bool port_explicit = false;
    std::string player_name;
    std::string password;
};

int reject_tiles_server_flag();
bool parse_mp_port( const char *raw, std::uint16_t &out_port );
bool parse_client_endpoint( const char *raw, std::string &out_host,
                            std::uint16_t &in_out_port, bool &port_explicit );
bool validate_mp_cli_launch( const mp_cli_launch_config &cfg );

void set_pending_cli_launch( const mp_cli_launch_config &cfg );
std::optional<mp_cli_launch_config> consume_pending_cli_launch();
void mark_cli_launch_failed();
bool take_cli_launch_failed();

} // namespace ccb::legacy_frontends::mp_cli

#endif // CATA_SRC_LEGACY_FRONTENDS_MP_CLI_STARTUP_H
