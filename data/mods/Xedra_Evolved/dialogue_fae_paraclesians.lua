-- Xedra_Evolved dialogue_fae_paraclesians
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_boann_boann_quests_completed", function(ctx)
    return (H.global_var_num("Boann_Quests_Completed") < 9)
end)

ccb.runtime.handler("dlg_cond_boann_1_boann_quests_completed", function(ctx)
    return (H.global_var_num("Boann_Quests_Completed") >= 9)
end)

ccb.runtime.handler("dlg_cond_quest_list_line_boann_quests_accepted", function(ctx)
    return (H.global_var_num("Boann_Quests_Accepted") == 9)
end)

ccb.runtime.handler("dlg_cond_quest_list_no_boann_quests_completed", function(ctx)
    return (H.global_var_num("Boann_Quests_Completed") >= 6)
end)

ccb.runtime.handler("dlg_cond_quest_list_no_boann_quests_accepted", function(ctx)
    return (H.global_var_num("Boann_Quests_Accepted") == 6)
end)

ccb.runtime.handler("dlg_cond_quest_list_get_triffid_heart_for_boann_boann_quests_completed", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_GET_TRIFFID_HEART_FOR_BOANN"))) and (H.global_var_num("Boann_Quests_Completed") >= 6) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "completed_boann_bring_triffid_heart", "")))))
end)

ccb.runtime.handler("dlg_cond_quest_list_kill_titan_beetle_for_boann_boann_quests_completed", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_KILL_TITAN_BEETLE_FOR_BOANN"))) and (H.global_var_num("Boann_Quests_Completed") >= 6) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "completed_boann_kill_titan_beetle", "")))))
end)

ccb.runtime.handler("dlg_cond_quest_list_kill_star_crown_hound_for_boann_boann_quests", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_KILL_STAR_CROWN_HOUND_FOR_BOANN"))) and (H.global_var_num("Boann_Quests_Completed") >= 6) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "completed_boann_kill_star_crown_hound", "")))))
end)

ccb.runtime.handler("dlg_cond_outworld_confirm_leave_this_world", function(ctx)
    return H.npc_allies_global(1)
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_computers_sure", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "ARVORE", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" }) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_computer_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "computer") >= 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_computer_teaching_high", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_computers_no", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "ARVORE", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" }) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_computer_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "computer") < 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_computer_teaching_low", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_homullus_computers_sure", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_computer_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "computer") >= 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_computer_teaching_high", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_homullus_computers_no", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_computer_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "computer") < 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_computer_teaching_low", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_electronics_sure", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "ARVORE", "IERDE", "SALAMANDER", "UNDINE" }) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_electronics_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "electronics") >= 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_electronics_teaching_high", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_electronics_no", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "ARVORE", "IERDE", "SALAMANDER", "UNDINE" }) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_electronics_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "electronics") < 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_electronics_teaching_low", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_electronics_sure_2", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "SYLPH") == 1) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_electronics_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "electronics") >= 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_electronics_teaching_high", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_sylph_electronics_no", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "SYLPH") == 1) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_electronics_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "electronics") < 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_electronics_teaching_low", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_homullus_electronics_sure", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_electronics_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "electronics") >= 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_electronics_teaching_high", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_teach_paraclesian_homullus_electronics_no", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (H.char_proficiency(H.u(ctx), "prof_paraclesian_electronics_understanding", "percent") < 100) and (H.char_skill(H.npc(ctx), "electronics") < 4) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "asked_faction_npc_about_paraclesian_electronics_teaching_low", "")))))
end)

