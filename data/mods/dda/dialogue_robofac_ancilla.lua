-- DDA dialogue_robofac_ancilla
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_balthazar_intercom_trial_balthazar_power", function(ctx)
    return (H.global_var_num("balthazar_power") < 50)
end)

ccb.runtime.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_small", function(ctx)
    return (H.char_has_items_sum(H.u(ctx), { { item = "ground_solar_panel", amount = 12 } }) and (H.var_num(H.u(ctx), "negotiated_balthazar_solar") < 1))
end)

ccb.runtime.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_medium", function(ctx)
    return (H.char_has_items_sum(H.u(ctx), { { item = "ground_solar_panel", amount = 12 } }) and (H.var_num(H.u(ctx), "negotiated_balthazar_solar") <= 1))
end)

ccb.runtime.handler("dlg_cond_balthazar_solar_panel_balthazar_solar_panel_reward_big", function(ctx)
    return (H.char_has_items_sum(H.u(ctx), { { item = "ground_solar_panel", amount = 12 } }) and (H.var_num(H.u(ctx), "negotiated_balthazar_solar") == 3))
end)

ccb.runtime.handler("dlg_cond_balthazar_meet_reward_negotiate_weak_2_balthazar_meet_reward", function(ctx)
    return (H.var_num(H.u(ctx), "knowns_control_center_balthazar") == 1)
end)

