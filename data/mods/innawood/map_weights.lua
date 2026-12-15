local ccb = require("ccb")
local hooks = require("ccb_hooks")
local variables = ccb.services.variables

hooks.define {
    id = "innawood:map_weights.apply_vanilla_weights",
    kind = "action",
    params = {},
    run = function()
        local result = variables.set_global("vanilla_trail_intersection_weight", 0, { include_before = false })
        if not result.ok then error(result.error.message) end
        return true
    end,
}

ccb.runtime.handler("innawood_vanilla_map_weights", function()
    return hooks.call("innawood:map_weights.apply_vanilla_weights", {})
end)
ccb.runtime.on("game:game_begin", "innawood_vanilla_map_weights")
