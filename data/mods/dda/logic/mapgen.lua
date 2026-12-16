--- Mapgen runtime handlers for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")

ccb.runtime.handler("w16b_comp_ls_passcode", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    hooks.call("dda:portal_storm.ls_passcode_randomize", { actor = actor })
    hooks.call("dda:portal_storm.ls_passcode_selector", { actor = actor })
    return true
end)
