local ccb = require("ccb")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_balthazar_intercom_trial_balthazar_power", function(ctx)
    return (dlg.global_num("balthazar_power") < 50)
end)

ccb.runtime.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_small", function(ctx)
    return (dlg.has_items_sum(dlg.u(ctx), { { item = "ground_solar_panel", amount = 12 } }) and (dlg.var_num(dlg.u(ctx), "negotiated_balthazar_solar") < 1))
end)

ccb.runtime.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_medium", function(ctx)
    return (dlg.has_items_sum(dlg.u(ctx), { { item = "ground_solar_panel", amount = 12 } }) and (dlg.var_num(dlg.u(ctx), "negotiated_balthazar_solar") <= 1))
end)

ccb.runtime.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_big", function(ctx)
    return (dlg.has_items_sum(dlg.u(ctx), { { item = "ground_solar_panel", amount = 12 } }) and (dlg.var_num(dlg.u(ctx), "negotiated_balthazar_solar") == 3))
end)

local ANCILLA_CORE_GROUP_1 = {
    { "dlg_cond_balthazar_meet_reward_negotiate_weak_2_balthazar_meet_reward", "knowns_control_center_balthazar", 1 },
    { "dlg_cond_balthazar_meet_robot_weak_balthazar_meet_reward_negotiate_weak", "negotiated_balthazar_solar", 2 },
    { "dlg_cond_robofac_merc_1_hwp_explanation_robofac_merc_1_hwp_yes", "favor_owed_to_u_robofac_merc_1_favor", 1 },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.u(ctx), entry[2]) == entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_robofac_merc_1_mission_list", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "general_robofac_merc_1_helped_with_missions", ""))) and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "general_robofac_merc_1_temporal_follower", "")))) and (not (false)) and (not (ctx:assigned_mission_count() == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_coins", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "general_robofac_merc_1_has_gold_deal", "")))) and (not (false)) and (not (ctx:assigned_mission_count() == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_hwp", function(ctx)
    return (((dlg.char_stat(dlg.u(ctx), "perception") >= (10)) or (dlg.char_skill(dlg.u(ctx), "mechanics") >= 4) or (dlg.char_skill(dlg.u(ctx), "gun") >= 2)) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_robofac_merc_1_robofac_merc_1_HWP", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_hwp_yes", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_robofac_merc_1_robofac_merc_1_HWP", ""))) and (dlg.var_num(dlg.u(ctx), "favor_owed_to_u_robofac_merc_1_favor") == 1) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_can_research_rifle", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_hwp_no", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_robofac_merc_1_robofac_merc_1_HWP", ""))) and (dlg.var_num(dlg.u(ctx), "favor_owed_to_u_robofac_merc_1_favor") ~= 1) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_can_research_rifle", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_gender", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_robofac_merc_1_asked_gender", "")))) and (dlg.npc_opinion(dlg.npc(ctx), "trust") >= 3))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_hwp_no_mission_list", function(ctx)
    return ((not (false)) and (not (ctx:assigned_mission_count() == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_hwp_no_robofac_merc_1_hwp_if_i_owe_you", function(ctx)
    return (not ((not (false)) and (not (ctx:assigned_mission_count() == 1))))
end)

local ANCILLA_CORE_GROUP_2 = {
    { "dlg_cond_shared_line_npc_faction_trust", 10 },
    { "dlg_cond_ancilla_barkeep_tap_text_when_npc_faction_trust", 20 },
    { "dlg_cond_ancilla_hq_guard_no_npc_faction_trust", 15 },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.npc_faction_trust(dlg.npc(ctx)) >= (entry[2]))
    end)
end

local ANCILLA_CORE_GROUP_3 = {
    { "dlg_cond_robofac_scientist_garage_sell_exodii_4", "broken_exodii_worker" },
    { "dlg_cond_robofac_scientist_garage_sell_exodii_2", "broken_exodii_quad" },
    { "dlg_cond_robofac_scientist_garage_sell_exodii_3", "broken_exodii_turret" },
    { "dlg_cond_robofac_scientist_garage_sell_exodii", "broken_exodii_sniper_drone" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.has_items_sum(dlg.u(ctx), { { item = entry[2], amount = 1 } })
    end)
end

ccb.runtime.handler("dlg_cond_robofac_scientist_garage_research_progress_yes_robofac_exodii", function(ctx)
    return (dlg.global_num("robofac_exodii_cbm_knowledge") > 50)
end)

local ANCILLA_CORE_GROUP_4 = {
    { "dlg_cond_ancilla_barkeep_ancilla_bem_human_sample_reward", "counter_BEM_BEM_human_sample_reward_owed" },
    { "dlg_cond_bem_chatting_veterans_tell_story_bem_chatting_veterans_tell_3", "mininuke_activated" },
    { "dlg_cond_bem_chatting_veterans_tell_story_bem_chatting_veterans_tell_2", "string_dimension_visits" },
    { "dlg_cond_bem_chatting_veterans_tell_story_string_dimension", "string_dimension_ziggurat_exit" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.u(ctx), entry[2]) >= 1)
    end)
end

ccb.runtime.handler("dlg_cond_ancilla_doctor_hub01_promised_cbm_reward", function(ctx)
    return ((dlg.global_num("hub01_promised_cbm_reward") == 1) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "Hub01_CBM_Interface") == 1)) and (not (dlg.has_flag(dlg.u(ctx), "NO_CBM_INSTALLATION"))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_hub01_promised_cbm_reward_2", function(ctx)
    return ((dlg.global_num("hub01_promised_cbm_reward") == 1) and (not (dlg.has_trait(dlg.u(ctx), "Hub01_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface_brain_lesion") == 1)) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_services_hub01_promised_cbm_reward", function(ctx)
    return ((dlg.global_num("hub01_promised_cbm_reward") == 1) and (not (dlg.has_trait(dlg.u(ctx), "Hub01_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (dlg.has_flag(dlg.u(ctx), "NO_CBM_INSTALLATION"))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_services_hub01_promised_cbm_reward_2", function(ctx)
    return ((dlg.global_num("hub01_promised_cbm_reward") == 1) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_cybernetics_info_hub01_promised_cbm_reward_2", function(ctx)
    return ((dlg.global_num("hub01_promised_cbm_reward") == 1) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (dlg.has_flag(dlg.u(ctx), "NO_CBM_INSTALLATION"))))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_cybernetics_info_hub01_promised_cbm_reward", function(ctx)
    return ((dlg.global_num("hub01_promised_cbm_reward") == 1) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface_brain_lesion") == 1)))
end)

local ANCILLA_CORE_GROUP_5 = {
    { "dlg_cond_ancilla_doctor_installed_hub01_interface_line_hub01_found_u", "hub01_found_u_exodii_interface" },
    { "dlg_cond_bem_chatting_veterans_tell_story_visited_a_portal_dungeon", "visited_a_portal_dungeon" },
    { "dlg_cond_bem_exodii_hunter_1_line_ancilla_autodoc_placed", "ancilla_autodoc_placed" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) == 1)
    end)
end

local ANCILLA_CORE_GROUP_6 = {
    { "dlg_cond_ancilla_doctor_installed_hub01_interface_hub01_found_u_exodii", "hub01_found_u_exodii_interface" },
    { "dlg_cond_bem_exodii_hunter_1_ancilla_autodoc_placed", "ancilla_autodoc_placed" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) ~= 1)
    end)
end

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_line_robofac_exodii_cbm_knowledge", function(ctx)
    return (dlg.global_num("robofac_exodii_cbm_knowledge") >= 20)
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_robofac_exodii_cbm_knowledge", function(ctx)
    return ((dlg.global_num("robofac_exodii_cbm_knowledge") >= 20) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_ancilla_doctor_u_learned_about_bionic_limbs", "")))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_robofac_exodii_cbm_knowledge_2", function(ctx)
    return ((dlg.global_num("robofac_exodii_cbm_knowledge") >= 20) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_ancilla_doctor_u_learned_about_bionic_limbs", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_ancilla_doctor_u_asked_about_swapping_limbs", "")))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_robofac_exodii_cbm_knowledge_3", function(ctx)
    return ((dlg.global_num("robofac_exodii_cbm_knowledge") >= 20) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_ancilla_doctor_u_learned_about_bionic_limbs", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_ancilla_doctor_u_asked_about_swapping_limbs", ""))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_hq_guard_npc_faction_trust", function(ctx)
    return (not (dlg.has_any_trait(dlg.u(ctx), { "PROF_FED" }) or (dlg.npc_faction_trust(dlg.npc(ctx)) >= (15))))
end)

ccb.runtime.handler("dlg_cond_bem_chatting_veterans_tell_story_bem_chatting_veterans_tell", function(ctx)
    return (dlg.char_proficiency(dlg.u(ctx), "prof_wp_basic_bug", "percent") >= 50)
end)

ccb.runtime.handler("dlg_cond_bem_template_seller_1", function(ctx)
    return (not (dlg.var_exists(dlg.npc(ctx), "dialog_negotiated")))
end)

local ANCILLA_CORE_GROUP_7 = {
    { "dlg_act_balthazar_solar_panel_reward_small_on_enter", "balthazar_small_rewards", "balthazar_small_rewards" },
    { "dlg_act_balthazar_solar_panel_reward_medium_on_enter", "balthazar_medium_rewards", "balthazar_medium_rewards" },
    { "dlg_act_balthazar_solar_panel_reward_big_on_enter_2", "balthazar_big_rewards", "balthazar_big_rewards" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), entry[2], (dlg.var_num(dlg.u(ctx), entry[3])) + (1))
    end)
