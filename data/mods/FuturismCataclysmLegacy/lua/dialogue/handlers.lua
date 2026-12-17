local ccb = require("ccb")
local services = ccb.services

local function autodoc_wait_elapsed(ctx)
    local actor = ctx and ctx:speaker() or nil
    if not actor then
        return -1
    end
    local r = services.variables.get_number(actor, "timer_hub_waiting_on_autodoc")
    if not (r and r.ok and r.value and r.value.exists and r.value.value ~= nil) then
        return -1
    end
    return services.turn() - r.value.value
end

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_line", function(ctx)
    return autodoc_wait_elapsed(ctx) >= 1209600
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_no_2", function(ctx)
    return autodoc_wait_elapsed(ctx) >= 1036800
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_no", function(ctx)
    return autodoc_wait_elapsed(ctx) >= 604800
end)

ccb.runtime.handler("dlg_cond_mission_robofac_intercom_circuit_safari_offer_line_hub01_told", function()
    local r = services.variables.get_global_number("hub01_told_u_about_warehouse_autodoc")
    return r ~= nil and r.ok and r.value and r.value.exists and r.value.value == 1
end)
