-- DDA dialogue_refugee_center
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_shared_line", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 30)
end)

ccb.runtime.handler("dlg_cond_shared_line_2", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 90)
end)

ccb.runtime.handler("dlg_cond_shared_trial", function(ctx)
    return ((H.char_need(H.npc(ctx), "thirst") > (80)) or (H.char_need(H.npc(ctx), "hunger") > (160)) or (H.char_need(H.npc(ctx), "sleepiness") > (191)) or H.creature_has_effect(H.npc(ctx), "asked_to_train", nil, nil) or (H.char_has_trait(H.npc(ctx), "HALLUCINATION") == 1) or (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true) or (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true))
end)

ccb.runtime.handler("dlg_cond_shared_trial_2", function(ctx)
    return ((H.char_need(H.npc(ctx), "thirst") > (80)) or (H.char_need(H.npc(ctx), "hunger") > (160)) or (H.char_need(H.npc(ctx), "sleepiness") > (191)) or H.creature_has_effect(H.npc(ctx), "asked_to_train", nil, nil) or (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true) or (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true))
end)

ccb.runtime.handler("dlg_cond_shared_train_npc", function(ctx)
    return ((not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) and (not (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true)) and (not (ctx:by_radio())) and (not (H.creature_has_effect(H.u(ctx), "asked_to_train", nil, nil))) and (not (H.char_has_trait(H.npc(ctx), "HALLUCINATION") == 1)))
end)

ccb.runtime.handler("dlg_cond_shared_5", function(ctx)
    return ((not (((H.char_snap(H.npc(ctx)) or {}).movement or {}).mounted == true)) and (not (H.char_has_trait(H.npc(ctx), "HALLUCINATION") == 1)))
end)

ccb.runtime.handler("dlg_cond_shared_4", function(ctx)
    return (((H.char_snap(H.npc(ctx)) or {}).movement or {}).mounted == true)
end)

ccb.runtime.handler("dlg_cond_friend", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and (not (ctx:by_radio())))
end)

ccb.runtime.handler("dlg_cond_lighthouse", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "lighthouse_ground")
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_1_trial", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "time_survivors_wait"), 1) >= 1209600)
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_5", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 0) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_ground"))
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_2", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 1) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_z1"))
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 2) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_z2"))
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_3", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 3) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_z3"))
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_4", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 4) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_z4"))
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_done", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 5) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_z5"))
end)

ccb.runtime.handler("dlg_cond_lighthouse_man_cleaning_mission_inquire", function(ctx)
    return ((H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man") == 6) and (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and H.char_at_om_location(H.npc(ctx), "lighthouse_ground"))
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_eng_lighthouse_2", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "lighthouse_z4")
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_working_line", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "time_lighthouse_wait"), 1) > 172800)
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_working_on_enter", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "time_lighthouse_wait"), 1) > 172800) and (not (H.char_has_any_trait(H.npc(ctx), { "Exp_Eng_Electrical1Fake2", "Exp_Eng_Electrical0Fake2" }))))
end)

ccb.runtime.handler("dlg_cond_eng_lighthouse_working_lighthouse_man_5", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "time_lighthouse_wait"), 1) > 172800) and ((not (H.char_has_mission(H.u(ctx), "MISSION_lighthouse_man_5"))) or H.char_has_any_trait(H.npc(ctx), { "Exp_Eng_Electrical1Fake2", "Exp_Eng_Electrical0Fake2" })))
end)

ccb.runtime.handler("dlg_cond_shared_friend_conversation", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "trust") >= 2) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_first_meeting_knows_u", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_no_2", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "value") >= 3)
end)

ccb.runtime.handler("dlg_cond_godco_2", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "value") >= 2)
end)

ccb.runtime.handler("dlg_cond_godco_no", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "anger") >= 5)
end)

ccb.runtime.handler("dlg_cond_godco_arturo_1_on_enter", function(ctx)
    return (services.random.native_probability((1), (4)) and (not (H.creature_has_effect(H.npc(ctx), "Arturo_visions_timer", nil, nil))))
end)

ccb.runtime.handler("dlg_cond_godco_arturo_1_godco_arturo_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_arturo", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_arturo_1_godco_arturo_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_arturo", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_2_godco_theresa_knit_done", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_scarf", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_2_godco_theresa_knit_done_3", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_blanket", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_2_godco_theresa_knit_done_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_quilt", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 604800))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_2_godco_theresa_cataclysm", function(ctx)
    return (((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60) and (H.npc_opinion(H.npc(ctx), "value") >= 3))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_1_godco_theresa_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_theresa", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_1_godco_theresa_anger", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_theresa", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_3", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_1", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_chloe", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_chloe", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe_godco_chloe_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_chloe", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe_idle_chat", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "told_backstory_second_attempt", ""))) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_told_backstory", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe_idle_chat_godco_chloe_sonia_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_told_about_sonia", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe_idle_chat_godco_chloe_sonia", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_told_about_sonia", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_corrie_1_godco_corrie_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_corrie", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_corrie_1_godco_corrie_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_corrie", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1_mission_list", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("in-progress" == (H.var_str("actor", H.npc(ctx), ctx, "mission_completed_godco_darryl_mission1", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_darryl", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1_godco_darryl_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_darryl", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1_darryl_building_coop", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and (H.global_var_num("darryl_building_coop") == 2) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_darryl", ""))))
end)

ccb.runtime.handler("dlg_cond_godco", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) or ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_greenwood_1_line_godco_greenwood_angry", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "anger") >= 8)
end)

ccb.runtime.handler("dlg_cond_godco_greenwood_1_godco_greenwood_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 8) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_greenwood_1_mission_list", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 8) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_greenwood", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_godco_julian_wedding_3", function(ctx)
    return (H.global_var_num("godco_julian_wedding") == 0)
