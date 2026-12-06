#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_SIM_WORLD_BOOTSTRAP_H
#define CATA_SRC_DOMAINS_GAME_SIM_WORLD_BOOTSTRAP_H

#include <cstdint>
#include <memory>

#include "sim/world/world_session_hooks.h"

class mapbuffer;
class options_manager;
class overmapbuffer;
class worldfactory;
class zone_manager;

namespace cata_mp
{
struct world_session;
} // namespace cata_mp

namespace ccb::sim
{
class WorldRuntime;
namespace session
{
class IMpSessionHooks;
} // namespace session
} // namespace ccb::sim

namespace ccb::domains::game
{

struct BootstrapWorldConfig {
    mapbuffer *submaps = nullptr;
    overmapbuffer *overmaps = nullptr;
    worldfactory *worlds = nullptr;
    zone_manager *zones = nullptr;
    options_manager *opts = nullptr;
    std::unique_ptr<ccb::sim::session::IMpSessionHooks> mp_hooks;
    std::shared_ptr<cata_mp::world_session> multiplayer_session;
    bool bind_global_singletons = true;
    std::uint64_t seed = 1;
    std::uint64_t owner_thread_id = 0;
};

std::unique_ptr<ccb::sim::WorldRuntime> bootstrap_world_runtime(
    BootstrapWorldConfig cfg = {} );

} // namespace ccb::domains::game

#endif // CATA_SRC_DOMAINS_GAME_SIM_WORLD_BOOTSTRAP_H
