local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_shared_text_when_catalegacy_future", function(ctx)
    return services.gameplay.mods.is_loaded("catalegacy_future")
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_no_npc_faction_trust", function(ctx)
    return (dlg.npc_faction_trust(dlg.npc(ctx)) >= (5))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_npc_faction_trust_isherwood_chris_1", function(ctx)
    return ((dlg.npc_faction_trust(dlg.npc(ctx)) >= (5)) and dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and (dlg.global_num("isherwood_gear_status") < 1) and (not (("yes" == (dlg.global_str("hub01_intercom_bought_riot_gear", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "npc_dialogue_exodii_npc_bought_riot_gear", ""))))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_intercom_pay_back_on_specimens", function(ctx)
    return ((("yes" == (dlg.global_str("hub01_intercom_pay_back_on_specimens", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "npc_dialogue_intercom_u_pay_back_on_specimens", "")))) and (dlg.global_num("isherwood_barry_rescued") == 1) and dlg.has_mission(dlg.u(ctx), "MISSION_HUB01_PAY_BACK_RIOT_GEAR"))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_knows_exodii_hub01_bought_2", function(ctx)
    return ((dlg.global_num("hub01_knows_exodii") == 1) and (not (dlg.global_num("hub01_bought_exodii_warehouse") == 1)) and (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_WAREHOUSE") or (dlg.global_num("warehouse_was_found") == 1) or ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_u_found_warehouse", ""))) or (dlg.var_num(dlg.u(ctx), "rebooted_locator") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_knows_exodii_hub01_bought", function(ctx)
    return ((not (dlg.global_num("hub01_knows_exodii") == 1)) and (not (dlg.global_num("hub01_bought_exodii_warehouse") == 1)) and (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_WAREHOUSE") or (dlg.global_num("warehouse_was_found") == 1) or ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_u_found_warehouse", ""))) or (dlg.var_num(dlg.u(ctx), "rebooted_locator") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_promised_warehouse_info_hub01", function(ctx)
    return (dlg.var_exists(dlg.u(ctx), "timer_hub_waiting_on_warehouse") and (dlg.global_num("hub01_promised_warehouse_info") ~= 1) and (dlg.global_num("hub01_stole_warehouse") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_promised_warehouse_info_hub01_2", function(ctx)
    return (dlg.var_exists(dlg.u(ctx), "timer_hub_waiting_on_warehouse") and (dlg.global_num("hub01_promised_warehouse_info") == 1) and (dlg.global_num("hub01_stole_warehouse") == 1))
end)

local INTERCOM_CORE_GROUP_1 = {
    { "dlg_cond_robofac_intercom_services_hub01_stole_warehouse", "timer_hub_waiting_on_warehouse", "hub01_stole_warehouse" },
    { "dlg_cond_robofac_intercom_services_hub01_told_u_about_warehouse_2", "timer_hub_waiting_on_autodoc", "hub01_told_u_about_warehouse_autodoc" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_exists(dlg.u(ctx), entry[2]) and (dlg.global_num(entry[3]) ~= 1))
    end)
end

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_told_u_about_warehouse_autodoc", function(ctx)
    return (dlg.var_exists(dlg.u(ctx), "timer_hub_waiting_on_autodoc") and (dlg.global_num("hub01_told_u_about_warehouse_autodoc") == 1))
end)

local INTERCOM_CORE_GROUP_2 = {
    { "dlg_cond_robofac_intercom_learns_u_cyborg_line_hub01_knows_exodii", "hub01_knows_exodii" },
    { "dlg_cond_mission_robofac_intercom_circuit_safari_line_hub01_told_u", "hub01_told_u_about_warehouse_autodoc" },
    { "dlg_cond_robofac_intercom_line_hub01_intercom_locked", "hub01_intercom_locked" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) == 1)
    end)
end

ccb.runtime.handler("dlg_cond_robofac_intercom_learns_u_cyborg_hub01_knows_exodii", function(ctx)
    return (dlg.global_num("hub01_knows_exodii") ~= 1)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_warehouse_was_found", function(ctx)
    return ((dlg.global_num("warehouse_was_found") == 1) or ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_u_found_warehouse", ""))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_3_warehouse_was_found", function(ctx)
    return ((dlg.global_num("warehouse_was_found") == 1) or (dlg.var_num(dlg.u(ctx), "rebooted_locator") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_3_warehouse_was_found_2", function(ctx)
    return ((not (dlg.global_num("warehouse_was_found") == 1)) and (not (dlg.var_num(dlg.u(ctx), "rebooted_locator") == 1)))
end)

local INTERCOM_CORE_GROUP_3 = {
    { "dlg_cond_robofac_intercom_buy_exodii_warehouse_4_line_robofac_intercom", "timer_hub_waiting_on_warehouse", 86400 },
    { "dlg_cond_exodi_intercom_autodoc_line_robofac_intercom_services", "timer_hub_waiting_on_autodoc", 1209600 },
    { "dlg_cond_exodi_intercom_autodoc_no_2", "timer_hub_waiting_on_autodoc", 1036800 },
    { "dlg_cond_exodi_intercom_autodoc_no", "timer_hub_waiting_on_autodoc", 604800 },
    { "dlg_cond_robofac_intercom_rifle_breakthrough_line_robofac_intercom", "timer_hub_rnd_u_waiting_on_gun", 604800 },
    { "dlg_cond_robofac_intercom_line_robofac_intercom_services", "timer_hub_rnd_u_waiting_on_hub", 432000 },
    { "dlg_cond_robofac_intercom_line_robofac_intercom_services_2", "timer_hub_rnd_u_waiting_on_hub", 172800 },
    { "dlg_cond_robofac_intercom_hwp_exodii_complete_line_robofac_intercom", "timer_hub_rnd_u_waiting_on_hub", 259200 },
    { "dlg_cond_robofac_intercom_armor_breakthrough_line", "timer_hub_rnd_u_waiting_on_armor", 86400 },
    { "dlg_cond_robofac_intercom_armor_finished_line_robofac_intercom_services", "timer_hub_rnd_u_waiting_on_hub", 86400 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), entry[2]), 1) >= entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_robofac_intercom_services", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_hub_waiting_on_autodoc"), 1) < 1209600)
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_exodi_intercom_autodoc_b_exodii", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_robofac_intercom_services", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600) and (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1))
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_exodi_intercom_autodoc_b_cybernetics", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600) and (not (dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)))
end)

