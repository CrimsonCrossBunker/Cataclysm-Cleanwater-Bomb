local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local weather_glamour = require("logic.shared.weather_glamour")
local services = ccb.services

local BLOODFEED_BANNED_TRAITS = {
    "ACIDBLOOD", "THRESH_CRUSTACEAN", "THRESH_INSECT",
    "THRESH_CEPHALOPOD", "THRESH_GASTROPOD", "BLOOD_OF_SAINTS", "VAMPIRE",
}

local function follower_can_donate_blood(u, npc)
    return not core.has_flag(npc, "BLEED_IMMUNE")
        and not core.has_any_trait(npc, BLOODFEED_BANNED_TRAITS)
        and core.has_any_trait(u, { "VAMPIRE", "DHAMPIR_FANGS" })
end

local function is_sacrificial_friend_ready(u, npc)
    return core.npc_opinion(npc, "trust") >= 10
        and core.npc_opinion(npc, "value") >= 10
        and core.has_mission(u, "KILL_YOUR_BEST_FRIEND")
        and core.var_str(u, "best_friend", "") ~= "yes"
end

local function modify_human_blood(actor, delta)
    local vg = core.safe_id("vitamin", "human_blood_vitamin")
    if actor and vg then
        services.needs.modify_vitamin(actor, vg, math.floor(delta))
    end
end

local function apply_follower_hypnotic_gaze(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    modify_human_blood(u, -150)
    local power = 2
        + (formulas.vampire_total_tier_one_traits_plus_potency(u) * 0.5)
        + (formulas.vampire_total_tier_two_traits(u) * 0.75)
        + (formulas.vampire_total_tier_three_traits(u) * 1.2)
        + (formulas.vampire_total_tier_four_traits_plus_potence(u) * 2.5)
        + (formulas.vampire_total_tier_five_traits_plus_cauldron(u) * 3.5)
    dctx:set("vampire_hypnotic_gaze_power_level", power)
    core.add_effect(npc, "effect_vampire_hypnotism", power)
    core.add_effect(npc, "dazed", power)
end

local function apply_owed_help_sample_batch(sold_delta, transitions)
    local total = core.global_num("sold_arvore_sample_to_bloodthorne_hunter") + sold_delta
    core.set_global("sold_arvore_sample_to_bloodthorne_hunter", total)
    local spec = transitions[total]
    if not spec then
        return
    end
    local cur_half = core.global_num("owed_help_from_bloodthorne_transaction")
    if spec.threshold and cur_half > spec.threshold then
        core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") + spec.high_help)
        core.set_global("owed_help_from_bloodthorne_transaction", cur_half + spec.high_half)
    else
        if spec.low_help and spec.low_help ~= 0 then
            core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") + spec.low_help)
        end
        if spec.low_half and spec.low_half ~= 0 then
            core.set_global("owed_help_from_bloodthorne_transaction", cur_half + spec.low_half)
        end
    end
end

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_line_npc_randomize_book_find", function()
    return core.global_num("npc_randomize_book_find_mission") == 1
end)
ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_no_npc_randomize_book_find_2", function()
    return core.global_num("npc_randomize_book_find_mission") == 2
end)
ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_no_npc_randomize_book_find_3", function()
    return core.global_num("npc_randomize_book_find_mission") == 3
end)
ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_no_npc_randomize_book_find", function()
    return core.global_num("npc_randomize_book_find_mission") > 3
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_line_npc_randomize_game", function()
    return core.global_num("npc_randomize_game_find_mission") == 1
end)
ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_no_npc_randomize_game_2", function()
    return core.global_num("npc_randomize_game_find_mission") == 2
end)
ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_no_npc_randomize_game_find", function()
    return core.global_num("npc_randomize_game_find_mission") == 3
