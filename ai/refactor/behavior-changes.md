# R-Plan v2 Behavior Changes & Bug Register

Per R-Plan v2 §4.5, refactoring preserves existing gameplay, numeric, timing,
message, and save-format equivalence by default. Pre-existing bugs discovered
during refactoring are logged here rather than silently fixed; intentional
behavior changes require explicit registration and approval.

| ID | WP | Area | Old Behavior | New Behavior | Reason | Affected Tests | Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| BC-001 | WP1.3 | C++ `effect_on_condition` runtime & queues | C++ DDL registered `"type": "effect_on_condition"`, queued `queued_eocs`/`queued_global_effect_on_conditions`, and allowed `TEST_DATA` JSON damage-type/item EOCs | Retired `effect_on_condition.{h,cpp}` & DDL type (`D2=0`); character/avatar delayed work uses `lua_turn_task` + `delayed_effect`; legacy save EOC keys safely skipped on load (D1 save compatibility); Lua Platform v1 stubs preserve `Q4=(1387,1804)`; `TEST_DATA` `damage_types`/`eoc_items` hooks run via Lua `content.replace`/`on_use` | Complete C++ EOC engine retirement (R-Plan v2 §2.2 `D2=0`) with zero production JSON EOC definitions in `data/` | `tests/eoc_test.cpp` (`[eoc_compat]`), `Damage_type_EOCs`, `tools/json_api/test_generate_contracts.py` (`observed_types: 73`) | Verified |
| BC-002 | WP5.5 | Static declarative JSON dialogue condition & `math_parser` evaluator (`condition.h`, `src/domains/systems/condition_fun_*.cpp`) | Deferred disposition from WP1.3 ("静态 JSON 对话仍在使用的基础条件求值器留待 WP5.5 决定") | Formally retained as a read-only declarative query/expression evaluator while keeping C++ EOC runtime and queues permanently retired (`D2=0`) | Audit shows 160 active `"condition":` clauses in `data/mods/` plus declarative `dbl_or_var` expressions across `mattack_actors`, `magic_spell_stats`, `bionics`, `martialarts`, `monstergenerator`, `npc_class`, `weakpoint`, `shop_cons_rate`, and `character_knowledge`; removing it would break mod content equivalence (§4.5) without advancing §0.0 capabilities | `tests/npc_talk_test.cpp`, `tests/math_parser_test.cpp`, `tools/json_api/test_generate_contracts.py` | Verified |

## Approved R1 Identifiers

Per R-Plan v2.2 §2.2 (`R1`), identifiers flagged by cumulative WP diff analysis that are verified non-evasion artifacts (relocated pre-existing engine logic or C++ standard library methods) are registered below with explicit user approval.

| Identifier | WP | Reason | Status |
| --- | --- | --- | --- |
| `retworld` | WP4.H-B6b | Pre-existing local variable in worldfactory_ops.cpp relocated from legacy_frontends/menus/worldfactory.cpp in R4.H-B5a (247b8c894df), scanned when scripting UI bridge headers moved to legacy_frontends/menus/ | Approved |
| `find` | WP4.H-B6b | Standard C++ container/string method in options_persistence.cpp, options_data.cpp, and widget_registry_data.cpp relocated in R4.H-B5a (247b8c894df); excluded from pre-existing vocabulary only due to mission::find pattern tokenization | Approved |
| `ChoiceSpec` | WP5.0 | R-Plan v2.2 §2.2 `K1`, §3.3, and WP5.0 explicitly mandate replacing `U4_mp_reachable` blocking `confirm_*`/`choose_*` prompt port calls with non-blocking L0 `protocol::ChoiceSpec` value objects (zero callbacks, zero `legacy_frontends` dependency, verified by `B0=5` and `sim_link_probe_test`) | Approved |
| `ChoiceAnswer` | WP5.0 | Pure L0 response value object paired with `protocol::ChoiceSpec` in `src/protocol/command.h` for non-blocking `CommandDispatcher::dispatch` / `ChoiceSession` exchange (R-Plan v2.2 WP5.0) | Approved |
| `ChoiceOption` | WP5.0 | Pure L0 option value struct carried by `protocol::ChoiceSpec` in `src/protocol/command.h` (R-Plan v2.2 WP5.0) | Approved |
| `ChoiceSession` | WP5.0 | Pure L1 non-blocking choice exchange class in `src/sim/world/choice_session.{h,cpp}` (zero frontend registration, zero callbacks) recording pending `ChoiceSpec` for `CommandResult::need_choice` (R-Plan v2.2 WP5.0) | Approved |
| `query_active` | WP5.0 | Non-blocking lookup method `ChoiceSession::query_active(ChoiceSpec)` returning pre-supplied `ChoiceAnswer` or recording pending `ChoiceSpec` without mutating state (R-Plan v2.2 WP5.0) | Approved |
| `consume_active` | WP5.0 | Non-blocking lookup-and-consume method `ChoiceSession::consume_active(ChoiceSpec)` for multi-turn activity `WorldRuntime::activity_choices()` exchange (R-Plan v2.2 WP5.0) | Approved |
| `target_coord` | WP5.0 | Canonical L0 `ccb::protocol::ChoiceSpec::target_coord` factory and `ccb::protocol::ChoiceAnswer::target_coord` coordinate payload replacing synchronous tile-picker prompt port calls (R-Plan v2.2 §2.2 K1 / WP5.0) | Approved |
| `load` | WP7.2c | Standard C++/engine method (`init.cpp`, `init_split_registry.cpp`, `mapdata_split_ter_furn.cpp`, `lua_content_registry_forwarders_b.cpp`) relocated out of `src/` root in `[R7.2a]`/`[R7.2b]` and scanned when `legacy_prompt_wrappers` cleanup triggered cumulative `R7.2` family window; excluded from pre-existing vocabulary only due to `D2_eoc` `effect_on_conditions::...|load|...` pattern tokenization (`--wp-base HEAD` has `0` violations) | Approved |
| `reset` | WP7.2c | Standard C++/engine method (`init.cpp`, `init_split_registry.cpp`, `mapdata_split_ter_furn.cpp`, `lua_content_registry_forwarders_b.cpp`) relocated out of `src/` root in `[R7.2a]`/`[R7.2b]`; excluded from pre-existing vocabulary only due to `D2_eoc` `effect_on_conditions::...|reset|...` pattern tokenization (`--wp-base HEAD` has `0` violations) | Approved |
| `reserve` | WP7.2c | Standard C++/container method in relocated `[R7.2a]`/`[R7.2b]` files; excluded from pre-existing vocabulary only due to `G4` `mission::find|reserve` pattern tokenization (`--wp-base HEAD` has `0` violations) | Approved |
