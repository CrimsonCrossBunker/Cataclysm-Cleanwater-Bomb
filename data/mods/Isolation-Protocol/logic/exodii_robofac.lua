local hooks = require("ccb_hooks")

hooks.define({
    id = "isolation_protocol:exodii_robofac.balthazar_check_progress",
    kind = "action",
    params = { actor = "character?" },
    run = function(_)
        return true
    end,
})
