-- DDA dialogue_robofac_intercom
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_shared_text_when_catalegacy_future", function(ctx)
    return services.gameplay.mods.is_loaded("catalegacy_future")
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_no_npc_faction_trust", function(ctx)
    return (H.npc_faction_trust(H.npc(ctx)) >= (5))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_npc_faction_trust_isherwood_chris_1", function(ctx)
    return ((H.npc_faction_trust(H.npc(ctx)) >= (5)) and H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and (H.global_var_num("isherwood_gear_status") < 1) and (not (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_bought_riot_gear", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "npc_dialogue_exodii_npc_bought_riot_gear", ""))))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_intercom_pay_back_on_specimens", function(ctx)
    return ((("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_pay_back_on_specimens", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "npc_dialogue_intercom_u_pay_back_on_specimens", "")))) and (H.global_var_num("isherwood_barry_rescued") == 1) and H.char_has_mission(H.u(ctx), "MISSION_HUB01_PAY_BACK_RIOT_GEAR"))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_knows_exodii_hub01_bought_2", function(ctx)
    return ((H.global_var_num("hub01_knows_exodii") == 1) and (not (H.global_var_num("hub01_bought_exodii_warehouse") == 1)) and (H.char_has_mission(H.u(ctx), "EXODII_MISSION_WAREHOUSE") or (H.global_var_num("warehouse_was_found") == 1) or ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_u_found_warehouse", ""))) or (H.var_num(H.u(ctx), "rebooted_locator") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_knows_exodii_hub01_bought", function(ctx)
    return ((not (H.global_var_num("hub01_knows_exodii") == 1)) and (not (H.global_var_num("hub01_bought_exodii_warehouse") == 1)) and (H.char_has_mission(H.u(ctx), "EXODII_MISSION_WAREHOUSE") or (H.global_var_num("warehouse_was_found") == 1) or ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_u_found_warehouse", ""))) or (H.var_num(H.u(ctx), "rebooted_locator") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_promised_warehouse_info_hub01", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_hub_waiting_on_warehouse") and 1 or 0)) and (H.global_var_num("hub01_promised_warehouse_info") ~= 1) and (H.global_var_num("hub01_stole_warehouse") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_promised_warehouse_info_hub01_2", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_hub_waiting_on_warehouse") and 1 or 0)) and (H.global_var_num("hub01_promised_warehouse_info") == 1) and (H.global_var_num("hub01_stole_warehouse") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_stole_warehouse", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_hub_waiting_on_warehouse") and 1 or 0)) and (H.global_var_num("hub01_stole_warehouse") ~= 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_told_u_about_warehouse_2", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_hub_waiting_on_autodoc") and 1 or 0)) and (H.global_var_num("hub01_told_u_about_warehouse_autodoc") ~= 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_services_hub01_told_u_about_warehouse_autodoc", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_hub_waiting_on_autodoc") and 1 or 0)) and (H.global_var_num("hub01_told_u_about_warehouse_autodoc") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_learns_u_cyborg_line_hub01_knows_exodii", function(ctx)
    return (H.global_var_num("hub01_knows_exodii") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_learns_u_cyborg_hub01_knows_exodii", function(ctx)
    return (H.global_var_num("hub01_knows_exodii") ~= 1)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_warehouse_was_found", function(ctx)
    return ((H.global_var_num("warehouse_was_found") == 1) or ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_u_found_warehouse", ""))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_3_warehouse_was_found", function(ctx)
    return ((H.global_var_num("warehouse_was_found") == 1) or (H.var_num(H.u(ctx), "rebooted_locator") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_3_warehouse_was_found_2", function(ctx)
    return ((not (H.global_var_num("warehouse_was_found") == 1)) and (not (H.var_num(H.u(ctx), "rebooted_locator") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_buy_exodii_warehouse_4_line_robofac_intercom", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_warehouse"), 1) >= 86400)
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_line_robofac_intercom_services", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600)
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_no_2", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1036800)
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_no", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 604800)
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_robofac_intercom_services", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) < 1209600)
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_exodi_intercom_autodoc_b_exodii", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_robofac_intercom_services", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600) and (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1))
end)

ccb.runtime.handler("dlg_cond_exodi_intercom_autodoc_b_exodi_intercom_autodoc_b_cybernetics", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_waiting_on_autodoc"), 1) >= 1209600) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)))
end)

ccb.runtime.handler("dlg_cond_mission_robofac_intercom_circuit_safari_line_hub01_told_u", function(ctx)
    return (H.global_var_num("hub01_told_u_about_warehouse_autodoc") == 1)
end)

ccb.runtime.handler("dlg_cond_mission_robofac_intercom_lixa_sm_1_offer_hew_lixa_data_sold", function(ctx)
    return (H.global_var_num("HEW_lixa_data_sold") > 0)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_robot_sm_1", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_ROBOT_SM_1") and H.char_has_items_sum(H.u(ctx), { { item = "bot_yrax_trifacet", amount = 1 } }))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_chop_shop_robofac", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_CHOP_SHOP") and (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_circuit_safari_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_CIRCUIT_SAFARI") and H.char_has_items_sum(H.u(ctx), { { item = "broken_exodii_worker", amount = 1 } }))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_mws_1", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_MWS_1"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_mws_1", "")))) and (H.var_num(H.u(ctx), "portal_storm_recordings_sold") >= 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_mws_monster_corpse", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_MWS_MONSTER_CORPSE"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_mws_monster_corpse", "")))) and (H.global_var_num("HEW_monster_corpse_data_sold") > 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_ivas_ancilla", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_IVAS"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_ivas", "")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_3", ""))) and (("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_mws_4", ""))) or (H.var_num(H.u(ctx), "portal_storm_recordings_sold") > 2) or (H.global_var_num("ancilla_autodoc_placed") == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_lixa_sm_1_hew_lixa", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_LIXA_SM_1"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_lixa_sm_1", "")))) and (not ("no" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_lixa_sm_1", "")))) and ((H.var_num(H.u(ctx), "portal_storm_recordings_sold") > 2) or (H.global_var_num("HEW_lixa_data_sold") > 0)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_chop_shop_robofac_2", function(ctx)
    return (((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_CHOP_SHOP"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_chop_shop", "")))) and (not (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1)) and (H.global_var_num("hub01_stole_warehouse") == 1) and (not (H.global_var_num("ancilla_autodoc_placed") == 1))) or ((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_CHOP_SHOP"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_chop_shop", "")))) and (not (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1)) and (H.global_var_num("ancilla_fortress_placed") == 1) and (not (H.global_var_num("ancilla_autodoc_placed") == 1))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_contracts_robofac_intercom_circuit_safari", function(ctx)
    return (((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_CIRCUIT_SAFARI"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_circuit_safari", "")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_robot_sm_1", ""))) and (H.global_var_num("hub01_stole_warehouse") == 1) and (H.global_var_num("hub01_told_u_about_warehouse") == 1) and (not (H.global_var_num("ancilla_autodoc_placed") == 1))) or ((not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_CIRCUIT_SAFARI"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_circuit_safari", "")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_robot_sm_1", ""))) and (H.global_var_num("ancilla_fortress_placed") == 1) and (not (H.global_var_num("ancilla_autodoc_placed") == 1))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_rifle_breakthrough_line_robofac_intercom", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_gun"), 1) >= 604800)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_armor_request_hub01_uhmwpe_researched", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 12, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_can_buy_armor") and 1 or 0))) and (H.global_var_num("hub01_uhmwpe_researched") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_repair_line_robofac_intercom_services", function(ctx)
    return (H.var_num(H.u(ctx), "timer_hub_rnd_u_waiting_on_hub") < services.turn())
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_phase_repair_choices", function(ctx)
    return H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "phase_suit_reverse_engineered") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_phase_repair_hub01_phase_suit_reverse", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 10, 0) and (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "phase_suit_reverse_engineered") and 1 or 0)) or ("yes" == (H.var_str("global", nil, ctx, "hub01_phase_suit_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_phase_repair_hub01_phase_suit_reverse_2", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 12, 0) and (not (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "phase_suit_reverse_engineered") and 1 or 0)))) and (not ("yes" == (H.var_str("global", nil, ctx, "hub01_phase_suit_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_rm13_repair_choices", function(ctx)
    return H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "rm13_reverse_engineered") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_rm13_repair_hub01_rm13_reverse_engineered", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 10, 0) and H.char_has_items(H.u(ctx), "rm13_battery", 1, 0) and (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "rm13_reverse_engineered") and 1 or 0)) or ("yes" == (H.var_str("global", nil, ctx, "hub01_rm13_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_rm13_repair_hub01_rm13_reverse_engineered_2", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 12, 0) and H.char_has_items(H.u(ctx), "rm13_battery", 1, 0) and (not (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "rm13_reverse_engineered") and 1 or 0)))) and (not ("yes" == (H.var_str("global", nil, ctx, "hub01_rm13_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_exoskeleton_repair_choices", function(ctx)
    return H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "combat_exoskeleton_reverse_engineered") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_exoskeleton_repair_hub01_combat_exoskeleton_2", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 10, 0) and (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "combat_exoskeleton_reverse_engineered") and 1 or 0)) or ("yes" == (H.var_str("global", nil, ctx, "hub01_combat_exoskeleton_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_exoskeleton_repair_hub01_combat_exoskeleton", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 12, 0) and (not (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "combat_exoskeleton_reverse_engineered") and 1 or 0)))) and (not ("yes" == (H.var_str("global", nil, ctx, "hub01_combat_exoskeleton_reverse_engineered", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_line_robofac_intercom_services", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_hub"), 1) >= 432000)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_line_robofac_intercom_services_2", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_hub"), 1) >= 172800)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_1", function(ctx)
    return (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_2", function(ctx)
    return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hwp_exodii_complete_line_robofac_intercom", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_hub"), 1) >= 259200)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_portal_storm_data_portal_storm_medium_2", function(ctx)
    return (H.char_has_items(H.u(ctx), "medium_printout_portal_storm_data", 1, 0) and (H.global_var_num("portal_storm_medium_data_sold") < 15))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_portal_storm_data_portal_storm_medium", function(ctx)
    return (H.char_has_items(H.u(ctx), "small_printout_portal_storm_data", 1, 0) and (H.global_var_num("portal_storm_medium_data_sold") < 15) and (H.global_var_num("portal_storm_small_data_sold") < 3))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_portal_storm_data_small_line_portal", function(ctx)
    return (H.global_var_num("portal_storm_small_data_sold") >= 3)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_portal_storm_data_medium_line_portal", function(ctx)
    return (H.global_var_num("portal_storm_medium_data_sold") >= 15)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_portal_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_portal", 1, 0) and (H.global_var_num("HEW_portal_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_portal_storm_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_portal_storm", 1, 0) and (H.global_var_num("HEW_portal_storm_data_sold") < 15))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_vitrified_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_vitrified", 1, 0) and (H.global_var_num("HEW_vitrified_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_exodii_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_exodii", 1, 0) and (H.global_var_num("HEW_exodii_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_temple_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_strange_temple", 1, 0) and (H.global_var_num("HEW_temple_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_lixa_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_lixa", 1, 0) and (H.global_var_num("HEW_lixa_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_highlands_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_highlands", 1, 0) and (H.global_var_num("HEW_highlands_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_labyrinth_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_labyrinth", 1, 0) and (H.global_var_num("HEW_labyrinth_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_physics_lab_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_physics_lab", 1, 0) and (H.global_var_num("HEW_physics_lab_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_amigara_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_amigara", 1, 0) and (H.global_var_num("HEW_amigara_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_radiosphere_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_radiosphere", 1, 0) and (H.global_var_num("HEW_radiosphere_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_monster_corpse_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_monster_corpse", 1, 0) and (H.global_var_num("HEW_monster_corpse_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_cabin_reverb_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_cabin_reverb", 1, 0) and (H.global_var_num("HEW_cabin_reverb_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_cabin_reverb_dimension_data", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_cabin_reverb_dimension", 1, 0) and (H.global_var_num("HEW_cabin_reverb_dimension_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_barricaded_church_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_barricaded_church", 1, 0) and (H.global_var_num("HEW_barricaded_church_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_morgantown_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_morgantown", 1, 0) and (H.global_var_num("HEW_morgantown_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_string_dimension_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_string_dimension", 1, 0) and (H.global_var_num("HEW_string_dimension_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_spiral_mine_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_spiral_mine", 1, 0) and (H.global_var_num("HEW_spiral_mine_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_void_spider_lair_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_void_spider_lair", 1, 0) and (H.global_var_num("HEW_void_spider_lair_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_portal_storm_dungeon_data", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_portal_storm_dungeon", 1, 0) and (H.global_var_num("HEW_portal_storm_dungeon_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_inner_cabins_alpha_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_inner_cabins_open_field", 1, 0) and (H.global_var_num("HEW_inner_cabins_alpha_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_inner_cabins_beta_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_inner_cabins_warped_cabin", 1, 0) and (H.global_var_num("HEW_inner_cabins_beta_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_hew_inner_cabins_gamma_data_sold", function(ctx)
    return (H.char_has_items(H.u(ctx), "HEW_printout_data_inner_cabins_home_cabin", 1, 0) and (H.global_var_num("HEW_inner_cabins_gamma_data_sold") < 1))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_storm_line_hew_portal_storm", function(ctx)
    return (H.global_var_num("HEW_portal_storm_data_sold") >= 15)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_line_hew_inner_cabins_data_sold", function(ctx)
    return (H.global_var_num("HEW_inner_cabins_data_sold") >= 2)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_hew_data_inner_cabins_no_hew_cabin", function(ctx)
    return (H.global_var_num("HEW_cabin_reverb_dimension_data_sold") >= 1)
end)

ccb.runtime.handler("dlg_act_shared_4", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_GENERIC_EOC", 600)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_talkjob", function(ctx)
    H.consume_item(H.u(ctx), "exodii_chop_shop_head", 1, 0)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_you_buy_riot_gear_on_credit", function(ctx)
    H.receive_item(H.u(ctx), "armor_riot", 5, nil)
    H.receive_item(H.u(ctx), "helmet_riot", 5, nil)
    H.receive_item(H.u(ctx), "armor_riot_arm", 5, nil)
    H.receive_item(H.u(ctx), "armor_riot_leg", 5, nil)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_aid", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 4, 0)
end)

ccb.runtime.handler("dlg_act_shared_3", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 8, 0)
end)

ccb.runtime.handler("dlg_act_bem_hireable_2", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 12, 0)
end)

ccb.runtime.handler("dlg_act_robofac", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 2, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "talked_to_hub", 1)
end)

ccb.runtime.handler("dlg_act_robofac_on_enter_hub01_knows_exodii", function(ctx)
    H.set_var("global", nil, ctx, "hub01_knows_exodii", 1)
end)

ccb.runtime.handler("dlg_act_shared_robofac_exodii_cbm_knowledge", function(ctx)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_exodii_info_reward_robofac_intercom_intro_4_2", function(ctx)
    H.receive_item(H.u(ctx), "armor_riot", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_exodii_info_reward_robofac_intercom_intro_4", function(ctx)
    H.receive_item(H.u(ctx), "usp_9mm", 1, nil)
    H.receive_item(H.u(ctx), "usp9mag", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_nano_ask_on_enter", function(ctx)
    H.consume_item(H.u(ctx), "template_armor", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_nano_ask_on_enter_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_armor", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_intercom_free_merchant_delivery", function(ctx)
    H.consume_item(H.u(ctx), "fema_data", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_positive_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "hub01_good_candidate", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_positive_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "robofac_basic_vambraces", 1, nil)
    H.receive_item(H.u(ctx), "robofac_basic_greaves", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_introduce_exodii_via_warehouse_hub01_knows", function(ctx)
    H.set_var("global", nil, ctx, "hub01_knows_exodii", 1)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_hub01_bought_exodii", function(ctx)
    H.set_var("global", nil, ctx, "hub01_bought_exodii_warehouse", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_2_hub01_bought_exodii", function(ctx)
    H.set_var("global", nil, ctx, "hub01_bought_exodii_warehouse", 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_2_hub01_bought_exodii_2", function(ctx)
    H.set_var("global", nil, ctx, "hub01_bought_exodii_warehouse", 1)
    H.set_var("global", nil, ctx, "hub01_promised_warehouse_info", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_2a_success_hub01_bought_3", function(ctx)
    H.set_var("global", nil, ctx, "hub01_bought_exodii_warehouse", 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 10, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_2a_success_hub01_bought_2", function(ctx)
    H.set_var("global", nil, ctx, "hub01_bought_exodii_warehouse", 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
    H.set_var("global", nil, ctx, "hub01_promised_warehouse_info", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_2a_success_hub01_bought", function(ctx)
    H.set_var("global", nil, ctx, "hub01_bought_exodii_warehouse", 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 10, nil)
    H.set_var("global", nil, ctx, "hub01_promised_warehouse_info", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_3_hub01_and_exodii_found", function(ctx)
    H.set_var("global", nil, ctx, "hub01_and_exodii_found_warehouse", 1)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_waiting_on_warehouse", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_3_hub01_stole_warehouse", function(ctx)
    H.set_var("global", nil, ctx, "hub01_stole_warehouse", 1)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_waiting_on_warehouse", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_4a_hub01_told_u_about", function(ctx)
    H.set_var("global", nil, ctx, "hub01_told_u_about_warehouse", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_exodii_warehouse_4b_hub01_told_u_about", function(ctx)
    H.set_var("global", nil, ctx, "hub01_told_u_about_warehouse", 1)
    H.set_var("global", nil, ctx, "hub01_told_u_about_warehouse_autodoc", 1)
end)

ccb.runtime.handler("dlg_act_exodi_intercom_autodoc_b_hub01_promised_cbm_reward", function(ctx)
    H.set_var("global", nil, ctx, "hub01_promised_cbm_reward", 1)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_1_inquire_mission_robofac_intercom_1", function(ctx)
    H.consume_item(H.u(ctx), "robofac_test_data", 1, 0)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_robot_sm_1_offer_mission_robofac", function(ctx)
    H.receive_item(H.u(ctx), "UPS_OFF", 1, nil)
    H.receive_item(H.u(ctx), "heavy_battery_cell", 1, nil)
    H.receive_item(H.u(ctx), "robofac_yrax_trifacet_deactivation_manual", 1, nil)
    H.receive_item(H.u(ctx), "hm12", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_portal_sm_1_offer_mission_robofac", function(ctx)
    H.receive_item(H.u(ctx), "nre_recorder", 1, nil)
    H.receive_item(H.u(ctx), "medium_battery_cell", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_mws_1_offer_mission_robofac_intercom", function(ctx)
    H.receive_item(H.u(ctx), "mobile_weather_station", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_mws_3_offer_mission_robofac_intercom", function(ctx)
    H.receive_item(H.u(ctx), "xedra_mobile_weather_station", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_mws_4_offer_mission_robofac_intercom", function(ctx)
    H.receive_item(H.u(ctx), "hub_meteorology_pack", 1, nil)
    H.receive_item(H.u(ctx), "folding_solar_panel", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_ivas_offer_mission_robofac_intercom", function(ctx)
    H.receive_item(H.u(ctx), "id_anduril_ar", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_circuit_safari_offer_mission_robofac", function(ctx)
    H.receive_item(H.u(ctx), "bot_robofac_hound", 1, nil)
    H.receive_item(H.u(ctx), "powered_earplugs", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_lixa_sm_1_offer_mission_robofac", function(ctx)
    H.receive_item(H.u(ctx), "id_LIXA", 1, nil)
    H.receive_item(H.u(ctx), "usb_drive_nano", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_2_complete", function(ctx)
    H.consume_item(H.u(ctx), "robofac_hardcase", 1, 0)
    H.receive_item(H.u(ctx), "RobofacCoin", 4, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_lixa_sm_1", function(ctx)
    H.consume_item(H.u(ctx), "lixa_data", 1, 0)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_3_complete", function(ctx)
    H.consume_item(H.u(ctx), "template_photonics", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_robot_sm_1", function(ctx)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "bot_yrax_trifacet", amount = 1 } })
    H.consume_item(H.u(ctx), "bot_yrax_trifacet", 1, 0)
    H.receive_item(H.u(ctx), "RobofacCoin", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_robot_sm_1_2", function(ctx)
    H.consume_item(H.u(ctx), "broken_yrax_trifacet", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_1", function(ctx)
    H.consume_item(H.u(ctx), "mws_portal_storm_weather_data", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_2", function(ctx)
    H.consume_item(H.u(ctx), "xedra_mobile_weather_station", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_3", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_portal_storm", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_mws_monster", function(ctx)
    H.consume_item(H.u(ctx), "mws_monster_corpse_weather_data", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_ivas", function(ctx)
    H.consume_item(H.u(ctx), "military_vis_aug_system", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_hub", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_mission_robofac_intercom_circuit", function(ctx)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "broken_exodii_worker", amount = 1 } })
end)

ccb.runtime.handler("dlg_act_robofac_intercom_contracts_robofac_exodii_cbm_knowledge", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_waiting_on_autodoc", services.turn())
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_mission_robofac_intercom_nre_recorder_replacement_mission", function(ctx)
    H.consume_item(H.u(ctx), "xedra_microphone", 1, 0)
    H.receive_item(H.u(ctx), "nre_recorder", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_rifle_breakthrough_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "robofac_gun", 1, nil)
    H.receive_item(H.u(ctx), "robofac_gun_ar", 1, nil)
    H.receive_item(H.u(ctx), "robofac_gun_smg", 1, nil)
    H.receive_item(H.u(ctx), "robofac_gun_dmr", 1, nil)
    H.receive_item(H.u(ctx), "robofac_gun_shotgun", 1, nil)
    H.receive_item(H.u(ctx), "robofac_gun_kit", 1, nil)
    H.receive_item(H.u(ctx), "robofac40", 2, nil)
    H.receive_item(H.u(ctx), "robofac60", 2, nil)
    H.receive_item(H.u(ctx), "robofac20", 2, nil)
    H.receive_item(H.u(ctx), "robofac10", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_rifle_request_robofac_intercom_rifle_started", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_gun", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_request_robofac_intercom_armor_started", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 3, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_repair_hub01_phase_suit_reverse_engineered", function(ctx)
    if "phase_immersion_suit" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_current_project", "")) then
        H.set_var("actor", H.npc(ctx), ctx, "phase_suit_reverse_engineered", "yes")
        H.set_var("global", nil, ctx, "hub01_phase_suit_reverse_engineered", "yes")
        H.receive_item(H.u(ctx), "phase_immersion_suit", 1, nil)
    end
    if "rm13_armor" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_current_project", "")) then
        H.set_var("actor", H.npc(ctx), ctx, "rm13_reverse_engineered", "yes")
        H.set_var("global", nil, ctx, "hub01_rm13_reverse_engineered", "yes")
        H.receive_item(H.u(ctx), "rm13_armor", 1, nil)
        H.receive_item(H.u(ctx), "rm13_battery", 1, nil)
    end
    if "combat_exoskeleton_light_salvaged" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_current_project", "")) then
        H.set_var("actor", H.npc(ctx), ctx, "combat_exoskeleton_reverse_engineered", "yes")
        H.set_var("global", nil, ctx, "hub01_combat_exoskeleton_reverse_engineered", "yes")
        H.receive_item(H.u(ctx), "combat_exoskeleton_light", 1, nil)
    end
    if "resonance_suit" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_current_project", "")) then
        H.receive_item(H.u(ctx), "robofac_resonance_suit", 1, nil)
    end
end)

ccb.runtime.handler("dlg_act_robofac_intercom_phase_repair_robofac_intercom_repair_started", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
    H.consume_item(H.u(ctx), "phase_immersion_suit", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_robofac_intercom_repair_started_short", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_hub", (services.turn() + 1209600))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_phase_repair_robofac_intercom_repair_started_2", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 12, 0)
    H.consume_item(H.u(ctx), "phase_immersion_suit", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_robofac_intercom_repair_started_long", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_hub", (services.turn() + 3801600))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_rm13_repair_robofac_intercom_repair_started_2", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
    H.consume_item(H.u(ctx), "rm13_armor", 1, 0)
    H.consume_item(H.u(ctx), "rm13_battery", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_rm13_repair_robofac_intercom_repair_started", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 12, 0)
    H.consume_item(H.u(ctx), "rm13_armor", 1, 0)
    H.consume_item(H.u(ctx), "rm13_battery", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_exoskeleton_repair_robofac_intercom_repair_2", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
    H.consume_item(H.u(ctx), "combat_exoskeleton_light_salvaged", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_hub", (services.turn() + 1209600))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_exoskeleton_repair_robofac_intercom_repair", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 12, 0)
    H.consume_item(H.u(ctx), "combat_exoskeleton_light_salvaged", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_hub", (services.turn() + 3801600))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_resonance_suit_repair_robofac_intercom_repair", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
    H.consume_item(H.u(ctx), "robofac_resonance_suit", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_anchor_pt_1_robofac_intercom_anchor_pt_1", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 2, 0)
    H.consume_item(H.u(ctx), "dimensional_anchor", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_anchor_pt_1_complete_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "dimensional_anchor", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_anchor_pt_2_robofac_intercom_anchor_pt_2", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 1, 0)
    H.consume_item(H.u(ctx), "dimensional_anchor", 1, 0)
    H.consume_item(H.u(ctx), "robofac_armor_rig", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_anchor_pt_2_complete_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "robofac_armor_anchor", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_resonance_suit_pt_1_robofac_intercom_resonance", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 2, 0)
    H.consume_item(H.u(ctx), "xedra_artifact_cleansuit", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_resonance_suit_pt_1_complete_robofac_intercom", function(ctx)
    H.receive_item(H.u(ctx), "xedra_artifact_cleansuit", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_resonance_suit_pt_2_robofac_intercom_resonance", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 1, 0)
    H.consume_item(H.u(ctx), "xedra_artifact_cleansuit", 1, 0)
    H.consume_item(H.u(ctx), "robofac_enviro_suit", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_resonance_suit_pt_2_complete_robofac_intercom", function(ctx)
    H.receive_item(H.u(ctx), "robofac_resonance_suit", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hew_upgrade_robofac_intercom_hew_upgrade", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 3, 0)
    H.consume_item(H.u(ctx), "xedra_mobile_weather_station", 1, 0)
    H.consume_item(H.u(ctx), "nre_recorder", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hew_upgrade_complete_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "robofac_mobile_weather_station", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_ivas_complete_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "robofac_head_rig_ar", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_2", function(ctx)
    H.consume_item(H.u(ctx), "pamd68", 1, 0)
    H.consume_item(H.u(ctx), "exodiiBRmag", 1, 0)
    H.consume_item(H.u(ctx), "123ln", 5, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hwp_exodii_robofac_intercom_hwp_exodii_started", function(ctx)
    H.consume_item(H.u(ctx), "pamd71z", 1, 0)
    H.consume_item(H.u(ctx), "exodiiminimag", 1, 0)
    H.consume_item(H.u(ctx), "123ln", 5, 0)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hwp_exodii_complete_on_enter_hub01_hwp_exotic", function(ctx)
    H.set_var("global", nil, ctx, "hub01_hwp_exotic_researched", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_hwp_exodii_complete_robofac_intercom_services", function(ctx)
    H.receive_item(H.u(ctx), "robofac_gun_exodii", 1, nil)
    H.receive_item(H.u(ctx), "robofac60_123ln", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_local_map_robofac_intercom_services", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 1, 0)
    H.mapgen_update(H.u(ctx), "robofachq_surface_entrance", nil, false, 0, 0, 40)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_robofac_intercom_sell", function(ctx)
    H.consume_item(H.u(ctx), "nre_anomaly_printout_data", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "portal_storm_recordings_sold", (H.var_num(H.u(ctx), "portal_storm_recordings_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 10, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_robofac_intercom_sell_2", function(ctx)
    H.consume_item(H.u(ctx), "large_printout_portal_storm_data", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "portal_storm_recordings_sold", (H.var_num(H.u(ctx), "portal_storm_recordings_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 18, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_portal_storm_medium", function(ctx)
    H.consume_item(H.u(ctx), "medium_printout_portal_storm_data", 1, 0)
    H.set_var("global", nil, ctx, "portal_storm_medium_data_sold", (H.global_var_num("portal_storm_medium_data_sold")) + 1)
    H.set_var("actor", H.u(ctx), ctx, "portal_storm_recordings_sold", (H.var_num(H.u(ctx), "portal_storm_recordings_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_portal_storm_small_data", function(ctx)
    H.consume_item(H.u(ctx), "small_printout_portal_storm_data", 1, 0)
    H.set_var("global", nil, ctx, "portal_storm_small_data_sold", (H.global_var_num("portal_storm_small_data_sold")) + 1)
    H.set_var("actor", H.u(ctx), ctx, "portal_storm_recordings_sold", (H.var_num(H.u(ctx), "portal_storm_recordings_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_riot_gear_robofac_intercom_services", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 8, 0)
    H.receive_item(H.u(ctx), "armor_riot", 5, nil)
    H.receive_item(H.u(ctx), "helmet_riot", 5, nil)
    H.receive_item(H.u(ctx), "armor_riot_arm", 5, nil)
    H.receive_item(H.u(ctx), "armor_riot_leg", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_5", function(ctx)
    H.consume_item(H.u(ctx), "broken_yrax_trifacet", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "broken_yrax_trifacet_sold", (H.var_num(H.u(ctx), "broken_yrax_trifacet_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_4", function(ctx)
    H.consume_item(H.u(ctx), "broken_yrax_triakis", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "broken_yrax_triakis_sold", (H.var_num(H.u(ctx), "broken_yrax_triakis_sold")) + 1)
    local _n177, _u178 = H.npc(ctx), H.u(ctx)
    if _n177 and _u178 then services.trade.pay(_n177, _u178, -1000) end
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_2", function(ctx)
    H.consume_item(H.u(ctx), "broken_golden_monolith", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "broken_golden_monolith_sold", (H.var_num(H.u(ctx), "broken_golden_monolith_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 7, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_broken_yrax", function(ctx)
    H.consume_item(H.u(ctx), "broken_yrax_delta", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "broken_yrax_delta_sold", (H.var_num(H.u(ctx), "broken_yrax_delta_sold")) + 1)
    local _n179, _u180 = H.npc(ctx), H.u(ctx)
    if _n179 and _u180 then services.trade.pay(_n179, _u180, -200) end
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_3", function(ctx)
    H.consume_item(H.u(ctx), "broken_yrax_quadraphract_leg", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "broken_yrax_quadraphract_leg_sold", (H.var_num(H.u(ctx), "broken_yrax_quadraphract_leg_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken", function(ctx)
    H.consume_item(H.u(ctx), "broken_yrax_quadraphract", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "broken_yrax_quadraphract_sold", (H.var_num(H.u(ctx), "broken_yrax_quadraphract_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 25, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot_yrax_3", function(ctx)
    H.consume_item(H.u(ctx), "bot_yrax_trifacet", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "bot_yrax_trifacet_sold", (H.var_num(H.u(ctx), "bot_yrax_trifacet_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot_yrax", function(ctx)
    H.consume_item(H.u(ctx), "bot_yrax_triakis", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "bot_yrax_triakis_sold", (H.var_num(H.u(ctx), "bot_yrax_triakis_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot", function(ctx)
    H.consume_item(H.u(ctx), "bot_golden_monolith", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "bot_golden_monolith_sold", (H.var_num(H.u(ctx), "bot_golden_monolith_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 16, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_bot_yrax_2", function(ctx)
    H.consume_item(H.u(ctx), "bot_yrax_delta", 1, 0)
    H.set_var("actor", H.u(ctx), ctx, "bot_yrax_delta_sold", (H.var_num(H.u(ctx), "bot_yrax_delta_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_portal_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_portal", 1, 0)
    H.set_var("global", nil, ctx, "HEW_portal_data_sold", (H.global_var_num("HEW_portal_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_portal_storm_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_portal_storm", 1, 0)
    H.set_var("global", nil, ctx, "HEW_portal_storm_data_sold", (H.global_var_num("HEW_portal_storm_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_vitrified_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_vitrified", 1, 0)
    H.set_var("global", nil, ctx, "HEW_vitrified_data_sold", (H.global_var_num("HEW_vitrified_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_exodii_data_sold_robofac", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_exodii", 1, 0)
    H.set_var("global", nil, ctx, "HEW_exodii_data_sold", (H.global_var_num("HEW_exodii_data_sold")) + 1)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_temple_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_strange_temple", 1, 0)
    H.set_var("global", nil, ctx, "HEW_temple_data_sold", (H.global_var_num("HEW_temple_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_lixa_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_lixa", 1, 0)
    H.set_var("global", nil, ctx, "HEW_lixa_data_sold", (H.global_var_num("HEW_lixa_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_highlands_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_highlands", 1, 0)
    H.set_var("global", nil, ctx, "HEW_highlands_data_sold", (H.global_var_num("HEW_highlands_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_labyrinth_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_labyrinth", 1, 0)
    H.set_var("global", nil, ctx, "HEW_labyrinth_data_sold", (H.global_var_num("HEW_labyrinth_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_physics_lab_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_physics_lab", 1, 0)
    H.set_var("global", nil, ctx, "HEW_physics_lab_data_sold", (H.global_var_num("HEW_physics_lab_data_sold")) + 1)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_amigara_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_amigara", 1, 0)
    H.set_var("global", nil, ctx, "HEW_amigara_data_sold", (H.global_var_num("HEW_amigara_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_radiosphere_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_radiosphere", 1, 0)
    H.set_var("global", nil, ctx, "HEW_radiosphere_data_sold", (H.global_var_num("HEW_radiosphere_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_monster_corpse_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_monster_corpse", 1, 0)
    H.set_var("global", nil, ctx, "HEW_monster_corpse_data_sold", (H.global_var_num("HEW_monster_corpse_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_cabin_reverb_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_cabin_reverb", 1, 0)
    H.set_var("global", nil, ctx, "HEW_cabin_reverb_data_sold", (H.global_var_num("HEW_cabin_reverb_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_cabin_reverb_dimension_data", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_cabin_reverb_dimension", 1, 0)
    H.set_var("global", nil, ctx, "HEW_cabin_reverb_dimension_data_sold", (H.global_var_num("HEW_cabin_reverb_dimension_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_barricaded_church_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_barricaded_church", 1, 0)
    H.set_var("global", nil, ctx, "HEW_barricaded_church_data_sold", (H.global_var_num("HEW_barricaded_church_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_morgantown_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_morgantown", 1, 0)
    H.set_var("global", nil, ctx, "HEW_morgantown_data_sold", (H.global_var_num("HEW_morgantown_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_string_dimension_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_string_dimension", 1, 0)
    H.set_var("global", nil, ctx, "HEW_string_dimension_data_sold", (H.global_var_num("HEW_string_dimension_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_spiral_mine_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_spiral_mine", 1, 0)
    H.set_var("global", nil, ctx, "HEW_spiral_mine_data_sold", (H.global_var_num("HEW_spiral_mine_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_void_spider_lair_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_void_spider_lair", 1, 0)
    H.set_var("global", nil, ctx, "HEW_void_spider_lair_data_sold", (H.global_var_num("HEW_void_spider_lair_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_portal_storm_dungeon_data", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_portal_storm_dungeon", 1, 0)
    H.set_var("global", nil, ctx, "HEW_portal_storm_dungeon_data_sold", (H.global_var_num("HEW_portal_storm_dungeon_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_inner_cabins_alpha_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_inner_cabins_open_field", 1, 0)
    H.set_var("global", nil, ctx, "HEW_inner_cabins_alpha_data_sold", (H.global_var_num("HEW_inner_cabins_alpha_data_sold")) + 1)
    H.set_var("global", nil, ctx, "HEW_inner_cabins_data_sold", (H.global_var_num("HEW_inner_cabins_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_inner_cabins_beta_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_inner_cabins_warped_cabin", 1, 0)
    H.set_var("global", nil, ctx, "HEW_inner_cabins_beta_data_sold", (H.global_var_num("HEW_inner_cabins_beta_data_sold")) + 1)
    H.set_var("global", nil, ctx, "HEW_inner_cabins_data_sold", (H.global_var_num("HEW_inner_cabins_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_inner_cabins_gamma_data_sold", function(ctx)
    H.consume_item(H.u(ctx), "HEW_printout_data_inner_cabins_home_cabin", 1, 0)
    H.set_var("global", nil, ctx, "HEW_inner_cabins_gamma_data_sold", (H.global_var_num("HEW_inner_cabins_gamma_data_sold")) + 1)
    H.set_var("global", nil, ctx, "HEW_inner_cabins_data_sold", (H.global_var_num("HEW_inner_cabins_data_sold")) + 1)
    H.receive_item(H.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_buy_protective_gear_robofac_intercom_services", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 2, 0)
    H.receive_item(H.u(ctx), "mask_gas_half", 1, nil)
    H.receive_item(H.u(ctx), "robofac_enviro_suit", 1, nil)
    H.receive_item(H.u(ctx), "gasfilter_med", 1, nil)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_line_hub01_intercom_locked", function(ctx)
    return (H.global_var_num("hub01_intercom_locked") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_4", function(ctx)
    return (((not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) or ((H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_knows_about_u_cyberframe", ""))))) and (not (H.global_var_num("hub01_intercom_locked") == 1)) and (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_trade_unlocked", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_intercom_npc_intercom_trade", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_3", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_knows_about_u_cyberframe", ""))))) and (not (H.global_var_num("hub01_intercom_locked") == 1)) and (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_trade_unlocked", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_intercom_npc_intercom_trade", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_5", function(ctx)
    return ((not (H.global_var_num("hub01_intercom_locked") == 1)) and (not (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_trade_unlocked", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_intercom_npc_intercom_trade", ""))))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_1"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_informed_robofac_of_exodii", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade_2", function(ctx)
    return ((not (H.global_var_num("hub01_intercom_locked") == 1)) and (not (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_trade_unlocked", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_intercom_npc_intercom_trade", ""))))) and H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_1"))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_hub01_intercom_trade", function(ctx)
    return ((not (H.global_var_num("hub01_intercom_locked") == 1)) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_informed_robofac_of_exodii", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_give_robofac_exodii_info", "")))) and (not (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_trade_unlocked", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_intercom_npc_intercom_trade", ""))))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked_robofac_intercom_1", function(ctx)
    return ((not (H.global_var_num("hub01_intercom_locked") == 1)) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_give_robofac_exodii_info", ""))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_1"))) and (not (("yes" == (H.var_str("global", nil, ctx, "hub01_intercom_trade_unlocked", ""))) or ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_intercom_npc_intercom_trade", ""))))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_hub01_intercom_locked", function(ctx)
    return ((not (H.global_var_num("hub01_intercom_locked") == 1)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_u_met_robofac_intercom", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_armor_breakthrough_line", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_armor"), 1) >= 86400)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_armor_breakthrough_robofac_intercom_services", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_armor"), 1) >= 86400) and H.char_has_items(H.u(ctx), "RobofacCoin", 6, 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_armor_finished_line_robofac_intercom_services", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_hub_rnd_u_waiting_on_hub"), 1) >= 86400)
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_hub01_uhmwpe_researched", function(ctx)
    return ((H.global_var_num("hub01_uhmwpe_researched") ~= 1) and H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_gave_armor_disk") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_services", function(ctx)
    return (H.char_has_items(H.u(ctx), "RobofacCoin", 6, 0) and H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_can_buy_armor") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_2", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_robofac_merc_1_robofac_merc_1_HWP") and 1 or 0)) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_rifle", function(ctx)
    return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_hub_rnd_u_waiting_on_gun") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_armor", function(ctx)
    return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_armor_type") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_anchor", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_completed_anchor_pt_1") and 1 or 0)) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_3", function(ctx)
    return (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_completed_resonance_suit_pt_1") and 1 or 0)) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_phase", function(ctx)
    return (H.char_has_items(H.u(ctx), "phase_immersion_suit", 1, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_rm13", function(ctx)
    return (H.char_has_items(H.u(ctx), "rm13_armor", 1, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_2", function(ctx)
    return (H.char_has_items(H.u(ctx), "combat_exoskeleton_light_salvaged", 1, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_4", function(ctx)
    return (H.char_has_items(H.u(ctx), "robofac_resonance_suit", 1, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started", function(ctx)
    return (H.char_has_items(H.u(ctx), "dimensional_anchor", 1, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_completed_anchor_pt_1") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom", function(ctx)
    return (H.char_has_items(H.u(ctx), "xedra_artifact_cleansuit", 1, 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_completed_resonance_suit_pt_1") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_robofac_intercom_hew", function(ctx)
    return (H.char_has_items(H.u(ctx), "xedra_mobile_weather_station", 1, 0) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_accepted_robofac_intercom_mws_4", ""))) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_completed_mws") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_intercom_anchor_pt_1_started_hub01_hwp_exotic", function(ctx)
    return ((H.global_var_num("hub01_hwp_exotic_researched") ~= 1) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_project_ongoing") and 1 or 0))) and H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_has_researched_gun") and 1 or 0)) and (H.char_has_items(H.u(ctx), "pamd68", 1, 0) or H.char_has_items(H.u(ctx), "pamd71z", 1, 0)))
end)

ccb.runtime.handler("dlg_act_robofac_intercom_intercom_maybe_add_free_merchant_camp", function(ctx)
    H.run_eoc("EOC_INTERCOM_MAYBE_ADD_FREE_MERCHANT_CAMP", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_breakthrough_on_enter_hub01_uhmwpe", function(ctx)
    H.set_var("global", nil, ctx, "hub01_uhmwpe_researched", 1)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_a_intercom_spawn_armor_set_armor_type", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 6, 0)
    H.run_eoc("EOC_INTERCOM_SPAWN_ARMOR_SET", ctx, { ["armor_type"] = "robofac_armor_pieces_military" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_armor_finished_intercom_spawn_armor_set_armor", function(ctx)
    H.run_eoc("EOC_INTERCOM_SPAWN_ARMOR_SET", ctx, { ["armor_type"] = H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_armor_type", "") }, nil, nil)
end)
