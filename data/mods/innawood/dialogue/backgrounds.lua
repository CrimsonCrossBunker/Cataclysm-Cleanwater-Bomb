local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function days_since_cataclysm()
    return services.time.calendar().now.turns_since_cataclysm / 86400
end

hooks.define {
    id = "innawood:dialogue.bgss_early_cataclysm",
    kind = "query",
    params = {},
    run = function()
        return days_since_cataclysm() < 90
    end,
}

ccb.runtime.handler("dlg_cond_bgss_2", function()
    return hooks.query("innawood:dialogue.bgss_early_cataclysm", {})
end)

ccb.runtime.handler("dlg_cond_bgss_3", function()
    return not hooks.query("innawood:dialogue.bgss_early_cataclysm", {})
end)
