local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_lighthouse_man_1_trial", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "time_survivors_wait"), 1) >= 1209600)
end)

local FACTION_GROUP_1 = {
    { "dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_5", 0, "lighthouse_ground" },
    { "dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_2", 1, "lighthouse_z1" },
    { "dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned", 2, "lighthouse_z2" },
    { "dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_3", 3, "lighthouse_z3" },
    { "dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_4", 4, "lighthouse_z4" },
    { "dlg_cond_lighthouse_man_cleaning_lighthouse_man_cleaned_done", 5, "lighthouse_z5" },
    { "dlg_cond_lighthouse_man_cleaning_mission_inquire", 6, "lighthouse_ground" },
}
for _, entry in ipairs(FACTION_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.var_num(dlg.npc(ctx), "count_cleaning_lighthouse_man") == entry[2]) and (((dlg.char_snap(dlg.u(ctx)) or {}).environment or {}).safe_space == true) and dlg.at_om_location(dlg.npc(ctx), entry[3]))
    end)
end

local FACTION_GROUP_2 = {
    { "dlg_cond_godco_no_2", "value", 3 },
    { "dlg_cond_godco_2", "value", 2 },
    { "dlg_cond_godco_no", "anger", 5 },
    { "dlg_cond_godco_greenwood_1_line_godco_greenwood_angry", "anger", 8 },
}
for _, entry in ipairs(FACTION_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.npc_opinion(dlg.npc(ctx), entry[2]) >= entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_godco_arturo_1_on_enter", function(ctx)
    return (services.random.native_probability((1), (4)) and (not (dlg.has_effect(dlg.npc(ctx), "Arturo_visions_timer", nil, nil))))
end)