ccb.runtime.handler("dlg_cond_balthazar_meet_robot_weak_balthazar_meet_reward_negotiate_weak", function(ctx)
    return (H.var_num(H.u(ctx), "negotiated_balthazar_solar") == 2)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_mission_list", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_robofac_merc_1_helped_with_missions", ""))) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_robofac_merc_1_temporal_follower", "")))) and (not (false)) and (not (ctx:assigned_mission_count() == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_coins", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_robofac_merc_1_has_gold_deal", "")))) and (not (false)) and (not (ctx:assigned_mission_count() == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_hwp", function(ctx)
    return (((H.char_stat(H.u(ctx), "perception") >= (10)) or (H.char_skill(H.u(ctx), "mechanics") >= 4) or (H.char_skill(H.u(ctx), "gun") >= 2)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_robofac_merc_1_robofac_merc_1_HWP", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_hwp_yes", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_robofac_merc_1_robofac_merc_1_HWP", ""))) and (H.var_num(H.u(ctx), "favor_owed_to_u_robofac_merc_1_favor") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_can_research_rifle", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_hwp_no", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_robofac_merc_1_robofac_merc_1_HWP", ""))) and (H.var_num(H.u(ctx), "favor_owed_to_u_robofac_merc_1_favor") ~= 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_hub_rnd_u_can_research_rifle", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_main_robofac_merc_1_gender", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_robofac_merc_1_asked_gender", "")))) and (H.npc_opinion(H.npc(ctx), "trust") >= 3))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_hwp_explanation_robofac_merc_1_hwp_yes", function(ctx)
    return (H.var_num(H.u(ctx), "favor_owed_to_u_robofac_merc_1_favor") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_hwp_no_mission_list", function(ctx)
    return ((not (false)) and (not (ctx:assigned_mission_count() == 1)))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_1_hwp_no_robofac_merc_1_hwp_if_i_owe_you", function(ctx)
    return (not ((not (false)) and (not (ctx:assigned_mission_count() == 1))))
end)

ccb.runtime.handler("dlg_cond_shared_line_npc_faction_trust", function(ctx)
    return (H.npc_faction_trust(H.npc(ctx)) >= (10))
end)

ccb.runtime.handler("dlg_cond_robofac_scientist_garage_sell_exodii_4", function(ctx)
    return H.char_has_items_sum(H.u(ctx), { { item = "broken_exodii_worker", amount = 1 } })
end)

ccb.runtime.handler("dlg_cond_robofac_scientist_garage_sell_exodii_2", function(ctx)
    return H.char_has_items_sum(H.u(ctx), { { item = "broken_exodii_quad", amount = 1 } })
end)

ccb.runtime.handler("dlg_cond_robofac_scientist_garage_sell_exodii_3", function(ctx)
    return H.char_has_items_sum(H.u(ctx), { { item = "broken_exodii_turret", amount = 1 } })
end)

ccb.runtime.handler("dlg_cond_robofac_scientist_garage_sell_exodii", function(ctx)
    return H.char_has_items_sum(H.u(ctx), { { item = "broken_exodii_sniper_drone", amount = 1 } })
end)

ccb.runtime.handler("dlg_cond_robofac_scientist_garage_research_progress_yes_robofac_exodii", function(ctx)
    return (H.global_var_num("robofac_exodii_cbm_knowledge") > 50)
end)

ccb.runtime.handler("dlg_cond_ancilla_barkeep_ancilla_bem_human_sample_reward", function(ctx)
    return (H.var_num(H.u(ctx), "counter_BEM_BEM_human_sample_reward_owed") >= 1)
end)

ccb.runtime.handler("dlg_cond_ancilla_barkeep_tap_text_when_npc_faction_trust", function(ctx)
    return (H.npc_faction_trust(H.npc(ctx)) >= (20))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_hub01_promised_cbm_reward", function(ctx)
    return ((H.global_var_num("hub01_promised_cbm_reward") == 1) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (H.char_has_trait(H.u(ctx), "Hub01_CBM_Interface") == 1)) and (not (H.char_has_flag(H.u(ctx), "NO_CBM_INSTALLATION"))) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_hub01_promised_cbm_reward_2", function(ctx)
    return ((H.global_var_num("hub01_promised_cbm_reward") == 1) and (not (H.char_has_trait(H.u(ctx), "Hub01_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface_brain_lesion") == 1)) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_services_hub01_promised_cbm_reward", function(ctx)
    return ((H.global_var_num("hub01_promised_cbm_reward") == 1) and (not (H.char_has_trait(H.u(ctx), "Hub01_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (H.char_has_flag(H.u(ctx), "NO_CBM_INSTALLATION"))) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_services_hub01_promised_cbm_reward_2", function(ctx)
    return ((H.global_var_num("hub01_promised_cbm_reward") == 1) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_cybernetics_info_hub01_promised_cbm_reward_2", function(ctx)
    return ((H.global_var_num("hub01_promised_cbm_reward") == 1) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface_brain_lesion") == 1)) and (not (H.char_has_flag(H.u(ctx), "NO_CBM_INSTALLATION"))))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_cybernetics_info_hub01_promised_cbm_reward", function(ctx)
    return ((H.global_var_num("hub01_promised_cbm_reward") == 1) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "CBM_Interface_brain_lesion") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_installed_hub01_interface_line_hub01_found_u", function(ctx)
    return (H.global_var_num("hub01_found_u_exodii_interface") == 1)
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_installed_hub01_interface_hub01_found_u_exodii", function(ctx)
    return (H.global_var_num("hub01_found_u_exodii_interface") ~= 1)
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_line_robofac_exodii_cbm_knowledge", function(ctx)
    return (H.global_var_num("robofac_exodii_cbm_knowledge") >= 20)
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_robofac_exodii_cbm_knowledge", function(ctx)
    return ((H.global_var_num("robofac_exodii_cbm_knowledge") >= 20) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_ancilla_doctor_u_learned_about_bionic_limbs", "")))) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_robofac_exodii_cbm_knowledge_2", function(ctx)
    return ((H.global_var_num("robofac_exodii_cbm_knowledge") >= 20) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_ancilla_doctor_u_learned_about_bionic_limbs", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_ancilla_doctor_u_asked_about_swapping_limbs", "")))) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_doctor_bionics_robofac_exodii_cbm_knowledge_3", function(ctx)
    return ((H.global_var_num("robofac_exodii_cbm_knowledge") >= 20) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_ancilla_doctor_u_learned_about_bionic_limbs", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_ancilla_doctor_u_asked_about_swapping_limbs", ""))) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)))
end)

ccb.runtime.handler("dlg_cond_ancilla_hq_guard_no_npc_faction_trust", function(ctx)
    return (H.npc_faction_trust(H.npc(ctx)) >= (15))
end)

ccb.runtime.handler("dlg_cond_ancilla_hq_guard_npc_faction_trust", function(ctx)
    return (not (H.char_has_any_trait(H.u(ctx), { "PROF_FED" }) or (H.npc_faction_trust(H.npc(ctx)) >= (15))))
end)

ccb.runtime.handler("dlg_cond_bem_chatting_veterans_tell_story_visited_a_portal_dungeon", function(ctx)
    return (H.global_var_num("visited_a_portal_dungeon") == 1)
end)

ccb.runtime.handler("dlg_cond_bem_chatting_veterans_tell_story_bem_chatting_veterans_tell_3", function(ctx)
    return (H.var_num(H.u(ctx), "mininuke_activated") >= 1)
end)

ccb.runtime.handler("dlg_cond_bem_chatting_veterans_tell_story_bem_chatting_veterans_tell", function(ctx)
    return (H.char_proficiency(H.u(ctx), "prof_wp_basic_bug", "percent") >= 50)
end)

ccb.runtime.handler("dlg_cond_bem_chatting_veterans_tell_story_bem_chatting_veterans_tell_2", function(ctx)
    return (H.var_num(H.u(ctx), "string_dimension_visits") >= 1)
end)

ccb.runtime.handler("dlg_cond_bem_chatting_veterans_tell_story_string_dimension", function(ctx)
    return (H.var_num(H.u(ctx), "string_dimension_ziggurat_exit") >= 1)
end)

ccb.runtime.handler("dlg_cond_bem_exodii_hunter_1_line_ancilla_autodoc_placed", function(ctx)
    return (H.global_var_num("ancilla_autodoc_placed") == 1)
end)

ccb.runtime.handler("dlg_cond_bem_exodii_hunter_1_ancilla_autodoc_placed", function(ctx)
    return (H.global_var_num("ancilla_autodoc_placed") ~= 1)
end)

ccb.runtime.handler("dlg_cond_bem_template_seller_1", function(ctx)
    return (not (H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "dialog_negotiated") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_waiting_on_pat", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_gave_gear", "")))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_started_earpiece", "")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_waiting_on_pat", ""))) and (H.time_since(H.global_var_num_opt("robofac_timer_waiting_on_pat"), 1) >= 172800) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_bio_radio", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "Hub01_CBM_Interface") == 1) and H.char_has_items(H.u(ctx), "integrated_ar", 1, 0) and H.char_has_bionic(H.u(ctx), "bio_radio") and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_gave_gear", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_said_use_the_earpiece", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_knows_u_cyborg", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_knows_u_hub01_cyborg", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_gave_transponder_CBM", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_waiting_on_pat_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_started_earpiece", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_finished_earpiece", "")))) and (H.time_since(H.global_var_num_opt("robofac_timer_waiting_on_pat"), 1) >= 86400) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_pat_recon", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_partners", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_mws_4", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_talked_about_recon", ""))) and (H.time_since(H.global_var_num_opt("robofac_timer_pat_recon"), 1) < 259200))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_pat_recon_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_partners", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_mws_4", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_talked_about_recon", ""))) and (H.time_since(H.global_var_num_opt("robofac_timer_pat_recon"), 1) >= 259200))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_pat_lost_signal_highlands_robofac_pat", function(ctx)
    return ((H.global_var_num("robofac_pat_lost_signal_highlands") == 1) or (H.global_var_num("robofac_pat_lost_signal_string_dimension") == 1) or (H.global_var_num("robofac_pat_lost_signal_radiosphere") == 1) or (H.global_var_num("robofac_pat_lost_signal_spider_dimension") == 1) or (H.global_var_num("robofac_pat_lost_signal_cabin_reverb") == 1) or (H.global_var_num("robofac_pat_lost_signal_labyrinth") == 1) or (H.global_var_num("robofac_pat_lost_signal_portal_storm_dungeon") == 1))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_highlands", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_highlands") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_portal", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_portal_storm_dungeon") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_spider", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_spider_dimension") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_cabin", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_cabin_reverb") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_radiosphere") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_labyrinth", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_labyrinth") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_string", function(ctx)
    return (H.global_var_num("robofac_pat_lost_signal_string_dimension") == 1)
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_gave_gear", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_started_earpiece", "")))) and (not (H.time_since(H.global_var_num_opt("robofac_timer_waiting_on_pat"), 1) >= 1209600)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_talked_about_gear_improvement", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_4", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_gave_gear", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_started_earpiece", "")))) and (H.time_since(H.global_var_num_opt("robofac_timer_waiting_on_pat"), 1) >= 1209600) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_talked_about_gear_improvement", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_3", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_remaking_glasses", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and (H.time_since(H.global_var_num_opt("robofac_timer_waiting_on_pat"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_remaking_earpiece", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and (H.time_since(H.global_var_num_opt("robofac_timer_waiting_on_pat"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_radio", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_radio"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_fingerhack", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_fingerhack"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_tattoo_led", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_tattoo_led"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_lockpick", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_lockpick"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_shotgun", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_shotgun"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_alarm", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_alarm"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_claws", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_claws"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_uncanny_dodge", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_uncanny_dodge"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_emp_armgun", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_emp_armgun"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_lighter", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_lighter"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_ankles", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_ankles"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_taser", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_taser"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_meteorologist", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_meteorologist"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_cloak", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_cloak"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_chain_lightning", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_chain_lightning"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_razors", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_razors"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_armor_eyes", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_armor_eyes"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_face_mask", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_face_mask"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_probability_travel", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_probability_travel"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_blade", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_blade"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_cable", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_cable"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_laser", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_laser"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_syringe", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_syringe"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_multimeter", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_multimeter"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_night", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_night"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_electrokit", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_electrokit"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_surgical_razor", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_surgical_razor"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_tools", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "")))) and H.char_has_bionic(H.u(ctx), "bio_tools"))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_advice_robofac_pat_exodii_warehouse_robofac", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_EXODII_WAREHOUSE") and (H.time_since(H.global_var_num_opt("robofac_timer_pat_warehouse"), 1) < 604800))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_advice_robofac_pat_exodii_warehouse_robofac_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_EXODII_WAREHOUSE") and (H.time_since(H.global_var_num_opt("robofac_timer_pat_warehouse"), 1) >= 604800))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_5", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 1) and (H.global_var_num("HEW_vitrified_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_1"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_vitrified", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_lixa", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 2) and (H.global_var_num("HEW_lixa_data_sold") < 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_lixa", "")))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_INTERCOM_LIXA_SM_1"))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_2"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_intercom_completed_robofac_intercom_lixa_sm_1", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_4", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 3) and (H.global_var_num("HEW_temple_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_3"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_strange_temple", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 4) and (H.global_var_num("HEW_amigara_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_4"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_amigara", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_2", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 5) and (H.global_var_num("HEW_exodii_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_5"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_exodii", "")))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_6", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 6) and (H.global_var_num("HEW_physics_lab_data_sold") < 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_physics_lab", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_3", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 7) and (H.global_var_num("HEW_monster_corpse_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_7"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_monster_corpse", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_8", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 8) and (H.global_var_num("HEW_barricaded_church_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_8"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_rural_church", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_7", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 9) and (H.global_var_num("HEW_morgantown_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_9"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_morgantown", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_9", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 10) and (H.global_var_num("HEW_cabin_reverb_data_sold") < 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_10"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_cabin_reverb", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_robofac", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 11) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_11"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_radio_tower_reverberation_mp3", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_robofac_3", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 12) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_12"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_spiral_mine", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_robofac_2", function(ctx)
    return ((H.global_var_num("robofac_pat_recon_random_loc") == 13) and (not (H.char_has_mission(H.u(ctx), "MISSION_ROBOFAC_PAT_RECON_13"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_scarlet_storm", "")))) and (H.global_var_num("player_saw_scarlet_storm") ~= 1))
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_small_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "balthazar_small_rewards", (H.var_num(H.u(ctx), "balthazar_small_rewards")) + (1))
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_small_on_enter_2", function(ctx)
    H.receive_group(H.u(ctx), "nested_m4_carbine", 1)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "ground_solar_panel", amount = 12 } })
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_medium_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "balthazar_medium_rewards", (H.var_num(H.u(ctx), "balthazar_medium_rewards")) + (1))
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_medium_on_enter_2", function(ctx)
    H.receive_group(H.u(ctx), "guns_rifle_milspec", 2)
    H.receive_item(H.u(ctx), "stanag30", 2, nil)
    H.receive_group(H.u(ctx), "MRE", 5)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "ground_solar_panel", amount = 12 } })
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_big_on_enter_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "balthazar_big_rewards", (H.var_num(H.u(ctx), "balthazar_big_rewards")) + (1))
end)