end)

ccb.runtime.handler("dlg_cond_godco_godco_julian_wedding_2", function(ctx)
    return (H.global_var_num("godco_julian_wedding") == 1)
end)

ccb.runtime.handler("dlg_cond_godco_godco_julian_wedding", function(ctx)
    return (H.global_var_num("godco_julian_wedding") == 2)
end)

ccb.runtime.handler("dlg_cond_godco_felicity_2_godco_felicity_manuscript_inprogress", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_writing_manuscript"), 1) < 2592000)
end)

ccb.runtime.handler("dlg_cond_godco_felicity_2_godco_felicity_manuscript", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_writing_manuscript"), 1) >= 2592000) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_gave_u_manuscript", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_felicity_1_godco_felicity_2_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_felicity", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_felicity_1_godco_felicity_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_felicity", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_gemma_firstmeet_godco_gemma_join", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_gemma", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_godco_joinee", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_gemma_1_godco_gemma_mood", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_gemma", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_gemma_1_godco_gemma_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_gemma", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_helena_2_godco_helena_join", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_helena", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_godco_joinee", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1_godco_helena_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_helena", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1_godco_helena_angry", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))) and (H.npc_opinion(H.npc(ctx), "anger") >= 5))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1_2", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))) and (H.npc_opinion(H.npc(ctx), "anger") < 5))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", ""))) or (H.npc_opinion(H.npc(ctx), "anger") >= 5))
end)

ccb.runtime.handler("dlg_cond_godco_jane_1_godco_jane_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_jane", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_jane_1_godco_jane_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_jane", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_jeremiah_1_godco_jeremiah_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_godco_jeremiah", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_jeremiah_1_godco_jeremiah_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_godco_jeremiah", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_godco_kostas_interval", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "anger") < 5)
end)

ccb.runtime.handler("dlg_cond_godco_julian_leave_godco_julian_join", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_julian", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_godco_joinee", "")))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_julian_1_godco_julian_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_julian", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_julian_1_godco_julian_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_julian", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_katherine_1_godco_katherine_2a", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_katherine", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_godco_katherine_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_2_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_kostas", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_kostas", ""))) and H.creature_has_effect(H.npc(ctx), "godco_kostas_trade", nil, nil))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_kostas", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_angry_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_kostas", ""))) and H.creature_has_effect(H.npc(ctx), "godco_kostas_trade", nil, nil))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_8", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_tshirt", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_3", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_pants", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_7", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_jacket", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_9", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_dress", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_13", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_duster", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 345600))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_12", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_trenchcoat", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 345600))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_backpack", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 345600))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_11", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_gambeson", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 518400))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_10", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_pouches", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_6", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_leather_pants", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_4", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_cloak", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 345600))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_jacket_thick", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 345600))
end)

ccb.runtime.handler("dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_5", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_trade_u_want_body_armor", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_knitting"), 1) >= 518400))
end)

ccb.runtime.handler("dlg_cond_godco_maria_godco_maria_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_maria", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_maria_godco_maria_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_maria", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_olwen_1_godco_olwen_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_olwen", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_olwen_1_godco_olwen_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_olwen", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_russell_1_godco_russell_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_russell", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_sonia_godco_sonia_tunes", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_sonia", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_sonia_godco_sonia_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_sonia", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_tom_1_godco_tom_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_tom", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_tom_1_godco_tom_angry", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") >= 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_tom", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_zachary_godco_zachary_intro_2", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_zachary", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_godco_chef_idle_chat", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_chef", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_godco_chef_get_food", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_chef", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_godco_joinee", "")))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_godco_chef_get_food_joinee", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and (not (H.creature_has_effect(H.npc(ctx), "u_got_meal", nil, nil))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_godco_joinee", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_mission_list", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_godco_chef", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_idle_chat", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "value") >= 3) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_u_know_about_family", ""))))
end)

ccb.runtime.handler("dlg_cond_prisoner_leader_annoyed_prisoner_leader_no", function(ctx)
    return (H.char_skill(H.u(ctx), "survival") >= 2)
end)

ccb.runtime.handler("dlg_cond_shared_line_npc_randomize_dialogue_direction", function(ctx)
    return (H.global_var_num("npc_randomize_dialogue_direction") == 0)
end)

ccb.runtime.handler("dlg_cond_shared_no_npc_randomize_dialogue_direction", function(ctx)
    return (H.global_var_num("npc_randomize_dialogue_direction") == 1)
end)

ccb.runtime.handler("dlg_cond_shared_no_npc_randomize_dialogue_direction_3", function(ctx)
    return (H.global_var_num("npc_randomize_dialogue_direction") == 2)
end)

ccb.runtime.handler("dlg_cond_shared_no_npc_randomize_dialogue_direction_2", function(ctx)
    return (H.global_var_num("npc_randomize_dialogue_direction") == 3)
end)

ccb.runtime.handler("dlg_cond_refugee_beggar", function(ctx)
    return (not (services.camps.has_player_owned_camp().value == true))
end)

