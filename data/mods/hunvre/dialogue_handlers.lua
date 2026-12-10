-- hunvre dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_elevator_controls_start_elevator_present", function(ctx)
    return (H.global_var_num("elevator_present") == 0)
end)

ccb.runtime.handler("dlg_act_elevator_controls_start_success_elevator_controls_call", function(ctx)
    H.run_eoc("EOC_elevator_controls_call", ctx, nil, nil, nil)
end)
