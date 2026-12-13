local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function global_number(key)
    local res = services.variables.get_global_number(key)
    if not res.ok or not res.value or not res.value.exists or res.value.value == nil then
        return 0
    end
    return res.value.value
end

hooks.define {
    id = "hunvre:dialogue.elevator_absent",
    kind = "query",
    params = {},
    run = function()
        return global_number("elevator_present") == 0
    end,
}

ccb.runtime.handler("dlg_cond_elevator_controls_start_elevator_present", function()
    return hooks.query("hunvre:dialogue.elevator_absent", {})
end)

ccb.runtime.handler("dlg_act_elevator_controls_start_success_elevator_controls_call", function(ctx)
    hooks.call("hunvre:elevator.controls_call", {
        actor = ctx and ctx:speaker() or nil,
        target = ctx and ctx:interlocutor() or nil,
    })
end)