end)
ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_no_npc_randomize_game_3", function()
    return core.global_num("npc_randomize_game_find_mission") > 3
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_sacrifice_mission", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return is_sacrificial_friend_ready(u, npc)
        and not core.has_mission(u, "mission_best_friend_bookhunt1")
        and not core.has_mission(u, "mission_best_friend_bookhunt2")
        and not core.has_mission(u, "mission_best_friend_bookhunt3")
        and not core.has_mission(u, "mission_best_friend_gamehunt1")
        and not core.has_mission(u, "mission_best_friend_gamehunt2")
        and not core.has_mission(u, "mission_best_friend_gamehunt3")
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_sacrifice_mission_2", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    local has_game = core.has_mission(u, "mission_best_friend_gamehunt1")
        or core.has_mission(u, "mission_best_friend_gamehunt2")
        or core.has_mission(u, "mission_best_friend_gamehunt3")
    return has_game and is_sacrificial_friend_ready(u, npc)
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_sacrifice", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return core.npc_opinion(npc, "trust") >= 10
        and core.npc_opinion(npc, "value") >= 10
        and core.has_mission(u, "KILL_YOUR_BEST_FRIEND")
        and core.var_str(u, "best_friend", "") == "yes"
        and not core.has_trait_bool(npc, "VAMPIRE_SACRIFICE")
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_not_sacrifice", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return core.npc_opinion(npc, "trust") <= 9
        and core.npc_opinion(npc, "value") <= 9
        and core.has_mission(u, "KILL_YOUR_BEST_FRIEND")
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_vampire_exodii_merchant_vampire_gear", function(dctx)
    local u = dctx:speaker()
    return core.skill(u, "deduction") >= 4 or core.stat(u, "intelligence") >= 14
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talk_exodii_merchant_vampire", function(dctx)
    return core.skill(dctx:speaker(), "deduction") >= 2
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_bloodfeed_nope", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return (core.npc_opinion(npc, "trust") <= 0 or core.npc_opinion(npc, "value") <= 0)
        and follower_can_donate_blood(u, npc)
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_bloodfeed_yes", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return follower_can_donate_blood(u, npc)
        and core.npc_opinion(npc, "trust") >= 10
        and core.npc_opinion(npc, "value") >= 10
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_bloodfeed_kinda", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    local trust = core.npc_opinion(npc, "trust")
    local value = core.npc_opinion(npc, "value")
    return follower_can_donate_blood(u, npc)
        and not (trust >= 10 and value >= 10)
        and trust > 0
        and value > 0
end)

ccb.runtime.handler("dlg_cond_master_mortal_mind_none", function(dctx)
    return core.vitamin(dctx:speaker(), "human_blood_vitamin") > -501
end)
ccb.runtime.handler("dlg_cond_master_mortal_mind_your_new_renfield", function(dctx)
    return core.vitamin(dctx:speaker(), "human_blood_vitamin") > 2501
end)
ccb.runtime.handler("dlg_cond_master_mortal_mind_none_2", function(dctx)
    return core.vitamin(dctx:speaker(), "human_blood_vitamin") <= -501
end)

ccb.runtime.handler("dlg_cond_vampire_mentor_vampire_mentor_blood_gift_research", function(dctx)
    local u = dctx:speaker()
    return not core.has_any_trait(u, { "VAMPIRE_ANATHEMA", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" })
        and (not core.know_recipe(u, "xe_vampire_blood_gift_research")
            or not core.know_recipe(u, "xe_vampire_blood_gift_refinement_research"))
        and core.var_str(u, "told_about_trueness", "") == "yes"
end)

ccb.runtime.handler("dlg_cond_vampire_mentor_truevamp_vampire_mentor_blood_gift_research", function(dctx)
    return not core.know_recipe(dctx:speaker(), "xe_vampire_blood_gift_research")
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_sell_samples_choices_sold_arvore_2", function()
    return core.global_num("sold_arvore_sample_to_bloodthorne_hunter") == 0
end)
ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_sell_samples_choices_sold_arvore", function()
    return core.global_num("sold_arvore_sample_to_bloodthorne_hunter") == 1
end)
ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_sell_samples_choices_sold_arvore_3", function()
    return core.global_num("sold_arvore_sample_to_bloodthorne_hunter") < 6
end)

