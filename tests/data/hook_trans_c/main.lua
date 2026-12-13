local ccb = require("ccb")
local services = ccb.services

local E = { run = {}, cond = {}, dyn_cond = {} }
local H = require("ccb_runtime_helpers").attach({}, E)
local EOC = E.run
local COND = E.cond

EOC["EOC_X_TRANSITION_TEST"] = function(ctx)
    local cur = tonumber(ccb.state.world.get("trans_c_calls")) or 0
    ccb.state.world.set("trans_c_calls", cur + 1)
    local amt = (ctx and ctx.get_number and ctx:get_number("amount")) or 0
    ccb.state.world.set("trans_c_last_amount", amt)
    local u = ctx and ctx:alpha() or nil
    local npc = ctx and ctx:beta() or nil
    ccb.state.world.set("trans_c_has_u", u ~= nil)
    ccb.state.world.set("trans_c_has_npc", npc ~= nil)
    if u ~= nil then
        ccb.services.variables.set(u, "trans_c_actor_amount", amt)
    end
    return true
end

COND["EOC_X_TRANSITION_TEST"] = function(ctx)
    local cur = tonumber(ccb.state.world.get("trans_c_cond_calls")) or 0
    ccb.state.world.set("trans_c_cond_calls", cur + 1)
    local thr = (ctx and ctx.get_number and ctx:get_number("threshold")) or 0
    return thr >= 100
end

for eid, fn in pairs(EOC) do
    ccb.runtime.handler("eoc:" .. eid, function(payload)
        local p = type(payload) == "table" and payload or nil
        local u = p and (p.u or p.creature or p.character or p.avatar_id) or (not p and payload) or services.characters.avatar()
        local npc = p and p.npc or nil
        local vars = (p and type(p.vars) == "table" and p.vars)
            or (p and type(p.payload) == "table" and p.payload)
            or (p or {})
        return fn(H.ctx_new(u, npc, vars))
    end)
end

for eid, cfn in pairs(COND) do
    ccb.runtime.handler("eoc_test:" .. eid, function(payload)
        local p = type(payload) == "table" and payload or nil
        local u = p and (p.u or p.creature or p.character or p.avatar_id) or (not p and payload) or services.characters.avatar()
        local npc = p and p.npc or nil
        local vars = (p and type(p.vars) == "table" and p.vars)
            or (p and type(p.payload) == "table" and p.payload)
            or (p or {})
        return cfn(H.ctx_new(u, npc, vars)) == true
    end)
end
