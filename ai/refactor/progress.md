# R-Plan v2 Refactor Progress Log

Baseline commit: `219e60077b59a5f2e810a1d7bb99cb4c14fb42a9`

## Phase 0

### WP0.1 + WP0.4: Metrics Ratchet & Gate Wiring
- Added `tools/agent/function_metrics.py` (`libclang` + `compile_commands.json` AST analysis with heuristic fallback) and `tools/agent/test_function_metrics.py`.
- Added `tools/agent/check_refactor_completion.py` (all R-Plan v2 §2.2 metrics G1–G4, U1–U3, T1–T3, F1–F2, S1–S3, H1, D1–D5, B1–B2, Q4; `--wp`, `--phase N`, `--final`, `--json`, `--update-ratchet`, `--compile-commands`) and `tools/agent/test_check_refactor_completion.py`.
- Initialized `ai/refactor/ratchet.json`, `ai/refactor/exemptions.yml`, `ai/refactor/l1-promoted-domains.txt`, `ai/refactor/behavior-changes.md`, and `ai/refactor/progress.md`.
- Wired `refactor-completion` (`python3 tools/agent/check_refactor_completion.py --wp`) into `ai/test-matrix.yml` and `ai/task-router.yml`.

### WP0.2: Catch2 Golden Matrix, Baseline & Performance Baseline
- Built `ai/refactor/golden-matrix.yml`: 11/11 domains verified against `./tests/cata_test "<filter>" --list-tests --warn NoTests` (`missing=0` across all 11 domains).
- Recorded `ai/refactor/catch2-baseline.json` (`--rng-seed 20261125 --order lex`, `total_listed=4150`, `hidden_dot=117`, `executed_total=4146`): `3982` passed, `158` pre-existing failures, `0` skipped, `4` pre-existing SIGABRT aborts (`src/uilist.cpp:452`: `ledge_jump_intents_recheck_the_gap_and_use_only_the_requesting_player`, `lua_platform_interaction_menu_preserves_native_rows_and_text`, `lua_platform_interaction_menu_rejects_invalid_shapes_before_query`, `reaching_deployed_furniture_below_uses_owned_choices_and_rejects_stale_requests`), `6` flaky across Pass 1 vs Pass 2 (`reproducible=false`, 4140/4146 identical).
- Added `tools/agent/bench_refactor_perf.py` and recorded `ai/refactor/perf-baseline.json`: 1,000-turn simulation mean `16.186161s` (`16.186 ms/turn`, median `16.153951s`), warm-ccache `src/character.h` comment-touch incremental rebuild `462.050925s` (`110` recompiled units, warm noop `1.439859s`).

### WP0.3: Phase 0 Safety Nets
- Added 4 safety-net files:
  - `tests/refactor_save_roundtrip_test.cpp` (`[refactor_safety][save_roundtrip]`)
  - `tests/refactor_mp_replay_test.cpp` (`[refactor_safety][mp_replay]`)
  - `tools/dev_mcp/scenario_regression.py` (fixed-seed 8-stage MCP scenario + `--verify-determinism`)
  - `tools/dev_mcp/test_scenario_regression.py`
- Verified `./tests/cata_test "[refactor_safety]"` (`290 assertions in 6 test cases` passed) and `python3 tools/dev_mcp/scenario_regression.py --verify-determinism` (`0 errors / 0 debugmsg`, cross-run determinism passed).

### Pre-Existing `TILES=1` Baseline Build Failures (Cataloged via `make -k`)
- Sequential `make -k -j3 CCACHE=1 RELEASE=1 LOCALIZE=0 TESTS=0 TILES=1 ODIR="build/obj-tiles" cataclysm-tiles` compiled all other TUs cleanly and failed on exactly two pre-existing files in `src/domains/game/`:
  1. `src/domains/game/game_input_mouse.cpp`:
     - line 183: `error: 'is_mouse_active_for_edge_scrolling' was not declared in this scope` (`src/sdltiles.h:88`)
     - line 208: `error: 'get_display_buffer_dims' was not declared in this scope` (`src/sdltiles.h:83`)
     - line 210: `error: 'projected_window_width' was not declared in this scope` (`src/cursesport.h:93`)
     - line 211: `error: 'projected_window_height' was not declared in this scope` (`src/cursesport.h:94`)
  2. `src/domains/game/game_lifecycle.cpp`:
     - line 650: `error: 'on_tiles_options_changed' was not declared in this scope` (`src/sdltiles.h:155`)
- **Root cause**: Pre-existing FC2a split (`6f7722303a4`) stripped `sdltiles.h`/`cursesport.h` from `src/domains/game/` to satisfy `FORBIDDEN_DOMAINS_UI_HEADERS` while only verifying `TILES=0`.
- **Resolution schedule**: Per Phase 0 "no `src/` game code edits" rule, left unmodified in Phase 0. **Phase 1 WP1.5** will move legacy mouse UI input out of `src/domains/game/game_input_mouse.cpp` (and route `on_tiles_options_changed` out of `src/domains/game/game_lifecycle.cpp`) into `src/legacy_frontends/`, making `TILES=1` compile green while strictly preserving `FORBIDDEN_DOMAINS_UI_HEADERS`.

#### Measured Phase 0 Baseline & Final Merged `ratchet.json` (`libclang`)
- `G1=5592`, `G2=1057`, `G3=887`, `G4=5059`
- `U1=983`, `U2=733`, `U3=1523`
- `T1=658`, `T2=1123`, `T3`: `item` methods=`851`, forbidden=`91`, `>=4`-branch dispatch chains=`4`
- `F1 (>=300L)=156`, `F2 (>=150L)=515`
- `S1=1395` (`1394` on clean checkout + `1` generated `src/prefix.h` when built), `S2=128`, `S3=27`
- `H1_total=2561` (`character.h=595`, `map.h=593`, `item.h=574`, `vehicle.h=367`, `npc.h=432`)
- `D1=125`, `D2=102`, `D3=86`, `D4=5`, `D5=65`
- `B1=2`, `B2=0`, `Q4_lua_classes=1387`, `Q4_lua_functions=1804`