ccb.runtime.handler("dlg_cond_hunter_choices_vampire_hunters_owed_help", function()
    return core.global_num("vampire_hunters_owed_help") > 0
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_vampire_hunter_quest_completed_vampire", function(dctx)
    return not core.has_trait_bool(dctx:speaker(), "VAMPIRE")
        and core.global_num("Vampire_Hunter_Quest_Completed") < 3
        and core.global_num("Vampire_Hunter_Quest_Accepted") < 3
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_vampire_hunter_leader_cure_or_kill", function(dctx)
    local u = dctx:speaker()
    return not core.has_trait_bool(u, "VAMPIRE")
        and not core.has_mission(u, "MISSION_VAMPIRE_HUNTER_LEADER_CURE_OR_KILL_TARGET")
        and core.var_str(u, "completed_hunters_kill_or_cure_target", "") ~= "yes"
        and core.global_num("Vampire_Hunter_Quest_Completed") == 3
        and core.global_num("Vampire_Hunter_Quest_Accepted") == 3
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_vampire_hunter_quest_completed", function(dctx)
    return not core.has_trait_bool(dctx:speaker(), "VAMPIRE")
        and core.global_num("Vampire_Hunter_Quest_Completed") >= 4
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_missions_choices_vampire_hunter_quest", function()
    return core.global_num("Vampire_Hunter_Quest_Accepted") < 3
end)

ccb.runtime.handler("dlg_cond_hunter_mundane_vampire_hunters_owed_help", function()
    return core.global_num("vampire_hunters_owed_help") >= 1
end)
ccb.runtime.handler("dlg_cond_hunter_mundane_train_vampire_hunters_owed_help", function()
    return core.global_num("vampire_hunters_owed_help") < 1
end)

ccb.runtime.handler("dlg_act_friend_npc_randomize_book_find_mission", function()
    core.set_global("npc_randomize_book_find_mission", services.random.native_int(0, 3))
end)

local MIND_BLOOD_COSTS = {
    dlg_act_master_mortal_mind_vitamin_human_blood_vitamin_2 = { upg = -50, base = -100 },
    dlg_act_master_mortal_mind_vitamin_human_blood_vitamin_3 = { upg = -250, base = -500 },
    dlg_act_master_mortal_mind_vitamin_human_blood_vitamin = { upg = -1500, base = -3000 },
}

for handler_name, costs in pairs(MIND_BLOOD_COSTS) do
    ccb.runtime.handler(handler_name, function(dctx)
        local u = dctx:speaker()
        modify_human_blood(u, core.has_trait_bool(u, "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE") and costs.upg or costs.base)
    end)
end

local MENTOR_VANISH_HANDLERS = {
    "dlg_act_vampire_mentor",
    "dlg_act_vampire_mentor_killing",
    "dlg_act_vampire_mentor_cure",
    "dlg_act_vampire_mentor_killing_help",
}

for _, handler_name in ipairs(MENTOR_VANISH_HANDLERS) do
    ccb.runtime.handler(handler_name, function(dctx)
        local npc = dctx:interlocutor()
        if npc then
            services.characters.die(npc)
        end
        core.msg("The mentor vanishes in a fine mist.", "neutral", dctx:speaker(), npc)
    end)
end

ccb.runtime.handler("dlg_act_vampire_mentor_blood_gift_research_vampire_mentor_blood_gift", function(dctx)
    local u = dctx:speaker()
    core.learn_recipe(u, "xe_vampire_blood_gift_research")
    core.learn_recipe(u, "xe_vampire_blood_gift_refinement_research")
    core.learn_recipe(u, "xe_vampire_blood_weaknesses_reshuffle")
end)

ccb.runtime.handler("dlg_act_vampire_mentor_blood_gift_research_learned", function(dctx)
    core.msg("You learn how to expand your blood gifts and how to change your vampiric weaknesses.", "good", dctx:speaker())
end)

ccb.runtime.handler("dlg_act_vampire_mentor_vampire_mentor_gather_tier_5", function(dctx)
    core.receive_item(dctx:speaker(), "vampire_mentor_book", 1)
end)

