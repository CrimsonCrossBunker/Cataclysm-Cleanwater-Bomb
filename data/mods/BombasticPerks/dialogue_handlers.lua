-- BombasticPerks dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_perk_menu_select_perk_menu_main", function(ctx)
    return (((H.var_num(H.u(ctx), "no_prerecs") > 0) or (ctx:evaluate_conditional("perk_condition") == true)) and (H.var_num(H.u(ctx), "num_perks") > 0))
end)

ccb.runtime.handler("dlg_cond_perk_menu_select_playstyle_perk_menu_main", function(ctx)
    return (((H.var_num(H.u(ctx), "no_prerecs") > 0) or (ctx:evaluate_conditional("perk_condition") == true)) and (H.var_num(H.u(ctx), "playstyle_perks_available") >= 1) and (H.var_num(H.u(ctx), "num_perks") > 0))
end)

ccb.runtime.handler("dlg_cond_perk_menu_main_perk_menu_playstyle", function(ctx)
    return (H.var_num(H.u(ctx), "no_playstyle") == 0)
end)

ccb.runtime.handler("dlg_cond_perk_menu_main_magiclysm", function(ctx)
    return services.gameplay.mods.is_loaded("magiclysm")
end)

ccb.runtime.handler("dlg_cond_perk_menu_main_mindovermatter", function(ctx)
    return services.gameplay.mods.is_loaded("mindovermatter")
end)

ccb.runtime.handler("dlg_cond_perk_menu_playstyle_skyisland", function(ctx)
    return (not ((H.char_has_trait(H.u(ctx), "perk_secret_closet_teleporter_paths") == 1) or services.gameplay.mods.is_loaded("skyisland")))
end)

ccb.runtime.handler("dlg_cond_perk_menu_metamagic_magiclysm_xedra_evolved", function(ctx)
    return ((not (H.char_has_trait(H.u(ctx), "perk_metamagic_silent") == 1)) and (services.gameplay.mods.is_loaded("magiclysm") or services.gameplay.mods.is_loaded("xedra_evolved")))
end)

ccb.runtime.handler("dlg_cond_perk_menu_metamagic_magiclysm_xedra_evolved_2", function(ctx)
    return ((not (H.char_has_trait(H.u(ctx), "perk_metamagic_still") == 1)) and (services.gameplay.mods.is_loaded("magiclysm") or services.gameplay.mods.is_loaded("xedra_evolved")))
end)

ccb.runtime.handler("dlg_cond_perk_menu_config_notifications_2", function(ctx)
    return (H.var_num(H.u(ctx), "no_notifications") ~= 0)
end)

ccb.runtime.handler("dlg_cond_perk_menu_config_notifications", function(ctx)
    return (H.var_num(H.u(ctx), "no_notifications") ~= 1)
end)

ccb.runtime.handler("dlg_cond_perk_menu_config_exp_to_level_3", function(ctx)
    return (H.var_num(H.u(ctx), "exp_per_level") ~= 0)
end)

ccb.runtime.handler("dlg_cond_perk_menu_config_exp_to_level_4", function(ctx)
    return (H.var_num(H.u(ctx), "exp_per_level") ~= 300)
end)

ccb.runtime.handler("dlg_cond_perk_menu_config_exp_to_level_2", function(ctx)
    return (H.var_num(H.u(ctx), "exp_per_level") ~= 1000)
end)

ccb.runtime.handler("dlg_cond_perk_menu_config_exp_to_level", function(ctx)
    return (H.var_num(H.u(ctx), "exp_per_level") ~= 10000)
end)

ccb.runtime.handler("dlg_cond_perk_menu_requirements_perk_menu_config", function(ctx)
    return (H.var_num(H.u(ctx), "no_prerecsl") ~= 0)
end)

