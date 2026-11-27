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

## Phase 1

### Wave 1A (WP1.1 + WP1.2 + WP1.3)
- **WP1.1 (Control Unification)**: Eliminated legacy proxy ownership (`D5: 65 -> 0`); unified control APIs in `src/player_control.{h,cpp}` and `src/sim/control/player_control_modes.{h,cpp}` (`68961b47378`).
  - Remaining `is_remote_player(` sites audited in `src/`: 8 code hits + 1 comment (`src/mp_gamestate.h:68`, `src/domains/multiplayer/mp_gamestate_partner.cpp:203,416`, `src/domains/npc/npc_rules_messaging.cpp:17,171,180`, `src/domains/character/char_health_stamina_weariness.cpp:244,257,289`; comment in `src/mp_world_state.h:182`).
- **WP1.2 (Activity Handlers Retirement)**: Eliminated legacy `activity_handlers` dispatch (`D1: 125 -> 0`; `d28deaf4d34`); deleted `src/activity_handlers.{h,cpp}`, migrated `ACT_FILL_LIQUID` (`src/activities/fill_liquid_activity.{h,cpp}`), `ACT_REPAIR_ITEM` (`src/repair_activity.{h,cpp}`), and `ACT_TRAVELLING` (`src/activities/travel_activity.{h,cpp}`) to `activity_actor` + `src/activities/activity_helpers.h`.
- **WP1.3 (C++ EOC Engine Retirement)**: Retired C++ `effect_on_condition` runtime & queues (`D2: 102 -> 0`; `12ae21ab015`); deleted `effect_on_condition.{h,cpp}` and `eoc_json_loader.{h,cpp}`; moved delayed work to `lua_turn_task` + `delayed_effect`; logged `BC-001` in `ai/refactor/behavior-changes.md` (legacy save EOC keys skipped safely on load); regenerated `data/reference/json/*`, `data/lua/reference/*`, `ai/lua-first-replacement-ledger.yml`, and synced `tools/json_api/test_generate_contracts.py` (`observed_types: 73`); preserved `Q4=(1387, 1804)`.
- **Integration & Test Fixes**: Enforced `PCH=0` for GCC 16 transitive `.d` safety; updated `tests/eoc_test.cpp` (`sol::lib::base`, declaration order, `turn_tasks` cleanup), `tests/plant_test.cpp` (`runtime_world_ready( true )` in `reset_test_globals()`), `tests/player_helpers.cpp` (`dummy.activity = player_activity()` in `clear_character()`), `tests/refactor_save_roundtrip_test.cpp` (`isolated_save_world` saves/restores active Lua runtimes and clears turn tasks), `data/mods/TEST_DATA/plant_test.lua` (fixed `payload.numbers` keys `plant_count`/`reduction_turns`/`water_added`), `data/mods/TEST_DATA/damage_types.{json,lua}`, and `data/mods/Xedra_Evolved/character_timers.lua` (`ccb.tasks.has_character_turn` guard on `character_ready`).
- **Wave 1A Verification**:
  - `cataclysm` (`TILES=0`, `PCH=0`), `tests/cata_test` (`PCH=0`), `ccb_sim`, standalone `ctest` (`14/14` passed).
  - MCP: `tools/dev_mcp/smoke_e2e.py` (`18/18`), `tools/dev_mcp/scenario_regression.py --verify-determinism` (`8/8` x2 deterministic).
  - Catch2 (`--rng-seed 20261125 --order lex`, compared against `ai/refactor/catch2-baseline.json`): Batch B1 (`191` cases / `676` entries: `25` known baseline, `0` new), Batch B2 (`169` cases / `282` entries: `6` known baseline, `0` unexpected; `authoritative_automove_result_retries_an_opened_door_but_not_a_blocked_or_replaced_route` verified `29/29` assertions once `clear_map()` warmed), `[xedra_evolved]` (`36/36` passed, `0` failures), isolated `lua_platform_bionic_semantics_match_legacy_character_operations` (`309` assertions passed).
  - Updated `ai/refactor/ratchet.json` (`D1=0, D2=0, D5=0, B2=0, Q4=(1387,1804), G1=5549, G2=990, G3=885, G4=5052, F1=155, F2=512, S1=1391, S2=126, S3=27, H1_total=2552`).

### Wave 1B (WP1.5): Root UI / Lua Bucketing, Large Lua Splitting & `TILES=1` Fix
- **Root Legacy UI Bucketing & `TILES=1` Fix**:
  - Moved 48 legacy frontend/UI files out of `src/` root into `src/legacy_frontends/{sdl,audio,curses,imgui,render3d,menus,input}`.
  - Extracted legacy mouse UI handling into `src/legacy_frontends/input/game_mouse_ui.cpp` and routed tile-options notifications via `src/legacy_frontends/ui_options_bridge.h`, preserving `FORBIDDEN_DOMAINS_UI_HEADERS` while making `TILES=1 SOUND=1` build and link green.
- **Root Lua Platform Relocation & Modular Splitting**:
  - Added UI bridges `interaction_ui_bridge.h`, `dialogue_ui_bridge.h`, and `crafting_category_bridge.h` with zero additions to `SCRIPTING_LEGACY_UI_ALLOWLIST` and all `17 + 10` `ccb::core::` headless guards preserved (`check_ui_blocking.py --check`: `files=523, legacy_calls=452, headless_guards=703`, 0 errors).
  - Moved all 61 root `src/lua_platform*.cpp` files into `src/scripting/lua_platform/` and split all oversized modules so `ls -1 src/lua_platform*.cpp` is `0`, every file under `src/scripting/` is `<= 800L` at depth `<= 3`, and all `new_usertype<...>` registrations stay in top-level `src/scripting/lua_platform/lua_platform_*.cpp`.
  - Updated `Makefile`, `src/CMakeLists.txt`, `android/app/jni/CMakeLists.txt`, `tools/lua_api/*`, `tools/agent/*`, `tools/ci/*`, and `ai/*.yml`; regenerated `data/lua/reference/ccb_platform_{native_inventory,api_v1,api_v1_coverage}.json` and `ai/lua-first-replacement-ledger.yml`; pruned redundant duplicated `G3/H1` `#include`s across 80 split `.cpp` files (`189` removed).