ccb.runtime.handler("dlg_cond_mission_robofac_intercom_lixa_sm_1_offer_hew_lixa_data_sold", function(ctx)
    return (dlg.global_num("HEW_lixa_data_sold") > 0)
end)

local INTERCOM_CORE_GROUP_4 = {
    { "dlg_cond_robofac_intercom_contracts_robofac_intercom_robot_sm_1", "MISSION_ROBOFAC_INTERCOM_ROBOT_SM_1", "bot_yrax_trifacet" },
    { "dlg_cond_robofac_intercom_contracts_robofac_intercom_circuit_safari_2", "MISSION_ROBOFAC_INTERCOM_CIRCUIT_SAFARI", "broken_exodii_worker" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.has_mission(dlg.u(ctx), entry[2]) and dlg.has_items_sum(dlg.u(ctx), { { item = entry[3], amount = 1 } }))
    end)
end

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_chop_shop_robofac", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_CHOP_SHOP") and (dlg.global_num("robofac_chop_shop_scientist_1_is_dead") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_mws_1", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_MWS_1"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_mws_1", "")))) and (dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold") >= 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_mws_monster_corpse", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_MWS_MONSTER_CORPSE"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_mws_monster_corpse", "")))) and (dlg.global_num("HEW_monster_corpse_data_sold") > 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_ivas_ancilla", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_IVAS"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_ivas", "")))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_3", ""))) and (("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_mws_4", ""))) or (dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold") > 2) or (dlg.global_num("ancilla_autodoc_placed") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_lixa_sm_1_hew_lixa", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_LIXA_SM_1"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_lixa_sm_1", "")))) and (not ("no" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_lixa_sm_1", "")))) and ((dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold") > 2) or (dlg.global_num("HEW_lixa_data_sold") > 0)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_chop_shop_robofac_2", function(ctx)
    return (((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_CHOP_SHOP"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_chop_shop", "")))) and (not (dlg.global_num("robofac_chop_shop_scientist_1_is_dead") == 1)) and (dlg.global_num("hub01_stole_warehouse") == 1) and (not (dlg.global_num("ancilla_autodoc_placed") == 1))) or ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_CHOP_SHOP"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_chop_shop", "")))) and (not (dlg.global_num("robofac_chop_shop_scientist_1_is_dead") == 1)) and (dlg.global_num("ancilla_fortress_placed") == 1) and (not (dlg.global_num("ancilla_autodoc_placed") == 1))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_circuit_safari", function(ctx)
    return (((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_CIRCUIT_SAFARI"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_circuit_safari", "")))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_robot_sm_1", ""))) and (dlg.global_num("hub01_stole_warehouse") == 1) and (dlg.global_num("hub01_told_u_about_warehouse") == 1) and (not (dlg.global_num("ancilla_autodoc_placed") == 1))) or ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_CIRCUIT_SAFARI"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_circuit_safari", "")))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_robot_sm_1", ""))) and (dlg.global_num("ancilla_fortress_placed") == 1) and (not (dlg.global_num("ancilla_autodoc_placed") == 1))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_armor_request_hub01_uhmwpe_researched", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 12, 0) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_can_buy_armor")) and (dlg.global_num("hub01_uhmwpe_researched") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_repair_line_robofac_intercom_services", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "timer_hub_rnd_u_waiting_on_hub") < services.turn())
end)

