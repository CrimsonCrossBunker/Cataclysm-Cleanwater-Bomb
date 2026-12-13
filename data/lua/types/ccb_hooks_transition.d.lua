---@meta

-- LuaLS declarations for the temporary Hook <-> legacy EOC transition bridge
-- (`require("ccb_hooks_transition")`, scheduled for deletion at Stage 6).

---@class CcbHookTransitionWinnerSpec
---@field hook_id? string
---@field hook_mod? string
---@field hook_mods? string[]
---@field legacy_mod? string
---@field legacy_mods? string[]

---@class CcbHookTransitionBridgeSpec: CcbHookTransitionWinnerSpec
---@field hook_id string
---@field eoc_id string
---@field kind? 'action'|'query'

---@class CcbHookTransitionAliasSpec: CcbHookTransitionWinnerSpec
---@field eoc_id string
---@field hook_id string
---@field query_hook_id? string
---@field migrating_mod_id? string
---@field owner? string
---@field target_owner? string
---@field glob? boolean
---@field world_every? boolean
---@field bind_cond? boolean
---@field legacy_local_fallback? boolean
---@field extra_args? table<string, any>

---@class CcbHookTransitionMigrateOptions
---@field owner? string
---@field map_args? fun(args: table<string, any>, task: PlatformTaskHandlerRewriteInput): table<string, any>

---@class CcbHooksTransitionSdk
---@field RETIRED_SHADOW_RECLAIMER_TASKS table<integer, { [1]: string, [2]: string }>
local ccb_hooks_transition = {}

---@param params table<string, any>
---@param helpers? table<string, any>
---@return table<string, any>
function ccb_hooks_transition.marshal_params_to_ctx(params, helpers) end

---@param ctx any
---@param extra? table<string, any>
---@return table<string, any>
function ccb_hooks_transition.marshal_ctx_to_params(ctx, extra) end

---@param params table<string, any>
---@return PlatformCallEocOptions
function ccb_hooks_transition.marshal_params_to_legacy_payload(params) end

---@param spec CcbHookTransitionWinnerSpec
---@param for_query? boolean
---@return 'hook'|'legacy', string|nil, integer|nil
function ccb_hooks_transition.resolve_winner(spec, for_query) end

---@param mod_id string
---@param eoc_id_or_handler string
---@param params_or_ctx any
---@param is_cond? boolean
---@return any
function ccb_hooks_transition.call_legacy_eoc(mod_id, eoc_id_or_handler, params_or_ctx, is_cond) end

---@param old_eoc_id string
---@param params_or_ctx? table<string, any>|any
---@param opts? { optional?: boolean }
---@return any
function ccb_hooks_transition.call_eoc(old_eoc_id, params_or_ctx, opts) end

---@param old_eoc_id string
---@param params_or_ctx? table<string, any>|any
---@return boolean
function ccb_hooks_transition.test_eoc(old_eoc_id, params_or_ctx) end

---@param turns integer
---@param handler_key_or_eoc_id string
---@param args_or_nil? table<string, any>
---@param opts_or_nil? CcbHookScheduleOptions
---@return integer
function ccb_hooks_transition.schedule_eoc(turns, handler_key_or_eoc_id, args_or_nil, opts_or_nil) end

---@param spec CcbHookTransitionBridgeSpec
function ccb_hooks_transition.bridge_hook(spec) end

---@param old_eoc_id string
---@param spec CcbNativeTransitionAliasSpec
function ccb_hooks_transition.register_alias(old_eoc_id, spec) end

---@param E table<string, any>
---@param H table<string, any>
---@param spec CcbHookTransitionAliasSpec
function ccb_hooks_transition.alias_eoc(E, H, spec) end

---@param old_owner string
---@param old_handler string
---@param target? string|fun(task: PlatformTaskHandlerRewriteInput): (PlatformTaskHandlerRewriteOutput|boolean|nil)
---@param opts? CcbHookTransitionMigrateOptions
function ccb_hooks_transition.migrate_task(old_owner, old_handler, target, opts) end

---@param old_owner string
---@param old_handler string
---@param hook_id string
---@param extra_args? table<string, any>
---@param target_owner? string
function ccb_hooks_transition.migrate_world_every(old_owner, old_handler, hook_id, extra_args, target_owner) end

---@param old_owner string
---@param old_handler string
function ccb_hooks_transition.retire_task(old_owner, old_handler) end

---@param entries table<integer, { [1]: string, [2]: string }>
function ccb_hooks_transition.retire_tasks(entries) end

function ccb_hooks_transition.install_retired_shadow_reclaimer_tasks() end

function ccb_hooks_transition.install_rc5_task_migrations() end

function ccb_hooks_transition.install_default_migrations() end

---@param H? table<string, any>
---@param E? table<string, any>
function ccb_hooks_transition.attach_runtime(H, E) end

return ccb_hooks_transition
