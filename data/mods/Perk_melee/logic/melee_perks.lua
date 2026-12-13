local hooks = require("ccb_hooks")

hooks.define {
    id = "perk_melee:melee_perks.perk_shrug_off",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function()
        return true
    end,
}
