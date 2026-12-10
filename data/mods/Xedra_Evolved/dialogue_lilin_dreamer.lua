-- Xedra_Evolved dialogue_lilin_dreamer
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_produce_dreamdross", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "DREAMER") == 1) and (H.char_mana(H.npc(ctx), "current") >= 1000))
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_cannot_produce_dreamdross_mana", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "DREAMER") == 1) and (H.char_mana(H.npc(ctx), "current") < 1000))
end)

ccb.runtime.handler("dlg_cond_produce_dreamdross_cannot_produce_dreamdross_mana", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "DREAMER") == 1) and (H.char_mana(H.npc(ctx), "current") < 1000))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_ruach_drain_nope", function(ctx)
    return (((H.npc_opinion(H.npc(ctx), "trust") <= 0) or (H.npc_opinion(H.npc(ctx), "value") <= 0)) and (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) and (not (H.char_has_trait(H.npc(ctx), "LILIN_TRAITS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) and (not (H.char_has_trait(H.u(ctx), "TURN_INTO_OWL_TRAITS") == 1)) and (not (H.char_has_trait(H.u(ctx), "LILIN_WAR_OWL_FORM_TRAITS") == 1)))
end)

ccb.runtime.handler("dlg_cond_friend_ttalk_friend_follower_ruach_drain_yes", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) and (not (H.char_has_trait(H.npc(ctx), "LILIN_TRAITS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) and (not (H.char_has_trait(H.u(ctx), "TURN_INTO_OWL_TRAITS") == 1)) and (not (H.char_has_trait(H.u(ctx), "LILIN_WAR_OWL_FORM_TRAITS") == 1)) and (H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10))
end)

ccb.runtime.handler("dlg_cond_friend_friend_follower_ruach_drain_kinda", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) and (not (H.char_has_trait(H.npc(ctx), "LILIN_TRAITS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) and (not (H.char_has_trait(H.u(ctx), "TURN_INTO_OWL_TRAITS") == 1)) and (not (H.char_has_trait(H.u(ctx), "LILIN_WAR_OWL_FORM_TRAITS") == 1)) and (not ((H.npc_opinion(H.npc(ctx), "trust") >= 10) and (H.npc_opinion(H.npc(ctx), "value") >= 10))) and (H.npc_opinion(H.npc(ctx), "trust") > 0) and (H.npc_opinion(H.npc(ctx), "value") > 0))
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_skill_deduction", function(ctx)
    if H.char_is_wearing(H.npc(ctx), "dream_attuning_necklace") then
        H.receive_item(H.u(ctx), "scrap_dreamdross", (3.5 + (0.5 * H.char_spell_level(H.npc(ctx), "create_dream_dross"))), nil)
        local _a17 = H.npc(ctx)
        if _a17 then services.spells.set_mana_raw(_a17, math.floor((H.char_mana(_a17, "current")) - (1000))) end
        local _a18 = H.npc(ctx)
        local _sg19 = H.safe_id("skill", "deduction")
        if _a18 and _sg19 then services.skills.set(_a18, _sg19, { exercise_raw = math.floor((H.char_skill_exp(_a18, "deduction", true)) + (250 * services.gameplay.options.get_number("SKILL_TRAINING_SPEED"))) }) end
        local _a20 = H.npc(ctx)
        local _spg21 = H.safe_id("spell", "create_dream_dross")
        if _a20 and _spg21 then services.spells.set_experience(_a20, _spg21, math.floor((H.char_spell_exp(_a20, "create_dream_dross")) + (((services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor((H.char_spell_level(H.npc(ctx), "create_dream_dross") + 1))) or 0) - (services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor(H.char_spell_level(H.npc(ctx), "create_dream_dross"))) or 0)) / H.jmath_spell_train_factor(ctx, 200))), true) end
    else
        H.receive_item(H.u(ctx), "scrap_dreamdross", (1 + (0.5 * H.char_spell_level(H.npc(ctx), "create_dream_dross"))), nil)
        local _a22 = H.npc(ctx)
        if _a22 then services.spells.set_mana_raw(_a22, math.floor((H.char_mana(_a22, "current")) - (1000))) end
        local _a23 = H.npc(ctx)
        local _sg24 = H.safe_id("skill", "deduction")
        if _a23 and _sg24 then services.skills.set(_a23, _sg24, { exercise_raw = math.floor((H.char_skill_exp(_a23, "deduction", true)) + (250 * services.gameplay.options.get_number("SKILL_TRAINING_SPEED"))) }) end
        local _a25 = H.npc(ctx)
        local _spg26 = H.safe_id("spell", "create_dream_dross")
        if _a25 and _spg26 then services.spells.set_experience(_a25, _spg26, math.floor((H.char_spell_exp(_a25, "create_dream_dross")) + (((services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor((H.char_spell_level(H.npc(ctx), "create_dream_dross") + 1))) or 0) - (services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor(H.char_spell_level(H.npc(ctx), "create_dream_dross"))) or 0)) / H.jmath_spell_train_factor(ctx, 200))), true) end
    end
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_effect_follower_summoned_dross", function(ctx)
    H.receive_item(H.u(ctx), "scrap_dreamdross", services.random.native_float(1, 4), nil)
    if (H.char_has_trait(H.npc(ctx), "THRESH_HOMULLUS") == 1) or (H.char_has_trait(H.npc(ctx), "THRESH_FAIR_FOLK_NOBLE") == 1) then
        H.add_effect(H.npc(ctx), "effect_follower_summoned_dross", 432000)
    else
        H.add_effect(H.npc(ctx), "effect_follower_summoned_dross", 864000)
    end
end)

ccb.runtime.handler("dlg_act_produce_dreamdross_skill_deduction_spell", function(ctx)
    if H.char_is_wearing(H.npc(ctx), "dream_attuning_necklace") then
        H.receive_item(H.u(ctx), "scrap_dreamdross", (3.5 + (0.5 * H.char_spell_level(H.npc(ctx), "create_dream_dross"))), nil)
        local _a27 = H.npc(ctx)
        if _a27 then services.spells.set_mana_raw(_a27, math.floor((H.char_mana(_a27, "current")) - (1000))) end
        local _a28 = H.npc(ctx)
        local _sg29 = H.safe_id("skill", "deduction")
        if _a28 and _sg29 then services.skills.set(_a28, _sg29, { exercise_raw = math.floor((H.char_skill_exp(_a28, "deduction", true)) + (250 * services.gameplay.options.get_number("SKILL_TRAINING_SPEED"))) }) end
        local _a30 = H.npc(ctx)
        local _spg31 = H.safe_id("spell", "create_dream_dross")
        if _a30 and _spg31 then services.spells.set_experience(_a30, _spg31, math.floor((H.char_spell_exp(_a30, "create_dream_dross")) + (((services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor((H.char_spell_level(H.npc(ctx), "create_dream_dross") + 1))) or 0) - (services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor(H.char_spell_level(H.npc(ctx), "create_dream_dross"))) or 0)) / H.jmath_spell_train_factor(ctx, 200))), true) end
    else
        H.receive_item(H.u(ctx), "scrap_dreamdross", (1 + (0.5 * H.char_spell_level(H.npc(ctx), "create_dream_dross"))), nil)
        local _a32 = H.npc(ctx)
        if _a32 then services.spells.set_mana_raw(_a32, math.floor((H.char_mana(_a32, "current")) - (1000))) end
        local _a33 = H.npc(ctx)
        local _sg34 = H.safe_id("skill", "deduction")
        if _a33 and _sg34 then services.skills.set(_a33, _sg34, { exercise_raw = math.floor((H.char_skill_exp(_a33, "deduction", true)) + (250 * services.gameplay.options.get_number("SKILL_TRAINING_SPEED"))) }) end
        local _a35 = H.npc(ctx)
        local _spg36 = H.safe_id("spell", "create_dream_dross")
        if _a35 and _spg36 then services.spells.set_experience(_a35, _spg36, math.floor((H.char_spell_exp(_a35, "create_dream_dross")) + (((services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor((H.char_spell_level(H.npc(ctx), "create_dream_dross") + 1))) or 0) - (services.spells.experience_for_level(H.safe_id("spell", "create_dream_dross"), math.floor(H.char_spell_level(H.npc(ctx), "create_dream_dross"))) or 0)) / H.jmath_spell_train_factor(ctx, 200))), true) end
    end
end)

ccb.runtime.handler("dlg_act_ttalk_friend_follower_ruach_drain_yes_lilin_ruach_drain", function(ctx)
    H.run_eoc("EOC_LILIN_RUACH_DRAIN_DIALOGUE", ctx, nil, "npc", services.characters.avatar())
end)
