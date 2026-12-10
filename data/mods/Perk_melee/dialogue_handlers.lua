-- Perk_melee dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_ma_perk_menu_select_ma_perk_menu_main", function(ctx)
    return ((ctx:evaluate_conditional("perk_condition") == true) and (H.var_num(H.u(ctx), "num_ma_perks") > 0))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_ma_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", (0 == 0))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_tempo_ma_perk_menu_select_2", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_COMBAT_TEMPO") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_tempo_ma_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "MELEE_PERK_COMBAT_TEMPO") == 1) and (H.char_has_trait(H.u(ctx), "MELEE_PERK_COMBAT_TEMPO_2") == 1)))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_momentum_ma_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_MOMENTUM") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_momentum_ma_perk_menu_select_2", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "MELEE_PERK_MOMENTUM") == 1) and (H.char_has_trait(H.u(ctx), "MELEE_PERK_DODGE") == 1)))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_insight_ma_perk_menu_select_2", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_INSIGHT") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_insight_ma_perk_menu_select_3", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_MYSTIC_SHOT") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_insight_ma_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_SIXTH_SENSE") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_poise_ma_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_POISE") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_standalone_ma_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "MELEE_PERK_EXECUTION") == 1))
end)

ccb.runtime.handler("dlg_act_ma_perk_menu_select_trait_id", function(ctx)
    H.mutate_towards(H.u(ctx), H.var_str("context", nil, ctx, "trait_id", ""), "ANY", false)
    H.set_var("actor", H.u(ctx), ctx, "num_ma_perks", (H.var_num(H.u(ctx), "num_ma_perks")) - 1)
end)
