local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

local REFUGEE_GROUP_1 = {
    { "dlg_cond_shared_line", 30 },
    { "dlg_cond_shared_line_2", 90 },
    { "dlg_cond_refugee_aleesha_1_firstmeet_line", 265 },
    { "dlg_cond_refugee_aleesha_1_firstmeet_yes", 630 },
    { "dlg_cond_refugee_jenny_p_no_mission_list", 60 },
    { "dlg_cond_refugee_jenny_yes", 120 },
    { "dlg_cond_refugee_jenny_refugees2_others_line", 80 },
}
for _, entry in ipairs(REFUGEE_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_shared_trial", function(ctx)
    return ((dlg.char_need(dlg.npc(ctx), "thirst") > (80)) or (dlg.char_need(dlg.npc(ctx), "hunger") > (160)) or (dlg.char_need(dlg.npc(ctx), "sleepiness") > (191)) or dlg.has_effect(dlg.npc(ctx), "asked_to_train", nil, nil) or (dlg.has_trait(dlg.npc(ctx), "HALLUCINATION") == 1) or (((dlg.char_snap(dlg.u(ctx)) or {}).movement or {}).driving == true) or (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).driving == true))
end)

ccb.runtime.handler("dlg_cond_shared_trial_2", function(ctx)
    return ((dlg.char_need(dlg.npc(ctx), "thirst") > (80)) or (dlg.char_need(dlg.npc(ctx), "hunger") > (160)) or (dlg.char_need(dlg.npc(ctx), "sleepiness") > (191)) or dlg.has_effect(dlg.npc(ctx), "asked_to_train", nil, nil) or (((dlg.char_snap(dlg.u(ctx)) or {}).movement or {}).driving == true) or (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).driving == true))
end)

ccb.runtime.handler("dlg_cond_shared_train_npc", function(ctx)
    return ((not (((dlg.char_snap(dlg.u(ctx)) or {}).movement or {}).driving == true)) and (not (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).driving == true)) and (not (ctx:by_radio())) and (not (dlg.has_effect(dlg.u(ctx), "asked_to_train", nil, nil))) and (not (dlg.has_trait(dlg.npc(ctx), "HALLUCINATION") == 1)))
end)

ccb.runtime.handler("dlg_cond_shared_5", function(ctx)
    return ((not (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).mounted == true)) and (not (dlg.has_trait(dlg.npc(ctx), "HALLUCINATION") == 1)))
end)

ccb.runtime.handler("dlg_cond_shared_4", function(ctx)
    return (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).mounted == true)
end)

ccb.runtime.handler("dlg_cond_friend", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).environment or {}).safe_space == true) and (not (ctx:by_radio())))
end)

ccb.runtime.handler("dlg_cond_lighthouse", function(ctx)
    return dlg.at_om_location(dlg.npc(ctx), "lighthouse_ground")
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_eng_lighthouse_2", function(ctx)
    return dlg.at_om_location(dlg.npc(ctx), "lighthouse_z4")
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_working_line", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "time_lighthouse_wait"), 1) > 172800)
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_working_on_enter", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "time_lighthouse_wait"), 1) > 172800) and (not (dlg.has_any_trait(dlg.npc(ctx), { "Exp_Eng_Electrical1Fake2", "Exp_Eng_Electrical0Fake2" }))))
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_working_lighthouse_man_5", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "time_lighthouse_wait"), 1) > 172800) and ((not (dlg.has_mission(dlg.u(ctx), "MISSION_lighthouse_man_5"))) or dlg.has_any_trait(dlg.npc(ctx), { "Exp_Eng_Electrical1Fake2", "Exp_Eng_Electrical0Fake2" })))
end)

ccb.runtime.handler("dlg_cond_shared_friend_conversation", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "trust") >= 2) and ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_first_meeting_knows_u", ""))))
end)

ccb.runtime.handler("dlg_cond_godco", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) or ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_cond_prisoner_leader_annoyed_prisoner_leader_no", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "survival") >= 2)
end)