ccb.runtime.handler("dlg_cond_refugee_beggar_1_refugee_beggar_1_recruit1", function(ctx)
    return ((services.camps.has_player_owned_camp().value == true) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_recruit_reena_recruited", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee_beggar_3_refugee_beggar_3_recruit1", function(ctx)
    return ((services.camps.has_player_owned_camp().value == true) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_recruit_luo_recruited", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee", function(ctx)
    return (services.camps.has_player_owned_camp().value == true)
end)

ccb.runtime.handler("dlg_cond_refugee_aleesha_1_firstmeet_line", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 265)
end)

ccb.runtime.handler("dlg_cond_refugee_aleesha_1_firstmeet_yes", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 630)
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age_3", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "PRETTY") == 1) or (H.char_has_trait(H.u(ctx), "BEAUTIFUL") == 1) or (H.char_has_trait(H.u(ctx), "BEAUTIFUL2") == 1) or (H.char_has_trait(H.u(ctx), "BEAUTIFUL3") == 1)) and H.creature_has_effect(H.npc(ctx), "Alonso_pants_restored", nil, nil) and (H.char_age(H.u(ctx)) >= 18) and H.char_has_item(H.u(ctx), "condom"))
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age_2", function(ctx)
    return ((not (H.char_has_trait(H.u(ctx), "PRETTY") == 1)) and (not (H.char_has_trait(H.u(ctx), "BEAUTIFUL") == 1)) and (not (H.char_has_trait(H.u(ctx), "BEAUTIFUL2") == 1)) and (not (H.char_has_trait(H.u(ctx), "BEAUTIFUL3") == 1)) and (not (H.char_has_trait(H.u(ctx), "UGLY") == 1)) and (not (H.char_has_trait(H.u(ctx), "DEFORMED") == 1)) and (not (H.char_has_trait(H.u(ctx), "DEFORMED2") == 1)) and (not (H.char_has_trait(H.u(ctx), "DEFORMED3") == 1)) and H.creature_has_effect(H.npc(ctx), "Alonso_pants_restored", nil, nil) and (H.char_age(H.u(ctx)) >= 18) and H.char_has_item(H.u(ctx), "condom"))
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age_4", function(ctx)
    return (((H.char_has_trait(H.u(ctx), "UGLY") == 1) or (H.char_has_trait(H.u(ctx), "DEFORMED") == 1) or (H.char_has_trait(H.u(ctx), "DEFORMED2") == 1) or (H.char_has_trait(H.u(ctx), "DEFORMED3") == 1)) and H.creature_has_effect(H.npc(ctx), "Alonso_pants_restored", nil, nil) and (H.char_age(H.u(ctx)) >= 18) and H.char_has_item(H.u(ctx), "condom"))
end)

ccb.runtime.handler("dlg_cond_refugee_alonso_2_char_age", function(ctx)
    return (H.char_age(H.u(ctx)) < 18)
end)

ccb.runtime.handler("dlg_cond_refugee_boris_2_refugee_boris_cleanup", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_REFUGEE_Boris_CLEANUP") and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "mission_Boris_mission_1_cleanup_asked", "")))) and (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1") == 2))
end)

ccb.runtime.handler("dlg_cond_refugee_boris_2_refugee_boris_cleanup_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_REFUGEE_Boris_CLEANUP") and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "mission_Boris_mission_1_cleanup_asked", "")))) and (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1") == 3))
end)

ccb.runtime.handler("dlg_cond_refugee_boris_2_refugee_boris_cleanup_3", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_REFUGEE_Boris_CLEANUP") and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "mission_Boris_mission_1_cleanup_asked", "")))) and (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1") == 4))
end)

ccb.runtime.handler("dlg_cond_refugee_boris_2_refugee_boris_teach", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_completed_Boris_mission_2", ""))) and (H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Boris_teach"), 1) > 86400))
end)

ccb.runtime.handler("dlg_cond_dinodave_1_dinodave_gift_given", function(ctx)
    return (("in_progress" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_dave_u_cardboard_gift", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_dave_creating_gift"), 1) > 86400))
end)

ccb.runtime.handler("dlg_cond_refugee_draco_1a_refugee_draco_2", function(ctx)
    return ((H.var_num(H.u(ctx), "general_meeting_Draco_Dune_convo_depth") ~= 3) and (H.var_num(H.u(ctx), "general_meeting_Draco_Dune_convo_depth") ~= 7))
end)

ccb.runtime.handler("dlg_cond_refugee_draco_1a_refugee_draco_5a", function(ctx)
    return (H.var_num(H.u(ctx), "general_meeting_Draco_Dune_convo_depth") == 3)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_1a_refugee_draco_7", function(ctx)
    return (H.var_num(H.u(ctx), "general_meeting_Draco_Dune_convo_depth") == 7)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge_4", function(ctx)
    return (H.char_dodge(H.u(ctx)) < 1)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge_3", function(ctx)
    return (H.char_dodge(H.u(ctx)) < 6)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge_6", function(ctx)
    return (H.char_dodge(H.u(ctx)) < 10)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge_2", function(ctx)
    return (H.char_dodge(H.u(ctx)) < 15)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge", function(ctx)
    return (H.char_dodge(H.u(ctx)) < 20)
end)

ccb.runtime.handler("dlg_cond_refugee_draco_dance_char_dodge_5", function(ctx)
    return (H.char_dodge(H.u(ctx)) > 20)
end)

ccb.runtime.handler("dlg_cond_refugee_fatima_teach_2", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Fatima_barter_fail"), 1) > 86400) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "barter_flag_Fatima_barter_success", "")))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_flag_Fatima_Mission1", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee_fatima_teach", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Fatima_barter_fail"), 1) > 86400) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "barter_flag_Fatima_barter_success", "")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_flag_Fatima_Mission1", ""))))
end)

