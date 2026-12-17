---
name: cataclysm-cleanwater-build
description: "Build, package, or localize CCB when explicitly requested. Ordinary code, Lua, JSON, or doc edits do not require running a build or tests."
---

# CCB Build

## Rules

- Only build, write tests, or run tests when the user asks; keep any check scoped to the request.
- Reuse existing build trees and caches (such as `out/build/dev-fast` or `out/build/dev-headless`); never scan or touch `obj-lua/` or `tests/obj-lua/`.
- **`CURSES` and `SDL2` are retired**: All graphical builds use `SDL3` (`USE_SDL3=ON` via `CMakePresets.json`, `cataclysm-tiles`), paired with `ccb_headless` (zero-UI simulation) and `tests/standalone/` (`<3s` pure `L0`/`L1`), with Lua Platform v1 enabled (`CATA_ENABLE_LUA_PLATFORM=ON`).
- **`CMake + Ninja + CMakePresets.json` is the primary build path** (`dev-fast` for `cataclysm-tiles`, `dev-headless` for `ccb_headless` + `tests/standalone/`, `macos-dev-fast` on macOS, `windows-dev-fast` on Windows).
- Do **not** compile the 520+ `tests/*.cpp` Catch2 unit-test targets during normal local game builds, smoke testing, or single-file fixes (`TESTS` adds ~42% more TUs and ~35–45% extra build time):
  - `dev-fast` and `dev-headless` already set `TESTS=OFF`.
  - Only compile C++ Catch2 tests when unit tests are explicitly requested, and prefer focused test builds (`-DTESTS=ON -DCATA_TEST_SUITE=focused -DCATA_TEST_FILES="foo_test.cpp"` or `-DCATA_TEST_SUITE=lua`) or `tests/standalone/` instead of compiling all `tests/*.cpp`.
- Never hardcode unthrottled `-j10` or launch duplicate concurrent builds on the same build directory: use `.agents/skills/cataclysm-cleanwater-build/scripts/safe-build` + `scripts/mem-gate`.

## Batch PR & Shared-Header Build Discipline

- **Pure Lua / JSON / doc changes or PRs**: **Never compile C++**. Run static gates (`check_arch_boundaries.py`, `check_ui_blocking.py`, etc.) and an existing `ccb_headless --check-mods` (`<10s`).
- **Check header blast radius first**: Before running `cmake --build` after touching high-fanout headers (`world_runtime.h`, `map.h`, `character.h`, `cata_tiles.h`, `overmap.h`), check how many targets will recompile:
  ```bash
  ninja -C out/build/<preset> -n <target> | wc -l
  ```
- **Multi-PR integration rule**: When adapting/merging multiple PRs, **never run a full `cata_test-tiles` + `cataclysm-tiles` rebuild per PR**. Use narrow targets (`ccb_headless`, `tests/standalone/`, or specific `.o` targets) for low-footprint PRs, or batch PRs touching shared public headers onto one combined verification branch for a single full build/test pass before merging each PR.
- **Per-directory build mutex in `safe-build`**: `safe-build` acquires an exclusive `flock` per resolved build directory/preset (`$STATE_DIR/build-dir-<hash>.lock`). Duplicate concurrent builds against the same directory fail fast with **exit code `75`** to prevent twin `ninja` contention (pass `CCB_BUILD_LOCK_WAIT=1` to wait/queue instead, or `CCB_BUILD_LOCK_DISABLE=1` to bypass).

## Two-layer dynamic build scheduling (`safe-build` + `mem-gate`)

Prefer running Linux and Android builds through `.agents/skills/cataclysm-cleanwater-build/scripts/safe-build`:

1. **Layer 1 — `scripts/mem-gate` (`CCACHE_PREFIX`, real-time memory admission gate)**:
   - Cache hits in `ccache` run at full speed with zero gate overhead.
   - Cache misses check live `/proc/meminfo` (`MemAvailable`) plus uncommitted RAM budgets of active `mem-gate` slots (minus live descendant RSS from `/proc`), reserving `min(3584, max(2048, MemTotal / 5))` MiB (overridable via `CCB_MEM_GATE_RESERVE_MIB`) for desktop/IDE responsiveness.
   - Three-tier admission scales up to `MAX_JOBS = max(2, min(nproc - 2, nproc * 3 / 4))`:
     - **Normal** (`950` MiB opt / `650` MiB debug) and **Medium** (`scripting/lua_platform/*.cpp`, `legacy_frontends/imgui/*.cpp`, `lua_platform*.cpp`, or TUs `>= 60 KiB`: `1500` MiB opt / `950` MiB debug) run in parallel whenever RAM headroom permits.
     - **Heavy** (`lua_platform_world_services.cpp`, `lua_platform_creatures.cpp`, `lua_platform_content_items.cpp`, `lua_platform_content_creatures.cpp`, `lua_platform_content_character.cpp`, `mapgen.cpp`, `item_factory.cpp`, `savegame_json.cpp`, TUs `>= 200 KiB`, and final links: `3600` MiB opt / `2200` MiB debug) serialize via `heavy.lock` (2 slots if `MemTotal > 28 GiB`) and wait for RAM headroom (`active_count == 0` always admits), without holding `heavy_wait.lock` or starving normal/medium jobs while another heavy slot is already active.
   - Override tunables via env if needed: `CCB_MEM_GATE_RESERVE_MIB`, `CCB_MEM_GATE_HEAVY_MIB`, `CCB_MEM_GATE_MEDIUM_MIB`, `CCB_MEM_GATE_NORMAL_MIB`, `CCB_MEM_GATE_HEAVY_RE`, `CCB_MEM_GATE_MEDIUM_RE`, or `CCB_MEM_GATE_DISABLE=1`.