ccb.runtime.handler("dlg_cond_godco_arturo_1_godco_arturo_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_arturo", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_arturo_1_godco_arturo_angry", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_arturo", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

local FACTION_GROUP_3 = {
    { "dlg_cond_godco_theresa_2_godco_theresa_knit_done", "general_trade_u_want_scarf", 86400 },
    { "dlg_cond_godco_theresa_2_godco_theresa_knit_done_3", "general_trade_u_want_blanket", 172800 },
    { "dlg_cond_godco_theresa_2_godco_theresa_knit_done_2", "general_trade_u_want_quilt", 604800 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_8", "general_trade_u_want_tshirt", 86400 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_3", "general_trade_u_want_pants", 86400 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_7", "general_trade_u_want_jacket", 86400 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_9", "general_trade_u_want_dress", 86400 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_13", "general_trade_u_want_duster", 345600 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_12", "general_trade_u_want_trenchcoat", 345600 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_2", "general_trade_u_want_backpack", 345600 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_11", "general_trade_u_want_gambeson", 518400 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_10", "general_trade_u_want_pouches", 172800 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_6", "general_trade_u_want_leather_pants", 172800 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_4", "general_trade_u_want_cloak", 345600 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done", "general_trade_u_want_jacket_thick", 345600 },
    { "dlg_cond_godco_maria_retrieve_order_godco_maria_tailor_done_5", "general_trade_u_want_body_armor", 518400 },
}
for _, entry in ipairs(FACTION_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (("yes" == (dlg.var_str(dlg.npc(ctx), entry[2], ""))) and (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_trade_knitting"), 1) >= entry[3]))
    end)
end

ccb.runtime.handler("dlg_cond_godco_theresa_2_godco_theresa_cataclysm", function(ctx)
    return (((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60) and (dlg.npc_opinion(dlg.npc(ctx), "value") >= 3))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_1_godco_theresa_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_theresa", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_theresa_1_godco_theresa_anger", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_theresa", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_3", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

local FACTION_GROUP_4 = {
    { "dlg_cond_godco_theresa_1", "anger", 5, "dialogue_godco_godco_notalk_to_u" },
    { "dlg_cond_godco_jeremiah_1_godco_jeremiah_angry", "anger", 5, "general_meeting_u_met_godco_jeremiah" },
    { "dlg_cond_godco_chef_idle_chat", "value", 3, "dialogue_godco_u_know_about_family" },
}
for _, entry in ipairs(FACTION_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.npc_opinion(dlg.npc(ctx), entry[2]) >= entry[3]) and ("yes" == (dlg.var_str(dlg.u(ctx), entry[4], ""))))
    end)
end

ccb.runtime.handler("dlg_cond_godco_chloe", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_chloe", "")))))
end)

local FACTION_GROUP_5 = {
    { "dlg_cond_godco_chloe_2", "yes", "general_meeting_u_met_chloe" },
    { "dlg_cond_godco_corrie_1_godco_corrie_2", "yes", "general_meeting_u_met_godco_corrie" },
    { "dlg_cond_godco_darryl_1_mission_list", "in-progress", "mission_completed_godco_darryl_mission1" },
    { "dlg_cond_godco_felicity_1_godco_felicity_2_2", "yes", "general_meeting_u_met_godco_felicity" },
    { "dlg_cond_godco_gemma_1_godco_gemma_mood", "yes", "general_meeting_u_met_godco_gemma" },
    { "dlg_cond_godco_jane_1_godco_jane_2", "yes", "general_meeting_u_met_godco_jane" },
    { "dlg_cond_godco_julian_1_godco_julian_2", "yes", "general_meeting_u_met_godco_julian" },
    { "dlg_cond_godco_olwen_1_godco_olwen_2", "yes", "general_meeting_u_met_godco_olwen" },
    { "dlg_cond_godco_sonia_godco_sonia_tunes", "yes", "general_meeting_u_met_godco_sonia" },
    { "dlg_cond_godco_zachary_godco_zachary_intro_2", "yes", "general_meeting_u_met_godco_zachary" },
    { "dlg_cond_godco_chef_mission_list", "yes", "general_meeting_u_met_godco_chef" },
}
for _, entry in ipairs(FACTION_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and (entry[2] == (dlg.var_str(dlg.npc(ctx), entry[3], ""))))
    end)
end

local FACTION_GROUP_6 = {
    { "dlg_cond_godco_chloe_godco_chloe_angry", "anger", 5, "general_meeting_u_met_chloe" },
    { "dlg_cond_godco_chloe_idle_chat_godco_chloe_sonia", "value", 3, "general_meeting_told_about_sonia" },
    { "dlg_cond_godco_corrie_1_godco_corrie_angry", "anger", 5, "general_meeting_u_met_godco_corrie" },
    { "dlg_cond_godco_felicity_1_godco_felicity_2", "anger", 5, "general_meeting_u_met_godco_felicity" },
    { "dlg_cond_godco_gemma_1_godco_gemma_angry", "anger", 5, "general_meeting_u_met_godco_gemma" },
    { "dlg_cond_godco_jane_1_godco_jane_angry", "anger", 5, "general_meeting_u_met_godco_jane" },
    { "dlg_cond_godco_julian_1_godco_julian_angry", "anger", 5, "general_meeting_u_met_godco_julian" },
    { "dlg_cond_godco_olwen_1_godco_olwen_angry", "anger", 5, "general_meeting_u_met_godco_olwen" },
    { "dlg_cond_godco_sonia_godco_sonia_angry", "anger", 5, "general_meeting_u_met_godco_sonia" },
}
for _, entry in ipairs(FACTION_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.npc_opinion(dlg.npc(ctx), entry[2]) >= entry[3]) and ("yes" == (dlg.var_str(dlg.npc(ctx), entry[4], ""))))
    end)
end

ccb.runtime.handler("dlg_cond_godco_chloe_idle_chat", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "value") >= 3) and ("yes" == (dlg.var_str(dlg.npc(ctx), "told_backstory_second_attempt", ""))) and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_told_backstory", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chloe_idle_chat_godco_chloe_sonia_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "value") >= 3) and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_told_about_sonia", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_darryl", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1_godco_darryl_angry", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_darryl", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_darryl_1_darryl_building_coop", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and (dlg.global_num("darryl_building_coop") == 2) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_darryl", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_greenwood_1_godco_greenwood_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 8) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_greenwood_1_mission_list", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 8) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_greenwood", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

local FACTION_GROUP_7 = {
    { "dlg_cond_godco_godco_julian_wedding_3", 0 },
    { "dlg_cond_godco_godco_julian_wedding_2", 1 },
    { "dlg_cond_godco_godco_julian_wedding", 2 },
}
for _, entry in ipairs(FACTION_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num("godco_julian_wedding") == entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_godco_felicity_2_godco_felicity_manuscript_inprogress", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_trade_writing_manuscript"), 1) < 2592000)
end)

