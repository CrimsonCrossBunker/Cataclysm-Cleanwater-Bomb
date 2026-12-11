# Legacy Frontends Quarantine (`src/legacy_frontends/`)

This directory quarantines legacy UI, rendering, and interactive frontend shells
moved out of top-level `src/` during Campaign 6 Stage 5.

## Quarantined Contents

- **SDL / Tile / Console / Menu / Editor / Debug UI `.cpp` shells**:
  - `sdltiles.cpp`, `cata_tiles.cpp` (legacy SDL3/tiles/ImTui frontend & render dispatch)
  - `output_ui.cpp` (legacy output/list UI shell)
  - `debug_console.cpp`, `debug_menu.cpp`, `wish.cpp`, `editmap.cpp`
  - `inventory_ui.cpp`, `game_inventory.cpp`, `advanced_inv.cpp`, `pet_inventory_ui.cpp`
  - `crafting_gui.cpp`, `veh_interact.cpp`, `overmap_ui.cpp`, `player_display.cpp`
  - `newcharacter.cpp`, `main_menu.cpp`, `worldfactory.cpp`, `options.cpp`
  - `zone_manager_ui.cpp`, `safemode_ui.cpp`
- **Frozen root exception**: `src/render3d.cpp` remains at top-level `src/` solely to
  preserve existing `RENDER3D_MAX_LINES` freeze-check compatibility, with its callers
  strictly locked by `RENDER3D_ALLOWED_CALLERS` in `tools/agent/check_arch_boundaries.py`.

## Architectural Rules & Zero-Monolith Lock

Enforced by `tools/agent/check_arch_boundaries.py --check --strict-target`:

1. **Root Monolith Ban**: Top-level `src/*.cpp` (excluding frozen `src/render3d.cpp`)
   must not exceed `ROOT_MONOLITH_MAX_LINES = 3000`.
2. **Modular Layer Size Limits**: Files in `src/{core,protocol,sim,scripting,session,domains,activities}/`
   must stay `<= 1000` lines (`<= 800` soft target).
3. **Quarantined Legacy Frontend Headers (`LEGACY_FRONTEND_HEADERS`)**:
   `sdltiles.h`, `cata_tiles.h`, `cursesdef.h`, `cursesport.h`, `cata_imgui.h`,
   `imtui/imtui.h`, `ui_manager.h`, `uilist.h`, `popup.h`, `inventory_ui.h`,
   `crafting_gui.h`, and `render3d.h`.
   - `src/core/`, `src/protocol/`, `src/sim/`, and `src/session/` **must have zero**
     includes of `LEGACY_FRONTEND_HEADERS`.
   - `src/scripting/` **must not add** any new `LEGACY_FRONTEND_HEADERS` includes
     beyond the frozen, shrinking `SCRIPTING_LEGACY_UI_ALLOWLIST`.
4. **One-Way Dependency DAG**: Lower layers (`core` < `protocol` < `sim` < `scripting`/`session` < `domains`/`legacy_frontends`/`activities`)
   never include upward layers, and `src/sim/` never touches `g->`, `get_map()`,
   `get_avatar()`, or modal UI prompts.

## Replacement Path (3D + Modern Chinese HUD + ImGui 1.92 Zeus)

New frontends (future 3D viewport, modern Chinese HUD, and ImGui 1.92 Zeus editor/tooling)
must **not** link into or extend files in `src/legacy_frontends/`. Instead, frontends
bind strictly to the headless kernel and typed wire contracts:

- `src/sim/session/` (`ccb::sim::sim_session`): pure headless simulation facade
  coordinating `player_control_modes`, `zeus_executor`, `inspect_engine`, event ring
  buffer, and cached UI panel state.
- `src/session/` (`ccb::session::live_sim_session`): live world/Zeus/turn adapter
  and non-blocking `scripted_ui_prompt_handler` bridge.
- `src/protocol/`: typed commands, view models (`crafting_view_model`,
  `dialogue_view_model`, `ui_panel_state`, `world_view_snapshot`), and `world_event`
  streams.
