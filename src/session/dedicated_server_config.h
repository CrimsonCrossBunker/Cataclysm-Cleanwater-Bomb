#pragma once
#ifndef CATA_SRC_SESSION_DEDICATED_SERVER_CONFIG_H
#define CATA_SRC_SESSION_DEDICATED_SERVER_CONFIG_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ccb::session
{

struct DedicatedServerOptions {
    std::string world;
    bool create_world = false;
    std::string bind_ip = "0.0.0.0";
    int port = 8080;
    std::string password;
    std::string password_env;
    int max_players = 8;
    std::optional<std::uint64_t> seed;
    std::vector<std::string> mods;
    std::string datadir;
    std::string userdir;
    int tick_ms = 25;
    int autosave_minutes = 5;
    std::string server_config_path;
    std::optional<std::uint64_t> max_uptime_ticks;
    std::optional<int> exit_when_empty_after_sec;
    bool show_help = false;
    bool show_version = false;
};

bool load_dedicated_server_config_json(
    const std::string &json_text,
    DedicatedServerOptions &out,
    std::string &err );

bool validate_dedicated_server_options(
    const DedicatedServerOptions &opts,
    std::string &err );

bool parse_dedicated_server_args(
    int argc,
    const char *const *argv,
    DedicatedServerOptions &out,
    std::string &err );

std::string dedicated_server_usage_text();

} // namespace ccb::session

#endif // CATA_SRC_SESSION_DEDICATED_SERVER_CONFIG_H
