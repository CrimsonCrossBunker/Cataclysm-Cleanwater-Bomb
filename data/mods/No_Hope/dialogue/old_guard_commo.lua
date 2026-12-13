local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

hooks.define {
    id = "no_hope:dialogue.grant_necropolis_freq",
    kind = "action",
    params = {
        actor = "character?",
    },
    run = function(p)
        if not p.actor then
            return false
        end
        local ok, item_id = pcall(services.types.id, "item", "necropolis_freq")
        if not ok or not item_id or not item_id:is_valid() then
            return false
        end
        services.inventory.receive_item(p.actor, item_id, 1, nil)
        return true
    end,
}

ccb.runtime.handler("dlg_act_old_guard_nec_commo_freq_none", function(ctx)
    hooks.call("no_hope:dialogue.grant_necropolis_freq", {
        actor = ctx and ctx:speaker() or nil,
    })
end)
