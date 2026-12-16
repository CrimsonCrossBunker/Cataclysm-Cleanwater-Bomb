local ccb = require("ccb")
local core = require("logic.shared.core")
local weather_glamour = require("logic.shared.weather_glamour")
local services = ccb.services

ccb.runtime.handler("dlg_cond_boann_boann_quests_completed", function()
    return core.global_num("Boann_Quests_Completed") < 9
end)

ccb.runtime.handler("dlg_cond_boann_1_boann_quests_completed", function()
    return core.global_num("Boann_Quests_Completed") >= 9
end)

ccb.runtime.handler("dlg_cond_quest_list_line_boann_quests_accepted", function()
    return core.global_num("Boann_Quests_Accepted") == 9
end)

ccb.runtime.handler("dlg_cond_quest_list_no_boann_quests_completed", function()
    return core.global_num("Boann_Quests_Completed") >= 6
end)

ccb.runtime.handler("dlg_cond_quest_list_no_boann_quests_accepted", function()
    return core.global_num("Boann_Quests_Accepted") == 6
end)

local BOANN_QUEST_COND_SPECS = {
    dlg_cond_quest_list_get_triffid_heart_for_boann_boann_quests_completed = {
        mission = "MISSION_GET_TRIFFID_HEART_FOR_BOANN",
        var = "completed_boann_bring_triffid_heart",
    },
    dlg_cond_quest_list_kill_titan_beetle_for_boann_boann_quests_completed = {
        mission = "MISSION_KILL_TITAN_BEETLE_FOR_BOANN",
        var = "completed_boann_kill_titan_beetle",
    },
    dlg_cond_quest_list_kill_star_crown_hound_for_boann_boann_quests = {
        mission = "MISSION_KILL_STAR_CROWN_HOUND_FOR_BOANN",
        var = "completed_boann_kill_star_crown_hound",
    },
}

for handler_name, spec in pairs(BOANN_QUEST_COND_SPECS) do
    ccb.runtime.handler(handler_name, function(dctx)
        local u = dctx:speaker()
        return not core.has_mission(u, spec.mission)
            and core.global_num("Boann_Quests_Completed") >= 6
            and core.var_str(u, spec.var, "") ~= "yes"
    end)
end

ccb.runtime.handler("dlg_cond_outworld_confirm_leave_this_world", function()
    return services.npcs.count_allies(true) >= 1
end)

