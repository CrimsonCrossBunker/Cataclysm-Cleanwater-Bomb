local ccb = require("ccb")
local hooks = require("ccb_hooks")
local variables = ccb.services.variables

hooks.define {
    id = "hunvre:map_weights.apply_vanilla_weights",
    kind = "action",
    params = {},
    run = function()
        local result = variables.set_global("vanilla_road_weight", 0, { include_before = false })
        if not result.ok then error(result.error.message) end
        return true
    end,
}

ccb.runtime.handler("hunvre_vanilla_map_weights", function()
    return hooks.call("hunvre:map_weights.apply_vanilla_weights", {})
end)
ccb.runtime.on("game:game_begin", "hunvre_vanilla_map_weights")
