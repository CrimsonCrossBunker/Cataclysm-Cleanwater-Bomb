local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

local EOC = E.run
local COND = E.cond
EOC["EOC_MA_DEBUG_GETHIT"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The wound triggers your rare disease, Bleedalotitis - fortunately you have a lot of blood.")), "mixed")
    do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('field', "fd_blood"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_blood", { radius = 10, intensity = 1 }) end end
    return true
end
ccb.runtime.handler("eoc:EOC_MA_DEBUG_GETHIT", function(payload)
    local p = type(payload) == "table" and payload or nil
    local u = p and (p.u or p.creature or p.character or p.avatar_id) or (not p and payload) or services.characters.avatar()
    local npc = p and p.npc or nil
    local vars = (p and p.vars) or {}
    EOC["EOC_MA_DEBUG_GETHIT"](H.ctx_new(u, npc, vars))
end)

ccb.runtime.handler("ma_kill_debug_biolum3_activated", function(payload)
    local ctx = E.H.ctx_new(payload and payload.character or nil, nil, {})
    E.H.run_eoc("EOC_BIOLUM3_activated", ctx)
end)
ccb.runtime.handler("ma_gethit_debug_ma_debug_gethit", function(payload)
    local ctx = E.H.ctx_new(payload and payload.character or nil, nil, {})
    E.H.run_eoc("EOC_MA_DEBUG_GETHIT", ctx)
end)
