local ccb = require("ccb")
local services = ccb.services

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function npc_snap(ctx)
    local npc = ctx and ctx:interlocutor() or nil
    if not npc then
        return nil
    end
    local r = services.npcs.get(npc)
    if r and r.ok then
        return r.value
    end
    return nil
end

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_line_2", function()
    return (services.time.calendar().now.turns_since_cataclysm / 86400) >= 28
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_no_talked_to_hub_2", function()
    return global_num("talked_to_hub") == 1
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_no_exodii_knows_hub01_2", function()
    return global_num("exodii_knows_hub01") == 1
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_line_2", function(ctx)
    local s = npc_snap(ctx)
    return ((s and s.opinion and s.opinion.sold) or 0) >= 100
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_no_npc_faction_trust_2", function(ctx)
    local s = npc_snap(ctx)
    if not (s and s.faction) then
        return false
    end
    local r = services.factions.get(s.faction)
    local trusts = (r and r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0
    return trusts >= 5
end)
