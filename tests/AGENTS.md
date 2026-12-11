# `tests/` agent instructions / `tests/` 测试规范

Applies to `tests/`, `tests/standalone/`, and Lua Platform v1 tests. Read root `AGENTS.md` and `ai/test-matrix.yml` first.
测试必须快速、可复现、直指契约；优先选择能证明行为变化的最低层验证金字塔层级。

## 1. 3-Tier Test Routing Pyramid / 三层测试路由金字塔

Always author and execute tests at the fastest tier that proves the contract:

| Tier | Scope | Target / Runner | Cost |
| --- | --- | --- | --- |
| Tier 1 | Pure `L0`/`L1` logic, codecs, `CommandDispatcher`, `sim_link_probe` | `tests/standalone/` (`CTest`) | `< 3s`, zero data load |
| Tier 2 | Zero-UI deterministic sim, replay, & Lua Platform v1 | `ccb_headless`, `headless_cli_test.py`, `CATA_TEST_SUITE=lua` | `0s` C++ rebuild for `.lua` |
| Tier 3 | Core cross-domain integration, save/load round-trips | `cata_test` / `cata_test-tiles` (`CATA_TEST_SUITE=focused`) | Full-engine link |

1. **Tier 1 (`tests/standalone/`)**: Author new pure simulation, protocol, `ChoiceSpec`, or `component_codec` tests here first:
   ```sh
   cmake -S tests/standalone -B out/standalone
   cmake --build out/standalone --parallel
   ctest --test-dir out/standalone --output-on-failure
   ```
2. **Tier 2 (`ccb_headless` & `.lua`)**: Run deterministic simulation (`--seed <u64> --turns <n> --verify-only`), replay CLI checks (`tests/headless_cli_test.py`), and Lua Platform v1 suites (`-DCATA_TEST_SUITE=lua`) without GUI linking:
   ```sh
   ./out/build/linux-tiles-sounds-x64/src/RelWithDebInfo/ccb_headless --seed 20261207 --turns 10 --verify-only
   python3 tests/headless_cli_test.py --binary <headless_bin> --basepath .
   cmake --build out/build/linux-tiles-sounds-x64 --target cata_test-tiles --parallel
   ```
3. **Tier 3 (`cata_test` / `cata_test-tiles`)**: Restricted to core cross-domain integration probes and save/load round-trips. Iterate with `-DCATA_TEST_SUITE=focused -DCATA_TEST_FILES=<file>.cpp`; append focused `TEST_CASE`s to existing domain `*_test.cpp` files instead of spawning tiny single-case files:
   ```sh
   ./out/build/linux-tiles-sounds-x64/tests/RelWithDebInfo/cata_test-tiles "[focused_tag]" --rng-seed 20261207
   ```

## 2. File Size & High-Signal Assertion Rules / 测试规模与高信号断言

- **Single test file `<= 600` lines**: Split oversized fixtures or multi-domain suites cleanly along domain boundaries; never create new monolith test files.
- **High-signal assertions**: Assert state invariants, `CommandResult` / `ChoiceSpec` payloads, `WorldMutationLog` transitions, and deterministic RNG behaviour (always pin and report `--rng-seed`).
- **Ban brittle UI layout tests**: NEVER write assertions coupled to ASCII whitespace padding, fixed column widths, line wrapping, or exact UI prose formatting; assert on `ui_model` or `ChoiceSpec` payloads instead.
- **Zero production pollution**: Reuse shared fixtures (`tests/test_support_sources.txt`); keep test-only `#ifdef` branches out of `src/`.
- **Forbidden caches**: NEVER scan, read, index, or modify `tests/obj-lua/` or `obj-lua/`.

## 3. 中文快速约束

- 新纯逻辑测试优先进入 `tests/standalone/`；零 UI 确定性回放与 Lua 变更优先使用 `ccb_headless` 与 `CATA_TEST_SUITE=lua`。
- 单测试文件上限 `600` 行；禁止编写脆弱的 UI 空白排版或字符对齐断言，且严禁在生产源码中添加测试专用分支。
