local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

local function find_exodii_couch_loc(u)
    return dlg.find_location(
        u,
        { terrain = "exodii_base_x2y1z1" },
        { special_id = "exodii_base", search_range = 250 },
        { kind = "furniture", id = dlg.safe_id("furniture", "f_autodoc_couch") },
        { target_max_radius = 250 }
    )
end

local EXODII_GROUP_1 = {
    { "dlg_cond_shared_joined", "NC_STARTINGNPC_LIAM" },
    { "dlg_cond_directions_exodii_false_joined", "NC_SCAVENGER_MERC" },
    { "dlg_cond_directions_exodii_false_no_2", "NC_BEGGAR_5" },
    { "dlg_cond_directions_exodii_false_no", "NC_ISHERWOOD_CHRIS" },
}
for _, entry in ipairs(EXODII_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.follower_present(dlg.npc(ctx), entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_luliya_luliya_music", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "general_name_u_luliya_name", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_meeting_luliya_music_timer"), 1) >= 259200))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_intro_line", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 28)
end)

local EXODII_GROUP_2 = {
    { "dlg_cond_exodii_merchant_mission_2_intro_no_talked_to_hub", "talked_to_hub" },
    { "dlg_cond_exodii_merchant_mission_2_intro_no_exodii_knows_hub01", "exodii_knows_hub01" },
    { "dlg_cond_exodii_merchant_mission_2_complete_hub01_stole_warehouse", "hub01_stole_warehouse" },
    { "dlg_cond_exodii_merchant_mission_2_complete_hub01_bought_exodii", "hub01_bought_exodii_warehouse" },
}
for _, entry in ipairs(EXODII_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) == 1)
    end)
end

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_hub01_stole_warehouse_hub01", function(ctx)
    return ((dlg.global_num("hub01_stole_warehouse") ~= 1) and (dlg.global_num("hub01_bought_exodii_warehouse") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_line_exodii_merchant", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "rebooted_locator") == 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_exodii_merchant_mission_2", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "rebooted_locator") ~= 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_pay_faction_trust_2", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1b") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (dlg.faction_trust("exodii") < 20))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_2_complete_pay_faction_trust", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1b") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (dlg.faction_trust("exodii") >= 20))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodii_knows_u_double_crossed", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1b") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (dlg.global_num("exodii_knows_u_double_crossed") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodii_knows_u_double_crossed_2", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1b") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and (dlg.global_num("exodii_knows_u_double_crossed") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_3", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "social") < 3)
end)

local EXODII_GROUP_3 = {
    { "dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4", 2, 5 },
    { "dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_5", 4, 7 },
    { "dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_2", 6, 9 },
}
for _, entry in ipairs(EXODII_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.char_skill(dlg.u(ctx), "social") > entry[2]) and (dlg.char_skill(dlg.u(ctx), "social") < entry[3]))
    end)
end

ccb.runtime.handler("dlg_cond_exodii_merchant_mission_4_accepted_exodii_merchant_mission_4_4", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "social") > 8)
end)

local EXODII_GROUP_4 = {
    { "dlg_cond_exodii_merchant_donetrade_on_enter_npc_faction_trust", 21 },
    { "dlg_cond_exodii_merchant_on_enter_npc_faction_trust", 20 },
}
for _, entry in ipairs(EXODII_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.npc_opinion(dlg.npc(ctx), "sold") >= 20) and (not (dlg.npc_faction_trust(dlg.npc(ctx)) >= (entry[2]))))
    end)
end

