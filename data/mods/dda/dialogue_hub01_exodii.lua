-- DDA dialogue_hub01_exodii
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_shared_joined", function(ctx)
    return H.follower_present(H.npc(ctx), "NC_STARTINGNPC_LIAM")
end)

ccb.runtime.handler("dlg_cond_directions_exodii_false_joined", function(ctx)
    return H.follower_present(H.npc(ctx), "NC_SCAVENGER_MERC")
end)

ccb.runtime.handler("dlg_cond_directions_exodii_false_no_2", function(ctx)
    return H.follower_present(H.npc(ctx), "NC_BEGGAR_5")
end)

ccb.runtime.handler("dlg_cond_directions_exodii_false_no", function(ctx)
    return H.follower_present(H.npc(ctx), "NC_ISHERWOOD_CHRIS")
end)

ccb.runtime.handler("dlg_cond_luliya_luliya_music", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_name_u_luliya_name", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_meeting_luliya_music_timer"), 1) >= 259200))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_line", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 28)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_no_talked_to_hub", function(ctx)
    return (H.global_var_num("talked_to_hub") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_no_exodii_knows_hub01", function(ctx)
    return (H.global_var_num("exodii_knows_hub01") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_hub01_stole_warehouse_hub01", function(ctx)
    return ((H.global_var_num("hub01_stole_warehouse") ~= 1) and (H.global_var_num("hub01_bought_exodii_warehouse") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_hub01_stole_warehouse", function(ctx)
    return (H.global_var_num("hub01_stole_warehouse") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_hub01_bought_exodii", function(ctx)
    return (H.global_var_num("hub01_bought_exodii_warehouse") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_line_exodii_merchant", function(ctx)
    return (H.var_num(H.u(ctx), "rebooted_locator") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_exodii_merchant_mission_2", function(ctx)
    return (H.var_num(H.u(ctx), "rebooted_locator") ~= 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_pay_faction_trust_2", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (H.faction_trust("exodii") < 20))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_pay_faction_trust", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (H.faction_trust("exodii") >= 20))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodii_knows_u_double_crossed", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (H.global_var_num("exodii_knows_u_double_crossed") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodii_knows_u_double_crossed_2", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (H.global_var_num("exodii_knows_u_double_crossed") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_3", function(ctx)
    return (H.char_skill(H.u(ctx), "social") < 3)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4", function(ctx)
    return ((H.char_skill(H.u(ctx), "social") > 2) and (H.char_skill(H.u(ctx), "social") < 5))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_5", function(ctx)
    return ((H.char_skill(H.u(ctx), "social") > 4) and (H.char_skill(H.u(ctx), "social") < 7))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_2", function(ctx)
    return ((H.char_skill(H.u(ctx), "social") > 6) and (H.char_skill(H.u(ctx), "social") < 9))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_4", function(ctx)
    return (H.char_skill(H.u(ctx), "social") > 8)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_donetrade_on_enter_npc_faction_trust", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "sold") >= 20) and (not (H.npc_faction_trust(H.npc(ctx)) >= (21))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talkjob_exodii_fm_annoyed_exodii_fm", function(ctx)
    return ((not (H.global_var_num("exodii_FM_annoyed") >= 3)) and (H.global_var_num("exodii_FM_negotiation_success") == 1) and H.char_has_mission(H.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talkjob_exodii_fm_annoyed_exodii_fm_2", function(ctx)
    return ((H.global_var_num("exodii_FM_annoyed") >= 3) and (H.global_var_num("exodii_FM_negotiation_success") == 1) and H.char_has_mission(H.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talkjob_exodii_fm_negotiation_failed", function(ctx)
    return ((H.global_var_num("exodii_FM_negotiation_failed") == 1) and H.char_has_mission(H.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_experiment_prototype_cyborg_rescue_exodii", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") >= (30000))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_experiment_exodii_merchant_talk", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") >= (20000))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_experiment_prototype_cyborg_rescue_exodii_2", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") >= (9500))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_experiment_broken_cyborg_rescue_exodii", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") >= (2500))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_exodii_knows_hub01", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "EXODII_MISSION_CONTACT_HUB"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_u_scouted_bunker", "")))) and (H.global_var_num("exodii_knows_hub01") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_warehouse_was_found_exodii_knows_hub01", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "EXODII_MISSION_WAREHOUSE"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_u_found_warehouse", "")))) and (H.global_var_num("warehouse_was_found") ~= 1) and (H.global_var_num("exodii_knows_hub01") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_warehouse_was_found_exodii_knows_hub01_2", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "EXODII_MISSION_CHOP_SHOP"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_exodii_mission_chop_shop", "")))) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (H.global_var_num("warehouse_was_found") == 1) and (H.global_var_num("exodii_knows_hub01") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_warehouse_was_found_exodii_knows_u_double", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_exodii_mission_meet_free_merchants", "")))) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (H.global_var_num("warehouse_was_found") == 1) and (H.global_var_num("exodii_knows_u_double_crossed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 14) and (H.global_var_num("FM_exodii_caravan_placed") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_line", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "sold") >= 100)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_npc_faction_trust", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "sold") >= 100) or (H.npc_faction_trust(H.npc(ctx)) >= (5)))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_npc_faction_trust_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "sold") < 100) and (not (H.npc_faction_trust(H.npc(ctx)) >= (5))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_exodii_merchant_exodizeme1", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "decisions_blobpsychosis_u_declined_exodization", "")))) or (H.time_since(H.var_num_opt(H.u(ctx), "timer_blobpsychosis_u_declined_exodization"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_exodii_merchant_exodizeme1_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "decisions_blobpsychosis_u_declined_exodization", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_blobpsychosis_u_declined_exodization"), 1) < 172800))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points_3", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_exodii_wrist_computer", "")))) and (H.global_var_num("labyrinth_access_points") > 0) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_labyrinth", ""))) and ((not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_exodii_labyrinth_cooldown") and 1 or 0)))) or (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_exodii_wrist_computer", ""))) and (H.char_has_item(H.u(ctx), "exodii_wrist_computer") or H.char_has_item(H.u(ctx), "exodii_wrist_computer_on")) and (H.global_var_num("labyrinth_access_points") > 0) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_labyrinth", ""))) and ((not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_exodii_labyrinth_cooldown") and 1 or 0)))) or (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points_4", function(ctx)
    return (((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_exodii_wrist_computer", "")))) or ((not (H.char_has_item(H.u(ctx), "exodii_wrist_computer"))) and (not (H.char_has_item(H.u(ctx), "exodii_wrist_computer_on"))))) and (H.global_var_num("labyrinth_access_points") == 0) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_labyrinth", ""))) and ((not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_exodii_labyrinth_cooldown") and 1 or 0)))) or (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_labyrinth_access_points", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_exodii_wrist_computer", ""))) and (H.char_has_item(H.u(ctx), "exodii_wrist_computer") or H.char_has_item(H.u(ctx), "exodii_wrist_computer_on")) and (H.global_var_num("labyrinth_access_points") == 0) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_labyrinth", ""))) and ((not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_exodii_labyrinth_cooldown") and 1 or 0)))) or (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) >= 432000)))
end)

ccb.runtime.handler("dlg_cond_comp_ls_entrance_controls_comp_ls_entrance_controls2_wait", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_labyrinth", ""))) and H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_exodii_labyrinth_cooldown") and 1 or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_labyrinth_cooldown"), 1) < 432000))
end)