- **Wave 1B Verification & Ratchet**:
  - Builds: `cataclysm` (`TILES=0`) and `cataclysm-tiles` (`TILES=1 SOUND=1`) compiled and exited `0` (`--version`); `tests/cata_test` built cleanly; `build/standalone` built cleanly (`ctest` `14/14` passed); `build/compile-db/compile_commands.json` refreshed (`0` stale `src/lua_platform_*.cpp` paths).
  - Checks: `check_platform_{native_inventory,contract,coverage}.py`, `check_luals_declarations.py`, `check_cmake_contract.py`, `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check`, `check_lua_first_replacement_ledger.py --check`, `check_project_metadata.py`, and Python unittest suites (`tools/lua_api` 96 tests/11 skipped, `tools/agent` 198, `tools/ci` 13) passed.
  - Catch2 (`--rng-seed 20261125 --order lex`): `[refactor_safety]` (`376` assertions / `9` cases), `[eoc_compat]` (`55` / `5`), `[uilist]` (`4` / `2`), and `lua_platform_interaction_options_use_active_companions_in_native_order,lua_platform_translation_fallback_and_lifetime` (`133` / `2`) passed.
  - MCP: `smoke_e2e.py` (`18/18` passed), `scenario_regression.py --verify-determinism` (`8/8` x2 deterministic, `0` errors / `0` debugmsg).
  - Ratchet (`check_refactor_completion.py --wp --update-ratchet`): `Overall: PASSED` — `root_forbidden_ui_and_lua=0`, `G1=5430, G2=984, G3=868, G4=5036, U1=792, U2=728, U3=1195, T1=649, T2=1095, F1=152, F2=497, S1=1282, S2=89, S3=27, H1_total=2519` (`character.h=589, map.h=592, item.h=546, vehicle.h=370, npc.h=422`), `Q4=(1387, 1804)`, `B2=0`.

### Wave 1C (WP1.4): Header Hygiene, Giant Actor Header Splits & `H1 <= 70%`
- **Protection Manifest, Forward Headers & Include-Hygiene Gate**:
  - Added `ai/refactor/include-cleaner-protected.yml` (`TILES`, `SDL_SOUND`, `_WIN32`, `__ANDROID__`, `LOCALIZE`, platform/UI headers & conditional-block preservation rules).
  - Added 7 missing `src/core/*_fwd.h` headers (`avatar`, `npc`, `monster`, `creature`, `vehicle`, `overmap`, `itype`).
  - Added `tools/agent/check_include_hygiene.py` (`--manifest-only`, `--check`, `--apply`, conditional-directive & protected-header filtering) + `tools/agent/test_include_hygiene.py` (`15` tests combined with `test_check_refactor_completion.py` passing), wired `include_hygiene_manifest_ok` and `--check-include-cleaner` into `tools/agent/check_refactor_completion.py`, `ai/test-matrix.yml`, and `ai/task-router.yml`.
- **Giant Header Splits**:
  - Split `src/activity_actor_definitions.h` (`5,064L` -> `17L` umbrella) into `src/activities/actor_defs_common.h` and `src/activities/actor_defs_01.h..10.h` (all `<= 587L`).
  - Split `src/iuse_actor.h` (`1,398L` -> `9L` umbrella) into `src/domains/iuse/iuse_actor_{transform_tools,combat_medical,world_misc}.h` (all `<= 521L`). (`S3: 27 -> 25`).
  - Restored `src/CMakeLists.txt` formatting outside the C++ glob and regenerated `build/compile-db/compile_commands.json`.
- **Conditional-Safe Header Hygiene & `H1 <= 70%` Fan-in Reduction**:
  - Sub-pass 3A (`check_include_hygiene.py --apply` on `domains/activities/session/scripting`): removed `122` includes across `96/453` files (`G3: 868 -> 820`, `H1: 2519 -> 2499`).
  - Sub-pass 3B (`prune_g3_h1_includes.py --skip-conditional-macro-files` on `domains/activities/session`): modified `337/354` files, removing `1,614` redundant `G3/H1` includes (`G3: 820 -> 487`, `H1: 2499 -> 1218`).
  - Audited all `340` modified `.cpp` files via `-fsyntax-only` and repaired `2` Sub-pass 3A false positives (`basecamp_platform_escrow.cpp`, `iuse_radio_devices.cpp`), driving `H1_total` to `1213`.
- **Wave 1C Verification & Phase 1 Metrics**:
  - Builds: `cataclysm` (`TILES=0`), `cataclysm-tiles` (`TILES=1 SOUND=1`), `tests/cata_test`, `build/standalone` (`ctest 14/14`), and `build/compile-db` all built and exited `0`.
  - Checks & unit tests: `check_platform_{native_inventory,contract,coverage}.py`, `check_luals_declarations.py`, `check_cmake_contract.py`, `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`), `check_project_metadata.py`, and `unittest discover -s tools/agent` (`203` tests OK).
  - Catch2 (`--rng-seed 20261125 --order lex`): `[refactor_safety]` (`376` assertions / `9` cases), `[eoc_compat]` (`55` / `5`), and `ACT_FILTER` (`activity_tracker_*`: `1,835` assertions / `4` cases) passed.
  - MCP: `smoke_e2e.py` (`18/18` passed), `scenario_regression.py --verify-determinism` (`8/8` x2 deterministic, `0` errors / `0` debugmsg).
  - Phase 1 Gate (`check_refactor_completion.py --wp` and `--phase 1 --update-ratchet`): `Overall: PASSED` — `G3=487` (`<= 868`), `S3=25`, `H1_total=1213 <= 1790` (`character.h=304 <= 416`, `map.h=302 <= 415`, `item.h=267 <= 401`, `vehicle.h=169 <= 256`, `npc.h=171 <= 302`), `D1=0, D2=0, D5=0, root_forbidden_ui_and_lua=0, B2=0, Q4=(1387, 1804)`.

### Phase 1 Exit Gate (L5/L6 Verification & Tag)
- **Exit-Gate Fixes**:
  - `[R1-Fix]` (`4ee123393e7`): Moved projectile damage-type `onhit_effects` into `Creature::deal_projectile_attack` before `deal_damage()` with `safe_reference<Creature>` guards, fixing `shot_custom_damage_type` on one-shot kills (`Damage_type_EOCs` / `Damage_type_effectiveness_vs_monster_resistance` / `shot_custom_damage_type`: `113,531 assertions in 3 test cases` passed).
  - `[R1-Fix2]` (`4f0b17686b2`): Guarded `Character::die` and `npc::die` with `safe_reference<Creature>` across `mission::on_creature_death` callbacks (fixing `npc_death_callbacks_cannot_fail_replacement_missions` UAF `SIGABRT`), removed obsolete retired-EOC `rng( 0, 0 )` draw in `remote_security_scan_survives_save_and_owner_choice_without_reroll`, and switched `tests/refactor_save_roundtrip_test.cpp` to `set_active_runtimes( {} )` (`456 assertions in 11 test cases` passed).
  - `[R1-Fix3]` (`b12a24e41df`): Assigned the `followers` faction before `g->load_npcs()` in `autonomy_test_follower` (`tests/npc_autonomy_test.cpp`), preventing `test_talker` (`NC_DOCTOR`, `tacoma_commune`) from triggering `shop_restock()` fallback zones and ground item dumps across surrounding 3x3 tiles.
