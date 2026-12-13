local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.override("hook_cap_base:cap.compute", {
    run = function(p)
        return p.x * 10, "overlay"
    end,
})

hooks.override("hook_cap_base:cap.when_only_query", {
    when = function(p)
        return p.x >= 2
    end,
})

hooks.wrap("hook_cap_base:cap.onion", function(next_fn, p)
    p.trace[#p.trace + 1] = "overlay:before"
    local out = next_fn(p)
    out[#out + 1] = "overlay:after"
    return out
end)

hooks.override("hook_cap_base:cap.sibling_target", {
    run = function(p)
        return p.n + 10, "overlay"
    end,
})

hooks.override("hook_cap_base:cap.marshal_echo", {
    run = function(p)
        local creature_snap = p.actor and ccb.services.creatures.snapshot(p.actor) or nil
        local item_snap = p.item and ccb.services.items.snapshot(p.item, 0) or nil
        local veh_snap = p.veh and ccb.services.vehicles.get(p.veh) or nil
        local summary = {
            prim_int = p.prim_int,
            prim_num = p.prim_num,
            prim_bool = p.prim_bool,
            prim_str = p.prim_str,
            pt_x = p.pt and p.pt.x or nil,
            pt_y = p.pt and p.pt.y or nil,
            tp_z = p.tp and p.tp.z or nil,
            actor_valid = p.actor ~= nil and p.actor:is_valid() or false,
            actor_name = creature_snap and creature_snap.ok and creature_snap.value.name or nil,
            item_valid = p.item ~= nil and p.item:is_valid() or false,
            item_id = item_snap and item_snap.ok and item_snap.value.id.value or nil,
            veh_valid = p.veh ~= nil and p.veh:is_valid() or false,
            veh_name = veh_snap and veh_snap.ok and veh_snap.value.name or nil,
            zone_kind = p.zone and p.zone.kind or nil,
            zone_name = p.zone and p.zone.name or nil,
            zone_token_valid = p.zone_token ~= nil and type(p.zone_token) == "userdata"
                and p.zone_token:is_valid() or false,
            zone_token_name = p.zone_token and p.zone_token.name or nil,
            nested_val = p.nested and p.nested.inner and p.nested.inner[2]
                and p.nested.inner[2].label or nil,
        }
        return {
            summary = summary,
            pt = p.pt,
            tp = p.tp,
            actor = p.actor,
            item = p.item,
            veh = p.veh,
            zone = p.zone,
            zone_token = p.zone_token,
            nested = p.nested,
        }, "overlay_echo"
    end,
})

hooks.override("hook_cap_base:cap.marshal_any", {
    run = function(p)
        return p, "overlay_any"
    end,
})

hooks.define {
    id = "hook_cap_overlay:cap.return_closure",
    kind = "action",
    params = {},
    run = function()
        return function()
            return 1
        end
    end,
}

hooks.define {
    id = "hook_cap_overlay:cap.cross_b",
    kind = "action",
    params = { remaining = "int" },
    run = function(p)
        if p.remaining <= 0 then
            return 0
        end
        return 1 + hooks.call("hook_cap_base:cap.cross_a", { remaining = p.remaining - 1 })
    end,
}

hooks.on("hook_cap_base:cap.on_event", function(p)
    local r = ccb.services.variables.get_global("hook_cap_event_log")
    local log = (r.ok and r.value.exists and type(r.value.value) == "string") and r.value.value or ""
    ccb.services.variables.set_global("hook_cap_event_log", log .. "overlay:" .. p.tag .. ";")
end)