ccb.runtime.handler("dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door2", function(ctx)
    return (H.var_num(H.npc(ctx), "LS_door_requests") < 1)
end)

ccb.runtime.handler("dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door3", function(ctx)
    return (H.var_num(H.npc(ctx), "LS_door_requests") == 1)
end)

ccb.runtime.handler("dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door4", function(ctx)
    return (H.var_num(H.npc(ctx), "LS_door_requests") == 2)
end)

ccb.runtime.handler("dlg_cond_comp_ls_passcode_door_comp_ls_passcode_door5", function(ctx)
    return (H.var_num(H.npc(ctx), "LS_door_requests") == 3)
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_7", function(ctx)
    return ((H.var_num(H.npc(ctx), "LS_bridge_requests") < 1) and (H.char_has_trait(H.u(ctx), "LS_Passcode_0") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_2", function(ctx)
    return ((H.var_num(H.npc(ctx), "LS_bridge_requests") < 1) and (H.char_has_trait(H.u(ctx), "LS_Passcode_1") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_5", function(ctx)
    return ((H.var_num(H.npc(ctx), "LS_bridge_requests") < 1) and (H.char_has_trait(H.u(ctx), "LS_Passcode_2") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control", function(ctx)
    return ((H.var_num(H.npc(ctx), "LS_bridge_requests") < 1) and (H.char_has_trait(H.u(ctx), "LS_Passcode_3") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_6", function(ctx)
    return (H.var_num(H.npc(ctx), "LS_bridge_requests") < 1)
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_4", function(ctx)
    return (H.var_num(H.npc(ctx), "LS_bridge_requests") > 1)
end)

ccb.runtime.handler("dlg_cond_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_3", function(ctx)
    return ((H.char_skill(H.u(ctx), "computer") > 2) and (H.var_num(H.npc(ctx), "LS_bridge_requests") == 2))
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_boiler_placed", function(ctx)
    return (H.global_var_num("nl_boiler_placed") ~= 1)
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_autodoc_obelisk", function(ctx)
    return ((H.global_var_num("nl_autodoc_obelisk_placed") ~= 1) and (H.global_var_num("nl_boiler_placed") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_utility_space", function(ctx)
    return ((H.global_var_num("nl_utility_space_obelisk_placed") ~= 1) and (H.global_var_num("nl_boiler_placed") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_water_cooler", function(ctx)
    return ((H.global_var_num("nl_water_cooler_placed") ~= 1) and (H.global_var_num("nl_boiler_placed") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_missions_list_nl_living_space_1", function(ctx)
    return ((H.global_var_num("nl_living_space_1_obelisk_placed") ~= 1) and (H.global_var_num("nl_boiler_placed") == 1) and (H.global_var_num("nl_water_cooler_placed") == 1))
end)

ccb.runtime.handler("dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped_2", function(ctx)
    return (not (H.global_var_num("string_dimension_flipped_switched") >= 1))
end)

ccb.runtime.handler("dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped_4", function(ctx)
    return (H.global_var_num("string_dimension_flipped_switched") == 1)
end)

ccb.runtime.handler("dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped", function(ctx)
    return (H.global_var_num("string_dimension_flipped_switched") == 2)
end)

ccb.runtime.handler("dlg_cond_comp_sd_exodii_distress_beacon_string_dimension_flipped_3", function(ctx)
    return (H.global_var_num("string_dimension_flipped_switched") == 3)
end)

ccb.runtime.handler("dlg_act_shared_exodii_mission_wh_chance", function(ctx)
    H.set_var("global", nil, ctx, "exodii_mission_wh_chance", (H.global_var_num("exodii_mission_wh_chance")) - (1))
    H.set_var("global", nil, ctx, "exodii_mission_wh_chance", math.max(H.global_var_num("exodii_mission_wh_chance"), 1))
end)

ccb.runtime.handler("dlg_act_directions_exodii_false_on_enter_mission_mission_exodii_wh_bad", function(ctx)
    local switch_val = services.random.native_float(1, 3)
    if switch_val == 1 then
        local _n42, _u43 = H.npc(ctx), H.u(ctx)
        local _mg44 = H.safe_id("mission", "mission_exodii_wh_bad_directions1")
        if _n42 and _u43 and _mg44 then services.npcs.missions.assign(_n42, _u43, _mg44) end
    elseif switch_val == 2 then
        local _n45, _u46 = H.npc(ctx), H.u(ctx)
        local _mg47 = H.safe_id("mission", "mission_exodii_wh_bad_directions2")
        if _n45 and _u46 and _mg47 then services.npcs.missions.assign(_n45, _u46, _mg47) end
    elseif switch_val == 3 then
        local _n48, _u49 = H.npc(ctx), H.u(ctx)
        local _mg50 = H.safe_id("mission", "mission_exodii_wh_bad_directions3")
        if _n48 and _u49 and _mg50 then services.npcs.missions.assign(_n48, _u49, _mg50) end
    end
end)

ccb.runtime.handler("dlg_act_luliya_button_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_meeting_luliya_music_timer", services.turn())
    H.lose_trait(H.npc(ctx), "NPC_STASIS")
end)

ccb.runtime.handler("dlg_act_luliya_music2_on_enter", function(ctx)
    H.add_morale(H.u(ctx), "morale_music", 5, 10, nil, nil)
    local _s51 = H.char_snap(H.u(ctx))
    if _s51 and _s51.creature then services.sound.emit(_s51.creature.position, 10, "music", ctx:expand_text(services.translate("music")), false) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodii_knows_hub01", function(ctx)
    H.set_var("global", nil, ctx, "exodii_knows_hub01", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_1_complete", function(ctx)
    local _n52, _u53 = H.npc(ctx), H.u(ctx)
    if _n52 and _u53 then services.trade.pay(_n52, _u53, -50000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_intro1_know_jaryi", function(ctx)
    H.set_var("global", nil, ctx, "know_jaryi", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_complete_double_crossed_truth_exodii", function(ctx)
    H.set_var("global", nil, ctx, "exodii_knows_u_double_crossed", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_bio_purifier", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_purifier")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_bio_blood_anal", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_blood_anal")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_bio_radscrubber", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_radscrubber")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_complete_pay", function(ctx)
    local _n54, _u55 = H.npc(ctx), H.u(ctx)
    if _n54 and _u55 then services.trade.pay(_n54, _u55, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_exodiiframe_no", function(ctx)
    local _n56, _u57 = H.npc(ctx), H.u(ctx)
    if _n56 and _u57 then services.trade.pay(_n56, _u57, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_exodiiframe_yes_furniture_f_autodoc", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "actor", "exodii_autodoc_couch_loc", { terrain = "exodii_base_x2y1z1" }, { special_id = "exodii_base", search_range = 250 }, { kind = "furniture", id = H.safe_id("furniture", "f_autodoc_couch") }, { target_max_radius = 250 })
    local _a59 = H.u(ctx)
    local _pos58 = H.get_tripoint_var("actor", H.u(ctx), ctx, "exodii_autodoc_couch_loc")
    if _a59 and _pos58 then services.relocation.teleport_character(_a59, _pos58, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_exodiiframe_yes", function(ctx)
    local _n60, _u61 = H.npc(ctx), H.u(ctx)
    if _n60 and _u61 then services.trade.pay(_n60, _u61, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_bio_eye_enhancer", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_eye_enhancer")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_bio_str_enhancer", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_str_enhancer")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_bio_int_enhancer", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_int_enhancer")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_complete", function(ctx)
    local _n62, _u63 = H.npc(ctx), H.u(ctx)
    if _n62 and _u63 then services.trade.pay(_n62, _u63, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_exodiiframe_no", function(ctx)
    local _n64, _u65 = H.npc(ctx), H.u(ctx)
    if _n64 and _u65 then services.trade.pay(_n64, _u65, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_exodiiframe_yes_furniture_f_autodoc", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "actor", "exodii_autodoc_couch_loc", { terrain = "exodii_base_x2y1z1" }, { special_id = "exodii_base", search_range = 250 }, { kind = "furniture", id = H.safe_id("furniture", "f_autodoc_couch") }, { target_max_radius = 250 })
    local _a67 = H.u(ctx)
    local _pos66 = H.get_tripoint_var("actor", H.u(ctx), ctx, "exodii_autodoc_couch_loc")
    if _a67 and _pos66 then services.relocation.teleport_character(_a67, _pos66, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_exodiiframe_yes", function(ctx)
    local _n68, _u69 = H.npc(ctx), H.u(ctx)
    if _n68 and _u69 then services.trade.pay(_n68, _u69, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_accepted", function(ctx)
    H.receive_item(H.u(ctx), "exodii_portable_tv", 1, nil)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_complete_furniture_f_autodoc_couch", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "actor", "exodii_autodoc_couch_loc", { terrain = "exodii_base_x2y1z1" }, { special_id = "exodii_base", search_range = 250 }, { kind = "furniture", id = H.safe_id("furniture", "f_autodoc_couch") }, { target_max_radius = 250 })
    local _a71 = H.u(ctx)
    local _pos70 = H.get_tripoint_var("actor", H.u(ctx), ctx, "exodii_autodoc_couch_loc")
    if _a71 and _pos70 then services.relocation.teleport_character(_a71, _pos70, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_complete", function(ctx)
    local _n72, _u73 = H.npc(ctx), H.u(ctx)
    if _n72 and _u73 then services.trade.pay(_n72, _u73, -250000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_complete_partial", function(ctx)
    local _n74, _u75 = H.npc(ctx), H.u(ctx)
    if _n74 and _u75 then services.trade.pay(_n74, _u75, -100000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_bio_teleport", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_teleport")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_bio_time_freeze", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_time_freeze")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_bio_probability_travel", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_probability_travel")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_string_dimension_exodii_mission_complete", function(ctx)
    local _n76, _u77 = H.npc(ctx), H.u(ctx)
    if _n76 and _u77 then services.trade.pay(_n76, _u77, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_string_dimension_exodiiframe_no", function(ctx)
    local _n78, _u79 = H.npc(ctx), H.u(ctx)
    if _n78 and _u79 then services.trade.pay(_n78, _u79, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_string_dimension_exodiiframe_yes", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "actor", "exodii_autodoc_couch_loc", { terrain = "exodii_base_x2y1z1" }, { special_id = "exodii_base", search_range = 250 }, { kind = "furniture", id = H.safe_id("furniture", "f_autodoc_couch") }, { target_max_radius = 250 })
    local _a81 = H.u(ctx)
    local _pos80 = H.get_tripoint_var("actor", H.u(ctx), ctx, "exodii_autodoc_couch_loc")
    if _a81 and _pos80 then services.relocation.teleport_character(_a81, _pos80, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_string_dimension_exodiiframe_yes_2", function(ctx)
    local _n82, _u83 = H.npc(ctx), H.u(ctx)
    if _n82 and _u83 then services.trade.pay(_n82, _u83, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_donetrade_on_enter", function(ctx)
    local _a84 = H.npc(ctx)
    if _a84 then services.npcs.modify_opinion(_a84, { sold = math.floor(-(20)) }) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_talkjob_warehouse_was_found", function(ctx)
    H.set_var("global", nil, ctx, "warehouse_was_found", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_talkjob_exodii_merchant_string_dimension_exodii", function(ctx)
    H.consume_item(H.u(ctx), "exodii_usb_stick_full", 1, 0)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_5", function(ctx)
    H.receive_group(H.u(ctx), "bionics_pulled_out_prototype", 1)
    H.spawn_npc(H.u(ctx), "BEM_prototype_cyborg_with_yonked_bionics", { min_radius = 1, max_radius = 3, outdoor_only = false }, "Rubik leads a person to you.")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_2", function(ctx)
    H.spawn_npc(H.u(ctx), "BEM_prototype_cyborg_with_bionics", { min_radius = 1, max_radius = 3, outdoor_only = false }, "Rubik leads a person to you.")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_3", function(ctx)
    H.spawn_npc(H.u(ctx), "BEM_prototype_cyborg_with_yonked_bionics", { min_radius = 1, max_radius = 3, outdoor_only = false }, "Rubik leads a person to you.")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete", function(ctx)
    H.receive_item(H.u(ctx), "ruined_chunks", 20, nil)
    H.receive_group(H.u(ctx), "bionics_pulled_out_prototype", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_4", function(ctx)
    H.receive_item(H.u(ctx), "corpse_generic_human", 1, nil)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue_exodii_2", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n85, _u86 = H.npc(ctx), H.u(ctx)
    if _n85 and _u86 then services.trade.pay(_n85, _u86, 30000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_exodii_merchant_talk", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_exodii_cybor_rescue_operating", services.turn())
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue_exodii", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n87, _u88 = H.npc(ctx), H.u(ctx)
    if _n87 and _u88 then services.trade.pay(_n87, _u88, 20000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue_exodii_3", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n89, _u90 = H.npc(ctx), H.u(ctx)
    if _n89 and _u90 then services.trade.pay(_n89, _u90, 9500) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n91, _u92 = H.npc(ctx), H.u(ctx)
    if _n91 and _u92 then services.trade.pay(_n91, _u92, -20000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_broken_cyborg_rescue_exodii_merchant", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n93, _u94 = H.npc(ctx), H.u(ctx)
    if _n93 and _u94 then services.trade.pay(_n93, _u94, 20000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_broken_cyborg_rescue_exodii_2", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n95, _u96 = H.npc(ctx), H.u(ctx)
    if _n95 and _u96 then services.trade.pay(_n95, _u96, 2500) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_broken_cyborg_rescue", function(ctx)
    H.consume_item(H.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n97, _u98 = H.npc(ctx), H.u(ctx)
    if _n97 and _u98 then services.trade.pay(_n97, _u98, -15000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_talk_intro5_exodii_merchant_talk_intro6", function(ctx)
    H.receive_item(H.u(ctx), "rubik_farthing", 1, nil)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_on_enter_exodii_merchant_cyberframe_trust_no", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "counter_exodii_exodii_psychosis_judgment", (H.var_num(H.u(ctx), "counter_exodii_exodii_psychosis_judgment")) + (2))
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizeme2_bio_power_storage_bio_cable", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 7200)
    H.add_bionic(H.u(ctx), "bio_power_storage")
    H.add_bionic(H.u(ctx), "bio_cable")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizeme2_bio_power_storage_mkii", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_CBM_SURGERY", 1800)
    H.add_bionic(H.u(ctx), "bio_power_storage_mkII")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizeme2", function(ctx)
    local _n99, _u100 = H.npc(ctx), H.u(ctx)
    if _n99 and _u100 then services.trade.pay(_n99, _u100, -40000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizenope_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "counter_exodii_exodii_psychosis_judgment", (H.var_num(H.u(ctx), "counter_exodii_exodii_psychosis_judgment")) - (2))
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizenope_on_enter_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_blobpsychosis_u_declined_exodization", services.turn())
end)

ccb.runtime.handler("dlg_act_exodii_merchant_cyberframe_trust_yes_furniture_f_autodoc_couch", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "actor", "exodii_autodoc_couch_loc", { terrain = "exodii_base_x2y1z1" }, { special_id = "exodii_base", search_range = 250 }, { kind = "furniture", id = H.safe_id("furniture", "f_autodoc_couch") }, { target_max_radius = 250 })
    local _a102 = H.u(ctx)
    local _pos101 = H.get_tripoint_var("actor", H.u(ctx), ctx, "exodii_autodoc_couch_loc")
    if _a102 and _pos101 then services.relocation.teleport_character(_a102, _pos101, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizetest_bio_power_storage_bio_cable", function(ctx)
    H.add_bionic(H.u(ctx), "bio_power_storage")
    H.add_bionic(H.u(ctx), "bio_cable")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_exodii_merchant_exodizeme1", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "counter_exodii_exodii_psychosis_judgment", (H.var_num(H.u(ctx), "counter_exodii_exodii_psychosis_judgment")) + (4))
end)

ccb.runtime.handler("dlg_act_exodii_merchant_netherum_labyrinth_intro_labyrinth_access_points", function(ctx)
    H.set_var("global", nil, ctx, "labyrinth_access_points", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_netherum_labyrinth_exodii_wrist_computer", function(ctx)
    H.receive_item(H.u(ctx), "exodii_wrist_computer", 1, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Rubik shows you how to operate the Exodii wrist computer.  Turn it on, and leave it on, to run the \"wobble door scanner\" -- some sort of program that tries to locate Labyrinths, through some unknown dimension in space.  Who knows where you may find them?")))
end)

ccb.runtime.handler("dlg_act_comp_ls2_map_2_vitamin_blood_redcells", function(ctx)
    local _a103 = H.u(ctx)
    local _vg104 = H.safe_id("vitamin", "blood")
    if _a103 and _vg104 then services.needs.modify_vitamin(_a103, _vg104, math.floor(-(6250))) end
    local _a105 = H.u(ctx)
    local _vg106 = H.safe_id("vitamin", "redcells")
    if _a105 and _vg106 then services.needs.modify_vitamin(_a105, _vg106, math.floor(-(6250))) end
    H.find_and_store_loc(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil)
    local _pos107 = H.get_tripoint_var("context", nil, ctx, "loc")
    if _pos107 then services.overmap.reveal_native(_pos107:project_to("omt"), 30) end
    services.messages.add(ctx:expand_text(services.translate("You place your hand on the stone.  There is a pinch, then a wet, mechanical hiss, as something draws a lot of blood.  The terminal immediately displays a topological map of the surrounding labyrinthian structures.")), "neutral")
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door_comp_ls_passcode_door2", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_door_requests", 1)
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door_comp_ls_passcode_door3", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_door_requests", (H.var_num(H.npc(ctx), "LS_door_requests")) + (1))
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door4sudo_vitamin_blood_redcells", function(ctx)
    local _a108 = H.u(ctx)
    local _vg109 = H.safe_id("vitamin", "blood")
    if _a108 and _vg109 then services.needs.modify_vitamin(_a108, _vg109, math.floor(-(-12500))) end
    local _a110 = H.u(ctx)
    local _vg111 = H.safe_id("vitamin", "redcells")
    if _a110 and _vg111 then services.needs.modify_vitamin(_a110, _vg111, math.floor(-(-12500))) end
    H.set_var("actor", H.npc(ctx), ctx, "LS_door_requests", (H.var_num(H.npc(ctx), "LS_door_requests")) + (1))
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_3", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_bridge_requests", 1)
    H.lose_trait(H.u(ctx), "LS_Passcode_0")
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_2", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_bridge_requests", 1)
    H.lose_trait(H.u(ctx), "LS_Passcode_1")
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_deadend", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_bridge_requests", 1)
    H.lose_trait(H.u(ctx), "LS_Passcode_2")
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_comp_ls_bridge_control_4", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_bridge_requests", 1)
    H.lose_trait(H.u(ctx), "LS_Passcode_3")
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_retract_on_enter", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "LS_bridge_requests", 2)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_vitamin_redcells", function(ctx)
    local _a112 = H.u(ctx)
    local _vg113 = H.safe_id("vitamin", "blood")
    if _a112 and _vg113 then services.needs.modify_vitamin(_a112, _vg113, math.floor(-(500))) end
    local _a114 = H.u(ctx)
    local _vg115 = H.safe_id("vitamin", "redcells")
    if _a114 and _vg115 then services.needs.modify_vitamin(_a114, _vg115, math.floor(-(500))) end
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_reenter_vitamin", function(ctx)
    local _a116 = H.u(ctx)
    local _vg117 = H.safe_id("vitamin", "blood")
    if _a116 and _vg117 then services.needs.modify_vitamin(_a116, _vg117, math.floor(-(250))) end
    local _a118 = H.u(ctx)
    local _vg119 = H.safe_id("vitamin", "redcells")
    if _a118 and _vg119 then services.needs.modify_vitamin(_a118, _vg119, math.floor(-(250))) end
end)

ccb.runtime.handler("dlg_act_comp_ls_sd_download_data", function(ctx)
    H.consume_item(H.u(ctx), "exodii_usb_stick", 1, 0)
    H.receive_item(H.u(ctx), "exodii_usb_stick_full", 1, nil)
end)

ccb.runtime.handler("dlg_act_comp_sd_exodii_distress_beacon_string_dimension_flipped_switched", function(ctx)
    H.set_var("global", nil, ctx, "string_dimension_flipped_switched", 1)
    H.transform_radius(H.u(ctx), 2, "ter_local_sd_distress_beacon_1")
end)

ccb.runtime.handler("dlg_act_comp_sd_exodii_distress_beacon_string_dimension_flipped_2", function(ctx)
    H.set_var("global", nil, ctx, "string_dimension_flipped_switched", 2)
    H.transform_radius(H.u(ctx), 2, "ter_local_sd_distress_beacon_2")
end)

ccb.runtime.handler("dlg_act_comp_sd_exodii_distress_beacon_string_dimension_flipped_3", function(ctx)
    H.set_var("global", nil, ctx, "string_dimension_flipped_switched", 3)
    H.transform_radius(H.u(ctx), 2, "ter_local_sd_distress_beacon_3")
end)

ccb.runtime.handler("dlg_act_comp_sd_exodii_distress_beacon_comp_sd_exodii_distress_beacon_4", function(ctx)
    H.transform_radius(H.u(ctx), 2, "ter_local_sd_distress_beacon_3")
end)

ccb.runtime.handler("dlg_cond_shared_condition_xe_you_are_fair_folk", function(ctx)
    return (not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx)))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", ""))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_4", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", ""))) and (not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_6", function(ctx)
    return ((H.char_stat(H.u(ctx), "intelligence") >= (9)) and (not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_7", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", ""))) and (H.char_stat(H.u(ctx), "perception") >= (6)))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_8", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_exodii_seen_zomborg", ""))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_3", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_found_string_dimension_exodii", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knowledge_exodii_transdimensional_u_knows_exodiilore", ""))) and (not (H.char_has_mission(H.u(ctx), "EXODII_MISSION_STRING_DIMENSION_EXODII"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_u_returned_string_dimension_data", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_labyrinth_access_points", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_labyrinth", ""))) and (H.global_var_num("labyrinth_access_points") == 0) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "rubik_told_about_exodii_wrist_computer", "")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "encountered_labyrinth_entry_error", ""))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_5", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_started_rubik_intro", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_midpoint_rubik_intro", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_2", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_started_rubik_intro", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_midpoint_rubik_intro", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_completed_rubik_intro", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_faction_2", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "Rubik_promised_cyberframe", "")))) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (((function() local g = H.safe_id('faction', "exodii"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0 end)()) < 40))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_faction", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "Rubik_promised_cyberframe", "")))) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (((function() local g = H.safe_id('faction', "exodii"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0 end)()) >= 40))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_npc_faction", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and (H.npc_faction_trust(H.npc(ctx)) >= (2)) and H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and (H.global_var_num("isherwood_gear_status") < 1) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "npc_dialogue_exodii_npc_bought_riot_gear", "")))))
end)

ccb.runtime.handler("dlg_cond_shared_line_condition_xe_you_are_fair_folk", function(ctx)
    return H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_no_condition_exodii_merchant_hates_hub_cyborgs", function(ctx)
    return H.test_eoc("EOC_CONDITION_EXODII_MERCHANT_HATES_HUB_CYBORGS", ctx)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_on_enter_npc_faction_trust", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "sold") >= 20) and (not (H.npc_faction_trust(H.npc(ctx)) >= (20))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_bio_robofac_xmarm_bio_robofac_xmleg_bio", function(ctx)
    return (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmback") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_3", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", "")))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "scenario_trapped_in_labyrinth", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_6", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", "")))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "scenario_trapped_in_labyrinth", ""))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_4", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", ""))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_2", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", "")))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_cybor_rescue_operating"), 1) < 86400) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_exodii_cybor_rescue_ongoing", ""))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_5", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_exodii_cybor_rescue_operating"), 1) > 86400) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_exodii_cybor_rescue_ongoing", ""))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_7", function(ctx)
    return ((not (H.test_eoc("EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK", ctx))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_exodii_cybor_rescue_ongoing", "")))) and (H.char_has_items(H.u(ctx), "bot_broken_cyborg", 1, 0) or H.char_has_items(H.u(ctx), "bot_prototype_cyborg", 1, 0)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmback"))) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_portal_storm_condition_flag_2", function(ctx)
    return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx)