end

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_small_on_enter_2", function(ctx)
    dlg.receive_group(dlg.u(ctx), "nested_m4_carbine", 1)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "ground_solar_panel", amount = 12 } })
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_medium_on_enter_2", function(ctx)
    dlg.receive_group(dlg.u(ctx), "guns_rifle_milspec", 2)
    dlg.receive_item(dlg.u(ctx), "stanag30", 2, nil)
    dlg.receive_group(dlg.u(ctx), "MRE", 5)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "ground_solar_panel", amount = 12 } })
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_big_on_enter", function(ctx)
    dlg.receive_group(dlg.u(ctx), "guns_rifle_milspec", 2)
    dlg.receive_item(dlg.u(ctx), "stanag30", 2, nil)
    dlg.receive_group(dlg.u(ctx), "MRE", 5)
    dlg.receive_item(dlg.u(ctx), "bot_grenade_hack", 1, nil)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "ground_solar_panel", amount = 12 } })
end)

local ANCILLA_CORE_GROUP_8 = {
    { "dlg_act_balthazar_meet_reward_negotiate_weak_1_on_enter", "negotiated_balthazar_solar", 1 },
    { "dlg_act_balthazar_meet_reward_negotiate_weak_2_on_enter", "negotiated_balthazar_solar", 2 },
    { "dlg_act_balthazar_on_enter", "knowns_control_center_balthazar", 1 },
    { "dlg_act_balthazar_meet_reward_negotiate_weak_caught_on_enter", "negotiated_balthazar_solar", 3 },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), entry[2], entry[3])
    end)
