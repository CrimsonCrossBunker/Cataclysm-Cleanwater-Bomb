-- Isolation-Protocol dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_iso_balthazar_combat_assistance_line_iso_balthazar_aid_value", function(ctx)
    return (H.global_var_num("iso_balthazar_aid_value") > 11)
end)

ccb.runtime.handler("dlg_cond_iso_balthazar_combat_assistance_iso_balthazar_aid_value_2", function(ctx)
    return (H.global_var_num("iso_balthazar_aid_value") > 19)
end)

ccb.runtime.handler("dlg_cond_iso_balthazar_combat_assistance_iso_balthazar_aid_value", function(ctx)
    return (H.global_var_num("iso_balthazar_aid_value") > 24)
end)

ccb.runtime.handler("dlg_act_iso_balthazar", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "iso_balthazar_ally", 1)
    ccb.presentation.notice(ctx:expand_text(services.translate("You instantly collapse in pain as the machine worms its way into your mind, thankfully you lose consciousness before the agony becomes unbearable.")))
end)

ccb.runtime.handler("dlg_act_iso_balthazar_timer_talk_balthazar_finish_integration", function(ctx)
    do local _t = math.max(1, 602); if services.characters then ccb.tasks.after(_t, "eoc:EOC_talk_balthazar_finish_integration", nil) end end
end)

ccb.runtime.handler("dlg_act_iso_balthazar_combat_assistance_start_bcontrol", function(ctx)
    H.run_eoc("EOC_start_bcontrol", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_iso_balthazar_combat_assistance_start_shield", function(ctx)
    H.run_eoc("EOC_start_shield", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_iso_balthazar_combat_assistance_start_blackfire", function(ctx)
    H.run_eoc("EOC_start_blackfire", ctx, nil, nil, nil)
end)
