#pragma once
#ifndef CATA_SRC_SIM_WORLD_HEADLESS_VERIFY_OPS_H
#define CATA_SRC_SIM_WORLD_HEADLESS_VERIFY_OPS_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cata_mp
{
struct world_session;
} // namespace cata_mp

namespace ccb::sim
{

class WorldRuntime;

struct HeadlessCliVerifyOptions {
    std::uint64_t seed = 424242;
    std::string datadir;
    std::string user_dir;
    bool json_verify = false;
    bool check_mods = false;
    bool list_hooks = false;
    bool list_hooks_json = false;
    std::vector<std::string> mods;
    std::shared_ptr<cata_mp::world_session> multiplayer_session;
};

/**
 * Run headless JSON or mod validation CLI modes (`--jsonverify`, `--check-mods`)
 * without initializing SDL or legacy UI frontends. Returns 0 on success.
 */
int execute_headless_cli_verify(
    const HeadlessCliVerifyOptions &opts,
    const std::function<void( WorldRuntime & )> &on_runtime_ready = {},
    const std::function<void( WorldRuntime & )> &on_runtime_shutdown = {} );

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_HEADLESS_VERIFY_OPS_H
