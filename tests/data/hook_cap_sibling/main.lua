local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.wrap("hook_cap_base:cap.onion", function(next_fn, p)
    p.trace[#p.trace + 1] = "sibling:before"
    local out = next_fn(p)
    out[#out + 1] = "sibling:after"
    return out
end)

hooks.override("hook_cap_base:cap.sibling_target", {
    run = function(p)
        return p.n + 20, "sibling"
    end,
})

hooks.on("hook_cap_base:cap.on_event", function(p)
    local r = ccb.services.variables.get_global("hook_cap_event_log")
    local log = (r.ok and r.value.exists and type(r.value.value) == "string") and r.value.value or ""
    ccb.services.variables.set_global("hook_cap_event_log", log .. "sibling:" .. p.tag .. ";")
end)