local INTERCOM_CORE_GROUP_5 = {
    { "dlg_cond_robofac_intercom_phase_repair_choices", "phase_suit_reverse_engineered" },
    { "dlg_cond_robofac_intercom_rm13_repair_choices", "rm13_reverse_engineered" },
    { "dlg_cond_robofac_intercom_exoskeleton_repair_choices", "combat_exoskeleton_reverse_engineered" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.var_exists(dlg.npc(ctx), entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_robofac_intercom_phase_repair_hub01_phase_suit_reverse", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 10, 0) and (dlg.var_exists(dlg.npc(ctx), "phase_suit_reverse_engineered") or ("yes" == (dlg.global_str("hub01_phase_suit_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_phase_repair_hub01_phase_suit_reverse_2", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 12, 0) and (not (dlg.var_exists(dlg.npc(ctx), "phase_suit_reverse_engineered"))) and (not ("yes" == (dlg.global_str("hub01_phase_suit_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_rm13_repair_hub01_rm13_reverse_engineered", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 10, 0) and dlg.has_items(dlg.u(ctx), "rm13_battery", 1, 0) and (dlg.var_exists(dlg.npc(ctx), "rm13_reverse_engineered") or ("yes" == (dlg.global_str("hub01_rm13_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_rm13_repair_hub01_rm13_reverse_engineered_2", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 12, 0) and dlg.has_items(dlg.u(ctx), "rm13_battery", 1, 0) and (not (dlg.var_exists(dlg.npc(ctx), "rm13_reverse_engineered"))) and (not ("yes" == (dlg.global_str("hub01_rm13_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_exoskeleton_repair_hub01_combat_exoskeleton_2", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 10, 0) and (dlg.var_exists(dlg.npc(ctx), "combat_exoskeleton_reverse_engineered") or ("yes" == (dlg.global_str("hub01_combat_exoskeleton_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_exoskeleton_repair_hub01_combat_exoskeleton", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 12, 0) and (not (dlg.var_exists(dlg.npc(ctx), "combat_exoskeleton_reverse_engineered"))) and (not ("yes" == (dlg.global_str("hub01_combat_exoskeleton_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_1", function(ctx)
    return (not dlg.var_exists(dlg.u(ctx), "general_meeting_u_met_Rubik"))
end)

local INTERCOM_CORE_GROUP_6 = {
    { "dlg_cond_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_2", "general_meeting_u_met_Rubik" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_rifle", "timer_hub_rnd_u_waiting_on_gun" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_armor", "dialogue_hub_rnd_u_armor_type" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.var_exists(dlg.u(ctx), entry[2])
    end)
end

ccb.runtime.handler("dlg_act_shared_4", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_GENERIC_EOC", 600)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_you_buy_riot_gear_on_credit", function(ctx)
    dlg.receive_item(dlg.u(ctx), "armor_riot", 5, nil)
    dlg.receive_item(dlg.u(ctx), "helmet_riot", 5, nil)
    dlg.receive_item(dlg.u(ctx), "armor_riot_arm", 5, nil)
    dlg.receive_item(dlg.u(ctx), "armor_riot_leg", 5, nil)
end)

local INTERCOM_CORE_GROUP_7 = {
    { "dlg_act_ancilla_doctor_aid", "RobofacCoin", 4 },
    { "dlg_act_shared_3", "RobofacCoin", 8 },
    { "dlg_act_bem_hireable_2", "RobofacCoin", 12 },
    { "dlg_act_robofac", "RobofacCoin", 2 },
    { "dlg_act_robofac_intercom_armor_nano_ask_on_enter", "template_armor", 1 },
    { "dlg_act_robofac_intercom_free_merchant_delivery", "fema_data", 1 },
    { "dlg_act_mission_robofac_intercom_1_inquire_mission_robofac_intercom_1", "robofac_test_data", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_3_complete", "template_photonics", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_robot_sm_1_2", "broken_yrax_trifacet", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_1", "mws_portal_storm_weather_data", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_2", "xedra_mobile_weather_station", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_3", "HEW_printout_data_portal_storm", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_monster", "mws_monster_corpse_weather_data", 1 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_ivas", "military_vis_aug_system", 1 },
    { "dlg_act_robofac_intercom_armor_request_robofac_intercom_armor_started", "RobofacCoin", 3 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), entry[2], entry[3], 0)
    end)
end

local INTERCOM_CORE_GROUP_8 = {
    { "dlg_act_robofac_intercom", "talked_to_hub" },
    { "dlg_act_robofac_intercom_armor_positive_on_enter", "hub01_good_candidate" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), entry[2], 1)
    end)
end

local INTERCOM_CORE_GROUP_9 = {
    { "dlg_act_robofac_on_enter_hub01_knows_exodii", "hub01_knows_exodii" },
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_hub01_bought_exodii", "hub01_bought_exodii_warehouse" },
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_4a_hub01_told_u_about", "hub01_told_u_about_warehouse" },
    { "dlg_act_exodi_intercom_autodoc_b_hub01_promised_cbm_reward", "hub01_promised_cbm_reward" },
    { "dlg_act_robofac_intercom_hwp_exodii_complete_on_enter_hub01_hwp_exotic", "hub01_hwp_exotic_researched" },
    { "dlg_act_robofac_intercom_armor_breakthrough_on_enter_hub01_uhmwpe", "hub01_uhmwpe_researched" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global(entry[2], 1)
    end)
end

ccb.runtime.handler("dlg_act_shared_robofac_exodii_cbm_knowledge", function(ctx)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

local INTERCOM_CORE_GROUP_10 = {
    { "dlg_act_robofac_intercom_armor_nano_ask_on_enter_2", "timer_hub_rnd_u_waiting_on_armor" },
    { "dlg_act_robofac_intercom_on_enter", "timer_hub_rnd_u_waiting_on_hub" },
    { "dlg_act_robofac_intercom_rifle_request_robofac_intercom_rifle_started", "timer_hub_rnd_u_waiting_on_gun" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_10) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), entry[2], services.turn())
    end)
end

local INTERCOM_CORE_GROUP_11 = {
    { "dlg_act_robofac_intercom_armor_positive_robofac_intercom_services", "robofac_basic_vambraces", "robofac_basic_greaves", 1 },
    { "dlg_act_mission_robofac_intercom_portal_sm_1_offer_mission_robofac", "nre_recorder", "medium_battery_cell", 1 },
    { "dlg_act_mission_robofac_intercom_mws_4_offer_mission_robofac_intercom", "hub_meteorology_pack", "folding_solar_panel", 1 },
    { "dlg_act_mission_robofac_intercom_circuit_safari_offer_mission_robofac", "bot_robofac_hound", "powered_earplugs", 1 },
    { "dlg_act_mission_robofac_intercom_lixa_sm_1_offer_mission_robofac", "id_LIXA", "usb_drive_nano", 1 },
    { "dlg_act_robofac_intercom_hwp_exodii_complete_robofac_intercom_services", "robofac_gun_exodii", "robofac60_123ln", 2 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_11) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], 1, nil)
        dlg.receive_item(dlg.u(ctx), entry[3], entry[4], nil)
    end)
