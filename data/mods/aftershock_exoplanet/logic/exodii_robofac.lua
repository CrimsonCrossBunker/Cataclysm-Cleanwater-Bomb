--- Native dda override disabling Exodii/Balthazar progression in Aftershock: Exoplanet.
local hooks = require("ccb_hooks")

hooks.override("dda:exodii_robofac.balthazar_check_progress", {
    when = function()
        return true
    end,
    run = function(_)
        return true
    end,
})