end

ccb.runtime.handler("dlg_act_shared_2", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", 7200)
end)

ccb.runtime.handler("dlg_act_robofac_merc_1_gold_mission_query_robofac_merc_1_gold_mission", function(ctx)
    dlg.consume_item(dlg.u(ctx), "gold_small", 200, 0)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 8, nil)
    local _n155 = dlg.npc(ctx)
    if _n155 then services.npcs.modify_opinion(_n155, { trust = 1 }) end
    local _n156 = dlg.npc(ctx)
    if _n156 then services.npcs.modify_opinion(_n156, { value = 1 }) end
end)

ccb.runtime.handler("dlg_act_robofac_merc_monster_corpse_1_equipment_robofac_merc_monster", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 10, 0)
    dlg.receive_item(dlg.u(ctx), "military_papr_mask", 1, nil)
    dlg.receive_item(dlg.u(ctx), "basic_papr_belt_off", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_head_rig", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm_2", function(ctx)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "broken_exodii_worker", amount = 1 } })
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 1, nil)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm_4", function(ctx)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "broken_exodii_quad", amount = 1 } })
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 2, nil)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm_3", function(ctx)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "broken_exodii_turret", amount = 1 } })
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 2, nil)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm", function(ctx)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "broken_exodii_sniper_drone", amount = 1 } })
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 4, nil)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_success", function(ctx)
    dlg.receive_item(dlg.u(ctx), "water_clean", 2, "glass")
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_failure_water_clean_glass", function(ctx)
    local _n157, _u158 = dlg.npc(ctx), dlg.u(ctx)
    if _n157 and _u158 then
        local _pay159 = services.trade.pay(_n157, _u158, 200)
        if _pay159.ok and _pay159.value == true then
            dlg.receive_item(_u158, "water_clean", 2, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_beer_glass", function(ctx)
    local _n160, _u161 = dlg.npc(ctx), dlg.u(ctx)
    if _n160 and _u161 then
        local _pay162 = services.trade.pay(_n160, _u161, 300)
        if _pay162.ok and _pay162.value == true then
            dlg.receive_item(_u161, "beer", 2, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_wine_cabernet_wine_glass", function(ctx)
    local _n163, _u164 = dlg.npc(ctx), dlg.u(ctx)
    if _n163 and _u164 then
        local _pay165 = services.trade.pay(_n163, _u164, 300)
        if _pay165.ok and _pay165.value == true then
            dlg.receive_item(_u164, "wine_cabernet", 1, "wine_glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_rum_glass", function(ctx)
    local _n166, _u167 = dlg.npc(ctx), dlg.u(ctx)
    if _n166 and _u167 then
        local _pay168 = services.trade.pay(_n166, _u167, 300)
        if _pay168.ok and _pay168.value == true then
            dlg.receive_item(_u167, "rum", 1, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_whiskey_glass", function(ctx)
    local _n169, _u170 = dlg.npc(ctx), dlg.u(ctx)
    if _n169 and _u170 then
        local _pay171 = services.trade.pay(_n169, _u170, 300)
        if _pay171.ok and _pay171.value == true then
            dlg.receive_item(_u170, "whiskey", 1, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_bem_human_sample_reward_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "counter_BEM_BEM_human_sample_reward_owed", (dlg.var_num(dlg.u(ctx), "counter_BEM_BEM_human_sample_reward_owed")) - 1)
end)

local ANCILLA_CORE_GROUP_9 = {
    { "dlg_act_bem_human_sample_finish_on_enter", "RobofacCoin", 2 },
    { "dlg_act_bem_template_seller", "standard_template_construct", 1 },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], entry[3], nil)
    end)
end

ccb.runtime.handler("dlg_act_ancilla_doctor_hub01_found_u_exodii_interface_robofac_exodii", function(ctx)
    if (dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1) then
        dlg.lose_trait(dlg.u(ctx), "CBM_Interface")
        dlg.lose_trait(dlg.u(ctx), "NL_CBM_Interface")
        dlg.add_trait(dlg.u(ctx), "CBM_Interface_brain_lesion")
        dlg.set_global("hub01_found_u_exodii_interface", 1)
        dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
    end
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_cybernetics_info_bio_power_storage_bio_batteries", function(ctx)
    dlg.add_bionic(dlg.u(ctx), "bio_power_storage")
    dlg.add_bionic(dlg.u(ctx), "bio_batteries")
    dlg.add_bionic(dlg.u(ctx), "bio_radio")
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 20, 0)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_a_bio_power_storage_bio", function(ctx)
    dlg.add_bionic(dlg.u(ctx), "bio_power_storage")
    dlg.add_bionic(dlg.u(ctx), "bio_batteries")
    dlg.add_bionic(dlg.u(ctx), "bio_radio")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_b_hub01_found_u_exodii", function(ctx)
    dlg.set_global("hub01_found_u_exodii_interface", 1)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

local ANCILLA_CORE_GROUP_10 = {
    { "dlg_act_ancilla_doctor_install_interface_reward_b_ancilla_doctor", 7200, "CBM_Interface", "NL_CBM_Interface" },
    { "dlg_act_ancilla_doctor_swap_interface_again_ancilla_doctor_swapped_2", 7200, "CBM_Interface", "CBM_Interface_brain_lesion" },
    { "dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_2", 21600, "BIONIC_ARM_BASIC_LEFT", "BIONIC_ARM_BASIC_RIGHT" },
    { "dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2", 21600, "BIONIC_LEG_BASIC_LEFT", "BIONIC_LEG_BASIC_RIGHT" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_10) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", entry[2])
        dlg.lose_trait(dlg.u(ctx), entry[3])
        dlg.lose_trait(dlg.u(ctx), entry[4])
    end)
end

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_b_bio_power_storage_bio", function(ctx)
    dlg.add_bionic(dlg.u(ctx), "bio_power_storage")
    dlg.add_bionic(dlg.u(ctx), "bio_batteries")
    dlg.add_bionic(dlg.u(ctx), "bio_radio")
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 10, nil)
end)

