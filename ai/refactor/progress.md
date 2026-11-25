# R-Plan v2 Refactor Progress Log

Baseline commit: `219e60077b59a5f2e810a1d7bb99cb4c14fb42a9`

## Phase 0

### WP0.1 + WP0.4: Metrics Ratchet & Gate Wiring
- Added `tools/agent/function_metrics.py` (`libclang` + `compile_commands.json` AST analysis with heuristic fallback) and `tools/agent/test_function_metrics.py`.
- Added `tools/agent/check_refactor_completion.py` (all R-Plan v2 §2.2 metrics G1–G4, U1–U3, T1–T3, F1–F2, S1–S3, H1, D1–D5, B1–B2, Q4; `--wp`, `--phase N`, `--final`, `--json`, `--update-ratchet`, `--compile-commands`) and `tools/agent/test_check_refactor_completion.py`.
- Initialized `ai/refactor/ratchet.json`, `ai/refactor/exemptions.yml`, `ai/refactor/l1-promoted-domains.txt`, `ai/refactor/behavior-changes.md`, and `ai/refactor/progress.md`.
- Wired `refactor-completion` (`python3 tools/agent/check_refactor_completion.py --wp`) into `ai/test-matrix.yml` and `ai/task-router.yml`.

#### Measured Phase 0 Baseline (`219e60077b5`, `libclang`)
- `G1=5592`, `G2=1057`, `G3=887`, `G4=5059`
- `U1=983`, `U2=733`, `U3=1523`
- `T1=658`, `T2=1123`, `T3`: `item` methods=`851`, forbidden=`91`, `>=4`-branch dispatch chains=`4`
- `F1 (>=300L)=156`, `F2 (>=150L)=515`
- `S1=1394`, `S2=128`, `S3=27`
- `H1_total=2561` (`character.h=595`, `map.h=593`, `item.h=574`, `vehicle.h=367`, `npc.h=432`)
- `D1=125`, `D2=102`, `D3=86`, `D4=5`, `D5=65`
- `B1=2`, `B2=0`, `Q4_lua_classes=1387`, `Q4_lua_functions=1804`