end

ccb.runtime.handler("dlg_act_robofac_intercom_introduce_exodii_via_warehouse_hub01_knows", function(ctx)
    dlg.set_global("hub01_knows_exodii", 1)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

local INTERCOM_CORE_GROUP_12 = {
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_2_hub01_bought_exodii", 5 },
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_2a_success_hub01_bought_3", 10 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_12) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global("hub01_bought_exodii_warehouse", 1)
        dlg.receive_item(dlg.u(ctx), "RobofacCoin", entry[2], nil)
    end)
end

local INTERCOM_CORE_GROUP_13 = {
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_2_hub01_bought_exodii_2", "hub01_bought_exodii_warehouse", "hub01_promised_warehouse_info" },
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_4b_hub01_told_u_about", "hub01_told_u_about_warehouse", "hub01_told_u_about_warehouse_autodoc" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_13) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global(entry[2], 1)
        dlg.set_global(entry[3], 1)
    end)
end

local INTERCOM_CORE_GROUP_14 = {
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_2a_success_hub01_bought_2", 5 },
    { "dlg_act_robofac_intercom_buy_exodii_warehouse_2a_success_hub01_bought", 10 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_14) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global("hub01_bought_exodii_warehouse", 1)
        dlg.receive_item(dlg.u(ctx), "RobofacCoin", entry[2], nil)
        dlg.set_global("hub01_promised_warehouse_info", 1)
    end)
end

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_3_hub01_and_exodii_found", function(ctx)
    dlg.set_global("hub01_and_exodii_found_warehouse", 1)
    dlg.set_var(dlg.u(ctx), "timer_hub_waiting_on_warehouse", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_3_hub01_stole_warehouse", function(ctx)
    dlg.set_global("hub01_stole_warehouse", 1)
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
    dlg.set_var(dlg.u(ctx), "timer_hub_waiting_on_warehouse", services.turn())
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_robot_sm_1_offer_mission_robofac", function(ctx)
    dlg.receive_item(dlg.u(ctx), "UPS_OFF", 1, nil)
    dlg.receive_item(dlg.u(ctx), "heavy_battery_cell", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_yrax_trifacet_deactivation_manual", 1, nil)
    dlg.receive_item(dlg.u(ctx), "hm12", 1, nil)
end)

local INTERCOM_CORE_GROUP_15 = {
    { "dlg_act_mission_robofac_intercom_mws_1_offer_mission_robofac_intercom", "mobile_weather_station" },
    { "dlg_act_mission_robofac_intercom_mws_3_offer_mission_robofac_intercom", "xedra_mobile_weather_station" },
    { "dlg_act_mission_robofac_intercom_ivas_offer_mission_robofac_intercom", "id_anduril_ar" },
    { "dlg_act_robofac_intercom_anchor_pt_1_complete_robofac_intercom_services", "dimensional_anchor" },
    { "dlg_act_robofac_intercom_anchor_pt_2_complete_robofac_intercom_services", "robofac_armor_anchor" },
    { "dlg_act_robofac_intercom_resonance_suit_pt_1_complete_robofac_intercom", "xedra_artifact_cleansuit" },
    { "dlg_act_robofac_intercom_resonance_suit_pt_2_complete_robofac_intercom", "robofac_resonance_suit" },
    { "dlg_act_robofac_intercom_hew_upgrade_complete_robofac_intercom_services", "robofac_mobile_weather_station" },
    { "dlg_act_robofac_intercom_ivas_complete_robofac_intercom_services", "robofac_head_rig_ar" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_15) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], 1, nil)
    end)
