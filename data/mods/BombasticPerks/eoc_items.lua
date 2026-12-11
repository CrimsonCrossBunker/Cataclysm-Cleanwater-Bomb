local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("item_use_perk_absit_invidia_salt", function(payload)
    local ctx = E.H.ctx_new(payload and payload.character or nil, payload and payload.item or nil, {})
    E.H.run_eoc("EOC_PERK_ABSIT_INVIDIA_SALT", ctx)
    return 0
end)

do
    local item = ccb.content.Item { id = "salt", copy_from = "salt" }
    item:on_use("item_use_perk_absit_invidia_salt", "Activate", "Throw some salt over your shoulder.")
    ccb.content.replace(item)
end