ccb.runtime.handler("dlg_cond_exodii_merchant_talkjob_exodii_fm_annoyed_exodii_fm", function(ctx)
    return ((not (dlg.global_num("exodii_FM_annoyed") >= 3)) and (dlg.global_num("exodii_FM_negotiation_success") == 1) and dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talkjob_exodii_fm_annoyed_exodii_fm_2", function(ctx)
    return ((dlg.global_num("exodii_FM_annoyed") >= 3) and (dlg.global_num("exodii_FM_negotiation_success") == 1) and dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talkjob_exodii_fm_negotiation_failed", function(ctx)
    return ((dlg.global_num("exodii_FM_negotiation_failed") == 1) and dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))
end)

local EXODII_GROUP_5 = {
    { "dlg_cond_exodii_merchant_experiment_prototype_cyborg_rescue_exodii", 30000 },
    { "dlg_cond_exodii_merchant_experiment_exodii_merchant_talk", 20000 },
    { "dlg_cond_exodii_merchant_experiment_prototype_cyborg_rescue_exodii_2", 9500 },
    { "dlg_cond_exodii_merchant_experiment_broken_cyborg_rescue_exodii", 2500 },
}
for _, entry in ipairs(EXODII_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.npc_opinion(dlg.npc(ctx), "owed") >= (entry[2]))
    end)
end

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_exodii_knows_hub01", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_CONTACT_HUB"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_u_scouted_bunker", "")))) and (dlg.global_num("exodii_knows_hub01") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_warehouse_was_found_exodii_knows_hub01", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_WAREHOUSE"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_u_found_warehouse", "")))) and (dlg.global_num("warehouse_was_found") ~= 1) and (dlg.global_num("exodii_knows_hub01") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_warehouse_was_found_exodii_knows_hub01_2", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_CHOP_SHOP"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_exodii_mission_chop_shop", "")))) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (dlg.global_num("warehouse_was_found") == 1) and (dlg.global_num("exodii_knows_hub01") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_jobs_warehouse_was_found_exodii_knows_u_double", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_MEET_FREE_MERCHANTS"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_exodii_mission_meet_free_merchants", "")))) and ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (dlg.global_num("warehouse_was_found") == 1) and (dlg.global_num("exodii_knows_u_double_crossed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 14) and (dlg.global_num("FM_exodii_caravan_placed") ~= 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_line", function(ctx)
    return (dlg.npc_opinion(dlg.npc(ctx), "sold") >= 100)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_npc_faction_trust", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "sold") >= 100) or (dlg.npc_faction_trust(dlg.npc(ctx)) >= (5)))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_npc_faction_trust_2", function(ctx)
    return ((dlg.npc_opinion(dlg.npc(ctx), "sold") < 100) and (not (dlg.npc_faction_trust(dlg.npc(ctx)) >= (5))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_exodii_merchant_exodizeme1", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "decisions_blobpsychosis_u_declined_exodization", "")))) or (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_blobpsychosis_u_declined_exodization"), 1) >= 172800))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_exodize_exodii_merchant_exodizeme1_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "decisions_blobpsychosis_u_declined_exodization", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_blobpsychosis_u_declined_exodization"), 1) < 172800))
end)

ccb.runtime.handler("dlg_act_shared_exodii_mission_wh_chance", function(ctx)
    dlg.set_global("exodii_mission_wh_chance", (dlg.global_num("exodii_mission_wh_chance")) - (1))
    dlg.set_global("exodii_mission_wh_chance", math.max(dlg.global_num("exodii_mission_wh_chance"), 1))
end)

ccb.runtime.handler("dlg_act_directions_exodii_false_on_enter_mission_mission_exodii_wh_bad", function(ctx)
    local switch_val = services.random.native_int(1, 3)
    local npc, u = dlg.npc(ctx), dlg.u(ctx)
    local mission_id = dlg.safe_id("mission", "mission_exodii_wh_bad_directions" .. tostring(switch_val))
    if npc and u and mission_id then
        services.npcs.missions.add_assigned(npc, u, mission_id)
    end
end)

ccb.runtime.handler("dlg_act_luliya_button_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_meeting_luliya_music_timer", services.turn())
    dlg.lose_trait(dlg.npc(ctx), "NPC_STASIS")
end)

ccb.runtime.handler("dlg_act_luliya_music2_on_enter", function(ctx)
    dlg.add_morale(dlg.u(ctx), "morale_music", 5, 10, nil, nil)
    local _s51 = dlg.char_snap(dlg.u(ctx))
    if _s51 and _s51.creature then services.sound.emit(_s51.creature.position, 10, "music", ctx:expand_text(services.translate("music")), false) end
end)