local PARACLESIAN_COMPUTER_SPECS = {
    { handler = "dlg_cond_friend_teach_paraclesian_computers_sure", traits = { "ARVORE", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" }, prof = "prof_paraclesian_computer_understanding", skill = "computer", high = true, asked = "asked_faction_npc_about_paraclesian_computer_teaching_high" },
    { handler = "dlg_cond_friend_teach_paraclesian_computers_no", traits = { "ARVORE", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" }, prof = "prof_paraclesian_computer_understanding", skill = "computer", high = false, asked = "asked_faction_npc_about_paraclesian_computer_teaching_low" },
    { handler = "dlg_cond_friend_teach_paraclesian_homullus_computers_sure", traits = { "HOMULLUS" }, prof = "prof_paraclesian_computer_understanding", skill = "computer", high = true, asked = "asked_faction_npc_about_paraclesian_computer_teaching_high" },
    { handler = "dlg_cond_friend_teach_paraclesian_homullus_computers_no", traits = { "HOMULLUS" }, prof = "prof_paraclesian_computer_understanding", skill = "computer", high = false, asked = "asked_faction_npc_about_paraclesian_computer_teaching_low" },
    { handler = "dlg_cond_friend_teach_paraclesian_electronics_sure", traits = { "ARVORE", "IERDE", "SALAMANDER", "UNDINE" }, prof = "prof_paraclesian_electronics_understanding", skill = "electronics", high = true, asked = "asked_faction_npc_about_paraclesian_electronics_teaching_high" },
    { handler = "dlg_cond_friend_teach_paraclesian_electronics_no", traits = { "ARVORE", "IERDE", "SALAMANDER", "UNDINE" }, prof = "prof_paraclesian_electronics_understanding", skill = "electronics", high = false, asked = "asked_faction_npc_about_paraclesian_electronics_teaching_low" },
    { handler = "dlg_cond_friend_teach_paraclesian_electronics_sure_2", traits = { "SYLPH" }, prof = "prof_paraclesian_electronics_understanding", skill = "electronics", high = true, asked = "asked_faction_npc_about_paraclesian_electronics_teaching_high" },
    { handler = "dlg_cond_friend_teach_paraclesian_sylph_electronics_no", traits = { "SYLPH" }, prof = "prof_paraclesian_electronics_understanding", skill = "electronics", high = false, asked = "asked_faction_npc_about_paraclesian_electronics_teaching_low" },
    { handler = "dlg_cond_friend_teach_paraclesian_homullus_electronics_sure", traits = { "HOMULLUS" }, prof = "prof_paraclesian_electronics_understanding", skill = "electronics", high = true, asked = "asked_faction_npc_about_paraclesian_electronics_teaching_high" },
    { handler = "dlg_cond_friend_teach_paraclesian_homullus_electronics_no", traits = { "HOMULLUS" }, prof = "prof_paraclesian_electronics_understanding", skill = "electronics", high = false, asked = "asked_faction_npc_about_paraclesian_electronics_teaching_low" },
}

for _, spec in ipairs(PARACLESIAN_COMPUTER_SPECS) do
    ccb.runtime.handler(spec.handler, function(dctx)
        local u = dctx:speaker()
        local npc = dctx:interlocutor()
        local skill_ok = spec.high and (core.skill(npc, spec.skill) >= 4) or (core.skill(npc, spec.skill) < 4)
        return core.has_any_trait(u, spec.traits)
            and core.proficiency(u, spec.prof, "percent") < 100
            and skill_ok
            and core.var_str(npc, spec.asked, "") ~= "yes"
    end)
end

ccb.runtime.handler("dlg_cond_xe_strange_event_brownie_meets_brownie_xe_strange_event_2", function(dctx)
    local u = dctx:speaker()
    return core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") < 3
        and not core.has_trait_bool(u, "UNKNOWING_CHANGELING_NOBLE")
end)

ccb.runtime.handler("dlg_cond_xe_strange_event_brownie_meets_brownie_xe_strange_event", function(dctx)
    return core.sum_traits_cat(dctx:speaker(), "FAIR_FOLK_COMMONER_BROWNIE", "ALL") >= 3
end)

ccb.runtime.handler("dlg_act_boann_intro", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    local tp = core.find_location(u, { terrain = "forest", match = "CONTAINS" }, { z = 0 })
    if tp then
        dctx:set("Boann_teleport", tp)
    end
    ccb.presentation.notice(dctx:expand_text(services.translate("Boann dismissively waves a hand before you can say anything, and you are enveloped by a swirl of multicolored lights.")))
    core.spawn_monster_pop(npc, "mon_wild_huntsman", 4 + services.random.native_int(0, 2), 2, 7)
    core.spawn_monster_pop(npc, "mon_wild_hunt_hound", 8 + services.random.native_int(0, 4), 4, 10)
    if u and tp then
        services.relocation.teleport_character(u, tp, { force = true })
    end
end)

ccb.runtime.handler("dlg_act_boann_1_bring_boann_jabberwock_heart_completed", function(dctx)
    core.consume_item(dctx:speaker(), "jabberwock_heart", 1, 0)
end)

local BOANN_REWARDS = {
    dlg_act_boann_1_boann_quests_completed_7 = "horse_tack",
    dlg_act_boann_1_boann_quests_completed_8 = "spellbook_hedge_clairvoyance_cone",
    dlg_act_boann_1_boann_quests_completed_2 = "mana_recharge_sphere",
    dlg_act_boann_1_boann_quests_completed_9 = "boann_insignia",
    dlg_act_boann_1_boann_quests_completed_5 = "winter_lord_estoc",
    dlg_act_boann_1_boann_quests_completed_4 = "väinämöinens_kantele",
    dlg_act_boann_1_boann_quests_completed_6 = "dream_attuning_necklace",
}

for handler_name, item_id in pairs(BOANN_REWARDS) do
    ccb.runtime.handler(handler_name, function(dctx)
        weather_glamour.complete_boann_quest_reward(dctx:speaker(), item_id)
    end)
end

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed", function()
    core.set_global("Boann_Quests_Completed", core.global_num("Boann_Quests_Completed") + 1)
end)

ccb.runtime.handler("dlg_act_boann_1_boann_quests_completed_3", function(dctx)
    local u = dctx:speaker()
    core.consume_item(u, "triffid_heart_chunk", 1, 0)
    local verdant_set = {
        "helmet_verdant", "armor_verdant_cuirass", "gauntlets_verdant",
        "leg_guards_verdant", "boots_verdant", "cloak_verdant",
    }
    for _, item_id in ipairs(verdant_set) do
        core.receive_item(u, item_id, 1)
    end
    core.set_global("Boann_Quests_Completed", core.global_num("Boann_Quests_Completed") + 1)
end)

ccb.runtime.handler("dlg_act_shared_boann_quests_accepted", function()
    core.set_global("Boann_Quests_Accepted", core.global_num("Boann_Quests_Accepted") + 1)
end)

ccb.runtime.handler("dlg_act_friend", function(dctx)
    core.add_proficiency_progress(dctx:interlocutor(), "prof_paraclesian_computer_understanding", 100, "percent", true, "+=")
end)

ccb.runtime.handler("dlg_act_friend_2", function(dctx)
    core.add_proficiency_progress(dctx:interlocutor(), "prof_paraclesian_electronics_understanding", 100, "percent", true, "+=")
end)

local BROWNIE_DISAPPEAR_HANDLERS = {
    "dlg_act_xe_strange_event_brownie_meets_brownie",
    "dlg_act_xe_strange_event_brownie_meets_brownie_2",
    "dlg_act_xe_strange_event_brownie_few_brownie_traits_yet",
    "dlg_act_xe_strange_event_brownie_medium_brownie_traits",
    "dlg_act_xe_strange_event_brownie_you_are_noble",
}

for _, handler_name in ipairs(BROWNIE_DISAPPEAR_HANDLERS) do
    ccb.runtime.handler(handler_name, function(dctx)
        local npc = dctx:interlocutor()
        if npc then
            services.characters.die(npc)
        end
    end)
end