local ANCILLA_CORE_GROUP_11 = {
    { "dlg_act_ancilla_doctor_swap_interface_again_ancilla_doctor_swapped", 10 },
    { "dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_3", 20 },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_11) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), "RobofacCoin", entry[2], 0)
    end)
end

local ANCILLA_CORE_GROUP_12 = {
    { "dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_bio_robofac", "bio_robofac_xmarm", "bio_armor_arms" },
    { "dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_bio_robofac_2", "bio_robofac_xmleg", "bio_armor_legs" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_12) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", 21600)
        dlg.lose_bionic(dlg.u(ctx), entry[2])
        dlg.lose_bionic(dlg.u(ctx), entry[3])
    end)
end

ccb.runtime.handler("dlg_act_ancilla_doctor_botched_exodii_surgery_3_achievement_achievement", function(ctx)
    local _ach172 = dlg.safe_id("achievement", "achievement_exodii_hub_autodoc_death")
    if _ach172 then services.achievements.complete(_ach172) end
end)

ccb.runtime.handler("dlg_act_bem_keycard_seller_1", function(ctx)
    dlg.receive_item(dlg.u(ctx), "id_science", 2, nil)
    dlg.receive_item(dlg.u(ctx), "id_military", 2, nil)
end)

local ANCILLA_CORE_GROUP_13 = {
    { "dlg_act_bem_anchor_seller_2_on_enter_timer_bem_anchor_seller_gone", "dda:labs_dungeons.bem_anchor_seller_gone" },
    { "dlg_act_bem_chatting_veterans_drinking_on_enter_timer_bem_bem_chatting", "dda:refugee_factions.bem_bem_chatting_veterans_drunk_tp" },
    { "dlg_act_bem_chatting_veterans_drinking_timer_bem_bem_chatting_veterans", "dda:refugee_factions.bem_bem_chatting_veterans_drunk_message" },
}
for _, entry in ipairs(ANCILLA_CORE_GROUP_13) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.schedule_for_actor(1, entry[2], dlg.u(ctx))
    end)
end

ccb.runtime.handler("dlg_act_bem_anchor_seller_2", function(ctx)
    dlg.spawn_item(dlg.u(ctx), "dimensional_anchor", 1, false, false, nil)
end)

ccb.runtime.handler("dlg_act_bem_human_sample_buy_timer", function(ctx)
    dlg.schedule_for_actor(dlg.rand_int(172800, 172800), "dda:labs_dungeons.bem_human_sample_buy", dlg.u(ctx))
end)