local EXODII_GROUP_6 = {
    { "dlg_act_exodii_merchant_exodii_knows_hub01", "exodii_knows_hub01" },
    { "dlg_act_exodii_merchant_mission_2_intro1_know_jaryi", "know_jaryi" },
    { "dlg_act_exodii_merchant_mission_2_complete_double_crossed_truth_exodii", "exodii_knows_u_double_crossed" },
    { "dlg_act_exodii_merchant_talkjob_warehouse_was_found", "warehouse_was_found" },
    { "dlg_act_exodii_merchant_netherum_labyrinth_intro_labyrinth_access_points", "labyrinth_access_points" },
}
for _, entry in ipairs(EXODII_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global(entry[2], 1)
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_mission_1_complete", function(ctx)
    local _n52, _u53 = dlg.npc(ctx), dlg.u(ctx)
    if _n52 and _u53 then services.trade.pay(_n52, _u53, -50000) end
end)

local EXODII_GROUP_7 = {
    { "dlg_act_exodii_merchant_mission_2_bio_purifier", "bio_purifier" },
    { "dlg_act_exodii_merchant_mission_2_bio_blood_anal", "bio_blood_anal" },
    { "dlg_act_exodii_merchant_mission_2_bio_radscrubber", "bio_radscrubber" },
    { "dlg_act_exodii_merchant_mission_3_bio_eye_enhancer", "bio_eye_enhancer" },
    { "dlg_act_exodii_merchant_mission_3_bio_str_enhancer", "bio_str_enhancer" },
    { "dlg_act_exodii_merchant_mission_3_bio_int_enhancer", "bio_int_enhancer" },
    { "dlg_act_exodii_merchant_bio_teleport", "bio_teleport" },
    { "dlg_act_exodii_merchant_bio_time_freeze", "bio_time_freeze" },
    { "dlg_act_exodii_merchant_bio_probability_travel", "bio_probability_travel" },
    { "dlg_act_exodii_merchant_exodizeme2_bio_power_storage_mkii", "bio_power_storage_mkII" },
}
for _, entry in ipairs(EXODII_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", 1800)
        dlg.add_bionic(dlg.u(ctx), entry[2])
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_complete_pay", function(ctx)
    local _n54, _u55 = dlg.npc(ctx), dlg.u(ctx)
    if _n54 and _u55 then services.trade.pay(_n54, _u55, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_exodiiframe_no", function(ctx)
    local _n56, _u57 = dlg.npc(ctx), dlg.u(ctx)
    if _n56 and _u57 then services.trade.pay(_n56, _u57, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_exodiiframe_yes_furniture_f_autodoc", function(ctx)
    local pos = find_exodii_couch_loc(dlg.u(ctx))
    if pos then
        dlg.set_var(dlg.u(ctx), "exodii_autodoc_couch_loc", pos)
    end
    local _a59 = dlg.u(ctx)
    local _pos58 = dlg.var_tripoint(dlg.u(ctx), "exodii_autodoc_couch_loc")
    if _a59 and _pos58 then services.relocation.teleport_character(_a59, _pos58, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_2_exodiiframe_yes", function(ctx)
    local _n60, _u61 = dlg.npc(ctx), dlg.u(ctx)
    if _n60 and _u61 then services.trade.pay(_n60, _u61, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_complete", function(ctx)
    local _n62, _u63 = dlg.npc(ctx), dlg.u(ctx)
    if _n62 and _u63 then services.trade.pay(_n62, _u63, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_exodiiframe_no", function(ctx)
    local _n64, _u65 = dlg.npc(ctx), dlg.u(ctx)
    if _n64 and _u65 then services.trade.pay(_n64, _u65, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_exodiiframe_yes_furniture_f_autodoc", function(ctx)
    local pos = find_exodii_couch_loc(dlg.u(ctx))
    if pos then
        dlg.set_var(dlg.u(ctx), "exodii_autodoc_couch_loc", pos)
    end
    local _a67 = dlg.u(ctx)
    local _pos66 = dlg.var_tripoint(dlg.u(ctx), "exodii_autodoc_couch_loc")
    if _a67 and _pos66 then services.relocation.teleport_character(_a67, _pos66, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_3_exodiiframe_yes", function(ctx)
    local _n68, _u69 = dlg.npc(ctx), dlg.u(ctx)
    if _n68 and _u69 then services.trade.pay(_n68, _u69, -150000) end
end)

local EXODII_GROUP_8 = {
    { "dlg_act_exodii_merchant_mission_4_accepted", "exodii_portable_tv" },
    { "dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_4", "corpse_generic_human" },
    { "dlg_act_exodii_merchant_talk_intro5_exodii_merchant_talk_intro6", "rubik_farthing" },
}
for _, entry in ipairs(EXODII_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], 1, nil)
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_complete_furniture_f_autodoc_couch", function(ctx)
    local pos = find_exodii_couch_loc(dlg.u(ctx))
    if pos then
        dlg.set_var(dlg.u(ctx), "exodii_autodoc_couch_loc", pos)
    end
    local _a71 = dlg.u(ctx)
    local _pos70 = dlg.var_tripoint(dlg.u(ctx), "exodii_autodoc_couch_loc")
    if _a71 and _pos70 then services.relocation.teleport_character(_a71, _pos70, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_complete", function(ctx)
    local _n72, _u73 = dlg.npc(ctx), dlg.u(ctx)
    if _n72 and _u73 then services.trade.pay(_n72, _u73, -250000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_4_complete_partial", function(ctx)
    local _n74, _u75 = dlg.npc(ctx), dlg.u(ctx)
    if _n74 and _u75 then services.trade.pay(_n74, _u75, -100000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_string_dimension_exodii_mission_complete", function(ctx)
    local _n76, _u77 = dlg.npc(ctx), dlg.u(ctx)
    if _n76 and _u77 then services.trade.pay(_n76, _u77, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_string_dimension_exodiiframe_no", function(ctx)
    local _n78, _u79 = dlg.npc(ctx), dlg.u(ctx)
    if _n78 and _u79 then services.trade.pay(_n78, _u79, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_string_dimension_exodiiframe_yes", function(ctx)
    local pos = find_exodii_couch_loc(dlg.u(ctx))
    if pos then
        dlg.set_var(dlg.u(ctx), "exodii_autodoc_couch_loc", pos)
    end
    local _a81 = dlg.u(ctx)
    local _pos80 = dlg.var_tripoint(dlg.u(ctx), "exodii_autodoc_couch_loc")
    if _a81 and _pos80 then services.relocation.teleport_character(_a81, _pos80, nil) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_mission_string_dimension_exodiiframe_yes_2", function(ctx)
    local _n82, _u83 = dlg.npc(ctx), dlg.u(ctx)
    if _n82 and _u83 then services.trade.pay(_n82, _u83, -150000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_donetrade_on_enter", function(ctx)
    local _a84 = dlg.npc(ctx)
    if _a84 then services.npcs.modify_opinion(_a84, { sold = math.floor(-(20)) }) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_talkjob_exodii_merchant_string_dimension_exodii", function(ctx)
    dlg.consume_item(dlg.u(ctx), "exodii_usb_stick_full", 1, 0)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_5", function(ctx)
    dlg.receive_group(dlg.u(ctx), "bionics_pulled_out_prototype", 1)
    dlg.spawn_npc(dlg.u(ctx), "BEM_prototype_cyborg_with_yonked_bionics", { min_radius = 1, max_radius = 3, outdoor_only = false }, "Rubik leads a person to you.")
end)

local EXODII_GROUP_9 = {
    { "dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_2", "BEM_prototype_cyborg_with_bionics" },
    { "dlg_act_exodii_merchant_experiment_cyborg_rescue_complete_3", "BEM_prototype_cyborg_with_yonked_bionics" },
}
for _, entry in ipairs(EXODII_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.spawn_npc(dlg.u(ctx), entry[2], { min_radius = 1, max_radius = 3, outdoor_only = false }, "Rubik leads a person to you.")
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_cyborg_rescue_complete", function(ctx)
    dlg.receive_item(dlg.u(ctx), "ruined_chunks", 20, nil)
    dlg.receive_group(dlg.u(ctx), "bionics_pulled_out_prototype", 1)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue_exodii_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n85, _u86 = dlg.npc(ctx), dlg.u(ctx)
    if _n85 and _u86 then services.trade.pay(_n85, _u86, 30000) end
end)

local EXODII_GROUP_10 = {
    { "dlg_act_exodii_merchant_experiment_exodii_merchant_talk", "timer_exodii_cybor_rescue_operating" },
    { "dlg_act_exodii_merchant_exodizenope_on_enter_2", "timer_blobpsychosis_u_declined_exodization" },
    { "dlg_act_exodii_merchant_on_enter_2", "timer_first_meeting_u_met_Rubik" },
}
for _, entry in ipairs(EXODII_GROUP_10) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), entry[2], services.turn())
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue_exodii", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n87, _u88 = dlg.npc(ctx), dlg.u(ctx)
    if _n87 and _u88 then services.trade.pay(_n87, _u88, 20000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue_exodii_3", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n89, _u90 = dlg.npc(ctx), dlg.u(ctx)
    if _n89 and _u90 then services.trade.pay(_n89, _u90, 9500) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_prototype_cyborg_rescue", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n91, _u92 = dlg.npc(ctx), dlg.u(ctx)
    if _n91 and _u92 then services.trade.pay(_n91, _u92, -20000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_broken_cyborg_rescue_exodii_merchant", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n93, _u94 = dlg.npc(ctx), dlg.u(ctx)
    if _n93 and _u94 then services.trade.pay(_n93, _u94, 20000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_broken_cyborg_rescue_exodii_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n95, _u96 = dlg.npc(ctx), dlg.u(ctx)
    if _n95 and _u96 then services.trade.pay(_n95, _u96, 2500) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_experiment_broken_cyborg_rescue", function(ctx)
    dlg.consume_item(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)
    local _n97, _u98 = dlg.npc(ctx), dlg.u(ctx)
    if _n97 and _u98 then services.trade.pay(_n97, _u98, -15000) end
end)

local EXODII_GROUP_11 = {
    { "dlg_act_exodii_merchant_on_enter_exodii_merchant_cyberframe_trust_no", 2 },
    { "dlg_act_exodii_merchant_exodize_exodii_merchant_exodizeme1", 4 },
}
for _, entry in ipairs(EXODII_GROUP_11) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_var(dlg.u(ctx), "counter_exodii_exodii_psychosis_judgment", (dlg.var_num(dlg.u(ctx), "counter_exodii_exodii_psychosis_judgment")) + (entry[2]))
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_exodizeme2_bio_power_storage_bio_cable", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", 7200)
    dlg.add_bionic(dlg.u(ctx), "bio_power_storage")
    dlg.add_bionic(dlg.u(ctx), "bio_cable")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizeme2", function(ctx)
    local _n99, _u100 = dlg.npc(ctx), dlg.u(ctx)
    if _n99 and _u100 then services.trade.pay(_n99, _u100, -40000) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodizenope_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "counter_exodii_exodii_psychosis_judgment", (dlg.var_num(dlg.u(ctx), "counter_exodii_exodii_psychosis_judgment")) - (2))
end)

ccb.runtime.handler("dlg_act_exodii_merchant_cyberframe_trust_yes_furniture_f_autodoc_couch", function(ctx)
    local pos = find_exodii_couch_loc(dlg.u(ctx))
    if pos then
        dlg.set_var(dlg.u(ctx), "exodii_autodoc_couch_loc", pos)
    end
    local _a102 = dlg.u(ctx)
    local _pos101 = dlg.var_tripoint(dlg.u(ctx), "exodii_autodoc_couch_loc")
    if _a102 and _pos101 then services.relocation.teleport_character(_a102, _pos101, nil) end
end)

local EXODII_GROUP_12 = {
    { "dlg_act_exodii_merchant_exodizetest_bio_power_storage_bio_cable" },
    { "dlg_act_exodii_merchant_remove_hub01_cbm_interface_1_bio_power_storage" },
}
for _, entry in ipairs(EXODII_GROUP_12) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.add_bionic(dlg.u(ctx), "bio_power_storage")
        dlg.add_bionic(dlg.u(ctx), "bio_cable")
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_netherum_labyrinth_exodii_wrist_computer", function(ctx)
    dlg.receive_item(dlg.u(ctx), "exodii_wrist_computer", 1, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Rubik shows you how to operate the Exodii wrist computer.  Turn it on, and leave it on, to run the \"wobble door scanner\" -- some sort of program that tries to locate Labyrinths, through some unknown dimension in space.  Who knows where you may find them?")))
end)

ccb.runtime.handler("dlg_cond_shared_condition_xe_you_are_fair_folk", function(ctx)
    return (not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) })))
end)

local EXODII_GROUP_13 = {
    { "dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk", "general_meeting_u_met_Rubik" },
    { "dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_8", "dialogue_exodii_seen_zomborg" },
}
for _, entry in ipairs(EXODII_GROUP_13) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), entry[2], ""))))
    end)