local REFUGEE_GROUP_2 = {
    { "dlg_cond_shared_line_npc_randomize_dialogue_direction", "npc_randomize_dialogue_direction", 0 },
    { "dlg_cond_shared_no_npc_randomize_dialogue_direction", "npc_randomize_dialogue_direction", 1 },
    { "dlg_cond_shared_no_npc_randomize_dialogue_direction_3", "npc_randomize_dialogue_direction", 2 },
    { "dlg_cond_shared_no_npc_randomize_dialogue_direction_2", "npc_randomize_dialogue_direction", 3 },
    { "dlg_cond_free_merchant_teamster_directions_no_npc_randomize_dialogue", "npc_randomize_dialogue_direction", 4 },
    { "dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants", "free_merchants_hub_trade_route", 1 },
}
for _, entry in ipairs(REFUGEE_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) == entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_refugee_beggar", function(ctx)
    return (not (services.camps.has_player_owned_camp().value == true))
end)

ccb.runtime.handler("dlg_cond_refugee_beggar_1_refugee_beggar_1_recruit1", function(ctx)
    return ((services.camps.has_player_owned_camp().value == true) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_recruit_reena_recruited", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee_beggar_3_refugee_beggar_3_recruit1", function(ctx)
    return ((services.camps.has_player_owned_camp().value == true) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_recruit_luo_recruited", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee", function(ctx)
    return (services.camps.has_player_owned_camp().value == true)
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age_3", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "PRETTY") == 1) or (dlg.has_trait(dlg.u(ctx), "BEAUTIFUL") == 1) or (dlg.has_trait(dlg.u(ctx), "BEAUTIFUL2") == 1) or (dlg.has_trait(dlg.u(ctx), "BEAUTIFUL3") == 1)) and dlg.has_effect(dlg.npc(ctx), "Alonso_pants_restored", nil, nil) and (dlg.char_age(dlg.u(ctx)) >= 18) and dlg.has_item(dlg.u(ctx), "condom"))
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age_2", function(ctx)
    return ((not (dlg.has_trait(dlg.u(ctx), "PRETTY") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "BEAUTIFUL") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "BEAUTIFUL2") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "BEAUTIFUL3") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "UGLY") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "DEFORMED") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "DEFORMED2") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "DEFORMED3") == 1)) and dlg.has_effect(dlg.npc(ctx), "Alonso_pants_restored", nil, nil) and (dlg.char_age(dlg.u(ctx)) >= 18) and dlg.has_item(dlg.u(ctx), "condom"))
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age_4", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "UGLY") == 1) or (dlg.has_trait(dlg.u(ctx), "DEFORMED") == 1) or (dlg.has_trait(dlg.u(ctx), "DEFORMED2") == 1) or (dlg.has_trait(dlg.u(ctx), "DEFORMED3") == 1)) and dlg.has_effect(dlg.npc(ctx), "Alonso_pants_restored", nil, nil) and (dlg.char_age(dlg.u(ctx)) >= 18) and dlg.has_item(dlg.u(ctx), "condom"))
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age", function(ctx)
    return (dlg.char_age(dlg.u(ctx)) < 18)
end)

local REFUGEE_GROUP_3 = {
    { "dlg_cond_refugee_boris_2_refugee_boris_cleanup", 2 },
    { "dlg_cond_refugee_boris_2_refugee_boris_cleanup_2", 3 },
    { "dlg_cond_refugee_boris_2_refugee_boris_cleanup_3", 4 },
}
for _, entry in ipairs(REFUGEE_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.has_mission(dlg.u(ctx), "MISSION_REFUGEE_Boris_CLEANUP") and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "mission_Boris_mission_1_cleanup_asked", "")))) and (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1") == entry[2]))
    end)
end

ccb.runtime.handler("dlg_cond_refugee_boris_2_refugee_boris_teach", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_Boris_mission_2", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_flag_Boris_teach"), 1) > 86400))
end)

