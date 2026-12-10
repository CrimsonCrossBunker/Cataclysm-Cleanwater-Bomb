-- Xedra_Evolved dialogue_vampire
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_line_npc_randomize_book_find", function(ctx)
    return (H.global_var_num("npc_randomize_book_find_mission") == 1)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_no_npc_randomize_book_find_2", function(ctx)
    return (H.global_var_num("npc_randomize_book_find_mission") == 2)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_no_npc_randomize_book_find_3", function(ctx)
    return (H.global_var_num("npc_randomize_book_find_mission") == 3)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_no_npc_randomize_book_find", function(ctx)
    return (H.global_var_num("npc_randomize_book_find_mission") > 3)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_line_npc_randomize_game", function(ctx)
    return (H.global_var_num("npc_randomize_game_find_mission") == 1)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_no_npc_randomize_game_2", function(ctx)
    return (H.global_var_num("npc_randomize_game_find_mission") == 2)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_no_npc_randomize_game_find", function(ctx)
    return (H.global_var_num("npc_randomize_game_find_mission") == 3)
end)

ccb.runtime.handler("dlg_cond_friend_follower_sacrifice_mission_2_no_npc_randomize_game_3", function(ctx)
    return (H.global_var_num("npc_randomize_game_find_mission") > 3)
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_sacrifice_mission", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10) and H.char_has_mission(H.u(ctx), "KILL_YOUR_BEST_FRIEND") and (not (H.char_has_mission(H.u(ctx), "mission_best_friend_bookhunt1"))) and (not (H.char_has_mission(H.u(ctx), "mission_best_friend_bookhunt2"))) and (not (H.char_has_mission(H.u(ctx), "mission_best_friend_bookhunt3"))) and (not (H.char_has_mission(H.u(ctx), "mission_best_friend_gamehunt1"))) and (not (H.char_has_mission(H.u(ctx), "mission_best_friend_gamehunt2"))) and (not (H.char_has_mission(H.u(ctx), "mission_best_friend_gamehunt3"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "best_friend", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_sacrifice_mission_2", function(ctx)
    return ((H.char_has_mission(H.u(ctx), "mission_best_friend_gamehunt1") or H.char_has_mission(H.u(ctx), "mission_best_friend_gamehunt2") or H.char_has_mission(H.u(ctx), "mission_best_friend_gamehunt3")) and (H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10) and H.char_has_mission(H.u(ctx), "KILL_YOUR_BEST_FRIEND") and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "best_friend", "")))))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_sacrifice", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10) and H.char_has_mission(H.u(ctx), "KILL_YOUR_BEST_FRIEND") and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "best_friend", ""))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE_SACRIFICE") == 1)))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_not_sacrifice", function(ctx)
    return ((H.npc_opinion(H.npc(ctx), "trust") <= 9) and (H.npc_opinion(H.npc(ctx), "value") <= 9) and H.char_has_mission(H.u(ctx), "KILL_YOUR_BEST_FRIEND"))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_vampire_exodii_merchant_vampire_gear", function(ctx)
    return ((H.char_skill(H.u(ctx), "deduction") >= 4) or (H.char_stat(H.u(ctx), "intelligence") >= (14)))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talk_exodii_merchant_vampire", function(ctx)
    return (H.char_skill(H.u(ctx), "deduction") >= 2)
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_bloodfeed_nope", function(ctx)
    return (((H.npc_opinion(H.npc(ctx), "trust") <= 0) or (H.npc_opinion(H.npc(ctx), "value") <= 0)) and (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "DHAMPIR_FANGS" }))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_bloodfeed_yes", function(ctx)
    return ((not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10) and H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "DHAMPIR_FANGS" }))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_bloodfeed_kinda", function(ctx)
    return ((not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not ((H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10))) and (H.npc_opinion(H.npc(ctx), "trust") > 0) and (H.npc_opinion(H.npc(ctx), "value") > 0) and H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "DHAMPIR_FANGS" }))
end)

ccb.runtime.handler("dlg_cond_master_mortal_mind_none", function(ctx)
    return (H.char_vitamin(H.u(ctx), "human_blood_vitamin") > (-501))
end)

ccb.runtime.handler("dlg_cond_master_mortal_mind_your_new_renfield", function(ctx)
    return (H.char_vitamin(H.u(ctx), "human_blood_vitamin") > 2501)
end)

ccb.runtime.handler("dlg_cond_master_mortal_mind_none_2", function(ctx)
    return (H.char_vitamin(H.u(ctx), "human_blood_vitamin") <= (-501))
end)

