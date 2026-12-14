# `data/lua/` agent instructions

Read `LUA_FIRST_EOC_WORKFLOW.md` for current goals and `LUA_FIRST_PLATFORM.md` for architecture decisions.

- Use `require("ccb")` as the sole Platform entrypoint (`require("ccb_hooks")` provides the Native Hook SDK layered on Platform v1); do not add v5, `game.*`, EOC-key APIs, or a second Lua runtime.
- Author cross-mod extension points with `require("ccb_hooks")` (`define`, `override`, `wrap`, `on`, `emit`, `call`, `query`, `schedule`, `every`) before `hooks_frozen`; never mutate hooks at runtime, never bypass `params` schema contracts, and never introduce new `EOC[`/`COND[`/`H.run_eoc`/`H.schedule_eoc`/`"eoc:"` boilerplate.
- Isolate legacy saved-task rewrites and retirements inside `data/lua/std/task_migrations.lua` and `data/mods/<mod>/migrations/task_handlers.lua` (no runtime EOC transition bridge).
- Allow full standard libraries and external/native modules; do not reintroduce a sandbox or mandatory global quotas.
- Update LuaLS declarations and regenerate references with their generator on public API changes (never hand-edit generated files).
- Keep templates/examples runnable; mods need neither a `lua/` subdirectory nor a manual JSON manifest.
- Reuse `require("ccb_runtime_helpers")` for shared runtime helpers in bundled
  mods; do not copy-paste `eoc_runtime.lua` or `H.*` boilerplate across mods.
- Keep high-level Lua convenience helpers in pure Lua (`data/lua/`) rather than
  adding heavy Sol2 template bindings in `src/scripting/lua_platform/**`.
- If CCB-Docs prose conflicts with source or declarations, fix the docs and leave runtime unchanged.
