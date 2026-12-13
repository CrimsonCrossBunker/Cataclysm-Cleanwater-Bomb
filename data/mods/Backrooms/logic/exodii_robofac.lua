local hooks = require("ccb_hooks")

hooks.define {
    id = "backrooms:exodii_robofac.balthazar_check_progress",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function()
        return true
    end,
}
