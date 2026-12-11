# CCB agent instructions / CCB Agent 指南

Read the nearest nested `AGENTS.md` before changing files; nested files add local rules without replacing this file.
修改任何子系统前先读取路径上最近的 `AGENTS.md`；子目录规则只补充本文件，不覆盖全局规则。

## 1. 4-Layer Architecture Wall (`L0–L3`) / 四层架构隔离墙

| Layer | Paths | Boundary | Read next |
| --- | --- | --- | --- |
| `L0` | `src/core/`, `src/protocol/` | Strong handles, `ChoiceSpec`, `DomainCommand`, zero gameplay/UI globals | `src/AGENTS.md` |
| `L1` | `src/sim/`, `src/domains/`, `src/activities/` | `WorldRuntime&`, `ContentDatabase&`, `CommandDispatcher`, `IScriptHookRegistry` | `src/AGENTS.md` |
| `L2` | `src/scripting/`, `src/session/` | Lua Platform v1 (`sol2`), `WorldSession`, replay, MP/Zeus/`dev_bridge` | `src/AGENTS.md` |
| `L3` | `src/legacy_frontends/` | Quarantined SDL3/ImGui/audio shells (`CURSES`/`ImTui` frozen/retired) | `src/AGENTS.md` |

Dependencies flow strictly downward (`L3 -> L2 -> L1 -> L0`).
Never allow `g->`, `get_map()`, `get_avatar()`, blocking `uilist`/`popup`, `std::thread`, or UI headers inside `L0`/`L1`.
MP and replay-reachable simulation paths (`U4_mp_reachable = 0`) MUST use replayable `ChoiceSpec`; legacy singleplayer complex menus (`ccb::sim::prompts::*`) are a strictly monotonically decreasing transition bridge ratcheted in `ai/refactor/ratchet.json` until removed by the unified UI effort.

## 2. Sole Build, Test & Scripting Authorities / 唯一构建、测试与脚本契约

- **Build**: `CMake + Ninja + CMakePresets.json` (`cmake --preset ...`, `cmake --build --preset ...`) is the primary local, headless, and Android build truth. Legacy `Makefile` remains active for existing Linux/macOS/MSYS2 CI matrix jobs (`matrix.yml`), and `.vcxproj` stays synced via `python3 tools/agent/sync_msvc_vcxproj.py` for Windows MSVC CI (`msvc-full-features.yml`). See `build-scripts/AGENTS.md`.
- **3-Tier Test Pyramid** (`ai/test-matrix.yml` & `tests/AGENTS.md`):
  1. Tier 1: `tests/standalone/` (`<3s`, pure `L0`/`L1` + `sim_link_probe`).
  2. Tier 2: `ccb_headless` (`--seed`/`--turns`/`--verify-only`), replay (`--replay-play`), & `.lua` tests.
  3. Tier 3: `cata_test` / `cata_test-tiles` restricted to core cross-domain integration probes.
- **Scripting**: `require("ccb")` (Lua Platform v1, `data/lua/types/ccb_platform_v1.d.lua`) is the sole supported scripting and content-extension API. EOC (`effect_on_condition`), `game.*`, and v5 APIs are retired and banned.
- **Reporting**: Report only commands actually run, their exit status, and skipped scopes; never extrapolate unrun checks.

## 3. Docs Routing & Modification Boundaries / 文档路由与修改边界

- **Docs Routing (`CCB-Docs`)**: Authoritative prose lives in `CCB-Docs` (`../CCB-Docs/docs/llms.txt` & `docs/ai/docs-chunks.jsonl` indexed by `doc_id`, or `python3 tools/agent/build_context_pack.py`).
- **No New `doc/` Prose**: Do NOT write new prose under `doc/`; only `doc/cataclysm-tiles.6` and `doc/CHANGELOG_GUIDELINES.md` remain active in-repo.
- **Bounded Context**: Route via `AGENTS.md` -> `ai/project-map.yml` & `ai/task-router.yml` -> narrow `rg` slices inside `<800L` modular files.
- **Boundaries**: Keep diffs scoped; inspect schemas, LuaLS declarations, and registrations before editing public contracts.
- **Generated & Vendored**: Never hand-edit files listed in `ai/generated-files.yml`; never edit vendored `src/third-party/` unless explicitly asked.
- **Forbidden Paths**: NEVER scan, read, index, modify, stage, commit, or add ignore rules for `obj-lua/` or `tests/obj-lua/`.

## 4. Fast Pre-Commit Gates & `Responsible human` Policy / 门禁与责任人政策

```sh
python3 tools/agent/check_arch_boundaries.py --check
python3 tools/agent/check_ui_blocking.py --check
python3 tools/agent/check_refactor_completion.py --wp
python3 tools/agent/check_project_metadata.py
```

- **Responsible human**: Every PR MUST name a real human (`@github-handle`) who understands the change, reviews the full diff, owns test results and licenses, and answers review questions; AI agents bear zero responsibility.
- **Docs Impact**: Fill `Documentation impact`, `Related CCB-Docs PR`, `Affected documentation IDs`, and `Generated reference impact` per `ai/docs-impact.yml` (`tools/agent/check_docs_impact.py`).
- **Upstream Ports (`CDDA`/`CBN`)**: Never merge multi-thousand-line monoliths whole; split into `<800L` domain files first, strip `g->`/`uilist`/EOC, preserve original attribution, and record commit range + license.