ccb.runtime.handler("dlg_cond_perk_menu_requirements_perk_menu_config_2", function(ctx)
    return (H.var_num(H.u(ctx), "no_prerecsl") ~= 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_select_trait_id", function(ctx)
    H.mutate_towards(H.u(ctx), H.var_str("context", nil, ctx, "trait_id", ""), "ANY", false)
    H.set_var("actor", H.u(ctx), ctx, "num_perks", (H.var_num(H.u(ctx), "num_perks")) - 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_select_playstyle_trait_id", function(ctx)
    H.mutate_towards(H.u(ctx), H.var_str("context", nil, ctx, "trait_id", ""), "ANY", false)
    H.set_var("actor", H.u(ctx), ctx, "num_perks", (H.var_num(H.u(ctx), "num_perks")) - 1)
    H.set_var("actor", H.u(ctx), ctx, "playstyle_perks_available", (H.var_num(H.u(ctx), "playstyle_perks_available")) - 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_15", function(ctx)
    ctx:set_conditional("perk_condition", ((H.var_num(H.u(ctx), "current_level") >= 8) and (not (H.char_has_trait(H.u(ctx), "perk_STR_UP_2") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_9", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_STR_UP") == 1) and (H.var_num(H.u(ctx), "current_level") >= 20)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_46", function(ctx)
    ctx:set_conditional("perk_condition", ((H.var_num(H.u(ctx), "current_level") >= 8) and (not (H.char_has_trait(H.u(ctx), "perk_DEX_UP_2") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_4", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_DEX_UP") == 1) and (H.var_num(H.u(ctx), "current_level") >= 20)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_12", function(ctx)
    ctx:set_conditional("perk_condition", ((H.var_num(H.u(ctx), "current_level") >= 8) and (not (H.char_has_trait(H.u(ctx), "perk_INT_UP_2") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_54", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_INT_UP") == 1) and (H.var_num(H.u(ctx), "current_level") >= 20)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_38", function(ctx)
    ctx:set_conditional("perk_condition", ((H.var_num(H.u(ctx), "current_level") >= 8) and (not (H.char_has_trait(H.u(ctx), "perk_PER_UP_2") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_7", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_PER_UP") == 1) and (H.var_num(H.u(ctx), "current_level") >= 20)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_27", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "perception_base") + H.char_stat(H.u(ctx), "perception_bonus")) >= 13) or (H.char_has_trait(H.u(ctx), "SPIRITUAL") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_17", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "strength_base") + H.char_stat(H.u(ctx), "strength_bonus")) >= 13) and (H.var_num(H.u(ctx), "current_level") >= 12)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_26", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 13) and (H.var_num(H.u(ctx), "current_level") >= 12)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_22", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "perception_base") + H.char_stat(H.u(ctx), "perception_bonus")) >= 13) and (H.var_num(H.u(ctx), "current_level") >= 12)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_13", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "strength_base") + H.char_stat(H.u(ctx), "strength_bonus")) >= 12) or (H.char_has_trait(H.u(ctx), "perk_STR_UP_2") == 1) or (H.char_has_trait(H.u(ctx), "perk_way_closedfist") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu", function(ctx)
    ctx:set_conditional("perk_condition", (0 == 0))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_40", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_any_trait(H.u(ctx), { "FLIMSY", "FLIMSY2", "FLIMSY3", "GLASSJAW" }))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_45", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_built_tough") == 1) and (H.var_num(H.u(ctx), "current_level") >= 6)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_53", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "swimming") >= 4))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_30", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "swimming") >= 3))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_49", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "bashing") >= 4) or (H.char_skill(H.u(ctx), "unarmed") >= 4)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_16", function(ctx)
    ctx:set_conditional("perk_condition", ((not (H.char_has_trait(H.u(ctx), "GLASSJAW") == 1)) and ((H.char_skill(H.u(ctx), "unarmed") >= 4) or (H.char_skill(H.u(ctx), "melee") >= 4))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_20", function(ctx)
    ctx:set_conditional("perk_condition", ((not ((H.char_has_trait(H.u(ctx), "perk_way_closedfist") == 1) or (H.char_has_trait(H.u(ctx), "perk_way_pinchedfingers") == 1))) and ((H.char_skill(H.u(ctx), "unarmed") >= 4) and (H.char_skill(H.u(ctx), "cutting") >= 4))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_57", function(ctx)
    ctx:set_conditional("perk_condition", ((not ((H.char_has_trait(H.u(ctx), "perk_way_openpalm") == 1) or (H.char_has_trait(H.u(ctx), "perk_way_pinchedfingers") == 1))) and ((H.char_skill(H.u(ctx), "unarmed") >= 4) and (H.char_skill(H.u(ctx), "bashing") >= 4))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_10", function(ctx)
    ctx:set_conditional("perk_condition", ((not ((H.char_has_trait(H.u(ctx), "perk_way_closedfist") == 1) or (H.char_has_trait(H.u(ctx), "perk_way_openpalm") == 1))) and ((H.char_skill(H.u(ctx), "unarmed") >= 4) and (H.char_skill(H.u(ctx), "stabbing") >= 4))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_28", function(ctx)
    ctx:set_conditional("perk_condition", ((not (H.char_has_trait(H.u(ctx), "perk_bloody_mess") == 1)) and ((H.char_skill(H.u(ctx), "melee") >= 5) or (H.char_skill(H.u(ctx), "gun") >= 5))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_42", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "survival") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_25", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "pistol") >= 3))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_31", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_trait(H.u(ctx), "perk_twice_shy") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_8", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_trait(H.u(ctx), "perk_vengeful") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_50", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_has_trait(H.u(ctx), "SOCIAL1") == 1) or (H.char_has_trait(H.u(ctx), "SOCIAL2") == 1)) and (not (H.char_has_any_trait(H.u(ctx), { "PRED1", "PRED2", "PRED3", "PRED4", "SAPIOVORE" })))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_23", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_trait(H.u(ctx), "LIGHTEATER") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_3", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "swimming") >= 5))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_35", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_has_trait(H.u(ctx), "perk_tuck_and_roll") == 1) and (H.char_skill(H.u(ctx), "swimming") >= 7)) or (services.proficiencies.has_id_text(H.u(ctx), "prof_parkour").value == true) or (((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 13) and (H.char_skill(H.u(ctx), "swimming") >= 5))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_48", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_built_tough") == 1) and (not (H.char_has_any_trait(H.u(ctx), { "MORE_PAIN", "MORE_PAIN2", "MORE_PAIN3" })))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_56", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "survival") >= 4))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_41", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_tingly") == 1) and (H.var_num(H.u(ctx), "current_level") >= 8)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_59", function(ctx)
    ctx:set_conditional("perk_condition", ((((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 12) or (H.char_has_trait(H.u(ctx), "perk_DEX_UP_2") == 1)) and (H.var_num(H.u(ctx), "current_level") >= 6)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_39", function(ctx)
    ctx:set_conditional("perk_condition", ((H.var_num(H.u(ctx), "current_level") >= 6) and (((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 10) or (H.char_has_trait(H.u(ctx), "perk_jumpy") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_47", function(ctx)
    ctx:set_conditional("perk_condition", ((((((H.char_skill(H.u(ctx), "chemistry") + H.char_skill(H.u(ctx), "cooking")) + H.char_skill(H.u(ctx), "fabrication")) + H.char_skill(H.u(ctx), "tailor")) + H.char_skill(H.u(ctx), "electronics")) + H.char_skill(H.u(ctx), "survival")) >= 12))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_51", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "PACIFIST") == 1))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_36", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "swimming") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_61", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_any_trait(H.u(ctx), { "SQUEAMISH", "VEGETARIAN", "HERBIVORE", "VEGAN" }))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_21", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_blood_drinker") == 1) and (H.var_num(H.u(ctx), "current_level") >= 9)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_60", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "perception_base") + H.char_stat(H.u(ctx), "perception_bonus")) >= 10) or (services.proficiencies.has_id_text(H.u(ctx), "prof_spotting").value == true)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_33", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "SPIRITUAL") == 1))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_5", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "firstaid") >= 4))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_37", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "melee") >= 5) and ((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 10) and (H.char_proficiency(H.u(ctx), "prof_fencing_weapons_pro", "percent") >= 100)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_44", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_artifact_resonance_detection") == 1) and (not (H.char_has_trait(H.u(ctx), "perk_artifact_resonance_exploitation") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_29", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_artifact_resonance_detection") == 1) and (not (H.char_has_trait(H.u(ctx), "perk_artifact_resonance_reduction") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_43", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "chemistry") >= 4) or (H.char_skill(H.u(ctx), "cooking") >= 4) or (H.char_skill(H.u(ctx), "fabrication") >= 4) or (H.char_skill(H.u(ctx), "tailor") >= 4) or (H.char_skill(H.u(ctx), "electronics") >= 4)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_6", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_any_trait(H.u(ctx), { "perk_nocturnal", "INSOMNIA" }))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_62", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 10))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_52", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_trait(H.u(ctx), "perk_noctural") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 12) or (H.char_skill(H.u(ctx), "dodge") >= 6)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_11", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "dodge") >= 8) and (H.char_has_trait(H.u(ctx), "perk_lucky_dodge") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_55", function(ctx)
    ctx:set_conditional("perk_condition", ((services.proficiencies.has_id_text(H.u(ctx), "prof_welding_basic").value == true) or ((H.char_stat(H.u(ctx), "intelligence_base") + H.char_stat(H.u(ctx), "intelligence_bonus")) >= 11)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_18", function(ctx)
    ctx:set_conditional("perk_condition", ((not (H.char_has_trait(H.u(ctx), "HATES_BOOKS") == 1)) and (not (H.char_has_trait(H.u(ctx), "ILLITERATE") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_14", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "melee") >= 4) or (H.char_skill(H.u(ctx), "unarmed") >= 4)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_32", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "PRETTY") == 1) or (H.char_has_trait(H.u(ctx), "BEAUTIFUL") == 1) or (H.char_has_trait(H.u(ctx), "BEAUTIFUL2") == 1) or (H.char_has_trait(H.u(ctx), "BEAUTIFUL3") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_19", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_any_trait(H.u(ctx), { "SLEEPY", "perk_sleepy" }) and (not (H.char_has_any_trait(H.u(ctx), { "WAKEFUL", "WAKEFUL2", "WAKEFUL3" })))))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_24", function(ctx)
    ctx:set_conditional("perk_condition", (H.var_num(H.u(ctx), "current_level") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_34", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "chemistry") >= 4))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_2", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "melee") >= 3))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_58", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "PROF_DICEMASTER") == 1))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_8", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "electronics") >= 4) and (H.char_skill(H.u(ctx), "firstaid") >= 6)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_13", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "gun") >= 3) and ((H.char_skill(H.u(ctx), "pistol") >= 5) or (H.char_skill(H.u(ctx), "rifle") >= 5) or (H.char_skill(H.u(ctx), "shotgun") >= 5) or (H.char_skill(H.u(ctx), "smg") >= 5))))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_3", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "pistol") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_24", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "gun") >= 5))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_16", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "archery") >= 8))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_6", function(ctx)
    ctx:set_conditional("perk_condition", ((not (H.char_has_trait(H.u(ctx), "PSYCHOPATH") == 1)) and (H.char_skill(H.u(ctx), "speech") >= 7)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_21", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_stat(H.u(ctx), "strength_base") + H.char_stat(H.u(ctx), "strength_bonus")) >= 12) and (H.char_has_trait(H.u(ctx), "perk_STR_UP_2") == 1) and (H.char_skill(H.u(ctx), "cutting") >= 5)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_17", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_any_trait(H.u(ctx), { "GOURMAND", "perk_big_eater" }))))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_18", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "melee") >= 7) or (H.char_skill(H.u(ctx), "unarmed") >= 7)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_5", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "cooking") >= 5))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_19", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_any_trait(H.u(ctx), { "perk_early_to_rise", "perk_sleepy" }))))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_12", function(ctx)
    ctx:set_conditional("perk_condition", (H.var_num(H.u(ctx), "current_level") >= 12))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_23", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "gun") >= 7) and (H.char_skill(H.u(ctx), "pistol") >= 7) and (H.var_num(H.u(ctx), "current_level") >= 12)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_22", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "LIGHTEATER") == 1) and (not (H.char_has_any_trait(H.u(ctx), { "GOURMAND", "perk_big_eater" })))))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_14", function(ctx)
    ctx:set_conditional("perk_condition", H.char_has_any_trait(H.u(ctx), { "ADDICTIVE", "STIMBOOST" }))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_25", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_trait(H.u(ctx), "perk_surgical_strikes") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_4", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "GOODMEMORY") == 1))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_9", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "fabrication") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_7", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_need(H.u(ctx), "kcal_percent") >= 200))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_skill(H.u(ctx), "shotgun") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_15", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_secret_closet_storage") == 1) and (H.var_num(H.u(ctx), "current_level") >= 16)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_10", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "cooking") >= 4) and (H.char_skill(H.u(ctx), "chemistry") >= 5)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_11", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "speech") >= 4) and (H.char_skill(H.u(ctx), "survival") >= 8) and (not (H.char_has_trait(H.u(ctx), "perk_hive_queen") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_20", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "speech") >= 9) and (not (H.char_has_trait(H.u(ctx), "perk_soothing_the_savage_beast") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_2", function(ctx)
    ctx:set_conditional("perk_condition", (((H.char_has_trait(H.u(ctx), "perk_DEX_UP_2") == 1) or ((H.char_stat(H.u(ctx), "dexterity_base") + H.char_stat(H.u(ctx), "dexterity_bonus")) >= 13)) and (H.var_num(H.u(ctx), "current_level") >= 12)))
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_stormwrought_perk_menu_select_playstyle", function(ctx)
    ctx:set_conditional("perk_condition", (not (H.char_has_any_trait(H.u(ctx), { "perk_portal_storm_mutator_bird", "perk_portal_storm_mutator_feline", "perk_portal_storm_mutator_insect", "perk_portal_storm_mutator_lupine", "perk_portal_storm_mutator_plant", "perk_portal_storm_mutator_spider" }))))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select_4", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "null") >= 12) and (H.var_num(H.u(ctx), "current_level") >= 9)))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select_6", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_spell_level(H.u(ctx), "null") >= 6))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "null") >= 6) and (H.var_num(H.u(ctx), "current_level") >= 6)))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select_7", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_spell_level(H.u(ctx), "null") >= 4))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select_3", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_spell_level(H.u(ctx), "null") >= 5))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select_2", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_spell_level(H.u(ctx), "null") >= 0))