2. **Layer 2 — `scripts/safe-build` (build-dir `flock` + cgroup v2 + priority + `ld.lld` launcher)**:
   - Enforces one active build per build directory (`flock` on FD 9 closed in child; fails fast with exit `75` unless `CCB_BUILD_LOCK_WAIT=1`).
   - Wraps the build inside `systemd-run --user --scope` (`MemoryHigh=75%`, `MemoryMax=85%`, `CPUWeight=20`, `IOWeight=10`, `OOMPolicy=continue`) when user systemd is available, sets `oom_score_adj=800`, and runs under `nice -n 15 ionice -c 3`.
   - Automatically exports `CCACHE_PREFIX=.../scripts/mem-gate`, capped `CARGO_BUILD_JOBS`, injects `--parallel` / `-j` when omitted, and enables `-fuse-ld=lld` when `ld.lld` is present (`CCB_USE_LLD=0` disables).

If `safe-build` cannot be used (e.g., standalone Gradle/CMake without `CCACHE_PREFIX`), fall back to computing static `JOBS` conservatively (`(MemAvailable_MiB - 3072) / 2560` for Release/NDK, `/ 1536` for Debug/-Og) with `nice -n 15 ionice -c 3`.

Report the `[safe-build]` summary / command run and the produced binary/APK path.

## Linux builds (CMake + Ninja + CMakePresets.json)

Run from the repository or worktree root, referencing `<repo>/.agents/skills/cataclysm-cleanwater-build/scripts/safe-build`:

```bash
# Fast daily SDL3 + Sound game build -> out/build/dev-fast/cataclysm-tiles (CATA_PCH=ON, TESTS=OFF)
cmake --preset dev-fast
.agents/skills/cataclysm-cleanwater-build/scripts/safe-build \
  cmake --build --preset dev-fast --target cataclysm-tiles

# Headless sim + <3s standalone L0/L1 tests -> out/build/dev-headless/
cmake --preset dev-headless
.agents/skills/cataclysm-cleanwater-build/scripts/safe-build \
  cmake --build --preset dev-headless --target ccb_headless
ctest --test-dir out/build/dev-headless/tests/standalone --output-on-failure

# Focused Catch2 suite (only when C++ unit tests are explicitly requested)
cmake --preset dev-tests -DCATA_TEST_SUITE=focused -DCATA_TEST_FILES="foo_test.cpp"
.agents/skills/cataclysm-cleanwater-build/scripts/safe-build \
  cmake --build --preset dev-tests --target cata_test-tiles

# Full preset (SDL3 + Localization + Catch2 suite, matches CI CMake configuration)
cmake --preset linux-tiles-sounds-x64
.agents/skills/cataclysm-cleanwater-build/scripts/safe-build \
  cmake --build --preset linux-tiles-sounds-x64 --config RelWithDebInfo --target cataclysm-tiles
```

Add `-DLOCALIZE=ON -DLANGUAGES=zh_CN` when Chinese translations are needed in `dev-fast`. On macOS use `--preset macos-dev-fast`; on Windows use `--preset windows-dev-fast` (or `windows-tiles-sounds-x64-msvc`).

## Android APK (`arm64-v8a` 64-bit SDL3)

Default ABI is `arm64-v8a` Stable Release, run from `android/` (output: `android/app/build/outputs/apk/stable/release/`):

```bash
MEM_AVAIL_MIB=$(awk '/MemAvailable:/ {printf "%d", $2/1024}' /proc/meminfo)
JOBS=$(( (MEM_AVAIL_MIB - 3072) / 2560 ))
[ "$JOBS" -lt 1 ] && JOBS=1
../.agents/skills/cataclysm-cleanwater-build/scripts/safe-build \
  ./gradlew --no-daemon --console=plain -Pj="$JOBS" -Dorg.gradle.workers.max="$JOBS" \
  -Pabi_arm_32=false -Pabi_arm_64=true \
  -Pabi_x86_32=false -Pabi_x86_64=false :app:assembleStableRelease
```

## Translations

```bash
msgfmt -c --statistics -o /dev/null lang/po/zh_CN.po
make -C lang LANGUAGES=zh_CN
```