end

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_4", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", ""))) and (not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_6", function(ctx)
    return ((dlg.char_stat(dlg.u(ctx), "intelligence") >= (9)) and (not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_7", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", ""))) and (dlg.char_stat(dlg.u(ctx), "perception") >= (6)))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_3", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_found_string_dimension_exodii", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "knowledge_exodii_transdimensional_u_knows_exodiilore", ""))) and (not (dlg.has_mission(dlg.u(ctx), "EXODII_MISSION_STRING_DIMENSION_EXODII"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_completed_u_returned_string_dimension_data", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_labyrinth_access_points", function(ctx)
    return ((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) and ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_labyrinth", ""))) and (dlg.global_num("labyrinth_access_points") == 0) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "rubik_told_about_exodii_wrist_computer", "")))) and ("yes" == (dlg.var_str(dlg.u(ctx), "encountered_labyrinth_entry_error", ""))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_5", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_started_rubik_intro", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_midpoint_rubik_intro", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_2", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_started_rubik_intro", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_midpoint_rubik_intro", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_completed_rubik_intro", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_faction_2", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "Rubik_promised_cyberframe", "")))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1b") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and ((dlg.faction_rep("exodii", "trusts")) < 40))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_faction", function(ctx)
    return (((dlg.has_trait(dlg.u(ctx), "CBM_Interface") == 1) or (dlg.has_trait(dlg.u(ctx), "NL_CBM_Interface") == 1)) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "Rubik_promised_cyberframe", "")))) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_BODY_1b") == 1)) and (not (dlg.has_trait(dlg.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1)) and ((dlg.faction_rep("exodii", "trusts")) >= 40))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_condition_xe_you_are_fair_folk_npc_faction", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and (dlg.npc_faction_trust(dlg.npc(ctx)) >= (2)) and dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and (dlg.global_num("isherwood_gear_status") < 1) and (not ("yes" == (dlg.var_str(dlg.npc(ctx), "npc_dialogue_exodii_npc_bought_riot_gear", "")))))