- **L5 Full Catch2 Sweep** (`/tmp/phase1_l5_report.json` + `[R1-Fix3]`):
  - Executed `4,112/4,112` tests sequentially in cgroup-isolated `env PATH=` batches (`missing_count=0`, `unexpected crashes=0`): `3,958` passed in initial 8 batches, `12/13` batch-noise failures passed isolated, and final `1/13` (`npc_prioritizes_urgent_team_treatment_before_optional_weapon_retrieval`) fixed by `[R1-Fix3]` and verified across seeds `1, 2, 3, 42, 20261125` (`15 assertions in 1 test case` each) plus full `[npc][autonomy]` (`934 assertions in 63 test cases`, `--rng-seed 20261125 --order lex`).
  - `141` pre-existing Phase 0 baseline failures reproduced, `19` baseline failures now passing, and `1` known pre-existing baseline-failed `src/uilist.cpp:452` abort (`glide_choice_preview_does_not_try_to_escape_restraints`) -> `0` new regressions vs Phase 0 baseline.
- **L6 Benchmarks**:
  - Simulation (`bench_refactor_perf.py`, 3 runs x 1,000 turns, seed `20261125`): `mean_ms_per_turn = 16.835203` (`min=16.798983, median=16.851039, max=16.855586, stdev=0.031449`, `+4.01%` vs Phase 0 `16.186161`, within `<= 110%` cap `17.805`; `monsters_cleared=137`, `0` debugmsg errors).
  - Incremental rebuild (`src/character.h` comment touch, `PCH=0`, `CCB_MAX_JOBS=3`, `ODIR=build/obj-release`): `4388.759554s` across `967` transitive units (`~4.54s/unit`, direct `H1(character.h)` reduced `595 -> 304`, `-48.9%`; post-restore warm noop `0` units compiled).
- **Phase 1 Gate (`check_refactor_completion.py --compile-commands build/compile-db/compile_commands.json --phase 1`, `ast=libclang`)**: `Overall: PASSED` (`D1=0, D2=0, D5=0, root_forbidden_ui_and_lua=0, H1_total=1213 <= 1790, Q4=(1387, 1804), B2=0`). Tagged `r-phase1-done`.

## Phase 2

### Wave 2A (WP2.1 + WP2.2 + WP2.6): WorldRuntime, SimulationRegion, IScriptHookRegistry & ContentDatabase
- Implemented:
  - L0 forward declaration header: `src/core/world_services_fwd.h` (0 includes).
  - L1 runtime/services & content/config: `src/sim/world/world_runtime.{h,cpp}` (`TurnClock`, `RandomSource`, `SeededRandomSource`, `WorldRuntimeServices`, `WorldRuntime`), `src/sim/world/simulation_region.{h,cpp}` (`ObserverId`, `SimulationRegion`, `SimulationRegionRegistry`), `src/sim/world/content_database.{h,cpp}`, `src/sim/world/sim_config.{h,cpp}`, `src/sim/scripting/script_hook_registry.{h,cpp}` (`IScriptHookRegistry`, `NullScriptHookRegistry`, `mount_default_script_hook_registry`).
  - L2 Lua hook adapter & lifecycle mount/unmount: `src/scripting/lua_platform/lua_script_hook_adapter.{h,cpp}`, wired in `src/scripting/lua_platform/rt_services/lifecycle.cpp` and `src/scripting/lua_platform/loader/mod_lifecycle.cpp`.
  - Session & legacy game integration: `src/mp_world_session.{h,cpp}` (`SimulationRegion` backing active regions), `src/domains/game/legacy_runtime.h`, `src/game.h`, `src/domains/game/game_lifecycle.cpp`, `src/domains/game/game_helpers.cpp`.
  - Governance & L1 boundary enforcement: `ai/refactor/legacy-runtime-allowlist.txt`, `ai/refactor/sim-thread-boundary.md`, `tools/agent/check_arch_boundaries.py`, `tools/agent/test_arch_boundaries.py`.
  - Standalone tests: `tests/standalone/world_runtime_test.cpp` registered in `tests/standalone/CMakeLists.txt`.
- Verified:
  - `ctest --test-dir build/standalone --output-on-failure`: `100% tests passed out of 15` (including `world_runtime`).
  - `python3 tools/agent/check_arch_boundaries.py --check --strict-target`: `Architecture boundary check passed (0 errors, 0 warnings)`.
  - Sequential `safe-build` (`cataclysm`, `cataclysm-tiles`, `tests/cata_test`): all 3 compiled and linked (`exit code 0`), `tests/build` absent and `build/obj-tests-saved` intact.
  - Catch2 (`--rng-seed 20261125 --order lex`): `[refactor_safety]` passed (`All tests passed (376 assertions in 9 test cases)`).
  - `python3 tools/agent/check_refactor_completion.py --compile-commands build/compile-db/compile_commands.json --wp --update-ratchet` and `--phase 2`: `Overall: PASSED` (`G1=5415, G4=5036, S1=1282, H1_total=1213, D1=0, D2=0, D5=0, B2=0, Q4=(1387, 1804)`).

