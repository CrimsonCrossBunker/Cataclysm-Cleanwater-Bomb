local hooks = require("ccb_hooks")

-- Overrides dda's roadstop camper encounter when XedraWood is loaded.
hooks.override("dda:refugee_factions.randenc_roadstop_camper_add", {
    run = function()
        return true
    end,
})