end)

local EXODII_GROUP_14 = {
    { "dlg_cond_shared_line_condition_xe_you_are_fair_folk", "dda:character_needs.you_are_fair_folk" },
    { "dlg_cond_exodii_merchant_no_condition_exodii_merchant_hates_hub_cyborgs", "dda:exodii_robofac.exodii_merchant_hates_hub_cyborgs" },
}
for _, entry in ipairs(EXODII_GROUP_14) do
    ccb.runtime.handler(entry[1], function(ctx)
        return hooks.query(entry[2], { actor = dlg.u(ctx) })
    end)
end

ccb.runtime.handler("dlg_cond_exodii_merchant_bio_robofac_xmarm_bio_robofac_xmleg_bio", function(ctx)
    return (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm") or dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg") or dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback") or dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_3", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", "")))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "scenario_trapped_in_labyrinth", "")))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_6", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", "")))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))) and ("yes" == (dlg.var_str(dlg.u(ctx), "scenario_trapped_in_labyrinth", ""))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_4", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", ""))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_2", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", "")))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_cybor_rescue_operating"), 1) < 86400) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_exodii_cybor_rescue_ongoing", ""))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_5", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_exodii_cybor_rescue_operating"), 1) > 86400) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_exodii_cybor_rescue_ongoing", ""))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_condition_xe_you_are_fair_folk_bio_robofac_7", function(ctx)
    return ((not (hooks.query("dda:character_needs.you_are_fair_folk", { actor = dlg.u(ctx) }))) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_exodii_cybor_rescue_ongoing", "")))) and (dlg.has_items(dlg.u(ctx), "bot_broken_cyborg", 1, 0) or dlg.has_items(dlg.u(ctx), "bot_prototype_cyborg", 1, 0)) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmarm"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmleg"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmback"))) and (not (dlg.char_has_bionic(dlg.u(ctx), "bio_robofac_xmlens"))))
