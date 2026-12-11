-- innawood dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_bgss_2", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) < 90)
end)

ccb.runtime.handler("dlg_cond_bgss_3", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 90)
end)
