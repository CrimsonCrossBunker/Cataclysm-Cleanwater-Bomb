-- No_Hope dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_act_old_guard_nec_commo_freq_none", function(ctx)
    H.receive_item(H.u(ctx), "necropolis_freq", 1, nil)
end)
