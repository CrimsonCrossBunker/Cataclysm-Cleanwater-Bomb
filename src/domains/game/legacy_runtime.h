#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_LEGACY_RUNTIME_H
#define CATA_SRC_DOMAINS_GAME_LEGACY_RUNTIME_H

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

/**
 * Monotonic transition bridge only for files listed in
 * ai/refactor/legacy-runtime-allowlist.txt.
 */
ccb::sim::WorldRuntime &legacy_runtime();

#endif // CATA_SRC_DOMAINS_GAME_LEGACY_RUNTIME_H