ccb.runtime.handler("dlg_cond_dinodave_1_dinodave_gift_given", function(ctx)
    return (("in_progress" == (dlg.var_str(dlg.u(ctx), "dialogue_dave_u_cardboard_gift", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_dave_creating_gift"), 1) > 86400))
end)

ccb.runtime.handler("dlg_cond_refugee_draco_1a_refugee_draco_2", function(ctx)
    return ((dlg.var_num(dlg.u(ctx), "general_meeting_Draco_Dune_convo_depth") ~= 3) and (dlg.var_num(dlg.u(ctx), "general_meeting_Draco_Dune_convo_depth") ~= 7))
end)

ccb.runtime.handler("dlg_cond_refugee_draco_1a_refugee_draco_5a", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "general_meeting_Draco_Dune_convo_depth") == 3)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_1a_refugee_draco_7", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "general_meeting_Draco_Dune_convo_depth") == 7)
end)

local REFUGEE_GROUP_4 = {
    { "dlg_cond_refugee_draco_dance_char_dodge_4", 1 },
    { "dlg_cond_refugee_draco_dance_char_dodge_3", 6 },
    { "dlg_cond_refugee_draco_dance_char_dodge_6", 10 },
    { "dlg_cond_refugee_draco_dance_char_dodge_2", 15 },
    { "dlg_cond_refugee_draco_dance_char_dodge", 20 },
}
for _, entry in ipairs(REFUGEE_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.char_dodge(dlg.u(ctx)) < entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge_5", function(ctx)
    return (dlg.char_dodge(dlg.u(ctx)) > 20)
end)

ccb.runtime.handler("dlg_cond_refugee_fatima_teach_2", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_flag_Fatima_barter_fail"), 1) > 86400) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "barter_flag_Fatima_barter_success", "")))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_flag_Fatima_Mission1", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee_fatima_teach", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_flag_Fatima_barter_fail"), 1) > 86400) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "barter_flag_Fatima_barter_success", "")))) and ("yes" == (dlg.var_str(dlg.u(ctx), "mission_flag_Fatima_Mission1", ""))))
end)

local REFUGEE_GROUP_5 = {
    { "dlg_cond_refugee_joined_2", 7 },
    { "dlg_cond_refugee_line", 5 },
    { "dlg_cond_refugee_rhyzaea_situation_line", 1 },
    { "dlg_cond_refugee_rhyzaea_situation_yes", 3 },
    { "dlg_cond_refugee_joined", 6 },
}
for _, entry in ipairs(REFUGEE_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.var_num(dlg.u(ctx), "counter_refugee_center_refugee_happiness") >= entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_refugee_jenny_2_refugee_jenny_teach2", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_flag_Jenny_teach"), 1) > 86400) and ("yes" == (dlg.var_str(dlg.u(ctx), "knowledge_flag_Jenny_teach", ""))))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_background1_refugee_jenny_teach1", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_flag_Jenny_teach"), 1) > 86400) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "knowledge_flag_Jenny_teach", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_teach1_refugee_jenny_teach2", function(ctx)
    return ((dlg.char_skill(dlg.u(ctx), "computer") >= 2) or (dlg.char_skill(dlg.u(ctx), "electronics") >= 2) or (dlg.char_skill(dlg.u(ctx), "mechanics") >= 2))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_teach1_refugee_jenny_teach2_sorry", function(ctx)
    return ((dlg.char_skill(dlg.u(ctx), "computer") < 2) and (dlg.char_skill(dlg.u(ctx), "electronics") < 2) and (dlg.char_skill(dlg.u(ctx), "mechanics") < 2))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_teach1", function(ctx)
    return ((dlg.char_skill(dlg.u(ctx), "computer") < 2) and (dlg.char_skill(dlg.u(ctx), "electronics") < 2) and (dlg.char_skill(dlg.u(ctx), "mechanics") < 2) and (dlg.char_stat(dlg.u(ctx), "intelligence") >= (10)))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_project1_refugee_jenny_get_pneumatics", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_REFUGEE_Jenny_GET_PNEUMATICS"))) and (not ("mission_complete" == (dlg.var_str(dlg.u(ctx), "Jenny_pneumatics", "")))) and ((services.time.calendar().now.turns_since_cataclysm / 86400) < 60))
end)