ccb.runtime.handler("dlg_cond_vampire_mentor_vampire_mentor_blood_gift_research", function(ctx)
    return ((not (H.char_has_any_trait(H.u(ctx), { "VAMPIRE_ANATHEMA", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" }))) and ((not (H.char_know_recipe(H.u(ctx), "xe_vampire_blood_gift_research"))) or (not (H.char_know_recipe(H.u(ctx), "xe_vampire_blood_gift_refinement_research")))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "told_about_trueness", ""))))
end)

ccb.runtime.handler("dlg_cond_vampire_mentor_truevamp_vampire_mentor_blood_gift_research", function(ctx)
    return (not (H.char_know_recipe(H.u(ctx), "xe_vampire_blood_gift_research")))
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_sell_samples_choices_sold_arvore_2", function(ctx)
    return (H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter") == 0)
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_sell_samples_choices_sold_arvore", function(ctx)
    return (H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter") == 1)
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_sell_samples_choices_sold_arvore_3", function(ctx)
    return (H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter") < 6)
end)

ccb.runtime.handler("dlg_cond_hunter_choices_vampire_hunters_owed_help", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") > 0)
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_vampire_hunter_quest_completed_vampire", function(ctx)
    return ((not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1)) and (H.global_var_num("Vampire_Hunter_Quest_Completed") < 3) and (H.global_var_num("Vampire_Hunter_Quest_Accepted") < 3))
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_vampire_hunter_leader_cure_or_kill", function(ctx)
    return ((not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1)) and (not (H.char_has_mission(H.u(ctx), "MISSION_VAMPIRE_HUNTER_LEADER_CURE_OR_KILL_TARGET"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "completed_hunters_kill_or_cure_target", "")))) and (H.global_var_num("Vampire_Hunter_Quest_Completed") == 3) and (H.global_var_num("Vampire_Hunter_Quest_Accepted") == 3))
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_vampire_hunter_quest_completed", function(ctx)
    return ((not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1)) and (H.global_var_num("Vampire_Hunter_Quest_Completed") >= 4))
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_leader_missions_choices_vampire_hunter_quest", function(ctx)
    return (H.global_var_num("Vampire_Hunter_Quest_Accepted") < 3)
end)

ccb.runtime.handler("dlg_cond_hunter_mundane_vampire_hunters_owed_help", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") >= 1)
end)

ccb.runtime.handler("dlg_cond_hunter_mundane_train_vampire_hunters_owed_help", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") < 1)
end)

ccb.runtime.handler("dlg_act_friend_npc_randomize_book_find_mission", function(ctx)
    H.set_var("global", nil, ctx, "npc_randomize_book_find_mission", services.random.native_int(0, H.round_half_away(3)))
end)

ccb.runtime.handler("dlg_act_master_mortal_mind_vitamin_human_blood_vitamin_2", function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE") == 1 then
        local _a42 = H.u(ctx)
        local _vg43 = H.safe_id("vitamin", "human_blood_vitamin")
        if _a42 and _vg43 then services.needs.modify_vitamin(_a42, _vg43, math.floor(-(50))) end
    else
        local _a44 = H.u(ctx)
        local _vg45 = H.safe_id("vitamin", "human_blood_vitamin")
        if _a44 and _vg45 then services.needs.modify_vitamin(_a44, _vg45, math.floor(-(100))) end
    end
end)

ccb.runtime.handler("dlg_act_master_mortal_mind_vitamin_human_blood_vitamin_3", function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE") == 1 then
        local _a46 = H.u(ctx)
        local _vg47 = H.safe_id("vitamin", "human_blood_vitamin")
        if _a46 and _vg47 then services.needs.modify_vitamin(_a46, _vg47, math.floor(-(250))) end
    else
        local _a48 = H.u(ctx)
        local _vg49 = H.safe_id("vitamin", "human_blood_vitamin")
        if _a48 and _vg49 then services.needs.modify_vitamin(_a48, _vg49, math.floor(-(500))) end
    end
end)

ccb.runtime.handler("dlg_act_master_mortal_mind_vitamin_human_blood_vitamin", function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE_MASTER_MORTAL_MIND_UPGRADE") == 1 then
        local _a50 = H.u(ctx)
        local _vg51 = H.safe_id("vitamin", "human_blood_vitamin")
        if _a50 and _vg51 then services.needs.modify_vitamin(_a50, _vg51, math.floor(-(1500))) end
    else
        local _a52 = H.u(ctx)
        local _vg53 = H.safe_id("vitamin", "human_blood_vitamin")
        if _a52 and _vg53 then services.needs.modify_vitamin(_a52, _vg53, math.floor(-(3000))) end
    end
end)

ccb.runtime.handler("dlg_act_vampire_mentor", function(ctx)
    local _n54 = H.npc(ctx)
    if _n54 then services.characters.die(_n54) end
    services.messages.add(ctx:expand_text(services.translate("The mentor vanishes in a fine mist.")), "neutral")
end)

ccb.runtime.handler("dlg_act_vampire_mentor_killing", function(ctx)
    local _n55 = H.npc(ctx)
    if _n55 then services.characters.die(_n55) end
    services.messages.add(ctx:expand_text(services.translate("The mentor vanishes in a fine mist.")), "neutral")
end)

ccb.runtime.handler("dlg_act_vampire_mentor_blood_gift_research_vampire_mentor_blood_gift", function(ctx)
    H.learn_recipe(H.u(ctx), "xe_vampire_blood_gift_research")
    H.learn_recipe(H.u(ctx), "xe_vampire_blood_gift_refinement_research")
    H.learn_recipe(H.u(ctx), "xe_vampire_blood_weaknesses_reshuffle")
end)

ccb.runtime.handler("dlg_act_vampire_mentor_blood_gift_research_learned", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You learn how to expand your blood gifts and how to change your vampiric weaknesses.")), "good")
end)

ccb.runtime.handler("dlg_act_vampire_mentor_vampire_mentor_gather_tier_5", function(ctx)
    H.receive_item(H.u(ctx), "vampire_mentor_book", 1, nil)
end)

ccb.runtime.handler("dlg_act_vampire_mentor_book_need_new", function(ctx)
    local _n56, _u57 = H.npc(ctx), H.u(ctx)
    if _n56 and _u57 then
        local _pay58 = services.trade.pay(_n56, _u57, 10000)
        if _pay58.ok and _pay58.value == true then
            H.receive_item(_u57, "vampire_mentor_book", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_vampire_mentor_cure", function(ctx)
    local _n59 = H.npc(ctx)
    if _n59 then services.characters.die(_n59) end
    services.messages.add(ctx:expand_text(services.translate("The mentor vanishes in a fine mist.")), "neutral")
end)

ccb.runtime.handler("dlg_act_vampire_mentor_killing_help", function(ctx)
    local _n60 = H.npc(ctx)
    if _n60 then services.characters.die(_n60) end
    services.messages.add(ctx:expand_text(services.translate("The mentor vanishes in a fine mist.")), "neutral")
end)

ccb.runtime.handler("dlg_act_mentor_chat", function(ctx)
    H.add_morale(H.u(ctx), "morale_chat_uncaring", -10, -20, 7200, 3600)
end)

ccb.runtime.handler("dlg_act_vampire_mission_target_cure", function(ctx)
    local _n61 = H.npc(ctx)
    if _n61 then services.characters.die(_n61) end
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> thanks you for the cure and departs.")))
end)

ccb.runtime.handler("dlg_act_vampire_mission_target_cure_convinced", function(ctx)
    local _n62 = H.npc(ctx)
    if _n62 then services.characters.die(_n62) end
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> reluctantly takes the cure and departs.")))
end)

ccb.runtime.handler("dlg_act_stole_item_vitamin_human_blood_vitamin_vampire_hypnotic_gaze", function(ctx)
    local _a65 = H.u(ctx)
    local _vg66 = H.safe_id("vitamin", "human_blood_vitamin")
    if _a65 and _vg66 then services.needs.modify_vitamin(_a65, _vg66, math.floor(-(150))) end
    H.set_var("context", nil, ctx, "vampire_hypnotic_gaze_power_level", (((((2 + (H.jmath_vampire_total_tier_one_traits_plus_potency(ctx) * 0.5)) + (H.jmath_vampire_total_tier_two_traits(ctx) * 0.75)) + (H.jmath_vampire_total_tier_three_traits(ctx) * 1.2)) + (H.jmath_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H.jmath_vampire_total_tier_five_traits_plus_cauldron(ctx) * 3.5)))
    H.add_effect(H.npc(ctx), "effect_vampire_hypnotism", (ctx:get_number("vampire_hypnotic_gaze_power_level") or 0))
    H.add_effect(H.npc(ctx), "dazed", (ctx:get_number("vampire_hypnotic_gaze_power_level") or 0))
end)

ccb.runtime.handler("dlg_act_mug_vitamin_human_blood_vitamin_vampire_hypnotic_gaze_power", function(ctx)
    local _a69 = H.u(ctx)
    local _vg70 = H.safe_id("vitamin", "human_blood_vitamin")
    if _a69 and _vg70 then services.needs.modify_vitamin(_a69, _vg70, math.floor(-(150))) end
    H.set_var("context", nil, ctx, "vampire_hypnotic_gaze_power_level", (((((2 + (H.jmath_vampire_total_tier_one_traits_plus_potency(ctx) * 0.5)) + (H.jmath_vampire_total_tier_two_traits(ctx) * 0.75)) + (H.jmath_vampire_total_tier_three_traits(ctx) * 1.2)) + (H.jmath_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H.jmath_vampire_total_tier_five_traits_plus_cauldron(ctx) * 3.5)))
    H.add_effect(H.npc(ctx), "effect_vampire_hypnotism", (ctx:get_number("vampire_hypnotic_gaze_power_level") or 0))
    H.add_effect(H.npc(ctx), "dazed", (ctx:get_number("vampire_hypnotic_gaze_power_level") or 0))
end)

ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_sell_samples_sold_arvore_sample_to_2", function(ctx)
    H.set_var("global", nil, ctx, "sold_arvore_sample_to_bloodthorne_hunter", (H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter")) + 1)
    local switch_val = H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter")
    if switch_val == 1 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + 1)
    elseif switch_val == 2 then
        if H.global_var_num("owed_help_from_bloodthorne_transaction") > 1 then
            H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + 1)
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) - (2))
        else
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + 1)
        end
    elseif switch_val == 6 then
        if H.global_var_num("owed_help_from_bloodthorne_transaction") > 2 then
            H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + 1)
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) - (3))
        else
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + 1)
        end
    end