ccb.runtime.handler("dlg_cond_godco_felicity_2_godco_felicity_manuscript", function(ctx)
    return ((dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "timer_trade_writing_manuscript"), 1) >= 2592000) and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "general_trade_gave_u_manuscript", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_gemma_firstmeet_godco_gemma_join", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "value") >= 3) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_gemma", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_godco_joinee", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_helena_2_godco_helena_join", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "value") >= 3) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_helena", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_godco_joinee", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1_godco_helena_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_helena", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1_godco_helena_angry", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))) and (dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1_2", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))) and (dlg.npc_opinion(dlg.npc(ctx), "anger") < 5))
end)

ccb.runtime.handler("dlg_cond_godco_helena_1", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", ""))) or (dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5))
end)

ccb.runtime.handler("dlg_cond_godco_jeremiah_1_godco_jeremiah_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_godco_jeremiah", ""))))
end)

ccb.runtime.handler("dlg_cond_godco_godco_kostas_interval", function(ctx)
    return (dlg.npc_opinion(dlg.npc(ctx), "anger") < 5)
end)

ccb.runtime.handler("dlg_cond_godco_julian_leave_godco_julian_join", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "value") >= 3) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_julian", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_godco_joinee", "")))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_katherine_1_godco_katherine_2a", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_katherine", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_godco_katherine_angry", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_2_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_kostas", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_kostas", ""))) and dlg.has_effect(dlg.npc(ctx), "godco_kostas_trade", nil, nil))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_angry", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_kostas", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_kostas_1_godco_kostas_angry_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_kostas", ""))) and dlg.has_effect(dlg.npc(ctx), "godco_kostas_trade", nil, nil))
end)

ccb.runtime.handler("dlg_cond_godco_maria_godco_maria_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_maria", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_maria_godco_maria_angry", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_maria", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_russell_1_godco_russell_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_russell", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_tom_1_godco_tom_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_tom", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_tom_1_godco_tom_angry", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") >= 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_tom", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_godco_chef_idle_chat", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_chef", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_godco_chef_get_food", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_godco_chef", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_godco_joinee", "")))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_chef_godco_chef_get_food_joinee", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "anger") < 5) and (not (dlg.has_effect(dlg.npc(ctx), "u_got_meal", nil, nil))) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_godco_joinee", ""))))
end)

local FACTION_GROUP_8 = {
    { "dlg_act_lighthouse_man_1_success_lighthouse_man_survivors_yes", "time_survivors_wait" },
    { "dlg_act_godco_godco_maria_tailor_start", "timer_trade_knitting" },
    { "dlg_act_godco_theresa_knit_something", "timer_knitting" },
}
for _, entry in ipairs(FACTION_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.npc(ctx), entry[2], services.turn())
    end)
end

ccb.runtime.handler("dlg_act_lighthouse_man_cleaning", function(ctx)
    dlg.set_var(dlg.npc(ctx), "count_cleaning_lighthouse_man", (dlg.var_num(dlg.npc(ctx), "count_cleaning_lighthouse_man")) + 1)
end)

ccb.runtime.handler("dlg_act_godco_chef_on_enter", function(ctx)
    local _n120 = dlg.npc(ctx)
    if _n120 then services.npcs.modify_opinion(_n120, { value = 1 }) end
end)

local FACTION_GROUP_9 = {
    { "dlg_act_godco_theresa_2_godco_theresa_knit_done", "long_knit_scarf", 1 },
    { "dlg_act_godco_on_enter_godco_theresa_knit_done", "blanket", 1 },
    { "dlg_act_godco_theresa_2_godco_theresa_knit_done_2", "quilt", 1 },
    { "dlg_act_godco_corrie_result_rewardicon1_on_enter", "jerky", 5 },
    { "dlg_act_godco_darryl_trade_eggs_godco_darryl_1", "egg_chicken", 12 },
    { "dlg_act_godco_darryl_trade2_4", "seed_cucumber", 25 },
    { "dlg_act_godco_darryl_trade2_8", "seed_barley", 25 },
    { "dlg_act_godco_darryl_trade2_7", "seed_blackberries", 25 },
    { "dlg_act_godco_darryl_trade2_6", "seed_carrot", 25 },
    { "dlg_act_godco_darryl_trade2_2", "seed_buckwheat", 25 },
    { "dlg_act_godco_darryl_trade2_5", "seed_cranberries", 25 },
    { "dlg_act_godco_darryl_trade2", "seed_oats", 25 },
    { "dlg_act_godco_darryl_trade2_3", "seed_sugar_beet", 25 },
    { "dlg_act_godco_darryl_trade2_success", "seed_potato_raw", 25 },
    { "dlg_act_godco_felicity_manuscript_godco_felicity_3", "book_fict_soft_docu_AWT", 1 },
    { "dlg_act_godco_helena_machineicon", "icon", 25 },
    { "dlg_act_godco_jeremiah_kostas_convinced", "icon", 4 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done", "tshirt", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_2", "pants", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_13", "jacket_leather", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_4", "dress", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_7", "duster", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_8", "trenchcoat", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_3", "backpack", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_10", "gambeson", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_12", "leather_pouch", 4 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_5", "pants_leather", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_11", "cloak_leather", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_9", "leather_police_jacket", 1 },
    { "dlg_act_godco_maria_retrieve_order_godco_maria_tailor_done_6", "armor_larmor", 1 },
    { "dlg_act_godco_russell_trade2_on_enter", "meat_smoked", 3 },
}
for _, entry in ipairs(FACTION_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], entry[3], nil)
    end)