local REFUGEE_GROUP_6 = {
    { "dlg_cond_refugee_jenny_project3_line", "timer_flag_Jenny_project_timer", 604800 },
    { "dlg_cond_refugee_jenny_project3_yes", "timer_flag_Jenny_project_timer", 1209600 },
    { "dlg_cond_caravan_guard_predatory", "timer_trade_fixing_records", 172800 },
}
for _, entry in ipairs(REFUGEE_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), entry[2]), 1) >= entry[3])
    end)
end

local REFUGEE_GROUP_7 = {
    { "dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue_3", 1, "directions_isherwood" },
    { "dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue_2", 2, "directions_hub01" },
    { "dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue_4", 3, "directions_exodii" },
    { "dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue", 4, "directions_artisans" },
}
for _, entry in ipairs(REFUGEE_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.global_num("npc_randomize_dialogue_direction") == entry[2]) and (not (dlg.has_mission(dlg.u(ctx), entry[3]))))
    end)
end

ccb.runtime.handler("dlg_cond_science_rep_fm_exodii_autodoc_placed", function(ctx)
    return ((dlg.global_num("FM_exodii_autodoc_placed") == 1) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "Hub01_CBM_Interface") == 1)))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_trial", function(ctx)
    return (dlg.faction_food("free_merchants", "human_flesh_vitamin") < 1)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_talk_exodii_fm_negotiation_failed_2", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS") and dlg.has_item(dlg.u(ctx), "exodii_portable_tv") and (dlg.global_num("exodii_FM_negotiation_failed") ~= 1) and (dlg.global_num("exodii_FM_negotiation_success") ~= 1))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_talk_exodii_fm_negotiation_failed", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS") and (not (dlg.has_item(dlg.u(ctx), "exodii_portable_tv"))) and (dlg.global_num("exodii_FM_negotiation_failed") ~= 1) and (dlg.global_num("exodii_FM_negotiation_success") ~= 1))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_beggars_free_merchants_merchant", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "speech") >= 1)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_beggarsrecruited_reward_joined", function(ctx)
    return dlg.follower_present(dlg.npc(ctx), "NC_BEGGAR_3")
end)

ccb.runtime.handler("dlg_cond_arsonist_arsonist_mutation", function(ctx)
    return dlg.npc_has_visible_trait(dlg.npc(ctx), dlg.u(ctx), "FELINE_EARS")
end)

local REFUGEE_GROUP_8 = {
    { "dlg_cond_rc_survivor_tips_npc_randomize_dialogue_direction_3", 1, "lapin" },
    { "dlg_cond_rc_survivor_tips_npc_randomize_dialogue_direction_2", 2, "isherwood" },
    { "dlg_cond_rc_survivor_tips_npc_randomize_dialogue_direction", 3, "exodii" },
}
for _, entry in ipairs(REFUGEE_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.global_num("npc_randomize_dialogue_direction") == entry[2]) and (not (entry[3] == (dlg.var_str(dlg.u(ctx), "teamster_mission_directions", "")))))
    end)
end

local REFUGEE_GROUP_9 = {
    { "dlg_act_eng_lighthouse_2", "time_lighthouse_wait" },
    { "dlg_act_caravan_guard_predatory_records_time", "timer_trade_fixing_records" },
    { "dlg_act_refugee_boris_teach_on_enter", "timer_flag_Boris_teach" },
    { "dlg_act_refugee_fatima_teach_nobarter_on_enter", "timer_flag_Fatima_barter_fail" },
    { "dlg_act_refugee_guneet_help_on_enter", "timer_flag_Guneet_ideas" },
    { "dlg_act_refugee_jenny_teach2_on_enter", "timer_flag_Jenny_teach" },
}
for _, entry in ipairs(REFUGEE_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.npc(ctx), entry[2], services.turn())
    end)
end

ccb.runtime.handler("dlg_act_shared_success_agree_follow", function(ctx)
    dlg.lose_trait(dlg.npc(ctx), "RETURN_TO_START_POS")
    dlg.lose_trait(dlg.npc(ctx), "NO_BASH")
    dlg.lose_trait(dlg.npc(ctx), "IGNORE_SOUND")
end)