end)

ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_sell_samples_sold_arvore_sample_to_3", function(ctx)
    H.set_var("global", nil, ctx, "sold_arvore_sample_to_bloodthorne_hunter", (H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter")) + (5))
    local switch_val = H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter")
    if switch_val == 5 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (3))
    elseif switch_val == 6 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (2))
        H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + 1)
    elseif switch_val == 7 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (2))
        H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + (2))
    elseif switch_val == 8 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (2))
    elseif switch_val == 9 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (1))
        H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + (2))
    elseif switch_val == 10 then
        if H.global_var_num("owed_help_from_bloodthorne_transaction") > 0 then
            H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (2))
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) - 1)
        else
            H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + 1)
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + (2))
        end
    end
end)

ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_sell_samples_sold_arvore_sample_to", function(ctx)
    H.set_var("global", nil, ctx, "sold_arvore_sample_to_bloodthorne_hunter", (H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter")) + (10))
    local switch_val = H.global_var_num("sold_arvore_sample_to_bloodthorne_hunter")
    if switch_val == 10 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (4))
        H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + (2))
    elseif switch_val == 11 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (4))
    elseif switch_val == 12 then
        H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (3))
        H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + (2))
    elseif switch_val == 15 then
        if H.global_var_num("owed_help_from_bloodthorne_transaction") > 1 then
            H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (4))
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) - (2))
        else
            H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (3))
            H.set_var("global", nil, ctx, "owed_help_from_bloodthorne_transaction", (H.global_var_num("owed_help_from_bloodthorne_transaction")) + 1)
        end
    end
