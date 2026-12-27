# `build-scripts/` agent instructions / `build-scripts/` 构建契约

Applies to `build-scripts/`, `CMakeLists.txt`, `CMakePresets.json`, and CI/packaging build helpers. Read root `AGENTS.md` first.
构建脚本属于构建契约；所有平台与流水线必须统一对齐 `CMakePresets.json`，严禁各自派生分叉参数。

## 1. Single `CMakePresets.json` Authority / 唯一配置权威

- **`CMake + Ninja + CMakePresets.json` is the sole authoritative build configuration**: Local helpers (`build.sh`), packaging scripts, and GitHub Actions workflows MUST select presets or mirror `CMakePresets.json` cache variables directly.
- **No diverging flags**: Never invent per-script compiler flags, preprocessor definitions, or custom toolchain workarounds that diverge from `CMakeLists.txt` and `CMakePresets.json`. Update the preset or CMake definition once and consume it everywhere.
- **Authoritative build targets**: `cataclysm-tiles` (SDL3 + `SDL3_mixer`), `ccb_headless` (zero-UI simulation binary), `ccb_server` (zero-UI standalone dedicated multiplayer server), `ccb_sim` (`L0`/`L1` static library), and `tests/standalone/` (`CTest`).
- **C++17 standard**: Preserve `CMAKE_CXX_STANDARD 17` and Ninja Multi-Config / MSVC preset parity across toolchains.

## 2. Retired Backends & Mandatory Features / 已退役后端与强制开关

- **`CURSES` and `ImTui` are frozen/retired**: Do NOT add new `CURSES`, `ImTui`, or SDL2 backends, presets, or compatibility flags (`USE_SDL3=ON` is mandatory whenever `TILES=ON`).
- **Lua Platform v1 mandatory**: Keep `CATA_ENABLE_LUA_PLATFORM=ON`; never reintroduce toggles for retired Lua v5 or `catalua_ui`.
- **Legacy build files**: Do not add new targets, flags, or platform matrices to legacy `Makefile` or `.vcxproj` definitions.

## 3. Supported Presets & Script Hygiene / 预设矩阵与脚本安全

| Preset / Target | Generator | Primary Purpose |
| --- | --- | --- |
| `linux-tiles-sounds-x64` (`*-vcpkg`) | `Ninja Multi-Config` | Linux SDL3 + sound + tests |
| `dev-server` | `Ninja` | Zero-UI Linux dedicated server (`ccb_server` + Rust co-op runtime) |
| `windows-tiles-sounds-x64` (`*-msvc`, `*-clang-cl`) | `Ninja Multi-Config` / VS 17 | Windows MSYS2 / MSVC SDL3 + sound |
| `windows-release-headless` | `Visual Studio 17 2022` | Windows MSVC zero-UI release server (`ccb_server`, `TILES=OFF`, `CATA_BUILD_COOP_RUNTIME=ON`) |
| `tests/standalone/` | `CMake` + `Ninja`/`CTest` | `<3s` pure `L0`/`L1` & `sim_link_probe` |

- Quote all path expansions, fail fast (`set -euo pipefail`), preserve deterministic exit status and artifact naming, and never embed signing keys, tokens, SDK paths, or local machine state in tracked scripts.
- Shader builds (`tools/build_shaders.py`) and Android Gradle (`android/AGENTS.md`) consume the same asset/feature boundaries without redefining C++ engine switches.

## 4. Validation / 验证

```sh
cmake --list-presets
cmake --preset linux-tiles-sounds-x64
cmake --build --preset linux-tiles-sounds-x64 --target cataclysm-tiles ccb_headless ccb_server
cmake --preset dev-server
cmake --build --preset dev-server --target ccb_server
python3 tools/test_cmake_version.py
python3 tools/lua_api/check_cmake_contract.py
```

## 5. 中文快速约束

- `CMakePresets.json` 与 `CMakeLists.txt` 是唯一构建事实来源；严禁在脚本或 CI 中另行拼装分叉编译参数。
- `CURSES` 与 `ImTui` 已冻结/退役，新前端与打包脚本仅围绕 `cataclysm-tiles`（SDL3）、`ccb_headless` 与 `ccb_server`（独立零 UI 联机服务器）维护。
