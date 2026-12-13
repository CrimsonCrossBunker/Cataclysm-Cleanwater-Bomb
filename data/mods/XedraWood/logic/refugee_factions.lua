local hooks = require("ccb_hooks")

-- Overrides dda's roadstop camper encounter when XedraWood is loaded (Stage 2 alias in ccb_hooks_transition.lua).
hooks.define {
    id = "xedrawood:refugee_factions.randenc_roadstop_camper_add",
    kind = "action",
    params = { actor = "creature?" },
    run = function()
        return true
    end,
}
