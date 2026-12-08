# `tools/` agent instructions / `tools/` 工具规范

Applies to `tools/` (`tools/agent/`, `tools/lua_api/`, `tools/json_api/`, `tools/format/`, etc.). Read root `AGENTS.md` first.
工具脚本属于开发者契约接口；必须保持模块化、非破坏性检查模式以及零冗余残留。

## 1. Modularity, Size & Lifecycle / 模块化、体积与清理规则

- **Single script `<= 800` lines**: Keep every Python script under `800` lines.
- **Python submodules**: Split large parsers, schema validators, reporters, and CLI entrypoints into cohesive modules inside a Python package under `tools/<pkg>/`.
- **Delete/archive one-off migration scripts**: Remove or archive single-purpose migration scripts (`migrate_*.py`, ad-hoc audit or rewrite helpers) immediately once their migration mission completes. Never leave multi-thousand-line one-off scripts active in `tools/`.
- **Non-mutating `--check` mode**: Every generator, formatter wrapper, and contract synchronizer MUST implement a deterministic, side-effect-free `--check` mode (exiting non-zero on drift) for CI gates.

## 2. Implementation, Safety & Testing / 实现、安全与验证

- **Stdlib & pinned dependencies**: Prefer Python 3 standard library where practical; pin every third-party dependency in `tools/*/requirements.txt`.
- **CLI & schema stability**: Preserve CLI flags and JSON schemas consumed by `.github/workflows/` and `ai/test-matrix.yml`; update `unittest` suites in lockstep when changing contracts.
- **Forbidden build caches**: NEVER traverse, read, index, or emit `obj-lua/` or build output trees (enforce `ensure_no_obj_lua`; discover repository paths via `git ls-files`).
- **Authoritative scope**: Keep generated inventories synchronized with their authoritative source registries; never mask drift by relaxing checks or hardcoding stale magic counts.
- **Unit tests & lint**: Cover every parser, boundary gate, and generator with `unittest` (`test_*.py`) and pass style checks before committing:

```sh
python3 -m unittest discover -s tools/agent -p 'test_*.py'
python3 -m unittest discover -s tools/lua_api -p 'test_*.py'
python3 tools/agent/check_arch_boundaries.py --check
python3 tools/agent/check_ui_blocking.py --check
python3 tools/agent/check_project_metadata.py
make python-check
```

## 3. Subdirectory Responsibilities / 子目录职责

| Path | Ownership | Verification |
| --- | --- | --- |
| `tools/agent/` | Architecture, UI-blocking, metrics, context-pack, governance gates | `unittest discover -s tools/agent` |
| `tools/lua_api/` | Lua Platform v1 LuaLS declarations, inventories, contract checks | `unittest discover -s tools/lua_api` |
| `tools/json_api/` | Passive JSON object-type contract inventory (`ccb_json_object_types.json`) | `unittest discover -s tools/json_api` |
| `tools/format/` | AStyle 3.1 / JSON formatter wrappers & CI formatting parity | `make astyle-check` / `make python-check` |

## 4. 中文快速约束

- 单脚本禁止超过 `800` 行，超长逻辑必须拆分为 Python 子包；一次性迁移脚本在任务结束后立即删除或归档，严禁长期滞留 `tools/`。
- 所有生成器必须支持不写文件的 `--check` 模式，所有路径遍历与清单扫描必须显式排除 `obj-lua/`。
- 修改 `tools/` 内契约或门禁脚本时，必须同步更新对应的 `test_*.py` 单元测试并通过 `flake8` / `make python-check`。