end

local INTERCOM_CORE_GROUP_16 = {
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_2_complete", "robofac_hardcase", "RobofacCoin", 4 },
    { "dlg_act_robofac_intercom_contracts_mission_robofac_intercom_lixa_sm_1", "lixa_data", "RobofacCoin", 5 },
    { "dlg_act_mission_robofac_intercom_nre_recorder_replacement_mission", "xedra_microphone", "nre_recorder", 1 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_16) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), entry[2], 1, 0)
        dlg.receive_item(dlg.u(ctx), entry[3], entry[4], nil)
    end)
end

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_robot_sm_1", function(ctx)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "bot_yrax_trifacet", amount = 1 } })
    dlg.consume_item(dlg.u(ctx), "bot_yrax_trifacet", 1, 0)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_circuit", function(ctx)
    dlg.consume_item_sum(dlg.u(ctx), dlg.npc(ctx), { { item = "broken_exodii_worker", amount = 1 } })
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_robofac_exodii_cbm_knowledge", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_hub_waiting_on_autodoc", services.turn())
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_rifle_breakthrough_robofac_intercom_services", function(ctx)
    dlg.receive_item(dlg.u(ctx), "robofac_gun", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_gun_ar", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_gun_smg", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_gun_dmr", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_gun_shotgun", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_gun_kit", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac40", 2, nil)
    dlg.receive_item(dlg.u(ctx), "robofac60", 2, nil)
    dlg.receive_item(dlg.u(ctx), "robofac20", 2, nil)
    dlg.receive_item(dlg.u(ctx), "robofac10", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_repair_hub01_phase_suit_reverse_engineered", function(ctx)
    if "phase_immersion_suit" == (dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_current_project", "")) then
        dlg.set_var(dlg.npc(ctx), "phase_suit_reverse_engineered", "yes")
        dlg.set_global("hub01_phase_suit_reverse_engineered", "yes")
        dlg.receive_item(dlg.u(ctx), "phase_immersion_suit", 1, nil)
    end
    if "rm13_armor" == (dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_current_project", "")) then
        dlg.set_var(dlg.npc(ctx), "rm13_reverse_engineered", "yes")
        dlg.set_global("hub01_rm13_reverse_engineered", "yes")
        dlg.receive_item(dlg.u(ctx), "rm13_armor", 1, nil)
        dlg.receive_item(dlg.u(ctx), "rm13_battery", 1, nil)
    end
    if "combat_exoskeleton_light_salvaged" == (dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_current_project", "")) then
        dlg.set_var(dlg.npc(ctx), "combat_exoskeleton_reverse_engineered", "yes")
        dlg.set_global("hub01_combat_exoskeleton_reverse_engineered", "yes")
        dlg.receive_item(dlg.u(ctx), "combat_exoskeleton_light", 1, nil)
    end
    if "resonance_suit" == (dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_current_project", "")) then
        dlg.receive_item(dlg.u(ctx), "robofac_resonance_suit", 1, nil)
    end
end)

local INTERCOM_CORE_GROUP_17 = {
    { "dlg_act_robofac_intercom_phase_repair_robofac_intercom_repair_started", 10, "phase_immersion_suit" },
    { "dlg_act_robofac_intercom_phase_repair_robofac_intercom_repair_started_2", 12, "phase_immersion_suit" },
    { "dlg_act_robofac_intercom_resonance_suit_repair_robofac_intercom_repair", 10, "robofac_resonance_suit" },
    { "dlg_act_robofac_intercom_anchor_pt_1_robofac_intercom_anchor_pt_1", 2, "dimensional_anchor" },
    { "dlg_act_robofac_intercom_resonance_suit_pt_1_robofac_intercom_resonance", 2, "xedra_artifact_cleansuit" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_17) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), "RobofacCoin", entry[2], 0)
        dlg.consume_item(dlg.u(ctx), entry[3], 1, 0)
    end)
end

local INTERCOM_CORE_GROUP_18 = {
    { "dlg_act_robofac_intercom_robofac_intercom_repair_started_short", 1209600 },
    { "dlg_act_robofac_intercom_robofac_intercom_repair_started_long", 3801600 },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_18) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), "timer_hub_rnd_u_waiting_on_hub", (services.turn() + entry[2]))
    end)
