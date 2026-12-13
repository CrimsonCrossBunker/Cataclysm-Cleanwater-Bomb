--- Exodii/Robofac compatibility stub under aftershock_exoplanet namespace until Stage 4 dda migration.
local hooks = require("ccb_hooks")

hooks.define {
    id = "aftershock_exoplanet:exodii_robofac.balthazar_check_progress",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function(_)
        return true
    end,
}
