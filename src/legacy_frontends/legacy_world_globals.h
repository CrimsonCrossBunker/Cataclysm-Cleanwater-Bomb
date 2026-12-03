#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
#define CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H

#include <memory>

class map;
class mapbuffer;
class overmapbuffer;
class worldfactory;

// Process-level legacy single-world stores kept strictly for legacy_frontends,
// main.cpp, and legacy Catch2 tests. SIM (L0/L1) must never include this header
// or access these globals directly; SIM receives explicit WorldRuntime / store
// references instead.
extern mapbuffer MAPBUFFER;
extern overmapbuffer overmap_buffer;
extern std::unique_ptr<worldfactory> world_generator;

// Legacy reality-bubble helper for non-SIM callers (legacy_frontends and tests).
map &reality_bubble();
map &get_map();

#endif // CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