end

ccb.runtime.handler("dlg_act_godco_helena_tell_freemerch", function(ctx)
    dlg.receive_item(dlg.u(ctx), "icon", 5, nil)
    dlg.assign_activity(dlg.u(ctx), "ACT_WAIT_NPC", 1800)
end)

ccb.runtime.handler("dlg_act_godco_jeremiah_dnd", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_GENERIC_GAME", 2700)
end)

ccb.runtime.handler("dlg_act_godco_julian_join_godco_julian_joinee", function(ctx)
    local _u121, _n122 = dlg.u(ctx), dlg.npc(ctx)
    if _u121 and _n122 then services.characters.set_faction_relationship(_u121, _n122, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_godco_katherine_angry_pressed_on_enter", function(ctx)
    local _n123 = dlg.npc(ctx)
    if _n123 then services.npcs.modify_opinion(_n123, { anger = 1 }) end
end)

ccb.runtime.handler("dlg_act_godco_kostas_2_godco_kostas_tea_2", function(ctx)
    dlg.learn_recipe(dlg.u(ctx), "pine_tea")
    ccb.presentation.notice(ctx:expand_text(services.translate("You learn how to craft pine tea.")))
    dlg.receive_item(dlg.u(ctx), "pine_tea", 1, "bottle_plastic")
end)

ccb.runtime.handler("dlg_act_godco_sonia_play_for_u", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_GENERIC_EOC", 240)
    dlg.add_morale(dlg.u(ctx), "morale_feeling_good", 20, 20, 600, 600)
end)

ccb.runtime.handler("dlg_act_godco_chef_get_food_joinee_on_enter", function(ctx)
    dlg.receive_item(dlg.u(ctx), "macaroni_helper", 1, "can_food")
    dlg.receive_item(dlg.u(ctx), "toast", 1, nil)
end)

ccb.runtime.handler("dlg_act_godco_guard_food_bribe_fail_on_enter", function(ctx)
    local _n124 = dlg.npc(ctx)
    if _n124 then services.npcs.modify_opinion(_n124, { anger = 1 }) end
end)

ccb.runtime.handler("dlg_act_godco_guard_food_intimidate_success_on_enter", function(ctx)
    local _n125 = dlg.npc(ctx)
    if _n125 then services.npcs.modify_opinion(_n125, { anger = 2 }) end
end)

ccb.runtime.handler("dlg_act_godco_guard_food", function(ctx)
    dlg.receive_item(dlg.u(ctx), "can_beans", 1, "can_medium")
    dlg.receive_item(dlg.u(ctx), "water_clean", 2, "bottle_plastic")
end)

ccb.runtime.handler("dlg_cond_godco_guard_food_no", function(ctx)
    return (dlg.npc_mood_read(dlg.u(ctx), "anger") >= 5)
end)

ccb.runtime.handler("dlg_cond_godco_guard_food_2", function(ctx)
    return ((dlg.npc_mood_read(dlg.u(ctx), "anger") < 5) and ("yes" == (dlg.var_str(dlg.npc(ctx), "general_meeting_u_met_food_guard", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", "")))))
end)

ccb.runtime.handler("dlg_cond_godco_guard_food", function(ctx)
    return ((dlg.npc_mood_read(dlg.u(ctx), "anger") >= 5) or ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_godco_godco_notalk_to_u", ""))))
end)

ccb.runtime.handler("dlg_act_godco_guard_food_on_enter_godco_eddie_canning_mission_add", function(ctx)
    hooks.call("dda:refugee_factions.godco_eddie_canning_mission_add", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)
