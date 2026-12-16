---@meta

-- LuaLS declarations for the pure-Lua Native Hook SDK (`require("ccb_hooks")`).

---@class CcbHookDefineOptions
---@field id string Canonical hook ID (`<prefix>:<domain>.<action>` matching defining Mod prefix).
---@field kind 'action'|'query'|'event'
---@field params table<string, string|{ type: string, required?: boolean }> Required parameter schema map.
---@field when? fun(p: table<string, any>): boolean Pure preview/precondition predicate; never short-circuits `hooks.call` for `action`.
---@field run? fun(p: table<string, any>): ... Required body for `action` and `query`; omitted for `event`.

---@class CcbHookOverrideOptions
---@field when? fun(p: table<string, any>): boolean
---@field run? fun(p: table<string, any>): ...

---@class CcbHookScheduleOptions
---@field scope? 'world'|'character' Defaults to `'character'` when `actor` is set, else `'world'`.
---@field actor? GameHandle
---@field participants? table<string, GameHandle>
---@field interval_turns? integer

---@class CcbHookEveryOptions
---@field id string Target hook ID to invoke periodically.
---@field scope 'world'|'character'
---@field interval integer|fun(p: table<string, any>): integer Turns between firings.
---@field start_key? string World state key preventing duplicate scheduling on save load (e.g. `eoc_glob_started:...`).
---@field deact_key? string World or character deactivation flag key (e.g. `eoc_deact:...`).
---@field legacy_due_key? string Saved legacy `__ccb_recurring_<uint64>` due key for `character` scope.
---@field stop_when? fun(p: table<string, any>): boolean Optional world-scope termination predicate.
---@field avatar_only? boolean Character-scope filter (defaults to true).
---@field args? table<string, any> Optional static arguments for world-scope firings.

---@class CcbHookProviderInfo
---@field owner_mod_id string
---@field when_owner_mod_id string
---@field run_owner_mod_id string
---@field single_state boolean
---@field kind 'action'|'query'|'event'

---@class CcbHookCallOptions
---@field optional? boolean When true, return nil/false if no provider is registered after hooks_frozen.

---@class CcbHooksSdk
local ccb_hooks = {}

---Define a Mod-owned Native Hook during Mod loading (before `hooks_frozen`).
---@param spec CcbHookDefineOptions
function ccb_hooks.define(spec) end

---Override `when` and/or `run` on an existing Hook during Mod loading.
---@param id string
---@param spec CcbHookOverrideOptions
function ccb_hooks.override(id, spec) end

---Wrap an `action` or `query` Hook with `function(next, p) ... end` during Mod loading.
---@param id string
---@param fn fun(next_fn: fun(p?: table<string, any>): ..., p: table<string, any>): ...
function ccb_hooks.wrap(id, fn) end

---Subscribe a listener `function(p)` to an `event` Hook during Mod loading.
---@param id string
---@param fn fun(p: table<string, any>)
function ccb_hooks.on(id, fn) end

---Dispatch an `action` Hook (never short-circuits on `when`; delegates `query` hooks to `hooks.query`).
---@param id string
---@param p? table<string, any>
---@param opts? CcbHookCallOptions
---@return ...
function ccb_hooks.call(id, p, opts) end

---Evaluate a `query` Hook or an `action` Hook's `when` predicate inside native purity checks.
---@param id string
---@param p? table<string, any>
---@param opts? CcbHookCallOptions
---@return ...
function ccb_hooks.query(id, p, opts) end

---Emit an `event` Hook synchronously to all ordered listeners.
---@param id string
---@param p? table<string, any>
function ccb_hooks.emit(id, p) end

---Schedule a Hook via persistent `__ccb_hook_task` (supports cross-mod Hook targets).
---@param turns integer
---@param hook_id string
---@param args? table<string, any>
---@param opts? CcbHookScheduleOptions
---@return integer
function ccb_hooks.schedule(turns, hook_id, args, opts) end

---Register a persistent recurring Hook schedule (`world` or `character` scope).
---@param spec CcbHookEveryOptions
function ccb_hooks.every(spec) end

---Return resolved provider metadata populated at `hooks_frozen`.
---@param id string
---@return CcbHookProviderInfo|nil
function ccb_hooks.provider_info(id) end

return ccb_hooks