ccb.runtime.handler("dlg_act_balthazar_solar_panel_reward_big_on_enter", function(ctx)
    H.receive_group(H.u(ctx), "guns_rifle_milspec", 2)
    H.receive_item(H.u(ctx), "stanag30", 2, nil)
    H.receive_group(H.u(ctx), "MRE", 5)
    H.receive_item(H.u(ctx), "bot_grenade_hack", 1, nil)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "ground_solar_panel", amount = 12 } })
end)

ccb.runtime.handler("dlg_act_balthazar_meet_reward_negotiate_weak_1_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "negotiated_balthazar_solar", 1)
end)

ccb.runtime.handler("dlg_act_balthazar_meet_reward_negotiate_weak_2_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "negotiated_balthazar_solar", 2)
end)

ccb.runtime.handler("dlg_act_balthazar_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "knowns_control_center_balthazar", 1)
end)

ccb.runtime.handler("dlg_act_balthazar_meet_reward_negotiate_weak_caught_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "negotiated_balthazar_solar", 3)
end)

ccb.runtime.handler("dlg_act_shared_2", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 7200)
end)

ccb.runtime.handler("dlg_act_robofac_merc_1_gold_mission_query_robofac_merc_1_gold_mission", function(ctx)
    H.consume_item(H.u(ctx), "gold_small", 200, 0)
    H.receive_item(H.u(ctx), "RobofacCoin", 8, nil)
    local _n155 = H.npc(ctx)
    if _n155 then services.npcs.modify_opinion(_n155, { trust = 1 }) end
    local _n156 = H.npc(ctx)
    if _n156 then services.npcs.modify_opinion(_n156, { value = 1 }) end
end)