end)

local EXODII_GROUP_15 = {
    { "dlg_act_exodii_merchant_timer_exodii_hates_you", 100, 140 },
    { "dlg_act_exodii_merchant_remove_hub01_cbm_interface_1_timer_exodii_hates", 500, 700 },
}
for _, entry in ipairs(EXODII_GROUP_15) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.schedule_for_actor(dlg.rand_int(entry[2], entry[3]), "dda:exodii_robofac.exodii_hates_you", dlg.u(ctx))
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_you_buy_riot_gear_exodii_merchant_talk", function(ctx)
    if dlg.u(ctx) then services.characters.adjust(dlg.u(ctx), { cash = -40000 }) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_new_overmap_special_exodii_base_furniture", function(ctx)
    local pos = find_exodii_couch_loc(dlg.u(ctx))
    if pos then
        dlg.set_var(dlg.u(ctx), "exodii_autodoc_couch_loc", pos)
        dlg.teleport_actor(dlg.u(ctx), pos)
    end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_on_enter", function(ctx)
    local _a68 = dlg.npc(ctx)
    if _a68 then services.npcs.modify_opinion(_a68, { sold = math.floor(-(20)) }) end
end)

ccb.runtime.handler("dlg_act_exodii_merchant_remove_hub01_cbm_interface_1_activity_act_cbm", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", 7200)
    dlg.lose_trait(dlg.u(ctx), "Hub01_CBM_Interface")
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_cyberframe_1_activity_act_cbm_surgery", function(ctx)
    dlg.assign_activity(dlg.u(ctx), "ACT_CBM_SURGERY", 43200)
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_cyberframe_1a_yes_bio_exodii_cyberframe", function(ctx)
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_cyberframe_1a")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_leg_bionic_basic_armored_left")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_leg_bionic_basic_armored_right")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_arm_bionic_basic_armored_left")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_arm_bionic_basic_armored_right")
    dlg.schedule_for_actor(43200, "dda:exodii_robofac.exodii_merchant_exodize_cyberframe_done", dlg.u(ctx))
    hooks.call("dda:exodii_robofac.robofac_hates_exodii_cyborgs", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)

ccb.runtime.handler("dlg_act_exodii_merchant_exodize_cyberframe_1b_yes_bio_exodii_cyberframe", function(ctx)
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_cyberframe_1b")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_leg_bionic_basic_left")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_leg_bionic_basic_right")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_arm_bionic_basic_left")
    dlg.add_bionic(dlg.u(ctx), "bio_exodii_arm_bionic_basic_right")
    dlg.schedule_for_actor(43200, "dda:exodii_robofac.exodii_merchant_exodize_cyberframe_done", dlg.u(ctx))
    hooks.call("dda:exodii_robofac.robofac_hates_exodii_cyborgs", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
end)
