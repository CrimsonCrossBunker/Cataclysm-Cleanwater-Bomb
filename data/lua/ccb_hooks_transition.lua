local ccb = require("ccb")
local hooks = require("ccb_hooks")

local runtime = ccb.runtime
local services = ccb.services
local native = ccb._hooks_native

local transition = {}

local attached_H = nil
local attached_E = nil
local attached_helpers = setmetatable({}, { __mode = "k" })
local default_migrations_installed = false
local rc5_aliases_installed = false
local stage2_aliases_installed = false
local active_bridge_calls = {}

local RESERVED_PARAM_KEYS = {
    actor = true,
    target = true,
    u = true,
    npc = true,
    character = true,
    beta = true,
    vars = true,
}

-- 37 deleted Shadow/Reclaimer legacy handlers from save_migration_plan.json
-- (items #32 and #35 include both eoc: and eoc_glob: -> 39 handler entries).
local RETIRED_SHADOW_RECLAIMER_SPECS = {
    { "mindovermatter", "EOC_LIEUTENANT_SPAWN_SHADOW_PREMONITION" },
    { "mindovermatter", "EOC_LIEUTENANT_SPAWN_SHADOW_PREP" },
    { "no_hope", "EOC_LIEUTENANT_SPAWN_SHADOW" },
    { "no_hope", "EOC_SHADOW_SPAWN_CONDITIONS_VALID_LOCATION" },
    { "xedra_evolved", "EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW" },
    { "xedra_evolved", "EOC_LIEUTENANT_SPAWN_SHADOW_MESSAGE" },
    { "xedra_evolved", "EOC_LIEUTENANT_SPAWN_SHADOW_NOW" },
    { "xedra_evolved", "EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS" },
    { "aftershock_exoplanet", "EOC_LIEUTENANT_SPAWN_SHADOW" },
    { "ccb", "EOC_KILL_SHADOW" },
    { "ccb", "EOC_LIEUTENANT_ACTIVATE_SHADOW" },
    { "ccb", "EOC_LIEUTENANT_DRAIN_LIFE_TERRAIN" },
    { "ccb", "EOC_LIEUTENANT_SHADOW_CATCHUP" },
    { "ccb", "EOC_LIEUTENANT_SHADOW_CHECK_POS" },
    { "ccb", "EOC_LIEUTENANT_SHADOW_WARN" },
    { "ccb", "EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW" },
    { "ccb", "EOC_LIEUTENANT_SPAWN_SHADOW" },
    { "ccb", "EOC_LIEUTENANT_SPAWN_SHADOW_MESSAGE" },
    { "ccb", "EOC_LIEUTENANT_SPAWN_SHADOW_NOW" },
    { "ccb", "EOC_LIEUTENANT_SPAWN_SHADOW_PREP" },
    { "ccb", "EOC_RECLAIMER_CREATE_SPAWN" },
    { "ccb", "EOC_RECLAIMER_CREATE_SPAWN_TRUE" },
    { "ccb", "EOC_RECLAIMER_WITHDRAWS_FOR_NOW" },
    { "ccb", "EOC_SHADOW_SPAWN_CONDITIONS" },
    { "ccb", "EOC_SHADOW_SPAWN_CONDITIONS_CAN_SPAWN" },
    { "ccb", "EOC_SHADOW_SPAWN_CONDITIONS_SHOULD_SPAWN" },
    { "ccb", "EOC_SHADOW_SPAWN_CONDITIONS_VALID_LOCATION" },
    { "ccb", "EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS" },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_APPEAR" },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_APPEAR_FAIL" },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_APPEAR_NEARBY" },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_CHECK_KILL_AMOUNT", true },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_LOWER_KILL_AMOUNT" },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_RESET_SPAWN" },
    { "ccb", "EOC_SINGULARITY_RECLAIMER_SETUP", true },
    { "innawood", "EOC_LIEUTENANT_ACTIVATE_SHADOW" },
    { "innawood", "EOC_LIEUTENANT_SHADOW_WARN" },
}