ccb.runtime.handler("dlg_cond_refugee_joined_2", function(ctx)
    return (H.var_num(H.u(ctx), "counter_refugee_center_refugee_happiness") >= 7)
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_2_refugee_jenny_teach2", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Jenny_teach"), 1) > 86400) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knowledge_flag_Jenny_teach", ""))))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_background1_refugee_jenny_teach1", function(ctx)
    return ((H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Jenny_teach"), 1) > 86400) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knowledge_flag_Jenny_teach", "")))))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_teach1_refugee_jenny_teach2", function(ctx)
    return ((H.char_skill(H.u(ctx), "computer") >= 2) or (H.char_skill(H.u(ctx), "electronics") >= 2) or (H.char_skill(H.u(ctx), "mechanics") >= 2))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_teach1_refugee_jenny_teach2_sorry", function(ctx)
    return ((H.char_skill(H.u(ctx), "computer") < 2) and (H.char_skill(H.u(ctx), "electronics") < 2) and (H.char_skill(H.u(ctx), "mechanics") < 2))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_teach1", function(ctx)
    return ((H.char_skill(H.u(ctx), "computer") < 2) and (H.char_skill(H.u(ctx), "electronics") < 2) and (H.char_skill(H.u(ctx), "mechanics") < 2) and (H.char_stat(H.u(ctx), "intelligence") >= (10)))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_p_no_mission_list", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60)
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_project1_refugee_jenny_get_pneumatics", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_REFUGEE_Jenny_GET_PNEUMATICS"))) and (not ("mission_complete" == (H.var_str("actor", H.u(ctx), ctx, "Jenny_pneumatics", "")))) and ((services.time.calendar().now.turns_since_cataclysm / 86400) < 60))
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_project3_line", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Jenny_project_timer"), 1) >= 604800)
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_project3_yes", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "timer_flag_Jenny_project_timer"), 1) >= 1209600)
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_yes", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 120)
end)

ccb.runtime.handler("dlg_cond_refugee_jenny_refugees2_others_line", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 80)
end)

ccb.runtime.handler("dlg_cond_refugee_line", function(ctx)
    return (H.var_num(H.u(ctx), "counter_refugee_center_refugee_happiness") >= 5)
end)

ccb.runtime.handler("dlg_cond_refugee_rhyzaea_situation_line", function(ctx)
    return (H.var_num(H.u(ctx), "counter_refugee_center_refugee_happiness") >= 1)
end)

ccb.runtime.handler("dlg_cond_refugee_rhyzaea_situation_yes", function(ctx)
    return (H.var_num(H.u(ctx), "counter_refugee_center_refugee_happiness") >= 3)
end)

ccb.runtime.handler("dlg_cond_refugee_joined", function(ctx)
    return (H.var_num(H.u(ctx), "counter_refugee_center_refugee_happiness") >= 6)
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_directions_no_npc_randomize_dialogue", function(ctx)
    return (H.global_var_num("npc_randomize_dialogue_direction") == 4)
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue_3", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (not (H.char_has_mission(H.u(ctx), "directions_isherwood"))))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue_2", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 2) and (not (H.char_has_mission(H.u(ctx), "directions_hub01"))))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue_4", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 3) and (not (H.char_has_mission(H.u(ctx), "directions_exodii"))))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_directions_npc_randomize_dialogue", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 4) and (not (H.char_has_mission(H.u(ctx), "directions_artisans"))))
end)