### Wave 2B (WP2.3 + WP2.4 + WP2.5): WorldCommand Framework, WorldMutationLog/MessageSink, ModifierStack Speed/Dodge Pilot & ActorCapabilities
- Implemented:
  - WP2.3 Typed Command Protocol (`src/protocol/command.h`, `src/protocol/command.cpp`, `src/protocol/command_json.cpp`, `src/protocol/command_json_writer.cpp`): `ActorRef`, `ChoiceKind`/`ChoiceOption`/`ChoiceSpec`, `CommandStatus`/`CommandResult`, first 4 command value objects (`WalkMoveCmd`, `PickupCmd`, `ThrowCmd`, `CastSpellCmd`), `WorldCommand` variant envelope, and pure-STL RFC-8259 JSON encode/decode.
  - WP2.4 Mutation & Event/Message Spine (`src/sim/world/mutation_scope.h`, `src/sim/world/world_mutation_log.{h,cpp}`, `src/sim/world/message_sink.{h,cpp}`, `src/sim/world/command_dispatcher.{h,cpp}`): order-preserving dirty tile/entity deduplication, monotonic `DomainEvent` + `MessageSpec` buffering, observer-relative 1st/3rd-person `MessageSink` rendering with distance filtering, `CommandDispatcher` authority + JSON dispatch, wired `WorldMutationLog` + `MessageSink` into `src/sim/world/world_runtime.h`, extended `src/event_bus.{h,cpp}` with `domain_event_subscriber` / `publish_domain_event` / `publish_mutation_log`, and added `activity_actor::declare_mutations()` + `pickup_activity_actor::declare_mutations()` override (`src/activity_actor.{h,cpp}`, `src/activities/actor_defs_03.h`).
  - WP2.5 Unified Modifiers & Capabilities (`src/sim/stats/modifier_stack.{h,cpp}`, `src/sim/actors/actor_capabilities.{h,cpp}`): `ModifierStack` deterministic evaluation pipeline with per-stat dirty tracking, `ActorCapabilities` presets, live speed & dodge pilots in `Character::recalc_speed_bonus()` (`src/domains/character/char_stats_encumb.cpp`) and `Character::get_dodge()` (`src/domains/combat/melee_damage.cpp`), and zero-`H1` L4 bridges (`src/domains/game/legacy_command_bridge.{h,cpp}`, `src/mp_pickup.cpp`, `src/domains/creatures/creature_capabilities.{h,cpp}`).
  - Tests: `tests/standalone/{command_framework_test,world_mutation_log_test,modifier_stack_test}.cpp` (`tests/standalone/CMakeLists.txt`) and `tests/modifier_stack_equivalence_test.cpp` (`[modifier_stack][refactor_safety]`).