end)

ccb.runtime.handler("dlg_act_perk_menu_metamagic_perk_menu_select_5", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "null") >= 14) and (H.var_num(H.u(ctx), "current_level") >= 12)))
end)

ccb.runtime.handler("dlg_act_perk_menu_config_notifications", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "no_notifications", 0)
end)

ccb.runtime.handler("dlg_act_perk_menu_config_notifications_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "no_notifications", 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_config_exp_to_level_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_per_level", 0)
end)

ccb.runtime.handler("dlg_act_perk_menu_4", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_per_level", 300)
end)

ccb.runtime.handler("dlg_act_perk_menu_config_exp_to_level", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_per_level", 1000)
end)

ccb.runtime.handler("dlg_act_perk_menu_config_exp_to_level_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_per_level", 10000)
end)

ccb.runtime.handler("dlg_act_perk_menu_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "no_prerecs", 0)
end)

ccb.runtime.handler("dlg_act_perk_menu_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "no_prerecs", 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_first_level_perk_menu_welcome_exp_increment_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_to_perk", 100)
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_first_level_perk_menu_welcome_exp_increment", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_to_perk", (services.interaction.input_number(services.translate("Exp until first level?"), 100).value))
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_exp_increment_perk_menu_welcome_requirements", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "exp_per_level", (services.interaction.input_number(services.translate("Exp increase?"), 300).value))
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "perks_toward_playstyle_setting", 6)
    H.set_var("actor", H.u(ctx), ctx, "no_playstyle", 0)
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "perks_toward_playstyle_setting", (services.interaction.input_number(services.translate("Lifestyle perks per playstyle perk?"), 6).value))
    H.set_var("actor", H.u(ctx), ctx, "no_playstyle", 0)
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "no_playstyle", 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_confirm", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "num_perks", 0)
    H.set_var("actor", H.u(ctx), ctx, "available_exp", 0)
    H.set_var("actor", H.u(ctx), ctx, "current_level", 0)
    H.set_var("actor", H.u(ctx), ctx, "playssty", 0)
    H.set_var("actor", H.u(ctx), ctx, "upgraded_to_new_bombastic_version", 1)
    H.set_var("actor", H.u(ctx), ctx, "playstyle_perks_available", 0)
end)

ccb.runtime.handler("dlg_act_perk_menu_welcome_give_perk_menu", function(ctx)
    H.run_eoc("EOC_give_perk_menu", ctx, nil, nil, nil)
end)