end)

ccb.runtime.handler("dlg_act_hunter_doctor_intro_vampire_hunters_owed_help", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (3))
end)

ccb.runtime.handler("dlg_act_hunter_doctor_intro_vampire_hunters_owed_help_2", function(ctx)
    local _n79, _u80 = H.npc(ctx), H.u(ctx)
    if _n79 and _u80 then services.trade.pay(_n79, _u80, -2000) end
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - 1)
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire", function(ctx)
    H.set_var("global", nil, ctx, "Vampire_Hunter_Quest_Completed", (H.global_var_num("Vampire_Hunter_Quest_Completed")) + 1)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (3))
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire_2", function(ctx)
    H.set_var("global", nil, ctx, "Vampire_Hunter_Quest_Completed", (H.global_var_num("Vampire_Hunter_Quest_Completed")) + 1)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (5))
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire_4", function(ctx)
    H.set_var("global", nil, ctx, "Vampire_Hunter_Quest_Completed", (H.global_var_num("Vampire_Hunter_Quest_Completed")) + 1)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (6))
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_vampire_hunter_quest_completed_vampire_3", function(ctx)
    H.set_var("global", nil, ctx, "Vampire_Hunter_Quest_Completed", (H.global_var_num("Vampire_Hunter_Quest_Completed")) + 1)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (7))
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_missions_vampire_hunter_quest_accepted", function(ctx)
    H.set_var("global", nil, ctx, "Vampire_Hunter_Quest_Accepted", (H.global_var_num("Vampire_Hunter_Quest_Accepted")) + 1)
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_mission_cure_or_kill_vampire_hunter_quest", function(ctx)
    H.set_var("global", nil, ctx, "Vampire_Hunter_Quest_Accepted", (H.global_var_num("Vampire_Hunter_Quest_Accepted")) + 1)
    H.receive_item(H.u(ctx), "blood_treatment", 1, "bottle_plastic")
