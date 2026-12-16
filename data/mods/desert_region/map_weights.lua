local ccb = require("ccb")
local hooks = require("ccb_hooks")
local variables = ccb.services.variables

hooks.define {
    id = "desert_region:map_weights.apply_vanilla_weights",
    kind = "action",
    params = {},
    run = function()
        local result = variables.set_global("vanilla_lake_weight", 0, { include_before = false })
        if not result.ok then error(result.error.message) end
        return true
    end,
}

ccb.runtime.handler("desert_region_vanilla_map_weights", function()
    return hooks.call("desert_region:map_weights.apply_vanilla_weights", {})
end)
ccb.runtime.on("game:game_begin", "desert_region_vanilla_map_weights")