ccb.runtime.handler("dlg_act_vampire_mentor_book_need_new", function(dctx)
    local npc = dctx:interlocutor()
    local u = dctx:speaker()
    if npc and u then
        local pay = services.trade.pay(npc, u, 10000)
        if pay.ok and pay.value == true then
            core.receive_item(u, "vampire_mentor_book", 1)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_mentor_chat", function(dctx)
    core.add_morale(dctx:speaker(), "morale_chat_uncaring", -10, -20, 7200, 3600)
end)

ccb.runtime.handler("dlg_act_vampire_mission_target_cure", function(dctx)
    local npc = dctx:interlocutor()
    if npc then
        services.characters.die(npc)
    end
    ccb.presentation.notice(dctx:expand_text(services.translate("<npc_name> thanks you for the cure and departs.")))
end)

ccb.runtime.handler("dlg_act_vampire_mission_target_cure_convinced", function(dctx)
    local npc = dctx:interlocutor()
    if npc then
        services.characters.die(npc)
    end
    ccb.presentation.notice(dctx:expand_text(services.translate("<npc_name> reluctantly takes the cure and departs.")))
end)

ccb.runtime.handler("dlg_act_stole_item_vitamin_human_blood_vitamin_vampire_hypnotic_gaze", apply_follower_hypnotic_gaze)
ccb.runtime.handler("dlg_act_mug_vitamin_human_blood_vitamin_vampire_hypnotic_gaze_power", apply_follower_hypnotic_gaze)

local SAMPLE_TRANSITIONS_1 = {
    [1] = { high_help = 1, low_help = 1, high_half = 0, low_half = 0 },
    [2] = { threshold = 1, high_help = 1, high_half = -2, low_help = 0, low_half = 1 },
    [6] = { threshold = 2, high_help = 1, high_half = -3, low_help = 0, low_half = 1 },
}
local SAMPLE_TRANSITIONS_5 = {
    [5] = { low_help = 3, low_half = 0 },
    [6] = { low_help = 2, low_half = 1 },
    [7] = { low_help = 2, low_half = 2 },
    [8] = { low_help = 2, low_half = 0 },
    [9] = { low_help = 1, low_half = 2 },
    [10] = { threshold = 0, high_help = 2, high_half = -1, low_help = 1, low_half = 2 },
}
local SAMPLE_TRANSITIONS_10 = {
    [10] = { low_help = 4, low_half = 2 },
    [11] = { low_help = 4, low_half = 0 },
    [12] = { low_help = 3, low_half = 2 },
    [15] = { threshold = 1, high_help = 4, high_half = -2, low_help = 3, low_half = 1 },
}

ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_sell_samples_sold_arvore_sample_to_2", function()
    apply_owed_help_sample_batch(1, SAMPLE_TRANSITIONS_1)
end)
ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_sell_samples_sold_arvore_sample_to_3", function()
    apply_owed_help_sample_batch(5, SAMPLE_TRANSITIONS_5)
end)
ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_sell_samples_sold_arvore_sample_to", function()
    apply_owed_help_sample_batch(10, SAMPLE_TRANSITIONS_10)
end)

ccb.runtime.handler("dlg_act_hunter_doctor_intro_vampire_hunters_owed_help", function()
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") + 3)
end)

ccb.runtime.handler("dlg_act_hunter_doctor_intro_vampire_hunters_owed_help_2", function(dctx)
    local npc = dctx:interlocutor()
    local u = dctx:speaker()
    if npc and u then
        services.trade.pay(npc, u, -2000)
    end
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 1)
end)

local HUNTER_HELP_REWARDS = {
    dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire = 3,
    dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire_2 = 5,
    dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire_4 = 6,
    dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire_3 = 7,
}

for handler_name, help_amt in pairs(HUNTER_HELP_REWARDS) do
    ccb.runtime.handler(handler_name, function()
        weather_glamour.complete_vampire_hunter_quest_help(help_amt)
    end)
end

