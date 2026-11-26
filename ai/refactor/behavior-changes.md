# R-Plan v2 Behavior Changes & Bug Register

Per R-Plan v2 §4.5, refactoring preserves existing gameplay, numeric, timing,
message, and save-format equivalence by default. Pre-existing bugs discovered
during refactoring are logged here rather than silently fixed; intentional
behavior changes require explicit registration and approval.

| ID | WP | Area | Old Behavior | New Behavior | Reason | Affected Tests | Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| BC-001 | WP1.3 | C++ `effect_on_condition` runtime & queues | C++ DDL registered `"type": "effect_on_condition"`, queued `queued_eocs`/`queued_global_effect_on_conditions`, and allowed `TEST_DATA` JSON damage-type/item EOCs | Retired `effect_on_condition.{h,cpp}` & DDL type (`D2=0`); character/avatar delayed work uses `lua_turn_task` + `delayed_effect`; legacy save EOC keys safely skipped on load (D1 save compatibility); Lua Platform v1 stubs preserve `Q4=(1387,1804)`; `TEST_DATA` `damage_types`/`eoc_items` hooks run via Lua `content.replace`/`on_use` | Complete C++ EOC engine retirement (R-Plan v2 §2.2 `D2=0`) with zero production JSON EOC definitions in `data/` | `tests/eoc_test.cpp` (`[eoc_compat]`), `Damage_type_EOCs`, `tools/json_api/test_generate_contracts.py` (`observed_types: 73`) | Verified |
