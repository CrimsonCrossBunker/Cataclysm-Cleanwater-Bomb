local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local variables = services.variables

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function number(key, fallback)
    return checked(variables.get_global_number(key)).value or fallback or 0
end

hooks.define {
    id = "skyisland:portal_storm_cycle.cycle",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p and p.actor or nil
        if services.gameplay.environment.dimension() == "default" then
            checked(variables.set_global("saved_portal_storms", number("saved_portal_storms") + 1,
                { include_before = false }))
            return true
        elseif number("saved_portal_storms") > 0 then
            hooks.call("dda:portal_storm.begin_early", { actor = character })
            checked(variables.set_global("saved_portal_storms", number("saved_portal_storms") - 1,
                { include_before = false }))
            return true
        end
        return false
    end,
}

hooks.define {
    id = "skyisland:portal_storm_cycle.cycle_interval",
    kind = "action",
    params = {},
    run = function()
        local minimum = math.modf(number("ps_min_woc", 5 * 24 * 3600))
        local maximum = math.modf(number("ps_max_woc", 18 * 24 * 3600))
        return services.random.native_int(minimum, maximum)
    end,
}

hooks.wrap("dda:portal_storm.cycle", function(_, p)
    return hooks.call("skyisland:portal_storm_cycle.cycle", { actor = p and p.actor or nil })
end)

hooks.wrap("dda:portal_storm.cycle_interval", function()
    return hooks.call("skyisland:portal_storm_cycle.cycle_interval", {})
end)
