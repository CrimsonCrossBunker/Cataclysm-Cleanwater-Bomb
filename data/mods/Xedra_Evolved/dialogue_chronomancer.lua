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
    E.apply_chronomancer_menu_purchase(ctx, "learn_spell")
end)

ccb.runtime.handler("dlg_act_chronomancer_spell_level_select_chronomancer_menu_choice_id", function(ctx)
    E.apply_chronomancer_menu_purchase(ctx, "upgrade_spell")
end)

ccb.runtime.handler("dlg_act_chronomancer_trait_menu_select_chronomancer_menu_choice_id", function(ctx)
    E.apply_chronomancer_menu_purchase(ctx, "remove_trait")
end)

ccb.runtime.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting", function(ctx)
    H.set_var("global", nil, ctx, "global_xedra_chronomancy_setting_hide_insight_messages", 1)
end)

ccb.runtime.handler("dlg_act_chronomancer_menu_settings_global_xedra_chronomancy_setting_2", function(ctx)
    H.set_var("global", nil, ctx, "global_xedra_chronomancy_setting_hide_insight_messages", 0)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_9", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_time_bubble", 3, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_5", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (0 == 0))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_5", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_time_bubble", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_24", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_time_freeze_target", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_19", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_normalize_time", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_26", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_entropic_burst", 8, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") >= 16))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_21", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_entropic_burst", 8)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_30", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_revert_wound", 4, 10, true)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_3", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_revert_wound", 4)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_11", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_time_loop", 5, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_31", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_time_loop", 5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_23", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_time_stop", 10, 15)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_2", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") >= 20))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_4", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_time_stop", 10, 1.5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_revert_location", 8, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_4", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") >= 16) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") >= 16)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_29", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_revert_location", 8)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_22", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_cement_time", 10, 15)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_3", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_freeze_target") >= 16) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_bubble") >= 16)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_8", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_cement_time", 10, 1.5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_16", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_paradox", 10, 15)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_8", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", ((H.char_spell_level(H.u(ctx), "xedra_chronomancer_cement_time") >= 15) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_entropic_burst") >= 15) and (H.char_spell_level(H.u(ctx), "xedra_chronomancer_stable_loop") >= 15)))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_7", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_paradox", 10, 1.5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_27", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_chronal_acceleration", 8, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_25", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_chronal_acceleration", 8)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_20", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_stable_loop", 5, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_7", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_time_loop") >= 16))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_10", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_stable_loop", 5)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_28", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_destabilizing_strikes", 6, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_13", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_destabilizing_strikes", 6)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_18", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_stabilize_timeline", 3, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_2", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_stabilize_timeline", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_17", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_reverse_entropy", 3, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_15", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_reverse_entropy", 3)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_14", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_rewrite_wound_causality", 6, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_6", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_revert_wound") >= 10))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_6", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_rewrite_wound_causality", 6)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_12", function(ctx)
    E.set_chronomancer_learn_cost(ctx, "xedra_chronomancer_rewrite_equipment_causality", 6, 10)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_spell_9", function(ctx)
    ctx:set_conditional("chronomancer_menu_spell_conditions", (H.char_spell_level(H.u(ctx), "xedra_chronomancer_reverse_entropy") >= 10))
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_menu_difficulty_32", function(ctx)
    E.set_chronomancer_upgrade_cost(ctx, "xedra_chronomancer_rewrite_equipment_causality", 6)
end)

ccb.runtime.handler("dlg_act_chronomancer_insight_menu_main_chronomancer_trait_menu_select", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "chronomancer_menu_insight_cost", 50)
end)
