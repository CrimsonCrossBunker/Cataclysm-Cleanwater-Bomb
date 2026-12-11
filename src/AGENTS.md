# `src/` agent instructions / `src/` 开发规范

Applies to `src/` across `L0–L3`. Read root `AGENTS.md` first; runtime behaviour is authoritative here together with tests.
本目录覆盖 `L0–L3` 源码，修改任何接口或状态前必须遵守分层墙、文件规模上限与预拆分铁律。

## 1. Directory Map, File & Function Caps / 分层目录、文件与函数上限

| Layer | Subdirectories | Allowed Dependencies |
| --- | --- | --- |
| `L0` | `src/core/`, `src/protocol/` | C++17 stdlib only (`protocol` may include `core`) |
| `L1` | `src/sim/`, `src/domains/*/`, `src/activities/` | `L0` + `L1` (`L1` promoted domains must not include `L2`/`L3`) |
| `L2` | `src/scripting/`, `src/session/` | `L0` + `L1` (`sol2`/Lua in `scripting/`, MP/Zeus/replay in `session/`) |
| `L3` | `src/legacy_frontends/` | `L0`–`L2` + SDL3/ImGui/audio (quarantined; `CURSES`/`ImTui` retired) |

- **`src/` root frozen (`S1 <= 5`)**: Keep only tracked root entry/shared files (`main.cpp`, `version.cpp`, `item.h`, `prefix.h.in`, `resource.rc`, `lang_stats.inc`, `version.cmake`; `version.h`/`prefix.h` are build-generated). NEVER add gameplay, UI, or Lua `.cpp`/`.h` files directly under `src/`.
- **Modular file limits**: `.cpp <= 800` lines (target `300–600`), `.h <= 600` lines (`check_arch_boundaries.py` & `check_refactor_completion.py` enforce hard limits).
- **Function limits**: Single function `<= 120` lines and control-flow nesting depth `<= 4`; flatten branches with early returns and extracted helpers.

## 2. Pre-Split Iron Law / 预拆分铁律

When touching any `.cpp > 650` lines or any function `> 90` lines, you **MUST** split a cohesive sub-responsibility into a helper or new `<domain>_*.cpp` unit **BEFORE** adding new branches or features.
Never pile new cases onto an oversized file or function; keep `src/` modular and reviewable.

## 3. Composition Over Header Bloat / 组合优于头文件膨胀

- **Do NOT fatten core headers** (`character.h`, `item.h`, `map.h`, `vehicle.h`, `npc.h` — tracked by `H1` & `T3_item_methods`). Add domain logic via free/domain functions taking `(WorldRuntime&, ...)` and read-only `ContentDatabase&`.
- **Player & entity model**: `class avatar` is retired (`T1=T2=0`). Keep `Character` isomorphic; store player/session fields in `PlayerSessionState` (`src/domains/character/player_session_state.h`) and control routing in `player_control_registry`.
- **Declarative serialization**: Use versioned `component_schema` / `component_codec` (`src/sim/world/component_codec.h`) across savegames, MP replication, Zeus, and blueprints.
- **Scripting inversion**: `L1` calls Lua only through `IScriptHookRegistry`; never include `lua_platform*.h` in `domains/` and never expose borrowed raw native pointers to Lua.

## 4. Zero-UI, Zero-Global & Upstream Port Rules / 零 UI、零全局与移植铁律

- **Zero-UI in `L0`/`L1`** (`U1=U2=U3=U5=0`): Never call `uilist`, `popup`, `query_yn*`, `get_input_event`, `catacurses::*`, or `try_headless_*` probes, and never include `SDL3/`/`imgui/`/`legacy_frontends` headers in `L0`/`L1`.
- **Non-blocking choices**: Emit `ChoiceSpec` via `ChoiceSession` + `CommandDispatcher` (`CommandResult::need_choice` / `ChoiceAnswer`). All MP & replay-reachable paths (`U4_mp_reachable = 0`) MUST use `ChoiceSpec`; legacy singleplayer complex menus (`ccb::sim::prompts::*`) are a ratcheted, monotonically decreasing transition bridge tracked in `ai/refactor/ratchet.json` (only permitted to decrease until zeroed in the unified UI initiative).
- **Zero mutable globals & controlled L1 concurrency**: No mutable `static` globals (or `thread::id` lookup maps) in `L0–L2`; no `g->`, `get_map()`, `get_avatar()`, raw `<thread>`/`<mutex>`/`std::thread`/`std::mutex` in `L0/L1`. All simulation state lives in `WorldRuntime`; controlled multi-threaded `L1` concurrency (`mapbuffer`, `worldgen`, `WorldRuntime` domain caches) uses `OpaqueMutex`/`OpaqueLock` (`src/sim/world/opaque_sync.h`, backed by `src/session/opaque_sync.cpp`) strictly along explicit lock boundaries.
- **Upstream ports**: Never merge multi-thousand-line upstream diffs whole; split into `<800L` domain files first, convert modal UI to `ChoiceSpec`, replace globals with `WorldRuntime&`, and preserve attribution.

## 5. Pre-Commit Gates & Style / 提交前门禁与格式

```sh
make astyle-check
python3 tools/agent/check_arch_boundaries.py --check
python3 tools/agent/check_ui_blocking.py --check
python3 tools/agent/check_include_hygiene.py --check
python3 tools/agent/function_metrics.py --files <changed_cpp_h>
python3 tools/agent/check_sim_link_wall.py --link-probe
python3 tools/agent/check_refactor_completion.py --wp
```

Code standard is **C++17** (`CMAKE_CXX_STANDARD 17`) formatted with **AStyle 3.1**. Check `ai/generated-files.yml` before editing generated files.