ccb.runtime.handler("dlg_act_vampire_hunter_leader_missions_vampire_hunter_quest_accepted", function()
    core.set_global("Vampire_Hunter_Quest_Accepted", core.global_num("Vampire_Hunter_Quest_Accepted") + 1)
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_mission_cure_or_kill_vampire_hunter_quest", function(dctx)
    core.set_global("Vampire_Hunter_Quest_Accepted", core.global_num("Vampire_Hunter_Quest_Accepted") + 1)
    core.receive_item(dctx:speaker(), "blood_treatment", 1, "bottle_plastic")
end)

ccb.runtime.handler("dlg_act_hunter_mundane_vampire_hunters_owed_help", function(dctx)
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 1)
    core.receive_item(dctx:speaker(), "jerky", 5)
end)

ccb.runtime.handler("dlg_act_hunter_mundane_train_vampire_hunters_owed_help", function(dctx)
    local npc = dctx:interlocutor()
    local u = dctx:speaker()
    if npc and u then
        services.trade.pay(npc, u, -2500)
    end
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 1)
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_offer_cure_choices_human_blood", function()
    return core.global_num("human_blood_vitamin") > 0
end)

local CURE_HP_PARTS = { "head", "torso", "arm_l", "arm_r", "leg_l", "leg_r" }

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_offer_cure_human_blood_vitamin_2", function(dctx)
    if core.global_num("human_blood_vitamin") >= 1 then
        return false
    end
    local u = dctx:speaker()
    local threshold = formulas.vampire_bloodthorne_maximal_cure_damage(u)
    for _, bp in ipairs(CURE_HP_PARTS) do
        if core.char_hp(u, bp, false) < threshold then
            return false
        end
    end
    return true
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_offer_cure_human_blood_vitamin", function(dctx)
    if core.global_num("human_blood_vitamin") >= 1 then
        return false
    end
    local u = dctx:speaker()
    local threshold = formulas.vampire_bloodthorne_maximal_cure_damage(u)
    for _, bp in ipairs(CURE_HP_PARTS) do
        if core.char_hp(u, bp, false) < threshold then
            return true
        end
    end
    return false
end)

ccb.runtime.handler("dlg_cond_hunter_doctor_choices_vampire_hunters_owed_help", function()
    return core.global_num("vampire_hunters_owed_help") > 0
end)
ccb.runtime.handler("dlg_cond_hunter_doctor_vampire_hunters_owed_help_3", function()
    return core.global_num("vampire_hunters_owed_help") < 1
end)
ccb.runtime.handler("dlg_cond_hunter_doctor_vampire_hunters_owed_help", function()
    return core.global_num("vampire_hunters_owed_help") >= 1
end)
ccb.runtime.handler("dlg_cond_hunter_doctor_vampire_hunters_owed_help_2", function()
    return core.global_num("vampire_hunters_owed_help") > 1
end)

ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_bloodthorne_druid_purge_vampirism_in", function(dctx)
    hooks.call("xedra:vampire.bloodthorne_druid_purge_vampirism_in_other", {
        actor = services.characters.avatar(),
        target = dctx:interlocutor(),
    })
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_2", function()
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") + 10)
end)
ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_3", function()
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") + 3)
end)
ccb.runtime.handler("dlg_act_hunter_doctor", function(dctx)
    local u = dctx:speaker()
    if u then
        services.characters.adjust(u, { cash = -2000 })
    end
end)
ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help", function(dctx)
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 1)
    core.spawn_item(dctx:speaker(), "blood_treatment", 3, false, false, "bottle_plastic")
end)
ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_4", function()
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 1)
end)
ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_6", function()
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 2)
end)
ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_5", function(dctx)
    local u = dctx:speaker()
    if u then
        services.characters.adjust(u, { cash = 2000 })
    end
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") - 1)
end)
ccb.runtime.handler("dlg_act_vampire_hunter_leader_vampire_hunters_perma_hostile", function(dctx)
    hooks.call("xedra:vampire.hunters_perma_hostile", {
        actor = dctx:speaker(),
        target = dctx:interlocutor(),
    })
end)