local function extract_vars_from_params(params)
    local vars = {}
    if type(params) ~= "table" then
        return vars
    end
    if type(params.vars) == "table" then
        for k, v in pairs(params.vars) do
            vars[k] = v
        end
    end
    for k, v in pairs(params) do
        if not RESERVED_PARAM_KEYS[k] then
            vars[k] = v
        end
    end
    return vars
end

local function make_fallback_ctx(actor, target, vars)
    local c = { u = actor, npc = target, vars = vars or {} }
    return setmetatable(c, {
        __index = {
            alpha = function(self) return self.u end,
            beta = function(self) return self.npc end,
            speaker = function(self) return self.u end,
            interlocutor = function(self) return self.npc end,
            has_speaker = function(self) return self.u ~= nil end,
            has_interlocutor = function(self) return self.npc ~= nil end,
            get = function(self, k) return self.vars[k] end,
            set = function(self, k, val) self.vars[k] = val end,
            get_number = function(self, k) return tonumber(self.vars[k]) end,
            get_string = function(self, k)
                local v = self.vars[k]
                return type(v) == "string" and v or nil
            end,
        },
    })
end

function transition.marshal_params_to_ctx(params, helpers)
    local p = type(params) == "table" and params or {}
    local actor = p.actor or p.u or p.character
    local target = p.target or p.npc or p.beta
    local vars = extract_vars_from_params(p)
    local h = helpers or attached_H
    if type(h) == "table" and type(h.ctx_new) == "function" then
        return h.ctx_new(actor, target, vars)
    end
    return make_fallback_ctx(actor, target, vars)
end

function transition.marshal_ctx_to_params(ctx, extra)
    local out = {}
    if type(ctx) == "table" or type(ctx) == "userdata" then
        local actor = (ctx.alpha and ctx:alpha()) or (ctx.speaker and ctx:speaker()) or rawget(ctx, "u")
        local target = (ctx.beta and ctx:beta()) or (ctx.interlocutor and ctx:interlocutor()) or rawget(ctx, "npc")
        out.actor = actor
        out.target = target
        local raw_vars = type(ctx) == "table" and rawget(ctx, "vars") or nil
        if type(raw_vars) == "table" then
            for k, v in pairs(raw_vars) do
                if not RESERVED_PARAM_KEYS[k] then
                    out[k] = v
                end
            end
        end
    end
    if type(extra) == "table" then
        for k, v in pairs(extra) do
            out[k] = v
        end
    end
    return out
end

function transition.marshal_params_to_legacy_payload(params)
    local p = type(params) == "table" and params or {}
    local actor = p.actor or p.u or p.character
    local target = p.target or p.npc or p.beta
    return {
        u = actor,
        npc = target,
        vars = extract_vars_from_params(p),
    }
end