- Verified:
  - `ctest --test-dir build/standalone --output-on-failure`: `100% tests passed out of 18`.
  - `python3 tools/agent/check_arch_boundaries.py --check --strict-target`: `0 errors, 0 warnings`; `check_ui_blocking.py --check`: `0 errors` (`files=525, legacy_calls=452, headless_guards=703`); `check_project_metadata.py`: valid; `unittest discover -s tools/agent`: `205` tests OK.
  - Sequential `safe-build` (`cataclysm`, `cataclysm-tiles`, `tests/cata_test`): all 3 compiled and linked (`exit code 0`), `tests/build` absent and `build/obj-tests-saved` intact.
  - Catch2 (`--rng-seed 20261125 --order lex`): `[refactor_safety]` passed (`489 assertions in 12 test cases`), dodge/speed/mp_throw/activity_tracker batch passed (`12496 assertions in 13 test cases`), and `[multiplayer]` core batch passed (`1051 assertions in 27 test cases`).
  - MCP: `smoke_e2e.py` (`ALL LIVE MCP E2E CHECKS PASSED!`) and `scenario_regression.py --verify-determinism` (`SCENARIO REGRESSION PASSED`, `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - `check_refactor_completion.py --compile-commands build/compile-db/compile_commands.json --wp --update-ratchet` and `--phase 2`: `Overall: PASSED` (zero regressions across all 26 metrics: `G1=5415, G4=5036, F1=152, F2=497, S1=1282, H1_total=1213, D1=0, D2=0, D5=0, B2=0, Q4=(1387, 1804)`).

### Phase 2 Exit Gate (L5/L6 Verification & Tag)
- **Lua & CMake Contracts**: `check_platform_native_inventory.py` (`184` Platform v1 export roots), `check_platform_contract.py`, `check_platform_coverage.py`, `check_luals_declarations.py` (`1387` classes, `1804` methods, `8032` fields), and `check_cmake_contract.py` all passed (`exit code 0`).
- **L5 Full Catch2 Sweep** (`/tmp/phase2_l5_report.json`):
  - Executed `4,115/4,115` tests sequentially across 8 cgroup-isolated `env PATH=` batches (`missing_count=0`, `crashes=[]`): `3,967` passed, `141` pre-existing baseline failures reproduced, `20` baseline failures now passing, `1` known pre-existing baseline-failed `src/uilist.cpp:452` abort (`glide_choice_preview_does_not_try_to_escape_restraints`), and all `7` initial batch-noise failures passed isolated (`unexpected_after_isolated_recheck=[]`) -> `0` new regressions vs Phase 0 baseline.
- **L6 Simulation Benchmark** (`bench_refactor_perf.py --skip-rebuild`, 3 runs x 1,000 turns, seed `20261125`):
  - `mean_ms_per_turn = 17.521345` (`min=17.319321, median=17.460354, max=17.784361, stdev=0.238444`, within `<= 110%` cap `17.805` vs Phase 0 baseline `16.186161`; `monsters_cleared=137`, `0` debugmsg errors).
- **Phase 2 Gate (`check_refactor_completion.py --compile-commands build/compile-db/compile_commands.json --phase 2`, `ast=libclang`)**: `Overall: PASSED` (`G1=5415, G2=984, G3=487, G4=5036, U1=792, U2=728, U3=1195, T1=649, T2=1095, F1=152, F2=497, S1=1282, S2=89, S3=25, H1_total=1213, D1=0, D2=0, D3=86, D4=5, D5=0, B1=2, B2=0, Q4=(1387, 1804)`). Tagged `r-phase2-done`.

## Phase 3: Domain System Unification & UI Blocking Elimination

### WP3.1: `MovementSystem` Unification, `D4` Zeroing, and Movement UI Prompt Decoupling
- **Core Changes**:
  - Added unified `ccb::domains::movement::MovementSystem` (`src/domains/movement/movement_system.h`, `movement_walk.cpp`, `movement_avatar.cpp`, `movement_vertical.cpp`, `movement_actors.cpp`) with zero `game.h` / `avatar.h` / `g->` dependencies inside `src/domains/movement/`.
  - Consolidated all 5 movement paths (`game::walk_move`, `game::vertical_move`, `avatar_action::move`, `monster::move()` door/step/drag, `npc::move_to()`, and `mp_inv_host_starters` `WalkMoveCmd` dispatch) through `MovementSystem`, recording `WorldMutationLog` (`entity_moved`) events.
  - Extracted movement UI prompts into `src/legacy_frontends/menus/movement_prompts.{h,cpp}` (`confirm_movement_yn`, `confirm_water_affect_items`, `confirm_non_hostile_melee`, `query_reprogram_manhack_menu`, `select_point_menu`, `query_vertical_move_options`, `prompt_push_direction`, `run_autopeek_prompt`) and decoupled movement-slice `domains/game/` + `vertical_movement.cpp` + `avatar_action.cpp` callers.
  - Consolidated thin `game::walk_move` / `game::vertical_move` stubs into `src/domains/game/game_movement_grab_phase.cpp` (removing `game_movement_walk.cpp` and `game_movement_stairs.cpp`), replaced `game::` internal `get_avatar()`/`g->` calls with `u`/`this`, trimmed redundant `H1`/`G3` includes across the movement slice, and optimized `ModifierStack::evaluate_slot()` zero-allocation fast paths (`18/18` standalone ctest).
  - Added 5 Catch2 test cases in `tests/movement_system_test.cpp` (`[movement_system][refactor_safety]`).
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `legacy_calls=447, headless_guards=694`), `check_project_metadata.py` (`valid`), `unittest discover tools/agent` (`205 tests OK`).
  - Builds: `cataclysm`, `cataclysm-tiles`, and `tests/cata_test` all compiled and linked cleanly (`tests/build/` absent, `build/obj-tests-saved/` intact).
  - Catch2 (cgroup-isolated): `[movement_system],[refactor_safety]` (`523 assertions in 17 test cases`), movement golden suite (`3319 assertions in 67 test cases`), multiplayer suite (`1051 assertions in 27 test cases`) — all passed.
  - MCP & Perf: `tools/dev_mcp/smoke_e2e.py` (`ALL LIVE MCP E2E CHECKS PASSED!`), `tools/dev_mcp/scenario_regression.py --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`), `bench_refactor_perf.py --skip-rebuild --sim-runs 1` (`mean_ms_per_turn = 16.730634`, `<= 17.805` cap, `monsters_cleared=137`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `D4: 5 -> 0`, `G1: 5415 -> 5399`, `G2: 984 -> 977`, `G3: 487 -> 482`, `U1: 792 -> 784`, `U2: 728 -> 719`, `U3: 1195 -> 1188`, `T1: 649 -> 642`, `T2: 1095`, `F1: 152 -> 148`, `F2: 497 -> 496`, `H1_total: 1213 -> 1210`, `Q4=(1387, 1804)`.

### WP3.2: `InventorySystem` and `items` / `iuse` / `activities` UI Prompt Decoupling
- **Core Changes**:
  - Added `ccb::domains::items::InventorySystem` (`src/domains/items/inventory_system.{h,cpp}`) handling `PickupCmd` and `execute_pickup_selection(...)` via `Pickup::do_pickup(..., Pickup::interaction::unattended)` with `WorldMutationLog` (`DomainEventKind::item_transferred`, `tag="pickup"`) and zero `game.h` / `avatar.h` / `g->` dependencies inside `src/domains/items/inventory_system.*`.
  - Extracted item/iuse/activity UI prompts into `src/legacy_frontends/menus/item_prompts.{h,cpp}` (`confirm_item_yn`, `confirm_actor_item_yn`, `notify_item_popup`, `notify_item_popup_or_headless`, `choose_item_menu`, `choose_item_label`, `choose_item_at_points`, `choose_spellbook_spell`, `browse_item_descriptions`, `prompt_item_int`, `prompt_item_query_int`, `prompt_item_string`, `prompt_item_text_imgui`, `prompt_yes_no_always_never`, `prompt_friends_me_cancel`, `scoped_item_banner`).
  - Decoupled all 12 `src/activities/*.cpp` prompt sites, all 34 `src/domains/iuse/*.cpp` files, `src/iuse.cpp`, `src/iuse_actor.cpp`, `src/pickup.cpp`, `src/player_activity.cpp`, `src/domains/map/map_items_consume.cpp`, `src/item_unload.cpp`, `src/item_healing.cpp`, and `src/item_repair.cpp` (`U1 = U2 = 0` across these modules), stripped `core/ui_prompt_hook.h` and unused UI includes, and tightened 45 entries in `ai/ui-blocking-budget.json` to `0/0`.
  - Added 2 Catch2 regression cases in `tests/inventory_system_test.cpp` (`[inventory_system][refactor_safety]`).
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `legacy_calls=344, headless_guards=537`).
  - Incremental WP build: `cataclysm` and `tests/cata_test` built cleanly via `safe-build` (`tests/build/` absent, `build/obj-tests-saved/` intact).
  - Catch2 (cgroup-isolated): `[inventory_system],[refactor_safety]` passed (`535 assertions in 19 test cases`); `[pickup],[wield],[iuse],[iuse_actor],[unload],[repair]` hit only the 2 pre-existing `catch2-baseline.json` failures (`refit_item_inside_spillable_container`, `carried_item_snapshot_preserves_identity_and_rejects_partial_input`; 0 new failures).
  - MCP checks: `tools/dev_mcp/smoke_e2e.py` (`ALL LIVE MCP E2E CHECKS PASSED!`, 18/18 checks, 0 errors), `tools/dev_mcp/scenario_regression.py --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `G4: 5036 -> 5032`, `U1: 784 -> 681`, `U2: 719 -> 562`, `U3: 1188 -> 1065`, `T1: 642 -> 632`, `F2: 496 -> 493`, `H1_total: 1210 -> 1207`, `Q4=(1387, 1804)`.

### WP3.3: `CombatSystem`, Multiplayer Combat Convergence, and Combat UI Prompt Decoupling
- **Core Changes**:
  - Extended `ccb::protocol::WorldCommand` (`src/protocol/command.{h,cpp}`, `command_json.cpp`, `command_json_writer.cpp`, `src/domains/game/legacy_command_bridge.{h,cpp}`) with `MeleeAttackCmd` (`MeleeActionKind::strike/reach/technique`) and `FirearmActionCmd`, sharing `write_item_source_ref`/`decode_item_source_ref` with `ThrowCmd`.
  - Added `ccb::domains::combat::CombatSystem` (`src/domains/combat/combat_system.{h,cpp}`) with zero `game.h`/`avatar.h`/`g->`/UI dependencies; moved authoritative melee execution from `src/mp_melee.cpp` into `CombatSystem::execute_melee`, wired `execute_throw` & `execute_firearm` with `WorldMutationLog` `DomainEventKind::combat_hit` events, and converged `src/domains/multiplayer/mp_gamestate_host_combat.cpp` (`melee`, `throw`, `firearm`) and `src/mp_melee.cpp` through `default_combat_system()`.
  - Extracted combat UI prompts into `src/legacy_frontends/menus/combat_prompts.{h,cpp}` (`confirm_combat_yn`, `notify_combat_popup`, `choose_combat_menu`, `choose_combat_label`, `prompt_combat_filter_imgui`, `prompt_slow_weapon_warning`, `open_debug_mode_menu`, `redraw_combat_ui`), decoupled all UI-bearing files in `src/domains/combat/` (`action_menus`, `action_rest`, `action_toggles`, `action_world`, `melee_attack`, `melee_reach_smash`, `ranged_target_actions`, `ranged_target_cursor`, `ranged_target_ui`), removed `resolve_headless_choice` from `combat_helpers.cpp`/`combat_internal.h`, stripped unused UI/hook headers across `src/domains/combat/*.cpp` and `src/melee.cpp`, and tightened 8 `domains/combat/*.cpp` entries in `ai/ui-blocking-budget.json` to `0/0`.
  - Added standalone roundtrip tests in `tests/standalone/command_framework_test.cpp` and Catch2 tests in `tests/combat_system_test.cpp` (`[combat_system][refactor_safety]`).
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `legacy_calls=319, headless_guards=499`).
  - Standalone & Incremental WP Build: `ctest --test-dir build/standalone` (`18/18` passed); `cataclysm` and `tests/cata_test` built cleanly via `safe-build` (`tests/build/` absent, `build/obj-tests-saved/` intact).
  - Catch2 (cgroup-isolated): `[combat_system],[refactor_safety]` (`555 assertions in 21 test cases`), `monster_attack` (`7/7`), `[melee]~[.]` (`96080 assertions in 20 test cases`), `[ranged]~[.]` (`1796 assertions in 29 test cases`), `[npc_attack]` (`420 assertions in 19 test cases`), `[multiplayer][firearm]` (`404 assertions in 14 test cases`), `[multiplayer][throw]` (`227 assertions in 9 test cases`) — all passed; `[mattack]~[.]` (`2/7` passed, all `5` failed cases in `catch2-baseline.json`; `0` unexpected regressions).
  - MCP checks: `tools/dev_mcp/smoke_e2e.py` (`ALL LIVE MCP E2E CHECKS PASSED!`, 18/18, 0 errors), `tools/dev_mcp/scenario_regression.py --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `G4: 5032 -> 5028`, `U1: 681 -> 656`, `U2: 562 -> 524`, `U3: 1065 -> 1011`, `F2: 493 -> 491`, `G2=977`, `T2=1095`, `H1_total=1207`, `Q4=(1387, 1804)`.

### WP3.4: Crafting, Construction, Butchery, & `iexamine` UI Prompt Decoupling + Autodoc FSM
- **Core Changes**:
  - Added `src/legacy_frontends/menus/crafting_prompts.{h,cpp}` (`CRAFTING_PROMPT_CANCEL`, `confirm_crafting_yn`, `notify_crafting_popup`, `choose_crafting_menu`, `try_choose_headless_crafting_menu`, `is_crafting_prompt_headless`, `prompt_crafting_text_imgui`) and `src/legacy_frontends/menus/iexamine_prompts.{h,cpp}` (`IEXAMINE_PROMPT_CANCEL`, `confirm_iexamine_yn`, `notify_iexamine_popup`, `choose_iexamine_menu`, `choose_iexamine_label`, `try_choose_headless_iexamine_menu`, `is_iexamine_prompt_headless`, `prompt_iexamine_query_int`, `prompt_iexamine_text_imgui`), plus `confirm_actor_yn_or_decline(...)` in `src/legacy_frontends/menus/item_prompts.{h,cpp}` (`+0 H1_total`).
  - Extracted the `iexamine::autodoc` interactive decision flow into pure state machine `ccb::domains::iexamine::step_autodoc(...)` (`src/domains/iexamine/autodoc_fsm.{h,cpp}` + `tests/autodoc_fsm_test.cpp` tagged `[autodoc_fsm][iexamine][refactor_safety]`).
  - Decoupled all WP3.4 prompt sites (`U1 = U2 = 0` across `src/construction.cpp`, `src/crafting.cpp`, `src/butchery.cpp`, `src/domains/game/game_butcher_examine.cpp`, `src/domains/crafting/*`, `src/iexamine.cpp`, `src/domains/iexamine/*`), stripped `core/ui_prompt_hook.h` and legacy UI headers, and tightened 29 WP3.4 entries in `ai/ui-blocking-budget.json` to `0/0`.
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `legacy_calls=173, headless_guards=301`).
  - Incremental WP Build: `cataclysm` and `tests/cata_test` built cleanly via `safe-build` (`tests/build/` absent, `build/obj-tests-saved/` intact).
  - Catch2 (cgroup-isolated): `[autodoc_fsm],[refactor_safety]` passed (`631 assertions in 23 test cases`), `[crafting]~[.]` (`24687 successes, 0 failures`), `[construction]~[.]` (`190 successes, 0 failures`), `[butchery]~[.]` (`140 successes, 0 failures`), `[iexamine]~[.]` (`105 successes, 0 failures`).
  - MCP checks: `tools/dev_mcp/smoke_e2e.py` (`ALL LIVE MCP E2E CHECKS PASSED!`, 18/18, 0 errors), `tools/dev_mcp/scenario_regression.py --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `G1: 5399 -> 5398`, `G4: 5028 -> 4988`, `U1: 656 -> 510`, `U2: 524 -> 326`, `U3: 1011 -> 885`, `T1: 632 -> 624`, `F1=148, F2=491, G2=977, G3=482, T2=1095, H1_total=1207, Q4=(1387, 1804)`.

### WP3.5: Complex Interactive FSMs (`computer_fsm`), Pure-UI Relocation, and Remaining SIM/Domain UI Prompt Decoupling
- **Core Changes**:
  - Relocated 6 pure-UI files into `src/legacy_frontends/menus/` (`armor_layers.cpp`, `ui_style_picker.cpp`, `iuse_software_{kitten,minesweeper,snake,sokoban}.cpp`).
  - Added pure terminal state machine `src/domains/computer/computer_fsm.{h,cpp}` + `tests/computer_fsm_test.cpp` (`[computer_fsm][refactor_safety]`), and extracted UI prompt facades in `src/legacy_frontends/menus/{dialogue_prompts,gameplay_prompts,mp_prompts}.{h,cpp}` (`confirm_*`, `choose_*`, `prompt_*`, `notify_*`, `wait_*`, `navigate_gameplay_list`).
  - Extended `src/scripting/lua_platform/{interaction/interaction_ui_bridge.h,rt_dialogue/dialogue_ui_bridge.h}` and `src/legacy_frontends/{menus/lua_platform_interaction_ui.cpp,imgui/lua_platform_dialogue_ui.cpp}` (`+0 H1_total`), eliminating all direct modal/headless prompt calls in `src/scripting/`.
  - Decoupled all remaining 35 budgeted files in `ai/ui-blocking-budget.json` (`0/0` across all 531 checked files) and all remaining SIM/gameplay `.cpp` prompt sites (including dialogue, magic, bionics, basecamp/factions, zones, vehicles, multiplayer client flows, liquids, mutations, body window, item disposition, and `npc::query_yn`), relocating callback-bearing custom UI handlers (`item_action`, `magic_teleporter_list`, `veh_appliance`, `veh_utils`, `martialarts`, `martial_style_selection`, plus `game::{climb_down_menu_gen,inventory_item_menu}`) into existing `src/legacy_frontends/` files (`H1_total` net `-2`).
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `files=531, legacy_calls=0, headless_guards=0`, `Global Modal Hooks: 5/5`).
  - Incremental WP Build & Standalone: `cataclysm` and `tests/cata_test` compiled and linked cleanly via `safe-build` (`tests/build/` absent, `build/obj-tests-saved/` intact); `build/standalone` ctest `18/18` passed (`1.42s`).
  - Catch2 (6G cgroup-isolated, `--order lex --rng-seed 20261125`): `[computer_fsm],[refactor_safety]` passed (`663 assertions in 24 test cases`), `[zones]~[.]` (`157` executed, `0` failures), `[camp]~[.]` (`113` executed, `1` baseline failure, `0` new), `[magic]~[.],[bionics]~[.],[bionic]~[.]` (`148` executed, `2` baseline failures, `0` new), `[lua_platform]~[.]` (`12` executed, `2` `plant_lifecycle_eocs` baseline failures, `0` new), `[dialogue]~[.],[npc_talk]~[.],[computer]~[.]` (`141` executed with `env PATH=`, `26` baseline failures, `0` new), `[vehicle]~[.]` (`863` executed with `env PATH=`, `9` baseline failures, `0` genuine regressions — `plant_vehicle_operations` failed in batch order and passed isolated `16 assertions in 1 test case`).
  - MCP checks: `tools/dev_mcp/smoke_e2e.py --binary ./cataclysm` (`ALL LIVE MCP E2E CHECKS PASSED!`, `18/18`, `0` errors), `tools/dev_mcp/scenario_regression.py --binary ./cataclysm --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `G1: 5398 -> 5346`, `G2: 977 -> 976`, `G3: 482 -> 478`, `G4: 4988 -> 4962`, `U1: 510 -> 193`, `U2: 326 -> 26`, `U3: 885 -> 739`, `T1: 624 -> 620`, `T2: 1095 -> 1087`, `F1: 148 -> 143`, `F2: 491 -> 481`, `S1: 1282 -> 1276`, `S2: 89 -> 88`, `S3=25`, `H1_total: 1207 -> 1205`, `D1=D2=D4=D5=0`, `D3=86`, `B1=2, B2=0`, `Q4=(1387, 1804)`.

### WP3.6: Multiplayer Convergence (`D3` Elimination, Observer `MessageSpec`, Virtual `activity_actor` Host Hooks)
- **Core Changes**:
  - Eliminated all `cata_mp::is_remote_player(` checks (`D3_remote: 9 -> 0`): replaced checks in `src/domains/character/char_health_stamina_weariness.cpp` (`!has_native_player_control()` preserving `legacy_proxy` physiology), `src/domains/npc/npc_rules_messaging.cpp` (`is_player_controlled() || is_player_proxy(*this)`), and `src/domains/multiplayer/mp_gamestate_partner.cpp` (`is_player_controlled() && owns_instance(...)`).
  - Eliminated global log scraping and `"You"` string-rewriting (`D3_you: 15 -> 0`): removed `mp_rewrite_first_to_third`, `fix_you_verb`, `add_third_person_s`, `host_capture_avatar_msgs`, `host_capture_vehmove_msgs`, `client_capture_avatar_msgs`, `flush_action_msgs`, and `client_msg_watermark` across `mp_gamestate_*`, `mp_world_state.h`, `mp_inv_client_view.cpp`, and `do_turn.cpp`; replaced with structured `ccb::sim::MessageSpec` queues rendered locally on each observer via `ccb::sim::MessageSink::render_spec` (`src/mp_player_feedback.{h,cpp}`, `src/mp_world_session.{h,cpp}`, `src/domains/npc/npc_rules_messaging.cpp`) and published `ccb::sim::WorldMutationLog` events/dirty tiles in combat, movement, and activity host handlers (`mp_gamestate_host_combat.cpp`, `mp_inv_host_starters.cpp`, `mp_inv_host_exec.cpp`).
  - Eliminated all `dynamic_cast<...activity_actor` chains in multiplayer (`D3_dyn: 62 -> 0`): introduced `src/activities/activity_host_context.h` and virtual host/view hooks on `activity_actor` (`src/activity_actor.{h,cpp}` + overrides in `actor_defs_01..09.h`, `p1_reload.cpp`, `p1_workout.cpp`, `p2_construction_mine.cpp`, `bionic_water_activity.{h,cpp}`, `remote_vehicle_activity.{h,cpp}`, `repair_activity.h`, `vehicle_heating.cpp`) and rewrote all multiplayer callers (`mp_inv_host_*`, `mp_inv_client_*`, `mp_gamestate_*`, `mp_internal.h`) to dispatch polymorphically.
  - Updated `tests/avatar_control_test.cpp`, `tests/mp_world_session_test.cpp`, and `tests/mp_inventory_activity_test.cpp` (added `observer_message_specs_render_locally_per_observer_without_rng_advance`).
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `files=531, legacy_calls=0, headless_guards=0`, `Global Modal Hooks: 5/5`).
  - Incremental WP Build & Standalone: `cataclysm` and `tests/cata_test` compiled and linked cleanly via `safe-build` (`tests/build/` absent, `build/obj-tests-saved/` intact); `build/standalone` ctest `18/18` passed (`1.45s`).
  - Catch2 (6G cgroup-isolated, `--order lex --rng-seed 20261125`, `env PATH=`):
    - Core `[mp_feedback],[mp_replay],[avatar][control],[player_control]`: `24/24` passed (`0` failures; includes `observer_message_specs_render_locally_per_observer_without_rng_advance` and `mp_scripted_replay_covers_core_gameplay_loop_and_invariants`).
    - `[multiplayer]~[mp_inventory_activity]~[.]`: `494` executed, `12` baseline failures, `0` new failures.
    - `[mp_inventory_activity]~[.]~ledge_jump_intents_recheck_the_gap_and_use_only_the_requesting_player~reaching_deployed_furniture_below_uses_owned_choices_and_rejects_stale_requests`: `260` executed, `2` baseline failures, `0` genuine regressions (`authoritative_automove_result_retries_an_opened_door_but_not_a_blocked_or_replaced_route` only fails on Pass 1 when first in a batch due to pre-existing first-time `clear_map()` RNG advance before `sectionStarting` reset; passes cleanly paired after `act_multiple_construction`).
  - MCP checks: `tools/dev_mcp/smoke_e2e.py --binary ./cataclysm` (`ALL LIVE MCP E2E CHECKS PASSED!`, `18/18`, `0` errors), `tools/dev_mcp/scenario_regression.py --binary ./cataclysm --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `G1: 5346 -> 5326`, `G2=976`, `G3=478`, `G4: 4962 -> 4939`, `U1=193, U2=26, U3=739`, `T1=620`, `T2: 1087 -> 1022`, `F1: 143 -> 142`, `F2=481`, `S1=1276, S2=88, S3=25, H1_total=1205`, `D3: 86 -> 0`, `D1=D2=D4=D5=0`, `B1=2, B2=0`, `Q4=(1387, 1804)`.

### WP3.7a: Core/Domains/Scripting UI Detox (`U2 -> 0`, `domains/` & `scripting/` `U3 -> 0`, Zero-Tolerance UI Gate)
- **Core Changes**:
  - Quarantined modal prompt hook and input popups out of `src/core/` and `src/` root (`U2: 26 -> 0`): moved `ui_prompt_hook.{h,cpp}` to `src/legacy_frontends/`, `input_popup.cpp` & `string_input_popup.cpp` to `src/legacy_frontends/menus/`, updated frontend includes, decoupled `src/session/live_sim_session.{h,cpp}` & `src/session/live_play_adapters.cpp` (moving `dev_bridge_prompt_handler` into `src/dev_bridge.cpp`), updated `tests/standalone/{CMakeLists.txt,ui_prompt_hook_test.cpp}`, and extracted modal/iteminfo/TUI implementations from `src/output.cpp` into `src/legacy_frontends/output_modals.cpp`.
  - Emptied `SCRIPTING_LEGACY_UI_ALLOWLIST` (`5 -> 0`) in `tools/agent/check_arch_boundaries.py`: extracted `src/recipe_categories.h` from `src/crafting_gui.h`, moved Lua inventory multi/single-pick UI selectors into `src/legacy_frontends/menus/lua_platform_interaction_ui.cpp` via `interaction_ui_bridge.h`, and stripped `inventory_ui.h` from `src/scripting/lua_platform/items/items_internal.h`.
  - Eliminated all remaining `U3` in `src/domains/` (`0` `U1/U2/U3` remaining across `src/{domains,scripting,core,session,activities}`): stripped unused UI headers, extracted `src/string_input_params.h`, routed redraw/world-gen wait/scrollable text & camp crafting/equipment selectors through `src/legacy_frontends/menus/{gameplay_prompts,crafting_prompts,item_prompts}.{h,cpp}` and `src/legacy_frontends/game_inventory.cpp` (`+0 H1`), added `target_ui::create_ui_session()` in `src/ranged.cpp`, and moved `game::game()`, `game::~game()`, `disp_NPCs()`, `look_around()`, `draw_panels()`, `draw_ter()`, and `reload_item()` into `src/game.cpp` / `src/legacy_frontends/game_inventory.cpp`.
  - Switched `tools/agent/check_ui_blocking.py` & `ai/ui-blocking-budget.json` to `zero_tolerance: true` with updated `GLOBAL_ENTRY_POINTS` and added `test_zero_tolerance_mode_rejects_any_legacy_calls_or_guards` in `tools/agent/test_ui_blocking.py`; updated `ai/project-map.yml`, `ai/test-matrix.yml`, and `tools/agent/test_arch_boundaries.py`.
- **Verification**:
  - Static checks: `check_arch_boundaries.py --check --strict-target` (`0 errors, 0 warnings`), `check_ui_blocking.py --check` (`0 errors`, `zero_tolerance=true`, `files=531, legacy_calls=0, headless_guards=0`, `Global Modal Hooks: 5/5`), `check_project_metadata.py` (`valid`), `python3 -m unittest discover -s tools/agent` (`206` tests `OK` before final C++ compile-fix iteration; `check_arch_boundaries`, `check_ui_blocking`, `check_project_metadata` re-run after all edits).
  - Incremental WP Build & Standalone: `cataclysm` and `tests/cata_test` compiled and linked cleanly via `safe-build` (`tests/build/` absent, `build/obj-tests-saved/` intact); `build/standalone` ctest `18/18` passed (`1.35s` before final non-standalone C++ fixes).
  - Catch2 (6G cgroup-isolated, `--order lex --rng-seed 20261125`, `env PATH=`): `[refactor_safety],[lua_platform]~[.],[iuse]~[.],[crafting]~[.],[camp]~[.]`: `619` test sections executed, `3` baseline failures (`npc_can_obtain_food_camp_fallback`, `plant_lifecycle_eocs`), `0` new failures.
  - MCP checks: `tools/dev_mcp/smoke_e2e.py --binary ./cataclysm` (`ALL LIVE MCP E2E CHECKS PASSED!`, `18/18`), `tools/dev_mcp/scenario_regression.py --binary ./cataclysm --verify-determinism` (`SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)` + `CROSS-RUN DETERMINISM CHECK PASSED!`).
  - Completion Gate (`--wp --update-ratchet`, `ast=libclang`): `Overall: PASSED` — `G1: 5326 -> 5318`, `G2: 976 -> 974`, `G3: 478 -> 477`, `G4: 4939 -> 4936`, `U1: 193 -> 130`, `U2: 26 -> 0`, `U3: 739 -> 650`, `T1=620`, `T2=1022`, `T3=(851,91,4)`, `F1: 142 -> 141`, `F2: 481 -> 479`, `S1=1276, S2=88, S3=25, H1_total=1205`, `D1..D5=0`, `B1=2, B2=0`, `Q4=(1387, 1804)`.