end)

ccb.runtime.handler("dlg_act_hunter_mundane_vampire_hunters_owed_help", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - 1)
    H.receive_item(H.u(ctx), "jerky", 5, nil)
end)

ccb.runtime.handler("dlg_act_hunter_mundane_train_vampire_hunters_owed_help", function(ctx)
    local _n81, _u82 = H.npc(ctx), H.u(ctx)
    if _n81 and _u82 then services.trade.pay(_n81, _u82, -2500) end
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - 1)
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_offer_cure_choices_human_blood", function(ctx)
    return (H.global_var_num("human_blood_vitamin") > 0)
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_offer_cure_human_blood_vitamin_2", function(ctx)
    return ((H.global_var_num("human_blood_vitamin") < 1) and (H.char_hp(H.u(ctx), "head", false) >= H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) and (H.char_hp(H.u(ctx), "torso", false) >= H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) and (H.char_hp(H.u(ctx), "arm_l", false) >= H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) and (H.char_hp(H.u(ctx), "arm_r", false) >= H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) and (H.char_hp(H.u(ctx), "leg_l", false) >= H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) and (H.char_hp(H.u(ctx), "leg_r", false) >= H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)))
end)

ccb.runtime.handler("dlg_cond_vampire_hunter_bloodthorne_offer_cure_human_blood_vitamin", function(ctx)
    return ((H.global_var_num("human_blood_vitamin") < 1) and ((H.char_hp(H.u(ctx), "head", false) < H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) or (H.char_hp(H.u(ctx), "torso", false) < H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) or (H.char_hp(H.u(ctx), "arm_l", false) < H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) or (H.char_hp(H.u(ctx), "arm_r", false) < H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) or (H.char_hp(H.u(ctx), "leg_l", false) < H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)) or (H.char_hp(H.u(ctx), "leg_r", false) < H._jm_vampire_bloodthorne_maximal_cure_damage(ctx))))
end)

ccb.runtime.handler("dlg_cond_hunter_doctor_choices_vampire_hunters_owed_help", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") > 0)
end)

ccb.runtime.handler("dlg_cond_hunter_doctor_vampire_hunters_owed_help_3", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") < 1)
end)

ccb.runtime.handler("dlg_cond_hunter_doctor_vampire_hunters_owed_help", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") >= 1)
end)

ccb.runtime.handler("dlg_cond_hunter_doctor_vampire_hunters_owed_help_2", function(ctx)
    return (H.global_var_num("vampire_hunters_owed_help") > 1)
end)

ccb.runtime.handler("dlg_act_vampire_hunter_bloodthorne_bloodthorne_druid_purge_vampirism_in", function(ctx)
    H.run_eoc("EOC_BLOODTHORNE_DRUID_PURGE_VAMPIRISM_IN_OTHER", ctx, nil, services.characters.avatar(), nil)
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_2", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (10))
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_3", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) + (3))
end)

ccb.runtime.handler("dlg_act_hunter_doctor", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -2000 }) end
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - (1))
    H.eoc_spawn_item(H.u(ctx), "blood_treatment", 3, false, false, "bottle_plastic")
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_4", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - (1))
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_6", function(ctx)
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - (2))
end)

ccb.runtime.handler("dlg_act_hunter_doctor_vampire_hunters_owed_help_5", function(ctx)
    if H.u(ctx) then services.characters.adjust(H.u(ctx), { cash = -(-2000) }) end
    H.set_var("global", nil, ctx, "vampire_hunters_owed_help", (H.global_var_num("vampire_hunters_owed_help")) - (1))
end)

ccb.runtime.handler("dlg_act_vampire_hunter_leader_vampire_hunters_perma_hostile", function(ctx)
    H.run_eoc("EOC_VAMPIRE_HUNTERS_PERMA_HOSTILE", ctx, nil, nil, nil)
end)
