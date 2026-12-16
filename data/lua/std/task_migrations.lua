--- Permanent legacy scheduled-task migration and retirement API.
-- Uses pure save-load task rewrites (`ccb.runtime.migrate_task_handler`)
-- targeting native ccb_hooks IDs.

local ccb = require("ccb")
local runtime = ccb.runtime
local table_std = require("std.table")
local var_std = require("std.variables")

local M = {}

-- 37 deleted Shadow/Reclaimer legacy tasks from save_migration_plan.json
-- (items with `true` include both eoc: and eoc_glob: -> 39 handler entries).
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

local function normalize_task_payload(task)
    local p = (type(task) == "table" and type(task.payload) == "table") and task.payload or {}
    if type(p.vars) ~= "table" then
        return p
    end
    local out = table_std.shallow_copy(p.vars)
    for k, v in pairs(p) do
        if k ~= "vars" and out[k] == nil then
            out[k] = v
        end
    end
    return out
end

--- Registers a save-load migration rewriting `(old_owner, old_handler)` onto `target`.
function M.migrate_task(old_owner, old_handler, target, opts)
    if not (runtime and runtime.migrate_task_handler) then
        return
    end
    if target == nil or type(target) == "function" then
        runtime.migrate_task_handler(old_owner, old_handler, target)
        return
    end
    if type(target) ~= "string" or target == "" then
        error("std.task_migrations.migrate_task target must be hook_id string, fn, or nil", 2)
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

--- Migrates a legacy world-recurring task onto `hook_id` with `__ccb_every_tick = true`.
function M.migrate_world_every(old_owner, old_handler, hook_id, extra_args, target_owner)
    M.migrate_task(old_owner, old_handler, hook_id, {
        owner = target_owner,
        map_args = function(args)
            local out = table_std.shallow_copy(args)
            table_std.merge_into(out, extra_args)
            out.__ccb_every_tick = true
            return out
        end,
    })
end

--- Silently retires a removed legacy scheduled task on save load.
function M.retire_task(old_owner, old_handler)
    if runtime and runtime.migrate_task_handler then
        runtime.migrate_task_handler(old_owner, old_handler, nil)
    end
end

--- Retires a list of `{ old_owner, old_handler }` pairs.
function M.retire_tasks(entries)
    if type(entries) ~= "table" then
        error("std.task_migrations.retire_tasks expects a list of { owner, handler } entries", 2)
    end
    for i = 1, #entries do
        local e = entries[i]
        if type(e) == "table" and type(e[1]) == "string" and type(e[2]) == "string" then
            M.retire_task(e[1], e[2])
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

M.RETIRED_SHADOW_RECLAIMER_TASKS = build_retired_list()

--- Exposes tripoint string parsing for mod migration scripts.
M.parse_tripoint_if_string = var_std.parse_tripoint_if_string

--- Installs silent retirements for all deleted Shadow/Reclaimer tasks.
function M.install_retired_shadow_reclaimer_tasks()
    M.retire_tasks(M.RETIRED_SHADOW_RECLAIMER_TASKS)
end

--- Installs the RC5 legacy-save task migrations (`RESET_DREAM_COUNTER`, `afs_hack_unlock`, `Nunez_Travel_To_Tacoma`).
function M.install_rc5_task_migrations()
    if not (runtime and runtime.migrate_task_handler) then
        return
    end
    M.migrate_task("ccb", "eoc:EOC_RESET_DREAM_COUNTER", "dda:character_needs.reset_dream_counter", {
        owner = "ccb",
        map_args = function() return {} end,
    })
    -- Rescue legacy saves where Xedra scheduled eoc:EOC_RESET_DREAM_COUNTER under xedra_evolved.
    M.migrate_task("xedra_evolved", "eoc:EOC_RESET_DREAM_COUNTER", "dda:character_needs.reset_dream_counter", {
        owner = "ccb",
        map_args = function() return {} end,
    })
    M.migrate_task("aftershock_exoplanet", "eoc:EOC_afs_hack_unlock", "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock", {
        owner = "aftershock_exoplanet",
        map_args = function(args)
            return {
                furn_pos = var_std.parse_tripoint_if_string(args.furn_pos),
                difficulty = tonumber(args.difficulty),
                t_radius = tonumber(args.t_radius),
            }
        end,
    })
    M.migrate_task("ccb", "eoc:EOC_Nunez_Travel_To_Tacoma", "dda:refugee_factions.nunez_travel_to_tacoma", {
        owner = "ccb",
        map_args = function(args)
            return {
                refcenter_nunez_departure = var_std.parse_tripoint_if_string(args.refcenter_nunez_departure),
                tacoma_nunez_trailer_arrive = var_std.parse_tripoint_if_string(args.tacoma_nunez_trailer_arrive),
            }
        end,
    })
end

--- Installs both retired task rules and RC5 legacy save migrations.
function M.install_default_migrations()
    M.install_retired_shadow_reclaimer_tasks()
    M.install_rc5_task_migrations()
end

M.install_default_migrations()

return M