ccb.runtime.handler("dlg_act_robofac_merc_monster_corpse_1_equipment_robofac_merc_monster", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
    H.receive_item(H.u(ctx), "military_papr_mask", 1, nil)
    H.receive_item(H.u(ctx), "basic_papr_belt_off", 1, nil)
    H.receive_item(H.u(ctx), "robofac_head_rig", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm_2", function(ctx)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "broken_exodii_worker", amount = 1 } })
    H.receive_item(H.u(ctx), "RobofacCoin", 1, nil)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm_4", function(ctx)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "broken_exodii_quad", amount = 1 } })
    H.receive_item(H.u(ctx), "RobofacCoin", 2, nil)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm_3", function(ctx)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "broken_exodii_turret", amount = 1 } })
    H.receive_item(H.u(ctx), "RobofacCoin", 2, nil)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_robofac_scientist_garage_sell_exodii_robofac_exodii_cbm", function(ctx)
    H.consume_item_sum(H.u(ctx), H.npc(ctx), { { item = "broken_exodii_sniper_drone", amount = 1 } })
    H.receive_item(H.u(ctx), "RobofacCoin", 4, nil)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_success", function(ctx)
    H.receive_item(H.u(ctx), "water_clean", 2, "glass")
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_failure_water_clean_glass", function(ctx)
    local _n157, _u158 = H.npc(ctx), H.u(ctx)
    if _n157 and _u158 then
        local _pay159 = services.trade.pay(_n157, _u158, 200)
        if _pay159.ok and _pay159.value == true then
            H.receive_item(_u158, "water_clean", 2, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_beer_glass", function(ctx)
    local _n160, _u161 = H.npc(ctx), H.u(ctx)
    if _n160 and _u161 then
        local _pay162 = services.trade.pay(_n160, _u161, 300)
        if _pay162.ok and _pay162.value == true then
            H.receive_item(_u161, "beer", 2, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_wine_cabernet_wine_glass", function(ctx)
    local _n163, _u164 = H.npc(ctx), H.u(ctx)
    if _n163 and _u164 then
        local _pay165 = services.trade.pay(_n163, _u164, 300)
        if _pay165.ok and _pay165.value == true then
            H.receive_item(_u164, "wine_cabernet", 1, "wine_glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_rum_glass", function(ctx)
    local _n166, _u167 = H.npc(ctx), H.u(ctx)
    if _n166 and _u167 then
        local _pay168 = services.trade.pay(_n166, _u167, 300)
        if _pay168.ok and _pay168.value == true then
            H.receive_item(_u167, "rum", 1, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_barkeep_tap_whiskey_glass", function(ctx)
    local _n169, _u170 = H.npc(ctx), H.u(ctx)
    if _n169 and _u170 then
        local _pay171 = services.trade.pay(_n169, _u170, 300)
        if _pay171.ok and _pay171.value == true then
            H.receive_item(_u170, "whiskey", 1, "glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ancilla_bem_human_sample_reward_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "counter_BEM_BEM_human_sample_reward_owed", (H.var_num(H.u(ctx), "counter_BEM_BEM_human_sample_reward_owed")) - 1)
end)

ccb.runtime.handler("dlg_act_bem_human_sample_finish_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "RobofacCoin", 2, nil)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_hub01_found_u_exodii_interface_robofac_exodii", function(ctx)
    if (H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1) then
        H.lose_trait(H.u(ctx), "CBM_Interface")
        H.lose_trait(H.u(ctx), "NL_CBM_Interface")
        H.add_trait(H.u(ctx), "CBM_Interface_brain_lesion")
        H.set_var("global", nil, ctx, "hub01_found_u_exodii_interface", 1)
        H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
    end
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_cybernetics_info_bio_power_storage_bio_batteries", function(ctx)
    H.add_bionic(H.u(ctx), "bio_power_storage")
    H.add_bionic(H.u(ctx), "bio_batteries")
    H.add_bionic(H.u(ctx), "bio_radio")
    H.consume_item(H.u(ctx), "RobofacCoin", 20, 0)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_a_bio_power_storage_bio", function(ctx)
    H.add_bionic(H.u(ctx), "bio_power_storage")
    H.add_bionic(H.u(ctx), "bio_batteries")
    H.add_bionic(H.u(ctx), "bio_radio")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_b_hub01_found_u_exodii", function(ctx)
    H.set_var("global", nil, ctx, "hub01_found_u_exodii_interface", 1)
    H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_b_ancilla_doctor", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 7200)
    H.lose_trait(H.u(ctx), "CBM_Interface")
    H.lose_trait(H.u(ctx), "NL_CBM_Interface")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_install_interface_reward_b_bio_power_storage_bio", function(ctx)
    H.add_bionic(H.u(ctx), "bio_power_storage")
    H.add_bionic(H.u(ctx), "bio_batteries")
    H.add_bionic(H.u(ctx), "bio_radio")
    H.receive_item(H.u(ctx), "RobofacCoin", 10, nil)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_swap_interface_again_ancilla_doctor_swapped_2", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 7200)
    H.lose_trait(H.u(ctx), "CBM_Interface")
    H.lose_trait(H.u(ctx), "CBM_Interface_brain_lesion")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_swap_interface_again_ancilla_doctor_swapped", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_bio_robofac", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 21600)
    H.lose_bionic(H.u(ctx), "bio_robofac_xmarm")
    H.lose_bionic(H.u(ctx), "bio_armor_arms")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_3", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 20, 0)
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_2", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 21600)
    H.lose_trait(H.u(ctx), "BIONIC_ARM_BASIC_LEFT")
    H.lose_trait(H.u(ctx), "BIONIC_ARM_BASIC_RIGHT")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2_bio_robofac_2", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 21600)
    H.lose_bionic(H.u(ctx), "bio_robofac_xmleg")
    H.lose_bionic(H.u(ctx), "bio_armor_legs")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_bionics_bionic_limb_replacement_2", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 21600)
    H.lose_trait(H.u(ctx), "BIONIC_LEG_BASIC_LEFT")
    H.lose_trait(H.u(ctx), "BIONIC_LEG_BASIC_RIGHT")
end)

ccb.runtime.handler("dlg_act_ancilla_doctor_botched_exodii_surgery_3_achievement_achievement", function(ctx)
    local _ach172 = H.safe_id("achievement", "achievement_exodii_hub_autodoc_death")
    if _ach172 then services.achievements.complete(_ach172) end
end)

ccb.runtime.handler("dlg_act_bem_keycard_seller_1", function(ctx)
    H.receive_item(H.u(ctx), "id_science", 2, nil)
    H.receive_item(H.u(ctx), "id_military", 2, nil)
end)

ccb.runtime.handler("dlg_act_bem_template_seller", function(ctx)
    H.receive_item(H.u(ctx), "standard_template_construct", 1, nil)
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_exodii_1_nc_robofac_scientist", function(ctx)
    H.receive_item(H.u(ctx), "exodii_chop_shop_head", 1, nil)
    H.consume_item(H.npc(ctx), "exodii_chop_shop_head", 1, 0)
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_exodii_1", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n173 = H.npc(ctx)
    if _n173 then services.npcs.add_faction_rep(_n173, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_exodii_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n174 = H.npc(ctx)
    if _n174 then services.npcs.add_faction_rep(_n174, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_kill_orders_1", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n175 = H.npc(ctx)
    if _n175 then services.npcs.add_faction_rep(_n175, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_kill_orders_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n176 = H.npc(ctx)
    if _n176 then services.npcs.add_faction_rep(_n176, -100) end
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_smokes_yes", function(ctx)
    H.consume_item(H.u(ctx), "cig", 2, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_mission_friend_1_complete", function(ctx)
    H.consume_item(H.u(ctx), "eink_tablet_pc", 2, 0)
    H.consume_item(H.u(ctx), "ar_glasses_advanced", 1, 0)
    H.consume_item(H.u(ctx), "two_way_radio", 2, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_mission_friend_1_mvas_hvah_2", function(ctx)
    H.consume_item(H.u(ctx), "eink_tablet_pc", 1, 0)
    H.consume_item(H.u(ctx), "military_vis_aug_system", 1, 0)
    H.consume_item(H.u(ctx), "two_way_radio", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_timer_waiting_on_pat", function(ctx)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_mission_friend_1_mvas_hvah", function(ctx)
    H.consume_item(H.u(ctx), "eink_tablet_pc", 1, 0)
    H.consume_item(H.u(ctx), "robofac_head_rig_ar", 1, 0)
    H.consume_item(H.u(ctx), "two_way_radio", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_timer_waiting_on_pat_2", function(ctx)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
    H.receive_item(H.u(ctx), "ar_glasses_advanced_pat", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_give_earpiece", function(ctx)
    if "military_vis_aug_system" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_is_holding", "")) then
        H.receive_item(H.u(ctx), "military_vis_aug_system", 1, nil)
        H.receive_item(H.u(ctx), "pat_earpiece", 1, nil)
        H.set_var("actor", H.u(ctx), ctx, "robofac_pat_gave_gear", "yes")
    else
        H.receive_item(H.u(ctx), "robofac_head_rig_ar", 1, nil)
        H.receive_item(H.u(ctx), "pat_earpiece", 1, nil)
        H.set_var("actor", H.u(ctx), ctx, "robofac_pat_gave_gear", "yes")
    end
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_pat_recon_random_loc_robofac_timer_pat", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_recon_random_loc", services.random.native_int(0, H.round_half_away(13)))
    H.set_var("global", nil, ctx, "robofac_timer_pat_recon", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_3", function(ctx)
    H.consume_item(H.u(ctx), "eink_tablet_pc", 2, 0)
    H.consume_item(H.u(ctx), "ar_glasses_advanced", 1, 0)
    H.consume_item(H.u(ctx), "two_way_radio", 2, 0)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat", function(ctx)
    H.consume_item(H.u(ctx), "RobofacCoin", 10, 0)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_2", function(ctx)
    H.receive_item(H.u(ctx), "ar_glasses_advanced_pat", 1, nil)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_remake_earpiece_done", function(ctx)
    H.receive_item(H.u(ctx), "pat_earpiece", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_tell_u_cyborg_hub01_ar_infolink_yes_bio_radio", function(ctx)
    H.lose_bionic(H.u(ctx), "bio_radio")
    H.add_bionic(H.u(ctx), "bio_radio_pat")
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_make_earpiece_mvas_robofac_timer_waiting_on_pat", function(ctx)
    H.consume_item(H.u(ctx), "military_vis_aug_system", 1, 0)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_make_earpiece_hvah_robofac_timer_waiting_on_pat", function(ctx)
    H.consume_item(H.u(ctx), "robofac_head_rig_ar", 1, 0)
    H.set_var("global", nil, ctx, "robofac_timer_waiting_on_pat", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_lens_on_enter", function(ctx)
    H.consume_item(H.u(ctx), "robofac_lens_helmet", 1, 0)
    H.receive_item(H.u(ctx), "robofac_lens_helmet_pat", 1, nil)
end)

ccb.runtime.handler("dlg_act_pat_recon_directions_intro_robofac_timer_pat_recon", function(ctx)
    H.set_var("global", nil, ctx, "robofac_timer_pat_recon", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_string_dimension_robofac_pat", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_string_dimension", 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_labyrinth_robofac_pat_lost", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_labyrinth", 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_radiosphere_robofac_pat_lost", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_radiosphere", 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_cabin_reverb_robofac_pat_lost", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_cabin_reverb", 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_spider_dimension_robofac_pat", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_spider_dimension", 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_portal_storm_dungeon_robofac", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_portal_storm_dungeon", 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_poi_lost_signal_highlands_robofac_pat_lost", function(ctx)
    H.set_var("global", nil, ctx, "robofac_pat_lost_signal_highlands", 0)
end)

ccb.runtime.handler("dlg_act_pat_advice_mission_robofac_intercom_robot_sm_1_robofac_merc_pat", function(ctx)
    H.receive_item(H.u(ctx), "manual_electronics", 1, nil)
    H.receive_item(H.u(ctx), "mag_electronics", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_advice_mission_old_guard_rep_1", function(ctx)
    H.receive_item(H.u(ctx), "grenade", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_advice_exodii_mission_warehouse_robofac_timer", function(ctx)
    H.set_var("global", nil, ctx, "robofac_timer_pat_warehouse", services.turn())
end)

ccb.runtime.handler("dlg_act_bem_anchor_seller_2_on_enter_timer_bem_anchor_seller_gone", function(ctx)
    do local _t = math.max(1, H.rand_int(0, 0)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BEM_ANCHOR_SELLER_GONE", nil) end end
end)

ccb.runtime.handler("dlg_act_bem_anchor_seller_2", function(ctx)
    H.eoc_spawn_item(H.u(ctx), "dimensional_anchor", 1, false, false, nil)
end)

ccb.runtime.handler("dlg_act_bem_chatting_veterans_drinking_on_enter_timer_bem_bem_chatting", function(ctx)
    do local _t = math.max(1, H.rand_int(0, 0)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BEM_BEM_CHATTING_VETERANS_DRUNK_TP", nil) end end
end)

ccb.runtime.handler("dlg_act_bem_chatting_veterans_drinking_timer_bem_bem_chatting_veterans", function(ctx)
    do local _t = math.max(1, H.rand_int(0, 0)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BEM_BEM_CHATTING_VETERANS_DRUNK_MESSAGE", nil) end end
end)

ccb.runtime.handler("dlg_act_bem_human_sample_buy_timer", function(ctx)
    do local _t = math.max(1, H.rand_int(172800, 172800)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BEM_HUMAN_SAMPLE_BUY", nil) end end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_timer_robofac_chop_shop_hates_you", function(ctx)
    do local _t = math.max(1, H.rand_int(60, 120)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ROBOFAC_CHOP_SHOP_HATES_YOU", nil) end end
    H.set_var("global", nil, ctx, "robofac_chop_shop_mercs_spotted", 1)
    if (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1) and (not (H.global_var_num("robofac_chop_shop_scientist_1_kill_orders") == 1)) then
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        H.run_eoc("EOC_ROBOFAC_LOCK_INTERCOM", ctx, nil, nil, nil)
    end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_robofac_chop_shop_scientist_1_is_dead", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n96 = H.npc(ctx)
    if _n96 then services.npcs.add_faction_rep(_n96, -100) end
    if (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1) and (not (H.global_var_num("robofac_chop_shop_scientist_1_kill_orders") == 1)) then
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        H.run_eoc("EOC_ROBOFAC_LOCK_INTERCOM", ctx, nil, nil, nil)
    end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_5", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n97 = H.npc(ctx)
    if _n97 then services.npcs.add_faction_rep(_n97, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n98 = H.npc(ctx)
    if _n98 then services.npcs.add_faction_rep(_n98, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_6", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n99 = H.npc(ctx)
    if _n99 then services.npcs.add_faction_rep(_n99, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_4", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n100 = H.npc(ctx)
    if _n100 then services.npcs.add_faction_rep(_n100, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n101 = H.npc(ctx)
    if _n101 then services.npcs.add_faction_rep(_n101, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_success_timer_robofac_chop_shop", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Fuck this, this hellhole isn't worth it.  Let's get out of here.\"  The group unceremoniously packs up and leaves.")))
    do local _t = math.max(1, 5); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ROBOFAC_CHOP_SHOP_CLEAN_UP_MERCS", nil) end end
    do local _g = H.safe_id('activity', "ACT_GENERIC_EOC"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 10))) end end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_failure_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n102 = H.npc(ctx)
    if _n102 then services.npcs.add_faction_rep(_n102, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_failure", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n103 = H.npc(ctx)
    if _n103 then services.npcs.add_faction_rep(_n103, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_3", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n104 = H.npc(ctx)
    if _n104 then services.npcs.add_faction_rep(_n104, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_timer_robofac_chop_shop_reported", function(ctx)
    do local _t = math.max(1, H.rand_int(120, 240)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ROBOFAC_CHOP_SHOP_REPORTED_YOU_TO_HUB", nil) end end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_timer_robofac_chop_shop", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    do local _t = math.max(1, H.rand_int(120, 240)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ROBOFAC_CHOP_SHOP_SCIENTIST_1_REPORTED_YOU_TO_HUB", nil) end end
    local _n105 = H.npc(ctx)
    if _n105 then services.npcs.add_faction_rep(_n105, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_timer_robofac_chop_shop_hates_you", function(ctx)
    do local _t = math.max(1, H.rand_int(60, 120)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ROBOFAC_CHOP_SHOP_HATES_YOU", nil) end end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_questions_timer_robofac_chop", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    do local _t = math.max(1, H.rand_int(120, 240)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ROBOFAC_CHOP_SHOP_SCIENTIST_1_REPORTED_YOU_TO_HUB", nil) end end
    local _n106 = H.npc(ctx)
    if _n106 then services.npcs.add_faction_rep(_n106, -100) end
end)
