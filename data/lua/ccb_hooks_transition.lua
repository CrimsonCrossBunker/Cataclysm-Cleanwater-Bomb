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
            query_hook_id = entry.query_hook_id,
            migrating_mod_id = entry.migrating_mod_id,
        })
    end
end

local stage3_aliases_installed = false

local STAGE3_TRANSITION_ALIAS_GROUPS = {
    {
        migrating_mod_id = "magiclysm",
        aliases = {
            { "EOC_ANIMIST_SLOW_FOOD_ROTTING_SPELL", "magiclysm:earthshaper_druid.animist_slow_food_rotting_spell" }, { "EOC_ANIMIST_SLOW_FOOD_ROTTING_SPELL_ITEM", "magiclysm:earthshaper_druid.animist_slow_food_rotting_spell_item" },
            { "EOC_ANIMIST_SPIRIT_WALKING", "magiclysm:earthshaper_druid.animist_spirit_walking" }, { "EOC_ANIMIST_SPIRIT_WALKING_LOSE_APPEARANCE", "magiclysm:earthshaper_druid.animist_spirit_walking_lose_appearance" },
            { "EOC_ARCHMAGE_BENEFITS_PROGRESSIVE_SCHOOL_DIFFICULTY_REDUCTIONS", "magiclysm:earthshaper_druid.archmage_benefits_progressive_school_difficulty_reductions" }, { "EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING", "magiclysm:arcane_schools.attunement_artificer_battery_recharging" },
            { "EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING_CHARGER", "magiclysm:arcane_schools.attunement_artificer_battery_recharging_charger" }, { "EOC_BIOMANCER_BALEFUL_POLYMORPH_NPCS", "magiclysm:earthshaper_druid.biomancer_baleful_polymorph_npcs" },
            { "EOC_BIOMANCER_SLOW_BLEEDING", "magiclysm:earthshaper_druid.biomancer_slow_bleeding" }, { "EOC_BIOMANCY_IS_DISTURBING", "magiclysm:encounters_perks.biomancy_is_disturbing" }, { "EOC_BIO_CAUSTIC_BLOOD_MUTATION", "magiclysm:encounters_perks.bio_caustic_blood_mutation" },
            { "EOC_BIO_CAUSTIC_BLOOD_MUTATION_REMOVE", "magiclysm:encounters_perks.bio_caustic_blood_mutation_remove" }, { "EOC_BIO_EAT_TONS_OF_FOOD_MUTATION_REMOVER", "magiclysm:encounters_perks.bio_eat_tons_of_food_mutation_remover" },
            { "EOC_BIO_GET_MORE_BLOOD", "magiclysm:encounters_perks.bio_get_more_blood" }, { "EOC_CALL_FORAGING_BEETLES", "magiclysm:conjuration_items.call_foraging_beetles", "magiclysm:conjuration_items.call_foraging_beetles.can" },
            { "EOC_CALL_STAG_BEETLE", "magiclysm:conjuration_items.call_stag_beetle", "magiclysm:conjuration_items.call_stag_beetle.can" }, { "EOC_CATOBLEPAS_GAZE", "magiclysm:encounters_perks.catoblepas_gaze" }, { "EOC_CATOBLEPAS_GAZE_2", "magiclysm:encounters_perks.catoblepas_gaze_2" },
            { "EOC_CLASSLESS_CLEAN_CLOTHING_AND_SELF", "magiclysm:encounters_perks.classless_clean_clothing_and_self" }, { "EOC_CLASSLESS_CLEAN_CLOTHING_AND_SELF_ITEMS", "magiclysm:conjuration_items.classless_clean_clothing_and_self_items" },
            { "EOC_CLASSLESS_CREATE_ORB_OF_LIGHT", "magiclysm:encounters_perks.classless_create_orb_of_light" }, { "EOC_CLASSLESS_ETHEREAL_GRASP", "magiclysm:encounters_perks.classless_ethereal_grasp" }, { "EOC_CLEANSING_FLAME_FIRE_FOOSTEPS", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps" },
            { "EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_2", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_2" }, { "EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_3", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_3" },
            { "EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_CLEANUP", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_cleanup" }, { "EOC_CLOAK_OF_ELVENKIND_TURN_OFF", "magiclysm:encounters_perks.cloak_of_elvenkind_turn_off" },
            { "EOC_CLOAK_OF_ELVENKIND_TURN_ON", "magiclysm:encounters_perks.cloak_of_elvenkind_turn_on" }, { "EOC_CONDITION_CHECK_ELF_IN_THE_WILD_ON_OMT_ENTER", "magiclysm:encounters_perks.check_elf_in_the_wild_on_omt_enter" },
            { "EOC_CONDITION_CHECK_ELF_IN_THE_WILD_ON_OMT_ENTER_2", "magiclysm:encounters_perks.check_elf_in_the_wild_on_omt_enter_2" }, { "EOC_CONDITION_MAGICLYSM_ELF_WILDERNESS_EQUIVALENTS", "magiclysm:encounters_perks.elf_wilderness_equivalents" },
            { "EOC_CONJURE_UPS_EFFECT", "magiclysm:conjuration_items.conjure_ups_effect" }, { "EOC_CONJURE_UPS_EFFECT_AMMEND_ITEM_COUNT", "magiclysm:conjuration_items.conjure_ups_effect_ammend_item_count" }, { "EOC_CONJURE_UPS_EFFECT_BEGIN", "magiclysm:conjuration_items.conjure_ups_effect_begin" },
            { "EOC_CONJURE_UPS_EFFECT_GET_ITEM_COUNT", "magiclysm:conjuration_items.conjure_ups_effect_get_item_count" }, { "EOC_CONJURE_UPS_EFFECT_GET_ITEM_COUNT_2", "magiclysm:conjuration_items.conjure_ups_effect_get_item_count_2" },
            { "EOC_CONJURE_UPS_EFFECT_POWER_ITEMS", "magiclysm:conjuration_items.conjure_ups_effect_power_items" }, { "EOC_CONJURE_UPS_EFFECT_POWER_ITEMS_DISTRIBUTION", "magiclysm:conjuration_items.conjure_ups_effect_power_items_distribution" },
            { "EOC_CONJURE_UPS_INITIATE", "magiclysm:conjuration_items.conjure_ups_initiate" }, { "EOC_CONJURE_UPS_REMOVER", "magiclysm:conjuration_items.conjure_ups_remover" }, { "EOC_DEMON_POSSESSION", "magiclysm:encounters_perks.demon_possession" },
            { "EOC_DEMON_POSSESSION_REMOVE", "magiclysm:encounters_perks.demon_possession_remove" }, { "EOC_DISJUNCTION_REMOVE_ITEMS", "magiclysm:conjuration_items.disjunction_remove_items" }, { "EOC_DISPEL_MAGIC_REMOVE_ITEMS", "magiclysm:conjuration_items.dispel_magic_remove_items" },
            { "EOC_DRUID_SHIFTER_RAVEN_FORM_ASCEND", "magiclysm:earthshaper_druid.druid_shifter_raven_form_ascend" }, { "EOC_DRUID_TRAVERSE_THE_WILDS_REMOVER", "magiclysm:earthshaper_druid.druid_traverse_the_wilds_remover" },
            { "EOC_DRUID_WATERWALKING_REMOVERE", "magiclysm:earthshaper_druid.druid_waterwalking_removere" }, { "EOC_DRUID_WATER_WALKING", "magiclysm:earthshaper_druid.druid_water_walking" }, { "EOC_DUST_REBORN", "magiclysm:conjuration_items.dust_reborn" },
            { "EOC_DUST_REBORN_2", "magiclysm:conjuration_items.dust_reborn_2" }, { "EOC_DUST_REBORN_INITIAL", "magiclysm:encounters_perks.dust_reborn_initial" }, { "EOC_EARTHSHAPER_DANGERSENSE", "magiclysm:earthshaper_druid.earthshaper_dangersense" },
            { "EOC_EARTHSHAPER_DANGERSENSE_CHECKER", "magiclysm:earthshaper_druid.earthshaper_dangersense_checker" }, { "EOC_EARTHSHAPER_EARTH_GATE_TELEPORT_CHECK", "magiclysm:earthshaper_druid.earthshaper_earth_gate_teleport_check" },
            { "EOC_EARTHSHAPER_GRANITE_AEGIS", "magiclysm:earthshaper_druid.earthshaper_granite_aegis" }, { "EOC_EARTHSHAPER_MAP", "magiclysm:earthshaper_druid.earthshaper_map" }, { "EOC_EARTHSHAPER_MAP_ITEM_01", "magiclysm:earthshaper_druid.earthshaper_map_item_01" },
            { "EOC_EARTHSHAPER_MAP_ITEM_01_ACTIVATE", "magiclysm:earthshaper_druid.earthshaper_map_item_01_activate" }, { "EOC_EARTHSHAPER_MAP_ITEM_02", "magiclysm:earthshaper_druid.earthshaper_map_item_02" },
            { "EOC_EARTHSHAPER_MAP_ITEM_02_ACTIVATE", "magiclysm:earthshaper_druid.earthshaper_map_item_02_activate" }, { "EOC_EARTHSHAPER_MAP_ITEM_03", "magiclysm:earthshaper_druid.earthshaper_map_item_03" },
            { "EOC_EARTHSHAPER_MAP_ITEM_03_ACTIVATE", "magiclysm:earthshaper_druid.earthshaper_map_item_03_activate" }, { "EOC_EARTHSHAPER_MAP_ITEM_04", "magiclysm:earthshaper_druid.earthshaper_map_item_04" },
            { "EOC_EARTHSHAPER_MAP_ITEM_04_ACTIVATE", "magiclysm:earthshaper_druid.earthshaper_map_item_04_activate" }, { "EOC_EARTHSHAPER_MAP_ITEM_05", "magiclysm:earthshaper_druid.earthshaper_map_item_05" },
            { "EOC_EARTHSHAPER_MAP_ITEM_05_ACTIVATE", "magiclysm:earthshaper_druid.earthshaper_map_item_05_activate" }, { "EOC_EARTHSHAPER_MAP_ITEM_06", "magiclysm:earthshaper_druid.earthshaper_map_item_06" },
            { "EOC_EARTHSHAPER_MAP_ITEM_06_ACTIVATE", "magiclysm:earthshaper_druid.earthshaper_map_item_06_activate" }, { "EOC_EARTHSHAPER_REMOVE_CORPSES", "magiclysm:earthshaper_druid.earthshaper_remove_corpses" },
            { "EOC_EARTHSHAPER_REMOVE_CORPSES_HIT_CORPSES", "magiclysm:earthshaper_druid.earthshaper_remove_corpses_hit_corpses" }, { "EOC_EARTHSHAPER_REMOVE_CORPSES_PER_TILE", "magiclysm:earthshaper_druid.earthshaper_remove_corpses_per_tile" },
            { "EOC_EARTHSHAPER_REPAIR_METAL_STONE", "magiclysm:earthshaper_druid.earthshaper_repair_metal_stone" }, { "EOC_EARTHSHAPER_REPAIR_METAL_STONE_ITEM", "magiclysm:earthshaper_druid.earthshaper_repair_metal_stone_item" },
            { "EOC_EARTHSHAPER_SLEEP_IN_EARTH", "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth" }, { "EOC_EARTHSHAPER_SLEEP_IN_EARTH_2", "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth_2" },
            { "EOC_EARTHSHAPER_SLEEP_IN_EARTH_REMOVER", "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth_remover" }, { "EOC_EARTHSHAPER_UTILITY_MOLDING", "magiclysm:earthshaper_druid.earthshaper_utility_molding" },
            { "EOC_EARTHSHAPER_UTILITY_MOLDING_AXE", "magiclysm:earthshaper_druid.earthshaper_utility_molding_axe", "magiclysm:earthshaper_druid.earthshaper_utility_molding_axe.can" },
            { "EOC_EARTHSHAPER_UTILITY_MOLDING_HAMMER", "magiclysm:earthshaper_druid.earthshaper_utility_molding_hammer", "magiclysm:earthshaper_druid.earthshaper_utility_molding_hammer.can" },
            { "EOC_EARTHSHAPER_UTILITY_MOLDING_KNIFE", "magiclysm:earthshaper_druid.earthshaper_utility_molding_knife", "magiclysm:earthshaper_druid.earthshaper_utility_molding_knife.can" },
            { "EOC_EARTHSHAPER_UTILITY_MOLDING_PICKAXE", "magiclysm:earthshaper_druid.earthshaper_utility_molding_pickaxe", "magiclysm:earthshaper_druid.earthshaper_utility_molding_pickaxe.can" },
            { "EOC_EARTHSHAPER_UTILITY_MOLDING_SHOVEL", "magiclysm:earthshaper_druid.earthshaper_utility_molding_shovel", "magiclysm:earthshaper_druid.earthshaper_utility_molding_shovel.can" }, { "EOC_FANTASY_SPECIES_REMOVE_THRESHOLD", "magiclysm:encounters_perks.fantasy_species_remove_threshold" },
            { "EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_GAME_START", "magiclysm:encounters_perks.fantasy_species_remove_threshold_game_start" }, { "EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_RECURRENCE", "magiclysm:encounters_perks.fantasy_species_remove_threshold_recurrence" },
            { "EOC_FANTASY_SPECIES_TRANSFORM_PURIFIER", "magiclysm:encounters_perks.fantasy_species_transform_purifier" }, { "EOC_FERAL_DABBLE_SPELLS_SELECTOR_SPELL", "magiclysm:arcane_schools.feral_dabble_spells_selector_spell" },
            { "EOC_FERAL_MAGUS_PUSH_NEARBY_ENEMIES_BACK", "magiclysm:arcane_schools.feral_magus_push_nearby_enemies_back" }, { "EOC_FERAL_RADIATION_MAGE_MAGIC_FISSILE_IRRADIATES_YOU", "magiclysm:encounters_perks.feral_radiation_mage_magic_fissile_irradiates_you" },
            { "EOC_FORGE_GAME_LOAD", "magiclysm:conjuration_items.forge_game_load" }, { "EOC_FORGE_LOCKDOWN", "magiclysm:conjuration_items.forge_lockdown" }, { "EOC_FORGE_RETURN_TELEPORT", "magiclysm:conjuration_items.forge_return_teleport" },
            { "EOC_FORGE_TELEPORT", "magiclysm:conjuration_items.forge_teleport" }, { "EOC_GAIN_CLOAK_OF_FROG_MUTATIONS", "magiclysm:encounters_perks.gain_cloak_of_frog_mutations" }, { "EOC_GIANT_GROWTH_MUTATION", "magiclysm:encounters_perks.giant_growth_mutation" },
            { "EOC_GIANT_GROWTH_MUTATION_REMOVE", "magiclysm:encounters_perks.giant_growth_mutation_remove" }, { "EOC_GIVE_CLAIRVOYANCE_OFF", "magiclysm:arcane_schools.give_clairvoyance_off" }, { "EOC_GIVE_COLD_AURA_OFF", "magiclysm:encounters_perks.give_cold_aura_off" },
            { "EOC_GIVE_FREEZING_AURA_OFF", "magiclysm:arcane_schools.give_freezing_aura_off" }, { "EOC_GIVE_FROZEN_PRESSURE_OFF", "magiclysm:arcane_schools.give_frozen_pressure_off" }, { "EOC_GIVE_MIND_READ", "magiclysm:arcane_schools.give_mind_read" },
            { "EOC_GIVE_SOUL_PRESSURE_OFF", "magiclysm:arcane_schools.give_soul_pressure_off" }, { "EOC_GIVE_TOXIC_AURA_OFF", "magiclysm:arcane_schools.give_toxic_aura_off" }, { "EOC_GRABBED_ARMS_MAKES_SOMATIC_SPELLS_HARDER", "magiclysm:arcane_schools.grabbed_arms_makes_somatic_spells_harder" },
            { "EOC_GRABBED_HANDS_MAKES_SOMATIC_SPELLS_HARDER", "magiclysm:arcane_schools.grabbed_hands_makes_somatic_spells_harder" }, { "EOC_IRON_ALLERGY_UNWEARING_IRON_OR_STEEL", "magiclysm:conjuration_items.iron_allergy_unwearing_iron_or_steel" },
            { "EOC_IRON_ALLERGY_WEARING_IRON_FOLLOWUP", "magiclysm:conjuration_items.iron_allergy_wearing_iron_followup" }, { "EOC_IRON_ALLERGY_WEARING_IRON_OR_STEEL", "magiclysm:conjuration_items.iron_allergy_wearing_iron_or_steel" },
            { "EOC_IRON_ALLERGY_WEARING_IRON_RESULT_FALSE", "magiclysm:conjuration_items.iron_allergy_wearing_iron_result_false" }, { "EOC_IRON_ALLERGY_WEARING_IRON_RESULT_TRUE", "magiclysm:conjuration_items.iron_allergy_wearing_iron_result_true" },
            { "EOC_IRON_ALLERGY_WEARING_STEEL_FOLLOWUP", "magiclysm:conjuration_items.iron_allergy_wearing_steel_followup" }, { "EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_FALSE", "magiclysm:conjuration_items.iron_allergy_wearing_steel_result_false" },
            { "EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_TRUE", "magiclysm:conjuration_items.iron_allergy_wearing_steel_result_true" }, { "EOC_IRON_ALLERGY_WIELDING_IRON_OR_STEEL", "magiclysm:conjuration_items.iron_allergy_wielding_iron_or_steel" },
            { "EOC_KELVINIST_HEAT_FOOD_SPELL", "magiclysm:arcane_schools.kelvinist_heat_food_spell" }, { "EOC_KELVINIST_HEAT_FOOD_SPELL_ITEM", "magiclysm:arcane_schools.kelvinist_heat_food_spell_item" }, { "EOC_KELVINIST_SET_EVERYONE_ON_FIRE", "magiclysm:arcane_schools.kelvinist_set_everyone_on_fire" },
            { "EOC_LASHING_TENTACLES_MUTATION", "magiclysm:encounters_perks.lashing_tentacles_mutation" }, { "EOC_LASHING_TENTACLES_MUTATION_REMOVE", "magiclysm:encounters_perks.lashing_tentacles_mutation_remove" },
            { "EOC_LOSE_CLOAK_OF_FROG_MUTATIONS", "magiclysm:encounters_perks.lose_cloak_of_frog_mutations" }, { "EOC_LOSE_STAG_BEETLE_BOND", "magiclysm:conjuration_items.lose_stag_beetle_bond" }, { "EOC_LOVES_SHINY_OBJECTS_FOLLOWUP", "magiclysm:conjuration_items.loves_shiny_objects_followup" },
            { "EOC_LOVES_SHINY_OBJECTS_FOLLOWUP_TRUE", "magiclysm:encounters_perks.loves_shiny_objects_followup_true" }, { "EOC_LOVES_SHINY_OBJECTS_UNWEARING", "magiclysm:conjuration_items.loves_shiny_objects_unwearing" },
            { "EOC_LOVES_SHINY_OBJECTS_WEARING", "magiclysm:conjuration_items.loves_shiny_objects_wearing" }, { "EOC_LOVES_SHINY_OBJECTS_WIELDING", "magiclysm:conjuration_items.loves_shiny_objects_wielding" },
            { "EOC_MAGICLYSM_BROKEN_LIMBS_MAKES_SOMATIC_SPELLS_HARDER", "magiclysm:arcane_schools.broken_limbs_makes_somatic_spells_harder" }, { "EOC_MAGICLYSM_MELEE_CHARACTER_REMOVE_INVISIBILITY_EFFECTS", "magiclysm:encounters_perks.melee_character_remove_invisibility_effects" },
            { "EOC_MAGICLYSM_MELEE_MONSTER_REMOVE_INVISIBILITY_EFFECTS", "magiclysm:encounters_perks.melee_monster_remove_invisibility_effects" }, { "EOC_MAGICLYSM_ORB_OF_LIGHT_CLASSLESS_REMOVED_ON_DAMAGE", "magiclysm:encounters_perks.orb_of_light_classless_removed_on_damage" },
            { "EOC_MAGICLYSM_RAVENFOLK_HOARDER_UPDATE", "magiclysm:encounters_perks.ravenfolk_hoarder_update" }, { "EOC_MAGICLYSM_SI_POST_TELEPORT_FOLLOWUP", "magiclysm:encounters_perks.si_post_teleport_followup" },
            { "EOC_MAGICLYSM_SI_PRE_TELEPORT_LOCATION_CHECKING", "magiclysm:encounters_perks.si_pre_teleport_location_checking" }, { "EOC_MAGICLYSM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", "magiclysm:encounters_perks.si_pre_teleport_post_teleport_followup" },
            { "EOC_MAGICLYSM_SI_PRE_TELEPORT_POWER_CHECKING", "magiclysm:encounters_perks.si_pre_teleport_power_checking" }, { "EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE", "magiclysm:conjuration_items.wearing_ring_of_sustenance" },
            { "EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP", "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up" }, { "EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_FALSE", "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up_false" },
            { "EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_TRUE", "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up_true" }, { "EOC_MAGICLYSM_WILL_O_THE_WISP_DRAINING_ATTACK", "magiclysm:encounters_perks.will_o_the_wisp_draining_attack" },
            { "EOC_MAGUS_DIAMOND_IMBUEMENT", "magiclysm:arcane_schools.magus_diamond_imbuement" }, { "EOC_MAGUS_DIAMOND_IMBUEMENT_ITEM", "magiclysm:conjuration_items.magus_diamond_imbuement_item" }, { "EOC_MAGUS_FAR_HAND_PULL", "magiclysm:arcane_schools.magus_far_hand_pull" },
            { "EOC_MAGUS_FAR_HAND_PULL_CREATURE", "magiclysm:arcane_schools.magus_far_hand_pull_creature", "magiclysm:arcane_schools.magus_far_hand_pull_creature.can" },
            { "EOC_MAGUS_FAR_HAND_PULL_ITEM", "magiclysm:conjuration_items.magus_far_hand_pull_item", "magiclysm:conjuration_items.magus_far_hand_pull_item.can" }, { "EOC_MAGUS_MARK", "magiclysm:arcane_schools.magus_mark" },
            { "EOC_MAGUS_PUSH_NEARBY_ENEMIES_BACK", "magiclysm:arcane_schools.magus_push_nearby_enemies_back" }, { "EOC_MAGUS_RECALL", "magiclysm:arcane_schools.magus_recall" }, { "EOC_MAGUS_STOP_ATTACK_SHIELD", "magiclysm:arcane_schools.magus_stop_attack_shield" },
            { "EOC_MANA_FLASH_SPELLCASTING_FINISH", "magiclysm:arcane_schools.mana_flash_spellcasting_finish" }, { "EOC_MANA_LEECH_PLAYER_NOT_WORN", "magiclysm:arcane_schools.mana_leech_player_not_worn" }, { "EOC_MANA_LEECH_START", "magiclysm:arcane_schools.mana_leech_start" },
            { "EOC_MANA_LEECH_UNLOCK", "magiclysm:arcane_schools.mana_leech_unlock" }, { "EOC_MANA_LUM_EXTERNAL_RANDOM_TRIGGER", "magiclysm:arcane_schools.mana_lum_external_random_trigger" }, { "EOC_MANA_LUM_EXTERNAL_SPELLCASTING_FINISH", "magiclysm:arcane_schools.mana_lum_external_spellcasting_finish" },
            { "EOC_MANA_OVERLOAD_MAKES_SPELLS_MORE_DIFFICULT", "magiclysm:arcane_schools.mana_overload_makes_spells_more_difficult" }, { "EOC_MC_CASTED_A_SPELL_LEARN_BOOST", "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost" },
            { "EOC_MC_CASTED_A_SPELL_LEARN_BOOST_ATTUNED", "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_attuned" }, { "EOC_MC_CASTED_A_SPELL_LEARN_BOOST_BIOTEK", "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_biotek" },
            { "EOC_MC_CASTED_A_SPELL_LEARN_BOOST_CLASSLESS", "magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_classless" }, { "EOC_NO_CASTING_CONVEYANCE_SPELLS_EFFECTS", "magiclysm:arcane_schools.no_casting_conveyance_spells_effects" },
            { "EOC_NO_CASTING_ENERVATION_SPELLS_EFFECTS", "magiclysm:arcane_schools.no_casting_enervation_spells_effects" }, { "EOC_NO_CASTING_FOR_EMPTY", "magiclysm:encounters_perks.no_casting_for_empty" },
            { "EOC_NO_CASTING_RESTORATION_SPELLS_EFFECTS", "magiclysm:arcane_schools.no_casting_restoration_spells_effects" }, { "EOC_NO_CASTING_TRANSFORMATION_SPELLS_EFFECTS", "magiclysm:arcane_schools.no_casting_transformation_spells_effects" },
            { "EOC_PERK_PORTAL_STORM_MANA_MUTATOR", "magiclysm:arcane_schools.perk_portal_storm_mana_mutator" }, { "EOC_PLAYER_IN_FORGE", "magiclysm:conjuration_items.player_in_forge" }, { "EOC_PUT_ON_WILDSHAPE_CLOAK_BEAR", "magiclysm:encounters_perks.put_on_wildshape_cloak_bear" },
            { "EOC_PUT_ON_WILDSHAPE_CLOAK_BEAR_REMOVE", "magiclysm:encounters_perks.put_on_wildshape_cloak_bear_remove" }, { "EOC_PUT_ON_WILDSHAPE_CLOAK_DEER", "magiclysm:encounters_perks.put_on_wildshape_cloak_deer" },
            { "EOC_PUT_ON_WILDSHAPE_CLOAK_DEER_FOLLOWUP", "magiclysm:encounters_perks.put_on_wildshape_cloak_deer_followup" }, { "EOC_PUT_ON_WILDSHAPE_CLOAK_FISH", "magiclysm:encounters_perks.put_on_wildshape_cloak_fish" },
            { "EOC_PUT_ON_WILDSHAPE_CLOAK_FISH_REMOVE", "magiclysm:encounters_perks.put_on_wildshape_cloak_fish_remove" }, { "EOC_ROCK_TROLL_TURN_TO_STONE", "magiclysm:encounters_perks.rock_troll_turn_to_stone" }, { "EOC_RUST_MONSTER_DETECT_METAL", "magiclysm:encounters_perks.rust_monster_detect_metal" },
            { "EOC_RUST_MONSTER_DETECT_METAL_TRUE", "magiclysm:encounters_perks.rust_monster_detect_metal_true" }, { "EOC_RUST_MONSTER_INCREASE_AGGRESSION", "magiclysm:encounters_perks.rust_monster_increase_aggression" }, { "EOC_RUST_MONSTER_RUSTING", "magiclysm:encounters_perks.rust_monster_rusting" },
            { "EOC_RUST_MONSTER_RUSTING_FALSE", "magiclysm:encounters_perks.rust_monster_rusting_false" }, { "EOC_RUST_MONSTER_RUSTING_TRUE", "magiclysm:encounters_perks.rust_monster_rusting_true" },
            { "EOC_SHAPESHIFTING_ARMOR_CHECK_RETURN_ARMOR_TO_NORMAL", "magiclysm:encounters_perks.shapeshifting_armor_check_return_armor_to_normal" }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM", "magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form" },
            { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_APPLY_FLAGS", "magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form_apply_flags" },
            { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_REMOVE_FLAGS", "magiclysm:encounters_perks.shapeshifting_armor_check_subsume_into_form_remove_flags" }, { "EOC_SOUL_AFTERBURNER", "magiclysm:encounters_perks.soul_afterburner" },
            { "EOC_SPELL_GRANT_MANA_ADD1", "magiclysm:arcane_schools.spell_grant_mana_add1" }, { "EOC_SPELL_GRANT_MANA_ADD1_PART2", "magiclysm:arcane_schools.spell_grant_mana_add1_part2" }, { "EOC_SPELL_GRANT_MANA_ADD2", "magiclysm:arcane_schools.spell_grant_mana_add2" },
            { "EOC_SPELL_GRANT_MANA_ADD2_PART2", "magiclysm:arcane_schools.spell_grant_mana_add2_part2" }, { "EOC_SPELL_GRANT_MANA_MULT1", "magiclysm:arcane_schools.spell_grant_mana_mult1" }, { "EOC_SPELL_GRANT_MANA_MULT1_PART2", "magiclysm:arcane_schools.spell_grant_mana_mult1_part2" },
            { "EOC_SPELL_GRANT_MANA_MULT2", "magiclysm:arcane_schools.spell_grant_mana_mult2" }, { "EOC_SPELL_GRANT_MANA_MULT2_PART2", "magiclysm:arcane_schools.spell_grant_mana_mult2_part2" }, { "EOC_SPELL_GRANT_MANA_REGEN1", "magiclysm:arcane_schools.spell_grant_mana_regen1" },
            { "EOC_SPELL_GRANT_MANA_REGEN1_PART2", "magiclysm:arcane_schools.spell_grant_mana_regen1_part2" }, { "EOC_SPELL_GRANT_MANA_REGEN2", "magiclysm:arcane_schools.spell_grant_mana_regen2" }, { "EOC_SPELL_GRANT_MANA_REGEN2_PART2", "magiclysm:arcane_schools.spell_grant_mana_regen2_part2" },
            { "EOC_STAG_BEETLE_SELECTOR", "magiclysm:conjuration_items.stag_beetle_selector" }, { "EOC_STARE", "magiclysm:encounters_perks.stare" }, { "EOC_STARE1", "magiclysm:encounters_perks.stare1" }, { "EOC_SUMMON_MUSHROOMS", "magiclysm:conjuration_items.summon_mushrooms" },
            { "EOC_SUMMON_STAG_BEETLE", "magiclysm:conjuration_items.summon_stag_beetle" }, { "EOC_SUMMON_ZOMBIE", "magiclysm:conjuration_items.summon_zombie" }, { "EOC_SUMMON_ZOMBIE_SWARM", "magiclysm:conjuration_items.summon_zombie_swarm" },
            { "EOC_TECHNOMANCER_POWER_LINKAGE", "magiclysm:arcane_schools.technomancer_power_linkage" }, { "EOC_TECHNOMANCER_POWER_LINKAGE_ITEM", "magiclysm:conjuration_items.technomancer_power_linkage_item" },
            { "EOC_THAUMIC_ZOMBIES_INCREASE_DIFFICULTY", "magiclysm:encounters_perks.thaumic_zombies_increase_difficulty" }, { "EOC_THAUMIC_ZOMBIE_MANA_DRAIN", "magiclysm:arcane_schools.thaumic_zombie_mana_drain" },
            { "EOC_THAUMIC_ZOMBIE_MANA_DRAIN_BITE", "magiclysm:arcane_schools.thaumic_zombie_mana_drain_bite" }, { "EOC_VALIDATE_FORGE", "magiclysm:conjuration_items.validate_forge" }, { "EOC_WARG_FOOD_ISNT_REAL", "magiclysm:conjuration_items.warg_food_isnt_real" },
            { "EOC_animist_caster_level_boost", "magiclysm:earthshaper_druid.animist_caster_level_boost" }, { "EOC_biomancer_caster_level_boost", "magiclysm:earthshaper_druid.biomancer_caster_level_boost" }, { "EOC_druid_caster_level_boost", "magiclysm:earthshaper_druid.druid_caster_level_boost" },
            { "EOC_druid_caster_level_boost_1", "magiclysm:earthshaper_druid.druid_caster_level_boost_1" }, { "EOC_druid_caster_level_boost_2", "magiclysm:earthshaper_druid.druid_caster_level_boost_2" }, { "EOC_druid_caster_level_boost_3", "magiclysm:earthshaper_druid.druid_caster_level_boost_3" },
            { "EOC_druid_caster_level_boost_5", "magiclysm:earthshaper_druid.druid_caster_level_boost_5" }, { "EOC_earthshaper_caster_level_boost", "magiclysm:earthshaper_druid.earthshaper_caster_level_boost" },
            { "EOC_earthshaper_caster_level_boost_1", "magiclysm:earthshaper_druid.earthshaper_caster_level_boost_1" }, { "EOC_earthshaper_caster_level_boost_2", "magiclysm:earthshaper_druid.earthshaper_caster_level_boost_2" },
            { "EOC_earthshaper_caster_level_boost_3", "magiclysm:earthshaper_druid.earthshaper_caster_level_boost_3" }, { "EOC_earthshaper_caster_level_boost_5", "magiclysm:earthshaper_druid.earthshaper_caster_level_boost_5" },
            { "EOC_kelvinist_caster_level_boost", "magiclysm:arcane_schools.kelvinist_caster_level_boost" }, { "EOC_magus_caster_level_boost", "magiclysm:arcane_schools.magus_caster_level_boost" }, { "EOC_perk_caster_level_up_animist", "magiclysm:earthshaper_druid.perk_caster_level_up_animist" },
            { "EOC_perk_caster_level_up_biomancer", "magiclysm:earthshaper_druid.perk_caster_level_up_biomancer" }, { "EOC_perk_caster_level_up_druid", "magiclysm:earthshaper_druid.perk_caster_level_up_druid" },
            { "EOC_perk_caster_level_up_earthshaper", "magiclysm:earthshaper_druid.perk_caster_level_up_earthshaper" }, { "EOC_perk_caster_level_up_kelvinist", "magiclysm:arcane_schools.perk_caster_level_up_kelvinist" },
            { "EOC_perk_caster_level_up_magus", "magiclysm:arcane_schools.perk_caster_level_up_magus" }, { "EOC_perk_caster_level_up_stormshaper", "magiclysm:arcane_schools.perk_caster_level_up_stormshaper" },
            { "EOC_perk_caster_level_up_technomancer", "magiclysm:arcane_schools.perk_caster_level_up_technomancer" }, { "EOC_stormshaper_caster_level_boost", "magiclysm:arcane_schools.stormshaper_caster_level_boost" },
            { "EOC_technomancer_caster_level_boost", "magiclysm:arcane_schools.technomancer_caster_level_boost" }, { "EOC_technomancer_caster_level_boost_finish_casting", "magiclysm:arcane_schools.technomancer_caster_level_boost_finish_casting" },
            { "SUN_MAGE_BUFF", "magiclysm:encounters_perks.sun_mage_buff" }, { "eoc_crystal_spawn", "magiclysm:arcane_schools.crystal_spawn" },
        },
    },
    {
        migrating_mod_id = "aftershock_exoplanet",
        aliases = {
            { "EOC_AFS_AUGUSTMOON_SHUTTLE_RECALL", "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_shuttle_recall" }, { "EOC_AFS_AUGUSTMOON_SPACEPORT_TP", "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_spaceport_tp" },
            { "EOC_AFS_AUGUSTMOON_TO_LANDING_PAD_CARGO_TP", "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_to_landing_pad_cargo_tp" }, { "EOC_AFS_CALL_AUGUSTMOON_SHUTTLE", "aftershock_exoplanet:spaceship_navigation.afs_call_augustmoon_shuttle" },
            { "EOC_AFS_CONCENTRATION_COSTS_FOCUS", "aftershock_exoplanet:esper_psionics.afs_concentration_costs_focus" }, { "EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY", "aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency" },
            { "EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY_INT", "aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency_int" }, { "EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY_MASTER", "aftershock_exoplanet:esper_psionics.afs_concentration_success_proficiency_master" },
            { "EOC_AFS_CONCENTRATION_VS_LIMIT_CALCULATIONS", "aftershock_exoplanet:esper_psionics.afs_concentration_vs_limit_calculations" }, { "EOC_AFS_ELECTROKINETIC_RECIPE_TEACHER", "aftershock_exoplanet:esper_psionics.afs_electrokinetic_recipe_teacher" },
            { "EOC_AFS_ELECTROKIN_HACKING_INTERFACE_INITIATE", "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_initiate" }, { "EOC_AFS_ELECTROKIN_HACKING_INTERFACE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_maintenance" },
            { "EOC_AFS_ELECTROKIN_HACKING_INTERFACE_SWITCHER", "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_switcher" }, { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INITIATE", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_initiate" },
            { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner" }, { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_COUNTER", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_counter" },
            { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_FINALIZATION", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_finalization" },
            { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_VALUE_ADDED", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_value_added" },
            { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_maintenance" }, { "EOC_AFS_ELECTROKIN_REMOVE_HACKING_INTERFACE", "aftershock_exoplanet:esper_psionics.afs_electrokin_remove_hacking_interface" },
            { "EOC_AFS_ELECTROKIN_REMOVE_PERSONAL_BATTERY", "aftershock_exoplanet:esper_psionics.afs_electrokin_remove_personal_battery" }, { "EOC_AFS_ELECTROKIN_REMOVE_SEE_ELECTRICITY", "aftershock_exoplanet:esper_psionics.afs_electrokin_remove_see_electricity" },
            { "EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_INITIATE", "aftershock_exoplanet:esper_psionics.afs_electrokin_see_electricity_initiate" }, { "EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_electrokin_see_electricity_maintenance" },
            { "EOC_AFS_END_PSI_POWERS_MAINTAINED", "aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained" }, { "EOC_AFS_ESPER_BROKEN_LIMB_ENDS_POWERS", "aftershock_exoplanet:esper_psionics.afs_esper_broken_limb_ends_powers" },
            { "EOC_AFS_ESPER_CHANNEL_COSTS_FOCUS", "aftershock_exoplanet:esper_psionics.afs_esper_channel_costs_focus" }, { "EOC_AFS_ESPER_CONSEQUENCES_VALUE_DECREASER", "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_decreaser" },
            { "EOC_AFS_ESPER_CONSEQUENCES_VALUE_INCREASER", "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_increaser" }, { "EOC_AFS_ESPER_CONSEQUENCES_VALUE_INCREASER_2", "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_increaser_2" },
            { "EOC_AFS_ESPER_DAZED_ENDS_POWERS", "aftershock_exoplanet:esper_psionics.afs_esper_dazed_ends_powers" }, { "EOC_AFS_ESPER_DAZED_ENDS_POWERS_2", "aftershock_exoplanet:esper_psionics.afs_esper_dazed_ends_powers_2" },
            { "EOC_AFS_ESPER_OLD_EFFECTS_REMOVAL", "aftershock_exoplanet:esper_psionics.afs_esper_old_effects_removal" }, { "EOC_AFS_ESPER_SLEEP_ENDS_POWERS", "aftershock_exoplanet:esper_psionics.afs_esper_sleep_ends_powers" },
            { "EOC_AFS_ESPER_STUNNED_ENDS_POWERS", "aftershock_exoplanet:esper_psionics.afs_esper_stunned_ends_powers" }, { "EOC_AFS_ESPER_WEARINESS_ENDS_POWERS", "aftershock_exoplanet:esper_psionics.afs_esper_weariness_ends_powers" },
            { "EOC_AFS_ESPER_WINDED_ENDS_POWERS", "aftershock_exoplanet:esper_psionics.afs_esper_winded_ends_powers" }, { "EOC_AFS_FIND_LANDING_PAD", "aftershock_exoplanet:spaceship_navigation.afs_find_landing_pad" },
            { "EOC_AFS_FIND_PORT_AUGUSTMOON", "aftershock_exoplanet:spaceship_navigation.afs_find_port_augustmoon" }, { "EOC_AFS_LANDING_PAD_TP", "aftershock_exoplanet:spaceship_navigation.afs_landing_pad_tp" },
            { "EOC_AFS_LAND_AUGUSTMOON_SHUTTLE", "aftershock_exoplanet:spaceship_navigation.afs_land_augustmoon_shuttle" }, { "EOC_AFS_LEADERSHIP_SWITCH", "aftershock_exoplanet:spaceship_navigation.afs_leadership_switch" },
            { "EOC_AFS_LECTROKIN_PERSONAL_BATTERY_INV_SCANNER_CHARGER", "aftershock_exoplanet:esper_psionics.afs_lectrokin_personal_battery_inv_scanner_charger" }, { "EOC_AFS_MEDIGEL_ADD", "aftershock_exoplanet:exoplanet_environment.afs_medigel_add" },
            { "EOC_AFS_MEDIGEL_REMOVE", "aftershock_exoplanet:exoplanet_environment.afs_medigel_remove" }, { "EOC_AFS_POWER_MAINTENANCE_CONCENTRATION_CHECK", "aftershock_exoplanet:esper_psionics.afs_power_maintenance_concentration_check" },
            { "EOC_AFS_POWER_MAINTENANCE_MINUS_ONE", "aftershock_exoplanet:esper_psionics.afs_power_maintenance_minus_one" }, { "EOC_AFS_POWER_MAINTENANCE_PLUS_ONE", "aftershock_exoplanet:esper_psionics.afs_power_maintenance_plus_one" },
            { "EOC_AFS_PRECOG_CRAFTING_ADD_BLINDNESS_WHEN_CRAFTING", "aftershock_exoplanet:esper_psionics.afs_precog_crafting_add_blindness_when_crafting" },
            { "EOC_AFS_PRECOG_CRAFTING_REMOVE_BLINDNESS_WHEN_DONE_CRAFTING", "aftershock_exoplanet:esper_psionics.afs_precog_crafting_remove_blindness_when_done_crafting" }, { "EOC_AFS_PRECOG_CRAFT_BONUS_INITIATE", "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_initiate" },
            { "EOC_AFS_PRECOG_CRAFT_BONUS_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_maintenance" }, { "EOC_AFS_PRECOG_CRAFT_BONUS_SWITCHER", "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_switcher" },
            { "EOC_AFS_PRECOG_DANGER_SENSE_INITIATE", "aftershock_exoplanet:esper_psionics.afs_precog_danger_sense_initiate" }, { "EOC_AFS_PRECOG_DANGER_SENSE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_danger_sense_maintenance" },
            { "EOC_AFS_PRECOG_DODGE_BONUS_INITIATE", "aftershock_exoplanet:esper_psionics.afs_precog_dodge_bonus_initiate" }, { "EOC_AFS_PRECOG_DODGE_BONUS_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_dodge_bonus_maintenance" },
            { "EOC_AFS_PRECOG_FOREWARNING_REMOVE", "aftershock_exoplanet:esper_psionics.afs_precog_forewarning_remove" }, { "EOC_AFS_PRECOG_MELEE_ENHANCE_INITIATE", "aftershock_exoplanet:esper_psionics.afs_precog_melee_enhance_initiate" },
            { "EOC_AFS_PRECOG_MELEE_ENHANCE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_melee_enhance_maintenance" }, { "EOC_AFS_PRECOG_RANGED_ENHANCE_INITIATE", "aftershock_exoplanet:esper_psionics.afs_precog_ranged_enhance_initiate" },
            { "EOC_AFS_PRECOG_RANGED_ENHANCE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_ranged_enhance_maintenance" }, { "EOC_AFS_PRECOG_RECIPE_TEACHER", "aftershock_exoplanet:esper_psionics.afs_precog_recipe_teacher" },
            { "EOC_AFS_PRECOG_REMOVE_CRAFT_BONUS", "aftershock_exoplanet:esper_psionics.afs_precog_remove_craft_bonus" }, { "EOC_AFS_PRECOG_REMOVE_DANGER_SENSE", "aftershock_exoplanet:esper_psionics.afs_precog_remove_danger_sense" },
            { "EOC_AFS_PRECOG_REMOVE_DODGE_BONUS", "aftershock_exoplanet:esper_psionics.afs_precog_remove_dodge_bonus" }, { "EOC_AFS_PRECOG_REMOVE_MELEE_ENHANCE", "aftershock_exoplanet:esper_psionics.afs_precog_remove_melee_enhance" },
            { "EOC_AFS_PRECOG_REMOVE_RANGED_ENHANCE", "aftershock_exoplanet:esper_psionics.afs_precog_remove_ranged_enhance" }, { "EOC_AFS_PSIONICS_ADVERSE_EVENTS", "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_events" },
            { "EOC_AFS_PSIONICS_ADVERSE_EVENT_HEADACHE", "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_headache" }, { "EOC_AFS_PSIONICS_ADVERSE_EVENT_HEALTH_PENALTY", "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_health_penalty" },
            { "EOC_AFS_PSIONICS_ADVERSE_EVENT_NOSEBLEED", "aftershock_exoplanet:esper_psionics.afs_psionics_adverse_event_nosebleed" }, { "EOC_AFS_PSI_MAINTENANCE_MAKES_YOU_WEARY", "aftershock_exoplanet:esper_psionics.afs_psi_maintenance_makes_you_weary" },
            { "EOC_AFS_PSI_MAKES_YOU_WEARY", "aftershock_exoplanet:esper_psionics.afs_psi_makes_you_weary" }, { "EOC_AFS_PSI_PRACTICE_FOCUS_MOD", "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod" },
            { "EOC_AFS_PSI_PRACTICE_FOCUS_MOD_2", "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_2" }, { "EOC_AFS_PSI_PRACTICE_FOCUS_MOD_3", "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_3" },
            { "EOC_AFS_PSI_PRACTICE_FOCUS_MOD_4", "aftershock_exoplanet:esper_psionics.afs_psi_practice_focus_mod_4" }, { "EOC_AFS_PSI_SKILL_INCREASE_ON_USE_FINALIZE", "aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_finalize" },
            { "EOC_AFS_PSI_SKILL_INCREASE_ON_USE_INITIALIZE", "aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_initialize" }, { "EOC_AFS_REPEATED_CHANNELING_VALUE_DECREASER", "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_decreaser" },
            { "EOC_AFS_REPEATED_CHANNELING_VALUE_INCREASER", "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_increaser" }, { "EOC_AFS_REPEATED_CHANNELING_VALUE_INCREASER_2", "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_increaser_2" },
            { "EOC_AFS_STIMPACK", "aftershock_exoplanet:exoplanet_environment.afs_stimpack" }, { "EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR", "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector" },
            { "EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PULL", "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_pull", "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_pull.can" },
            { "EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PUSH", "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_push", "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector_push.can" },
            { "EOC_AFS_TELEKINETIC_FORCE_SHOVE_PULL_CHECKER", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_pull_checker" }, { "EOC_AFS_TELEKINETIC_FORCE_SHOVE_PUSH_CHECKER", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_push_checker" },
            { "EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector" },
            { "EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_pull", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_pull.can" },
            { "EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_push", "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector_push.can" },
            { "EOC_AFS_TELEKINETIC_PUSH_DIRECTION_PICKER", "aftershock_exoplanet:esper_psionics.afs_telekinetic_push_direction_picker" }, { "EOC_AFS_TELEKINETIC_PUSH_DOWN_CHECKER", "aftershock_exoplanet:esper_psionics.afs_telekinetic_push_down_checker" },
            { "EOC_AFS_TELEKINETIC_RECIPE_TEACHER", "aftershock_exoplanet:esper_psionics.afs_telekinetic_recipe_teacher" }, { "EOC_AFS_TELEKIN_MOMENTUM_INITIATE", "aftershock_exoplanet:esper_psionics.afs_telekin_momentum_initiate" },
            { "EOC_AFS_TELEKIN_MOMENTUM_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telekin_momentum_maintenance" }, { "EOC_AFS_TELEKIN_REMOVE_MOMENTUM", "aftershock_exoplanet:esper_psionics.afs_telekin_remove_momentum" },
            { "EOC_AFS_TELEKIN_WAVE_TARGETS", "aftershock_exoplanet:esper_psionics.afs_telekin_wave_targets" }, { "EOC_AFS_TELEPATH_RECIPE_TEACHER", "aftershock_exoplanet:esper_psionics.afs_telepath_recipe_teacher" },
            { "EOC_AFS_TELEPATH_REMOVE_SENSE_MINDS", "aftershock_exoplanet:esper_psionics.afs_telepath_remove_sense_minds" }, { "EOC_AFS_TELEPATH_REMOVE_TELEPATHIC_SHIELD", "aftershock_exoplanet:esper_psionics.afs_telepath_remove_telepathic_shield" },
            { "EOC_AFS_TELEPATH_REMOVE_TELEPATHIC_SUGGESTION", "aftershock_exoplanet:esper_psionics.afs_telepath_remove_telepathic_suggestion" }, { "EOC_AFS_TELEPATH_SENSE_MINDS_INITIATE", "aftershock_exoplanet:esper_psionics.afs_telepath_sense_minds_initiate" },
            { "EOC_AFS_TELEPATH_SENSE_MINDS_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telepath_sense_minds_maintenance" }, { "EOC_AFS_TELEPATH_SHIELD_INITIATE", "aftershock_exoplanet:esper_psionics.afs_telepath_shield_initiate" },
            { "EOC_AFS_TELEPATH_SHIELD_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telepath_shield_maintenance" }, { "EOC_AFS_TELEPATH_SUGGESTION_INITIATE", "aftershock_exoplanet:esper_psionics.afs_telepath_suggestion_initiate" },
            { "EOC_AFS_TELEPATH_SUGGESTION_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telepath_suggestion_maintenance" }, { "EOC_AFS_TEST_AUGUSTMOON_TP", "aftershock_exoplanet:spaceship_navigation.afs_test_augustmoon_tp" },
            { "EOC_AFS_UPGRADE_ESPERS_ON_GAME_START", "aftershock_exoplanet:missions_encounters.afs_upgrade_espers_on_game_start" }, { "EOC_AFS_UPGRADE_ESPERS_ON_LOAD", "aftershock_exoplanet:missions_encounters.afs_upgrade_espers_on_load" },
            { "EOC_BALTHAZAR_CHECK_PROGRESS", "aftershock_exoplanet:exodii_robofac.balthazar_check_progress" }, { "EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_HACKING_INTERFACE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_hacking_interface" },
            { "EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_PERSONAL_BATTERY", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_personal_battery" },
            { "EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_RECHARGE_VEHICLE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_recharge_vehicle" },
            { "EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_SEE_ELECTRIC", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_see_electric" },
            { "EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_SHOCK_TOUCH", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_shock_touch" },
            { "EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_ZAP_ENEMIES", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_zap_enemies" }, { "EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_CRAFT_BONUS", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_craft_bonus" },
            { "EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DAMAGE_FORESEE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_damage_foresee" }, { "EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DANGER_SENSE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_danger_sense" },
            { "EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DODGE_BONUS", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_dodge_bonus" }, { "EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_MELEE_ENHANCE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_melee_enhance" },
            { "EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_RANGED_ENHANCE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_ranged_enhance" }, { "EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MINDHAMMER", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_mindhammer" },
            { "EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOMENTUM", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_momentum" },
            { "EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOVE_CREATURE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_move_creature" },
            { "EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOVE_ITEM", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_move_item" },
            { "EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_WAVE_OF_FORCE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_wave_of_force" }, { "EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_BLAST", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_blast" },
            { "EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_CONFUSION", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_confusion" }, { "EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_MIND_SENSE", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_mind_sense" },
            { "EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_SHIELD", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_shield" }, { "EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_SUGGESTION", "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_suggestion" },
            { "EOC_COMPUTER_GENERIC_SALVAGE_FAIL", "aftershock_exoplanet:missions_encounters.computer_generic_salvage_fail" }, { "EOC_CONDITION_CAN_DATA_SALVAGE", "aftershock_exoplanet:missions_encounters.can_data_salvage", "aftershock_exoplanet:missions_encounters.can_data_salvage" },
            { "EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", "aftershock_exoplanet:esper_psionics.esper_maintained_powers_list", "aftershock_exoplanet:esper_psionics.esper_maintained_powers_list" },
            { "EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", "aftershock_exoplanet:esper_psionics.esper_trait_and_school_list", "aftershock_exoplanet:esper_psionics.esper_trait_and_school_list" }, { "EOC_DATA_SALVAGE", "aftershock_exoplanet:missions_encounters.data_salvage" },
            { "EOC_ESPOD_CONTROL", "aftershock_exoplanet:spaceship_navigation.espod_control" }, { "EOC_GENERIC_SALVAGE_COMPUTER", "aftershock_exoplanet:missions_encounters.generic_salvage_computer" }, { "EOC_GET_AUGUSTMOON_KIT", "aftershock_exoplanet:spaceship_navigation.get_augustmoon_kit" },
            { "EOC_JETPACK_RUN_ACTIVE", "aftershock_exoplanet:cybernetics_hacking.jetpack_run_active" }, { "EOC_JETPACK_RUN_DEACTIVATE", "aftershock_exoplanet:cybernetics_hacking.jetpack_run_deactivate" }, { "EOC_PORT_TO_LANDING_PAD_TP", "aftershock_exoplanet:spaceship_navigation.port_to_landing_pad_tp" },
            { "EOC_QUARTERMASTER_DID_NOT_PAY_BRIBE", "aftershock_exoplanet:missions_encounters.quartermaster_did_not_pay_bribe" }, { "EOC_SHIP_AUTO_CONTROL", "aftershock_exoplanet:spaceship_navigation.ship_auto_control" }, { "EOC_SHIP_CLEANUP", "aftershock_exoplanet:spaceship_navigation.ship_cleanup" },
            { "EOC_SHIP_RAMP", "aftershock_exoplanet:spaceship_navigation.ship_ramp" }, { "EOC_SHIP_TELEPORTS", "aftershock_exoplanet:spaceship_navigation.ship_teleports" }, { "EOC_SHIP_THI_MANUAL_CONTROL", "aftershock_exoplanet:spaceship_navigation.ship_thi_manual_control" },
            { "EOC_SHIP_THI_MANUAL_QUERY", "aftershock_exoplanet:spaceship_navigation.ship_thi_manual_query" }, { "EOC_SHIP_THI_TO_SALUS_ORBIT", "aftershock_exoplanet:spaceship_navigation.ship_thi_to_salus_orbit" },
            { "EOC_SHIP_THI_TO_SPACEPORT", "aftershock_exoplanet:spaceship_navigation.ship_thi_to_spaceport" }, { "EOC_SHIP_TP", "aftershock_exoplanet:spaceship_navigation.ship_tp" }, { "EOC_SHIP_VER", "aftershock_exoplanet:spaceship_navigation.ship_ver" },
            { "EOC_SHIP_mon", "aftershock_exoplanet:spaceship_navigation.ship_mon" }, { "EOC_SHIP_npc", "aftershock_exoplanet:spaceship_navigation.ship_npc" }, { "EOC_SHIP_veh", "aftershock_exoplanet:spaceship_navigation.ship_veh" }, { "EOC_SHIP_zone", "aftershock_exoplanet:spaceship_navigation.ship_zone" },
            { "EOC_SHOCK_MINE_CONTROL", "aftershock_exoplanet:cybernetics_hacking.shock_mine_control" }, { "EOC_TEACH_AFS_ELECTROKINETIC_CONTEMPLATE_RECIPES", "aftershock_exoplanet:esper_psionics.teach_afs_electrokinetic_contemplate_recipes" },
            { "EOC_TEACH_AFS_PRECOG_CONTEMPLATE_RECIPES", "aftershock_exoplanet:esper_psionics.teach_afs_precog_contemplate_recipes" }, { "EOC_TEACH_AFS_TELEKINETIC_CONTEMPLATE_RECIPES", "aftershock_exoplanet:esper_psionics.teach_afs_telekinetic_contemplate_recipes" },
            { "EOC_TEACH_AFS_TELEPATH_CONTEMPLATE_RECIPES", "aftershock_exoplanet:esper_psionics.teach_afs_telepath_contemplate_recipes" }, { "EOC_UICA_VEHICLE_BUY", "aftershock_exoplanet:missions_encounters.uica_vehicle_buy" },
            { "EOC_VALIDATE_LANDING_PAD", "aftershock_exoplanet:spaceship_navigation.validate_landing_pad" }, { "EOC_VALIDATE_PORT_AUGUSTMOON", "aftershock_exoplanet:spaceship_navigation.validate_port_augustmoon" }, { "EOC_afs_do_shield", "aftershock_exoplanet:cybernetics_hacking.afs_do_shield" },
            { "EOC_afs_generic_hack_critical_fail", "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_critical_fail" }, { "EOC_afs_generic_hack_minor_failure_alarm", "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_alarm" },
            { "EOC_afs_generic_hack_minor_failure_hurt", "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_hurt" }, { "EOC_afs_generic_hack_minor_failures", "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failures" },
            { "EOC_afs_hack_failure", "aftershock_exoplanet:cybernetics_hacking.afs_hack_failure" }, { "EOC_afs_hack_generic_success", "aftershock_exoplanet:cybernetics_hacking.afs_hack_generic_success" }, { "EOC_afs_hack_success", "aftershock_exoplanet:cybernetics_hacking.afs_hack_success" },
            { "EOC_afs_hack_unlock", "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock" }, { "EOC_augustmoon_reroll_vending_machine", "aftershock_exoplanet:spaceship_navigation.augustmoon_reroll_vending_machine" },
            { "EOC_bio_start_shield", "aftershock_exoplanet:cybernetics_hacking.bio_start_shield" }, { "EOC_bio_stop_shield", "aftershock_exoplanet:cybernetics_hacking.bio_stop_shield" }, { "EOC_bio_update_ui", "aftershock_exoplanet:cybernetics_hacking.bio_update_ui" },
            { "EOC_check_drop_shield_gen", "aftershock_exoplanet:cybernetics_hacking.check_drop_shield_gen" }, { "EOC_detonate_shield", "aftershock_exoplanet:cybernetics_hacking.detonate_shield" }, { "EOC_hack_bionic_power_consume", "aftershock_exoplanet:cybernetics_hacking.hack_bionic_power_consume" },
            { "EOC_hack_bionic_power_consume_found_item", "aftershock_exoplanet:cybernetics_hacking.hack_bionic_power_consume_found_item" }, { "EOC_hack_cryo_storage_unit_success", "aftershock_exoplanet:cybernetics_hacking.hack_cryo_storage_unit_success" },
            { "EOC_hack_item_power_consume", "aftershock_exoplanet:cybernetics_hacking.hack_item_power_consume" }, { "EOC_hack_item_power_consume_found_item", "aftershock_exoplanet:cybernetics_hacking.hack_item_power_consume_found_item" },
            { "EOC_hack_with_tool", "aftershock_exoplanet:cybernetics_hacking.hack_with_tool" }, { "EOC_return_to_partyleader", "aftershock_exoplanet:missions_encounters.return_to_partyleader" }, { "EOC_start_lock_hack", "aftershock_exoplanet:cybernetics_hacking.start_lock_hack" },
            { "EOC_start_shield", "aftershock_exoplanet:cybernetics_hacking.start_shield" }, { "EOC_stop_shield", "aftershock_exoplanet:cybernetics_hacking.stop_shield" }, { "EOC_unlock_afs_crate", "aftershock_exoplanet:tiles.unlock_afs_crate" },
            { "EOC_unlock_afs_cryo_storage_unit", "aftershock_exoplanet:tiles.unlock_afs_cryo_storage_unit" }, { "EOC_unlock_afs_display_case", "aftershock_exoplanet:tiles.unlock_afs_display_case" }, { "EOC_unlock_afs_e_safe", "aftershock_exoplanet:tiles.unlock_afs_e_safe" },
            { "EOC_unlock_afs_metal_door", "aftershock_exoplanet:tiles.unlock_afs_metal_door" }, { "EOC_unlock_afs_security_panel", "aftershock_exoplanet:tiles.unlock_afs_security_panel" }, { "EOC_unlock_afs_security_panel_10", "aftershock_exoplanet:tiles.unlock_afs_security_panel_10" },
            { "_BIO_SHIELD_SETUP", "aftershock_exoplanet:cybernetics_hacking.bio_shield_setup" }, { "_EOC_AFS_AUGUSTMOON_CARGO_TP", "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_cargo_tp" }, { "_EOC_JETPACK_RUN_ACTIVE", "aftershock_exoplanet:cybernetics_hacking.jetpack_run_active_2" },
            { "_EOC_JETPACK_RUN_DEACTIVATE", "aftershock_exoplanet:cybernetics_hacking.jetpack_run_deactivate_2" }, { "_EOC_return_to_partyleader_do", "aftershock_exoplanet:missions_encounters.return_to_partyleader_do" }, { "_SHIELD_SETUP", "aftershock_exoplanet:cybernetics_hacking.shield_setup" },
            { "_afs_actually_do_shield", "aftershock_exoplanet:cybernetics_hacking.afs_actually_do_shield" }, { "_afs_drop_update_power", "aftershock_exoplanet:cybernetics_hacking.afs_drop_update_power" }, { "_afs_energy_shield", "aftershock_exoplanet:cybernetics.afs_energy_shield" },
            { "_update_ui", "aftershock_exoplanet:cybernetics_hacking.update_ui" }, { "afs_backpack_shieldgen_activate", "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_activate" }, { "afs_backpack_shieldgen_deactivate", "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_deactivate" },
            { "afs_backpack_shieldgen_tick", "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_tick", "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_tick.can" }, { "afs_cryosuit_ui_eoc", "aftershock_exoplanet:exoplanet_environment.afs_cryosuit_ui_eoc" },
            { "afs_eoc_blood_brain_heal", "aftershock_exoplanet:exoplanet_environment.afs_eoc_blood_brain_heal" }, { "afs_eoc_chembaseline", "aftershock_exoplanet:exoplanet_environment.afs_eoc_chembaseline" }, { "afs_eoc_chemhealing", "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemhealing" },
            { "afs_eoc_chemhealing_pkill", "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemhealing_pkill" }, { "afs_eoc_chemspeed", "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemspeed" }, { "afs_eoc_chemstrength", "aftershock_exoplanet:exoplanet_environment.afs_eoc_chemstrength" },
            { "afs_eoc_hangover_baseline", "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_baseline" }, { "afs_eoc_hangover_healing", "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_healing" },
            { "afs_eoc_hangover_speed", "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_speed" }, { "afs_eoc_hangover_strength", "aftershock_exoplanet:exoplanet_environment.afs_eoc_hangover_strength" },
            { "afs_motion_sensor_audio_warning_high", "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_high" }, { "afs_motion_sensor_audio_warning_low", "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_low" },
            { "afs_motion_sensor_audio_warning_medium", "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_medium" }, { "afs_motion_sensor_eoc", "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc" },
            { "afs_motion_sensor_eoc_end_ping", "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc_end_ping" }, { "afs_night_messages", "aftershock_exoplanet:exoplanet_environment.afs_night_messages" }, { "afs_spot_spaceport", "aftershock_exoplanet:spaceship_navigation.afs_spot_spaceport" },
            { "bio_shield_heavy_activate", "aftershock_exoplanet:cybernetics.bio_shield_heavy_activate" }, { "bio_shield_medium_activate", "aftershock_exoplanet:cybernetics.bio_shield_medium_activate" }, { "bio_shield_weak_activate", "aftershock_exoplanet:cybernetics.bio_shield_weak_activate" },
            { "eoc_bio_blade_electric_off", "aftershock_exoplanet:cybernetics_hacking.bio_blade_electric_off" }, { "eoc_bio_blade_electric_on", "aftershock_exoplanet:cybernetics_hacking.bio_blade_electric_on" }, { "eoc_bio_superheater_off", "aftershock_exoplanet:cybernetics_hacking.bio_superheater_off" },
            { "eoc_bio_superheater_on", "aftershock_exoplanet:cybernetics_hacking.bio_superheater_on" },
        },
    },
    {
        migrating_mod_id = "bombastic_perks",
        aliases = {
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND", "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_DOOR_CHECK", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_door_check" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_FURNITURE_CHECK", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_furniture_check" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_MEMORIZE", "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland_memorize" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_01", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_01", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_01.can" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_02", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_02", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_02.can" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_03", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_03", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_03.can" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL", "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland_travel" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_01", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_01", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_01.can" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_02", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_02", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_02.can" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_03", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_03", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_03.can" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_WALL_CHECK", "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_wall_check" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_SLEEP_DEPRIVATION_COST_IN_CLOSETLAND", "bombastic_perks:perk_combat.closet_storage_sleep_deprivation_cost_in_closetland" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_BACK_FROM_CLOSETLAND", "bombastic_perks:perk_combat.closet_storage_travel_back_from_closetland" }, { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND", "bombastic_perks:perk_combat.closet_storage_travel_to_closetland" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_deactivate_future" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DOOR_CHECK", "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_door_check" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_FURNITURE_CHECK", "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_furniture_check" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_INITIAL_ARRIVAL", "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_initial_arrival" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_SLEEPINESS_COST", "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_sleepiness_cost" },
            { "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_WALL_CHECK", "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_wall_check" }, { "EOC_EWWWW_DE_ZOMBIE_ATTACK_ZOMBIE_SUPPRESSOR", "bombastic_perks:perk_combat.ewwww_de_zombie_attack_zombie_suppressor" },
            { "EOC_EXISTING_CHARACTER_UPDATE_BOMBASTIC_PERKS", "bombastic_perks:perk_combat.existing_character_update_bombastic_perks" }, { "EOC_HIVE_QUEEN_ATTACK_INSECT_SUPPRESSOR", "bombastic_perks:perk_combat.hive_queen_attack_insect_suppressor" },
            { "EOC_NETHER_ATTENTION_NIGHTMARES", "bombastic_perks:perk_combat.early_to_rise" }, { "EOC_PERK_ABSIT_INVIDIA_HOLY_SYMBOL", "bombastic_perks:perk_combat.absit_invidia_holy_symbol" }, { "EOC_PERK_ABSIT_INVIDIA_SALT", "bombastic_perks:perk_combat.absit_invidia_salt" },
            { "EOC_PERK_CLOSETLAND_FALL_ASLEEP_IN_CLOSETLAND", "bombastic_perks:perk_combat.perk_closetland_fall_asleep_in_closetland" }, { "EOC_PERK_CLOSETLAND_FALL_ASLEEP_IN_CLOSETLAND_BUT_HAS_DREAM_ARMOR", "bombastic_perks:perk_combat.perk_closetland_fall_asleep_in_closetland_but_has_dream_armor" },
            { "EOC_PERK_FIRSTEST_AID", "bombastic_perks:perk_combat.perk_firstest_aid" }, { "EOC_PERK_LEARN_EWWWW_DE_ZOMBIE_GAIN_RECIPE", "bombastic_perks:perk_progression.perk_learn_ewwww_de_zombie_gain_recipe" }, { "EOC_PERK_MOONSTRUCK", "bombastic_perks:perk_combat.perk_moonstruck" },
            { "EOC_PERK_PERCUSSIVE_ENTRY_LOSE_BONUS_WHEN_MOVING", "bombastic_perks:perk_combat.perk_percussive_entry_lose_bonus_when_moving" }, { "EOC_PERK_PERCUSSIVE_ENTRY_SMASHING", "bombastic_perks:perk_combat.perk_percussive_entry_smashing" },
            { "EOC_PERK_PORTAL_STORM_BIRD_MUTATOR", "bombastic_perks:perk_combat.perk_portal_storm_bird_mutator" }, { "EOC_PERK_PORTAL_STORM_FELINE_MUTATOR", "bombastic_perks:perk_combat.perk_portal_storm_feline_mutator" },
            { "EOC_PERK_PORTAL_STORM_INSECT_MUTATOR", "bombastic_perks:perk_combat.perk_portal_storm_insect_mutator" }, { "EOC_PERK_PORTAL_STORM_LUPINE_MUTATOR", "bombastic_perks:perk_combat.perk_portal_storm_lupine_mutator" },
            { "EOC_PERK_PORTAL_STORM_PLANT_MUTATOR", "bombastic_perks:perk_combat.perk_portal_storm_plant_mutator" }, { "EOC_PERK_PORTAL_STORM_SPIDER_MUTATOR", "bombastic_perks:perk_combat.perk_portal_storm_spider_mutator" },
            { "EOC_PERK_QUICK_RECOVERY_INIT", "bombastic_perks:perk_combat.perk_quick_recovery_init" }, { "EOC_PERK_SECOND_CHANCE_PREVENTION", "bombastic_perks:perk_combat.perk_second_chance_prevention" },
            { "EOC_PERK_SECOND_CHANCE_PREVENTION_ACTIVATE", "bombastic_perks:perk_combat.perk_second_chance_prevention_activate" }, { "EOC_PERK_SITUATIONAL_UNCANNY_DODGE_TAKE_DAMAGE", "bombastic_perks:perk_combat.perk_situational_uncanny_dodge_take_damage" },
            { "EOC_PERK_SOUP_FOR_SOUL_EFFECTS", "bombastic_perks:perk_combat.perk_soup_for_soul_effects" }, { "EOC_PERK_TWICE_SHY_TAKE_DAMAGE", "bombastic_perks:perk_combat.perk_twice_shy_take_damage" }, { "EOC_PERK_UNDYING_LOYALTY", "bombastic_perks:perk_combat.perk_undying_loyalty" },
            { "EOC_PERK_VENGEFUL_TAKE_DAMAGE", "bombastic_perks:perk_combat.perk_vengeful_take_damage" }, { "EOC_bombastic_perks_avatar_new", "bombastic_perks:perk_combat.avatar_new" }, { "EOC_bombastic_perks_initialize", "bombastic_perks:perk_combat.initialize" },
            { "EOC_bombastic_perks_try_configure", "bombastic_perks:perk_combat.try_configure" }, { "EOC_empath", "bombastic_perks:perk_combat.empath" }, { "EOC_empath_animal", "bombastic_perks:perk_combat.empath_animal" }, { "EOC_empath_fungus", "bombastic_perks:perk_combat.empath_fungus" },
            { "EOC_empath_insect", "bombastic_perks:perk_combat.empath_insect" }, { "EOC_empath_nether", "bombastic_perks:perk_combat.empath_nether" }, { "EOC_empath_zombie", "bombastic_perks:perk_combat.empath_zombie" }, { "EOC_give_perk_menu", "bombastic_perks:perk_progression.give_perk_menu" },
            { "EOC_give_perk_point", "bombastic_perks:perk_progression.give_perk_point" }, { "EOC_level_up", "bombastic_perks:perk_progression.level_up" }, { "EOC_level_up_exec", "bombastic_perks:perk_progression.level_up_exec" },
            { "EOC_level_up_notification", "bombastic_perks:perk_progression.level_up_notification" }, { "EOC_on_kill_check_exp", "bombastic_perks:perk_progression.on_kill_check_exp" }, { "EOC_perk_artifact_resonance_detection", "bombastic_perks:perk_combat.perk_artifact_resonance_detection" },
            { "EOC_perk_artifact_resonance_detection_active", "bombastic_perks:perk_combat.perk_artifact_resonance_detection_active" }, { "EOC_perk_bellringer_application_character", "bombastic_perks:perk_combat.perk_bellringer_application_character" },
            { "EOC_perk_bellringer_application_monster", "bombastic_perks:perk_combat.perk_bellringer_application_monster" }, { "EOC_perk_blood_drinking_heal", "bombastic_perks:perk_combat.perk_blood_drinking_heal" },
            { "EOC_perk_blood_drinking_heal_arm_l", "bombastic_perks:perk_combat.perk_blood_drinking_heal_arm_l" }, { "EOC_perk_blood_drinking_heal_arm_r", "bombastic_perks:perk_combat.perk_blood_drinking_heal_arm_r" },
            { "EOC_perk_blood_drinking_heal_head", "bombastic_perks:perk_combat.perk_blood_drinking_heal_head" }, { "EOC_perk_blood_drinking_heal_hp_check", "bombastic_perks:perk_progression.perk_blood_drinking_heal_hp_check" },
            { "EOC_perk_blood_drinking_heal_leg_l", "bombastic_perks:perk_combat.perk_blood_drinking_heal_leg_l" }, { "EOC_perk_blood_drinking_heal_leg_r", "bombastic_perks:perk_combat.perk_blood_drinking_heal_leg_r" },
            { "EOC_perk_blood_drinking_heal_torso", "bombastic_perks:perk_combat.perk_blood_drinking_heal_torso" }, { "EOC_perk_boomstick_blast_character", "bombastic_perks:perk_combat.perk_boomstick_blast_character" },
            { "EOC_perk_boomstick_blast_monster", "bombastic_perks:perk_combat.perk_boomstick_blast_monster" }, { "EOC_perk_duck_and_weave", "bombastic_perks:perk_combat.perk_duck_and_weave" }, { "EOC_perk_duck_and_weave_2", "bombastic_perks:perk_combat.perk_duck_and_weave_2" },
            { "EOC_perk_duck_and_weave_reset", "bombastic_perks:perk_progression.perk_duck_and_weave_reset" }, { "EOC_perk_rage_against_the_unnatural_checker_character", "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_character" },
            { "EOC_perk_rage_against_the_unnatural_checker_character_ranged", "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_character_ranged" },
            { "EOC_perk_rage_against_the_unnatural_checker_monster", "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_monster" },
            { "EOC_perk_rage_against_the_unnatural_checker_monster_ranged", "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_checker_monster_ranged" },
            { "EOC_perk_rage_against_the_unnatural_nether_list", "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_nether_list", "bombastic_perks:perk_progression.perk_rage_against_the_unnatural_nether_list" }, { "EOC_praise", "bombastic_perks:perk_combat.praise" },
            { "EOC_troubleseek_off", "bombastic_perks:perk_combat.troubleseek_off" }, { "EOC_troubleseek_on", "bombastic_perks:perk_combat.troubleseek_on" }, { "EOC_troubleseeking", "bombastic_perks:perk_combat.troubleseeking" },
            { "eoc_perk_dice_addition_damage", "bombastic_perks:perk_combat.perk_dice_addition_damage" }, { "event_perk_dice_addition_damage_ranged_attacks_character", "bombastic_perks:perk_combat.event_perk_dice_addition_damage_ranged_attacks_character" },
            { "event_perk_dice_addition_damage_ranged_attacks_monster", "bombastic_perks:perk_combat.event_perk_dice_addition_damage_ranged_attacks_monster" },
        },
    },
    {
        migrating_mod_id = "xedra_evolved",
        aliases = {
            { "CHARGE_STORMWROUGHT_BLOOD", "xedra:vampire.charge_stormwrought_blood" }, { "DECREASE_BERSERKER", "xedra:conditions.decrease_berserker" }, { "EOC_ACTIVATE_ANATHEMA", "xedra:labyrinth_world.activate_anathema" }, { "EOC_ALCHEMY1", "xedra:hedge_magic.alchemy1" },
            { "EOC_ALCHEMY2", "xedra:hedge_magic.alchemy2" }, { "EOC_ALCHEMY3", "xedra:hedge_magic.alchemy3" }, { "EOC_ALCHEMY3_COLD_IRON", "xedra:hedge_magic.alchemy3_cold_iron" }, { "EOC_ALCHEMY4", "xedra:hedge_magic.alchemy4" }, { "EOC_ALCHEMY5", "xedra:hedge_magic.alchemy5" },
            { "EOC_ANATHEMA_BUFF_ON_HIT", "xedra:labyrinth_world.anathema_buff_on_hit" }, { "EOC_ANATHEMA_CHECK_FOR_LATER", "xedra:labyrinth_world.anathema_check_for_later" }, { "EOC_ANATHEMA_CHECK_FOR_START", "xedra:labyrinth_world.anathema_check_for_start" },
            { "EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD", "xedra:vampire.anathema_weakness_need_vampire_blood" }, { "EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD_DRAIN", "xedra:vampire.anathema_weakness_need_vampire_blood_drain" },
            { "EOC_ANATHEMA_WITHDRAWS_FOR_NOW", "xedra:labyrinth_world.anathema_withdraws_for_now" }, { "EOC_APPLY_PARACLESIAN_DODGE_BONUS", "xedra:paraclesians.apply_paraclesian_dodge_bonus" }, { "EOC_ARION_DRINK_BLOOD", "xedra:vampire.arion_drink_blood" },
            { "EOC_ARVORE_BRIARS_SELECTOR", "xedra:changeling_folk.arvore_briars_selector" }, { "EOC_ARVORE_BRIARS_SELECTOR_ARC", "xedra:changeling_folk.arvore_briars_selector_arc", "xedra:changeling_folk.arvore_briars_selector_arc.can" },
            { "EOC_ARVORE_BRIARS_SELECTOR_LINE", "xedra:changeling_folk.arvore_briars_selector_line", "xedra:changeling_folk.arvore_briars_selector_line.can" }, { "EOC_ARVORE_DAMAGE_ZOMBIES_HEAL_LIVING", "xedra:changeling_folk.arvore_damage_zombies_heal_living" },
            { "EOC_ARVORE_DAMAGE_ZOMBIES_HEAL_LIVING_2", "xedra:changeling_folk.arvore_damage_zombies_heal_living_2" }, { "EOC_ARVORE_LOSE_PACT_OF_GREEN_IF_ATTACKING_TRIFFID", "xedra:changeling_folk.arvore_lose_pact_of_green_if_attacking_triffid" },
            { "EOC_ARVORE_LOSE_PACT_OF_GREEN_IF_ATTACKING_TRIFFID_2", "xedra:changeling_folk.arvore_lose_pact_of_green_if_attacking_triffid_2" }, { "EOC_ARVORE_OVERGROWTH", "xedra:changeling_folk.arvore_overgrowth" }, { "EOC_ARVORE_OVERGROWTH_2", "xedra:changeling_folk.arvore_overgrowth_2" },
            { "EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS", "xedra:hedge_magic.arvore_seed_bearer_switch_effects" }, { "EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS_WINTER", "xedra:changeling_courts.arvore_seed_bearer_switch_effects_winter" },
            { "EOC_ARVORE_SUMMON_FLORAL_BOAT_ACTION", "xedra:changeling_folk.arvore_summon_floral_boat_action" }, { "EOC_ARVORE_SUMMON_FLORAL_BOAT_CHECK", "xedra:changeling_folk.arvore_summon_floral_boat_check" }, { "EOC_ARVORE_SUN_FOODS_ON_KCAL", "xedra:changeling_folk.arvore_sun_foods_on_kcal" },
            { "EOC_ARVORE_TREE_FORM_IMMOBILE", "xedra:changeling_folk.arvore_tree_form_immobile" }, { "EOC_ARVORE_TREE_REDUCE_THIRST", "xedra:changeling_folk.arvore_tree_reduce_thirst" }, { "EOC_ARVORE_TREE_SINGING", "xedra:changeling_folk.arvore_tree_singing" },
            { "EOC_ARVORE_TREE_SINGING_LEARN_RECIPES", "xedra:changeling_folk.arvore_tree_singing_learn_recipes" }, { "EOC_ARVORE_VERDANT_IMPRISONMENT", "xedra:changeling_folk.arvore_verdant_imprisonment" },
            { "EOC_ARVORE_VERDANT_IMPRISONMENT_DELETE_NPC_ITEMS", "xedra:changeling_folk.arvore_verdant_imprisonment_delete_npc_items" }, { "EOC_ARVORE_VERDANT_IMPRISONMENT_SUCCESS", "xedra:changeling_folk.arvore_verdant_imprisonment_success" },
            { "EOC_ARVORE_WALK_WILDS_TELEPORT_ACTION", "xedra:changeling_folk.arvore_walk_wilds_teleport_action" }, { "EOC_ARVORE_WALK_WILDS_TELEPORT_CHECK", "xedra:changeling_folk.arvore_walk_wilds_teleport_check" }, { "EOC_ATTEMPT_HORSE_FAMILIAR", "xedra:changeling_folk.attempt_horse_familiar" },
            { "EOC_ATTEMPT_HORSE_FAMILIAR_FAIL_MESSAGE", "xedra:changeling_folk.attempt_horse_familiar_fail_message" }, { "EOC_BLESSED_WEAPON_ATTACKS", "xedra:dreams_inventors.blessed_weapon_attacks" }, { "EOC_BLESSED_WEAPON_ATTACKS_2", "xedra:dreams_inventors.blessed_weapon_attacks_2" },
            { "EOC_BLOODHEAL_activated", "xedra:vampire.bloodheal_activated" }, { "EOC_BLOODTHORNE_DRUID_CREATE_THORN_PRISON", "xedra:vampire.bloodthorne_druid_create_thorn_prison" }, { "EOC_BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD", "xedra:vampire.bloodthorne_druid_heal_from_spilled_blood" },
            { "EOC_BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD_COUNT", "xedra:vampire.bloodthorne_druid_heal_from_spilled_blood_count" }, { "EOC_BLOODTHORNE_DRUID_PROTECT_FROM_VAMPIRISM", "xedra:vampire.bloodthorne_druid_protect_from_vampirism" },
            { "EOC_BLOODTHORNE_DRUID_PURGE_VAMPIRISM", "xedra:vampire.bloodthorne_druid_purge_vampirism" }, { "EOC_BLOODTHORNE_DRUID_PURGE_VAMPIRISM_IN_OTHER", "xedra:vampire.bloodthorne_druid_purge_vampirism_in_other" },
            { "EOC_BLOODTHORNE_DRUID_REGAIN_BLOOD", "xedra:vampire.bloodthorne_druid_regain_blood" }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING", "xedra:vampire.bloodthorne_druid_stop_bleeding" }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_1", "xedra:vampire.bloodthorne_druid_stop_bleeding_case_1" },
            { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_1_ACTIVATE", "xedra:vampire.bloodthorne_druid_stop_bleeding_case_1_activate" }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_2", "xedra:vampire.bloodthorne_druid_stop_bleeding_case_2" },
            { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_2_ACTIVATE", "xedra:vampire.bloodthorne_druid_stop_bleeding_case_2_activate" }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_3", "xedra:vampire.bloodthorne_druid_stop_bleeding_case_3" },
            { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_3_ACTIVATE", "xedra:vampire.bloodthorne_druid_stop_bleeding_case_3_activate" }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CLEANUP", "xedra:vampire.bloodthorne_druid_stop_bleeding_cleanup" },
            { "EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION", "xedra:vampire.bloodthorne_druid_symbiotic_plant_upgrade_formication" }, { "EOC_BLOODTHORNE_DRUID_UPGRADE_GAIN_HEARTWHIP", "xedra:vampire.bloodthorne_druid_upgrade_gain_heartwhip" },
            { "EOC_BLOODTHORNE_DRUID_UPGRADE_GAIN_PROGRESSION", "xedra:vampire.bloodthorne_druid_upgrade_gain_progression" }, { "EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_PERIODIC_BLOOD_DRAIN", "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_periodic_blood_drain" },
            { "EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_WARNING", "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_warning" }, { "EOC_BLOOD_ADDICTION", "xedra:vampire.blood_addiction" }, { "EOC_BLOOD_ADDICTION_SNIPPET_TYPE", "xedra:vampire.blood_addiction_snippet_type" },
            { "EOC_BLOOD_CRAVING_CAUSE", "xedra:vampire.blood_craving_cause" }, { "EOC_BLOOD_CRAVING_START", "xedra:vampire.blood_craving_start" }, { "EOC_BOANN_RETALIATION", "xedra:changeling_folk.boann_retaliation" },
            { "EOC_BOANN_RETALIATION_NON_PLAYER", "xedra:changeling_folk.boann_retaliation_non_player" }, { "EOC_BOANN_RETALIATION_NON_PLAYER_REAL", "xedra:changeling_folk.boann_retaliation_non_player_real" },
            { "EOC_BOANN_RETALIATION_NON_PLAYER_TARGETING", "xedra:changeling_folk.boann_retaliation_non_player_targeting" }, { "EOC_BOANN_RETALIATION_REAL", "xedra:changeling_folk.boann_retaliation_real" }, { "EOC_BOOK_LIES_NIGHTMARES", "xedra:labyrinth_world.book_lies_nightmares" },
            { "EOC_BREAK_VAMPIRE_TRUCE", "xedra:vampire.break_vampire_truce" }, { "EOC_BREAK_VAMPIRE_TRUCE_2", "xedra:vampire.break_vampire_truce_2" }, { "EOC_BROWNIE_GOBLIN_FRUIT", "xedra:changeling_folk.brownie_goblin_fruit" },
            { "EOC_BROWNIE_HOME_TELEPORT_ACTUAL_TELEPORT", "xedra:changeling_folk.brownie_home_teleport_actual_teleport" }, { "EOC_BROWNIE_HOME_TELEPORT_SIGHT_CHECK_MONSTER", "xedra:changeling_folk.brownie_home_teleport_sight_check_monster" },
            { "EOC_BROWNIE_HOME_TELEPORT_SIGHT_CHECK_NPC", "xedra:changeling_folk.brownie_home_teleport_sight_check_npc" }, { "EOC_BROWNIE_INDOOR_BLINK", "xedra:changeling_folk.brownie_indoor_blink" }, { "EOC_BROWNIE_INDOOR_BLINK_SUCCESS", "xedra:changeling_folk.brownie_indoor_blink_success" },
            { "EOC_CALL_DAFFODIL", "xedra:changeling_folk.call_daffodil" }, { "EOC_CALL_NEXT_WEATHER", "xedra:paraclesians.call_next_weather" }, { "EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG", "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog" },
            { "EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG_REMOVE", "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog_remove" }, { "EOC_CHANGELING_AUTUMN_FREEZE_IN_PLACE", "xedra:changeling_courts.changeling_autumn_freeze_in_place" },
            { "EOC_CHANGELING_AUTUMN_FREEZE_IN_PLACE_CANCEL", "xedra:changeling_courts.changeling_autumn_freeze_in_place_cancel" }, { "EOC_CHANGELING_AUTUMN_SCARE_ANIMALS", "xedra:changeling_courts.changeling_autumn_scare_animals" },
            { "EOC_CHANGELING_AUTUMN_TIME_FELLS_MIGHTY_WARRIOR", "xedra:changeling_courts.changeling_autumn_time_fells_mighty_warrior" }, { "EOC_CHANGELING_AUTUMN_TOUCH_OF_FRAILTY", "xedra:changeling_courts.changeling_autumn_touch_of_frailty" },
            { "EOC_CHANGELING_GLOBAL_SET_SEASON_FOR_JMATH", "xedra:changeling_courts.changeling_global_set_season_for_jmath" }, { "EOC_CHANGELING_NOBLE_MOVEMENT_BUFFS", "xedra:changeling_courts.changeling_noble_movement_buffs" },
            { "EOC_CHANGELING_NOBLE_RIGHT_OF_PASSAGE_deactivate_future", "xedra:changeling_courts.changeling_noble_right_of_passage_deactivate_future" }, { "EOC_CHANGELING_NO_CASTING_OTHER_GLAMOURS_CHECKER", "xedra:changeling_courts.changeling_no_casting_other_glamours_checker" },
            { "EOC_CHANGELING_SPRING_HEALING_INCREASE_WHILE_OUTSIDE_APPLY_EFFECT", "xedra:changeling_courts.changeling_spring_healing_increase_while_outside_apply_effect" },
            { "EOC_CHANGELING_SPRING_HEALING_INCREASE_WHILE_OUTSIDE_INITIATE", "xedra:changeling_courts.changeling_spring_healing_increase_while_outside_initiate" }, { "EOC_CHANGELING_SPRING_MINOR_RESTORE_STAMINA_AND_PAIN", "xedra:changeling_courts.changeling_spring_minor_restore_stamina_and_pain" },
            { "EOC_CHANGELING_SPRING_REMOVE_FATIGUE_AND_SLEEP_DEPRIVATION_INITIATE", "xedra:changeling_courts.changeling_spring_remove_fatigue_and_sleep_deprivation_initiate" },
            { "EOC_CHANGELING_SPRING_REMOVE_FATIGUE_AND_SLEEP_DEPRIVATION_INITIATE_REMOVAL", "xedra:changeling_courts.changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal" },
            { "EOC_CHANGELING_SPRING_SUMMON_FLOWER_WARRIORS", "xedra:changeling_courts.changeling_spring_summon_flower_warriors" }, { "EOC_CHANGELING_SPRING_SUMMON_RAIN_SHOWER", "xedra:changeling_courts.changeling_spring_summon_rain_shower" },
            { "EOC_CHANGELING_SUMMER_ABSORB_STRENGTH_INITIATE", "xedra:changeling_courts.changeling_summer_absorb_strength_initiate" }, { "EOC_CHANGELING_SUMMER_COMBAT_PROWESS_POWERFUL_BUFF_END", "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_end" },
            { "EOC_CHANGELING_SUMMER_COMBAT_PROWESS_POWERFUL_BUFF_INITIATE", "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_initiate" }, { "EOC_CHANGELING_SUMMER_CREATE_THUNDERSTORM_END", "xedra:changeling_courts.changeling_summer_create_thunderstorm_end" },
            { "EOC_CHANGELING_SUMMER_CREATE_THUNDERSTORM_INITIATE", "xedra:changeling_courts.changeling_summer_create_thunderstorm_initiate" }, { "EOC_CHANGELING_SUMMER_GAIN_STAY_AWAKE_IN_SUNLIGHT_EFFECT", "xedra:changeling_courts.changeling_summer_gain_stay_awake_in_sunlight_effect" },
            { "EOC_CHANGELING_SUMMER_LIGHT_FIRE_INITIATE", "xedra:changeling_courts.changeling_summer_light_fire_initiate" }, { "EOC_CHANGELING_SUMMER_LIGHT_INITIATE", "xedra:changeling_courts.changeling_summer_light_initiate" },
            { "EOC_CHANGELING_SUMMER_POWERFUL_SUNLIGHT_AURA_EFFECTS", "xedra:changeling_courts.changeling_summer_powerful_sunlight_aura_effects" }, { "EOC_CHANGELING_SUMMER_POWERFUL_SUNLIGHT_INITIATE", "xedra:changeling_courts.changeling_summer_powerful_sunlight_initiate" },
            { "EOC_CHANGELING_SUMMER_PROTECT_FROM_HOT_WEATHER", "xedra:changeling_courts.changeling_summer_protect_from_hot_weather" }, { "EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CHECK_MOVEMENT", "xedra:changeling_courts.changeling_summer_ring_of_flames_check_movement" },
            { "EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CONTINUOUS", "xedra:changeling_courts.changeling_summer_ring_of_flames_continuous" }, { "EOC_CHANGELING_SUMMER_RING_OF_FLAMES_INITIATE", "xedra:changeling_courts.changeling_summer_ring_of_flames_initiate" },
            { "EOC_CHANGELING_SUMMER_RING_OF_FLAMES_KILL_TARGET_MONSTER", "xedra:changeling_courts.changeling_summer_ring_of_flames_kill_target_monster" }, { "EOC_CHANGELING_SUMMER_RING_OF_FLAMES_KILL_TARGET_NPC", "xedra:changeling_courts.changeling_summer_ring_of_flames_kill_target_npc" },
            { "EOC_CHANGELING_SUMMER_RUN_FOR_LONG_PERIODS", "xedra:changeling_courts.changeling_summer_run_for_long_periods" }, { "EOC_CHANGELING_SUMMER_RUN_FOR_LONG_PERIODS_CONTINUANCE", "xedra:changeling_courts.changeling_summer_run_for_long_periods_continuance" },
            { "EOC_CHANGELING_SUMMER_SUN_GLASSES_INITIATE", "xedra:changeling_courts.changeling_summer_sun_glasses_initiate" }, { "EOC_CHANGELING_SUMMER_SUN_GLASSES_REMOVER", "xedra:changeling_courts.changeling_summer_sun_glasses_remover" },
            { "EOC_CHANGELING_WINTER_FEIGN_DEATH", "xedra:changeling_courts.changeling_winter_feign_death" }, { "EOC_CHANGELING_WINTER_FEIGN_DEATH_LIMITER_ON_LOSS", "xedra:changeling_courts.changeling_winter_feign_death_limiter_on_loss" },
            { "EOC_CHANGELING_WINTER_FEIGN_DEATH_LOST_ON_ACTIVITY", "xedra:changeling_courts.changeling_winter_feign_death_lost_on_activity" }, { "EOC_CHANGELING_WINTER_FREEZE_TARGET_IN_PLACE", "xedra:changeling_courts.changeling_winter_freeze_target_in_place" },
            { "EOC_CHANGELING_WINTER_HAIL_ATTACK", "xedra:changeling_courts.changeling_winter_hail_attack" }, { "EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE", "xedra:changeling_courts.changeling_winter_neutralize_morale" },
            { "EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE_CONTINUANCE", "xedra:changeling_courts.changeling_winter_neutralize_morale_continuance" }, { "EOC_CHANGELING_WINTER_PURE_AREA_DARKNESS", "xedra:changeling_courts.changeling_winter_pure_area_darkness" },
            { "EOC_CHANGELING_WINTER_STOP_BLEEDING", "xedra:changeling_courts.changeling_winter_stop_bleeding" }, { "EOC_CHECKING_THE_BLACK_HORSE", "xedra:changeling_folk.checking_the_black_horse" }, { "EOC_CHECK_GAMESTART_CHRONOMANCER", "xedra:chronomancer.check_gamestart_chronomancer" },
            { "EOC_CHECK_TO_SUMMON_REVENANT", "xedra:lilin_werewolf.check_to_summon_revenant" }, { "EOC_CHECK_TO_SUMMON_REVENANT_MOON_DARK_OUTSIDE", "xedra:lilin_werewolf.check_to_summon_revenant_moon_dark_outside" }, { "EOC_COMMUNE_NIGHT_MAP", "xedra:vampire.commune_night_map" },
            { "EOC_COMMUNE_WITH_NATURE", "xedra:paraclesians.commune_with_nature" }, { "EOC_COMPLETED_ROLL_REMAINDER_ELEMENTAL_RECIPE", "xedra:paraclesians.completed_roll_remainder_elemental_recipe" },
            { "EOC_CONDITIONS_LILIN_DINOMOD_RUACH_DRAIN", "xedra:lilin_werewolf.conditions_lilin_dinomod_ruach_drain", "xedra:lilin_werewolf.conditions_lilin_dinomod_ruach_drain" },
            { "EOC_CONDITIONS_LILIN_FANTASY_SPECIES_RUACH_DRAIN", "xedra:lilin_werewolf.conditions_lilin_fantasy_species_ruach_drain", "xedra:lilin_werewolf.conditions_lilin_fantasy_species_ruach_drain" },
            { "EOC_CONDITION_BANNED_DREAM_MAGIC_TRAITS", "xedra:dreams_inventors.banned_dream_magic_traits", "xedra:dreams_inventors.banned_dream_magic_traits" }, { "EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST", "xedra:paraclesians.check_arvore_in_the_forest", "xedra:paraclesians.check_arvore_in_the_forest" },
            { "EOC_CONDITION_CHECK_ARVORE_IN_THE_WILD", "xedra:paraclesians.check_arvore_in_the_wild", "xedra:paraclesians.check_arvore_in_the_wild" }, { "EOC_CONDITION_CHECK_ARVORE_IS_IN_FOREST_ON_OMT_ENTER", "xedra:paraclesians.check_arvore_is_in_forest_on_omt_enter" },
            { "EOC_CONDITION_CHECK_ARVORE_IS_IN_FOREST_ON_OMT_ENTER_2", "xedra:paraclesians.check_arvore_is_in_forest_on_omt_enter_2" }, { "EOC_CONDITION_CHECK_ARVORE_ON_NATURAL_TERRAIN", "xedra:paraclesians.check_arvore_on_natural_terrain", "xedra:paraclesians.check_arvore_on_natural_terrain" },
            { "EOC_CONDITION_CHECK_HOMULLUS_IN_CIVILIZATION_ON_OMT_ENTER", "xedra:conditions.check_homullus_in_civilization_on_omt_enter" }, { "EOC_CONDITION_CHECK_HOMULLUS_IN_CIVILIZATION_ON_OMT_ENTER_2", "xedra:conditions.check_homullus_in_civilization_on_omt_enter_2" },
            { "EOC_CONDITION_CHECK_HOMULLUS_NEAR_FACTION_ON_OMT_ENTER", "xedra:conditions.check_homullus_near_faction_on_omt_enter" }, { "EOC_CONDITION_CHECK_IERDE_ON_NATURAL_EARTH_OR_UNDERGROUND", "xedra:conditions.check_ierde_on_natural_earth_or_underground" },
            { "EOC_CONDITION_CHECK_LILIN_IN_CITY_ON_OMT_ENTER", "xedra:lilin_werewolf.check_lilin_in_city_on_omt_enter" }, { "EOC_CONDITION_CHECK_UNDINE_IN_WATER", "xedra:paraclesians.check_undine_in_water", "xedra:paraclesians.check_undine_in_water" },
            { "EOC_CONDITION_CHECK_UNDINE_NEAR_WATER_ON_OMT_ENTER", "xedra:paraclesians.check_undine_near_water_on_omt_enter" }, { "EOC_CONDITION_CHECK_UNDINE_NEAR_WATER_ON_OMT_ENTER_2", "xedra:paraclesians.check_undine_near_water_on_omt_enter_2" },
            { "EOC_CONDITION_HOMULLUS_NEAR_FACTION", "xedra:paraclesians.homullus_near_faction", "xedra:paraclesians.homullus_near_faction" }, { "EOC_CONDITION_SKY_ISLAND_ON_THE_ISLAND", "xedra:conditions.sky_island_on_the_island" },
            { "EOC_CONDITION_UNDINE_CLOSE_TO_OR_IN_WATER", "xedra:paraclesians.undine_close_to_or_in_water", "xedra:paraclesians.undine_close_to_or_in_water" }, { "EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES", "xedra:conditions.sunrise_morale_overrides", "xedra:conditions.sunrise_morale_overrides" },
            { "EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES", "xedra:conditions.sunset_morale_overrides", "xedra:conditions.sunset_morale_overrides" }, { "EOC_CONDITION_XE_VAMPIRE_AVOID_BURNING_IN_SUNLIGHT", "xedra:vampire.avoid_burning_in_sunlight" },
            { "EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", "xedra:fae.is_fair_folk", "xedra:fae.is_fair_folk" }, { "EOC_CQC_ATTACK", "xedra:items.cqc_attack" }, { "EOC_DEVIL_TAIL_CONTINUE", "xedra:labyrinth_world.devil_tail_continue" }, { "EOC_DEVIL_TAIL_INITIATE", "xedra:labyrinth_world.devil_tail_initiate" },
            { "EOC_DHAMPIR_BLEED_STOLEN_BLOOD", "xedra:vampire.dhampir_bleed_stolen_blood" }, { "EOC_DHAMPIR_CHECK_FOR_POWER_UPGRADES", "xedra:vampire.dhampir_check_for_power_upgrades" }, { "EOC_DHAMPIR_GAIN_NEW_POWER", "xedra:vampire.dhampir_gain_new_power" },
            { "EOC_DHAMPIR_GAIN_NEW_POWER_MESSAGE", "xedra:vampire.dhampir_gain_new_power_message" }, { "EOC_DHAMPIR_GAIN_NEW_POWER_RESET_VALUE", "xedra:vampire.dhampir_gain_new_power_reset_value" }, { "EOC_DHAMPIR_GAIN_NEW_WEAKNESS_MESSAGE", "xedra:vampire.dhampir_gain_new_weakness_message" },
            { "EOC_DHAMPIR_GAIN_WEAKNESSES", "xedra:vampire.dhampir_gain_weaknesses" }, { "EOC_DHAMPIR_GAIN_WEAKNESSES_TIER_2", "xedra:vampire.dhampir_gain_weaknesses_tier_2" }, { "EOC_DHAMPIR_GAIN_WEAKNESSES_TIER_3", "xedra:vampire.dhampir_gain_weaknesses_tier_3" },
            { "EOC_DHAMPIR_UPDATE_BLOOD_SPENT_AMOUNTS", "xedra:vampire.dhampir_update_blood_spent_amounts" }, { "EOC_DHAMPIR_WEAKNESS_BLOODLUST_CHECKS", "xedra:vampire.dhampir_weakness_bloodlust_checks" }, { "EOC_DREAMER_ARTIFACT_FAIL_MESSAGE", "xedra:dreams_inventors.dreamer_artifact_fail_message" },
            { "EOC_DREAMER_ARTIFACT_SPAWN", "xedra:dreams_inventors.dreamer_artifact_spawn" }, { "EOC_DREAMS_AND_NIGHTMARES", "xedra:dreams_inventors.dreams_and_nightmares" }, { "EOC_DREAMS_DEDUCTION_SKILL_EXP", "xedra:dreams_inventors.dreams_deduction_skill_exp" },
            { "EOC_DREAMS_OR_NIGHTMARES_EDGE_CASES", "xedra:dreams_inventors.dreams_or_nightmares_edge_cases" }, { "EOC_DREAMS_OR_NIGHTMARES_GRACKEN_AND_FAE", "xedra:changeling_folk.dreams_or_nightmares_gracken_and_fae" },
            { "EOC_DREAMS_OR_NIGHTMARES_MANA", "xedra:dreams_inventors.dreams_or_nightmares_mana" }, { "EOC_DREAMS_OR_NIGHTMARES_MANA?", "xedra:dreams_inventors.dreams_or_nightmares_mana_2" }, { "EOC_DREAMS_OR_NIGHTMARES_NO_MANA", "xedra:dreams_inventors.dreams_or_nightmares_no_mana" },
            { "EOC_DREAMS_OR_NIGHTMARES_VAMPS_AND_LILIN", "xedra:lilin_werewolf.dreams_or_nightmares_vamps_and_lilin" }, { "EOC_EATER_CHECK", "xedra:dreams_inventors.eater_check" }, { "EOC_EATER_DROSS_FUN_1", "xedra:dreams_inventors.eater_dross_fun_1" },
            { "EOC_EATER_DROSS_FUN_2", "xedra:dreams_inventors.eater_dross_fun_2" }, { "EOC_EATER_DROSS_FUN_3", "xedra:dreams_inventors.eater_dross_fun_3" }, { "EOC_ETHEREAL_WINGS_CONTINUE", "xedra:labyrinth_world.ethereal_wings_continue" },
            { "EOC_ETHEREAL_WINGS_INITIATE", "xedra:labyrinth_world.ethereal_wings_initiate" }, { "EOC_FAEWILD_ADDICTION", "xedra:changeling_folk.faewild_addiction" }, { "EOC_FAEWILD_ADDICTION_SNIPPET_TYPE", "xedra:changeling_folk.faewild_addiction_snippet_type" },
            { "EOC_FAEWILD_ENNUI", "xedra:changeling_folk.faewild_ennui" }, { "EOC_FAE_GRAMARYE_SKILL_EXP", "xedra:changeling_folk.fae_gramarye_skill_exp" }, { "EOC_FEEDING_THE_BLACK_HORSE", "xedra:changeling_folk.feeding_the_black_horse" },
            { "EOC_FEED_HORSE_FAMILIAR", "xedra:changeling_folk.feed_horse_familiar" }, { "EOC_FEED_HORSE_FAMILIAR_FAIL_MESSAGE", "xedra:changeling_folk.feed_horse_familiar_fail_message" }, { "EOC_FERAL_VAMPIRE_DRINK_GAIN_RANDOM_BUFF", "xedra:vampire.feral_vampire_drink_gain_random_buff" },
            { "EOC_FERAL_VAMPIRE_GAIN_RANDOM_BUFF", "xedra:vampire.feral_vampire_gain_random_buff" }, { "EOC_FULL_MORALE_NEUTRALIZATION", "xedra:changeling_courts.full_morale_neutralization" }, { "EOC_GAIN_COMMUNE_OAKS", "xedra:changeling_folk.gain_commune_oaks" },
            { "EOC_GEAR_INVENTOR_ITEMS", "xedra:dreams_inventors.gear_inventor_items" }, { "EOC_GENERATE_ACCELERATED_TIME_CONTINUE", "xedra:dreams_inventors.generate_accelerated_time_continue" }, { "EOC_GENERATE_ACCELERATED_TIME_INITIATE", "xedra:dreams_inventors.generate_accelerated_time_initiate" },
            { "EOC_GIVE_NIGHTMARES", "xedra:hedge_magic.give_nightmares" }, { "EOC_GRACKEN_CONVERT_RADS_TO_CALORIES", "xedra:conditions.gracken_convert_rads_to_calories" }, { "EOC_GROWING_WOOD_BRANCHES", "xedra:changeling_folk.growing_wood_branches", "xedra:changeling_folk.growing_wood_branches.can" },
            { "EOC_GROWING_WOOD_DOORS", "xedra:changeling_folk.growing_wood_doors", "xedra:changeling_folk.growing_wood_doors.can" }, { "EOC_GROWING_WOOD_FLOORS", "xedra:changeling_folk.growing_wood_floors", "xedra:changeling_folk.growing_wood_floors.can" },
            { "EOC_GROWING_WOOD_WALLS", "xedra:changeling_folk.growing_wood_walls", "xedra:changeling_folk.growing_wood_walls.can" }, { "EOC_GROWING_WOOD_WALLS_SELECTOR", "xedra:changeling_folk.growing_wood_walls_selector" }, { "EOC_GROWING_WOOD_WALLS_WALL", "xedra:changeling_folk.growing_wood_walls_wall" },
            { "EOC_HEDGE_ACTIVITY_LEVEL_BREAKS_INCREASE_HEALING_RATE", "xedra:hedge_magic.hedge_activity_level_breaks_increase_healing_rate" }, { "EOC_HEDGE_ACTIVITY_TYPE_BREAKS_INCREASE_HEALING_RATE", "xedra:hedge_magic.hedge_activity_type_breaks_increase_healing_rate" },
            { "EOC_HEDGE_ASTRAL_PROJECTION", "xedra:hedge_magic.hedge_astral_projection" }, { "EOC_HEDGE_ASTRAL_PROJECTION_DEACTIVATE", "xedra:hedge_magic.hedge_astral_projection_deactivate" },
            { "EOC_HEDGE_ASTRAL_PROJECTION_DEACTIVATE_REMOVE_BODY", "xedra:hedge_magic.hedge_astral_projection_deactivate_remove_body" }, { "EOC_HEDGE_ASTRAL_PROJECTION_TOO_MUCH_WEARINESS_ENDS", "xedra:hedge_magic.hedge_astral_projection_too_much_weariness_ends" },
            { "EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_APPLICATION", "xedra:hedge_magic.hedge_astral_projection_weariness_application" }, { "EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_ON_MOVE", "xedra:hedge_magic.hedge_astral_projection_weariness_on_move" },
            { "EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_RECURRING", "xedra:hedge_magic.hedge_astral_projection_weariness_recurring" }, { "EOC_HEDGE_BLESSED_WEAPON_LOSE_CHARM", "xedra:hedge_magic.hedge_blessed_weapon_lose_charm" }, { "EOC_HEDGE_BLESS_STEEL_WEAPON", "xedra:hedge_magic.hedge_bless_steel_weapon" },
            { "EOC_HEDGE_BLESS_STEEL_WEAPON_ATTACKS_CHECK_DAMAGE", "xedra:hedge_magic.hedge_bless_steel_weapon_attacks_check_damage" }, { "EOC_HEDGE_BLESS_STEEL_WEAPON_EFFECT", "xedra:hedge_magic.hedge_bless_steel_weapon_effect" },
            { "EOC_HEDGE_CHICKEN_SACRIFICE_MAKE_RAIN", "xedra:hedge_magic.hedge_chicken_sacrifice_make_rain" }, { "EOC_HEDGE_CHICKEN_SACRIFICE_MAKE_RAIN_CASTER", "xedra:hedge_magic.hedge_chicken_sacrifice_make_rain_caster" }, { "EOC_HEDGE_CLAIRVOYANCE_CONE", "xedra:hedge_magic.hedge_clairvoyance_cone" },
            { "EOC_HEDGE_HIDE_IN_FOREST", "xedra:hedge_magic.hedge_hide_in_forest" }, { "EOC_HEDGE_LIGHT_FIRE", "xedra:hedge_magic.hedge_light_fire" }, { "EOC_HEDGE_LIGHT_FIRE_ACTIVATE", "xedra:hedge_magic.hedge_light_fire_activate" },
            { "EOC_HEDGE_MAGIC_LOSE_EFFECTS_ON_SLEEP", "xedra:hedge_magic.lose_effects_on_sleep" }, { "EOC_HEDGE_MAGIC_MELEE_CHARACTER_CANCEL", "xedra:hedge_magic.melee_character_cancel" },
            { "EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS", "xedra:hedge_magic.melee_eoc_conditions", "xedra:hedge_magic.melee_eoc_conditions" }, { "EOC_HEDGE_MAGIC_MELEE_MONSTER_CANCEL", "xedra:hedge_magic.melee_monster_cancel" }, { "EOC_HEDGE_MAGIC_MOVEMENT_CANCEL", "xedra:hedge_magic.movement_cancel" },
            { "EOC_HEDGE_MAGIC_RANGED_CHARACTER_CANCEL", "xedra:hedge_magic.ranged_character_cancel" }, { "EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS", "xedra:hedge_magic.ranged_eoc_conditions", "xedra:hedge_magic.ranged_eoc_conditions" },
            { "EOC_HEDGE_MAGIC_RANGED_MONSTER_CANCEL", "xedra:hedge_magic.ranged_monster_cancel" }, { "EOC_HEDGE_MAGIC_REMOVE_ATTACK_EFFECTS", "xedra:hedge_magic.remove_attack_effects" }, { "EOC_HEDGE_MAGIC_REMOVE_MOVEMENT_EFFECTS", "xedra:hedge_magic.remove_movement_effects" },
            { "EOC_HEDGE_MAKE_PLANTS_GROW", "xedra:hedge_magic.hedge_make_plants_grow" }, { "EOC_HEDGE_MAKE_PLANTS_GROW_2", "xedra:hedge_magic.hedge_make_plants_grow_2" }, { "EOC_HEDGE_PREVENT_WILD_ANIMAL_ATTACKS", "xedra:hedge_magic.hedge_prevent_wild_animal_attacks" },
            { "EOC_HEDGE_PREVENT_WILD_ANIMAL_ATTACKS_EXPLOIT_PREVENTER", "xedra:hedge_magic.hedge_prevent_wild_animal_attacks_exploit_preventer" }, { "EOC_HEDGE_PROTECT_THE_MIND_FROM_PSYCHIC_ASSAULT", "xedra:hedge_magic.hedge_protect_the_mind_from_psychic_assault" },
            { "EOC_HEDGE_SCARE_SHABRIRI", "xedra:hedge_magic.hedge_scare_shabriri" }, { "EOC_HEDGE_STUNNING_SPELL", "xedra:hedge_magic.hedge_stunning_spell" }, { "EOC_HEDGE_TURN_INTO_BEAR_REMOVE_ITEM", "xedra:hedge_magic.hedge_turn_into_bear_remove_item" },
            { "EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS", "xedra:hedge_magic.hedge_turn_into_bear_side_effects" }, { "EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS_CURE_FAST", "xedra:hedge_magic.hedge_turn_into_bear_side_effects_cure_fast" },
            { "EOC_HEDGE_TURN_INTO_BEAR_SPAWN_ITEM", "xedra:hedge_magic.hedge_turn_into_bear_spawn_item" }, { "EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM", "xedra:hedge_magic.hedge_turn_into_bear_unwear_item" },
            { "EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP", "xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup" }, { "EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP_2", "xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup_2" },
            { "EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM", "xedra:hedge_magic.hedge_turn_into_bear_wear_item" }, { "EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM_INTANGIBLE", "xedra:hedge_magic.hedge_turn_into_bear_wear_item_intangible" },
            { "EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM_REMOVABLE", "xedra:hedge_magic.hedge_turn_into_bear_wear_item_removable" }, { "EOC_HEDGE_WALK_ON_WATER", "xedra:hedge_magic.hedge_walk_on_water" }, { "EOC_HEDGE_WALK_ON_WATER_CONTINUANCE", "xedra:hedge_magic.hedge_walk_on_water_continuance" },
            { "EOC_HEDGE_WALK_ON_WATER_CONTINUANCE_2", "xedra:hedge_magic.hedge_walk_on_water_continuance_2" }, { "EOC_HEDGE_WALK_ON_WATER_RUNNING_CANCEL", "xedra:hedge_magic.hedge_walk_on_water_running_cancel" },
            { "EOC_HEDGE_WEARING_RAZIEL_PROTECTIVE_AMULET", "xedra:hedge_magic.hedge_wearing_raziel_protective_amulet" }, { "EOC_HOLY_BURN_CHECK", "xedra:conditions.holy_burn_check" }, { "EOC_HOLY_BURN_CHECK_2", "xedra:conditions.holy_burn_check_2" },
            { "EOC_HOLY_BURN_CHECK_REMOVE", "xedra:conditions.holy_burn_check_remove" }, { "EOC_HOMULLUS_ALL_ROADS_ATTUNEMENT_CHECK", "xedra:paraclesians.homullus_all_roads_attunement_check" }, { "EOC_HOMULLUS_ALL_ROADS_TRANSLOCATE_CHECK", "xedra:paraclesians.homullus_all_roads_translocate_check" },
            { "EOC_HOMULLUS_CUT_OFF_FURTHER_HOMULLUS_MUTATIONS_2", "xedra:paraclesians.homullus_cut_off_further_homullus_mutations_2" }, { "EOC_HOMULLUS_DEATH_DOOR_KILL_TARGET", "xedra:paraclesians.homullus_death_door_kill_target" },
            { "EOC_HOMULLUS_DEATH_DOOR_REBIRTH", "xedra:paraclesians.homullus_death_door_rebirth" }, { "EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_LOSE", "xedra:paraclesians.homullus_doll_form_anger_relations_lose" },
            { "EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_REGAIN", "xedra:paraclesians.homullus_doll_form_anger_relations_regain" }, { "EOC_HOMULLUS_DOLL_FORM_MOVEMENT_BREAK_CHECKER", "xedra:paraclesians.homullus_doll_form_movement_break_checker" },
            { "EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER", "xedra:paraclesians.homullus_doll_form_movement_counter_zero_checker" }, { "EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER_2", "xedra:paraclesians.homullus_doll_form_movement_counter_zero_checker_2" },
            { "EOC_HOMULLUS_DOLL_FORM_MOVEMENT_INCREASING", "xedra:paraclesians.homullus_doll_form_movement_increasing" }, { "EOC_HOMULLUS_DOLL_FORM_MOVEMENT_RESETTER", "xedra:paraclesians.homullus_doll_form_movement_resetter" },
            { "EOC_HOMULLUS_DOLL_FORM_MOVEMENT_SET_TO_ZERO", "xedra:paraclesians.homullus_doll_form_movement_set_to_zero" }, { "EOC_HOMULLUS_DREAMWALKER_GAIN_DREAMDROSS", "xedra:paraclesians.homullus_dreamwalker_gain_dreamdross" },
            { "EOC_HOMULLUS_GAIN_BIONIC_POWER_IN_CITIES", "xedra:paraclesians.homullus_gain_bionic_power_in_cities" }, { "EOC_HOMULLUS_GOBLIN_FRUIT", "xedra:paraclesians.homullus_goblin_fruit" }, { "EOC_HOMULLUS_INVISIBLE_TO_HUMANS", "xedra:paraclesians.homullus_invisible_to_humans" },
            { "EOC_HOMULLUS_IN_CIVILIZATION_CHECKER_CONDITION", "xedra:conditions.homullus_in_civilization_checker_condition", "xedra:conditions.homullus_in_civilization_checker_condition" }, { "EOC_HOMULLUS_RANGED_CHARACTER_CANCEL_MIEN", "xedra:paraclesians.homullus_ranged_character_cancel_mien" },
            { "EOC_HOMULLUS_RUNNING_GIVE_STAMINA", "xedra:paraclesians.homullus_running_give_stamina" }, { "EOC_HOMULLUS_SELF_DECEPTION", "xedra:paraclesians.homullus_self_deception" }, { "EOC_HUNTER_DOCTOR_GIVE_CURE", "xedra:conditions.hunter_doctor_give_cure" },
            { "EOC_HYPNOTIC_GAZE_activated", "xedra:vampire.hypnotic_gaze_activated" }, { "EOC_HYPNOTIC_GAZE_activated_2", "xedra:vampire.hypnotic_gaze_activated_2" }, { "EOC_IERDE_BODY_OF_ADAMANT_LIMB_HEALER", "xedra:paraclesians.ierde_body_of_adamant_limb_healer" },
            { "EOC_IERDE_DETECT_NEARBY_MONSTERS_CHECK", "xedra:paraclesians.ierde_detect_nearby_monsters_check" }, { "EOC_IERDE_EARTHEN_SHIELD_REDUCER", "xedra:paraclesians.ierde_earthen_shield_reducer" }, { "EOC_IERDE_EARTHEN_SHIELD_SPELL", "xedra:paraclesians.ierde_earthen_shield_spell" },
            { "EOC_IERDE_ENTRAP_TARGET_IN_STONE", "xedra:paraclesians.ierde_entrap_target_in_stone" }, { "EOC_IERDE_GOBLIN_FRUIT", "xedra:paraclesians.ierde_goblin_fruit" }, { "EOC_IERDE_IRON_ARMOR_SPELL", "xedra:paraclesians.ierde_iron_armor_spell" },
            { "EOC_IERDE_NO_SLEEP_MEDITATE", "xedra:paraclesians.ierde_no_sleep_meditate" }, { "EOC_IERDE_REVEAL_MAP", "xedra:paraclesians.ierde_reveal_map" }, { "EOC_IERDE_REVEAL_MAP_ITEM_01", "xedra:paraclesians.ierde_reveal_map_item_01" },
            { "EOC_IERDE_REVEAL_MAP_ITEM_01_ACTIVATE", "xedra:paraclesians.ierde_reveal_map_item_01_activate" }, { "EOC_IERDE_REVEAL_MAP_ITEM_02", "xedra:paraclesians.ierde_reveal_map_item_02" }, { "EOC_IERDE_REVEAL_MAP_ITEM_02_ACTIVATE", "xedra:paraclesians.ierde_reveal_map_item_02_activate" },
            { "EOC_IERDE_REVEAL_MAP_ITEM_03", "xedra:paraclesians.ierde_reveal_map_item_03" }, { "EOC_IERDE_REVEAL_MAP_ITEM_03_ACTIVATE", "xedra:paraclesians.ierde_reveal_map_item_03_activate" }, { "EOC_IERDE_REVEAL_MAP_ITEM_04", "xedra:paraclesians.ierde_reveal_map_item_04" },
            { "EOC_IERDE_REVEAL_MAP_ITEM_04_ACTIVATE", "xedra:paraclesians.ierde_reveal_map_item_04_activate" }, { "EOC_IERDE_REVEAL_MAP_ITEM_05", "xedra:paraclesians.ierde_reveal_map_item_05" }, { "EOC_IERDE_REVEAL_MAP_ITEM_05_ACTIVATE", "xedra:paraclesians.ierde_reveal_map_item_05_activate" },
            { "EOC_IERDE_REVEAL_MAP_ITEM_06", "xedra:paraclesians.ierde_reveal_map_item_06" }, { "EOC_IERDE_REVEAL_MAP_ITEM_06_ACTIVATE", "xedra:paraclesians.ierde_reveal_map_item_06_activate" }, { "EOC_IERDE_SLEEP_IN_EARTH_REMOVER", "xedra:paraclesians.ierde_sleep_in_earth_remover" },
            { "EOC_IERDE_TUNNEL_ATTUNEMENT_CHECK", "xedra:paraclesians.ierde_tunnel_attunement_check" }, { "EOC_IERDE_TUNNEL_TRANSLOCATE_CHECK", "xedra:paraclesians.ierde_tunnel_translocate_check" }, { "EOC_INVENTOR_CBM_DEGRADATION", "xedra:dreams_inventors.inventor_cbm_degradation" },
            { "EOC_INVENTOR_CBM_DEGRADATION_BREAKDOWN", "xedra:dreams_inventors.inventor_cbm_degradation_breakdown" }, { "EOC_INVENTOR_CRAFTED_DEGRADATION", "xedra:dreams_inventors.inventor_crafted_degradation" }, { "EOC_INVENTOR_CRAFTED_GEAR", "xedra:dreams_inventors.inventor_crafted_gear" },
            { "EOC_INVENTOR_SLEEP_GAMING", "xedra:dreams_inventors.inventor_sleep_gaming" }, { "EOC_ITEM_HEDGE_WITCHLIGHT_DISMISS", "xedra:hedge_magic.item_hedge_witchlight_dismiss" }, { "EOC_ITEM_HEDGE_WITCHLIGHT_DISMISS_ACTUAL", "xedra:hedge_magic.item_hedge_witchlight_dismiss_actual" },
            { "EOC_KARMA_ARMS_CONTINUE", "xedra:labyrinth_world.karma_arms_continue" }, { "EOC_KARMA_ARMS_INITIATE", "xedra:labyrinth_world.karma_arms_initiate" }, { "EOC_LILIN_AOE_DAZE", "xedra:lilin_werewolf.lilin_aoe_daze" }, { "EOC_LILIN_AOE_LINE_DISEASE", "xedra:lilin_werewolf.lilin_aoe_line_disease" },
            { "EOC_LILIN_AVOID_SLEEP", "xedra:lilin_werewolf.lilin_avoid_sleep" }, { "EOC_LILIN_BLINDING_TARGET", "xedra:lilin_werewolf.lilin_blinding_target" }, { "EOC_LILIN_CHANGE_WEATHER_DENSE_FOG", "xedra:lilin_werewolf.lilin_change_weather_dense_fog" },
            { "EOC_LILIN_CHANGE_WEATHER_DENSE_FOG_REMOVE", "xedra:lilin_werewolf.lilin_change_weather_dense_fog_remove" }, { "EOC_LILIN_DISEASE_ENHANCEMENT_DAMAGE", "xedra:lilin_werewolf.lilin_disease_enhancement_damage" },
            { "EOC_LILIN_DISEASE_MELEE_STRIKES_CHARACTER_ATTACK", "xedra:lilin_werewolf.lilin_disease_melee_strikes_character_attack" }, { "EOC_LILIN_DISEASE_MELEE_STRIKES_MONSTER_ATTACK", "xedra:lilin_werewolf.lilin_disease_melee_strikes_monster_attack" },
            { "EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE", "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance" }, { "EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK", "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance_fallback" },
            { "EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK_2", "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance_fallback_2" },
            { "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_DEXTERITY", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_dexterity", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_dexterity.can" },
            { "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_INITIAL", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_initial" },
            { "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_PERCEPTION", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_perception", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_perception.can" },
            { "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_STRENGTH", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_strength", "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_strength.can" },
            { "EOC_LILIN_GAIN_POWERS_AT_NIGHT_ACTIVE", "xedra:lilin_werewolf.lilin_gain_powers_at_night_active" }, { "EOC_LILIN_GAIN_POWERS_AT_NIGHT_SETUP", "xedra:lilin_werewolf.lilin_gain_powers_at_night_setup" }, { "EOC_LILIN_INCREMENTAL_SPEED_BOOST", "xedra:lilin_werewolf.lilin_incremental_speed_boost" },
            { "EOC_LILIN_INCREMENTAL_SPEED_BOOST_SETUP", "xedra:lilin_werewolf.lilin_incremental_speed_boost_setup" }, { "EOC_LILIN_INCREMENTAL_SPEED_BOOST_TRIGGER", "xedra:lilin_werewolf.lilin_incremental_speed_boost_trigger" }, { "EOC_LILIN_INSTANT_HEAL", "xedra:lilin_werewolf.lilin_instant_heal" },
            { "EOC_LILIN_MESMERISM_REMOVAL_CHARACTER", "xedra:lilin_werewolf.lilin_mesmerism_removal_character" }, { "EOC_LILIN_MESMERISM_REMOVAL_MONSTER", "xedra:lilin_werewolf.lilin_mesmerism_removal_monster" }, { "EOC_LILIN_MESMERIZE_TARGET", "xedra:lilin_werewolf.lilin_mesmerize_target" },
            { "EOC_LILIN_MESMERIZE_TARGET_2", "xedra:lilin_werewolf.lilin_mesmerize_target_2" }, { "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE", "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague" },
            { "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_ENHANCEMENT_DAMAGE", "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_disease_enhancement_damage" },
            { "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_MELEE_STRIKES", "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_disease_melee_strikes" }, { "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_NPC", "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_npc" },
            { "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_STEALTH_MODIFIER_IN_DARKNESS", "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_stealth_modifier_in_darkness" }, { "EOC_LILIN_PREVENT_DEATH_DAMAGE_TRACKER", "xedra:lilin_werewolf.lilin_prevent_death_damage_tracker" },
            { "EOC_LILIN_PREVENT_DEATH_INITIATE", "xedra:lilin_werewolf.lilin_prevent_death_initiate" }, { "EOC_LILIN_PREVENT_DEATH_PROCESSING", "xedra:lilin_werewolf.lilin_prevent_death_processing" }, { "EOC_LILIN_RUACH_DRAIN", "xedra:lilin_werewolf.lilin_ruach_drain" },
            { "EOC_LILIN_RUACH_DRAIN_DIALOGUE", "xedra:lilin_werewolf.lilin_ruach_drain_dialogue" }, { "EOC_LILIN_RUACH_DRAIN_REAL", "xedra:lilin_werewolf.lilin_ruach_drain_real" }, { "EOC_LILIN_RUACH_DRAIN_SELF", "xedra:lilin_werewolf.lilin_ruach_drain_self" },
            { "EOC_LILIN_RUACH_DRAIN_SELF_2", "xedra:lilin_werewolf.lilin_ruach_drain_self_2" }, { "EOC_LILIN_RUACH_DRAIN_SIDE_EFFECTS", "xedra:lilin_werewolf.lilin_ruach_drain_side_effects" }, { "EOC_LILIN_RUACH_DRAIN_SIDE_EFFECTS_DIALOGUE", "xedra:lilin_werewolf.lilin_ruach_drain_side_effects_dialogue" },
            { "EOC_LILIN_RUACH_DRAIN_SIDE_GAIN_SUSTENANCE", "xedra:lilin_werewolf.lilin_ruach_drain_side_gain_sustenance" }, { "EOC_LILIN_RUACH_UI_UPDATER", "xedra:lilin_werewolf.lilin_ruach_ui_updater" },
            { "EOC_LILIN_SPEED_BOOST_UNCANNY_DODGE_OFF", "xedra:lilin_werewolf.lilin_speed_boost_uncanny_dodge_off" }, { "EOC_LILIN_SPEED_BOOST_UNCANNY_DODGE_ON", "xedra:lilin_werewolf.lilin_speed_boost_uncanny_dodge_on" },
            { "EOC_LILIN_UPDATE_MAX_RUACH_LEVELS", "xedra:lilin_werewolf.lilin_update_max_ruach_levels" }, { "EOC_LOSE_COMMUNE_OAKS", "xedra:changeling_folk.lose_commune_oaks" }, { "EOC_LUCID_DREAM_END", "xedra:dreams_inventors.lucid_dream_end" },
            { "EOC_LUCID_DREAM_FORCE_END", "xedra:dreams_inventors.lucid_dream_force_end" }, { "EOC_LUCID_DREAM_FORCE_START", "xedra:dreams_inventors.lucid_dream_force_start" }, { "EOC_LUCID_DREAM_START", "xedra:dreams_inventors.lucid_dream_start" },
            { "EOC_LUCID_DREAM_SWITCH", "xedra:hedge_magic.lucid_dream_switch" }, { "EOC_LUCID_REBIRTH", "xedra:dreams_inventors.lucid_rebirth" }, { "EOC_MELEE_CHARACTER_CANCEL_TOGGLES", "xedra:paraclesians.melee_character_cancel_toggles" },
            { "EOC_MELEE_MONSTER_CANCEL_TOGGLES", "xedra:paraclesians.melee_monster_cancel_toggles" }, { "EOC_MENTOR_VANISH", "xedra:conditions.mentor_vanish" }, { "EOC_MIGRATE_SPELL", "xedra:conditions.migrate_spell" }, { "EOC_MINIMUM_TIME_ASLEEP", "xedra:hedge_magic.minimum_time_asleep" },
            { "EOC_NEED_LIVING_BLOOD_GIVE_EFFECT", "xedra:vampire.need_living_blood_give_effect" }, { "EOC_NOBLE_ATTACKS_SOMEONE_WHILE_RIGHT_OF_PASSAGE_MELEE_MONSTER", "xedra:changeling_courts.noble_attacks_someone_while_right_of_passage_melee_monster" },
            { "EOC_NOBLE_ATTACKS_SOMEONE_WHILE_RIGHT_OF_PASSAGE_RANGED_MONSTER", "xedra:changeling_courts.noble_attacks_someone_while_right_of_passage_ranged_monster" }, { "EOC_NOBLE_GOBLIN_FRUIT", "xedra:changeling_courts.noble_goblin_fruit" }, { "EOC_NO_FUN_CHECK", "xedra:conditions.no_fun_check" },
            { "EOC_OFFWORLD_ACQUISITIONS_ASSETS", "xedra:dreams_inventors.offworld_acquisitions_assets" }, { "EOC_OFFWORLD_ACQUISITIONS_RAW_MATERIALS", "xedra:dreams_inventors.offworld_acquisitions_raw_materials" },
            { "EOC_OPEN_DIALOGUE_VAMPIRE_HUNTER_BLOODTHORNE_PERFORM_CURE", "xedra:vampire.open_dialogue_vampire_hunter_bloodthorne_perform_cure" }, { "EOC_PARACLESIANS_CANNOT_USE_PURIFIER", "xedra:paraclesians.cannot_use_purifier" },
            { "EOC_PARACLESIAN_GOSSAMER_RECIPES", "xedra:paraclesians.paraclesian_gossamer_recipes" }, { "EOC_PERENNIAL_REBIRTH", "xedra:changeling_folk.perennial_rebirth" }, { "EOC_PERENNIAL_REBIRTH_FINALIZE", "xedra:changeling_folk.perennial_rebirth_finalize" },
            { "EOC_PERENNIAL_REBIRTH_HEAL", "xedra:changeling_folk.perennial_rebirth_heal" }, { "EOC_PERENNIAL_REBIRTH_INITIAL", "xedra:changeling_folk.perennial_rebirth_initial" }, { "EOC_PERENNIAL_REBIRTH_INITIAL_CHECK", "xedra:changeling_folk.perennial_rebirth_initial_check" },
            { "EOC_PERENNIAL_REBIRTH_INITIAL_CHECK_2", "xedra:changeling_folk.perennial_rebirth_initial_check_2" }, { "EOC_PERENNIAL_REBIRTH_START", "xedra:changeling_folk.perennial_rebirth_start" }, { "EOC_PERK_ABSIT_INVIDIA_HOLY_SYMBOL", "xedra:dreams_inventors.absit_invidia_holy_symbol" },
            { "EOC_PERK_ABSIT_INVIDIA_SALT", "xedra:conditions.absit_invidia_salt" }, { "EOC_PERK_GRACKEN_FRIENDSHIP_AGGRESSION_ADJUSTMENT", "xedra:conditions.perk_gracken_friendship_aggression_adjustment" }, { "EOC_PICK_SPELL_DREAMER", "xedra:dreams_inventors.pick_spell_dreamer" },
            { "EOC_PICK_SPELL_EATER", "xedra:dreams_inventors.pick_spell_eater" }, { "EOC_POOKA_GOBLIN_FRUIT", "xedra:changeling_folk.pooka_goblin_fruit" }, { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait" },
            { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BAT", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bat", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bat.can" },
            { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BEAR", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bear", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_bear.can" },
            { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_COUGAR", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_cougar", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_cougar.can" },
            { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_DEER", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_deer", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_deer.can" },
            { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_RAVEN", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_raven", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_raven.can" },
            { "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_WOLF", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_wolf", "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait_wolf.can" },
            { "EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", "xedra:labyrinth_world.portal_storm_condition_flag_portal_proof", "xedra:labyrinth_world.portal_storm_condition_flag_portal_proof" }, { "EOC_RANGED_MONSTER_CANCEL_TOGGLES", "xedra:paraclesians.ranged_monster_cancel_toggles" },
            { "EOC_REMOVE_LUNA_MISSION", "xedra:lilin_werewolf.remove_luna_mission" }, { "EOC_RESHAPE_EARTH_CHURN_EARTH", "xedra:paraclesians.reshape_earth_churn_earth", "xedra:paraclesians.reshape_earth_churn_earth.can" },
            { "EOC_RESHAPE_EARTH_DIRT_TO_STONE", "xedra:paraclesians.reshape_earth_dirt_to_stone", "xedra:paraclesians.reshape_earth_dirt_to_stone.can" }, { "EOC_RESHAPE_EARTH_LOWER_EARTH", "xedra:paraclesians.reshape_earth_lower_earth", "xedra:paraclesians.reshape_earth_lower_earth.can" },
            { "EOC_RESHAPE_EARTH_MAKE_PIT", "xedra:paraclesians.reshape_earth_make_pit", "xedra:paraclesians.reshape_earth_make_pit.can" }, { "EOC_RESHAPE_EARTH_MAKE_WALL", "xedra:paraclesians.reshape_earth_make_wall", "xedra:paraclesians.reshape_earth_make_wall.can" },
            { "EOC_RESHAPE_EARTH_RAISE_EARTH", "xedra:paraclesians.reshape_earth_raise_earth", "xedra:paraclesians.reshape_earth_raise_earth.can" }, { "EOC_RESHAPE_EARTH_SMOOTH_STONE", "xedra:paraclesians.reshape_earth_smooth_stone", "xedra:paraclesians.reshape_earth_smooth_stone.can" },
            { "EOC_RESHAPE_EARTH_STONE_TO_DIRT", "xedra:paraclesians.reshape_earth_stone_to_dirt", "xedra:paraclesians.reshape_earth_stone_to_dirt.can" }, { "EOC_RESHAPE_THE_EARTH_SELECTOR", "xedra:paraclesians.reshape_the_earth_selector" }, { "EOC_RETURN_SUMMONS", "xedra:conditions.return_summons" },
            { "EOC_RUACH_DRAINED_AWAKENING_PENALTIES", "xedra:lilin_werewolf.ruach_drained_awakening_penalties" }, { "EOC_RUST_INVENTOR_ITEMS", "xedra:dreams_inventors.rust_inventor_items" }, { "EOC_RandEnc_March_Lord_Hunting_Party", "xedra:labyrinth_world.randenc_march_lord_hunting_party" },
            { "EOC_RandEnc_Roadstop_Jotunn", "xedra:labyrinth_world.randenc_roadstop_jotunn" }, { "EOC_RandEnc_XE_Wraiths_On_Dark_Nights", "xedra:labyrinth_world.randenc_xe_wraiths_on_dark_nights" }, { "EOC_SALAMANDER_FIRE_FLY", "xedra:paraclesians.salamander_fire_fly" },
            { "EOC_SALAMANDER_NEAR_FIRE_CHECK", "xedra:paraclesians.salamander_near_fire_check" }, { "EOC_SALAMANDER_NEAR_FIRE_CHECK_2", "xedra:paraclesians.salamander_near_fire_check_2" }, { "EOC_SALAMANDER_NEAR_FIRE_CHECK_3", "xedra:paraclesians.salamander_near_fire_check_3" },
            { "EOC_SALAMANDER_NEAR_FIRE_CHECK_CRAFTING", "xedra:paraclesians.salamander_near_fire_check_crafting" }, { "EOC_SALAMANDER_NEAR_FIRE_CHECK_RECURRING", "xedra:paraclesians.salamander_near_fire_check_recurring" },
            { "EOC_SALAMANDER_NEAR_FIRE_CHECK_SPELLBOOK", "xedra:paraclesians.salamander_near_fire_check_spellbook" }, { "EOC_SALAMANDER_REBORN_IN_FLAMES", "xedra:paraclesians.salamander_reborn_in_flames" },
            { "EOC_SALAMANDER_REBORN_IN_FLAMES_COOLDOWN", "xedra:paraclesians.salamander_reborn_in_flames_cooldown" }, { "EOC_SALAMANDER_WATER_TO_BOOZE", "xedra:paraclesians.salamander_water_to_booze" }, { "EOC_SALAMANDER_WATER_TO_FUEL", "xedra:paraclesians.salamander_water_to_fuel" },
            { "EOC_SCENARIO_REVENANT_PERIODIC_FIX_NEEDS", "xedra:lilin_werewolf.scenario_revenant_periodic_fix_needs" }, { "EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG", "xedra:changeling_folk.selkie_change_weather_dense_fog" },
            { "EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG_REMOVE", "xedra:changeling_folk.selkie_change_weather_dense_fog_remove" }, { "EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM", "xedra:changeling_folk.selkie_change_weather_lightningstorm" },
            { "EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM_END", "xedra:changeling_folk.selkie_change_weather_lightningstorm_end" }, { "EOC_SELKIE_CHANGE_WEATHER_RAINS", "xedra:changeling_folk.selkie_change_weather_rains" },
            { "EOC_SELKIE_CHANGE_WEATHER_RAINSTORM", "xedra:changeling_folk.selkie_change_weather_rainstorm" }, { "EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_INITIATE", "xedra:changeling_folk.selkie_change_weather_rainstorm_initiate" },
            { "EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_NOT_WINTER", "xedra:changeling_courts.selkie_change_weather_rainstorm_not_winter" }, { "EOC_SELKIE_CHANGE_WEATHER_RAINS_INITIATE", "xedra:changeling_folk.selkie_change_weather_rains_initiate" },
            { "EOC_SELKIE_CHANGE_WEATHER_RAINS_NOT_WINTER", "xedra:changeling_courts.selkie_change_weather_rains_not_winter" }, { "EOC_SELKIE_FOG_CLOAK", "xedra:changeling_folk.selkie_fog_cloak" }, { "EOC_SELKIE_GOBLIN_FRUIT", "xedra:changeling_folk.selkie_goblin_fruit" },
            { "EOC_SET_VAMPIRE_TRAIT_NUMBERS_FOR_NPC_USE", "xedra:vampire.set_vampire_trait_numbers_for_npc_use" }, { "EOC_SHABRIRI_REDUCE_ANGER", "xedra:lilin_werewolf.shabriri_reduce_anger" },
            { "EOC_SHAPESHIFTING_ARMOR_CHECK_RETURN_ARMOR_TO_NORMAL", "xedra:hedge_magic.shapeshifting_armor_check_return_armor_to_normal" }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM", "xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form" },
            { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_APPLY_FLAGS", "xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form_apply_flags" }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_REMOVE_FLAGS", "xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form_remove_flags" },
            { "EOC_SLEEPING_SEIZED_BY_LILIT", "xedra:lilin_werewolf.sleeping_seized_by_lilit" }, { "EOC_SLEEPING_SEIZED_BY_LILIT_EFFECTS", "xedra:lilin_werewolf.sleeping_seized_by_lilit_effects" }, { "EOC_SLEEPING_SEIZED_BY_LILIT_WARNING", "xedra:lilin_werewolf.sleeping_seized_by_lilit_warning" },
            { "EOC_SLEEP_NEAR_SEVENOCLOCK", "xedra:hedge_magic.sleep_near_sevenoclock" }, { "EOC_SLEEP_SHIELD_SEVENOCLOCK", "xedra:hedge_magic.sleep_shield_sevenoclock" }, { "EOC_SLEEP_SHIELD_SEVENOCLOCK_2", "xedra:hedge_magic.sleep_shield_sevenoclock_2" },
            { "EOC_SOLAR_SPIRIT_AOE_FLARE", "xedra:dreams_inventors.solar_spirit_aoe_flare" }, { "EOC_STALKER_EYES_CONTINUE", "xedra:labyrinth_world.stalker_eyes_continue" }, { "EOC_STALKER_EYES_INITIATE", "xedra:labyrinth_world.stalker_eyes_initiate" }, { "EOC_STARE", "xedra:dreams_inventors.stare" },
            { "EOC_STARE1", "xedra:dreams_inventors.stare1" }, { "EOC_STARE1_5", "xedra:dreams_inventors.stare1_5" }, { "EOC_SUCCESFUL_ROLL_REMAINDER_ALCHEMY", "xedra:hedge_magic.succesful_roll_remainder_alchemy" },
            { "EOC_SUCCESFUL_ROLL_REMAINDER_ELEMENTAL_RECIPE", "xedra:paraclesians.succesful_roll_remainder_elemental_recipe" }, { "EOC_SUCCESSFUL_ROLL_REMAINDER_GOSSAMER_RECIPE", "xedra:paraclesians.successful_roll_remainder_gossamer_recipe" },
            { "EOC_SUMMON_DREAM_DRAINER", "xedra:dreams_inventors.summon_dream_drainer" }, { "EOC_SUMMON_DREAM_DRAINER_2", "xedra:dreams_inventors.summon_dream_drainer_2" }, { "EOC_SYLPH_GOBLIN_FRUIT", "xedra:paraclesians.sylph_goblin_fruit" },
            { "EOC_SYLPH_LIGHTNING_MELEE_ATTACKS_MELEE_CHARACTER", "xedra:paraclesians.sylph_lightning_melee_attacks_melee_character" }, { "EOC_SYLPH_LIGHTNING_MELEE_ATTACKS_MELEE_MONSTER", "xedra:paraclesians.sylph_lightning_melee_attacks_melee_monster" },
            { "EOC_SYLPH_MASSIVE_LIGHTNING_BOLT", "xedra:paraclesians.sylph_massive_lightning_bolt" }, { "EOC_SYLPH_REVEAL_OVERMAP", "xedra:paraclesians.sylph_reveal_overmap" }, { "EOC_SYLPH_WIND_ATTUNEMENT_CHECK", "xedra:paraclesians.sylph_wind_attunement_check" },
            { "EOC_SYLPH_WIND_TRANSLOCATE_CHECK", "xedra:paraclesians.sylph_wind_translocate_check" }, { "EOC_THORNHOUND_DEATH", "xedra:labyrinth_world.thornhound_death" }, { "EOC_TROW_END_MINING", "xedra:changeling_folk.trow_end_mining" },
            { "EOC_TROW_GOBLIN_FRUIT", "xedra:changeling_folk.trow_goblin_fruit" }, { "EOC_TROW_START_MINING", "xedra:changeling_folk.trow_start_mining" }, { "EOC_TROW_WHILE_MINING", "xedra:changeling_folk.trow_while_mining" },
            { "EOC_UNDINE_DRAG_INWARD_SELECTOR", "xedra:paraclesians.undine_drag_inward_selector" }, { "EOC_UNDINE_GOBLIN_FRUIT", "xedra:paraclesians.undine_goblin_fruit" }, { "EOC_UNDINE_LEARN_FOUL_WATER", "xedra:paraclesians.undine_learn_foul_water" },
            { "EOC_UNDINE_LEARN_LIQUID_TO_WATER", "xedra:paraclesians.undine_learn_liquid_to_water" }, { "EOC_UNDINE_LEARN_SALTWATER_TO_FRESHWATER", "xedra:paraclesians.undine_learn_saltwater_to_freshwater" }, { "EOC_UNDINE_WARP_POOL_BOTTOM_FLOOR", "xedra:paraclesians.undine_warp_pool_bottom_floor" },
            { "EOC_UNDINE_WATER_FORM_TRAITS_LOSE_WATER", "xedra:paraclesians.undine_water_form_traits_lose_water" }, { "EOC_UNDINE_WATER_PUSH_AWAY", "xedra:paraclesians.undine_water_push_away" }, { "EOC_VAMPIRE_BLEED_CHECK", "xedra:vampire.bleed_check" },
            { "EOC_VAMPIRE_BLEED_STOLEN_BLOOD", "xedra:vampire.bleed_stolen_blood" }, { "EOC_VAMPIRE_DRINK_BLOOD", "xedra:vampire.drink_blood" }, { "EOC_VAMPIRE_EARTH_SLUMBER_activated", "xedra:vampire.earth_slumber_activated" },
            { "EOC_VAMPIRE_EARTH_SLUMBER_activated_2", "xedra:vampire.earth_slumber_activated_2" }, { "EOC_VAMPIRE_EARTH_SLUMBER_activated_3", "xedra:vampire.earth_slumber_activated_3" }, { "EOC_VAMPIRE_FEAR_GAZE_activated", "xedra:vampire.fear_gaze_activated" },
            { "EOC_VAMPIRE_FEAR_GAZE_activated_2", "xedra:vampire.fear_gaze_activated_2" }, { "EOC_VAMPIRE_FEAR_GAZE_activated_3", "xedra:vampire.fear_gaze_activated_3" }, { "EOC_VAMPIRE_HEAL_IN_DARK", "xedra:vampire.heal_in_dark" },
            { "EOC_VAMPIRE_HUNTERS_PERMA_HOSTILE", "xedra:vampire.hunters_perma_hostile" }, { "EOC_VAMPIRE_INVISIBLE_IN_DARK", "xedra:vampire.invisible_in_dark" }, { "EOC_VAMPIRE_MIST_FORM_SEEP_THROUGH_DOOR_WINDOW", "xedra:vampire.mist_form_seep_through_door_window" },
            { "EOC_VAMPIRE_MIST_FORM_TRAIT_activated", "xedra:vampire.mist_form_trait_activated" }, { "EOC_VAMPIRE_SCENT_BLOOD_activated", "xedra:vampire.scent_blood_activated" }, { "EOC_VAMPIRE_TORPOR_activated", "xedra:vampire.torpor_activated" },
            { "EOC_VAMPIRE_UNHOLY_DEVASTATION_BONUSES", "xedra:vampire.unholy_devastation_bonuses" }, { "EOC_VAMPIRE_UNHOLY_DEVASTATION_BONUSES_REMOVE", "xedra:vampire.unholy_devastation_bonuses_remove" }, { "EOC_VAMPIRE_ZEPHYR_WATER_RUN", "xedra:vampire.zephyr_water_run" },
            { "EOC_VAMPIRE_ZEPHYR_WATER_RUN_FOLLOWUP", "xedra:vampire.zephyr_water_run_followup" }, { "EOC_VAMPIRIC_RESILIENCE_FLESH_OF_MARBLE", "xedra:vampire.vampiric_resilience_flesh_of_marble" }, { "EOC_VAST_WATER_BURN_CHECK", "xedra:conditions.vast_water_burn_check" },
            { "EOC_VAST_WATER_BURN_CHECK_2", "xedra:conditions.vast_water_burn_check_2" }, { "EOC_VAST_WATER_CHECK_REMOVE", "xedra:conditions.vast_water_check_remove" }, { "EOC_WAKE_UP_FROM_SLEEP_SHIELD", "xedra:cybernetics.wake_up_from_sleep_shield" },
            { "EOC_WANTS_TO_TALK", "xedra:conditions.wants_to_talk" }, { "EOC_WAR_FORM_BANNED_ACTIVITY_MENTAL", "xedra:dreams_inventors.war_form_banned_activity_mental" }, { "EOC_WAR_FORM_BANNED_ACTIVITY_PHYSICAL", "xedra:dreams_inventors.war_form_banned_activity_physical" },
            { "EOC_WAR_FORM_SHIFT_BACK_ON_SLEEP", "xedra:lilin_werewolf.war_form_shift_back_on_sleep" }, { "EOC_WEATHER_CONTROL_ABOVE_FREEZING", "xedra:paraclesians.weather_control_above_freezing" },
            { "EOC_WEATHER_CONTROL_ABOVE_FREEZING_DOWNGRADE", "xedra:paraclesians.weather_control_above_freezing_downgrade" }, { "EOC_WEATHER_CONTROL_ABOVE_FREEZING_INITIATE", "xedra:paraclesians.weather_control_above_freezing_initiate" },
            { "EOC_WEATHER_CONTROL_BELOW_FREEZING", "xedra:paraclesians.weather_control_below_freezing" }, { "EOC_WEATHER_CONTROL_BELOW_FREEZING_DOWNGRADE", "xedra:paraclesians.weather_control_below_freezing_downgrade" },
            { "EOC_WEATHER_CONTROL_BELOW_FREEZING_INITIATE", "xedra:paraclesians.weather_control_below_freezing_initiate" }, { "EOC_WEATHER_CONTROL_DOWNGRADE", "xedra:paraclesians.weather_control_downgrade" },
            { "EOC_WEATHER_CONTROL_DRIZZLE_TO_LIGHT_DRIZZLE", "xedra:paraclesians.weather_control_drizzle_to_light_drizzle" }, { "EOC_WEATHER_CONTROL_DRIZZLE_TO_RAIN", "xedra:paraclesians.weather_control_drizzle_to_rain" },
            { "EOC_WEATHER_CONTROL_FLURRIES_TO_NOTHING", "xedra:paraclesians.weather_control_flurries_to_nothing" }, { "EOC_WEATHER_CONTROL_FLURRIES_TO_SNOWING", "xedra:paraclesians.weather_control_flurries_to_snowing" }, { "EOC_WEATHER_CONTROL_INITIATE", "xedra:paraclesians.weather_control_initiate" },
            { "EOC_WEATHER_CONTROL_LIGHTNINGSTORM_TO_THUNDERSTORM", "xedra:paraclesians.weather_control_lightningstorm_to_thunderstorm" }, { "EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_DRIZZLE", "xedra:paraclesians.weather_control_light_drizzle_to_drizzle" },
            { "EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_NOTHING", "xedra:paraclesians.weather_control_light_drizzle_to_nothing" }, { "EOC_WEATHER_CONTROL_LOSE_EFFECT_RESET_VARIABLES", "xedra:paraclesians.weather_control_lose_effect_reset_variables" },
            { "EOC_WEATHER_CONTROL_RAINSTORM_TO_RAIN", "xedra:paraclesians.weather_control_rainstorm_to_rain" }, { "EOC_WEATHER_CONTROL_RAINSTORM_TO_THUNDERSTORM", "xedra:paraclesians.weather_control_rainstorm_to_thunderstorm" },
            { "EOC_WEATHER_CONTROL_RAIN_TO_DRIZZLE", "xedra:paraclesians.weather_control_rain_to_drizzle" }, { "EOC_WEATHER_CONTROL_RAIN_TO_RAINSTORM", "xedra:paraclesians.weather_control_rain_to_rainstorm" },
            { "EOC_WEATHER_CONTROL_SNOWING_TO_FLURRIES", "xedra:paraclesians.weather_control_snowing_to_flurries" }, { "EOC_WEATHER_CONTROL_SNOWING_TO_SNOWSTORM", "xedra:paraclesians.weather_control_snowing_to_snowstorm" },
            { "EOC_WEATHER_CONTROL_SNOWSTORM_TO_SNOWING", "xedra:paraclesians.weather_control_snowstorm_to_snowing" }, { "EOC_WEATHER_CONTROL_THUNDERSTORM_TO_LIGHTNINGSTORM", "xedra:paraclesians.weather_control_thunderstorm_to_lightningstorm" },
            { "EOC_WEATHER_CONTROL_THUNDERSTORM_TO_RAINSTORM", "xedra:paraclesians.weather_control_thunderstorm_to_rainstorm" }, { "EOC_WEREWOLF_SUMMON_FOG", "xedra:lilin_werewolf.werewolf_summon_fog" }, { "EOC_WEREWOLF_SUMMON_FOG_REMOVE", "xedra:lilin_werewolf.werewolf_summon_fog_remove" },
            { "EOC_WEREWOLF_TRIGGERS_RED_HANDED_RAGE_CHANCE", "xedra:lilin_werewolf.werewolf_triggers_red_handed_rage_chance" }, { "EOC_WINCH_INITIAL", "xedra:conditions.winch_initial" }, { "EOC_WINCH_TELEPORT", "xedra:teleportation.winch_teleport" },
            { "EOC_XEDRA_CHRONOMANCER_LOOPING_WOUND_DAMAGE", "xedra:chronomancer.looping_wound_damage" }, { "EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_GAIN_EFFECT", "xedra:chronomancer.stable_timeloop_gain_effect" },
            { "EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_LOSE_EFFECT", "xedra:chronomancer.stable_timeloop_lose_effect" }, { "EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_PREVENT_DEATH", "xedra:chronomancer.stable_timeloop_prevent_death" },
            { "EOC_XEDRA_CHRONOMANCER_UNSTABLE_POWERS", "xedra:chronomancer.unstable_powers" }, { "EOC_XEDRA_DAMAGE_REVERSAL", "xedra:chronomancer.damage_reversal" }, { "EOC_XEDRA_LOOPING_WOUND_BEGIN", "xedra:chronomancer.looping_wound_begin" },
            { "EOC_XEDRA_TIME_LOAD_VARIABLES_DYNAMIC", "xedra:chronomancer.time_load_variables_dynamic" }, { "EOC_XEDRA_TIME_LOOP_ENDED_LOOP", "xedra:chronomancer.time_loop_ended_loop" }, { "EOC_XEDRA_TIME_LOOP_LOOP", "xedra:chronomancer.time_loop_loop" },
            { "EOC_XEDRA_TIME_LOOP_START_LOOP", "xedra:chronomancer.time_loop_start_loop" }, { "EOC_XEDRA_TIME_SAVE_VARIABLES_DYNAMIC", "xedra:chronomancer.time_save_variables_dynamic" }, { "EOC_XEDRA_TRACK_LAST_HIT", "xedra:chronomancer.track_last_hit" },
            { "EOC_XE_ALCHEMY_PERK_WAKE_UP_RUN", "xedra:hedge_magic.xe_alchemy_perk_wake_up_run" }, { "EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE", "xedra:changeling_folk.xe_brownie_in_your_faction_base" },
            { "EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE_SUCCESS", "xedra:changeling_folk.xe_brownie_in_your_faction_base_success" }, { "EOC_XE_CAUSE_OMINOUS_FOG_WEATHER", "xedra:labyrinth_world.xe_cause_ominous_fog_weather" },
            { "EOC_XE_CAUSE_OMINOUS_FOG_WEATHER_WARNING", "xedra:labyrinth_world.xe_cause_ominous_fog_weather_warning" }, { "EOC_XE_CHANGELING_SET_YRAX_ATTENTION_VARIABLE", "xedra:changeling_courts.xe_changeling_set_yrax_attention_variable" },
            { "EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION", "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection" }, { "EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION_FOLLOWUP", "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection_followup" },
            { "EOC_XE_DEBUG_OUTPUT", "xedra:dreams_inventors.xe_debug_output" }, { "EOC_XE_GETTING_HIT_WHILE_USING_ETHEREAL_WINGS", "xedra:labyrinth_world.xe_getting_hit_while_using_ethereal_wings" },
            { "EOC_XE_GETTING_HIT_WHILE_USING_NETHER_SORCERY_WIND_DODGE", "xedra:labyrinth_world.xe_getting_hit_while_using_nether_sorcery_wind_dodge" }, { "EOC_XE_GIVE_SPELL_1", "xedra:dreams_inventors.xe_give_spell_1", "xedra:dreams_inventors.xe_give_spell_1.can" },
            { "EOC_XE_GIVE_SPELL_2", "xedra:dreams_inventors.xe_give_spell_2", "xedra:dreams_inventors.xe_give_spell_2.can" }, { "EOC_XE_GIVE_SPELL_3", "xedra:dreams_inventors.xe_give_spell_3", "xedra:dreams_inventors.xe_give_spell_3.can" },
            { "EOC_XE_GIVE_SPELL_4", "xedra:dreams_inventors.xe_give_spell_4", "xedra:dreams_inventors.xe_give_spell_4.can" }, { "EOC_XE_GIVE_SPELL_SELECTOR", "xedra:dreams_inventors.xe_give_spell_selector" }, { "EOC_XE_GOT_A_SPELL_LVL", "xedra:conditions.xe_got_a_spell_lvl" },
            { "EOC_XE_IRON_INTOLERANCE_UNWEARING_IRON_OR_STEEL", "xedra:changeling_courts.xe_iron_intolerance_unwearing_iron_or_steel" }, { "EOC_XE_IRON_INTOLERANCE_WEARING_IRON_FOLLOWUP", "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_followup" },
            { "EOC_XE_IRON_INTOLERANCE_WEARING_IRON_OR_STEEL", "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_or_steel" }, { "EOC_XE_IRON_INTOLERANCE_WEARING_IRON_RESULT_FALSE", "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_false" },
            { "EOC_XE_IRON_INTOLERANCE_WEARING_IRON_RESULT_TRUE", "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_true" }, { "EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_FOLLOWUP", "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_followup" },
            { "EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_RESULT_FALSE", "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_false" }, { "EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_RESULT_TRUE", "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_true" },
            { "EOC_XE_IRON_INTOLERANCE_WIELDING_IRON_OR_STEEL", "xedra:changeling_courts.xe_iron_intolerance_wielding_iron_or_steel" }, { "EOC_XE_KRECK_DEATH", "xedra:labyrinth_world.xe_kreck_death" }, { "EOC_XE_MAGIC_BAD_DREAMS", "xedra:dreams_inventors.xe_magic_bad_dreams" },
            { "EOC_XE_MAGIC_POTENTIAL_CONDUCTS", "xedra:conditions.xe_magic_potential_conducts" }, { "EOC_XE_NETHER_SORCERY_REQUIRES_UNLOCK_SETUP", "xedra:labyrinth_world.xe_nether_sorcery_requires_unlock_setup" },
            { "EOC_XE_NETHER_SORCERY_RESONANCE_CONSEQUENCES", "xedra:labyrinth_world.xe_nether_sorcery_resonance_consequences" }, { "EOC_XE_NETHER_SORCERY_SUMMON_KRECK_PACK", "xedra:labyrinth_world.xe_nether_sorcery_summon_kreck_pack" },
            { "EOC_XE_NETHER_SORCERY_WEARINESS_COST", "xedra:labyrinth_world.xe_nether_sorcery_weariness_cost" }, { "EOC_XE_OMINOUS_FOG_WEATHER", "xedra:labyrinth_world.xe_ominous_fog_weather" }, { "EOC_XE_QUEUE_LEVELING", "xedra:dreams_inventors.xe_queue_leveling" },
            { "EOC_XE_REMOVE_OMINOUS_FOG_WEATHER", "xedra:labyrinth_world.xe_remove_ominous_fog_weather" }, { "EOC_XE_RandEnc", "xedra:labyrinth_world.xe_randenc" }, { "EOC_XE_SHAPESHIFTED_ANIMALS_CANT_DO_THAT", "xedra:vampire.xe_shapeshifted_animals_cant_do_that" },
            { "EOC_XE_SHOGGOTH_DEATH", "xedra:labyrinth_world.xe_shoggoth_death" }, { "EOC_XE_SI_POST_TELEPORT_FOLLOWUP", "xedra:teleportation.xe_si_post_teleport_followup" }, { "EOC_XE_SI_PRE_TELEPORT_LOCATION_CHECKING", "xedra:teleportation.xe_si_pre_teleport_location_checking" },
            { "EOC_XE_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", "xedra:teleportation.xe_si_pre_teleport_post_teleport_followup" }, { "EOC_XE_SI_PRE_TELEPORT_POWER_CHECKING", "xedra:teleportation.xe_si_pre_teleport_power_checking" },
            { "EOC_XE_STRANGE_EVENT_BROWNIE_CONVERSATION", "xedra:changeling_folk.xe_strange_event_brownie_conversation" }, { "EOC_XE_TROLL_HITS_YOU_WITH_GIANT_CLUB", "xedra:labyrinth_world.xe_troll_hits_you_with_giant_club" },
            { "EOC_XE_VAMPIRE_MONSTER_FEAR_GAZE", "xedra:vampire.xe_vampire_monster_fear_gaze" }, { "EOC_XE_XE_OPERATIVE_MAGIC_SQUARES_BOOK_UNDERSTANDING", "xedra:hedge_magic.xe_xe_operative_magic_squares_book_understanding" },
            { "EOC_Xedra_Evolved_RandEnc_remove", "xedra:labyrinth_world.evolved_randenc_remove" }, { "EOC_YUGG_DEATH", "xedra:labyrinth_world.yugg_death" }, { "EOC_bio_inventor_book_burn_boost_activated", "xedra:dreams_inventors.bio_inventor_book_burn_boost_activated" },
            { "EOC_bio_inventor_book_burn_boost_fail", "xedra:dreams_inventors.bio_inventor_book_burn_boost_fail" }, { "EOC_bio_inventor_book_burn_boost_start", "xedra:dreams_inventors.bio_inventor_book_burn_boost_start" },
            { "EOC_bio_inventor_book_burn_boost_vitamin_drain", "xedra:dreams_inventors.bio_inventor_book_burn_boost_vitamin_drain" }, { "EOC_bio_inventor_book_burn_boost_vitamin_gain", "xedra:dreams_inventors.bio_inventor_book_burn_boost_vitamin_gain" },
            { "EOC_bio_inventor_calorie_storage_activated", "xedra:dreams_inventors.bio_inventor_calorie_storage_activated" }, { "EOC_bio_inventor_calorie_storage_deactivated", "xedra:dreams_inventors.bio_inventor_calorie_storage_deactivated" },
            { "EOC_calorie_storage", "xedra:dreams_inventors.calorie_storage" }, { "EOC_calorie_storage_check_size_huge", "xedra:dreams_inventors.calorie_storage_check_size_huge" }, { "EOC_calorie_storage_check_size_large", "xedra:dreams_inventors.calorie_storage_check_size_large" },
            { "EOC_calorie_storage_check_size_small", "xedra:dreams_inventors.calorie_storage_check_size_small" }, { "EOC_calorie_storage_check_size_tiny", "xedra:dreams_inventors.calorie_storage_check_size_tiny" }, { "EOC_calorie_storage_convert", "xedra:dreams_inventors.calorie_storage_convert" },
            { "EOC_caster_necklace_boost", "xedra:dreams_inventors.caster_necklace_boost" }, { "EOC_discover_jotunn", "xedra:labyrinth_world.discover_jotunn" }, { "EOC_inventor_creative_fuel", "xedra:dreams_inventors.inventor_creative_fuel" }, { "EOC_last_breath_mist", "xedra:vampire.last_breath_mist" },
            { "HOMULLUS_MIGRATE_TO_MIMIMIZED_MUTATIONS", "xedra:paraclesians.homullus_migrate_to_mimimized_mutations" }, { "HYDRATING_GOUT_SYMPTOMS", "xedra:changeling_folk.hydrating_gout_symptoms" }, { "HYDRATING_GOUT_SYMPTOMS_HIGH", "xedra:changeling_folk.hydrating_gout_symptoms_high" },
            { "HYDRATING_GOUT_SYMPTOMS_INCUBATION", "xedra:changeling_folk.hydrating_gout_symptoms_incubation" }, { "HYDRATING_GOUT_SYMPTOMS_LETHAL", "xedra:changeling_folk.hydrating_gout_symptoms_lethal" }, { "HYDRATING_GOUT_SYMPTOMS_LOW", "xedra:changeling_folk.hydrating_gout_symptoms_low" },
            { "HYDRATING_GOUT_SYMPTOMS_MEDIUM", "xedra:changeling_folk.hydrating_gout_symptoms_medium" }, { "HYDRATING_GOUT_SYMPTOMS_START", "xedra:changeling_folk.hydrating_gout_symptoms_start" }, { "INCREASE_BERSERKER", "xedra:dreams_inventors.increase_berserker" },
            { "STORMWROUGHT_BLOOD_FULL_CHARGE", "xedra:vampire.stormwrought_blood_full_charge" }, { "STORMWROUGHT_BLOOD_HIGH_CHARGE", "xedra:vampire.stormwrought_blood_high_charge" }, { "STORMWROUGHT_BLOOD_LOW_CHARGE", "xedra:vampire.stormwrought_blood_low_charge" },
            { "blood_spiders_itch", "xedra:vampire.blood_spiders_itch" }, { "consume_human_blood", "xedra:vampire.consume_human_blood" }, { "destiny_goblin_removal", "xedra:changeling.destiny_goblin_removal" }, { "destiny_goblin_spider", "xedra:monsters.destiny_goblin_spider" },
            { "eggsac_mantain", "xedra:conditions.eggsac_mantain" }, { "eggsac_remove", "xedra:conditions.eggsac_remove" }, { "eoc_eggsac_host", "xedra:hedge_magic.eggsac_host" }, { "eoc_eggsac_mantain_or_remove_switch", "xedra:hedge_magic.eggsac_mantain_or_remove_switch" },
            { "eoc_eggsac_remove_survivable_or_fatal", "xedra:conditions.eggsac_remove_survivable_or_fatal" }, { "eoc_eggsac_survivable_or_fatal", "xedra:conditions.eggsac_survivable_or_fatal" }, { "eoc_poppy_intensity_changed", "xedra:conditions.poppy_intensity_changed" },
            { "eoc_vampire_blood_to_kcal", "xedra:vampire.blood_to_kcal" }, { "eoc_vampire_blood_to_kcal_check_size_huge", "xedra:vampire.blood_to_kcal_check_size_huge" }, { "eoc_vampire_blood_to_kcal_check_size_large", "xedra:vampire.blood_to_kcal_check_size_large" },
            { "eoc_vampire_blood_to_kcal_check_size_small", "xedra:vampire.blood_to_kcal_check_size_small" }, { "eoc_vampire_blood_to_kcal_check_size_tiny", "xedra:vampire.blood_to_kcal_check_size_tiny" }, { "eoc_vampire_blood_to_kcal_convert", "xedra:vampire.blood_to_kcal_convert" },
            { "eoc_xedra_time_freeze_character_end_activity", "xedra:chronomancer.time_freeze_character_end_activity" }, { "eoc_xedra_time_freeze_character_start_activity", "xedra:chronomancer.time_freeze_character_start_activity" }, { "faeblood_hallu_hard", "xedra:changeling_folk.faeblood_hallu_hard" },
            { "faeblood_hallu_light", "xedra:changeling_folk.faeblood_hallu_light" }, { "hedge_see_fae_necklace", "xedra:hedge_magic.hedge_see_fae_necklace" }, { "magic_weather_lightning", "xedra:conditions.magic_weather_lightning" }, { "magic_weather_thunder", "xedra:conditions.magic_weather_thunder" },
            { "manifest_destiny_goblin", "xedra:changeling.manifest_destiny_goblin" }, { "manifest_destiny_goblin_complete", "xedra:changeling.manifest_destiny_goblin_complete" }, { "manifest_destiny_spider", "xedra:monsters.manifest_destiny_spider" },
            { "manifest_destiny_spider_complete", "xedra:monsters.manifest_destiny_spider_complete" }, { "manifested_destiny_goblin", "xedra:changeling.manifested_destiny_goblin" }, { "manifested_destiny_spider", "xedra:monsters.manifested_destiny_spider" },
            { "target_valid_drink", "xedra:vampire.target_valid_drink", "xedra:vampire.target_valid_drink" }, { "xe_book_lies_carried", "xedra:labyrinth_world.xe_book_lies_carried" }, { "xe_book_lies_carried_no_tick_down", "xedra:labyrinth_world.xe_book_lies_carried_no_tick_down" },
            { "xe_day_messages", "xedra:labyrinth_world.xe_day_messages" }, { "xe_night_messages", "xedra:labyrinth_world.xe_night_messages" }, { "xe_scraggy-boo_messages", "xedra:labyrinth_world.xe_scraggy_boo_messages" }, { "xe_test_remove_category", "xedra:conditions.xe_test_remove_category" },
        },
    },
    {
        migrating_mod_id = "mindovermatter",
        aliases = {
            { "DEFENSE_MODE_WAVE_CONTROL_ACTUAL", "mom:psionic_learning.defense_mode_wave_control_actual" }, { "DEFENSE_MODE_WAVE_CONTROL_PREMENITION", "mom:psionic_learning.defense_mode_wave_control_premenition" },
            { "ECO_TELEPORTER_CANCELLING_ATTUNING_CANCELS_ATTUNE", "mom:teleportation_powers.eco_teleporter_cancelling_attuning_cancels_attune" }, { "EOC_AEA_TELEKIN_WAVE_TARGETS", "mom:telekinesis.aea_telekin_wave_targets" },
            { "EOC_AMALGAMATION_TELEKINETIC_SHIELDER_APPLICATION", "mom:telekinesis.amalgamation_telekinetic_shielder_application" }, { "EOC_BANDIT_ASSASSIN", "mom:refugee_factions.bandit_assassin" }, { "EOC_BANDIT_ASSASSIN_1_ACTUAL_FAR", "mom:psionic_learning.bandit_assassin_1_actual_far" },
            { "EOC_BANDIT_ASSASSIN_1_ACTUAL_NEAR", "mom:psionic_learning.bandit_assassin_1_actual_near" }, { "EOC_BANDIT_ASSASSIN_1_PREMONITION", "mom:psionic_learning.bandit_assassin_1_premonition" }, { "EOC_BANDIT_ASSASSIN_2", "mom:refugee_factions.bandit_assassin_2" },
            { "EOC_BANDIT_ASSASSIN_2_ACTUAL_FAR", "mom:psionic_learning.bandit_assassin_2_actual_far" }, { "EOC_BANDIT_ASSASSIN_2_ACTUAL_NEAR", "mom:psionic_learning.bandit_assassin_2_actual_near" }, { "EOC_BANDIT_ASSASSIN_2_PREMONITION", "mom:psionic_learning.bandit_assassin_2_premonition" },
            { "EOC_BANDIT_ASSASSIN_3", "mom:refugee_factions.bandit_assassin_3" }, { "EOC_BANDIT_ASSASSIN_3_ACTUAL_FAR", "mom:psionic_learning.bandit_assassin_3_actual_far" }, { "EOC_BANDIT_ASSASSIN_3_ACTUAL_NEAR", "mom:psionic_learning.bandit_assassin_3_actual_near" },
            { "EOC_BANDIT_ASSASSIN_3_PREMONITION", "mom:psionic_learning.bandit_assassin_3_premonition" }, { "EOC_BIOKIN_ADRENALINE_TRIGGER", "mom:biokinesis.biokin_adrenaline_trigger" }, { "EOC_BIOKIN_BREATHE_SKIN_INITIATE", "mom:biokinesis.biokin_breathe_skin_initiate" },
            { "EOC_BIOKIN_BREATH_SKIN_DRAIN", "mom:biokinesis.biokin_breath_skin_drain" }, { "EOC_BIOKIN_CHANGE_APPEARANCE", "mom:biokinesis.biokin_change_appearance" }, { "EOC_BIOKIN_CLIMATE_CONTROL_DRAIN", "mom:biokinesis.biokin_climate_control_drain" },
            { "EOC_BIOKIN_CLIMATE_CONTROL_INITIATE", "mom:biokinesis.biokin_climate_control_initiate" }, { "EOC_BIOKIN_COMBAT_DANCE_DRAIN", "mom:biokinesis.biokin_combat_dance_drain" }, { "EOC_BIOKIN_COMBAT_DANCE_INITIATE", "mom:biokinesis.biokin_combat_dance_initiate" },
            { "EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN", "mom:biokinesis.biokin_enhance_mobility_drain" }, { "EOC_BIOKIN_ENHANCE_MOBILITY_INITIATE", "mom:biokinesis.biokin_enhance_mobility_initiate" }, { "EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN", "mom:biokinesis.biokin_guided_evolution_drain" },
            { "EOC_BIOKIN_GUIDED_EVOLUTION_INITIATE", "mom:biokinesis.biokin_guided_evolution_initiate" }, { "EOC_BIOKIN_GUIDED_EVOLUTION_NETHER_ATTUNEMENT_BACKFIRE", "mom:nether_attunement.biokin_guided_evolution_nether_attunement_backfire" },
            { "EOC_BIOKIN_HAMMERHAND_DRAIN", "mom:biokinesis.biokin_hammerhand_drain" }, { "EOC_BIOKIN_HAMMERHAND_INITIATE", "mom:biokinesis.biokin_hammerhand_initiate" }, { "EOC_BIOKIN_HARDENED_SKIN_DRAIN", "mom:biokinesis.biokin_hardened_skin_drain" },
            { "EOC_BIOKIN_HARDENED_SKIN_INITIATE", "mom:biokinesis.biokin_hardened_skin_initiate" }, { "EOC_BIOKIN_HURRICANE_BLOWS_MOVE_CANCEL", "mom:biokinesis.biokin_hurricane_blows_move_cancel" }, { "EOC_BIOKIN_LEARNING_GUIDED_EVOLUTION", "mom:biokinesis.biokin_learning_guided_evolution" },
            { "EOC_BIOKIN_LOSES_GUIDED_EVOLUTION_BACKFIRE", "mom:biokinesis.biokin_loses_guided_evolution_backfire" }, { "EOC_BIOKIN_MATRIX_BOOST", "mom:biokinesis.biokin_matrix_boost" }, { "EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN", "mom:biokinesis.biokin_metabolism_enhance_drain" },
            { "EOC_BIOKIN_METABOLISM_ENHANCE_INITIATE", "mom:biokinesis.biokin_metabolism_enhance_initiate" }, { "EOC_BIOKIN_OVERCOME_PAIN_DRAIN", "mom:biokinesis.biokin_overcome_pain_drain" }, { "EOC_BIOKIN_OVERCOME_PAIN_SWITCHER", "mom:biokinesis.biokin_overcome_pain_switcher" },
            { "EOC_BIOKIN_PAIN_INITIATE", "mom:biokinesis.biokin_pain_initiate" }, { "EOC_BIOKIN_PERFECTED_MOTION_DRAIN", "mom:biokinesis.biokin_perfected_motion_drain" }, { "EOC_BIOKIN_PERFECTED_MOTION_INITIATE", "mom:biokinesis.biokin_perfected_motion_initiate" },
            { "EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN", "mom:biokinesis.biokin_physical_enhance_drain" }, { "EOC_BIOKIN_PHYSICAL_ENHANCE_INITIATE", "mom:biokinesis.biokin_physical_enhance_initiate" }, { "EOC_BIOKIN_REFLEX_ENHANCE_DRAIN", "mom:biokinesis.biokin_reflex_enhance_drain" },
            { "EOC_BIOKIN_REFLEX_ENHANCE_INITIATE", "mom:biokinesis.biokin_reflex_enhance_initiate" }, { "EOC_BIOKIN_REMOVE_BREATHE_SKIN", "mom:biokinesis.biokin_remove_breathe_skin", "mom:biokinesis.biokin_remove_breathe_skin.can" },
            { "EOC_BIOKIN_REMOVE_CLIMATE_CONTROL", "mom:biokinesis.biokin_remove_climate_control", "mom:biokinesis.biokin_remove_climate_control.can" }, { "EOC_BIOKIN_REMOVE_COMBAT_DANCE", "mom:biokinesis.biokin_remove_combat_dance", "mom:biokinesis.biokin_remove_combat_dance.can" },
            { "EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY", "mom:biokinesis.biokin_remove_enhance_mobility", "mom:biokinesis.biokin_remove_enhance_mobility.can" }, { "EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION", "mom:biokinesis.biokin_remove_guided_evolution", "mom:biokinesis.biokin_remove_guided_evolution.can" },
            { "EOC_BIOKIN_REMOVE_HAMMERHAND", "mom:biokinesis.biokin_remove_hammerhand", "mom:biokinesis.biokin_remove_hammerhand.can" }, { "EOC_BIOKIN_REMOVE_HARDENED_SKIN", "mom:biokinesis.biokin_remove_hardened_skin", "mom:biokinesis.biokin_remove_hardened_skin.can" },
            { "EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE", "mom:biokinesis.biokin_remove_metabolism_enhance", "mom:biokinesis.biokin_remove_metabolism_enhance.can" }, { "EOC_BIOKIN_REMOVE_OVERCOME_PAIN", "mom:biokinesis.biokin_remove_overcome_pain", "mom:biokinesis.biokin_remove_overcome_pain.can" },
            { "EOC_BIOKIN_REMOVE_PERFECTED_MOTION", "mom:biokinesis.biokin_remove_perfected_motion", "mom:biokinesis.biokin_remove_perfected_motion.can" }, { "EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE", "mom:biokinesis.biokin_remove_physical_enhance", "mom:biokinesis.biokin_remove_physical_enhance.can" },
            { "EOC_BIOKIN_REMOVE_REFLEX_ENHANCE", "mom:biokinesis.biokin_remove_reflex_enhance", "mom:biokinesis.biokin_remove_reflex_enhance.can" }, { "EOC_BIOKIN_VITAMINOSIS", "mom:biokinesis.biokin_vitaminosis" }, { "EOC_BIOKIN_VITAMINOSIS_CALCIUM", "mom:biokinesis.biokin_vitaminosis_calcium" },
            { "EOC_BIOKIN_VITAMINOSIS_EXPERIENCE", "mom:biokinesis.biokin_vitaminosis_experience" }, { "EOC_BIOKIN_VITAMINOSIS_IRON", "mom:biokinesis.biokin_vitaminosis_iron" }, { "EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT", "mom:nether_attunement.biokin_vitaminosis_ongoing_nether_attunement" },
            { "EOC_BIOKIN_VITAMINOSIS_VITC", "mom:biokinesis.biokin_vitaminosis_vitc" }, { "EOC_CHANNEL_TELEPORTER_POWERS_WHILE_THE_HOUNDS_ARE_WATCHING", "mom:teleportation_gateways.channel_teleporter_powers_while_the_hounds_are_watching" },
            { "EOC_CHECK_NEAR_NETHER_CRYSTAL_EFFECTS", "mom:matrix_awakening.check_near_nether_crystal_effects" }, { "EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP", "mom:matrix_awakening.check_near_nether_crystal_followup" },
            { "EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP_2", "mom:matrix_awakening.check_near_nether_crystal_followup_2" }, { "EOC_CHECK_NEAR_NETHER_CRYSTAL_RECURRING", "mom:matrix_awakening.check_near_nether_crystal_recurring" },
            { "EOC_CLAIR_ASTRAL_PROJECTION_CANT_DO_THAT", "mom:clairsentience.clair_astral_projection_cant_do_that" }, { "EOC_CLAIR_ASTRAL_PROJECTION_DEACTIVATE", "mom:clairsentience.clair_astral_projection_deactivate" },
            { "EOC_CLAIR_ASTRAL_PROJECTION_DEACTIVATE_REMOVE_BODY", "mom:clairsentience.clair_astral_projection_deactivate_remove_body" }, { "EOC_CLAIR_ASTRAL_PROJECTION_INITIATE", "mom:clairsentience.clair_astral_projection_initiate" },
            { "EOC_CLAIR_ASTRAL_PROJECTION_INITIATE_POST_VEHICLE_CHECK", "mom:clairsentience.clair_astral_projection_initiate_post_vehicle_check" }, { "EOC_CLAIR_ASTRAL_PROJECTION_MOVEMENT_STAMINA", "mom:clairsentience.clair_astral_projection_movement_stamina" },
            { "EOC_CLAIR_ASTRAL_PROJECTION_NO_STAMINA_RETURN", "mom:clairsentience.clair_astral_projection_no_stamina_return" }, { "EOC_CLAIR_BETTER_SENSES_DRAIN", "mom:clairsentience.clair_better_senses_drain" }, { "EOC_CLAIR_BETTER_SENSES_INITIATE", "mom:clairsentience.clair_better_senses_initiate" },
            { "EOC_CLAIR_CLEAR_SIGHT_DRAIN", "mom:clairsentience.clair_clear_sight_drain" }, { "EOC_CLAIR_CLEAR_SIGHT_INITIATE", "mom:clairsentience.clair_clear_sight_initiate" }, { "EOC_CLAIR_CRAFTING_ADD_BLINDNESS_WHEN_CRAFTING", "mom:clairsentience.clair_crafting_add_blindness_when_crafting" },
            { "EOC_CLAIR_CRAFTING_REMOVE_BLINDNESS_WHEN_DONE_CRAFTING", "mom:clairsentience.clair_crafting_remove_blindness_when_done_crafting" }, { "EOC_CLAIR_CRAFT_BONUS_DRAIN", "mom:clairsentience.clair_craft_bonus_drain" },
            { "EOC_CLAIR_CRAFT_BONUS_INITIATE", "mom:clairsentience.clair_craft_bonus_initiate" }, { "EOC_CLAIR_CRAFT_BONUS_SWITCHER", "mom:clairsentience.clair_craft_bonus_switcher" }, { "EOC_CLAIR_DANGER_SENSE_DRAIN", "mom:clairsentience.clair_danger_sense_drain" },
            { "EOC_CLAIR_DANGER_SENSE_INITIATE", "mom:clairsentience.clair_danger_sense_initiate" }, { "EOC_CLAIR_DISCERN_WEAKNESS", "mom:clairsentience.clair_discern_weakness" }, { "EOC_CLAIR_DODGE_POWER_DRAIN", "mom:clairsentience.clair_dodge_power_drain" },
            { "EOC_CLAIR_DODGE_POWER_INITIATE", "mom:clairsentience.clair_dodge_power_initiate" }, { "EOC_CLAIR_EXAMINE_ITEM_DETECTION", "mom:clairsentience.clair_examine_item_detection" }, { "EOC_CLAIR_EXAMINE_ITEM_INITIATE", "mom:clairsentience.clair_examine_item_initiate" },
            { "EOC_CLAIR_GROUP_TACTICS_DRAIN", "mom:clairsentience.clair_group_tactics_drain" }, { "EOC_CLAIR_GROUP_TACTICS_INITIATE", "mom:clairsentience.clair_group_tactics_initiate" }, { "EOC_CLAIR_MATRIX_BOOST", "mom:clairsentience.clair_matrix_boost" },
            { "EOC_CLAIR_NIGHT_EYES_DRAIN", "mom:clairsentience.clair_night_eyes_drain" }, { "EOC_CLAIR_NIGHT_EYES_INITIATE", "mom:clairsentience.clair_night_eyes_initiate" }, { "EOC_CLAIR_RAD_SENSE", "mom:clairsentience.clair_rad_sense" },
            { "EOC_CLAIR_RAD_SENSE_OUTSIDE", "mom:clairsentience.clair_rad_sense_outside", "mom:clairsentience.clair_rad_sense_outside.can" }, { "EOC_CLAIR_RAD_SENSE_OUTSIDE_RECURRING", "mom:clairsentience.clair_rad_sense_outside_recurring" },
            { "EOC_CLAIR_RAD_SENSE_SELF", "mom:clairsentience.clair_rad_sense_self", "mom:clairsentience.clair_rad_sense_self.can" }, { "EOC_CLAIR_RAD_SENSE_SELF_REPORT", "mom:clairsentience.clair_rad_sense_self_report" },
            { "EOC_CLAIR_RAD_SENSE_SELF_REPORT_2", "mom:clairsentience.clair_rad_sense_self_report_2" }, { "EOC_CLAIR_RAD_SENSE_SELF_REPORT_3", "mom:clairsentience.clair_rad_sense_self_report_3" }, { "EOC_CLAIR_RAD_SENSE_SELF_REPORT_4", "mom:clairsentience.clair_rad_sense_self_report_4" },
            { "EOC_CLAIR_RAD_SENSE_SELF_REPORT_5", "mom:clairsentience.clair_rad_sense_self_report_5" }, { "EOC_CLAIR_RAD_SENSE_SELF_REPORT_6", "mom:clairsentience.clair_rad_sense_self_report_6" }, { "EOC_CLAIR_RANGED_ENHANCE_DRAIN", "mom:clairsentience.clair_ranged_enhance_drain" },
            { "EOC_CLAIR_RANGED_ENHANCE_INITIATE", "mom:clairsentience.clair_ranged_enhance_initiate" }, { "EOC_CLAIR_REMOVE_BETTER_SENSES", "mom:clairsentience.clair_remove_better_senses", "mom:clairsentience.clair_remove_better_senses.can" },
            { "EOC_CLAIR_REMOVE_CLEAR_SIGHT", "mom:clairsentience.clair_remove_clear_sight", "mom:clairsentience.clair_remove_clear_sight.can" }, { "EOC_CLAIR_REMOVE_CRAFT_BONUS", "mom:clairsentience.clair_remove_craft_bonus", "mom:clairsentience.clair_remove_craft_bonus.can" },
            { "EOC_CLAIR_REMOVE_DANGER_SENSE", "mom:clairsentience.clair_remove_danger_sense", "mom:clairsentience.clair_remove_danger_sense.can" }, { "EOC_CLAIR_REMOVE_DODGE_POWER", "mom:clairsentience.clair_remove_dodge_power", "mom:clairsentience.clair_remove_dodge_power.can" },
            { "EOC_CLAIR_REMOVE_GROUP_TACTICS", "mom:clairsentience.clair_remove_group_tactics", "mom:clairsentience.clair_remove_group_tactics.can" }, { "EOC_CLAIR_REMOVE_NIGHT_EYES", "mom:clairsentience.clair_remove_night_eyes", "mom:clairsentience.clair_remove_night_eyes.can" },
            { "EOC_CLAIR_REMOVE_RANGED_ENHANCE", "mom:clairsentience.clair_remove_ranged_enhance", "mom:clairsentience.clair_remove_ranged_enhance.can" }, { "EOC_CLAIR_REMOVE_SEE_AURAS", "mom:clairsentience.clair_remove_see_auras", "mom:clairsentience.clair_remove_see_auras.can" },
            { "EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES", "mom:clairsentience.clair_remove_sense_hostile_creatures", "mom:clairsentience.clair_remove_sense_hostile_creatures.can" },
            { "EOC_CLAIR_REMOVE_SPEED_READ", "mom:clairsentience.clair_remove_speed_read", "mom:clairsentience.clair_remove_speed_read.can" }, { "EOC_CLAIR_SEE_AURAS_DRAIN", "mom:clairsentience.clair_see_auras_drain" }, { "EOC_CLAIR_SEE_AURAS_INITIATE", "mom:clairsentience.clair_see_auras_initiate" },
            { "EOC_CLAIR_SENSE_HOSTILE_CREATURES_DRAIN", "mom:clairsentience.clair_sense_hostile_creatures_drain" }, { "EOC_CLAIR_SENSE_HOSTILE_CREATURES_INITIATE", "mom:clairsentience.clair_sense_hostile_creatures_initiate" },
            { "EOC_CLAIR_SPEED_READING_DRAIN", "mom:clairsentience.clair_speed_reading_drain" }, { "EOC_CLAIR_SPEED_READING_INITIATE", "mom:clairsentience.clair_speed_reading_initiate" },
            { "EOC_CONCENTRATION_CHECK_FOR_NETHER_ATTUNEMENT_BACKLASH", "mom:nether_attunement.concentration_check_for_nether_attunement_backlash" }, { "EOC_CONCENTRATION_FAILURE_REDUCE_FOCUS", "mom:psionic_maintenance.concentration_failure_reduce_focus" },
            { "EOC_CONCENTRATION_IN_NETHER_AREAS_ATTUNEMENT", "mom:nether_attunement.concentration_in_nether_areas_attunement" }, { "EOC_CONCENTRATION_LIMIT_INSTANT_UPDATER", "mom:psionic_maintenance.concentration_limit_instant_updater" },
            { "EOC_CONCENTRATION_SUCCESS_PROFICIENCY", "mom:psionic_maintenance.concentration_success_proficiency" }, { "EOC_CONCENTRATION_SUCCESS_PROFICIENCY_INT", "mom:psionic_maintenance.concentration_success_proficiency_int" },
            { "EOC_CONCENTRATION_SUCCESS_PROFICIENCY_MASTER", "mom:psionic_maintenance.concentration_success_proficiency_master" }, { "EOC_CONCENTRATION_SUCCESS_REDUCE_FOCUS", "mom:psionic_maintenance.concentration_success_reduce_focus" },
            { "EOC_CONCENTRATION_VS_LIMIT_CALCULATIONS", "mom:psionic_maintenance.concentration_vs_limit_calculations" }, { "EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", "mom:nether_attunement.caught_in_nether_weather", "mom:nether_attunement.caught_in_nether_weather" },
            { "EOC_CONDITION_HAS_MIND", "mom:telepathy.has_mind", "mom:telepathy.has_mind" }, { "EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT", "mom:psionic_maintenance.list_of_powers_cancelled_by_combat", "mom:psionic_maintenance.list_of_powers_cancelled_by_combat" },
            { "EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", "mom:psionic_maintenance.banned_effects_to_practice_concentration", "mom:psionic_maintenance.banned_effects_to_practice_concentration" },
            { "EOC_CONDITION_MONSTER_MAINTAINING_PSI_POWER", "mom:psionic_learning.monster_maintaining_psi_power", "mom:psionic_learning.monster_maintaining_psi_power" },
            { "EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", "mom:nether_attunement.near_nether_related_location", "mom:nether_attunement.near_nether_related_location" },
            { "EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", "mom:nether_attunement.spellcasting_finish_trait_and_school_list", "mom:nether_attunement.spellcasting_finish_trait_and_school_list" },
            { "EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", "mom:nether_attunement.you_are_in_nether_location", "mom:nether_attunement.you_are_in_nether_location" }, { "EOC_DEFENSE_MODE_BANDIT_ATTACK_ACTUAL", "mom:psionic_learning.defense_mode_bandit_attack_actual" },
            { "EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER_ACTUAL", "mom:psionic_learning.defense_mode_random_npc_robber_actual" }, { "EOC_DILATED_GATEWAY_ACTIVATE", "mom:teleportation_gateways.dilated_gateway_activate" },
            { "EOC_DRAIN_EFFECT_CHECK_EXTRA_ATTUNEMENT", "mom:nether_attunement.drain_effect_check_extra_attunement" }, { "EOC_DRAIN_EFFECT_CHECK_HEADACHE", "mom:nether_attunement.drain_effect_check_headache" },
            { "EOC_DRAIN_EFFECT_CHECK_HEALTH_CHANGE", "mom:nether_attunement.drain_effect_check_health_change" }, { "EOC_DRAIN_EFFECT_CHECK_NOSEBLEED", "mom:nether_attunement.drain_effect_check_nosebleed" }, { "EOC_DRAIN_EFFECT_CHECK_POWER_SURGE", "mom:nether_attunement.drain_effect_check_power_surge" },
            { "EOC_DRAIN_EFFECT_CHECK_SLEEPINESS", "mom:nether_attunement.drain_effect_check_sleepiness" }, { "EOC_DRAIN_EFFECT_CHECK_STAMINA_LOSS", "mom:nether_attunement.drain_effect_check_stamina_loss" },
            { "EOC_DRAIN_EFFECT_CHECK_TELEPORT_LOCK", "mom:teleportation_powers.drain_effect_check_teleport_lock" }, { "EOC_DRAIN_EFFECT_CHECK_WEAKNESS", "mom:nether_attunement.drain_effect_check_weakness" },
            { "EOC_DRINKING_NETHER_WATER_NIGHTMARES_GAIN", "mom:psionic_learning.drinking_nether_water_nightmares_gain" }, { "EOC_DRINKING_NETHER_WATER_NIGHTMARES_OCCUR", "mom:psionic_learning.drinking_nether_water_nightmares_occur" }, { "EOC_EATER_DRAIN", "mom:psionic_maintenance.eater_drain" },
            { "EOC_EATER_DRAIN_2", "mom:psionic_maintenance.eater_drain_2" }, { "EOC_EATER_DRAIN_3", "mom:psionic_maintenance.eater_drain_3" }, { "EOC_ELECTROKIN_HACKING_INTERFACE_DRAIN", "mom:electrokinesis.electrokin_hacking_interface_drain" },
            { "EOC_ELECTROKIN_HACKING_INTERFACE_INITIATE", "mom:electrokinesis.electrokin_hacking_interface_initiate" }, { "EOC_ELECTROKIN_HACKING_INTERFACE_SWITCHER", "mom:electrokinesis.electrokin_hacking_interface_switcher" },
            { "EOC_ELECTROKIN_HACKING_INTERFACE_UPDATER", "mom:electrokinesis.electrokin_hacking_interface_updater" }, { "EOC_ELECTROKIN_LIGHTNING_AURA_DRAIN", "mom:electrokinesis.electrokin_lightning_aura_drain" },
            { "EOC_ELECTROKIN_LIGHTNING_AURA_EFFECTS", "mom:electrokinesis.electrokin_lightning_aura_effects" }, { "EOC_ELECTROKIN_LIGHTNING_AURA_INITIATE", "mom:electrokinesis.electrokin_lightning_aura_initiate" }, { "EOC_ELECTROKIN_MELEE_ATTACKS_DRAIN", "mom:electrokinesis.electrokin_melee_attacks_drain" },
            { "EOC_ELECTROKIN_MELEE_ATTACKS_INITIATE", "mom:electrokinesis.electrokin_melee_attacks_initiate" }, { "EOC_ELECTROKIN_MONSTER_PARALYSIS", "mom:electrokinesis.electrokin_monster_paralysis" }, { "EOC_ELECTROKIN_PAIN_IMMUNE_OFF", "mom:electrokinesis.electrokin_pain_immune_off" },
            { "EOC_ELECTROKIN_PAIN_IMMUNE_ON", "mom:electrokinesis.electrokin_pain_immune_on" }, { "EOC_ELECTROKIN_PARALYSIS", "mom:electrokinesis.electrokin_paralysis" }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_DRAIN", "mom:electrokinesis.electrokin_personal_battery_drain" },
            { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT", "mom:electrokinesis.electrokin_personal_battery_effect" }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_AMMEND_ITEM_COUNT", "mom:electrokinesis.electrokin_personal_battery_effect_ammend_item_count" },
            { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_BEGIN", "mom:electrokinesis.electrokin_personal_battery_effect_begin" }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_GET_ITEM_COUNT", "mom:electrokinesis.electrokin_personal_battery_effect_get_item_count" },
            { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS", "mom:electrokinesis.electrokin_personal_battery_effect_power_items" }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS_DISTRIBUTION", "mom:electrokinesis.electrokin_personal_battery_effect_power_items_distribution" },
            { "EOC_ELECTROKIN_PERSONAL_BATTERY_GET_ITEM_COUNT_2", "mom:electrokinesis.electrokin_personal_battery_get_item_count_2" }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_INITIATE", "mom:electrokinesis.electrokin_personal_battery_initiate" },
            { "EOC_ELECTROKIN_PERSONAL_BATTERY_INITIATE_REAL", "mom:electrokinesis.electrokin_personal_battery_initiate_real" }, { "EOC_ELECTROKIN_REDUCE_PAIN_DRAIN", "mom:electrokinesis.electrokin_reduce_pain_drain" },
            { "EOC_ELECTROKIN_REDUCE_PAIN_INITIATE", "mom:electrokinesis.electrokin_reduce_pain_initiate" }, { "EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE", "mom:electrokinesis.electrokin_remove_hacking_interface", "mom:electrokinesis.electrokin_remove_hacking_interface.can" },
            { "EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE_REMOVE_ITEM", "mom:electrokinesis.electrokin_remove_hacking_interface_remove_item" }, { "EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA", "mom:electrokinesis.electrokin_remove_lightning_aura", "mom:electrokinesis.electrokin_remove_lightning_aura.can" },
            { "EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS", "mom:electrokinesis.electrokin_remove_melee_attacks", "mom:electrokinesis.electrokin_remove_melee_attacks.can" },
            { "EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY", "mom:electrokinesis.electrokin_remove_personal_battery", "mom:electrokinesis.electrokin_remove_personal_battery.can" },
            { "EOC_ELECTROKIN_REMOVE_REDUCE_PAIN", "mom:electrokinesis.electrokin_remove_reduce_pain", "mom:electrokinesis.electrokin_remove_reduce_pain.can" },
            { "EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY", "mom:electrokinesis.electrokin_remove_see_electricity", "mom:electrokinesis.electrokin_remove_see_electricity.can" },
            { "EOC_ELECTROKIN_REMOVE_SPEED_BOOST", "mom:electrokinesis.electrokin_remove_speed_boost", "mom:electrokinesis.electrokin_remove_speed_boost.can" }, { "EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES", "mom:electrokinesis.electrokin_remove_zap_enemies", "mom:electrokinesis.electrokin_remove_zap_enemies.can" },
            { "EOC_ELECTROKIN_ROBOT_INTERFACE", "mom:electrokinesis.electrokin_robot_interface" }, { "EOC_ELECTROKIN_SEE_ELECTRICITY_DRAIN", "mom:electrokinesis.electrokin_see_electricity_drain" }, { "EOC_ELECTROKIN_SEE_ELECTRICITY_INITIATE", "mom:electrokinesis.electrokin_see_electricity_initiate" },
            { "EOC_ELECTROKIN_SPEED_BOOST_DRAIN", "mom:electrokinesis.electrokin_speed_boost_drain" }, { "EOC_ELECTROKIN_SPEED_BOOST_INITIATE", "mom:electrokinesis.electrokin_speed_boost_initiate" }, { "EOC_ELECTROKIN_SPEED_BOOST_TARGET_CHECKER", "mom:electrokinesis.electrokin_speed_boost_target_checker" },
            { "EOC_ELECTROKIN_USE_ROBOT_INTERFACE", "mom:electrokinesis.electrokin_use_robot_interface" }, { "EOC_ELECTROKIN_USE_ROBOT_INTERFACE_ACTIVATE", "mom:electrokinesis.electrokin_use_robot_interface_activate" }, { "EOC_ELECTROKIN_ZAP_ENEMIES_DRAIN", "mom:electrokinesis.electrokin_zap_enemies_drain" },
            { "EOC_ELECTROKIN_ZAP_ENEMIES_INITIATE", "mom:electrokinesis.electrokin_zap_enemies_initiate" }, { "EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING", "mom:psionic_learning.electronkinetic_monster_power_draining" },
            { "EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_CHARACTER_CHECK", "mom:psionic_learning.electronkinetic_monster_power_draining_character_check" }, { "EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_ELECTROKINETIC_CHECK", "mom:electrokinesis.electronkinetic_monster_power_draining_electrokinetic_check" },
            { "EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_INV_RESULT", "mom:psionic_learning.electronkinetic_monster_power_draining_inv_result" }, { "EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_MONSTER_CHECK", "mom:psionic_learning.electronkinetic_monster_power_draining_monster_check" },
            { "EOC_ELECTRO_MATRIX_BOOST", "mom:electrokinesis.electro_matrix_boost" }, { "EOC_ELECTRO_OVERLOAD_ZAP", "mom:electrokinesis.electro_overload_zap" }, { "EOC_END_PSI_POWERS", "mom:psionic_maintenance.end_psi_powers" },
            { "EOC_END_PSI_POWERS_MAINTAINED", "mom:psionic_maintenance.end_psi_powers_maintained" }, { "EOC_END_PSI_POWERS_SPECIFIC", "mom:psionic_maintenance.end_psi_powers_specific" }, { "EOC_FEAR_PARALYZE", "mom:refugee_factions.fear_paralyze" },
            { "EOC_FEAR_PARALYZE1", "mom:psionic_learning.fear_paralyze1" }, { "EOC_FERAL_CRAZY_VITAKINETIC_INFLICT_LIGMA", "mom:vitakinesis.feral_crazy_vitakinetic_inflict_ligma" }, { "EOC_FERAL_CRAZY_VITAKINETIC_INFLICT_LIGMA_EXTREME", "mom:vitakinesis.feral_crazy_vitakinetic_inflict_ligma_extreme" },
            { "EOC_FERAL_TELEPORTER_TELEPORTION_TOUCH", "mom:teleportation_powers.feral_teleporter_teleportion_touch" }, { "EOC_FERAL_VITAKIN1_ENERVATING_TOUCH", "mom:vitakinesis.feral_vitakin1_enervating_touch" }, { "EOC_FERAL_VITAKIN2_ENERVATING_TOUCH", "mom:vitakinesis.feral_vitakin2_enervating_touch" },
            { "EOC_FERAL_VITAKIN3_ENERVATING_TOUCH", "mom:vitakinesis.feral_vitakin3_enervating_touch" }, { "EOC_FORCE_FIELD_GENERATOR_ACTIVATION", "mom:matrix_awakening.force_field_generator_activation" },
            { "EOC_FORCE_FIELD_GENERATOR_ACTIVATION_2", "mom:matrix_awakening.force_field_generator_activation_2" }, { "EOC_INTERSTICE_MOM_PHYSIOLOGY_REDUCES_POWER_COST", "mom:psionic_learning.interstice_mom_physiology_reduces_power_cost" },
            { "EOC_MINDOVERMATTER_PRE_COLD_TO_COLD", "mom:psionic_learning.mindovermatter_pre_cold_to_cold" }, { "EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_BACTERIAL_TO_CONJUNCTIVITIS_BACTERIAL", "mom:psionic_learning.mindovermatter_pre_conjunctivitis_bacterial_to_conjunctivitis_bacterial" },
            { "EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_VIRAL_TO_CONJUNCTIVITIS_VIRAL", "mom:psionic_learning.mindovermatter_pre_conjunctivitis_viral_to_conjunctivitis_viral" }, { "EOC_MINDOVERMATTER_PRE_FLU_TO_FLU", "mom:psionic_learning.mindovermatter_pre_flu_to_flu" },
            { "EOC_MOM_ABJURATION_STONE_EFFECTS", "mom:nether_attunement.abjuration_stone_effects" }, { "EOC_MOM_ABJURATION_STONE_SPELL_EFFECTS", "mom:nether_attunement.abjuration_stone_spell_effects" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_BIOKINETIC_CRYSTAL_CONSUME", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_biokinetic_crystal_consume" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_BIOKINETIC_CRYSTAL_CONSUME_RUN", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_biokinetic_crystal_consume_run" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_VITAKINETIC_CRYSTAL_CONSUME", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_vitakinetic_crystal_consume" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_VITAKINETIC_CRYSTAL_CONSUME_RUN", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_vitakinetic_crystal_consume_run" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_BIOKINETIC_CRYSTAL", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_biokinetic_crystal" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_BIOKINETIC_CRYSTAL_SELECTED", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_biokinetic_crystal_selected" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_VITAKINETIC_CRYSTAL", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_vitakinetic_crystal" },
            { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_VITAKINETIC_CRYSTAL_SELECTED", "mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_vitakinetic_crystal_selected" }, { "EOC_MOM_CASCADE_STONE_CONSEQUENCES", "mom:nether_attunement.cascade_stone_consequences" },
            { "EOC_MOM_CASCADE_STONE_EFFECTS", "mom:nether_attunement.cascade_stone_effects" }, { "EOC_MOM_CASCADE_STONE_POWER_BOOST", "mom:nether_attunement.cascade_stone_power_boost" }, { "EOC_MOM_CASCADE_STONE_WEAR_OFF", "mom:nether_attunement.cascade_stone_wear_off" },
            { "EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS", "mom:psionic_learning.dimensional_anchor_will_cancel_powers" }, { "EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS_ESCALATING_CHECKER", "mom:psionic_learning.mom_dimensional_anchor_will_cancel_powers_escalating_checker" },
            { "EOC_MOM_FIFTH_SUN_ON_SEEING_YRAX_APEIROHEDRON", "mom:psionic_learning.fifth_sun_on_seeing_yrax_apeirohedron" }, { "EOC_MOM_HOUND_SPEED_ADJUSTMENT", "mom:psionic_learning.hound_speed_adjustment" }, { "EOC_MOM_NO_EFFECT", "mom:pyrokinesis.no_effect", "mom:pyrokinesis.no_effect.can" },
            { "EOC_MOM_PREMONITION_QUIET_FARMSTEAD_WARNING", "mom:psionic_learning.premonition_quiet_farmstead_warning" }, { "EOC_MOM_PSYCHIC_VAMPIRE_HEAL_HP", "mom:vitakinesis.mom_psychic_vampire_heal_hp" }, { "EOC_MOM_PSYCHIC_VAMPIRE_TELEPATHY", "mom:telepathy.psychic_vampire_telepathy" },
            { "EOC_MOM_PSYCHIC_VAMPIRE_VITAKINESIS", "mom:vitakinesis.mom_psychic_vampire_vitakinesis" }, { "EOC_MOM_SI_POST_TELEPORT_FOLLOWUP", "mom:teleportation_powers.si_post_teleport_followup" },
            { "EOC_MOM_SI_PRE_TELEPORT_LOCATION_CHECKING", "mom:teleportation_powers.si_pre_teleport_location_checking" }, { "EOC_MOM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", "mom:teleportation_powers.si_pre_teleport_post_teleport_followup" },
            { "EOC_MOM_SI_PRE_TELEPORT_POWER_CHECKING", "mom:teleportation_powers.si_pre_teleport_power_checking" }, { "EOC_MOM_TELEPORTING_IN_PORTAL_STORM_DUNGEON", "mom:teleportation_gateways.mom_teleporting_in_portal_storm_dungeon" },
            { "EOC_MOM_TELEPORTING_PHASING_IN_PORTAL_STORM_DUNGEON", "mom:teleportation_gateways.mom_teleporting_phasing_in_portal_storm_dungeon" }, { "EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_CHECK", "mom:psionic_learning.xe_noetic_range_booster_active_check" },
            { "EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_HEADACHES_AND_FEVER", "mom:psionic_learning.xe_noetic_range_booster_active_headaches_and_fever" }, { "EOC_MOM_XE_NOETIC_RANGE_BOOSTER_POSSESSION_HEADACHES_AND_FEVER", "mom:psionic_learning.xe_noetic_range_booster_possession_headaches_and_fever" },
            { "EOC_MOM_XE_TORPOR_ENDS_POWERS", "mom:psionic_learning.xe_torpor_ends_powers" }, { "EOC_MONSTER_APPLY_OBSCURITY", "mom:telepathy.monster_apply_obscurity" }, { "EOC_MoM_AEA_BLOOD_PURGE", "mom:vitakinesis.mom_aea_blood_purge" }, { "EOC_MoM_AEA_FEAR_AURA", "mom:psionic_learning.aea_fear_aura" },
            { "EOC_MoM_AEA_INTENSIFY_NEARBY_FLAMES", "mom:psionic_learning.aea_intensify_nearby_flames" }, { "EOC_MoM_AEA_INTENSIFY_NEARBY_FLAMES_ACTION", "mom:psionic_learning.aea_intensify_nearby_flames_action" }, { "EOC_NETHER_ATTENTION_NIGHTMARES", "mom:psionic_maintenance.nether_attention_nightmares" },
            { "EOC_NETHER_ATTUNEMENT_BOOST", "mom:nether_attunement.boost" }, { "EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK", "mom:nether_attunement.feedback_check" }, { "EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK_CONCENTRATION", "mom:nether_attunement.feedback_check_concentration" },
            { "EOC_NETHER_ATTUNEMENT_MUTATION_GAINER", "mom:nether_attunement.mutation_gainer" }, { "EOC_NETHER_CONDUIT_VALUE_DECREASER", "mom:nether_attunement.nether_conduit_value_decreaser" }, { "EOC_NETHER_CONDUIT_VALUE_INCREASER", "mom:nether_attunement.nether_conduit_value_increaser" },
            { "EOC_NETHER_CONDUIT_VALUE_INCREASER_2", "mom:nether_attunement.nether_conduit_value_increaser_2" }, { "EOC_NETHER_EFFECT_APPLY_TELEPORT_MISJUMP", "mom:teleportation_gateways.nether_effect_apply_teleport_misjump" },
            { "EOC_NETHER_EFFECT_CHECK_ATTENUATION", "mom:nether_attunement.nether_effect_check_attenuation" }, { "EOC_NETHER_EFFECT_CHECK_ATTUNEMENT_RAISING_EFFECT", "mom:nether_attunement.nether_effect_check_attunement_raising_effect" },
            { "EOC_NETHER_EFFECT_CHECK_BIOKIN_METABOLIC_INVERSION", "mom:biokinesis.nether_effect_check_biokin_metabolic_inversion" }, { "EOC_NETHER_EFFECT_CHECK_BREATHING", "mom:nether_attunement.nether_effect_check_breathing" },
            { "EOC_NETHER_EFFECT_CHECK_CLAIR_BLURRED_SIGHT", "mom:clairsentience.nether_effect_check_clair_blurred_sight" }, { "EOC_NETHER_EFFECT_CHECK_COLD_WIND", "mom:nether_attunement.nether_effect_check_cold_wind" },
            { "EOC_NETHER_EFFECT_CHECK_ELECTROKINETIC_POWER_DRAIN", "mom:electrokinesis.nether_effect_check_electrokinetic_power_drain" }, { "EOC_NETHER_EFFECT_CHECK_EXTRA_KCAL", "mom:nether_attunement.nether_effect_check_extra_kcal" },
            { "EOC_NETHER_EFFECT_CHECK_FEEDBACK", "mom:nether_attunement.nether_effect_check_feedback" }, { "EOC_NETHER_EFFECT_CHECK_FORCE_WAVE", "mom:nether_attunement.nether_effect_check_force_wave" }, { "EOC_NETHER_EFFECT_CHECK_HALLUCINATIONS", "mom:nether_attunement.nether_effect_check_hallucinations" },
            { "EOC_NETHER_EFFECT_CHECK_MINDSHOCK_STUN", "mom:nether_attunement.nether_effect_check_mindshock_stun" }, { "EOC_NETHER_EFFECT_CHECK_MUTATION", "mom:nether_attunement.nether_effect_check_mutation" },
            { "EOC_NETHER_EFFECT_CHECK_NETHER_LIGHTNING", "mom:nether_attunement.nether_effect_check_nether_lightning" }, { "EOC_NETHER_EFFECT_CHECK_NO_PSIONICS", "mom:nether_attunement.nether_effect_check_no_psionics" },
            { "EOC_NETHER_EFFECT_CHECK_OBSERVED", "mom:nether_attunement.nether_effect_check_observed" }, { "EOC_NETHER_EFFECT_CHECK_PHOTOKIN_EMP", "mom:photokinesis.nether_effect_check_photokin_emp" }, { "EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FEVER", "mom:pyrokinesis.nether_effect_check_pyrokinetic_fever" },
            { "EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FOG", "mom:pyrokinesis.nether_effect_check_pyrokinetic_fog" }, { "EOC_NETHER_EFFECT_CHECK_RIFT", "mom:nether_attunement.nether_effect_check_rift" }, { "EOC_NETHER_EFFECT_CHECK_SUMMON_HOUNDS", "mom:teleportation_gateways.nether_effect_check_summon_hounds" },
            { "EOC_NETHER_EFFECT_CHECK_TELEPORTATION_INCORPOREALITY", "mom:teleportation_powers.nether_effect_check_teleportation_incorporeality" }, { "EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP", "mom:teleportation_gateways.nether_effect_check_teleport_misjump" },
            { "EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP_APPLY_HOUNDS", "mom:teleportation_gateways.nether_effect_check_teleport_misjump_apply_hounds" }, { "EOC_NETHER_EFFECT_CHECK_TEMPORARY_TEAR_IN_REALITY", "mom:nether_attunement.nether_effect_check_temporary_tear_in_reality" },
            { "EOC_NETHER_EFFECT_CHECK_VOMIT", "mom:nether_attunement.nether_effect_check_vomit" }, { "EOC_NETHER_EFFECT_CHECK_WEARINESS_EXTRA_CALORIE_EFFECT", "mom:psionic_maintenance.nether_effect_check_weariness_extra_calorie_effect" },
            { "EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN", "mom:electrokinesis.nether_effect_electrokinetic_power_drain" }, { "EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN_ACTIVE", "mom:electrokinesis.nether_effect_electrokinetic_power_drain_active" },
            { "EOC_NULL_BREAK_CONCENTRATION", "mom:psionic_maintenance.null_break_concentration" }, { "EOC_NULL_BREAK_CONCENTRATION_2", "mom:psionic_maintenance.null_break_concentration_2" }, { "EOC_NULL_BREAK_CONCENTRATION_3", "mom:psionic_maintenance.null_break_concentration_3" },
            { "EOC_OBSERVED_EFFECT_HEARING_SOUNDS", "mom:psionic_learning.observed_effect_hearing_sounds" }, { "EOC_OBSERVED_SIDE_EFFECTS", "mom:matrix_awakening.observed_side_effects" }, { "EOC_OBSIDIAN_RING_COMPUTER_BIOKINESIS_DIALOGUE", "mom:biokinesis.obsidian_ring_computer_biokinesis_dialogue" },
            { "EOC_OBSIDIAN_RING_COMPUTER_CLAIRSENTIENT_DIALOGUE", "mom:teleportation_gateways.obsidian_ring_computer_clairsentient_dialogue" }, { "EOC_OBSIDIAN_RING_COMPUTER_TELEPATH_DIALOGUE", "mom:teleportation_gateways.obsidian_ring_computer_telepath_dialogue" },
            { "EOC_OBSIDIAN_RING_COMPUTER_TELEPORTER_DIALOGUE", "mom:teleportation_gateways.obsidian_ring_computer_teleporter_dialogue" }, { "EOC_OBSIDIAN_RING_COMPUTER_VITAKINESIS_DIALOGUE", "mom:vitakinesis.obsidian_ring_computer_vitakinesis_dialogue" },
            { "EOC_OLD_GUARD_ASSASSIN", "mom:refugee_factions.old_guard_assassin" }, { "EOC_OLD_GUARD_ASSASSIN_ACTUAL_FAR", "mom:psionic_learning.old_guard_assassin_actual_far" }, { "EOC_OLD_GUARD_ASSASSIN_ACTUAL_NEAR", "mom:psionic_learning.old_guard_assassin_actual_near" },
            { "EOC_OLD_GUARD_ASSASSIN_PREMONITION", "mom:psionic_learning.old_guard_assassin_premonition" }, { "EOC_PERFECTED_MOTION_WATER_RUN", "mom:biokinesis.perfected_motion_water_run" }, { "EOC_PERFECTED_MOTION_WATER_RUN_CONTINUANCE", "mom:biokinesis.perfected_motion_water_run_continuance" },
            { "EOC_PERK_BURNING_BRIGHT_ATTUNEMENT_MAINTAINED", "mom:nether_attunement.perk_burning_bright_attunement_maintained" }, { "EOC_PERK_BURNING_BRIGHT_CHANNELING_FINISH_RAISE_ATTUNEMENT", "mom:nether_attunement.perk_burning_bright_channeling_finish_raise_attunement" },
            { "EOC_PERK_BURNING_BRIGHT_RAISE_ATTUNEMENT", "mom:nether_attunement.perk_burning_bright_raise_attunement" }, { "EOC_PERK_IN_THE_ZONE_ACTUAL_COST_ADJUSTMENT", "mom:psionic_learning.perk_in_the_zone_actual_cost_adjustment" },
            { "EOC_PERK_IN_THE_ZONE_ADD_EFFECT_TRIGGER", "mom:nether_attunement.perk_in_the_zone_add_effect_trigger" }, { "EOC_PERK_IN_THE_ZONE_REMOVE_EFFECT_TRIGGER", "mom:nether_attunement.perk_in_the_zone_remove_effect_trigger" },
            { "EOC_PERK_MIND_CRY_TAKE_DAMAGE", "mom:psionic_learning.perk_mind_cry_take_damage" }, { "EOC_PERK_PHOENIX_RISING", "mom:psionic_maintenance.perk_phoenix_rising" }, { "EOC_PHOTOKINETIC_STERILIZE_FOODS", "mom:photokinesis.photokinetic_sterilize_foods" },
            { "EOC_PHOTOKINETIC_STERILIZE_FOODS_PREP", "mom:photokinesis.photokinetic_sterilize_foods_prep" }, { "EOC_PHOTOKIN_BLINDING_GLARE_DRAIN", "mom:photokinesis.photokin_blinding_glare_drain" }, { "EOC_PHOTOKIN_BLINDING_GLARE_INITIATE", "mom:photokinesis.photokin_blinding_glare_initiate" },
            { "EOC_PHOTOKIN_CAMOUFLAGE_DRAIN", "mom:photokinesis.photokin_camouflage_drain" }, { "EOC_PHOTOKIN_CAMOUFLAGE_INITIATE", "mom:photokinesis.photokin_camouflage_initiate" }, { "EOC_PHOTOKIN_CREATE_LIGHT_SWITCH", "mom:photokinesis.photokin_create_light_switch" },
            { "EOC_PHOTOKIN_DODGE_CANCEL_ATTACKED", "mom:photokinesis.photokin_dodge_cancel_attacked" }, { "EOC_PHOTOKIN_HIDE_UGLY_DRAIN", "mom:photokinesis.photokin_hide_ugly_drain" }, { "EOC_PHOTOKIN_HIDE_UGLY_GRANT_GODCO_VARS", "mom:photokinesis.photokin_hide_ugly_grant_godco_vars" },
            { "EOC_PHOTOKIN_HIDE_UGLY_INITIATE", "mom:photokinesis.photokin_hide_ugly_initiate" }, { "EOC_PHOTOKIN_HIDE_UGLY_REMOVE_GODCO_VARS", "mom:photokinesis.photokin_hide_ugly_remove_godco_vars" }, { "EOC_PHOTOKIN_INVISIBILITY_CANCEL_RUN", "mom:photokinesis.photokin_invisibility_cancel_run" },
            { "EOC_PHOTOKIN_INVISIBILITY_CANCEL_WALK", "mom:photokinesis.photokin_invisibility_cancel_walk" }, { "EOC_PHOTOKIN_INVISIBILITY_DRAIN", "mom:photokinesis.photokin_invisibility_drain" }, { "EOC_PHOTOKIN_INVISIBILITY_INITIATE", "mom:photokinesis.photokin_invisibility_initiate" },
            { "EOC_PHOTOKIN_LIGHT_ARMY_CONTINUING_CHECK", "mom:photokinesis.photokin_light_army_continuing_check" }, { "EOC_PHOTOKIN_LIGHT_ARMY_DISAPPEAR_MONSTERS", "mom:photokinesis.photokin_light_army_disappear_monsters" }, { "EOC_PHOTOKIN_LIGHT_ARMY_DRAIN", "mom:photokinesis.photokin_light_army_drain" },
            { "EOC_PHOTOKIN_LIGHT_ARMY_INITIATE", "mom:photokinesis.photokin_light_army_initiate" }, { "EOC_PHOTOKIN_LIGHT_DODGE_DRAIN", "mom:photokinesis.photokin_light_dodge_drain" }, { "EOC_PHOTOKIN_LIGHT_DODGE_INITIATE", "mom:photokinesis.photokin_light_dodge_initiate" },
            { "EOC_PHOTOKIN_LIGHT_LOCAL_DRAIN", "mom:photokinesis.photokin_light_local_drain" }, { "EOC_PHOTOKIN_LIGHT_LOCAL_INITIATE", "mom:photokinesis.photokin_light_local_initiate" }, { "EOC_PHOTOKIN_LIGHT_UP_ENEMY_TARGET", "mom:photokinesis.photokin_light_up_enemy_target" },
            { "EOC_PHOTOKIN_RADIATION_STERILIZATION_COST", "mom:photokinesis.photokin_radiation_sterilization_cost" }, { "EOC_PHOTOKIN_RADIO_DRAIN", "mom:photokinesis.photokin_radio_drain" }, { "EOC_PHOTOKIN_RADIO_INITIATE", "mom:photokinesis.photokin_radio_initiate" },
            { "EOC_PHOTOKIN_RAD_IMMUNITY_DRAIN", "mom:photokinesis.photokin_rad_immunity_drain" }, { "EOC_PHOTOKIN_RAD_IMMUNITY_INITIATE", "mom:photokinesis.photokin_rad_immunity_initiate" },
            { "EOC_PHOTOKIN_REMOVE_BLINDING_GLARE", "mom:photokinesis.photokin_remove_blinding_glare", "mom:photokinesis.photokin_remove_blinding_glare.can" }, { "EOC_PHOTOKIN_REMOVE_CAMOUFLAGE", "mom:photokinesis.photokin_remove_camouflage", "mom:photokinesis.photokin_remove_camouflage.can" },
            { "EOC_PHOTOKIN_REMOVE_HIDE_UGLY", "mom:photokinesis.photokin_remove_hide_ugly", "mom:photokinesis.photokin_remove_hide_ugly.can" }, { "EOC_PHOTOKIN_REMOVE_INVISIBILITY", "mom:photokinesis.photokin_remove_invisibility", "mom:photokinesis.photokin_remove_invisibility.can" },
            { "EOC_PHOTOKIN_REMOVE_INVISIBILITY_MELEE_CHARACTER", "mom:photokinesis.photokin_remove_invisibility_melee_character" }, { "EOC_PHOTOKIN_REMOVE_INVISIBILITY_MELEE_MONSTER", "mom:photokinesis.photokin_remove_invisibility_melee_monster" },
            { "EOC_PHOTOKIN_REMOVE_LIGHT_ARMY", "mom:photokinesis.photokin_remove_light_army" }, { "EOC_PHOTOKIN_REMOVE_LIGHT_DODGE", "mom:photokinesis.photokin_remove_light_dodge", "mom:photokinesis.photokin_remove_light_dodge.can" },
            { "EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL", "mom:photokinesis.photokin_remove_light_local", "mom:photokinesis.photokin_remove_light_local.can" }, { "EOC_PHOTOKIN_REMOVE_RADIO", "mom:photokinesis.photokin_remove_radio", "mom:photokinesis.photokin_remove_radio.can" },
            { "EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY", "mom:photokinesis.photokin_remove_rad_immunity", "mom:photokinesis.photokin_remove_rad_immunity.can" }, { "EOC_PHOTO_MATRIX_BOOST", "mom:photokinesis.photo_matrix_boost" },
            { "EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", "mom:portal_storm.condition_flag_portal_proof", "mom:portal_storm.condition_flag_portal_proof" }, { "EOC_POWERS_IN_NETHER_CHECK_BIOKINESIS", "mom:biokinesis.powers_in_nether_check_biokinesis" },
            { "EOC_POWERS_IN_NETHER_CHECK_BIOKINESIS_2", "mom:biokinesis.powers_in_nether_check_biokinesis_2" }, { "EOC_POWERS_IN_NETHER_CHECK_CLAIRSENTIENCE", "mom:clairsentience.powers_in_nether_check_clairsentience" },
            { "EOC_POWERS_IN_NETHER_CHECK_CLAIRSENTIENCE_2", "mom:clairsentience.powers_in_nether_check_clairsentience_2" }, { "EOC_POWERS_IN_NETHER_CHECK_ELECTROKINESIS", "mom:electrokinesis.powers_in_nether_check_electrokinesis" },
            { "EOC_POWERS_IN_NETHER_CHECK_ELECTROKINESIS_2", "mom:electrokinesis.powers_in_nether_check_electrokinesis_2" }, { "EOC_POWERS_IN_NETHER_CHECK_PHOTOKINESIS", "mom:photokinesis.powers_in_nether_check_photokinesis" },
            { "EOC_POWERS_IN_NETHER_CHECK_PHOTOKINESIS_2", "mom:photokinesis.powers_in_nether_check_photokinesis_2" }, { "EOC_POWERS_IN_NETHER_CHECK_PYROKINESIS", "mom:pyrokinesis.powers_in_nether_check_pyrokinesis" },
            { "EOC_POWERS_IN_NETHER_CHECK_PYROKINESIS_2", "mom:pyrokinesis.powers_in_nether_check_pyrokinesis_2" }, { "EOC_POWERS_IN_NETHER_CHECK_TELEKINESIS", "mom:telekinesis.powers_in_nether_check_telekinesis" },
            { "EOC_POWERS_IN_NETHER_CHECK_TELEKINESIS_2", "mom:telekinesis.powers_in_nether_check_telekinesis_2" }, { "EOC_POWERS_IN_NETHER_CHECK_TELEPATHY", "mom:telepathy.powers_in_nether_check_telepathy" }, { "EOC_POWERS_IN_NETHER_CHECK_TELEPATHY_2", "mom:telepathy.powers_in_nether_check_telepathy_2" },
            { "EOC_POWERS_IN_NETHER_CHECK_TELEPORTATION", "mom:teleportation_powers.powers_in_nether_check_teleportation" }, { "EOC_POWERS_IN_NETHER_CHECK_TELEPORTATION_2", "mom:teleportation_powers.powers_in_nether_check_teleportation_2" },
            { "EOC_POWERS_IN_NETHER_CHECK_VITAKINESIS", "mom:vitakinesis.powers_in_nether_check_vitakinesis" }, { "EOC_POWERS_IN_NETHER_CHECK_VITAKINESIS_2", "mom:vitakinesis.powers_in_nether_check_vitakinesis_2" },
            { "EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", "mom:matrix_awakening.powers_in_nether_holding_matrix_crystal_warning" }, { "EOC_POWERS_IN_NETHER_LOCATION_CHECKER", "mom:psionic_learning.powers_in_nether_location_checker" },
            { "EOC_POWERS_IN_NETHER_LOCATION_CHECKER_IN_NETHER_2", "mom:psionic_learning.powers_in_nether_location_checker_in_nether_2" }, { "EOC_POWERS_IN_NETHER_LOCATION_CHECKER_IN_NETHER_3", "mom:psionic_learning.powers_in_nether_location_checker_in_nether_3" },
            { "EOC_POWERS_IN_NETHER_LOCATION_CHECKER_NEAR_NETHER_2", "mom:psionic_learning.powers_in_nether_location_checker_near_nether_2" }, { "EOC_POWERS_IN_NETHER_LOCATION_CHECKER_NEAR_NETHER_3", "mom:psionic_learning.powers_in_nether_location_checker_near_nether_3" },
            { "EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", "mom:matrix_awakening.powers_in_nether_not_holding_matrix_crystal_warning" }, { "EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", "mom:psionic_maintenance.power_maintenance_concentration_check" },
            { "EOC_POWER_MAINTENANCE_MINUS_ONE", "mom:psionic_maintenance.power_maintenance_minus_one" }, { "EOC_POWER_MAINTENANCE_PLUS_ONE", "mom:psionic_maintenance.power_maintenance_plus_one" }, { "EOC_POWER_TOGGLE_REMOVE_EFFECTS", "mom:psionic_maintenance.power_toggle_remove_effects" },
            { "EOC_PSIONICS_BIOKINETIC_CHANNELING_FAILURE", "mom:biokinesis.psionics_biokinetic_channeling_failure" }, { "EOC_PSIONICS_CHANNEL_COSTS_FOCUS", "mom:psionic_maintenance.psionics_channel_costs_focus" },
            { "EOC_PSIONICS_CHANNEL_MAINTENANCE_CHECK", "mom:psionic_maintenance.psionics_channel_maintenance_check" }, { "EOC_PSIONICS_CLAIRSENTIENT_CHANNELING_FAILURE", "mom:clairsentience.psionics_clairsentient_channeling_failure" },
            { "EOC_PSIONICS_CONCENTRATION_EFFECT_GAIN_CHECK", "mom:psionic_maintenance.psionics_concentration_effect_gain_check" }, { "EOC_PSIONICS_ELECTROKINETIC_CHANNELING_FAILURE", "mom:electrokinesis.psionics_electrokinetic_channeling_failure" },
            { "EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT", "mom:nether_attunement.psionics_gain_nether_attunement" }, { "EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", "mom:nether_attunement.psionics_gain_nether_attunement_2" },
            { "EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_SCALING_CHECK", "mom:nether_attunement.psionics_gain_nether_attunement_scaling_check" }, { "EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_TORRENTIAL_active", "mom:nether_attunement.psionics_gain_nether_attunement_torrential_active" },
            { "EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_TORRENTIAL_maintenance", "mom:nether_attunement.psionics_gain_nether_attunement_torrential_maintenance" }, { "EOC_PSIONICS_INITIAL_KCAL_COST", "mom:psionic_maintenance.psionics_initial_kcal_cost" },
            { "EOC_PSIONICS_KCAL_COST", "mom:psionic_maintenance.psionics_kcal_cost" }, { "EOC_PSIONICS_METAPHYSICS_SKILL_EXP_FAILURE", "mom:psionic_learning.psionics_metaphysics_skill_exp_failure" },
            { "EOC_PSIONICS_METAPHYSICS_SKILL_EXP_SUCCESS", "mom:psionic_learning.psionics_metaphysics_skill_exp_success" }, { "EOC_PSIONICS_NETHER_AREA_ATTENTION_CHECK", "mom:nether_attunement.psionics_nether_area_attention_check" },
            { "EOC_PSIONICS_NETHER_AREA_CHECK", "mom:nether_attunement.psionics_nether_area_check" }, { "EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", "mom:nether_attunement.psionics_nether_attunement_consequences" },
            { "EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_CHECK_EXTENDED", "mom:nether_attunement.psionics_nether_attunement_consequences_check_extended" }, { "EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_CHECK_EXTENDED_2", "mom:nether_attunement.psionics_nether_attunement_consequences_check_extended_2" },
            { "EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_SETUP", "mom:nether_attunement.psionics_nether_attunement_consequences_setup" }, { "EOC_PSIONICS_PHOTOKINETIC_CHANNELING_FAILURE", "mom:photokinesis.psionics_photokinetic_channeling_failure" },
            { "EOC_PSIONICS_PSI_NEUTRALIZED_ENDS_ALL_POWERS", "mom:psionic_learning.psionics_psi_neutralized_ends_all_powers" }, { "EOC_PSIONICS_PYROKINETIC_CHANNELING_FAILURE", "mom:pyrokinesis.psionics_pyrokinetic_channeling_failure" },
            { "EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST", "mom:nether_attunement.psionics_set_nether_attunement_boost" }, { "EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST_2", "mom:nether_attunement.psionics_set_nether_attunement_boost_2" },
            { "EOC_PSIONICS_TELEKINETIC_CHANNELING_FAILURE", "mom:telekinesis.psionics_telekinetic_channeling_failure" }, { "EOC_PSIONICS_TELEPATH_CHANNELING_FAILURE", "mom:telepathy.psionics_telepath_channeling_failure" },
            { "EOC_PSIONICS_TELEPORTER_CHANNELING_FAILURE", "mom:teleportation_powers.psionics_teleporter_channeling_failure" }, { "EOC_PSIONICS_VITAKINETIC_CHANNELING_FAILURE", "mom:vitakinesis.psionics_vitakinetic_channeling_failure" },
            { "EOC_PSI_EXTENDED_CHANNELING", "mom:psionic_maintenance.psi_extended_channeling" }, { "EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT", "mom:nether_attunement.psi_gain_nether_attunement_achievement" },
            { "EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT_FURTHER_CHECKS", "mom:nether_attunement.psi_gain_nether_attunement_achievement_further_checks" }, { "EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", "mom:psionic_maintenance.psi_maintenance_calorie_cost_calculator" },
            { "EOC_PSI_NETHER_ATTUNEMENT_PERIODIC_ADJUSTMENT", "mom:nether_attunement.psi_nether_attunement_periodic_adjustment" }, { "EOC_PSI_NO_COMBAT_POWER_CHARACTER_DAMAGE_CHECK", "mom:psionic_maintenance.psi_no_combat_power_character_damage_check" },
            { "EOC_PSI_NO_COMBAT_POWER_CHARACTER_DAMAGE_CHECK_2", "mom:psionic_maintenance.psi_no_combat_power_character_damage_check_2" }, { "EOC_PSI_NO_COMBAT_POWER_MONSTER_DAMAGE_CHECK", "mom:psionic_maintenance.psi_no_combat_power_monster_damage_check" },
            { "EOC_PSI_NO_COMBAT_POWER_MONSTER_DAMAGE_CHECK_2", "mom:psionic_maintenance.psi_no_combat_power_monster_damage_check_2" }, { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT", "mom:teleportation_gateways.psi_transporter_remote_teleport" },
            { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_BEEP", "mom:teleportation_gateways.psi_transporter_remote_teleport_beep" }, { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport" },
            { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no.can" },
            { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO_2", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_no_2" },
            { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes.can" },
            { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES_2", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes_2" }, { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES_3", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport_yes_3" },
            { "EOC_PSYSHIELD_PARTIAL_EFFECT_GRANTER", "mom:psionic_maintenance.psyshield_partial_effect_granter" }, { "EOC_PYROKIN_BLAZING_AURA_DRAIN", "mom:pyrokinesis.pyrokin_blazing_aura_drain" }, { "EOC_PYROKIN_BLAZING_AURA_INITIATE", "mom:pyrokinesis.pyrokin_blazing_aura_initiate" },
            { "EOC_PYROKIN_CALL_FLAME_DRAIN", "mom:pyrokinesis.pyrokin_call_flame_drain" }, { "EOC_PYROKIN_CALL_FLAME_GRANT_ITEM", "mom:pyrokinesis.pyrokin_call_flame_grant_item" }, { "EOC_PYROKIN_CALL_FLAME_GRANT_ITEM_2", "mom:pyrokinesis.pyrokin_call_flame_grant_item_2" },
            { "EOC_PYROKIN_CALL_FLAME_GRANT_ITEM_3", "mom:pyrokinesis.pyrokin_call_flame_grant_item_3" }, { "EOC_PYROKIN_CALL_FLAME_INITIATE", "mom:pyrokinesis.pyrokin_call_flame_initiate" },
            { "EOC_PYROKIN_CAUTERIZE_BODY", "mom:pyrokinesis.pyrokin_cauterize_body", "mom:pyrokinesis.pyrokin_cauterize_body.can" }, { "EOC_PYROKIN_CAUTERIZE_BODY_2", "mom:pyrokinesis.pyrokin_cauterize_body_2" },
            { "EOC_PYROKIN_CAUTERIZE_HEAD", "mom:pyrokinesis.pyrokin_cauterize_head", "mom:pyrokinesis.pyrokin_cauterize_head.can" }, { "EOC_PYROKIN_CAUTERIZE_HEAD_2", "mom:pyrokinesis.pyrokin_cauterize_head_2" },
            { "EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_head_infection_check" }, { "EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK_CHECK_2", "mom:pyrokinesis.pyrokin_cauterize_head_infection_check_check_2" },
            { "EOC_PYROKIN_CAUTERIZE_LEFT_ARM", "mom:pyrokinesis.pyrokin_cauterize_left_arm", "mom:pyrokinesis.pyrokin_cauterize_left_arm.can" }, { "EOC_PYROKIN_CAUTERIZE_LEFT_ARM_2", "mom:pyrokinesis.pyrokin_cauterize_left_arm_2" },
            { "EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_left_arm_infection_check" }, { "EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK_2", "mom:pyrokinesis.pyrokin_cauterize_left_arm_infection_check_2" },
            { "EOC_PYROKIN_CAUTERIZE_LEFT_LEG", "mom:pyrokinesis.pyrokin_cauterize_left_leg", "mom:pyrokinesis.pyrokin_cauterize_left_leg.can" }, { "EOC_PYROKIN_CAUTERIZE_LEFT_LEG_2", "mom:pyrokinesis.pyrokin_cauterize_left_leg_2" },
            { "EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_left_leg_infection_check" }, { "EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK_2", "mom:pyrokinesis.pyrokin_cauterize_left_leg_infection_check_2" },
            { "EOC_PYROKIN_CAUTERIZE_RIGHT_ARM", "mom:pyrokinesis.pyrokin_cauterize_right_arm", "mom:pyrokinesis.pyrokin_cauterize_right_arm.can" }, { "EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_2", "mom:pyrokinesis.pyrokin_cauterize_right_arm_2" },
            { "EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_right_arm_infection_check" }, { "EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK_2", "mom:pyrokinesis.pyrokin_cauterize_right_arm_infection_check_2" },
            { "EOC_PYROKIN_CAUTERIZE_RIGHT_LEG", "mom:pyrokinesis.pyrokin_cauterize_right_leg", "mom:pyrokinesis.pyrokin_cauterize_right_leg.can" }, { "EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_2", "mom:pyrokinesis.pyrokin_cauterize_right_leg_2" },
            { "EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_right_leg_infection_check" }, { "EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK_2", "mom:pyrokinesis.pyrokin_cauterize_right_leg_infection_check_2" },
            { "EOC_PYROKIN_CAUTERIZE_SELECTOR", "mom:pyrokinesis.pyrokin_cauterize_selector" }, { "EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_torso_infection_check" },
            { "EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK_2", "mom:pyrokinesis.pyrokin_cauterize_torso_infection_check_2" }, { "EOC_PYROKIN_FLAME_IMMUNITY_DRAIN", "mom:pyrokinesis.pyrokin_flame_immunity_drain" }, { "EOC_PYROKIN_FLAME_IMMUNITY_INITIATE", "mom:pyrokinesis.pyrokin_flame_immunity_initiate" },
            { "EOC_PYROKIN_INTENSIFY_FLAMES", "mom:pyrokinesis.pyrokin_intensify_flames" }, { "EOC_PYROKIN_REMOVE_BLAZING_AURA", "mom:pyrokinesis.pyrokin_remove_blazing_aura", "mom:pyrokinesis.pyrokin_remove_blazing_aura.can" },
            { "EOC_PYROKIN_REMOVE_FLAME_IMMUNITY", "mom:pyrokinesis.pyrokin_remove_flame_immunity", "mom:pyrokinesis.pyrokin_remove_flame_immunity.can" }, { "EOC_PYROKIN_TORCH_WELD_DRAIN", "mom:pyrokinesis.pyrokin_torch_weld_drain" },
            { "EOC_PYROKIN_TORCH_WELD_INITIATE", "mom:pyrokinesis.pyrokin_torch_weld_initiate" }, { "EOC_PYROKIN_WARMTH_CLOAK_DRAIN", "mom:pyrokinesis.pyrokin_warmth_cloak_drain" }, { "EOC_PYROKIN_WARMTH_CLOAK_INITIATE", "mom:pyrokinesis.pyrokin_warmth_cloak_initiate" },
            { "EOC_PYRO_MATRIX_BOOST", "mom:pyrokinesis.pyro_matrix_boost" }, { "EOC_PYRO_REMOVE_FIRE_TOOL", "mom:pyrokinesis.pyro_remove_fire_tool", "mom:pyrokinesis.pyro_remove_fire_tool.can" },
            { "EOC_PYRO_REMOVE_TORCH_WELD", "mom:pyrokinesis.pyro_remove_torch_weld", "mom:pyrokinesis.pyro_remove_torch_weld.can" }, { "EOC_PYRO_REMOVE_WARMTH_CLOAK", "mom:pyrokinesis.pyro_remove_warmth_cloak", "mom:pyrokinesis.pyro_remove_warmth_cloak.can" },
            { "EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD", "mom:nether_attunement.raise_attunement_above_threshold" }, { "EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER", "mom:nether_attunement.raise_attunement_above_threshold_checker" },
            { "EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER_MAINTENANCE", "mom:psionic_maintenance.raise_attunement_above_threshold_checker_maintenance" }, { "EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_MAINTENANCE", "mom:psionic_maintenance.raise_attunement_above_threshold_maintenance" },
            { "EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD", "mom:nether_attunement.raise_attunement_below_threshold" }, { "EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER", "mom:nether_attunement.raise_attunement_below_threshold_checker" },
            { "EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER_MAINTENANCE", "mom:psionic_maintenance.raise_attunement_below_threshold_checker_maintenance" }, { "EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_MAINTENANCE", "mom:psionic_maintenance.raise_attunement_below_threshold_maintenance" },
            { "EOC_REALITY_TEAR_CHECKER", "mom:nether_attunement.reality_tear_checker" }, { "EOC_REMOVE_REFUGEE_CENTER_TRAITOR_BANISHED", "mom:psionic_learning.remove_refugee_center_traitor_banished" }, { "EOC_RESET_TELEPATHIC_STEALING_TIMER", "mom:telepathy.reset_telepathic_stealing_timer" },
            { "EOC_SILENT_ONE_DETECT_PSIONIC_ACTIVITY", "mom:nether_attunement.silent_one_detect_psionic_activity" }, { "EOC_SILENT_ONE_DETECT_PSIONIC_ACTIVITY_AGGRESSIVE", "mom:nether_attunement.silent_one_detect_psionic_activity_aggressive" },
            { "EOC_SILENT_ONE_DRAINING_POWER", "mom:nether_attunement.silent_one_draining_power" }, { "EOC_SPELL_PYROKIN_BANISH_HEAT", "mom:pyrokinesis.spell_pyrokin_banish_heat", "mom:pyrokinesis.spell_pyrokin_banish_heat.can" },
            { "EOC_SPELL_PYROKIN_SUMMON_HEAT_1", "mom:pyrokinesis.spell_pyrokin_summon_heat_1", "mom:pyrokinesis.spell_pyrokin_summon_heat_1.can" }, { "EOC_SPELL_PYROKIN_SUMMON_HEAT_2", "mom:pyrokinesis.spell_pyrokin_summon_heat_2", "mom:pyrokinesis.spell_pyrokin_summon_heat_2.can" },
            { "EOC_SPELL_PYROKIN_SUMMON_HEAT_3", "mom:pyrokinesis.spell_pyrokin_summon_heat_3", "mom:pyrokinesis.spell_pyrokin_summon_heat_3.can" }, { "EOC_SPELL_PYROKIN_SUMMON_HEAT_4", "mom:pyrokinesis.spell_pyrokin_summon_heat_4", "mom:pyrokinesis.spell_pyrokin_summon_heat_4.can" },
            { "EOC_SPELL_PYROKIN_THERMOGENESIS_SELECTOR", "mom:pyrokinesis.spell_pyrokin_thermogenesis_selector" }, { "EOC_STARE", "mom:refugee_factions.stare" }, { "EOC_STARE1", "mom:dreams_inventors.stare1" }, { "EOC_STARE1_5", "mom:dreams_inventors.stare1_5" },
            { "EOC_TEEP_MATRIX_BOOST", "mom:telepathy.teep_matrix_boost" }, { "EOC_TELEKINETIC_FAR_HAND_SELECTOR", "mom:telekinesis.telekinetic_far_hand_selector" },
            { "EOC_TELEKINETIC_FAR_HAND_SELECTOR_PULL", "mom:telekinesis.telekinetic_far_hand_selector_pull", "mom:telekinesis.telekinetic_far_hand_selector_pull.can" },
            { "EOC_TELEKINETIC_FAR_HAND_SELECTOR_PUSH", "mom:telekinesis.telekinetic_far_hand_selector_push", "mom:telekinesis.telekinetic_far_hand_selector_push.can" }, { "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR", "mom:telekinesis.telekinetic_force_shove_selector" },
            { "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL", "mom:telekinesis.telekinetic_force_shove_selector_pull", "mom:telekinesis.telekinetic_force_shove_selector_pull.can" },
            { "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH", "mom:telekinesis.telekinetic_force_shove_selector_push", "mom:telekinesis.telekinetic_force_shove_selector_push.can" }, { "EOC_TELEKINETIC_MOVE_LARGE_WEIGHT_SELECTOR", "mom:telekinesis.telekinetic_move_large_weight_selector" },
            { "EOC_TELEKINETIC_PUSH_DIRECTION_PICKER", "mom:telekinesis.telekinetic_push_direction_picker" }, { "EOC_TELEKINETIC_PUSH_DOWN_CHECKER", "mom:telekinesis.telekinetic_push_down_checker" }, { "EOC_TELEKINETIC_THROW_WEIGHT_HANDLER", "mom:telekinesis.telekinetic_throw_weight_handler" },
            { "EOC_TELEKIN_LEVITATION_DRAIN", "mom:telekinesis.telekin_levitation_drain" }, { "EOC_TELEKIN_LEVITATION_INITIATE", "mom:telekinesis.telekin_levitation_initiate" }, { "EOC_TELEKIN_LIFTING_FIELD_DRAIN", "mom:telekinesis.telekin_lifting_field_drain" },
            { "EOC_TELEKIN_LIFTING_FIELD_INITIATE", "mom:telekinesis.telekin_lifting_field_initiate" }, { "EOC_TELEKIN_LIFTING_FIELD_SWITCHER", "mom:telekinesis.telekin_lifting_field_switcher" }, { "EOC_TELEKIN_LIFTING_FIELD_SWITCHER_REMOVE", "mom:telekinesis.telekin_lifting_field_switcher_remove" },
            { "EOC_TELEKIN_MATRIX_BOOST", "mom:telekinesis.telekin_matrix_boost" }, { "EOC_TELEKIN_MOMENTUM_DRAIN", "mom:telekinesis.telekin_momentum_drain" }, { "EOC_TELEKIN_MOMENTUM_INITIATE", "mom:telekinesis.telekin_momentum_initiate" },
            { "EOC_TELEKIN_REMOVE_JACKING_TOOL", "mom:telekinesis.telekin_remove_jacking_tool", "mom:telekinesis.telekin_remove_jacking_tool.can" }, { "EOC_TELEKIN_REMOVE_LEVITATION", "mom:telekinesis.telekin_remove_levitation", "mom:telekinesis.telekin_remove_levitation.can" },
            { "EOC_TELEKIN_REMOVE_LIFTING_FIELD", "mom:telekinesis.telekin_remove_lifting_field", "mom:telekinesis.telekin_remove_lifting_field.can" }, { "EOC_TELEKIN_REMOVE_MOMENTUM", "mom:telekinesis.telekin_remove_momentum", "mom:telekinesis.telekin_remove_momentum.can" },
            { "EOC_TELEKIN_REMOVE_SHIELD", "mom:telekinesis.telekin_remove_shield", "mom:telekinesis.telekin_remove_shield.can" }, { "EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH", "mom:telekinesis.telekin_remove_telekinetic_strength", "mom:telekinesis.telekin_remove_telekinetic_strength.can" },
            { "EOC_TELEKIN_REMOVE_WATER_WALKING", "mom:telekinesis.telekin_remove_water_walking", "mom:telekinesis.telekin_remove_water_walking.can" }, { "EOC_TELEKIN_SHIELD_DRAIN", "mom:telekinesis.telekin_shield_drain" }, { "EOC_TELEKIN_SHIELD_INITIATE", "mom:telekinesis.telekin_shield_initiate" },
            { "EOC_TELEKIN_STRENGTH_DRAIN", "mom:telekinesis.telekin_strength_drain" }, { "EOC_TELEKIN_STRENGTH_INITIATE", "mom:telekinesis.telekin_strength_initiate" }, { "EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN", "mom:telekinesis.telekin_summon_jacking_tool_drain" },
            { "EOC_TELEKIN_SUMMON_JACKING_TOOL_INITIATE", "mom:telekinesis.telekin_summon_jacking_tool_initiate" }, { "EOC_TELEKIN_SUMMON_JACKING_TOOL_SWITCHER", "mom:telekinesis.telekin_summon_jacking_tool_switcher" }, { "EOC_TELEKIN_WATER_WALKING", "mom:telekinesis.telekin_water_walking" },
            { "EOC_TELEKIN_WATER_WALKING_DRAIN", "mom:telekinesis.telekin_water_walking_drain" }, { "EOC_TELEKIN_WAVE_TARGETS", "mom:telekinesis.telekin_wave_targets" }, { "EOC_TELEPATH_CONCENTRATION_DRAIN", "mom:telepathy.telepath_concentration_drain" },
            { "EOC_TELEPATH_CONCENTRATION_INITIATE", "mom:telepathy.telepath_concentration_initiate" }, { "EOC_TELEPATH_MESMERISM_REMOVAL_CHARACTER", "mom:telepathy.telepath_mesmerism_removal_character" }, { "EOC_TELEPATH_MESMERISM_REMOVAL_MONSTER", "mom:telepathy.telepath_mesmerism_removal_monster" },
            { "EOC_TELEPATH_MESMERIZE", "mom:telepathy.telepath_mesmerize" }, { "EOC_TELEPATH_MESMERIZE_2", "mom:telepathy.telepath_mesmerize_2" }, { "EOC_TELEPATH_MORALE_DRAIN", "mom:telepathy.telepath_morale_drain" }, { "EOC_TELEPATH_MORALE_INITIATE", "mom:telepathy.telepath_morale_initiate" },
            { "EOC_TELEPATH_MORALE_INITIATE_NPC_CHECK", "mom:telepathy.telepath_morale_initiate_npc_check" }, { "EOC_TELEPATH_MORALE_INITIATE_SELF", "mom:telepathy.telepath_morale_initiate_self" }, { "EOC_TELEPATH_MORALE_MODIFY_MONSTER_VALUES", "mom:telepathy.telepath_morale_modify_monster_values" },
            { "EOC_TELEPATH_MORALE_MODIFY_MONSTER_VALUES_2", "mom:telepathy.telepath_morale_modify_monster_values_2" }, { "EOC_TELEPATH_MORALE_MODIFY_NPC_VALUES", "mom:telepathy.telepath_morale_modify_npc_values" },
            { "EOC_TELEPATH_MORALE_MODIFY_NPC_VALUES_2", "mom:telepathy.telepath_morale_modify_npc_values_2" }, { "EOC_TELEPATH_NETWORK_ALLY_CHECK", "mom:telepathy.telepath_network_ally_check" }, { "EOC_TELEPATH_OBSCURITY_REMOVAL_CHARACTER", "mom:telepathy.telepath_obscurity_removal_character" },
            { "EOC_TELEPATH_OBSCURITY_REMOVAL_MONSTER", "mom:telepathy.telepath_obscurity_removal_monster" }, { "EOC_TELEPATH_PRIMAL_TERROR", "mom:telepathy.telepath_primal_terror" }, { "EOC_TELEPATH_PRIMAL_TERROR_ATTITUDE", "mom:telepathy.telepath_primal_terror_attitude" },
            { "EOC_TELEPATH_PRIMAL_TERROR_ATTITUDE_2", "mom:telepathy.telepath_primal_terror_attitude_2" }, { "EOC_TELEPATH_REMOVE_SENSE_MINDS", "mom:telepathy.telepath_remove_sense_minds", "mom:telepathy.telepath_remove_sense_minds.can" },
            { "EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION", "mom:telepathy.telepath_remove_telepathic_concentration", "mom:telepathy.telepath_remove_telepathic_concentration.can" },
            { "EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE", "mom:telepathy.telepath_remove_telepathic_morale", "mom:telepathy.telepath_remove_telepathic_morale.can" },
            { "EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD", "mom:telepathy.telepath_remove_telepathic_shield", "mom:telepathy.telepath_remove_telepathic_shield.can" }, { "EOC_TELEPATH_SENSE_MINDS_DRAIN", "mom:telepathy.telepath_sense_minds_drain" },
            { "EOC_TELEPATH_SENSE_MINDS_INITIATE", "mom:telepathy.telepath_sense_minds_initiate" }, { "EOC_TELEPATH_SHIELD_DRAIN", "mom:telepathy.telepath_shield_drain" }, { "EOC_TELEPATH_SHIELD_INITIATE", "mom:telepathy.telepath_shield_initiate" },
            { "EOC_TELEPORTER_ATTUNED_MESSAGE", "mom:teleportation_powers.teleporter_attuned_message" }, { "EOC_TELEPORTER_ATTUNING_MESSAGE", "mom:teleportation_powers.teleporter_attuning_message" }, { "EOC_TELEPORTER_GATEWAY_MESSAGE", "mom:teleportation_gateways.teleporter_gateway_message" },
            { "EOC_TELEPORTER_GATEWAY_MESSAGE_CARRYING_TOO_MUCH", "mom:teleportation_gateways.teleporter_gateway_message_carrying_too_much" }, { "EOC_TELEPORTER_OUBLIETTE_HANDLING", "mom:teleportation_gateways.teleporter_oubliette_handling" },
            { "EOC_TELEPORTER_OUBLIETTE_HANDLING_2", "mom:teleportation_gateways.teleporter_oubliette_handling_2" }, { "EOC_TELEPORTER_THE_HOUNDS_FOLLOW", "mom:teleportation_gateways.teleporter_the_hounds_follow" },
            { "EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY", "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway" }, { "EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_2", "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_2" },
            { "EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_3", "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_3" }, { "EOC_TELEPORTER_TRIFFID_SUMMON_ALLIES", "mom:teleportation_powers.teleporter_triffid_summon_allies" },
            { "EOC_TELEPORT_BLINK_INITIATE", "mom:teleportation_powers.teleport_blink_initiate" }, { "EOC_TELEPORT_DISPLACEMENT_CHECK", "mom:teleportation_powers.teleport_displacement_check" },
            { "EOC_TELEPORT_EPHEMERAL_WALK_ADDITIONAL_STAMINA_COST", "mom:teleportation_powers.teleport_ephemeral_walk_additional_stamina_cost" }, { "EOC_TELEPORT_EPHEMERAL_WALK_DRAIN", "mom:teleportation_powers.teleport_ephemeral_walk_drain" },
            { "EOC_TELEPORT_EPHEMERAL_WALK_INITIATE", "mom:teleportation_powers.teleport_ephemeral_walk_initiate" }, { "EOC_TELEPORT_EXTERNAL_TELEPORT", "mom:teleportation_powers.teleport_external_teleport" }, { "EOC_TELEPORT_FARSTEP_INITIATE", "mom:teleportation_powers.teleport_farstep_initiate" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_01", "mom:teleportation_gateways.teleport_gateway_attune_01", "mom:teleportation_gateways.teleport_gateway_attune_01.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_01_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_01_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_02", "mom:teleportation_gateways.teleport_gateway_attune_02", "mom:teleportation_gateways.teleport_gateway_attune_02.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_02_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_02_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_03", "mom:teleportation_gateways.teleport_gateway_attune_03", "mom:teleportation_gateways.teleport_gateway_attune_03.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_03_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_03_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_04", "mom:teleportation_gateways.teleport_gateway_attune_04", "mom:teleportation_gateways.teleport_gateway_attune_04.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_04_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_04_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_05", "mom:teleportation_gateways.teleport_gateway_attune_05", "mom:teleportation_gateways.teleport_gateway_attune_05.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_05_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_05_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_06", "mom:teleportation_gateways.teleport_gateway_attune_06", "mom:teleportation_gateways.teleport_gateway_attune_06.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_06_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_06_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_07", "mom:teleportation_gateways.teleport_gateway_attune_07", "mom:teleportation_gateways.teleport_gateway_attune_07.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_07_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_07_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_08", "mom:teleportation_gateways.teleport_gateway_attune_08", "mom:teleportation_gateways.teleport_gateway_attune_08.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_08_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_08_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_09", "mom:teleportation_gateways.teleport_gateway_attune_09", "mom:teleportation_gateways.teleport_gateway_attune_09.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_09_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_09_success" },
            { "EOC_TELEPORT_GATEWAY_ATTUNE_10", "mom:teleportation_gateways.teleport_gateway_attune_10", "mom:teleportation_gateways.teleport_gateway_attune_10.can" }, { "EOC_TELEPORT_GATEWAY_ATTUNE_10_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_10_success" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR", "mom:teleportation_gateways.teleport_gateway_selector" }, { "EOC_TELEPORT_GATEWAY_SELECTOR_01", "mom:teleportation_gateways.teleport_gateway_selector_01", "mom:teleportation_gateways.teleport_gateway_selector_01.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_02", "mom:teleportation_gateways.teleport_gateway_selector_02", "mom:teleportation_gateways.teleport_gateway_selector_02.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_03", "mom:teleportation_gateways.teleport_gateway_selector_03", "mom:teleportation_gateways.teleport_gateway_selector_03.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_04", "mom:teleportation_gateways.teleport_gateway_selector_04", "mom:teleportation_gateways.teleport_gateway_selector_04.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_05", "mom:teleportation_gateways.teleport_gateway_selector_05", "mom:teleportation_gateways.teleport_gateway_selector_05.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_06", "mom:teleportation_gateways.teleport_gateway_selector_06", "mom:teleportation_gateways.teleport_gateway_selector_06.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_07", "mom:teleportation_gateways.teleport_gateway_selector_07", "mom:teleportation_gateways.teleport_gateway_selector_07.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_08", "mom:teleportation_gateways.teleport_gateway_selector_08", "mom:teleportation_gateways.teleport_gateway_selector_08.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_09", "mom:teleportation_gateways.teleport_gateway_selector_09", "mom:teleportation_gateways.teleport_gateway_selector_09.can" },
            { "EOC_TELEPORT_GATEWAY_SELECTOR_10", "mom:teleportation_gateways.teleport_gateway_selector_10", "mom:teleportation_gateways.teleport_gateway_selector_10.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_01", "mom:teleportation_gateways.teleport_gateway_teleport_01", "mom:teleportation_gateways.teleport_gateway_teleport_01.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_02", "mom:teleportation_gateways.teleport_gateway_teleport_02", "mom:teleportation_gateways.teleport_gateway_teleport_02.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_03", "mom:teleportation_gateways.teleport_gateway_teleport_03", "mom:teleportation_gateways.teleport_gateway_teleport_03.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_04", "mom:teleportation_gateways.teleport_gateway_teleport_04", "mom:teleportation_gateways.teleport_gateway_teleport_04.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_05", "mom:teleportation_gateways.teleport_gateway_teleport_05", "mom:teleportation_gateways.teleport_gateway_teleport_05.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_06", "mom:teleportation_gateways.teleport_gateway_teleport_06", "mom:teleportation_gateways.teleport_gateway_teleport_06.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_07", "mom:teleportation_gateways.teleport_gateway_teleport_07", "mom:teleportation_gateways.teleport_gateway_teleport_07.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_08", "mom:teleportation_gateways.teleport_gateway_teleport_08", "mom:teleportation_gateways.teleport_gateway_teleport_08.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_09", "mom:teleportation_gateways.teleport_gateway_teleport_09", "mom:teleportation_gateways.teleport_gateway_teleport_09.can" },
            { "EOC_TELEPORT_GATEWAY_TELEPORT_10", "mom:teleportation_gateways.teleport_gateway_teleport_10", "mom:teleportation_gateways.teleport_gateway_teleport_10.can" }, { "EOC_TELEPORT_ITEM_APPORT", "mom:teleportation_powers.teleport_item_apport" },
            { "EOC_TELEPORT_ITEM_APPORT_FAIL", "mom:teleportation_powers.teleport_item_apport_fail" }, { "EOC_TELEPORT_ITEM_APPORT_ITEM_DOES_NOT_QUALIFY", "mom:teleportation_powers.teleport_item_apport_item_does_not_qualify" },
            { "EOC_TELEPORT_ITEM_APPORT_ITEM_QUALIFIES", "mom:teleportation_powers.teleport_item_apport_item_qualifies" }, { "EOC_TELEPORT_ITEM_APPORT_NEXT", "mom:teleportation_powers.teleport_item_apport_next" },
            { "EOC_TELEPORT_LOCI_ESTABLISHMENT_DRAIN", "mom:teleportation_powers.teleport_loci_establishment_drain" }, { "EOC_TELEPORT_LOCI_ESTABLISHMENT_INITIATE", "mom:teleportation_powers.teleport_loci_establishment_initiate" },
            { "EOC_TELEPORT_LOCI_TECHNIQUE", "mom:teleportation_powers.teleport_loci_technique" }, { "EOC_TELEPORT_MATRIX_BOOST", "mom:teleportation_powers.teleport_matrix_boost" }, { "EOC_TELEPORT_PHASE_INITIATE", "mom:teleportation_powers.teleport_phase_initiate" },
            { "EOC_TELEPORT_REACTIVE_DISPLACEMENT_DRAIN", "mom:teleportation_powers.teleport_reactive_displacement_drain" }, { "EOC_TELEPORT_REACTIVE_DISPLACEMENT_INITIATE", "mom:teleportation_powers.teleport_reactive_displacement_initiate" },
            { "EOC_TELEPORT_RELOCATION_PRE_CHECK", "mom:teleportation_gateways.teleport_relocation_pre_check" }, { "EOC_TELEPORT_RELOCATION_SELECTOR", "mom:teleportation_gateways.teleport_relocation_selector" },
            { "EOC_TELEPORT_RELOCATION_SELECT_01", "mom:teleportation_gateways.teleport_relocation_select_01", "mom:teleportation_gateways.teleport_relocation_select_01.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_02", "mom:teleportation_gateways.teleport_relocation_select_02", "mom:teleportation_gateways.teleport_relocation_select_02.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_03", "mom:teleportation_gateways.teleport_relocation_select_03", "mom:teleportation_gateways.teleport_relocation_select_03.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_04", "mom:teleportation_gateways.teleport_relocation_select_04", "mom:teleportation_gateways.teleport_relocation_select_04.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_05", "mom:teleportation_gateways.teleport_relocation_select_05", "mom:teleportation_gateways.teleport_relocation_select_05.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_06", "mom:teleportation_gateways.teleport_relocation_select_06", "mom:teleportation_gateways.teleport_relocation_select_06.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_07", "mom:teleportation_gateways.teleport_relocation_select_07", "mom:teleportation_gateways.teleport_relocation_select_07.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_08", "mom:teleportation_gateways.teleport_relocation_select_08", "mom:teleportation_gateways.teleport_relocation_select_08.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_09", "mom:teleportation_gateways.teleport_relocation_select_09", "mom:teleportation_gateways.teleport_relocation_select_09.can" },
            { "EOC_TELEPORT_RELOCATION_SELECT_10", "mom:teleportation_gateways.teleport_relocation_select_10", "mom:teleportation_gateways.teleport_relocation_select_10.can" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_01", "mom:teleportation_gateways.teleport_relocation_teleport_01" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_02", "mom:teleportation_gateways.teleport_relocation_teleport_02" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_03", "mom:teleportation_gateways.teleport_relocation_teleport_03" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_04", "mom:teleportation_gateways.teleport_relocation_teleport_04" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_05", "mom:teleportation_gateways.teleport_relocation_teleport_05" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_06", "mom:teleportation_gateways.teleport_relocation_teleport_06" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_07", "mom:teleportation_gateways.teleport_relocation_teleport_07" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_08", "mom:teleportation_gateways.teleport_relocation_teleport_08" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_09", "mom:teleportation_gateways.teleport_relocation_teleport_09" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_10", "mom:teleportation_gateways.teleport_relocation_teleport_10" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_01", "mom:teleportation_gateways.teleport_relocation_teleport_fail_01" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_02", "mom:teleportation_gateways.teleport_relocation_teleport_fail_02" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_03", "mom:teleportation_gateways.teleport_relocation_teleport_fail_03" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_04", "mom:teleportation_gateways.teleport_relocation_teleport_fail_04" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_05", "mom:teleportation_gateways.teleport_relocation_teleport_fail_05" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_06", "mom:teleportation_gateways.teleport_relocation_teleport_fail_06" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_07", "mom:teleportation_gateways.teleport_relocation_teleport_fail_07" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_08", "mom:teleportation_gateways.teleport_relocation_teleport_fail_08" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_09", "mom:teleportation_gateways.teleport_relocation_teleport_fail_09" },
            { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_10", "mom:teleportation_gateways.teleport_relocation_teleport_fail_10" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_NO_HELD_ITEM_PRE", "mom:teleportation_gateways.teleport_relocation_teleport_fail_no_held_item_pre" },
            { "EOC_TELEPORT_REMOVE_EPHEMERAL_WALK", "mom:teleportation_powers.teleport_remove_ephemeral_walk", "mom:teleportation_powers.teleport_remove_ephemeral_walk.can" },
            { "EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT", "mom:teleportation_powers.teleport_remove_loci_establishment", "mom:teleportation_powers.teleport_remove_loci_establishment.can" },
            { "EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT", "mom:teleportation_powers.teleport_remove_reactive_displacement", "mom:teleportation_powers.teleport_remove_reactive_displacement.can" },
            { "EOC_TELEPORT_REMOVE_STRIDE", "mom:teleportation_powers.teleport_remove_stride", "mom:teleportation_powers.teleport_remove_stride.can" },
            { "EOC_TELEPORT_REMOVE_WARPED_STRIKES", "mom:teleportation_powers.teleport_remove_warped_strikes", "mom:teleportation_powers.teleport_remove_warped_strikes.can" },
            { "EOC_TELEPORT_REMOVE_WARPER_COMBAT", "mom:teleportation_powers.teleport_remove_warper_combat", "mom:teleportation_powers.teleport_remove_warper_combat.can" }, { "EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER", "mom:teleportation_powers.teleport_self_carried_volume_checker" },
            { "EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER_ADD_VOLUME_WIELDED", "mom:teleportation_powers.teleport_self_carried_volume_checker_add_volume_wielded" }, { "EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER_ADD_VOLUME_WORN", "mom:teleportation_powers.teleport_self_carried_volume_checker_add_volume_worn" },
            { "EOC_TELEPORT_SPACIAL_VORTEX", "mom:teleportation_powers.teleport_spacial_vortex" }, { "EOC_TELEPORT_STRIDE_DRAIN", "mom:teleportation_powers.teleport_stride_drain" }, { "EOC_TELEPORT_STRIDE_INITIATE", "mom:teleportation_powers.teleport_stride_initiate" },
            { "EOC_TELEPORT_SUMMON", "mom:teleportation_powers.teleport_summon" }, { "EOC_TELEPORT_SUMMON_LAB_DEVOURER", "mom:teleportation_powers.teleport_summon_lab_devourer" }, { "EOC_TELEPORT_WARPED_STRIKES_DRAIN", "mom:teleportation_powers.teleport_warped_strikes_drain" },
            { "EOC_TELEPORT_WARPED_STRIKES_INITIATE", "mom:teleportation_powers.teleport_warped_strikes_initiate" }, { "EOC_TELEPORT_WARPER_COMBAT_DRAIN", "mom:teleportation_powers.teleport_warper_combat_drain" },
            { "EOC_TELEPORT_WARPER_COMBAT_INITIATE", "mom:teleportation_powers.teleport_warper_combat_initiate" }, { "EOC_TELEPORT_dilated_gateway_SELECTOR", "mom:teleportation_gateways.teleport_dilated_gateway_selector" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_01", "mom:teleportation_gateways.teleport_dilated_gateway_select_01", "mom:teleportation_gateways.teleport_dilated_gateway_select_01.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_02", "mom:teleportation_gateways.teleport_dilated_gateway_select_02", "mom:teleportation_gateways.teleport_dilated_gateway_select_02.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_03", "mom:teleportation_gateways.teleport_dilated_gateway_select_03", "mom:teleportation_gateways.teleport_dilated_gateway_select_03.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_04", "mom:teleportation_gateways.teleport_dilated_gateway_select_04", "mom:teleportation_gateways.teleport_dilated_gateway_select_04.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_05", "mom:teleportation_gateways.teleport_dilated_gateway_select_05", "mom:teleportation_gateways.teleport_dilated_gateway_select_05.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_06", "mom:teleportation_gateways.teleport_dilated_gateway_select_06", "mom:teleportation_gateways.teleport_dilated_gateway_select_06.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_07", "mom:teleportation_gateways.teleport_dilated_gateway_select_07", "mom:teleportation_gateways.teleport_dilated_gateway_select_07.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_08", "mom:teleportation_gateways.teleport_dilated_gateway_select_08", "mom:teleportation_gateways.teleport_dilated_gateway_select_08.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_09", "mom:teleportation_gateways.teleport_dilated_gateway_select_09", "mom:teleportation_gateways.teleport_dilated_gateway_select_09.can" },
            { "EOC_TELEPORT_dilated_gateway_SELECT_10", "mom:teleportation_gateways.teleport_dilated_gateway_select_10", "mom:teleportation_gateways.teleport_dilated_gateway_select_10.can" }, { "EOC_TRIFFID_CLEAR_DISCERN_WEAKNESS", "mom:nether_attunement.triffid_clear_discern_weakness" },
            { "EOC_VITAKIN3_DEATH_EFFECT", "mom:vitakinesis.vitakin3_death_effect" }, { "EOC_VITAKIN3_DEATH_EFFECT_2", "mom:vitakinesis.vitakin3_death_effect_2" }, { "EOC_VITAKINESIS_RETURN_FROM_DEATH", "mom:vitakinesis.vitakinesis_return_from_death" },
            { "EOC_VITAKINESIS_RETURN_FROM_DEATH_DAMAGE_TRACKER", "mom:vitakinesis.vitakinesis_return_from_death_damage_tracker" }, { "EOC_VITAKINESIS_RETURN_FROM_DEATH_START", "mom:vitakinesis.vitakinesis_return_from_death_start" },
            { "EOC_VITAKIN_BANISH_ILLNESS_ASTHMA", "mom:vitakinesis.vitakin_banish_illness_asthma", "mom:vitakinesis.vitakin_banish_illness_asthma.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE", "mom:vitakinesis.vitakin_banish_illness_chemimbalance", "mom:vitakinesis.vitakin_banish_illness_chemimbalance.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_JITTERY", "mom:vitakinesis.vitakin_banish_illness_jittery", "mom:vitakinesis.vitakin_banish_illness_jittery.can" }, { "EOC_VITAKIN_BANISH_ILLNESS_MINOR", "mom:vitakinesis.vitakin_banish_illness_minor", "mom:vitakinesis.vitakin_banish_illness_minor.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_MOODSWINGS", "mom:vitakinesis.vitakin_banish_illness_moodswings", "mom:vitakinesis.vitakin_banish_illness_moodswings.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC", "mom:vitakinesis.vitakin_banish_illness_narcoleptic", "mom:vitakinesis.vitakin_banish_illness_narcoleptic.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC", "mom:vitakinesis.vitakin_banish_illness_schizophrenic", "mom:vitakinesis.vitakin_banish_illness_schizophrenic.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE", "mom:vitakinesis.vitakin_banish_illness_seasonal_affective", "mom:vitakinesis.vitakin_banish_illness_seasonal_affective.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES", "mom:vitakinesis.vitakin_banish_illness_seasonal_allergies", "mom:vitakinesis.vitakin_banish_illness_seasonal_allergies.can" }, { "EOC_VITAKIN_BANISH_ILLNESS_SELECTOR", "mom:vitakinesis.vitakin_banish_illness_selector" },
            { "EOC_VITAKIN_BANISH_ILLNESS_WEAKENING", "mom:vitakinesis.vitakin_banish_illness_weakening", "mom:vitakinesis.vitakin_banish_illness_weakening.can" },
            { "EOC_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM", "mom:vitakinesis.vitakin_banish_illness_xe_vampirism", "mom:vitakinesis.vitakin_banish_illness_xe_vampirism.can" }, { "EOC_VITAKIN_BLOOD_PURGE", "mom:vitakinesis.vitakin_blood_purge" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK", "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check" }, { "EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK_2", "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check_2" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_DRAIN", "mom:vitakinesis.vitakin_concentrated_healing_drain" }, { "EOC_VITAKIN_CONCENTRATED_HEALING_HEAD", "mom:vitakinesis.vitakin_concentrated_healing_head", "mom:vitakinesis.vitakin_concentrated_healing_head.can" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_INITIATE", "mom:vitakinesis.vitakin_concentrated_healing_initiate" }, { "EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_ARM", "mom:vitakinesis.vitakin_concentrated_healing_left_arm", "mom:vitakinesis.vitakin_concentrated_healing_left_arm.can" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_LEG", "mom:vitakinesis.vitakin_concentrated_healing_left_leg", "mom:vitakinesis.vitakin_concentrated_healing_left_leg.can" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_ARM", "mom:vitakinesis.vitakin_concentrated_healing_right_arm", "mom:vitakinesis.vitakin_concentrated_healing_right_arm.can" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_LEG", "mom:vitakinesis.vitakin_concentrated_healing_right_leg", "mom:vitakinesis.vitakin_concentrated_healing_right_leg.can" }, { "EOC_VITAKIN_CONCENTRATED_HEALING_SELECTOR", "mom:vitakinesis.vitakin_concentrated_healing_selector" },
            { "EOC_VITAKIN_CONCENTRATED_HEALING_TORSO", "mom:vitakinesis.vitakin_concentrated_healing_torso", "mom:vitakinesis.vitakin_concentrated_healing_torso.can" }, { "EOC_VITAKIN_CURE_DISEASE_CHECKS", "mom:vitakinesis.vitakin_cure_disease_checks" },
            { "EOC_VITAKIN_CURE_DISEASE_DRAIN", "mom:vitakinesis.vitakin_cure_disease_drain" }, { "EOC_VITAKIN_CURE_DISEASE_INITIATE", "mom:vitakinesis.vitakin_cure_disease_initiate" }, { "EOC_VITAKIN_CURE_DISEASE_VS_COMMON_COLD", "mom:vitakinesis.vitakin_cure_disease_vs_common_cold" },
            { "EOC_VITAKIN_CURE_DISEASE_VS_FLU", "mom:vitakinesis.vitakin_cure_disease_vs_flu" }, { "EOC_VITAKIN_CURE_DISEASE_VS_HAY_FEVER", "mom:vitakinesis.vitakin_cure_disease_vs_hay_fever" }, { "EOC_VITAKIN_DEGENERATING_TOUCH", "mom:vitakinesis.vitakin_degenerating_touch" },
            { "EOC_VITAKIN_DEGENERATING_TOUCH_2", "mom:vitakinesis.vitakin_degenerating_touch_2" }, { "EOC_VITAKIN_DEXTOXIFICATION_CHECK_1", "mom:vitakinesis.vitakin_dextoxification_check_1" }, { "EOC_VITAKIN_DEXTOXIFICATION_CHECK_2", "mom:vitakinesis.vitakin_dextoxification_check_2" },
            { "EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH", "mom:vitakinesis.vitakin_dextoxification_toxicflesh" }, { "EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH_REMOVE", "mom:vitakinesis.vitakin_dextoxification_toxicflesh_remove" }, { "EOC_VITAKIN_DRUG_PURGE", "mom:vitakinesis.vitakin_drug_purge" },
            { "EOC_VITAKIN_FERAL_VITA3_DEGENERATING_TOUCH", "mom:vitakinesis.vitakin_feral_vita3_degenerating_touch" }, { "EOC_VITAKIN_HEALING_TRANCE", "mom:vitakinesis.vitakin_healing_trance" }, { "EOC_VITAKIN_HEALING_TRANCE_EXPERIENCE", "mom:vitakinesis.vitakin_healing_trance_experience" },
            { "EOC_VITAKIN_HEALING_TRANCE_ONGOING_KAL_COSTS", "mom:vitakinesis.vitakin_healing_trance_ongoing_kal_costs" }, { "EOC_VITAKIN_HEALING_TRANCE_ONGOING_NETHER_ATTUNEMENT", "mom:nether_attunement.vitakin_healing_trance_ongoing_nether_attunement" },
            { "EOC_VITAKIN_HEALTH_POWER_DRAIN", "mom:vitakinesis.vitakin_health_power_drain" }, { "EOC_VITAKIN_HEALTH_POWER_INITIATE", "mom:vitakinesis.vitakin_health_power_initiate" }, { "EOC_VITAKIN_HEALTH_POWER_VS_DISEASE_CHECK", "mom:vitakinesis.vitakin_health_power_vs_disease_check" },
            { "EOC_VITAKIN_HEALTH_POWER_VS_PRE_COMMON_COLD", "mom:vitakinesis.vitakin_health_power_vs_pre_common_cold" }, { "EOC_VITAKIN_HEALTH_POWER_VS_PRE_CONJUNCTIVITIS_BACTERIA", "mom:vitakinesis.vitakin_health_power_vs_pre_conjunctivitis_bacteria" },
            { "EOC_VITAKIN_HEALTH_POWER_VS_PRE_CONJUNCTIVITIS_VIRAL", "mom:vitakinesis.vitakin_health_power_vs_pre_conjunctivitis_viral" }, { "EOC_VITAKIN_HEALTH_POWER_VS_PRE_FLU", "mom:vitakinesis.vitakin_health_power_vs_pre_flu" },
            { "EOC_VITAKIN_INCREASED_HP_DRAIN", "mom:vitakinesis.vitakin_increased_hp_drain" }, { "EOC_VITAKIN_INCREASED_HP_INITIATE", "mom:vitakinesis.vitakin_increased_hp_initiate" }, { "EOC_VITAKIN_MATRIX_BOOST", "mom:vitakinesis.vitakin_matrix_boost" },
            { "EOC_VITAKIN_MUTAGEN_PURGE", "mom:vitakinesis.vitakin_mutagen_purge" }, { "EOC_VITAKIN_NO_NEED_FOR_SLEEP_DRAIN", "mom:vitakinesis.vitakin_no_need_for_sleep_drain" }, { "EOC_VITAKIN_NO_NEED_FOR_SLEEP_INITIATE", "mom:vitakinesis.vitakin_no_need_for_sleep_initiate" },
            { "EOC_VITAKIN_RAD_PURGE", "mom:vitakinesis.vitakin_rad_purge" }, { "EOC_VITAKIN_RAD_PURGE_2", "mom:vitakinesis.vitakin_rad_purge_2" }, { "EOC_VITAKIN_RAD_PURGE_3", "mom:vitakinesis.vitakin_rad_purge_3" }, { "EOC_VITAKIN_RAD_PURGE_4", "mom:vitakinesis.vitakin_rad_purge_4" },
            { "EOC_VITAKIN_RAD_PURGE_5", "mom:vitakinesis.vitakin_rad_purge_5" }, { "EOC_VITAKIN_RAD_PURGE_6", "mom:vitakinesis.vitakin_rad_purge_6" },
            { "EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING", "mom:vitakinesis.vitakin_remove_concentrated_healing", "mom:vitakinesis.vitakin_remove_concentrated_healing.can" }, { "EOC_VITAKIN_REMOVE_CURE_DISEASE", "mom:vitakinesis.vitakin_remove_cure_disease", "mom:vitakinesis.vitakin_remove_cure_disease.can" },
            { "EOC_VITAKIN_REMOVE_HEALTH_POWER", "mom:vitakinesis.vitakin_remove_health_power", "mom:vitakinesis.vitakin_remove_health_power.can" }, { "EOC_VITAKIN_REMOVE_INCREASED_HP", "mom:vitakinesis.vitakin_remove_increased_hp", "mom:vitakinesis.vitakin_remove_increased_hp.can" },
            { "EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP", "mom:vitakinesis.vitakin_remove_no_need_for_sleep", "mom:vitakinesis.vitakin_remove_no_need_for_sleep.can" },
            { "EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH", "mom:vitakinesis.vitakin_remove_return_from_death", "mom:vitakinesis.vitakin_remove_return_from_death.can" }, { "EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH_2", "mom:vitakinesis.vitakin_remove_return_from_death_2" },
            { "EOC_VITAKIN_REMOVE_SLOW_BLEEDING", "mom:vitakinesis.vitakin_remove_slow_bleeding", "mom:vitakinesis.vitakin_remove_slow_bleeding.can" }, { "EOC_VITAKIN_REMOVE_SUPER_HEAL", "mom:vitakinesis.vitakin_remove_super_heal", "mom:vitakinesis.vitakin_remove_super_heal.can" },
            { "EOC_VITAKIN_RETURN_FROM_DEATH_DRAIN", "mom:vitakinesis.vitakin_return_from_death_drain" }, { "EOC_VITAKIN_RETURN_FROM_DEATH_INITIATE", "mom:vitakinesis.vitakin_return_from_death_initiate" },
            { "EOC_VITAKIN_RETURN_FROM_DEATH_RUN_HEALING", "mom:vitakinesis.vitakin_return_from_death_run_healing" }, { "EOC_VITAKIN_SLEEP", "mom:vitakinesis.vitakin_sleep" }, { "EOC_VITAKIN_SLEEP_EXPERIENCE", "mom:vitakinesis.vitakin_sleep_experience" },
            { "EOC_VITAKIN_SLOW_BLEEDING_DRAIN", "mom:vitakinesis.vitakin_slow_bleeding_drain" }, { "EOC_VITAKIN_SLOW_BLEEDING_INITIATE", "mom:vitakinesis.vitakin_slow_bleeding_initiate" }, { "EOC_VITAKIN_STOP_BLEEDING_EOC", "mom:vitakinesis.vitakin_stop_bleeding_eoc" },
            { "EOC_VITAKIN_STOP_BLEEDING_ITEM_01", "mom:vitakinesis.vitakin_stop_bleeding_item_01" }, { "EOC_VITAKIN_STOP_BLEEDING_ITEM_01_ACTIVATE", "mom:vitakinesis.vitakin_stop_bleeding_item_01_activate" }, { "EOC_VITAKIN_STOP_BLEEDING_ITEM_02", "mom:vitakinesis.vitakin_stop_bleeding_item_02" },
            { "EOC_VITAKIN_STOP_BLEEDING_ITEM_02_ACTIVATE", "mom:vitakinesis.vitakin_stop_bleeding_item_02_activate" }, { "EOC_VITAKIN_STOP_BLEEDING_ITEM_03", "mom:vitakinesis.vitakin_stop_bleeding_item_03" },
            { "EOC_VITAKIN_STOP_BLEEDING_ITEM_03_ACTIVATE", "mom:vitakinesis.vitakin_stop_bleeding_item_03_activate" }, { "EOC_VITAKIN_STOP_INFECTION_ITEM_01", "mom:vitakinesis.vitakin_stop_infection_item_01" },
            { "EOC_VITAKIN_STOP_INFECTION_ITEM_01_ACTIVATE", "mom:vitakinesis.vitakin_stop_infection_item_01_activate" }, { "EOC_VITAKIN_STOP_INFECTION_ITEM_02", "mom:vitakinesis.vitakin_stop_infection_item_02" },
            { "EOC_VITAKIN_STOP_INFECTION_ITEM_02_ACTIVATE", "mom:vitakinesis.vitakin_stop_infection_item_02_activate" }, { "EOC_VITAKIN_STOP_INFECTION_ITEM_03", "mom:vitakinesis.vitakin_stop_infection_item_03" },
            { "EOC_VITAKIN_STOP_INFECTION_ITEM_03_ACTIVATE", "mom:vitakinesis.vitakin_stop_infection_item_03_activate" }, { "EOC_VITAKIN_STOP_INFECTION_SWITCH", "mom:vitakinesis.vitakin_stop_infection_switch" }, { "EOC_VITAKIN_SUPER_HEAL_DRAIN", "mom:vitakinesis.vitakin_super_heal_drain" },
            { "EOC_VITAKIN_SUPER_HEAL_EFFECTS", "mom:vitakinesis.vitakin_super_heal_effects" }, { "EOC_VITAKIN_SUPER_HEAL_INITIATE", "mom:vitakinesis.vitakin_super_heal_initiate" }, { "EOC_VITAKIN_SUPER_HEAL_RUN_HEALING", "mom:vitakinesis.vitakin_super_heal_run_healing" },
            { "EOC_VITA_SUPER_HEAL_DRAIN", "mom:vitakinesis.vita_super_heal_drain" }, { "EOC_XE_RAISE_ATTUNEMENT_NETHER_SORCERY_INTERACTION", "mom:nether_attunement.xe_raise_attunement_nether_sorcery_interaction" }, { "EOC_YOU_ARE_IN_NETHER_POWER_BOOST", "mom:psionic_learning.you_are_in_nether_power_boost" },
            { "EOC_YOU_ARE_NEAR_NETHER_POWER_BOOST", "mom:psionic_learning.you_are_near_nether_power_boost" }, { "EOC_quietfarm_nearby_popup_welcome_message", "mom:refugee_factions.quietfarm_nearby_popup_welcome_message" }, { "pigeon_aura", "mom:psionic_learning.pigeon_aura" },
        },
    },
}

local function install_stage3_transition_aliases()
    if stage3_aliases_installed or not (native and native.register_transition_alias)
        or (native.is_frozen and native.is_frozen())
    then
        return
    end
    stage3_aliases_installed = true
    for g = 1, #STAGE3_TRANSITION_ALIAS_GROUPS do
        local group = STAGE3_TRANSITION_ALIAS_GROUPS[g]
        local mod_id = group.migrating_mod_id
        local aliases = group.aliases
        for i = 1, #aliases do
            local entry = aliases[i]
            transition.register_alias(entry[1], {
                hook_id = entry[2],
                query_hook_id = entry[3],
                migrating_mod_id = mod_id,
            })
        end
    end
end

function transition.install_default_migrations()
    if not default_migrations_installed and runtime and runtime.migrate_task_handler then
        default_migrations_installed = true
        transition.install_retired_shadow_reclaimer_tasks()
    end
    transition.install_rc5_task_migrations()
    install_stage2_transition_aliases()
    install_stage3_transition_aliases()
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
