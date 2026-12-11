#pragma once
#ifndef CATA_SRC_TILE_LAYER_CAPTURE_H
#define CATA_SRC_TILE_LAYER_CAPTURE_H

#if defined(TILES)
#include <array>
#include <map>
#include <optional>

#include "legacy_frontends/sdl/tile_layer_view.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/sdl/view_snapshot.h"

class Character;
class map;

// Immediate owner query context. References never enter a view or a worker.
// Connection helpers address the current game map; this is not an interface for
// concurrent world traversal or for an independently constructed map.
struct tile_layer_capture_input {
    tripoint_bub_ms position;
    lit_level light;
    std::array<bool, 5> invisible;
    const tile_render_info::sprite &cached;
    bool night_vision = false;
    bool legacy_no_fog = false;
};

std::optional<tile_layer_view> capture_terrain_layer( map &here, const Character &observer,
        const tile_layer_capture_input &input, const std::map<tripoint_bub_ms, ter_id> &overrides );
std::optional<tile_layer_view> capture_furniture_layer( map &here, const Character &observer,
        const tile_layer_capture_input &input, const std::map<tripoint_bub_ms, furn_id> &overrides );
std::optional<tile_layer_view> capture_trap_layer( map &here, const Character &observer,
        const tile_layer_capture_input &input, const std::map<tripoint_bub_ms, trap_id> &overrides );
// Reusable owner output. Read only when capture succeeds; a failed/throwing
// capture does not publish a new value. It never memoizes world decisions.
bool capture_terrain_layer( map &here, const Character &observer,
                            const tile_layer_capture_input &input, const std::map<tripoint_bub_ms, ter_id> &overrides,
                            tile_layer_view &output );
bool capture_furniture_layer( map &here, const Character &observer,
                              const tile_layer_capture_input &input, const std::map<tripoint_bub_ms, furn_id> &overrides,
                              tile_layer_view &output );
bool capture_trap_layer( map &here, const Character &observer,
                         const tile_layer_capture_input &input, const std::map<tripoint_bub_ms, trap_id> &overrides,
                         tile_layer_view &output );
#endif // TILES
#endif // CATA_SRC_TILE_LAYER_CAPTURE_H