ccb.runtime.handler("dlg_cond_xe_strange_event_brownie_meets_brownie_xe_strange_event_2", function(ctx)
    return ((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_BROWNIE", "ALL") < 3) and (not (H.char_has_trait(H.u(ctx), "UNKNOWING_CHANGELING_NOBLE") == 1)))
end)

ccb.runtime.handler("dlg_cond_xe_strange_event_brownie_meets_brownie_xe_strange_event", function(ctx)
    return (H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_BROWNIE", "ALL") >= 3)
end)

ccb.runtime.handler("dlg_act_boann_intro", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "context", "Boann_teleport", { terrain = "forest", match = "CONTAINS" }, { z = 0 }, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Boann dismissively waves a hand before you can say anything, and you are enveloped by a swirl of multicolored lights.")))
    H.spawn_monster_pop(H.npc(ctx), "mon_wild_huntsman", (4 + services.random.native_int(0, H.round_half_away(2))), 2, 7)
    H.spawn_monster_pop(H.npc(ctx), "mon_wild_hunt_hound", (8 + services.random.native_int(0, H.round_half_away(4))), 4, 10)
    local _a16 = H.u(ctx)
    local _pos15 = H.get_tripoint_var("context", nil, ctx, "Boann_teleport")
    if _a16 and _pos15 then services.relocation.teleport_character(_a16, _pos15, { force = true }) end
end)

ccb.runtime.handler("dlg_act_boann_1_bring_boann_jabberwock_heart_completed", function(ctx)
    H.consume_item(H.u(ctx), "jabberwock_heart", 1, 0)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_7", function(ctx)
    H.receive_item(H.u(ctx), "horse_tack", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed", function(ctx)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_8", function(ctx)
    H.receive_item(H.u(ctx), "spellbook_hedge_clairvoyance_cone", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_2", function(ctx)
    H.receive_item(H.u(ctx), "mana_recharge_sphere", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_9", function(ctx)
    H.receive_item(H.u(ctx), "boann_insignia", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_5", function(ctx)
    H.receive_item(H.u(ctx), "winter_lord_estoc", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_3", function(ctx)
    H.consume_item(H.u(ctx), "triffid_heart_chunk", 1, 0)
    H.receive_item(H.u(ctx), "helmet_verdant", 1, nil)
    H.receive_item(H.u(ctx), "armor_verdant_cuirass", 1, nil)
    H.receive_item(H.u(ctx), "gauntlets_verdant", 1, nil)
    H.receive_item(H.u(ctx), "leg_guards_verdant", 1, nil)
    H.receive_item(H.u(ctx), "boots_verdant", 1, nil)
    H.receive_item(H.u(ctx), "cloak_verdant", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_4", function(ctx)
    H.receive_item(H.u(ctx), "väinämöinens_kantele", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_6", function(ctx)
    H.receive_item(H.u(ctx), "dream_attuning_necklace", 1, nil)
    H.set_var("global", nil, ctx, "Boann_Quests_Completed", (H.global_var_num("Boann_Quests_Completed")) + 1)
end)

ccb.runtime.handler("dlg_act_shared_boann_quests_accepted", function(ctx)
    H.set_var("global", nil, ctx, "Boann_Quests_Accepted", (H.global_var_num("Boann_Quests_Accepted")) + 1)
end)

ccb.runtime.handler("dlg_act_friend", function(ctx)
    H.add_proficiency_progress(H.npc(ctx), "prof_paraclesian_computer_understanding", 100, "percent", true, "+=")
end)

ccb.runtime.handler("dlg_act_friend_2", function(ctx)
    H.add_proficiency_progress(H.npc(ctx), "prof_paraclesian_electronics_understanding", 100, "percent", true, "+=")
end)

ccb.runtime.handler("dlg_act_xe_strange_event_brownie_meets_brownie", function(ctx)
    local _n71 = H.npc(ctx)
    if _n71 then services.characters.die(_n71) end
end)

ccb.runtime.handler("dlg_act_xe_strange_event_brownie_meets_brownie_2", function(ctx)
    local _n72 = H.npc(ctx)
    if _n72 then services.characters.die(_n72) end
end)

ccb.runtime.handler("dlg_act_xe_strange_event_brownie_few_brownie_traits_yet", function(ctx)
    local _n73 = H.npc(ctx)
    if _n73 then services.characters.die(_n73) end
end)

ccb.runtime.handler("dlg_act_xe_strange_event_brownie_medium_brownie_traits", function(ctx)
    local _n74 = H.npc(ctx)
    if _n74 then services.characters.die(_n74) end
end)

ccb.runtime.handler("dlg_act_xe_strange_event_brownie_you_are_noble", function(ctx)
    local _n75 = H.npc(ctx)
    if _n75 then services.characters.die(_n75) end
end)