local function normalize_mod_list(single, list)
    local out = {}
    if type(single) == "string" and single ~= "" then
        out[#out + 1] = single
    end
    if type(list) == "table" then
        for i = 1, #list do
            local m = list[i]
            if type(m) == "string" and m ~= "" then
                out[#out + 1] = m
            end
        end
    end
    return out
end

local function highest_loaded_mod(mod_ids)
    local best_mod = nil
    local best_idx = nil
    if not (runtime and runtime.mod_load_index) then
        return nil, nil
    end
    for i = 1, #mod_ids do
        local m = mod_ids[i]
        local idx = runtime.mod_load_index(m)
        if idx ~= nil and (best_idx == nil or idx > best_idx) then
            best_mod = m
            best_idx = idx
        end
    end
    return best_mod, best_idx
end

function transition.resolve_winner(spec, for_query)
    local hook_mods = normalize_mod_list(spec.hook_mod, spec.hook_mods)
    if type(spec.hook_id) == "string" and hooks.provider_info then
        local info = hooks.provider_info(spec.hook_id)
        if info then
            local pmod = for_query and info.when_owner_mod_id or info.run_owner_mod_id
            if type(pmod) == "string" and pmod ~= "" then
                hook_mods[#hook_mods + 1] = pmod
            end
            if type(info.owner_mod_id) == "string" and info.owner_mod_id ~= "" then
                hook_mods[#hook_mods + 1] = info.owner_mod_id
            end
        end
    end
    local legacy_mods = normalize_mod_list(spec.legacy_mod, spec.legacy_mods)
    local best_hook_mod, best_hook_idx = highest_loaded_mod(hook_mods)
    local best_legacy_mod, best_legacy_idx = highest_loaded_mod(legacy_mods)

    if best_legacy_idx ~= nil and (best_hook_idx == nil or best_legacy_idx > best_hook_idx) then
        return "legacy", best_legacy_mod, best_legacy_idx
    end
    return "hook", best_hook_mod, best_hook_idx
end

local function normalize_eoc_handler_name(eoc_id_or_handler, is_cond)
    if eoc_id_or_handler:find(":", 1, true) then
        return eoc_id_or_handler
    end
    if is_cond then
        return "eoc_test:" .. eoc_id_or_handler
    end
    return "eoc:" .. eoc_id_or_handler
end

local function normalize_call_params(params_or_ctx)
    if type(params_or_ctx) == "userdata"
        or (type(params_or_ctx) == "table" and params_or_ctx.alpha ~= nil)
    then
        return transition.marshal_ctx_to_params(params_or_ctx)
    end
    if type(params_or_ctx) == "table" then
        return params_or_ctx
    end
    return {}
end

local function strip_eoc_prefix(id_or_handler)
    if type(id_or_handler) ~= "string" then
        return ""
    end
    return id_or_handler:match("^eoc_glob:(.+)$")
        or id_or_handler:match("^eoc_test:(.+)$")
        or id_or_handler:match("^eoc:(.+)$")
        or id_or_handler
end

function transition.call_legacy_eoc(mod_id, eoc_id_or_handler, params_or_ctx, is_cond)
    if not (runtime and runtime.call_eoc_in_mod) then
        error("ccb.runtime.call_eoc_in_mod is unavailable", 2)
    end
    local handler_id = normalize_eoc_handler_name(eoc_id_or_handler, is_cond == true)
    local params = normalize_call_params(params_or_ctx)
    local payload = transition.marshal_params_to_legacy_payload(params)
    return runtime.call_eoc_in_mod(mod_id, handler_id, payload)
end

function transition.bridge_hook(spec)
    if type(spec) ~= "table" or type(spec.hook_id) ~= "string" or type(spec.eoc_id) ~= "string" then
        error("transition.bridge_hook requires { hook_id, eoc_id, ... }", 2)
    end
    local is_cond = spec.kind == "query"
    hooks.wrap(spec.hook_id, function(next_fn, p)
        if active_bridge_calls[spec.hook_id] then
            return next_fn(p)
        end
        local winner_kind, winner_mod = transition.resolve_winner(spec, is_cond)
        if winner_kind == "legacy" and winner_mod ~= nil then
            active_bridge_calls[spec.hook_id] = true
            local ok, res = pcall(transition.call_legacy_eoc, winner_mod, spec.eoc_id, p, is_cond)
            active_bridge_calls[spec.hook_id] = nil
            if not ok then
                error(res, 0)
            end
            return res
        end
        return next_fn(p)
    end)
end

function transition.register_alias(old_eoc_id, spec)
    if type(old_eoc_id) ~= "string" or old_eoc_id == "" then
        error("transition.register_alias requires non-empty 'old_eoc_id' string", 2)
    end
    if type(spec) ~= "table" or type(spec.hook_id) ~= "string" or spec.hook_id == "" then
        error("transition.register_alias requires spec = { hook_id = string, ... }", 2)
    end
    if native and native.register_transition_alias then
        native.register_transition_alias(old_eoc_id, {
            hook_id = spec.hook_id,
            query_hook_id = spec.query_hook_id,
            migrating_mod_id = spec.migrating_mod_id,
        })
    end
end

function transition.alias_eoc(E, H, spec)
    if type(E) ~= "table" or type(spec) ~= "table" then
        error("transition.alias_eoc expects (E, H, spec)", 2)
    end
    local eoc_id = spec.eoc_id
    local hook_id = spec.hook_id
    if type(eoc_id) ~= "string" or type(hook_id) ~= "string" then
        error("transition.alias_eoc requires string 'eoc_id' and 'hook_id'", 2)
    end

    if not (native and native.is_frozen and native.is_frozen()) then
        transition.register_alias(eoc_id, {
            hook_id = hook_id,
            query_hook_id = spec.query_hook_id,
            migrating_mod_id = spec.migrating_mod_id or spec.owner,
        })
    end

    local run_map = E.run
    local cond_map = E.cond
    local prev_run = run_map and run_map[eoc_id] or nil
    local prev_cond = cond_map and cond_map[eoc_id] or nil

    if type(run_map) == "table" then
        run_map[eoc_id] = function(ctx)
            local winner_kind, winner_mod = transition.resolve_winner(spec, false)
            if winner_kind == "legacy" and winner_mod ~= nil and not active_bridge_calls[hook_id] then
                if prev_run and spec.legacy_local_fallback then
                    return prev_run(ctx)
                end
                active_bridge_calls[hook_id] = true
                local ok, res = pcall(transition.call_legacy_eoc, winner_mod, eoc_id, ctx, false)
                active_bridge_calls[hook_id] = nil
                if not ok then
                    error(res, 0)
                end
                return res
            end
            return hooks.call(hook_id, transition.marshal_ctx_to_params(ctx))
        end
    end

    if spec.bind_cond ~= false and type(cond_map) == "table" then
        cond_map[eoc_id] = function(ctx)
            local winner_kind, winner_mod = transition.resolve_winner(spec, true)
            if winner_kind == "legacy" and winner_mod ~= nil and not active_bridge_calls[hook_id] then
                if prev_cond and spec.legacy_local_fallback then
                    return prev_cond(ctx)
                end
                active_bridge_calls[hook_id] = true
                local ok, res = pcall(transition.call_legacy_eoc, winner_mod, eoc_id, ctx, true)
                active_bridge_calls[hook_id] = nil
                if not ok then
                    error(res, 0)
                end
                return res
            end
            return hooks.query(hook_id, transition.marshal_ctx_to_params(ctx))
        end
    end

    if type(spec.owner) == "string" and spec.owner ~= "" then
        if spec.world_every then
            transition.migrate_world_every(spec.owner, "eoc_glob:" .. eoc_id, hook_id, spec.extra_args, spec.target_owner)
        elseif spec.glob then
            transition.migrate_task(spec.owner, "eoc_glob:" .. eoc_id, hook_id, { owner = spec.target_owner })
        end
        transition.migrate_task(spec.owner, "eoc:" .. eoc_id, hook_id, { owner = spec.target_owner })
    end
end

local function normalize_task_payload(task)
    local p = type(task) == "table" and task.payload or nil
    if type(p) ~= "table" then
        return {}
    end
    if type(p.vars) == "table" then
        local out = {}
        for k, v in pairs(p.vars) do
            out[k] = v
        end
        for k, v in pairs(p) do
            if k ~= "vars" and out[k] == nil then
                out[k] = v
            end
        end
        return out
    end
    return p
end

function transition.migrate_task(old_owner, old_handler, target, opts)
    if not (runtime and runtime.migrate_task_handler) then
        return
    end
    if target == nil then
        runtime.migrate_task_handler(old_owner, old_handler, nil)
        return
    end
    if type(target) == "function" then
        runtime.migrate_task_handler(old_owner, old_handler, target)
        return
    end
    if type(target) ~= "string" or target == "" then
        error("transition.migrate_task target must be hook_id string, fn, or nil", 2)
    end
    local cfg = type(opts) == "table" and opts or {}
    local map_args = cfg.map_args
    local target_owner = cfg.owner
    runtime.migrate_task_handler(old_owner, old_handler, function(task)
        local raw_args = normalize_task_payload(task)
        local final_args = map_args and map_args(raw_args, task) or raw_args
        return {
            hook_id = target,
            args = final_args,
            owner = target_owner,
        }
    end)
end

function transition.migrate_world_every(old_owner, old_handler, hook_id, extra_args, target_owner)
    transition.migrate_task(old_owner, old_handler, hook_id, {
        owner = target_owner,
        map_args = function(args)
            local out = {}
            for k, v in pairs(args) do
                out[k] = v
            end
            if type(extra_args) == "table" then
                for k, v in pairs(extra_args) do
                    out[k] = v
                end
            end
            out.__ccb_every_tick = true
            return out
        end,
    })
end

function transition.retire_task(old_owner, old_handler)
    if runtime and runtime.migrate_task_handler then
        runtime.migrate_task_handler(old_owner, old_handler, nil)
    end
end

function transition.retire_tasks(entries)
    if type(entries) ~= "table" then
        error("transition.retire_tasks expects a list of { owner, handler } entries", 2)
    end
    for i = 1, #entries do
        local e = entries[i]
        if type(e) == "table" and type(e[1]) == "string" and type(e[2]) == "string" then
            transition.retire_task(e[1], e[2])
        end
    end
end

local function build_retired_list()
    local list = {}
    for i = 1, #RETIRED_SHADOW_RECLAIMER_SPECS do
        local spec = RETIRED_SHADOW_RECLAIMER_SPECS[i]
        local owner = spec[1]
        local eoc_name = spec[2]
        local include_glob = spec[3] == true
        list[#list + 1] = { owner, "eoc:" .. eoc_name }
        if include_glob then
            list[#list + 1] = { owner, "eoc_glob:" .. eoc_name }
        end
    end
    return list
end

transition.RETIRED_SHADOW_RECLAIMER_TASKS = build_retired_list()

function transition.install_retired_shadow_reclaimer_tasks()
    transition.retire_tasks(transition.RETIRED_SHADOW_RECLAIMER_TASKS)
end

local function parse_tripoint_if_string(v)
    if type(v) == "userdata" and v.project_to ~= nil then
        return v
    end
    if type(v) == "string" and services and services.coords and services.coords.tripoint_abs_ms then
        local x, y, z = v:match("(-?%d+)%s*,%s*(-?%d+)%s*,%s*(-?%d+)")
        if x ~= nil then
            return services.coords.tripoint_abs_ms(tonumber(x), tonumber(y), tonumber(z))
        end
    end
    return v
end

function transition.install_rc5_task_migrations()
    if runtime and runtime.migrate_task_handler then
        transition.migrate_task("ccb", "eoc:EOC_RESET_DREAM_COUNTER", "dda:character_needs.reset_dream_counter", {
            owner = "ccb",
            map_args = function() return {} end,
        })
        -- Rescue legacy saves where Xedra scheduled eoc:EOC_RESET_DREAM_COUNTER under xedra_evolved.
        transition.migrate_task("xedra_evolved", "eoc:EOC_RESET_DREAM_COUNTER", "dda:character_needs.reset_dream_counter", {
            owner = "ccb",
            map_args = function() return {} end,
        })

        transition.migrate_task("aftershock_exoplanet", "eoc:EOC_afs_hack_unlock", "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock", {
            owner = "aftershock_exoplanet",
            map_args = function(args)
                return {
                    furn_pos = parse_tripoint_if_string(args.furn_pos),
                    difficulty = tonumber(args.difficulty),
                    t_radius = tonumber(args.t_radius),
                }
            end,
        })

        transition.migrate_task("ccb", "eoc:EOC_Nunez_Travel_To_Tacoma", "dda:refugee_factions.nunez_travel_to_tacoma", {
            owner = "ccb",
            map_args = function(args)
                return {
                    refcenter_nunez_departure = parse_tripoint_if_string(args.refcenter_nunez_departure),
                    tacoma_nunez_trailer_arrive = parse_tripoint_if_string(args.tacoma_nunez_trailer_arrive),
                }
            end,
        })
    end

    if not rc5_aliases_installed and native and native.register_transition_alias
        and not (native.is_frozen and native.is_frozen())
    then
        rc5_aliases_installed = true
        transition.register_alias("EOC_RESET_DREAM_COUNTER", {
            hook_id = "dda:character_needs.reset_dream_counter",
            migrating_mod_id = "ccb",
        })
        transition.register_alias("EOC_afs_hack_unlock", {
            hook_id = "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock",
            migrating_mod_id = "aftershock_exoplanet",
        })
        transition.register_alias("EOC_Nunez_Travel_To_Tacoma", {
            hook_id = "dda:refugee_factions.nunez_travel_to_tacoma",
            migrating_mod_id = "ccb",
        })
    end
end

local STAGE2_TRANSITION_ALIASES = {
    {
        old_eoc_id = "EOC_BALTHAZAR_CHECK_PROGRESS",
        hook_id = "backrooms:exodii_robofac.balthazar_check_progress",
        migrating_mod_id = "backrooms",
    },
    {
        old_eoc_id = "EOC_BALTHAZAR_CHECK_PROGRESS",
        hook_id = "innawood:exodii_robofac.balthazar_check_progress",
        migrating_mod_id = "innawood",
    },
    {
        old_eoc_id = "EOC_BALTHAZAR_CHECK_PROGRESS",
        hook_id = "isolation_protocol:exodii_robofac.balthazar_check_progress",
        migrating_mod_id = "Isolation_Protocol",
    },
    {
        old_eoc_id = "EOC_FACTION_SUCCESSION_CHANGE_REINIT",
        hook_id = "test_data:refugee_factions.faction_succession_change_reinit",
        migrating_mod_id = "test_data",
    },
    {
        old_eoc_id = "EOC_VITAKIN_RESTORE_LIMB_SELECTOR",
        hook_id = "limb_wip:prosthetic_limbs.vitakin_restore_limb_selector",
        migrating_mod_id = "limb_wip",
    },
    {
        old_eoc_id = "EOC_RandEnc_Roadstop_camper_add",
        hook_id = "xedrawood:refugee_factions.randenc_roadstop_camper_add",
        migrating_mod_id = "xedra_evolved_innawoods",
    },
    {
        old_eoc_id = "DEFENSE_MODE_WAVE_CONTROL",
        hook_id = "defense_mode:defense_waves.wave_control",
        migrating_mod_id = "defense_mode",
    },
    {
        old_eoc_id = "EOC_DEFENSE_MODE_BANDIT_ATTACK",
        hook_id = "defense_mode:defense_waves.bandit_attack",
        migrating_mod_id = "defense_mode",
    },
    {
        old_eoc_id = "EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER",
        hook_id = "defense_mode:defense_waves.random_npc_robber",
        migrating_mod_id = "defense_mode",
    },
    {
        old_eoc_id = "DEFENSE_MODE_WAVE_SPECIAL_DECIDER",
        hook_id = "defense_mode:defense_waves.wave_special_decider",
        migrating_mod_id = "defense_mode",
    },
}

local function install_stage2_transition_aliases()
    if stage2_aliases_installed or not (native and native.register_transition_alias)
        or (native.is_frozen and native.is_frozen())
    then
        return
    end
    stage2_aliases_installed = true
    for i = 1, #STAGE2_TRANSITION_ALIASES do
        local entry = STAGE2_TRANSITION_ALIASES[i]
        transition.register_alias(entry.old_eoc_id, {
            hook_id = entry.hook_id,
            migrating_mod_id = entry.migrating_mod_id,
        })
    end
end

function transition.install_default_migrations()
    if not default_migrations_installed and runtime and runtime.migrate_task_handler then
        default_migrations_installed = true
        transition.install_retired_shadow_reclaimer_tasks()
    end
    transition.install_rc5_task_migrations()
    install_stage2_transition_aliases()
end

local function has_local_proxy_hooks(ctx)
    if type(ctx) ~= "table" then
        return false
    end
    return ctx.prevent_death_fn ~= nil
        or ctx.proxy_pos ~= nil
        or ctx.proxy_teleport ~= nil
        or ctx.avatar_death == true
end

local function dispatch_hook_with_guard(hook_id, fn, args)
    if active_bridge_calls[hook_id] then
        return nil, false
    end
    active_bridge_calls[hook_id] = true
    local function finish(ok, ...)
        active_bridge_calls[hook_id] = nil
        if not ok then
            error((...), 0)
        end
        return ...
    end
    return finish(pcall(fn, hook_id, args))
end

local function dispatch_resolved_hook(resolved, params)
    local fn = (resolved.hook_kind == "event") and hooks.emit or hooks.call
    local out = dispatch_hook_with_guard(resolved.hook_id, fn, params)
    if resolved.hook_kind == "event" then
        return true
    end
    return out
end

local function dispatch_resolved_schedule(resolved, turns, is_glob, args_or_nil, opts_or_nil)
    local resolved_turns = math.max(1, math.floor(tonumber(turns) or 1))
    if resolved.mode == "hook" then
        local sched_args = {}
        if type(args_or_nil) == "table" then
            for k, v in pairs(args_or_nil) do
                sched_args[k] = v
            end
        end
        if is_glob then
            sched_args.__ccb_every_tick = true
        end
        return hooks.schedule(resolved_turns, resolved.hook_id, sched_args, opts_or_nil)
    end
    if runtime and runtime.schedule_eoc_in_mod then
        local payload = type(args_or_nil) == "table" and args_or_nil or nil
        return runtime.schedule_eoc_in_mod(resolved.mod_id, resolved_turns, resolved.handler_id, payload)
    end
    return nil
end

function transition.call_eoc(old_eoc_id, params_or_ctx, opts)
    local eid = strip_eoc_prefix(old_eoc_id)
    if eid == "" then
        error("transition.call_eoc requires non-empty EOC id string", 2)
    end
    local params = normalize_call_params(params_or_ctx)
    if native and native.resolve_transition_target then
        local resolved = native.resolve_transition_target(eid, "run")
        if resolved then
            if resolved.mode == "hook" then
                return dispatch_resolved_hook(resolved, params)
            end
            local payload = transition.marshal_params_to_legacy_payload(params)
            return runtime.call_eoc_in_mod(resolved.mod_id, resolved.handler_id, payload)
        end
    end
    if runtime and runtime.call_eoc then
        local payload = transition.marshal_params_to_legacy_payload(params)
        local handler_id = normalize_eoc_handler_name(eid, false)
        if type(opts) == "table" and opts.optional then
            local ok, res = pcall(runtime.call_eoc, handler_id, payload)
            return ok and res or false
        end
        return runtime.call_eoc(handler_id, payload)
    end
    error("ccb.runtime.call_eoc is unavailable", 2)
end

function transition.test_eoc(old_eoc_id, params_or_ctx)
    local eid = strip_eoc_prefix(old_eoc_id)
    if eid == "" then
        return false
    end
    local params = normalize_call_params(params_or_ctx)
    if native and native.resolve_transition_target then
        local resolved = native.resolve_transition_target(eid, "test")
        if resolved then
            if resolved.mode == "hook" then
                return dispatch_hook_with_guard(resolved.hook_id, hooks.query, params) == true
            end
            local payload = transition.marshal_params_to_legacy_payload(params)
            return runtime.call_eoc_in_mod(resolved.mod_id, resolved.handler_id, payload) == true
        end
    end
    if runtime and runtime.call_eoc then
        local payload = transition.marshal_params_to_legacy_payload(params)
        local ok, res = pcall(runtime.call_eoc, normalize_eoc_handler_name(eid, true), payload)
        return ok and res == true
    end
    return false
end

local function is_eoc_glob_key(handler_key)
    return type(handler_key) == "string" and handler_key:sub(1, 9) == "eoc_glob:"
end

function transition.schedule_eoc(turns, handler_key_or_eoc_id, args_or_nil, opts_or_nil)
    if type(handler_key_or_eoc_id) ~= "string" or handler_key_or_eoc_id == "" then
        error("transition.schedule_eoc requires non-empty handler or EOC id", 2)
    end
    local is_glob = is_eoc_glob_key(handler_key_or_eoc_id)
    local eid = strip_eoc_prefix(handler_key_or_eoc_id)
    if native and native.resolve_transition_target and eid ~= "" then
        local resolved = native.resolve_transition_target(eid, "schedule")
        if resolved then
            local task_id = dispatch_resolved_schedule(resolved, turns, is_glob, args_or_nil, opts_or_nil)
            if task_id ~= nil then
                return task_id
            end
        end
    end
    local resolved_turns = math.max(1, math.floor(tonumber(turns) or 1))
    local target_handler = handler_key_or_eoc_id:find(":", 1, true)
        and handler_key_or_eoc_id
        or normalize_eoc_handler_name(eid, false)
    if ccb.tasks and ccb.tasks.after then
        return ccb.tasks.after(resolved_turns, target_handler, args_or_nil, opts_or_nil)
    end
    error("ccb.tasks.after is unavailable", 2)
end

local function wrap_legacy_helpers(H, E)
    if type(H) ~= "table" or attached_helpers[H] then
        return
    end
    attached_helpers[H] = true

    local orig_run = H.run_eoc
    local orig_test = H.test_eoc
    local orig_schedule = H.schedule_eoc

    if type(orig_run) == "function" then
        H.run_eoc = function(eid, ctx, vars_ovr, alpha_ovr, beta_ovr)
            if type(eid) ~= "string" or eid == "" or not (native and native.resolve_transition_target) then
                return orig_run(eid, ctx, vars_ovr, alpha_ovr, beta_ovr)
            end
            local resolved = native.resolve_transition_target(eid, "run")
            if not resolved then
                return orig_run(eid, ctx, vars_ovr, alpha_ovr, beta_ovr)
            end
            local sub = (type(H.sub_ctx) == "function") and H.sub_ctx(ctx, vars_ovr, alpha_ovr, beta_ovr) or ctx
            if resolved.mode == "hook" then
                if active_bridge_calls[resolved.hook_id] then
                    return orig_run(eid, ctx, vars_ovr, alpha_ovr, beta_ovr)
                end
                return dispatch_resolved_hook(resolved, transition.marshal_ctx_to_params(sub))
            end
            if has_local_proxy_hooks(ctx) and type(E) == "table" and type(E.run) == "table" and type(E.run[eid]) == "function" then
                return E.run[eid](sub)
            end
            local payload = transition.marshal_params_to_legacy_payload(transition.marshal_ctx_to_params(sub))
            return runtime.call_eoc_in_mod(resolved.mod_id, resolved.handler_id, payload)
        end
    end

    if type(orig_test) == "function" then
        H.test_eoc = function(eid, ctx)
            if type(eid) ~= "string" or eid == "" or not (native and native.resolve_transition_target) then
                return orig_test(eid, ctx)
            end
            local resolved = native.resolve_transition_target(eid, "test")
            if not resolved then
                return orig_test(eid, ctx)
            end
            if resolved.mode == "hook" then
                if active_bridge_calls[resolved.hook_id] then
                    return orig_test(eid, ctx)
                end
                return dispatch_hook_with_guard(resolved.hook_id, hooks.query, transition.marshal_ctx_to_params(ctx)) == true
            end
            local payload = transition.marshal_params_to_legacy_payload(transition.marshal_ctx_to_params(ctx))
            return runtime.call_eoc_in_mod(resolved.mod_id, resolved.handler_id, payload) == true
        end
    end

    if type(orig_schedule) == "function" then
        H.schedule_eoc = function(turns, handler_key, args_or_nil, opts_or_nil)
            if type(handler_key) ~= "string" or not (native and native.resolve_transition_target) then
                return orig_schedule(turns, handler_key, args_or_nil, opts_or_nil)
            end
            local eid = handler_key:match("^eoc_glob:(.+)$") or handler_key:match("^eoc:(.+)$")
            if not eid or eid == "" then
                return orig_schedule(turns, handler_key, args_or_nil, opts_or_nil)
            end
            local resolved = native.resolve_transition_target(eid, "schedule")
            if not resolved then
                return orig_schedule(turns, handler_key, args_or_nil, opts_or_nil)
            end
            local task_id = dispatch_resolved_schedule(resolved, turns, is_eoc_glob_key(handler_key), args_or_nil, opts_or_nil)
            if task_id ~= nil then
                return task_id
            end
            return orig_schedule(turns, handler_key, args_or_nil, opts_or_nil)
        end
    end
end

function transition.attach_runtime(H, E)
    if type(H) == "table" then
        attached_H = H
    end
    if type(E) == "table" then
        attached_E = E
    end
    transition.install_default_migrations()
    wrap_legacy_helpers(H, E)
end

transition.install_default_migrations()

return transition
