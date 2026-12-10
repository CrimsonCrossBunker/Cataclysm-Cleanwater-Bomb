-- Xedra_Evolved dialogue_chronomancer
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_chronomancer_chronomancer_menu_spell_conditions", function(ctx)
    return ((H.char_vitamin(H.u(ctx), "xedra_chronomancer_insight") >= H.var_num(H.u(ctx), "chronomancer_menu_insight_cost")) and (ctx:evaluate_conditional("chronomancer_menu_spell_conditions") == true))
end)

ccb.runtime.handler("dlg_cond_chronomancer_menu_settings_global_xedra_chronomancy_setting_2", function(ctx)
    return (H.global_var_num("global_xedra_chronomancy_setting_hide_insight_messages") == 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_menu_settings_global_xedra_chronomancy_setting", function(ctx)
    return (H.global_var_num("global_xedra_chronomancy_setting_hide_insight_messages") == 1)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_10", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_select", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_15", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_17", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_normalize_time") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_normalize_time") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_5", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_14", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_6", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_4", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_8", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_5", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_14", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_stop") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_16", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_stop") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_stop") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_15", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_location") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_10", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_location") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_location") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_2", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_11", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_3", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_paradox") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_7", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_paradox") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_paradox") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_7", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_chronal_acceleration") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_8", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_chronal_acceleration") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_chronal_acceleration") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_12", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_2", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_destabilizing_strikes") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_12", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_destabilizing_strikes") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_destabilizing_strikes") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_9", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stabilize_timeline") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_3", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_stabilize_timeline") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stabilize_timeline") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_11", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_9", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_select_4", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_13", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_menu_13", function(ctx)
    return (H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality") <= 0)
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_spell_level_6", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality") > 0) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality") < H.jmath_xedra_chronomancer_level(ctx, 1)))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select_2", function(ctx)
    return H.truthy(H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_LOOPING_WOUND"))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select", function(ctx)
    return H.truthy(H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_TIME_SLOWDOWN"))
end)

ccb.runtime.handler("dlg_cond_chronomancer_insight_menu_main_chronomancer_trait_menu_select_3", function(ctx)
    return H.truthy(H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_UNSTABLE_POWERS"))
end)

ccb.runtime.handler("dlg_act_chronomancer_spell_menu_select_chronomancer_menu_choice_id", function(ctx)
    H.copy_var("context", nil, "chronomancer_menu_choice_id", "actor", H.u(ctx), "chronomancer_menu_learn_id", ctx)
    local _a1 = H.u(ctx)
    local _sn2 = H.var_str("actor", H.u(ctx), ctx, "chronomancer_menu_learn_id", "")
    local _sg3 = (_sn2 ~= "") and H.safe_id("spell", _sn2) or nil
    if _a1 and _sg3 then services.spells.set_level(_a1, _sg3, 1) end
    local _a4 = H.u(ctx)
    local _vg5 = H.safe_id("vitamin", "xedra_chronomancer_insight")
    if _a4 and _vg5 then services.needs.modify_vitamin(_a4, _vg5, math.floor(-(H.var_num(H.u(ctx), "chronomancer_menu_insight_cost")))) end
    H.set_var("actor", H.u(ctx), ctx, "xedra_chronomancer_insight_count", H.char_vitamin(H.u(ctx), "xedra_chronomancer_insight"))
end)

ccb.runtime.handler("dlg_act_chronomancer_spell_level_select_chronomancer_menu_choice_id", function(ctx)
    H.copy_var("context", nil, "chronomancer_menu_choice_id", "actor", H.u(ctx), "chronomancer_menu_learn_id", ctx)
    local _a6 = H.u(ctx)
    local _sn7 = H.var_str("actor", H.u(ctx), ctx, "chronomancer_menu_learn_id", "")
    local _sg8 = (_sn7 ~= "") and H.safe_id("spell", _sn7) or nil
    if _a6 and _sg8 then services.spells.set_level(_a6, _sg8, math.floor((H.char_spell_level(_a6, _sn7)) + (1))) end
    local _a9 = H.u(ctx)
    local _vg10 = H.safe_id("vitamin", "xedra_chronomancer_insight")
    if _a9 and _vg10 then services.needs.modify_vitamin(_a9, _vg10, math.floor(-(H.var_num(H.u(ctx), "chronomancer_menu_insight_cost")))) end
    H.set_var("actor", H.u(ctx), ctx, "xedra_chronomancer_insight_count", H.char_vitamin(H.u(ctx), "xedra_chronomancer_insight"))
    services.messages.add(ctx:expand_text(services.translate("You improve the spell!")), "good")
end)

ccb.runtime.handler("dlg_act_chronomancer_trait_menu_select_chronomancer_menu_choice_id", function(ctx)
    H.copy_var("context", nil, "chronomancer_menu_choice_id", "actor", H.u(ctx), "chronomancer_menu_learn_id", ctx)
    H.lose_trait(H.u(ctx), H.var_str("actor", H.u(ctx), ctx, "chronomancer_menu_learn_id", ""))
    local _a11 = H.u(ctx)
    local _vg12 = H.safe_id("vitamin", "xedra_chronomancer_insight")
    if _a11 and _vg12 then services.needs.modify_vitamin(_a11, _vg12, math.floor(-(H.var_num(H.u(ctx), "chronomancer_menu_insight_cost")))) end
    H.set_var("actor", H.u(ctx), ctx, "xedra_chronomancer_insight_count", H.char_vitamin(H.u(ctx), "xedra_chronomancer_insight"))
end)

ccb.runtime.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting", function(ctx)
    H.set_var("global", nil, ctx, "global_xedra_chronomancy_setting_hide_insight_messages", 1)
end)

ccb.runtime.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting_2", function(ctx)
    H.set_var("global", nil, ctx, "global_xedra_chronomancy_setting_hide_insight_messages", 0)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_9", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_bubble", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (0 == 0))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_5", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_bubble", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_24", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_freeze_target", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_19", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_normalize_time") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_normalize_time", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_normalize_time"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_26", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", 80)
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 8)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_entropic_burst", true)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") >= 16))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_21", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_entropic_burst", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 8)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_30", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_revert_wound", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 4)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_revert_wound", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 4)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_11", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_loop", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_31", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_loop", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 5)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_23", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (15 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_stop", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_2", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") >= 20))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_4", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_stop") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_time_stop", true)) * 1.5))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 10)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_stop"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_revert_location", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 8)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_4", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") >= 16) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") >= 16)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_29", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_location") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_revert_location", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 8)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_location"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_22", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (15 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_cement_time", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_3", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") >= 16) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") >= 16)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_8", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_cement_time", true)) * 1.5))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 10)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_16", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (15 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_paradox", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_8", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time") >= 15) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst") >= 15) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") >= 15)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_7", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_paradox") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_paradox", true)) * 1.5))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 10)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_paradox"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_27", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_chronal_acceleration", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 8)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_25", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_chronal_acceleration") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_chronal_acceleration", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 8)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_chronal_acceleration"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_20", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_stable_loop", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_7", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop") >= 16))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_10", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_stable_loop", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 5)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_28", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_destabilizing_strikes", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 6)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_13", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_destabilizing_strikes") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_destabilizing_strikes", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 6)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_destabilizing_strikes"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_18", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_stabilize_timeline", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stabilize_timeline") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_stabilize_timeline", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_stabilize_timeline"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_17", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_reverse_entropy", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_15", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_reverse_entropy", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 3)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_14", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 6)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_6", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") >= 10))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_6", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 6)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_wound_causality"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_12", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (10 * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 6)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_9", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy") >= 10))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_32", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality") * H.char_spell_difficulty(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality", true)))
    H.set_var("context", nil, ctx, "chronomancer_menu_difficulty", 6)
    H.set_var("context", nil, ctx, "chronomancer_spell_level", H.char_spell_level(H.u(ctx), "xedra_chronomancer_rewrite_equipment_causality"))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_trait_menu_select", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", 50)
end)