ccb.runtime.handler("dlg_cond_science_rep_fm_exodii_autodoc_placed", function(ctx)
    return ((H.global_var_num("FM_exodii_autodoc_placed") == 1) and ((H.char_has_trait(H.u(ctx), "CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "NL_CBM_Interface") == 1) or (H.char_has_trait(H.u(ctx), "Hub01_CBM_Interface") == 1)))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants", function(ctx)
    return (H.global_var_num("free_merchants_hub_trade_route") == 1)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_trial", function(ctx)
    return (H.faction_food("free_merchants", "human_flesh_vitamin") < 1)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_talk_exodii_fm_negotiation_failed_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS") and H.char_has_item(H.u(ctx), "exodii_portable_tv") and (H.global_var_num("exodii_FM_negotiation_failed") ~= 1) and (H.global_var_num("exodii_FM_negotiation_success") ~= 1))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_talk_exodii_fm_negotiation_failed", function(ctx)
    return (H.char_has_mission(H.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS") and (not (H.char_has_item(H.u(ctx), "exodii_portable_tv"))) and (H.global_var_num("exodii_FM_negotiation_failed") ~= 1) and (H.global_var_num("exodii_FM_negotiation_success") ~= 1))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_beggars_free_merchants_merchant", function(ctx)
    return (H.char_skill(H.u(ctx), "speech") >= 1)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_beggarsrecruited_reward_joined", function(ctx)
    return H.follower_present(H.npc(ctx), "NC_BEGGAR_3")
end)

ccb.runtime.handler("dlg_cond_arsonist_arsonist_mutation", function(ctx)
    return H.npc_has_visible_trait(H.npc(ctx), H.u(ctx), "FELINE_EARS")
end)

ccb.runtime.handler("dlg_cond_rc_survivor_tips_npc_randomize_dialogue_direction_3", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (not ("lapin" == (H.var_str("actor", H.u(ctx), ctx, "teamster_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_rc_survivor_tips_npc_randomize_dialogue_direction_2", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 2) and (not ("isherwood" == (H.var_str("actor", H.u(ctx), ctx, "teamster_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_rc_survivor_tips_npc_randomize_dialogue_direction", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 3) and (not ("exodii" == (H.var_str("actor", H.u(ctx), ctx, "teamster_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_act_lighthouse_man_1_success_lighthouse_man_survivors_yes", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "time_survivors_wait", services.turn())
end)

ccb.runtime.handler("dlg_act_lighthouse_man_cleaning", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "count_cleaning_lighthouse_man", (H.var_num(H.npc(ctx), "count_cleaning_lighthouse_man")) + 1)
end)

ccb.runtime.handler("dlg_act_eng_lighthouse_2", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "time_lighthouse_wait", services.turn())
end)

ccb.runtime.handler("dlg_act_shared_success_agree_follow", function(ctx)
    H.lose_trait(H.npc(ctx), "RETURN_TO_START_POS")
    H.lose_trait(H.npc(ctx), "NO_BASH")
    H.lose_trait(H.npc(ctx), "IGNORE_SOUND")
end)

ccb.runtime.handler("dlg_act_godco_chef_on_enter", function(ctx)
    local _n120 = H.npc(ctx)
    if _n120 then services.npcs.modify_opinion(_n120, { value = 1 }) end
end)

ccb.runtime.handler("dlg_act_godco_theresa_2_godco_theresa_knit_done", function(ctx)
    H.receive_item(H.u(ctx), "long_knit_scarf", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_on_enter_godco_theresa_knit_done", function(ctx)
    H.receive_item(H.u(ctx), "blanket", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_theresa_2_godco_theresa_knit_done_2", function(ctx)
    H.receive_item(H.u(ctx), "quilt", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_godco_maria_tailor_start", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_trade_knitting", services.turn())
end)

ccb.runtime.handler("dlg_act_godco_theresa_knit_something", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_knitting", services.turn())
end)

ccb.runtime.handler("dlg_act_godco_corrie_result_rewardicon1_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "jerky", 5, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade_eggs_godco_darryl_1", function(ctx)
    H.receive_item(H.u(ctx), "egg_chicken", 12, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_4", function(ctx)
    H.receive_item(H.u(ctx), "seed_cucumber", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_8", function(ctx)
    H.receive_item(H.u(ctx), "seed_barley", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_7", function(ctx)
    H.receive_item(H.u(ctx), "seed_blackberries", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_6", function(ctx)
    H.receive_item(H.u(ctx), "seed_carrot", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_2", function(ctx)
    H.receive_item(H.u(ctx), "seed_buckwheat", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_5", function(ctx)
    H.receive_item(H.u(ctx), "seed_cranberries", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2", function(ctx)
    H.receive_item(H.u(ctx), "seed_oats", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_3", function(ctx)
    H.receive_item(H.u(ctx), "seed_sugar_beet", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_darryl_trade2_success", function(ctx)
    H.receive_item(H.u(ctx), "seed_potato_raw", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_felicity_manuscript_godco_felicity_3", function(ctx)
    H.receive_item(H.u(ctx), "book_fict_soft_docu_AWT", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_helena_machineicon", function(ctx)
    H.receive_item(H.u(ctx), "icon", 25, nil)
end)

ccb.runtime.handler("dlg_act_godco_helena_tell_freemerch", function(ctx)
    H.receive_item(H.u(ctx), "icon", 5, nil)
    H.assign_activity(H.u(ctx), "ACT_WAIT_NPC", 1800)
end)

ccb.runtime.handler("dlg_act_godco_jeremiah_dnd", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_GENERIC_GAME", 2700)
end)

ccb.runtime.handler("dlg_act_godco_jeremiah_kostas_convinced", function(ctx)
    H.receive_item(H.u(ctx), "icon", 4, nil)
end)

ccb.runtime.handler("dlg_act_godco_julian_join_godco_julian_joinee", function(ctx)
    local _u121, _n122 = H.u(ctx), H.npc(ctx)
    if _u121 and _n122 then services.characters.set_faction_relationship(_u121, _n122, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_godco_katherine_angry_pressed_on_enter", function(ctx)
    local _n123 = H.npc(ctx)
    if _n123 then services.npcs.modify_opinion(_n123, { anger = 1 }) end
end)

ccb.runtime.handler("dlg_act_godco_kostas_2_godco_kostas_tea_2", function(ctx)
    H.learn_recipe(H.u(ctx), "pine_tea")
    ccb.presentation.notice(ctx:expand_text(services.translate("You learn how to craft pine tea.")))
    H.receive_item(H.u(ctx), "pine_tea", 1, "bottle_plastic")
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done", function(ctx)
    H.receive_item(H.u(ctx), "tshirt", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_2", function(ctx)
    H.receive_item(H.u(ctx), "pants", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_13", function(ctx)
    H.receive_item(H.u(ctx), "jacket_leather", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_4", function(ctx)
    H.receive_item(H.u(ctx), "dress", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_7", function(ctx)
    H.receive_item(H.u(ctx), "duster", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_8", function(ctx)
    H.receive_item(H.u(ctx), "trenchcoat", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_3", function(ctx)
    H.receive_item(H.u(ctx), "backpack", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_10", function(ctx)
    H.receive_item(H.u(ctx), "gambeson", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_12", function(ctx)
    H.receive_item(H.u(ctx), "leather_pouch", 4, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_5", function(ctx)
    H.receive_item(H.u(ctx), "pants_leather", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_11", function(ctx)
    H.receive_item(H.u(ctx), "cloak_leather", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_9", function(ctx)
    H.receive_item(H.u(ctx), "leather_police_jacket", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_6", function(ctx)
    H.receive_item(H.u(ctx), "armor_larmor", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_russell_trade2_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "meat_smoked", 3, nil)
end)

ccb.runtime.handler("dlg_act_godco_sonia_play_for_u", function(ctx)
    H.assign_activity(H.u(ctx), "ACT_GENERIC_EOC", 240)
    H.add_morale(H.u(ctx), "morale_feeling_good", 20, 20, 600, 600)
end)

ccb.runtime.handler("dlg_act_godco_chef_get_food_joinee_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "macaroni_helper", 1, "can_food")
    H.receive_item(H.u(ctx), "toast", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_guard_food_bribe_fail_on_enter", function(ctx)
    local _n124 = H.npc(ctx)
    if _n124 then services.npcs.modify_opinion(_n124, { anger = 1 }) end
end)

ccb.runtime.handler("dlg_act_godco_guard_food_intimidate_success_on_enter", function(ctx)
    local _n125 = H.npc(ctx)
    if _n125 then services.npcs.modify_opinion(_n125, { anger = 2 }) end
end)

ccb.runtime.handler("dlg_act_godco_guard_food", function(ctx)
    H.receive_item(H.u(ctx), "can_beans", 1, "can_medium")
    H.receive_item(H.u(ctx), "water_clean", 2, "bottle_plastic")
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_time", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_trade_fixing_records", services.turn())
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_intimsuccess", function(ctx)
    H.receive_item(H.u(ctx), "godcotrader_accounting_records_dirty", 1, nil)
end)

ccb.runtime.handler("dlg_act_caravan_merchant_predatory_pricegouge_win", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 50, nil)
end)

ccb.runtime.handler("dlg_act_shared", function(ctx)
    H.receive_item(H.u(ctx), "trade_writ", 1, nil)
end)

ccb.runtime.handler("dlg_act_refugee_beggar_2_permission_on_enter", function(ctx)
    local _a148 = H.npc(ctx)
    local _pos147 = H.get_tripoint_var("global", nil, ctx, "dave_castle")
    if _a148 and _pos147 then services.relocation.teleport_character(_a148, _pos147, nil) end
end)

ccb.runtime.handler("dlg_act_refugee_alonso_calledout2_refugee_alonso_calledout3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "counter_refugee_center_refugee_happiness", (H.var_num(H.u(ctx), "counter_refugee_center_refugee_happiness")) + 1)
end)

ccb.runtime.handler("dlg_act_refugee_alonso_pretty_action_on_enter", function(ctx)
    H.add_morale(H.u(ctx), "morale_feeling_good", 20, 30, 420, 360)
    H.consume_item(H.u(ctx), "condom", 1, 0)
end)

ccb.runtime.handler("dlg_act_refugee_alonso_normal_action_on_enter", function(ctx)
    H.add_morale(H.u(ctx), "morale_feeling_good", 20, 30, 360, 300)
    H.consume_item(H.u(ctx), "condom", 1, 0)
end)

ccb.runtime.handler("dlg_act_refugee_alonso_ugly_action_on_enter", function(ctx)
    H.add_morale(H.u(ctx), "morale_feeling_good", 20, 30, 300, 240)
    H.consume_item(H.u(ctx), "condom", 1, 0)
end)

ccb.runtime.handler("dlg_act_refugee_boris_teach_on_enter", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_flag_Boris_teach", services.turn())
end)

ccb.runtime.handler("dlg_act_refugee_boris_makedowith2_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mission_cleanup_promises_Boris_mission_1", (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (3))
    H.assign_activity(H.u(ctx), "ACT_GENERIC_EOC", 18000)
end)

ccb.runtime.handler("dlg_act_refugee_boris_makedowith3_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mission_cleanup_promises_Boris_mission_1", (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (2))
    H.assign_activity(H.u(ctx), "ACT_GENERIC_EOC", 14400)
end)

ccb.runtime.handler("dlg_act_shared_on_enter_free_merchants_merchant_boriscleanup1", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mission_cleanup_promises_Boris_mission_1", (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + 1)
end)

ccb.runtime.handler("dlg_act_refugee_dana_background_baking_refugee_dana_background_baking2", function(ctx)
    H.receive_item(H.u(ctx), "sourdough_bread", 1, nil)
end)

ccb.runtime.handler("dlg_act_refugee_dana_background_baking_refugee_dana_background_baking2_2", function(ctx)
    H.receive_item(H.u(ctx), "Dana_sourdough_bread", 1, nil)
end)

ccb.runtime.handler("dlg_act_dinodave_roof_dinodave_cardboard", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_dave_creating_gift", services.turn())
end)

ccb.runtime.handler("dlg_act_dinodave_gift_given_dinodave_gift_bye", function(ctx)
    H.receive_item(H.u(ctx), "recipe_dave_manual", 1, nil)
    H.receive_item(H.u(ctx), "badge_cardboard", 1, nil)
end)

ccb.runtime.handler("dlg_act_refugee_draco", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "general_meeting_Draco_Dune_convo_depth", 3)
end)

ccb.runtime.handler("dlg_act_refugee_draco_7_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "general_meeting_Draco_Dune_convo_depth", 7)
end)

ccb.runtime.handler("dlg_act_refugee_draco_10_approve_refugee_draco_10_sold_2", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 4, nil)
end)

ccb.runtime.handler("dlg_act_refugee_draco_10_approve_refugee_draco_10_sold", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 6, nil)
end)

ccb.runtime.handler("dlg_act_refugee_fatima_teach_nobarter_on_enter", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_flag_Fatima_barter_fail", services.turn())
end)

ccb.runtime.handler("dlg_act_refugee_guneet_help_on_enter", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_flag_Guneet_ideas", services.turn())
end)

ccb.runtime.handler("dlg_act_refugee_jenny_teach2_on_enter", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_flag_Jenny_teach", services.turn())
end)

ccb.runtime.handler("dlg_act_refugee_vanessa_haircut_2", function(ctx)
    H.lose_trait(H.u(ctx), "natural_hair_growth")
end)

ccb.runtime.handler("dlg_act_refugee_vanessa_haircut", function(ctx)
    H.lose_trait(H.u(ctx), "natural_beard_growth")
end)

ccb.runtime.handler("dlg_act_evac_guard3_hide2_success_faction_hells_raiders_2", function(ctx)
    local _n149 = H.npc(ctx)
    local _fac150 = H.safe_id("faction", "hells_raiders")
    if _n149 and _fac150 then services.npcs.set_faction(_n149, _fac150) end
end)

ccb.runtime.handler("dlg_act_evac_guard3_hide2_success_faction_hells_raiders", function(ctx)
    local _n151 = H.npc(ctx)
    local _fac152 = H.safe_id("faction", "hells_raiders")
    if _n151 and _fac152 then services.npcs.set_faction(_n151, _fac152) end
end)

ccb.runtime.handler("dlg_act_free_merchant_teamster_godco_trader_mission_success_freemerch", function(ctx)
    H.set_var("global", nil, ctx, "freemerch_godco_trader_investigated", 1)
end)

ccb.runtime.handler("dlg_act_free_merchant_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 20, nil)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants", function(ctx)
    H.set_var("global", nil, ctx, "exodii_FM_balance", 0)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_3", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You succeed in antagonizing both parties.")))
    H.set_var("global", nil, ctx, "exodii_FM_antagonized", (H.global_var_num("exodii_FM_antagonized")) + (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_5", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You fail to antagonize them.")))
    H.set_var("global", nil, ctx, "exodii_FM_annoyed", (H.global_var_num("exodii_FM_annoyed")) + (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_4", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You feel that the deal favors the Exodii a bit more.")))
    H.set_var("global", nil, ctx, "exodii_FM_balance", (H.global_var_num("exodii_FM_balance")) - (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_7", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Your attempts at swaying the negotiation annoys both parties.")))
    if services.random.native_probability(1, (2)) then
        H.set_var("global", nil, ctx, "exodii_FM_antagonized", (H.global_var_num("exodii_FM_antagonized")) + (1))
    end
    H.set_var("global", nil, ctx, "exodii_FM_annoyed", (H.global_var_num("exodii_FM_annoyed")) + (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_9", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You feel that the deal favors the Free Merchants a bit more.")))
    H.set_var("global", nil, ctx, "exodii_FM_balance", (H.global_var_num("exodii_FM_balance")) + (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_10", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Your fail to antagonize them.")))
    H.set_var("global", nil, ctx, "exodii_FM_annoyed", (H.global_var_num("exodii_FM_annoyed")) + (1))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_2", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Rubik agrees to selling the Free Merchants a medical robot.  You feel that the deal favors the Free Merchants a bit more.")))
    H.set_var("global", nil, ctx, "exodii_FM_balance", (H.global_var_num("exodii_FM_balance")) - (1))
    H.set_var("global", nil, ctx, "exodii_FM_autodoc", 1)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_8", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("Rubik agrees that the Free Merchants can take over a nearby Exodii warehouse.  You feel that the deal favors the Free Merchants a bit more.")))
    H.set_var("global", nil, ctx, "exodii_FM_balance", (H.global_var_num("exodii_FM_balance")) + (1))
    H.set_var("global", nil, ctx, "exodii_FM_butte_building", 1)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_6", function(ctx)
    local _n153, _u154 = H.npc(ctx), H.u(ctx)
    if _n153 and _u154 then services.trade.pay(_n153, _u154, -10000) end
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_boriscleanup_free_merchants_merchant", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 5, 0)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_boriscleanup_free_merchants_merchant_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mission_cleanup_promises_Boris_mission_1", (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (3))
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_boriscleanup_free_merchants_merchant_2", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 10, 0)
end)

ccb.runtime.handler("dlg_act_old_guard_rep_mission_3_predone_old_guard_rep_exodii_2", function(ctx)
    H.receive_item(H.u(ctx), "antibiotics", 1, nil)
end)

ccb.runtime.handler("dlg_act_old_guard_rep_accept_boris_mission_1_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mission_cleanup_promises_Boris_mission_1", (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (2))
end)

ccb.runtime.handler("dlg_act_scavenger_merc_hire_scavenger_merc_hire_success", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 750, 0)
end)

ccb.runtime.handler("dlg_act_rc_survivor_1_on_enter_npc_randomize_dialogue_direction", function(ctx)
    H.set_var("global", nil, ctx, "npc_randomize_dialogue_direction", services.random.native_int(0, H.round_half_away(3)))
end)

ccb.runtime.handler("dlg_act_npc_scrap_trader_home_stay_npc_scrap_trader_intro", function(ctx)
    local _u181, _n182 = H.u(ctx), H.npc(ctx)
    if _u181 and _n182 then services.characters.set_faction_relationship(_u181, _n182, "share public goods", true) end
end)

ccb.runtime.handler("dlg_cond_godco_guard_food_no", function(ctx)
    return (H.npc_mood_read(H.u(ctx), "anger") >= 5)
end)

ccb.runtime.handler("dlg_cond_godco_guard_food_2", function(ctx)
    return ((H.npc_mood_read(H.u(ctx), "anger") < 5) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "general_meeting_u_met_food_guard", ""))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_guard_food", function(ctx)
    return ((H.npc_mood_read(H.u(ctx), "anger") >= 5) or ("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_cond_caravan_guard_predatory", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "timer_trade_fixing_records"), 1) >= 172800)
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_free_merchant_teamster_directions", function(ctx)
    return ((not H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "timer_teamster_directions_recycler") and 1 or 0))) or (H.time_since(H.var_num_opt(H.npc(ctx), "timer_teamster_directions_recycler"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_godco_freemerch_representative_3", function(ctx)
    return ((H.global_var_num("godco_freemerch_representative_dead") ~= 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_trade_u_think_suspicious_price", ""))) and (not (H.char_has_mission(H.u(ctx), "MISSION_INVESTIGATE_TRADER"))))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_godco_freemerch_representative", function(ctx)
    return ((H.global_var_num("godco_freemerch_representative_dead") ~= 1) and H.char_has_mission(H.u(ctx), "MISSION_INVESTIGATE_TRADER") and H.char_has_item(H.u(ctx), "godcotrader_accounting_records_dirty"))
end)

ccb.runtime.handler("dlg_cond_free_merchant_teamster_chat_godco_freemerch_representative_2", function(ctx)
    return ((H.global_var_num("godco_freemerch_representative_dead") ~= 1) and H.char_has_mission(H.u(ctx), "MISSION_INVESTIGATE_TRADER") and H.char_has_item(H.u(ctx), "godcotrader_accounting_records_clean"))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_6", function(ctx)
    return (H.global_var_num("exodii_FM_antagonized") >= 5)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_2", function(ctx)
    return (H.global_var_num("exodii_FM_annoyed") >= 3)
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_5", function(ctx)
    return ((not (H.global_var_num("exodii_FM_antagonized") >= 5)) and (H.global_var_num("exodii_FM_annoyed") >= 3))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_4", function(ctx)
    return ((not (H.global_var_num("exodii_FM_antagonized") >= 5)) and (not (H.global_var_num("exodii_FM_annoyed") >= 3)) and (H.global_var_num("exodii_FM_balance") <= 0))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_exodii_mission_meet_free_merchants_3", function(ctx)
    return ((not (H.global_var_num("exodii_FM_antagonized") >= 5)) and (not (H.global_var_num("exodii_FM_annoyed") >= 3)) and (H.global_var_num("exodii_FM_balance") > 0))
end)

ccb.runtime.handler("dlg_cond_free_merchants_merchant_trial_2", function(ctx)
    return (H.faction_food("free_merchants", "human_flesh_vitamin") < 1)
end)

ccb.runtime.handler("dlg_act_godco_guard_food_on_enter_godco_eddie_canning_mission_add", function(ctx)
    H.run_eoc("GODCO_EDDIE_CANNING_MISSION_ADD", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_five_godcotrader_accounting", function(ctx)
    local _n69, _u70 = H.npc(ctx), H.u(ctx)
    if _n69 and _u70 then
        local _pay71 = services.trade.pay(_n69, _u70, 15000)
        if _pay71.ok and _pay71.value == true then
            H.receive_item(_u70, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_twenty_win_godcotrader", function(ctx)
    local _n72, _u73 = H.npc(ctx), H.u(ctx)
    if _n72 and _u73 then
        local _pay74 = services.trade.pay(_n72, _u73, 2000)
        if _pay74.ok and _pay74.value == true then
            H.receive_item(_u73, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_twenty_fail_godcotrader", function(ctx)
    local _n75, _u76 = H.npc(ctx), H.u(ctx)
    if _n75 and _u76 then
        local _pay77 = services.trade.pay(_n75, _u76, 15000)
        if _pay77.ok and _pay77.value == true then
            H.receive_item(_u76, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_fifty_win_godcotrader", function(ctx)
    local _n78, _u79 = H.npc(ctx), H.u(ctx)
    if _n78 and _u79 then
        local _pay80 = services.trade.pay(_n78, _u79, 5000)
        if _pay80.ok and _pay80.value == true then
            H.receive_item(_u79, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_records_fifty_fail_godcotrader", function(ctx)
    local _n81, _u82 = H.npc(ctx), H.u(ctx)
    if _n81 and _u82 then
        local _pay83 = services.trade.pay(_n81, _u82, 15000)
        if _pay83.ok and _pay83.value == true then
            H.receive_item(_u82, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_godcotrader_accounting_records_dirty", function(ctx)
    local _n84, _u85 = H.npc(ctx), H.u(ctx)
    if _n84 and _u85 then
        local _pay86 = services.trade.pay(_n84, _u85, 2000)
        if _pay86.ok and _pay86.value == true then
            H.receive_item(_u85, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_godcotrader_accounting_records_dirty_3", function(ctx)
    local _n87, _u88 = H.npc(ctx), H.u(ctx)
    if _n87 and _u88 then
        local _pay89 = services.trade.pay(_n87, _u88, 5000)
        if _pay89.ok and _pay89.value == true then
            H.receive_item(_u88, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory_godcotrader_accounting_records_dirty_2", function(ctx)
    local _n90, _u91 = H.npc(ctx), H.u(ctx)
    if _n90 and _u91 then
        local _pay92 = services.trade.pay(_n90, _u91, 15000)
        if _pay92.ok and _pay92.value == true then
            H.receive_item(_u91, "godcotrader_accounting_records_dirty", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_caravan_guard_predatory", function(ctx)
    H.eoc_spawn_item(H.u(ctx), "godcotrader_accounting_records_clean", 1, false, false, nil)
end)

ccb.runtime.handler("dlg_act_shared_exodii_mission_wh_directions_chance", function(ctx)
    H.run_eoc("EOC_exodii_mission_wh_directions_chance", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_refugee_beggar_on_enter_beggar_test_if_food_cannibal", function(ctx)
    H.run_eoc("EOC_BEGGAR_TEST_IF_FOOD_CANNIBAL", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_refugee_pablo_tacoma2_on_enter_travel_time_timer_nunez_travel", function(ctx)
    local u = H.u(ctx)
    local npc = H.npc(ctx)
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
    H.set_var("global", nil, ctx, "npc_randomize_dialogue_direction", services.random.native_int(0, H.round_half_away(4)))
    H.set_var("actor", H.npc(ctx), ctx, "timer_teamster_directions_recycler", services.turn())
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_12", function(ctx)
    H.set_var("global", nil, ctx, "exodii_FM_negotiation_failed", 1)
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_11", function(ctx)
    H.set_var("global", nil, ctx, "exodii_FM_negotiation_success", 1)
    H.schedule_eoc(518400, "eoc:EOC_EXODII_FM_UPDATES")
end)

ccb.runtime.handler("dlg_act_free_merchants_merchant_cannibal_gtfo_on_enter_timer_gave", function(ctx)
    H.schedule_eoc(60, "eoc:EOC_GAVE_BEGGAR_CANNIBAL_PROOF")
end)
