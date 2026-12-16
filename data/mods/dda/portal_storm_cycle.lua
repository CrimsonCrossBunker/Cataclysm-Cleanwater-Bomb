local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
require("portal_storm")
local state = require("portal_storm_state")

local function avatar_or_nil()
    local ok, av = pcall(services.characters.avatar)
    return ok and av or nil
end

local function has_scheduled_hook(hook_id)
    local page = ccb.tasks.list("__ccb_hook_task", nil, 1024)
    for _, task in ipairs(page.items) do
        if type(task.payload) == "table" and task.payload.hook_id == hook_id then
            return true
        end
    end
    return false
end

hooks.define {
    id = "dda:portal_storm.cycle",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or avatar_or_nil()
        if services.gameplay.environment.dimension() == "default" then
            hooks.call("dda:portal_storm.begin_early", { actor = character })
        else
            hooks.call("dda:portal_storm.worsen", { actor = character })
        end
    end,
}

hooks.define {
    id = "dda:portal_storm.cycle_interval",
    kind = "action",
    params = {},
    run = function()
        local minimum = math.modf(state.number("ps_min_woc", 5 * 24 * 3600))
        local maximum = math.modf(state.number("ps_max_woc", 18 * 24 * 3600))
        return services.random.native_int(minimum, maximum)
    end,
}

local function schedule(character)
    local turns = math.tointeger(hooks.call("dda:portal_storm.cycle_interval", {}))
    if not turns then error("Portal storm interval must be an integer turn count") end
    local target = character or avatar_or_nil()
    hooks.schedule(turns, "dda:portal_storm.cycle_due", {}, target and { scope = "character", actor = target } or { scope = "world" })
end

hooks.define {
    id = "dda:portal_storm.cycle_due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or avatar_or_nil()
        hooks.call("dda:portal_storm.cycle", { actor = character })
        schedule(character)
    end,
}

hooks.define {
    id = "dda:portal_storm.cycle_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        if p.actor.subtype == "avatar" and not has_scheduled_hook("dda:portal_storm.cycle_due") then
            schedule(p.actor)
        end
    end,
}

ccb.runtime.handler("portal_storm_cycle_ready", function(event)
    hooks.call("dda:portal_storm.cycle_ready", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "portal_storm_cycle_ready")