end)

ccb.runtime.handler("dlg_cond_comp_labyrinthine_safehouse_portal_storm_condition_flag", function(ctx)
    return (not (H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx)))
end)

ccb.runtime.handler("dlg_act_exodii_merchant_timer_exodii_hates_you", function(ctx)
    do local _t = math.max(1, H.rand_int(100, 140)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_EXODII_HATES_YOU", nil) end end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_you_buy_riot_gear_exodii_merchant_talk", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -40000 }) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_new_overmap_special_exodii_base_furniture", function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "exodii_autodoc_couch_loc", { terrain = "exodii_base_x2y1z1" }, { special = H.safe_id('overmap_special', "exodii_base") }, { kind = "furniture", id = H.safe_id("furniture", "f_autodoc_couch") }, { target_max_radius = 250 }, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "actor", H.u(ctx), "exodii_autodoc_couch_loc")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_on_enter_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_first_meeting_u_met_Rubik", services.turn())
end)

ccb.runtime.handler("dlg_act_exodii_merchant_on_enter", function(ctx)
    local _a68 = H.npc(ctx)
    if _a68 then services.npcs.modify_opinion(_a68, { sold = math.floor(-(20)) }) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_remove_hub01_cbm_interface_1_activity_act_cbm", function(ctx)
    do local _g = H.safe_id('activity', "ACT_CBM_SURGERY"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 7200))) end end
    H.lose_trait(H.u(ctx), "Hub01_CBM_Interface")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_remove_hub01_cbm_interface_1_bio_power_storage", function(ctx)
    H.add_bionic(H.u(ctx), "bio_power_storage")
    H.add_bionic(H.u(ctx), "bio_cable")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_remove_hub01_cbm_interface_1_timer_exodii_hates", function(ctx)
    do local _t = math.max(1, H.rand_int(500, 700)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_EXODII_HATES_YOU", nil) end end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_cyberframe_1_activity_act_cbm_surgery", function(ctx)
    do local _g = H.safe_id('activity', "ACT_CBM_SURGERY"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 43200))) end end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_cyberframe_1a_yes_bio_exodii_cyberframe", function(ctx)
    H.add_bionic(H.u(ctx), "bio_exodii_cyberframe_1a")
    H.add_bionic(H.u(ctx), "bio_exodii_leg_bionic_basic_armored_left")
    H.add_bionic(H.u(ctx), "bio_exodii_leg_bionic_basic_armored_right")
    H.add_bionic(H.u(ctx), "bio_exodii_arm_bionic_basic_armored_left")
    H.add_bionic(H.u(ctx), "bio_exodii_arm_bionic_basic_armored_right")
    do local _t = math.max(1, 43200); if services.characters then ccb.tasks.after(_t, "eoc:EOC_EXODII_MERCHANT_Exodize_Cyberframe_done", nil) end end
    H.run_eoc("EOC_ROBOFAC_HATES_EXODII_CYBORGS", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_cyberframe_1b_yes_bio_exodii_cyberframe", function(ctx)
    H.add_bionic(H.u(ctx), "bio_exodii_cyberframe_1b")
    H.add_bionic(H.u(ctx), "bio_exodii_leg_bionic_basic_left")
    H.add_bionic(H.u(ctx), "bio_exodii_leg_bionic_basic_right")
    H.add_bionic(H.u(ctx), "bio_exodii_arm_bionic_basic_left")
    H.add_bionic(H.u(ctx), "bio_exodii_arm_bionic_basic_right")
    do local _t = math.max(1, 43200); if services.characters then ccb.tasks.after(_t, "eoc:EOC_EXODII_MERCHANT_Exodize_Cyberframe_done", nil) end end
    H.run_eoc("EOC_ROBOFAC_HATES_EXODII_CYBORGS", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_entrance_controls2_labyrinth_access_points_ls_teleport", function(ctx)
    H.set_var("global", nil, ctx, "labyrinth_access_points", (H.global_var_num("labyrinth_access_points")) - (1))
    H.set_var("actor", H.u(ctx), ctx, "timer_exodii_labyrinth_cooldown", services.turn())
    H.run_eoc("EOC_LS_Teleport_to_labyrinth", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_exit_controls_ls_safehouse_exit_labyrinth", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_Exit_labyrinth", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_exit_controls_temp_overgrown2_safehouse_ls_safehouse", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_Exit_labyrinth_temp", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door2_ls_unlock_ls_passcode_generator", function(ctx)
    H.run_eoc("EOC_LS_Unlock", ctx, nil, nil, nil)
    H.run_eoc("EOC_LS_Passcode_Generator", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door3_ls_lock", function(ctx)
    H.run_eoc("EOC_LS_Lock", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_passcode_door4blood_ls_reallyunlock", function(ctx)
    H.run_eoc("EOC_LS_ReallyUnlock", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode0_ls_bridge", function(ctx)
    H.run_eoc("EOC_LS_Bridge_control_deadend_1_Passcode0", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode1_ls_bridge", function(ctx)
    H.run_eoc("EOC_LS_Bridge_control_deadend_1_Passcode1", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode2_ls_bridge", function(ctx)
    H.run_eoc("EOC_LS_Bridge_control_deadend_1_Passcode2", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_bridge_control_deadend_1_extend_passcode3_ls_bridge", function(ctx)
    H.run_eoc("EOC_LS_Bridge_control_deadend_1_Passcode3", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_boiler_exit_controls2_ls_mission_boiler_teleport_to", function(ctx)
    H.run_eoc("EOC_LS_mission_boiler_teleport_to_safehouse", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_ls_water_cooler_exit_controls_ls_mission_water_cooler", function(ctx)
    H.run_eoc("EOC_LS_mission_water_cooler_teleport_to_safehouse", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_yes_ls_safehouse", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_Teleport_to_labyrinth", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_computer_blood_tax_reenter_yes_ls", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_Teleport_to_labyrinth_reenter", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_boiler_ls_mission_boiler", function(ctx)
    H.run_eoc("EOC_LS_mission_boiler_teleport_to_labyrinth", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_utility_space_ls_safehouse", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_UPDATE_UTILITY_SPACE_OBELISK", ctx, nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("The ground shakes for a moment, then you hear a distant, mechanical grinding.")))
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_autodoc_ls_safehouse", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_UPDATE_AUTODOC_OBELISK", ctx, nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("The ground shakes for a moment, then you hear a distant, mechanical grinding.")))
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_water_cooler_ls_mission", function(ctx)
    H.run_eoc("EOC_LS_mission_water_coolor_teleport_to_labyrinth", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_missions_living_space_1_ls", function(ctx)
    H.run_eoc("EOC_LS_SAFEHOUSE_UPDATE_LIVING_SPACE_1_OBELISK", ctx, nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("The ground shakes for a moment, then you hear a distant, mechanical grinding.")))
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_earth_jaunt_vitamin", function(ctx)
    do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_earth_jaunt2_ls_earth_jaunt_4hours", function(ctx)
    H.run_eoc("EOC_LS_earth_jaunt_4hours", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_labyrinthine_safehouse_string_dimension_tunnel_ls_sd_enter", function(ctx)
    H.run_eoc("EOC_LS_SD_enter_tunnel", ctx, nil, nil, nil)
    H.lose_trait(H.u(ctx), "LS_Passcode_string_dimension")
end)

ccb.runtime.handler("dlg_act_comp_ls_sd_entrance_controls2_ls_sd_teleport_to_labyrinth", function(ctx)
    H.run_eoc("EOC_LS_SD_Teleport_to_labyrinth", ctx, nil, nil, nil)
end)