local REFUGEE_GROUP_10 = {
    { "dlg_act_caravan_guard_predatory_records_intimsuccess", "godcotrader_accounting_records_dirty", 1 },
    { "dlg_act_caravan_merchant_predatory_pricegouge_win", "FMCNote", 50 },
    { "dlg_act_shared", "trade_writ", 1 },
    { "dlg_act_refugee_dana_background_baking_refugee_dana_background_baking2", "sourdough_bread", 1 },
    { "dlg_act_refugee_dana_background_baking_refugee_dana_background_baking2_2", "Dana_sourdough_bread", 1 },
    { "dlg_act_refugee_draco_10_approve_refugee_draco_10_sold_2", "FMCNote", 4 },
    { "dlg_act_refugee_draco_10_approve_refugee_draco_10_sold", "FMCNote", 6 },
    { "dlg_act_free_merchant_on_enter", "FMCNote", 20 },
    { "dlg_act_old_guard_rep_mission_3_predone_old_guard_rep_exodii_2", "antibiotics", 1 },
}
for _, entry in ipairs(REFUGEE_GROUP_10) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], entry[3], nil)
    end)
end

ccb.runtime.handler("dlg_act_refugee_beggar_2_permission_on_enter", function(ctx)
    local _a148 = dlg.npc(ctx)
    local _pos147 = dlg.global_tripoint("dave_castle")
    if _a148 and _pos147 then services.relocation.teleport_character(_a148, _pos147, nil) end
end)

ccb.runtime.handler("dlg_act_refugee_alonso_calledout2_refugee_alonso_calledout3", function(ctx)
    dlg.set_var(dlg.u(ctx), "counter_refugee_center_refugee_happiness", (dlg.var_num(dlg.u(ctx), "counter_refugee_center_refugee_happiness")) + 1)
end)

ccb.runtime.handler("dlg_act_refugee_alonso_pretty_action_on_enter", function(ctx)
    dlg.add_morale(dlg.u(ctx), "morale_feeling_good", 20, 30, 420, 360)
    dlg.consume_item(dlg.u(ctx), "condom", 1, 0)
end)

ccb.runtime.handler("dlg_act_refugee_alonso_normal_action_on_enter", function(ctx)
    dlg.add_morale(dlg.u(ctx), "morale_feeling_good", 20, 30, 360, 300)
    dlg.consume_item(dlg.u(ctx), "condom", 1, 0)
end)

ccb.runtime.handler("dlg_act_refugee_alonso_ugly_action_on_enter", function(ctx)
    dlg.add_morale(dlg.u(ctx), "morale_feeling_good", 20, 30, 300, 240)
    dlg.consume_item(dlg.u(ctx), "condom", 1, 0)
end)

ccb.runtime.handler("dlg_act_refugee_boris_makedowith2_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1", (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (3))
    dlg.assign_activity(dlg.u(ctx), "ACT_GENERIC_EOC", 18000)
end)

ccb.runtime.handler("dlg_act_refugee_boris_makedowith3_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1", (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (2))
    dlg.assign_activity(dlg.u(ctx), "ACT_GENERIC_EOC", 14400)
end)

