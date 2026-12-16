local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.define {
    id = "aftershock_exoplanet:portal_storm.cycle",
    kind = "action",
    params = { actor = "character?" },
    run = function()
    end,
}

hooks.define {
    id = "aftershock_exoplanet:portal_storm.cycle_interval",
    kind = "action",
    params = {},
    run = function()
        return ccb.services.random.native_int(10 * 24 * 3600, 11 * 24 * 3600)
    end,
}

hooks.wrap("dda:portal_storm.cycle", function(_, p)
    return hooks.call("aftershock_exoplanet:portal_storm.cycle", { actor = p and p.actor or nil })
end)

hooks.wrap("dda:portal_storm.cycle_interval", function()
    return hooks.call("aftershock_exoplanet:portal_storm.cycle_interval", {})
end)
