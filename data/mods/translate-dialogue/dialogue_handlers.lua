local ccb = require("ccb")
local services = ccb.services
local H = require("ccb_runtime_helpers").create()

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_line_2", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 28)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_no_talked_to_hub_2", function(ctx)
    return (H.global_var_num("talked_to_hub") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_no_exodii_knows_hub01_2", function(ctx)
    return (H.global_var_num("exodii_knows_hub01") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_line_2", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "sold") >= 100)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_no_npc_faction_trust_2", function(ctx)
    return (H.npc_faction_trust(H.npc(ctx)) >= (5))
end)