ccb.runtime.handler("dlg_act_shared_on_enter_free_merchants_merchant_boriscleanup1", function(ctx)
    dlg.set_var(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1", (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + 1)
end)

ccb.runtime.handler("dlg_act_dinodave_roof_dinodave_cardboard", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_dave_creating_gift", services.turn())
end)

ccb.runtime.handler("dlg_act_dinodave_gift_given_dinodave_gift_bye", function(ctx)
    dlg.receive_item(dlg.u(ctx), "recipe_dave_manual", 1, nil)
    dlg.receive_item(dlg.u(ctx), "badge_cardboard", 1, nil)
end)

ccb.runtime.handler("dlg_act_refugee_draco", function(ctx)
    dlg.set_var(dlg.u(ctx), "general_meeting_Draco_Dune_convo_depth", 3)
end)

ccb.runtime.handler("dlg_act_refugee_draco_7_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "general_meeting_Draco_Dune_convo_depth", 7)
end)

ccb.runtime.handler("dlg_act_refugee_vanessa_haircut_2", function(ctx)
    dlg.lose_trait(dlg.u(ctx), "natural_hair_growth")
end)

ccb.runtime.handler("dlg_act_refugee_vanessa_haircut", function(ctx)
    dlg.lose_trait(dlg.u(ctx), "natural_beard_growth")
end)

ccb.runtime.handler("dlg_act_evac_guard3_hide2_success_faction_hells_raiders_2", function(ctx)
    local _n149 = dlg.npc(ctx)
    local _fac150 = dlg.safe_id("faction", "hells_raiders")
    if _n149 and _fac150 then services.npcs.set_faction(_n149, _fac150) end
end)

ccb.runtime.handler("dlg_act_evac_guard3_hide2_success_faction_hells_raiders", function(ctx)
    local _n151 = dlg.npc(ctx)
    local _fac152 = dlg.safe_id("faction", "hells_raiders")
    if _n151 and _fac152 then services.npcs.set_faction(_n151, _fac152) end
end)

local REFUGEE_GROUP_11 = {
    { "dlg_act_free_merchant_teamster_godco_trader_mission_success_freemerch", "freemerch_godco_trader_investigated", 1 },
    { "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants", "exodii_FM_balance", 0 },
    { "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_12", "exodii_FM_negotiation_failed", 1 },
}
for _, entry in ipairs(REFUGEE_GROUP_11) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global(entry[2], entry[3])
    end)
end

local REFUGEE_GROUP_12 = {
    { "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_3", "You succeed in antagonizing both parties.", "exodii_FM_antagonized", "exodii_FM_antagonized" },
    { "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_5", "You fail to antagonize them.", "exodii_FM_annoyed", "exodii_FM_annoyed" },
    { "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_9", "You feel that the deal favors the Free Merchants a bit more.", "exodii_FM_balance", "exodii_FM_balance" },
    { "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_10", "Your fail to antagonize them.", "exodii_FM_annoyed", "exodii_FM_annoyed" },
}
for _, entry in ipairs(REFUGEE_GROUP_12) do
    ccb.runtime.handler(entry[1], function(ctx)
        ccb.presentation.notice(ctx:expand_text(services.translate(entry[2])))
        dlg.set_global(entry[3], (dlg.global_num(entry[4])) + (1))
    end)
end

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_4", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You feel that the deal favors the Exodii a bit more.")))
    dlg.set_global("exodii_FM_balance", (dlg.global_num("exodii_FM_balance")) - (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_7", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Your attempts at swaying the negotiation annoys both parties.")))
    if services.random.native_probability(1, (2)) then
        dlg.set_global("exodii_FM_antagonized", (dlg.global_num("exodii_FM_antagonized")) + (1))
    end
    dlg.set_global("exodii_FM_annoyed", (dlg.global_num("exodii_FM_annoyed")) + (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_2", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Rubik agrees to selling the Free Merchants a medical robot.  You feel that the deal favors the Free Merchants a bit more.")))
    dlg.set_global("exodii_FM_balance", (dlg.global_num("exodii_FM_balance")) - (1))
    dlg.set_global("exodii_FM_autodoc", 1)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_8", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Rubik agrees that the Free Merchants can take over a nearby Exodii warehouse.  You feel that the deal favors the Free Merchants a bit more.")))
    dlg.set_global("exodii_FM_balance", (dlg.global_num("exodii_FM_balance")) + (1))
    dlg.set_global("exodii_FM_butte_building", 1)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_6", function(ctx)
    local _n153, _u154 = dlg.npc(ctx), dlg.u(ctx)
    if _n153 and _u154 then services.trade.pay(_n153, _u154, -10000) end
end)

local REFUGEE_GROUP_13 = {
    { "dlg_act_free_merchants_merchant_boriscleanup_free_merchants_merchant", 5 },
    { "dlg_act_free_merchants_merchant_boriscleanup_free_merchants_merchant_2", 10 },
    { "dlg_act_scavenger_merc_hire_scavenger_merc_hire_success", 750 },
}
for _, entry in ipairs(REFUGEE_GROUP_13) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), "FMCNote", entry[2], 0)
    end)