end

ccb.runtime.handler("dlg_act_robofac_intercom_rm13_repair_robofac_intercom_repair_started_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 10, 0)
    dlg.consume_item(dlg.u(ctx), "rm13_armor", 1, 0)
    dlg.consume_item(dlg.u(ctx), "rm13_battery", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_rm13_repair_robofac_intercom_repair_started", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 12, 0)
    dlg.consume_item(dlg.u(ctx), "rm13_armor", 1, 0)
    dlg.consume_item(dlg.u(ctx), "rm13_battery", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_exoskeleton_repair_robofac_intercom_repair_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 10, 0)
    dlg.consume_item(dlg.u(ctx), "combat_exoskeleton_light_salvaged", 1, 0)
    dlg.set_var(dlg.u(ctx), "timer_hub_rnd_u_waiting_on_hub", (services.turn() + 1209600))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_exoskeleton_repair_robofac_intercom_repair", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 12, 0)
    dlg.consume_item(dlg.u(ctx), "combat_exoskeleton_light_salvaged", 1, 0)
    dlg.set_var(dlg.u(ctx), "timer_hub_rnd_u_waiting_on_hub", (services.turn() + 3801600))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_anchor_pt_2_robofac_intercom_anchor_pt_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 1, 0)
    dlg.consume_item(dlg.u(ctx), "dimensional_anchor", 1, 0)
    dlg.consume_item(dlg.u(ctx), "robofac_armor_rig", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_resonance_suit_pt_2_robofac_intercom_resonance", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 1, 0)
    dlg.consume_item(dlg.u(ctx), "xedra_artifact_cleansuit", 1, 0)
    dlg.consume_item(dlg.u(ctx), "robofac_enviro_suit", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hew_upgrade_robofac_intercom_hew_upgrade", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 3, 0)
    dlg.consume_item(dlg.u(ctx), "xedra_mobile_weather_station", 1, 0)
    dlg.consume_item(dlg.u(ctx), "nre_recorder", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "pamd68", 1, 0)
    dlg.consume_item(dlg.u(ctx), "exodiiBRmag", 1, 0)
    dlg.consume_item(dlg.u(ctx), "123ln", 5, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_started", function(ctx)
    dlg.consume_item(dlg.u(ctx), "pamd71z", 1, 0)
    dlg.consume_item(dlg.u(ctx), "exodiiminimag", 1, 0)
    dlg.consume_item(dlg.u(ctx), "123ln", 5, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_local_map_robofac_intercom_services", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 1, 0)
    dlg.mapgen_update(dlg.u(ctx), "robofachq_surface_entrance", nil, 0, 0, 40)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_riot_gear_robofac_intercom_services", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 8, 0)
    dlg.receive_item(dlg.u(ctx), "armor_riot", 5, nil)
    dlg.receive_item(dlg.u(ctx), "helmet_riot", 5, nil)
    dlg.receive_item(dlg.u(ctx), "armor_riot_arm", 5, nil)
    dlg.receive_item(dlg.u(ctx), "armor_riot_leg", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_5", function(ctx)
    dlg.consume_item(dlg.u(ctx), "broken_yrax_trifacet", 1, 0)
    dlg.set_var(dlg.u(ctx), "broken_yrax_trifacet_sold", (dlg.var_num(dlg.u(ctx), "broken_yrax_trifacet_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_4", function(ctx)
    dlg.consume_item(dlg.u(ctx), "broken_yrax_triakis", 1, 0)
    dlg.set_var(dlg.u(ctx), "broken_yrax_triakis_sold", (dlg.var_num(dlg.u(ctx), "broken_yrax_triakis_sold")) + 1)
    local _n177, _u178 = dlg.npc(ctx), dlg.u(ctx)
    if _n177 and _u178 then services.trade.pay(_n177, _u178, -1000) end
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "broken_golden_monolith", 1, 0)
    dlg.set_var(dlg.u(ctx), "broken_golden_monolith_sold", (dlg.var_num(dlg.u(ctx), "broken_golden_monolith_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 7, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_broken_yrax", function(ctx)
    dlg.consume_item(dlg.u(ctx), "broken_yrax_delta", 1, 0)
    dlg.set_var(dlg.u(ctx), "broken_yrax_delta_sold", (dlg.var_num(dlg.u(ctx), "broken_yrax_delta_sold")) + 1)
    local _n179, _u180 = dlg.npc(ctx), dlg.u(ctx)
    if _n179 and _u180 then services.trade.pay(_n179, _u180, -200) end
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_3", function(ctx)
    dlg.consume_item(dlg.u(ctx), "broken_yrax_quadraphract_leg", 1, 0)
    dlg.set_var(dlg.u(ctx), "broken_yrax_quadraphract_leg_sold", (dlg.var_num(dlg.u(ctx), "broken_yrax_quadraphract_leg_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken", function(ctx)
    dlg.consume_item(dlg.u(ctx), "broken_yrax_quadraphract", 1, 0)
    dlg.set_var(dlg.u(ctx), "broken_yrax_quadraphract_sold", (dlg.var_num(dlg.u(ctx), "broken_yrax_quadraphract_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 25, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot_yrax_3", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_yrax_trifacet", 1, 0)
    dlg.set_var(dlg.u(ctx), "bot_yrax_trifacet_sold", (dlg.var_num(dlg.u(ctx), "bot_yrax_trifacet_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot_yrax", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_yrax_triakis", 1, 0)
    dlg.set_var(dlg.u(ctx), "bot_yrax_triakis_sold", (dlg.var_num(dlg.u(ctx), "bot_yrax_triakis_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_golden_monolith", 1, 0)
    dlg.set_var(dlg.u(ctx), "bot_golden_monolith_sold", (dlg.var_num(dlg.u(ctx), "bot_golden_monolith_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 16, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot_yrax_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_yrax_delta", 1, 0)
    dlg.set_var(dlg.u(ctx), "bot_yrax_delta_sold", (dlg.var_num(dlg.u(ctx), "bot_yrax_delta_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_protective_gear_robofac_intercom_services", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 2, 0)
    dlg.receive_item(dlg.u(ctx), "mask_gas_half", 1, nil)
    dlg.receive_item(dlg.u(ctx), "robofac_enviro_suit", 1, nil)
    dlg.receive_item(dlg.u(ctx), "gasfilter_med", 1, nil)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_4", function(ctx)
    return (((not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) or ((dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_knows_about_u_cyberframe", ""))))) and (not (dlg.global_num("hub01_intercom_locked") == 1)) and (("yes" == (dlg.global_str("hub01_intercom_trade_unlocked", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_intercom_npc_intercom_trade", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_3", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_knows_about_u_cyberframe", ""))))) and (not (dlg.global_num("hub01_intercom_locked") == 1)) and (("yes" == (dlg.global_str("hub01_intercom_trade_unlocked", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_intercom_npc_intercom_trade", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_5", function(ctx)
    return ((not (dlg.global_num("hub01_intercom_locked") == 1)) and (not (("yes" == (dlg.global_str("hub01_intercom_trade_unlocked", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_intercom_npc_intercom_trade", ""))))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_1"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "u_informed_robofac_of_exodii", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_2", function(ctx)
    return ((not (dlg.global_num("hub01_intercom_locked") == 1)) and (not (("yes" == (dlg.global_str("hub01_intercom_trade_unlocked", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_intercom_npc_intercom_trade", ""))))) and dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_1"))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade", function(ctx)
    return ((not (dlg.global_num("hub01_intercom_locked") == 1)) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_informed_robofac_of_exodii", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "u_give_robofac_exodii_info", "")))) and (not (("yes" == (dlg.global_str("hub01_intercom_trade_unlocked", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_intercom_npc_intercom_trade", ""))))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_robofac_intercom_1", function(ctx)
    return ((not (dlg.global_num("hub01_intercom_locked") == 1)) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_give_robofac_exodii_info", ""))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_1"))) and (not (("yes" == (dlg.global_str("hub01_intercom_trade_unlocked", ""))) or ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_intercom_npc_intercom_trade", ""))))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked", function(ctx)
    return ((not (dlg.global_num("hub01_intercom_locked") == 1)) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_u_met_robofac_intercom", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_armor_breakthrough_robofac_intercom_services", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_hub_rnd_u_waiting_on_armor"), 1) >= 86400) and dlg.has_items(dlg.u(ctx), "RobofacCoin", 6, 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_hub01_uhmwpe_researched", function(ctx)
    return ((dlg.global_num("hub01_uhmwpe_researched") ~= 1) and dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_gave_armor_disk"))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_services", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "RobofacCoin", 6, 0) and dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_can_buy_armor"))
end)

local INTERCOM_CORE_GROUP_19 = {
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_2", "dialogue_robofac_merc_1_robofac_merc_1_HWP" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_anchor", "dialogue_hub_rnd_u_completed_anchor_pt_1" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_3", "dialogue_hub_rnd_u_completed_resonance_suit_pt_1" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_19) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_exists(dlg.u(ctx), entry[2]) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_project_ongoing")))
    end)
end

local INTERCOM_CORE_GROUP_20 = {
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_phase", "phase_immersion_suit" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_rm13", "rm13_armor" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_2", "combat_exoskeleton_light_salvaged" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_4", "robofac_resonance_suit" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_20) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.has_items(dlg.u(ctx), entry[2], 1, 0) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_project_ongoing")))
    end)
end

local INTERCOM_CORE_GROUP_21 = {
    { "dlg_cond_robofac_intercom_anchor_pt_1_started", "dimensional_anchor", "dialogue_hub_rnd_u_completed_anchor_pt_1" },
    { "dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom", "xedra_artifact_cleansuit", "dialogue_hub_rnd_u_completed_resonance_suit_pt_1" },
}
for _, entry in ipairs(INTERCOM_CORE_GROUP_21) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.has_items(dlg.u(ctx), entry[2], 1, 0) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_project_ongoing")) and (not dlg.var_exists(dlg.u(ctx), entry[3])))
    end)
end

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_hew", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "xedra_mobile_weather_station", 1, 0) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_accepted_robofac_intercom_mws_4", ""))) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_project_ongoing")) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_completed_mws")))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_hub01_hwp_exotic", function(ctx)
    return ((dlg.global_num("hub01_hwp_exotic_researched") ~= 1) and (not dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_project_ongoing")) and dlg.var_exists(dlg.u(ctx), "dialogue_hub_rnd_u_has_researched_gun") and (dlg.has_items(dlg.u(ctx), "pamd68", 1, 0) or dlg.has_items(dlg.u(ctx), "pamd71z", 1, 0)))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_intercom_maybe_add_free_merchant_camp", function(ctx)
    hooks.call("dda:exodii_robofac.intercom_maybe_add_free_merchant_camp", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

ccb.runtime.handler("dlg_act_robofac_intercom_a_intercom_spawn_armor_set_armor_type", function(ctx)
    dlg.consume_item(dlg.u(ctx), "RobofacCoin", 6, 0)
    hooks.call("dda:exodii_robofac.intercom_spawn_armor_set", { actor = dlg.u(ctx), target = dlg.npc(ctx), armor_type = "robofac_armor_pieces_military" })
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_finished_intercom_spawn_armor_set_armor", function(ctx)
    hooks.call("dda:exodii_robofac.intercom_spawn_armor_set", { actor = dlg.u(ctx), target = dlg.npc(ctx), armor_type = dlg.var_str(dlg.u(ctx), "dialogue_hub_rnd_u_armor_type", "") })
end)