end

ccb.runtime.handler("dlg_act_free_merchants_merchant_boriscleanup_free_merchants_merchant_3", function(ctx)
    dlg.set_var(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1", (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (3))
end)

ccb.runtime.handler("dlg_act_old_guard_rep_accept_boris_mission_1_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1", (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (2))
end)

ccb.runtime.handler("dlg_act_rc_survivor_1_on_enter_npc_randomize_dialogue_direction", function(ctx)
    dlg.set_global("npc_randomize_dialogue_direction", services.random.native_int(0, dlg.round_half_away(3)))
end)

ccb.runtime.handler("dlg_act_npc_scrap_trader_home_stay_npc_scrap_trader_intro", function(ctx)
    local _u181, _n182 = dlg.u(ctx), dlg.npc(ctx)
    if _u181 and _n182 then services.characters.set_faction_relationship(_u181, _n182, "share public goods", true) end
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_free_merchant_teamster_directions", function(ctx)
    return ((not dlg.var_exists(dlg.npc(ctx), "timer_teamster_directions_recycler")) or (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_teamster_directions_recycler"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_godco_freemerch_representative_3", function(ctx)
    return ((dlg.global_num("godco_freemerch_representative_dead") ~= 1) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_trade_u_think_suspicious_price", ""))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_INVESTIGATE_TRADER"))))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_godco_freemerch_representative", function(ctx)
    return ((dlg.global_num("godco_freemerch_representative_dead") ~= 1) and dlg.has_mission(dlg.u(ctx), "MISSION_INVESTIGATE_TRADER") and dlg.has_item(dlg.u(ctx), "godcotrader_accounting_records_dirty"))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_godco_freemerch_representative_2", function(ctx)
    return ((dlg.global_num("godco_freemerch_representative_dead") ~= 1) and dlg.has_mission(dlg.u(ctx), "MISSION_INVESTIGATE_TRADER") and dlg.has_item(dlg.u(ctx), "godcotrader_accounting_records_clean"))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_6", function(ctx)
    return (dlg.global_num("exodii_FM_antagonized") >= 5)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_2", function(ctx)
    return (dlg.global_num("exodii_FM_annoyed") >= 3)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_5", function(ctx)
    return ((not (dlg.global_num("exodii_FM_antagonized") >= 5)) and (dlg.global_num("exodii_FM_annoyed") >= 3))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_4", function(ctx)
    return ((not (dlg.global_num("exodii_FM_antagonized") >= 5)) and (not (dlg.global_num("exodii_FM_annoyed") >= 3)) and (dlg.global_num("exodii_FM_balance") <= 0))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_3", function(ctx)
    return ((not (dlg.global_num("exodii_FM_antagonized") >= 5)) and (not (dlg.global_num("exodii_FM_annoyed") >= 3)) and (dlg.global_num("exodii_FM_balance") > 0))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_trial_2", function(ctx)
    return (dlg.faction_food("free_merchants", "human_flesh_vitamin") < 1)
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_five_godcotrader_accounting", function(ctx)
    local _n69, _u70 = dlg.npc(ctx), dlg.u(ctx)
    if _n69 and _u70 then
        local _pay71 = services.trade.pay(_n69, _u70, 15000)
        if _pay71.ok and _pay71.value == true then
            dlg.receive_item(_u70, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_twenty_win_godcotrader", function(ctx)
    local _n72, _u73 = dlg.npc(ctx), dlg.u(ctx)
    if _n72 and _u73 then
        local _pay74 = services.trade.pay(_n72, _u73, 2000)
        if _pay74.ok and _pay74.value == true then
            dlg.receive_item(_u73, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_twenty_fail_godcotrader", function(ctx)
    local _n75, _u76 = dlg.npc(ctx), dlg.u(ctx)
    if _n75 and _u76 then
        local _pay77 = services.trade.pay(_n75, _u76, 15000)
        if _pay77.ok and _pay77.value == true then
            dlg.receive_item(_u76, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_fifty_win_godcotrader", function(ctx)
    local _n78, _u79 = dlg.npc(ctx), dlg.u(ctx)
    if _n78 and _u79 then
        local _pay80 = services.trade.pay(_n78, _u79, 5000)
        if _pay80.ok and _pay80.value == true then
            dlg.receive_item(_u79, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_fifty_fail_godcotrader", function(ctx)
    local _n81, _u82 = dlg.npc(ctx), dlg.u(ctx)
    if _n81 and _u82 then
        local _pay83 = services.trade.pay(_n81, _u82, 15000)
        if _pay83.ok and _pay83.value == true then
            dlg.receive_item(_u82, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_godcotrader_accounting_records_dirty", function(ctx)
    local _n84, _u85 = dlg.npc(ctx), dlg.u(ctx)
    if _n84 and _u85 then
        local _pay86 = services.trade.pay(_n84, _u85, 2000)
        if _pay86.ok and _pay86.value == true then
            dlg.receive_item(_u85, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_godcotrader_accounting_records_dirty_3", function(ctx)
    local _n87, _u88 = dlg.npc(ctx), dlg.u(ctx)
    if _n87 and _u88 then
        local _pay89 = services.trade.pay(_n87, _u88, 5000)
        if _pay89.ok and _pay89.value == true then
            dlg.receive_item(_u88, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_godcotrader_accounting_records_dirty_2", function(ctx)
    local _n90, _u91 = dlg.npc(ctx), dlg.u(ctx)
    if _n90 and _u91 then
        local _pay92 = services.trade.pay(_n90, _u91, 15000)
        if _pay92.ok and _pay92.value == true then
            dlg.receive_item(_u91, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory", function(ctx)
    dlg.spawn_item(dlg.u(ctx), "godcotrader_accounting_records_clean", 1, false, false, nil)
end)

ccb.runtime.handler("dlg_act_shared_exodii_mission_wh_directions_chance", function(ctx)
    hooks.call("dda:refugee_factions.exodii_mission_wh_directions_chance", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

ccb.runtime.handler("dlg_act_refugee_beggar_on_enter_beggar_test_if_food_cannibal", function(ctx)
    hooks.call("dda:refugee_factions.beggar_test_if_food_cannibal", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

ccb.runtime.handler("dlg_act_refugee_pablo_tacoma2_on_enter_travel_time_timer_nunez_travel", function(ctx)
    local u = dlg.u(ctx)
    local npc = dlg.npc(ctx)
    local dep_snap = npc and services.creatures.snapshot(npc) or nil
    local dep_pos = (dep_snap and dep_snap.ok and dep_snap.value and dep_snap.value.position) or nil
    local arr_res = u and services.variables.get(u, "tacoma_nunez_trailer_arrive") or nil
    local arr_pos = (arr_res and arr_res.ok and arr_res.value and arr_res.value.exists and arr_res.value.value) or nil
    local travel_time = (services.time.calendar().now.turns_since_cataclysm / 86400) + 2
    if ctx and ctx.set then
        ctx:set("travel_time", travel_time)
    end
    local _t = math.max(1, math.floor(travel_time or 0))
    if services.characters then
        hooks.schedule(_t, "dda:refugee_factions.nunez_travel_to_tacoma", {
            refcenter_nunez_departure = dep_pos,
            tacoma_nunez_trailer_arrive = arr_pos,
        }, {
            scope = "character",
            actor = u,
        })
    end
end)

ccb.runtime.handler("dlg_act_free_merchant_teamster_chat_npc_randomize_dialogue_direction", function(ctx)
    dlg.set_global("npc_randomize_dialogue_direction", services.random.native_int(0, dlg.round_half_away(4)))
    dlg.set_var(dlg.npc(ctx), "timer_teamster_directions_recycler", services.turn())
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_11", function(ctx)
    dlg.set_global("exodii_FM_negotiation_success", 1)
    dlg.schedule_for_actor(518400, "dda:exodii_robofac.exodii_fm_updates", dlg.u(ctx))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_cannibal_gtfo_on_enter_timer_gave", function(ctx)
    local u = dlg.u(ctx); if u then dlg.schedule_for_actor(60, "dda:refugee_factions.gave_beggar_cannibal_proof", u) end
end)
