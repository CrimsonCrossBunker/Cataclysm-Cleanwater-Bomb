-- Domain EOC handlers: Xedra_Evolved / eoc_dreams_inventors
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_blessed_weapon_attacks_2
    local eoc_dreamer_artifact_fail_message
    local eoc_dreams_or_nightmares_edge_cases
    local eoc_dreams_or_nightmares_mana
    local eoc_dreams_or_nightmares_no_mana
    local eoc_inventor_cbm_degradation_breakdown
    local eoc_lucid_dream_force_end
    local eoc_summon_dream_drainer_2
    local eoc_bio_inventor_book_burn_boost_vitamin_gain
    local eoc_calorie_storage_convert
    local eoc_dreams_or_nightmares_mana_2
    local eoc_xe_give_spell_selector
    local eoc_calorie_storage_check_size_huge
    local eoc_pick_spell_dreamer
    local eoc_pick_spell_eater
    local eoc_calorie_storage_check_size_large
    local eoc_calorie_storage_check_size_small
    local eoc_calorie_storage_check_size_tiny

    COND["EOC_BLESSED_WEAPON_ATTACKS_2"] = function(ctx)
        return (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ABERRATION")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER_EMANATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER_EMANATION")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HORROR")).value == true))
    end

    eoc_blessed_weapon_attacks_2 = function(ctx)
    if (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ABERRATION")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER_EMANATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER_EMANATION")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HORROR")).value == true)) then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "nether_hellbeast", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.eoc_cast_spell(H.u(ctx), "hedge_blessed_weapon_nether_damage", false, { target = H.get_tripoint_var("context", nil, ctx, "nether_hellbeast") })
        H.run_eoc("EOC_HEDGE_BLESSED_WEAPON_LOSE_CHARM", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_HEDGE_BLESSED_WEAPON_LOSE_CHARM", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_BLESSED_WEAPON_ATTACKS_2"] = eoc_blessed_weapon_attacks_2

    COND["EOC_CONDITION_BANNED_DREAM_MAGIC_TRAITS"] = function(ctx)
        return not (H.char_has_any_trait(H.u(ctx), { "CHANGELING_MAGIC", "NATIVE_SHAPESHIFTER", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT", "LILIN_TRAITS", "GRACKEN", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE", "VAMPIRE" }))
    end

    EOC["EOC_CONDITION_BANNED_DREAM_MAGIC_TRAITS"] = function(ctx)
    if not (H.char_has_any_trait(H.u(ctx), { "CHANGELING_MAGIC", "NATIVE_SHAPESHIFTER", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT", "LILIN_TRAITS", "GRACKEN", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE", "VAMPIRE" })) then
        return true
    end
    return false
    end

    eoc_dreamer_artifact_fail_message = function(ctx)
    do
        local switch_val = H.char_vitamin(H.u(ctx), "dreamer_vit")
        if switch_val == 0 then
            services.messages.add(ctx:expand_text(services.translate("Your impatience is apparently a defining feature.  You're going to need a lot more time connecting with the universe to make this happen.")), "bad")
        elseif switch_val == 150 then
            services.messages.add(ctx:expand_text(services.translate("You try to connect the item with another dimension, but everything goes wrong from the very beginning.  You feel you need much more patience to finish this.")), "bad")
        elseif switch_val == 300 then
            services.messages.add(ctx:expand_text(services.translate("You try to connect the item with another dimension, but something interrupts you in the middle of your attempt.  You need just a bit more time to make this work.")), "bad")
        elseif switch_val == 450 then
            services.messages.add(ctx:expand_text(services.translate("You try to connect the item with another dimension, but in the end it fails.  It was close though, so you think you need to try it again tomorrow.")), "bad")
        end
    end
    return true
    end
    EOC["EOC_DREAMER_ARTIFACT_FAIL_MESSAGE"] = eoc_dreamer_artifact_fail_message

    COND["EOC_DREAMS_DEDUCTION_SKILL_EXP"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "EATER", "DREAMER", "DREAMSMITH", "INVENTOR", "IERDE", "HOMULLUS", "SALAMANDER", "UNDINE", "SYLPH" }) and (("EATER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DREAMER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DREAMSMITH" == (H.var_str("context", nil, ctx, "school", ""))) or ("INVENTOR" == (H.var_str("context", nil, ctx, "school", ""))) or ("IERDE" == (H.var_str("context", nil, ctx, "school", ""))) or ("HOMULLUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("UNDINE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SYLPH" == (H.var_str("context", nil, ctx, "school", ""))) or ("VAMPIRE" == (H.var_str("context", nil, ctx, "school", ""))))
    end

    EOC["EOC_DREAMS_DEDUCTION_SKILL_EXP"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "EATER", "DREAMER", "DREAMSMITH", "INVENTOR", "IERDE", "HOMULLUS", "SALAMANDER", "UNDINE", "SYLPH" }) and (("EATER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DREAMER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DREAMSMITH" == (H.var_str("context", nil, ctx, "school", ""))) or ("INVENTOR" == (H.var_str("context", nil, ctx, "school", ""))) or ("IERDE" == (H.var_str("context", nil, ctx, "school", ""))) or ("HOMULLUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("UNDINE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SYLPH" == (H.var_str("context", nil, ctx, "school", ""))) or ("VAMPIRE" == (H.var_str("context", nil, ctx, "school", "")))) then
        local _a6 = H.u(ctx)
        local _sg7 = H.safe_id("skill", "deduction")
        if _a6 and _sg7 then services.skills.set(_a6, _sg7, { exercise_raw = math.floor((H.char_skill_exp(_a6, "deduction", true)) + (250 * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        return true
    end
    return false
    end

    COND["EOC_DREAMS_OR_NIGHTMARES_EDGE_CASES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1) or (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)
    end

    eoc_dreams_or_nightmares_edge_cases = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1) or (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) then
        H.run_eoc("EOC_DREAMS_OR_NIGHTMARES_VAMPS_AND_LILIN", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_DREAMS_OR_NIGHTMARES_GRACKEN_AND_FAE", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_DREAMS_OR_NIGHTMARES_EDGE_CASES"] = eoc_dreams_or_nightmares_edge_cases

    COND["EOC_DREAMS_OR_NIGHTMARES_MANA"] = function(ctx)
        return (services.random.native_probability(1, (2)) or (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares"))) == true
    end

    eoc_dreams_or_nightmares_mana = function(ctx)
    if services.random.native_probability(1, (2)) or (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares")) then
        services.messages.add(ctx:expand_text(services.translate("You have a good dream.")), "neutral")
        services.messages.add((services.snippets.native_random("XE_SWEET_DREAMS") or ''), "good")
        do local _g = H.safe_id('morale', "morale_sweet_dreams"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(15, 40)), 40, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        H.eoc_cast_spell(H.u(ctx), "dream_mana_gain", false, nil)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You have a bad dream.")), "neutral")
        services.messages.add((services.snippets.native_random("XE_BAD_DREAMS") or ''), "bad")
        do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-40, -15)), -40, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        H.eoc_cast_spell(H.u(ctx), "nightmare_mana_gain", false, nil)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return false
    end
    end
    EOC["EOC_DREAMS_OR_NIGHTMARES_MANA"] = eoc_dreams_or_nightmares_mana

    COND["EOC_DREAMS_OR_NIGHTMARES_NO_MANA"] = function(ctx)
        return (services.random.native_probability(1, (2)) or (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares"))) == true
    end

    eoc_dreams_or_nightmares_no_mana = function(ctx)
    if services.random.native_probability(1, (2)) or (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares")) then
        services.messages.add(ctx:expand_text(services.translate("You have a good dream.")), "neutral")
        services.messages.add((services.snippets.native_random("XE_SWEET_DREAMS") or ''), "good")
        do local _g = H.safe_id('morale', "morale_sweet_dreams"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(15, 40)), 40, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You have a bad dream.")), "neutral")
        services.messages.add((services.snippets.native_random("XE_BAD_DREAMS") or ''), "bad")
        do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-40, -15)), -40, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return false
    end
    end
    EOC["EOC_DREAMS_OR_NIGHTMARES_NO_MANA"] = eoc_dreams_or_nightmares_no_mana

    COND["EOC_EATER_CHECK"] = function(ctx)
        return (H.char_spell_count(H.u(ctx), "EATER") >= 6) and (not (H.char_has_trait(H.u(ctx), "EATER_SIXTH_SENSE") == 1))
    end

    EOC["EOC_EATER_CHECK"] = function(ctx)
    if (H.char_spell_count(H.u(ctx), "EATER") >= 6) and (not (H.char_has_trait(H.u(ctx), "EATER_SIXTH_SENSE") == 1)) then
        services.messages.add(ctx:expand_text(services.translate("You suddenly realize that your ability to sense the unnatural has expanded to a level beyond those of the normal five senses.")), "good")
        do local _g = H.safe_id('mutation', "EATER_SIXTH_SENSE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    EOC["EOC_EATER_DROSS_FUN_1"] = function(ctx)
    do local _g = H.safe_id('morale', "morale_ate_dross"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 1, 200, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
    return true
    end

    EOC["EOC_EATER_DROSS_FUN_2"] = function(ctx)
    do local _g = H.safe_id('morale', "morale_ate_dross"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 10, 200, { duration = services.time.duration_from_turns(72000), decay_start = services.time.duration_from_turns(36000) }) end end
    return true
    end

    EOC["EOC_EATER_DROSS_FUN_3"] = function(ctx)
    do local _g = H.safe_id('morale', "morale_ate_dross"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 100, 200, { duration = services.time.duration_from_turns(432000), decay_start = services.time.duration_from_turns(216000) }) end end
    return true
    end

    EOC["EOC_GEAR_INVENTOR_ITEMS"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_weird_equipment", 300, nil, nil, nil)
    return true
    end

    COND["EOC_GENERATE_ACCELERATED_TIME_CONTINUE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_xedra_dreamer_generate_accelerated_time")) and (H.char_mana(H.u(ctx), "current") >= 200)
    end

    EOC["EOC_GENERATE_ACCELERATED_TIME_CONTINUE"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_xedra_dreamer_generate_accelerated_time")) and (H.char_mana(H.u(ctx), "current") >= 200) then
        local _a95 = H.u(ctx)
        if _a95 then services.spells.set_mana_raw(_a95, math.floor((H.char_mana(_a95, "current")) - (200))) end
        services.messages.add(ctx:expand_text(services.translate("The grayscale starts to recede from your vision before it quickly reverts.")), "good")
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "xedra_dreamer_generate_accelerated_time") + 1) * 750))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_GENERATE_ACCELERATED_TIME_CONTINUE", nil) end end
        do local _a, _sp = H.u(ctx), "xedra_dreamer_generate_accelerated_time"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = ((((function() local _g = H.safe_id('spell', "xedra_dreamer_generate_accelerated_time"); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), "xedra_dreamer_generate_accelerated_time") + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', "xedra_dreamer_generate_accelerated_time"); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), "xedra_dreamer_generate_accelerated_time")))) or 0 end)())) / H._jm_spell_train_factor(ctx, 200)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    else
        do local _eg = H.safe_id('effect', "effect_xedra_dreamer_generate_accelerated_time"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("The world regains color as it speeds up.")), "neutral")
        return false
    end
    end

    eoc_inventor_cbm_degradation_breakdown = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_inventor_mana_kj_penalty_switch") then
        H.lose_bionic(H.u(ctx), "bio_inventor_mana_kj_penalty_switch")
        H.add_bionic(H.u(ctx), "bio_power_weakness")
    end
    if H.char_has_bionic(H.u(ctx), "bio_inventor_calorie_storage") then
        H.lose_bionic(H.u(ctx), "bio_inventor_calorie_storage")
        H.add_bionic(H.u(ctx), "bio_drain")
    end
    if H.char_has_bionic(H.u(ctx), "bio_inventor_creative_fuel") then
        H.lose_bionic(H.u(ctx), "bio_inventor_creative_fuel")
        H.add_bionic(H.u(ctx), "bio_dis_shock")
    end
    if H.char_has_bionic(H.u(ctx), "bio_inventor_book_burn_boost") then
        H.lose_bionic(H.u(ctx), "bio_inventor_book_burn_boost")
        H.add_bionic(H.u(ctx), "bio_leaky")
    end
    services.messages.add(ctx:expand_text(services.translate("You hear a sudden crack!")), "neutral")
    if (H.char_snap(H.u(ctx)) or {}).avatar == true then
        services.messages.add(ctx:expand_text(services.translate("Your lack of an inventor's aura is breaking the bionics that depend on it!")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("My bionics are falling apart!  It isn't me!")), "neutral")
    end
    return true
    end
    EOC["EOC_INVENTOR_CBM_DEGRADATION_BREAKDOWN"] = eoc_inventor_cbm_degradation_breakdown

    COND["EOC_INVENTOR_CRAFTED_DEGRADATION"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "INVENTOR") == 1)
    end

    EOC["EOC_INVENTOR_CRAFTED_DEGRADATION"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "INVENTOR") == 1) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { flags = { "INVENTOR_CRAFTED" } } }, { "EOC_RUST_INVENTOR_ITEMS" }, {  })
        return true
    end
    return false
    end

    COND["EOC_INVENTOR_CRAFTED_GEAR"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "INVENTOR") == 1
    end

    EOC["EOC_INVENTOR_CRAFTED_GEAR"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "INVENTOR") == 1 then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { flags = { "INVENTOR_CRAFTED" } } }, { "EOC_GEAR_INVENTOR_ITEMS" }, {  })
        return true
    end
    return false
    end

    COND["EOC_INVENTOR_SLEEP_GAMING"] = function(ctx)
        return H.char_has_item(H.u(ctx), "inventor_gaming_rig_on")
    end

    EOC["EOC_INVENTOR_SLEEP_GAMING"] = function(ctx)
    if H.char_has_item(H.u(ctx), "inventor_gaming_rig_on") then
        H.set_var("global", nil, ctx, "morale_game_inventor", ((3 * H.char_skill(H.u(ctx), "deduction")) + 3))
        do local _g = H.safe_id('morale', "morale_game_inventor"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(H.global_var_num("morale_game_inventor")), math.floor(H.global_var_num("morale_game_inventor")), { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(900) }) end end
        return true
    end
    return false
    end

    COND["EOC_LUCID_DREAM_END"] = function(ctx)
        return ("effect_lucid_dream" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_LUCID_DREAM_END"] = function(ctx)
    if "effect_lucid_dream" == (H.var_str("context", nil, ctx, "effect", "")) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You wake up.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("You wake up.")))
        H.teleport_to_var(ctx, "actor", H.u(ctx), "lucid_dream_teleport")
        H.set_char_hp(H.u(ctx), "ALL", H.var_num(H.u(ctx), "hp_before_lucid"), "=")
        local _a100 = H.u(ctx)
        if _a100 then services.characters.adjust(_a100, { pain = math.floor((H.var_num(H.u(ctx), "pain_before_lucid")) - (H.char_pain(_a100))) }) end
        do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor(H.var_num(H.u(ctx), "kcal_before_lucid") + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = H.var_num(H.u(ctx), "kcal_before_lucid"); local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        H.set_char_val_extra(H.u(ctx), "thirst", H.var_num(H.u(ctx), "thirst_before_lucid"), "=")
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = H.var_num(H.u(ctx), "blood_before_lucid"); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = H.var_num(H.u(ctx), "redcells_before_lucid"); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        H.set_char_val_extra(H.u(ctx), "rad", H.var_num(H.u(ctx), "rad_before_lucid"), "=")
        do local _eg = H.safe_id('effect', "bleed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.lose_trait(H.u(ctx), "LUCID_DREAM")
        return true
    end
    return false
    end

    eoc_lucid_dream_force_end = function(ctx)
    do local _eg = H.safe_id('effect', "effect_lucid_dream"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_LUCID_DREAM_FORCE_END"] = eoc_lucid_dream_force_end

    EOC["EOC_LUCID_DREAM_FORCE_START"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_lucid_dream", ((H.char_spell_level(H.u(ctx), "dreamer_lucid_dreams") + 1) * 700), nil, nil, nil)
    return true
    end

    COND["EOC_LUCID_DREAM_START"] = function(ctx)
        return ("effect_lucid_dream" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_LUCID_DREAM_START"] = function(ctx)
    if "effect_lucid_dream" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "lucid_dream_teleport", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "hp_before_lucid", (H.char_hp(H.u(ctx), "ALL", false) / 6))
        H.set_var("actor", H.u(ctx), ctx, "pain_before_lucid", (((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0))
        H.set_var("actor", H.u(ctx), ctx, "kcal_before_lucid", (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0))
        H.set_var("actor", H.u(ctx), ctx, "thirst_before_lucid", (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))
        H.set_var("actor", H.u(ctx), ctx, "blood_before_lucid", H.char_vitamin(H.u(ctx), "blood"))
        H.set_var("actor", H.u(ctx), ctx, "redcells_before_lucid", H.char_vitamin(H.u(ctx), "redcells"))
        H.set_var("actor", H.u(ctx), ctx, "rad_before_lucid", (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0))
        do local _g = H.safe_id('mutation', "LUCID_DREAM"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    EOC["EOC_OFFWORLD_ACQUISITIONS_ASSETS"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "OFFWORLD_ACQUISITIONS_ASSETS_COMPUTER_MAIN") end
    return true
    end

    EOC["EOC_OFFWORLD_ACQUISITIONS_RAW_MATERIALS"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "OFFWORLD_ACQUISITIONS_RAW_MATERIALS_COMPUTER_MAIN") end
    return true
    end

    COND["EOC_PERK_ABSIT_INVIDIA_HOLY_SYMBOL"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1) and ("effect_evil_eye" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.u(ctx) ~= nil and H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR")).value == true)
    end

    EOC["EOC_PERK_ABSIT_INVIDIA_HOLY_SYMBOL"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1) and ("effect_evil_eye" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.u(ctx) ~= nil and H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR")).value == true) then
        do local _eg = H.safe_id('effect', "effect_evil_eye"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    EOC["EOC_RUST_INVENTOR_ITEMS"] = function(ctx)
    H.set_char_hp(H.npc(ctx), "ALL", 2, "-=")
    services.messages.add(ctx:expand_text(services.translate("You hear a sudden crack!")), "neutral")
    services.messages.add(ctx:expand_text(services.translate("Your lack of an inventor's aura makes items created by their fevered mind rapidly degrade!")), "neutral")
    services.messages.add(ctx:expand_text(services.translate("My items are falling apart!  It isn't me!")), "neutral")
    return true
    end

    COND["EOC_SOLAR_SPIRIT_AOE_FLARE"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_SOLAR_SPIRIT_AOE_FLARE"] = function(ctx)
    if ctx:has_speaker() then
        if (not (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.has_effect(H.u(ctx), "blind"))) and (not (H.char_has_flag(H.u(ctx), "GLARE_RESIST"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "SUN_GLASSES") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "SUN_GLASSES")).value == true)) then
            H.eoc_add_effect(H.u(ctx), "blind", H.rand_int(5, 12), nil, nil, nil)
        end
        if H.char_has_flag(H.u(ctx), "SUNDEATH") or H.char_has_flag(H.u(ctx), "SUNBURN_SUPERNATURAL") then
            H.eoc_cast_spell(H.u(ctx), "solar_spirit_flare_spell_sundeath_hit_monster", false, { hit_self = true })
        end
        return true
    end
    return false
    end

    COND["EOC_STARE1_5"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) or H.char_has_flag(H.u(ctx), "TEEPSHIELD")
    end

    EOC["EOC_STARE1_5"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) or H.char_has_flag(H.u(ctx), "TEEPSHIELD") then
        services.messages.add(ctx:expand_text(services.translate("You sense <npc_name> trying to enter your mind, but you repel it!")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE2", ctx, nil, nil, nil)
        return false
    end
    end

    eoc_summon_dream_drainer_2 = function(ctx)
    do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "dream_drainer_maker_real", (cs and cs.kind == 'monster'), { target = H.get_tripoint_var("context", nil, ctx, "loc"), min_level = 1 }) end end
    do local g = H.safe_id('item', "dream_drainer_catalyst"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local _mid = "MISSION_KILL_DREAM_DRAINER"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
    do local _g = H.safe_id('mission', "MISSION_KILL_DREAM_DRAINER"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    services.messages.add(ctx:expand_text(services.translate("The mosquito consumes the catalyst and suddenly starts filling with air as it reshapes itself.")), "mixed")
    return true
    end
    EOC["EOC_SUMMON_DREAM_DRAINER_2"] = eoc_summon_dream_drainer_2

    COND["EOC_WAR_FORM_BANNED_ACTIVITY_MENTAL"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "WEREWOLF_HYBRID_FORM_TRAITS") == 1) and (("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SOCIALIZE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VIBE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_WAR_FORM_BANNED_ACTIVITY_MENTAL"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "WEREWOLF_HYBRID_FORM_TRAITS") == 1) and (("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SOCIALIZE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VIBE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", "")))) then
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        services.messages.add(ctx:expand_text(services.translate("Your mind is filled with the urge to sink your fangs into your enemies' throats, leaving no room for these passive activities.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_WAR_FORM_BANNED_ACTIVITY_PHYSICAL"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "WEREWOLF_HYBRID_FORM_TRAITS") == 1) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_WAR_FORM_BANNED_ACTIVITY_PHYSICAL"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "WEREWOLF_HYBRID_FORM_TRAITS") == 1) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", "")))) then
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        services.messages.add(ctx:expand_text(services.translate("Your war form lacks the fine dexterity for that.")), "bad")
        return true
    end
    return false
    end

    EOC["EOC_XE_DEBUG_OUTPUT"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("magic_potential: <global_val:magic_potential>")), "info")
    services.messages.add(ctx:expand_text(services.translate("allow_sequence: <global_val:allow_sequence>")), "info")
    services.messages.add(ctx:expand_text(services.translate("eater_dreamer_sequence: <global_val:eater_dreamer_sequence>")), "info")
    services.messages.add(ctx:expand_text(services.translate("inventor_dreamsmith_sequence: <global_val:inventor_dreamsmith_sequence>")), "info")
    services.messages.add(ctx:expand_text(services.translate("xe_eater_leveling: <global_val:xe_eater_leveling>")), "info")
    services.messages.add(ctx:expand_text(services.translate("xe_dreamer_leveling: <global_val:xe_dreamer_leveling>")), "info")
    return true
    end

    EOC["EOC_XE_GIVE_SPELL_1"] = function(ctx)
    local _a9 = H.u(ctx)
    local _sn10 = H.var_str("context", nil, ctx, "xe_spell_1", "")
    local _sg11 = (_sn10 ~= "") and H.safe_id("spell", _sn10) or nil
    if _a9 and _sg11 then services.spells.set_level(_a9, _sg11, math.floor((H.char_spell_level(_a9, _sn10)) + 1)) end
    return true
    end

    COND["EOC_XE_GIVE_SPELL_2"] = function(ctx)
        return H.char_skill(H.u(ctx), "deduction") >= 3
    end

    EOC["EOC_XE_GIVE_SPELL_2"] = function(ctx)
    if H.char_skill(H.u(ctx), "deduction") >= 3 then
        local _a12 = H.u(ctx)
        local _sn13 = H.var_str("context", nil, ctx, "xe_spell_2", "")
        local _sg14 = (_sn13 ~= "") and H.safe_id("spell", _sn13) or nil
        if _a12 and _sg14 then services.spells.set_level(_a12, _sg14, math.floor((H.char_spell_level(_a12, _sn13)) + 1)) end
        return true
    end
    return false
    end

    COND["EOC_XE_GIVE_SPELL_3"] = function(ctx)
        return H.char_skill(H.u(ctx), "deduction") >= 6
    end

    EOC["EOC_XE_GIVE_SPELL_3"] = function(ctx)
    if H.char_skill(H.u(ctx), "deduction") >= 6 then
        local _a15 = H.u(ctx)
        local _sn16 = H.var_str("context", nil, ctx, "xe_spell_3", "")
        local _sg17 = (_sn16 ~= "") and H.safe_id("spell", _sn16) or nil
        if _a15 and _sg17 then services.spells.set_level(_a15, _sg17, math.floor((H.char_spell_level(_a15, _sn16)) + 1)) end
        return true
    end
    return false
    end

    COND["EOC_XE_GIVE_SPELL_4"] = function(ctx)
        return H.char_skill(H.u(ctx), "deduction") >= 8
    end

    EOC["EOC_XE_GIVE_SPELL_4"] = function(ctx)
    if H.char_skill(H.u(ctx), "deduction") >= 8 then
        local _a18 = H.u(ctx)
        local _sn19 = H.var_str("context", nil, ctx, "xe_spell_4", "")
        local _sg20 = (_sn19 ~= "") and H.safe_id("spell", _sn19) or nil
        if _a18 and _sg20 then services.spells.set_level(_a18, _sg20, math.floor((H.char_spell_level(_a18, _sn19)) + 1)) end
        return true
    end
    return false
    end

    COND["EOC_XE_MAGIC_BAD_DREAMS"] = function(ctx)
        return (H.has_effect(H.u(ctx), "sleep")) and ((H.global_var_num("eater_dreamer_sequence") > 0) or (H.global_var_num("inventor_dreamsmith_sequence") > 0))
    end

    EOC["EOC_XE_MAGIC_BAD_DREAMS"] = function(ctx)
    if (H.has_effect(H.u(ctx), "sleep")) and ((H.global_var_num("eater_dreamer_sequence") > 0) or (H.global_var_num("inventor_dreamsmith_sequence") > 0)) then
        services.messages.add((services.snippets.native_random("XE_BAD_DREAMS") or ''), "bad")
        return true
    end
    return false
    end

    EOC["EOC_bio_inventor_book_burn_boost_fail"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The buddy needs books to burn!")), "bad")
    return true
    end

    EOC["EOC_bio_inventor_book_burn_boost_start"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "amount_of_burned_books", (H.var_num(H.u(ctx), "amount_of_burned_books")) + (1))
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    return true
    end

    EOC["EOC_bio_inventor_book_burn_boost_vitamin_drain"] = function(ctx)
    do local _a, _v = H.u(ctx), "burned_books"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end

    COND["EOC_bio_inventor_book_burn_boost_vitamin_gain"] = function(ctx)
        return H.var_num(H.u(ctx), "amount_of_burned_books") > 0
    end

    eoc_bio_inventor_book_burn_boost_vitamin_gain = function(ctx)
    if H.var_num(H.u(ctx), "amount_of_burned_books") > 0 then
        do local _a, _v = H.u(ctx), "burned_books"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = H.var_num(H.u(ctx), "amount_of_burned_books"); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        services.messages.add(ctx:expand_text(services.translate("Your mind fills with information as the books burn!")), "good")
        return true
    end
    return false
    end
    EOC["EOC_bio_inventor_book_burn_boost_vitamin_gain"] = eoc_bio_inventor_book_burn_boost_vitamin_gain

    EOC["EOC_bio_inventor_calorie_storage_activated"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_bio_inventor_calorie_storage", -1, nil, nil, nil)
    return true
    end

    EOC["EOC_bio_inventor_calorie_storage_deactivated"] = function(ctx)
    do local _a, _v = H.u(ctx), "stored_calories"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _eg = H.safe_id('effect', "effect_bio_inventor_calorie_storage"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    COND["EOC_calorie_storage_convert"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_bio_inventor_calorie_storage")
    end

    eoc_calorie_storage_convert = function(ctx)
    if H.has_effect(H.u(ctx), "effect_bio_inventor_calorie_storage") then
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) <= H.var_num(H.u(ctx), "calories_needed") then
            if H.char_vitamin(H.u(ctx), "stored_calories") >= 100 then
                do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(100 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 100; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
                do local _a, _v = H.u(ctx), "stored_calories"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 100; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            else
                if (H.char_vitamin(H.u(ctx), "stored_calories") < 100) and (H.char_vitamin(H.u(ctx), "stored_calories") > 0) then
                    do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(H.char_vitamin(H.u(ctx), "stored_calories") + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = H.char_vitamin(H.u(ctx), "stored_calories"); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
                    do local _a, _v = H.u(ctx), "stored_calories"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = H.char_vitamin(H.u(ctx), "stored_calories"); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
                    services.messages.add(ctx:expand_text(services.translate("The last of your orbiting calories settle inside your body.")), "mixed")
                end
            end
        else
            if (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) >= (H.var_num(H.u(ctx), "calories_needed") * 1.05) then
                do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(100 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 100; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
                do local _a, _v = H.u(ctx), "stored_calories"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 75; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_calorie_storage_convert"] = eoc_calorie_storage_convert

    COND["EOC_caster_necklace_boost"] = function(ctx)
        return H.char_is_wearing(H.u(ctx), "dream_attuning_necklace")
    end

    EOC["EOC_caster_necklace_boost"] = function(ctx)
    if H.char_is_wearing(H.u(ctx), "dream_attuning_necklace") then
        H.set_spell_adj(H.u(ctx), "level", "DREAMER", "", "", 5, "+=")
        H.set_spell_adj(H.u(ctx), "level", "EATER", "", "", 5, "+=")
        H.set_spell_adj(H.u(ctx), "level", "DREAMSMITH", "", "", 5, "+=")
        H.set_spell_adj(H.u(ctx), "level", "INVENTOR", "", "", 5, "+=")
        return true
    end
    return false
    end

    COND["EOC_inventor_creative_fuel"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "creative_spark") > 0
    end

    EOC["EOC_inventor_creative_fuel"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "creative_spark") > 0 then
        do local _a, _v = H.u(ctx), "creative_spark"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        H.set_bionic_power(H.u(ctx), services.random.native_float(900000000, 1100000000), "+=")
        services.messages.add(ctx:expand_text(services.translate("Some of your brillance is converted into electricity.")), "info")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your creativity isn't potent enough to be converted to electricity.")), "bad")
        return false
    end
    end

    COND["INCREASE_BERSERKER"] = function(ctx)
        return H.char_has_items(H.u(ctx), "dreamforged_knuckle_berserk", 1, 0)
    end

    EOC["INCREASE_BERSERKER"] = function(ctx)
    if H.char_has_items(H.u(ctx), "dreamforged_knuckle_berserk", 1, 0) then
        services.messages.add(ctx:expand_text(services.translate("BERSERK +1.")), "debug")
        H.set_var("global", nil, ctx, "BERSERKER", (H.global_var_num("BERSERKER")) + (1))
        return true
    end
    return false
    end

    COND["EOC_BLESSED_WEAPON_ATTACKS"] = function(ctx)
        return (((function() local fg = H.safe_id('json_flag', "BLESSED_WEAPON"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) and ((ctx:get_number("hits") or 0) ~= H.global_var_num("false"))) == true
    end

    EOC["EOC_BLESSED_WEAPON_ATTACKS"] = function(ctx)
    if ((function() local fg = H.safe_id('json_flag', "BLESSED_WEAPON"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) and ((ctx:get_number("hits") or 0) ~= H.global_var_num("false")) then
        eoc_blessed_weapon_attacks_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_DREAMER_ARTIFACT_SPAWN"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "dreamer_vit") >= 600
    end

    EOC["EOC_DREAMER_ARTIFACT_SPAWN"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "dreamer_vit") >= 600 then
        H.eoc_spawn_item(H.u(ctx), "dreamer_artifact", 1, true, false, nil)
        do local _a, _v = H.u(ctx), "dreamer_vit"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 600; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        services.messages.add(ctx:expand_text(services.translate("You pull your power into this world, and something outside of it places an object in your hand.")), "info")
        return true
    else
        eoc_dreamer_artifact_fail_message(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DREAMS_OR_NIGHTMARES_MANA?"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "DREAMER") == 1) or (H.char_has_trait(H.u(ctx), "EATER") == 1)
    end

    eoc_dreams_or_nightmares_mana_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "DREAMER") == 1) or (H.char_has_trait(H.u(ctx), "EATER") == 1) then
        eoc_dreams_or_nightmares_mana(H.sub_ctx(ctx))
        return true
    else
        eoc_dreams_or_nightmares_no_mana(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_DREAMS_OR_NIGHTMARES_MANA?"] = eoc_dreams_or_nightmares_mana_2

    COND["EOC_GENERATE_ACCELERATED_TIME_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_xedra_dreamer_generate_accelerated_time"))
    end

    EOC["EOC_GENERATE_ACCELERATED_TIME_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_xedra_dreamer_generate_accelerated_time")) then
        services.messages.add(ctx:expand_text(services.translate("<color_light_gray>Grey</color> fields of time start seeping from your body.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_xedra_dreamer_generate_accelerated_time", -1, nil, nil, nil)
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "xedra_dreamer_generate_accelerated_time") + 1) * 750))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_GENERATE_ACCELERATED_TIME_CONTINUE", nil) end end
        return true
    else
        do local _eg = H.safe_id('effect', "effect_xedra_dreamer_generate_accelerated_time"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("The world regains color as it speeds up.")), "neutral")
        return false
    end
    end

    COND["EOC_INVENTOR_CBM_DEGRADATION"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "INVENTOR") == 1)) and (H.char_has_bionic(H.u(ctx), "bio_inventor_mana_kj_penalty_switch") or H.char_has_bionic(H.u(ctx), "bio_inventor_calorie_storage") or H.char_has_bionic(H.u(ctx), "bio_inventor_creative_fuel") or H.char_has_bionic(H.u(ctx), "bio_inventor_book_burn_boost"))
    end

    EOC["EOC_INVENTOR_CBM_DEGRADATION"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "INVENTOR") == 1)) and (H.char_has_bionic(H.u(ctx), "bio_inventor_mana_kj_penalty_switch") or H.char_has_bionic(H.u(ctx), "bio_inventor_calorie_storage") or H.char_has_bionic(H.u(ctx), "bio_inventor_creative_fuel") or H.char_has_bionic(H.u(ctx), "bio_inventor_book_burn_boost")) then
        eoc_inventor_cbm_degradation_breakdown(H.sub_ctx(ctx, nil, "u"))
        return true
    end
    return false
    end

    COND["EOC_LUCID_REBIRTH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_lucid_dream")
    end

    EOC["EOC_LUCID_REBIRTH"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_lucid_dream") then
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = H.var_num(H.u(ctx), "blood_before_lucid"); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.characters.prevent_death(H.u(ctx)); if ctx.prevent_death_fn then ctx.prevent_death_fn() end end
        H.set_char_hp(H.u(ctx), "ALL", 1, "=")
        eoc_lucid_dream_force_end(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_STARE1"] = function(ctx)
        return H.u(ctx) ~= nil and H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION")).value == true
    end

    EOC["EOC_STARE1"] = function(ctx)
    if H.u(ctx) ~= nil and H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION")).value == true then
        services.messages.add(ctx:expand_text(services.translate("You sense <npc_name> trying to enter your mind, but your magic protects you!")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE1_5", ctx, nil, nil, nil)
        return false
    end
    end

    EOC["EOC_SUMMON_DREAM_DRAINER"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    eoc_summon_dream_drainer_2(H.sub_ctx(ctx))
    return true
    end

    eoc_xe_give_spell_selector = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_XE_GIVE_SPELL_1"] == nil or E.cond["EOC_XE_GIVE_SPELL_1"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("<spell_name:<context_val:xe_spell_1>>")), description = ctx:expand_text(services.translate("<spell_description:<context_val:xe_spell_1>>")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_XE_GIVE_SPELL_1" end end
        do local _en = (E.cond["EOC_XE_GIVE_SPELL_2"] == nil or E.cond["EOC_XE_GIVE_SPELL_2"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("<spell_name:<context_val:xe_spell_2>>")), description = ctx:expand_text(services.translate("<spell_description:<context_val:xe_spell_2>>")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_XE_GIVE_SPELL_2" end end
        do local _en = (E.cond["EOC_XE_GIVE_SPELL_3"] == nil or E.cond["EOC_XE_GIVE_SPELL_3"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("<spell_name:<context_val:xe_spell_3>>")), description = ctx:expand_text(services.translate("<spell_description:<context_val:xe_spell_3>>")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_XE_GIVE_SPELL_3" end end
        do local _en = (E.cond["EOC_XE_GIVE_SPELL_4"] == nil or E.cond["EOC_XE_GIVE_SPELL_4"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("<spell_name:<context_val:xe_spell_4>>")), description = ctx:expand_text(services.translate("<spell_description:<context_val:xe_spell_4>>")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_XE_GIVE_SPELL_4" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Choose your Destiny")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end
    EOC["EOC_XE_GIVE_SPELL_SELECTOR"] = eoc_xe_give_spell_selector

    EOC["EOC_bio_inventor_book_burn_boost_activated"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "amount_of_burned_books", 0)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual_mult", nil, { { category = "manuals" }, { category = "ma_manuals" }, { category = "books" } }, { "EOC_bio_inventor_book_burn_boost_start" }, { "EOC_bio_inventor_book_burn_boost_fail" })
    eoc_bio_inventor_book_burn_boost_vitamin_gain(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_calorie_storage_check_size_huge"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "HUGE")
    end

    eoc_calorie_storage_check_size_huge = function(ctx)
    if H.char_has_flag(H.u(ctx), "HUGE") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) * (2))
        eoc_calorie_storage_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_calorie_storage_convert(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_calorie_storage_check_size_huge"] = eoc_calorie_storage_check_size_huge

    COND["EOC_DREAMS_AND_NIGHTMARES"] = function(ctx)
        return (H.global_var_num("dream_counter") == 0) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1)) and (not (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)) and (not (H.char_has_trait(H.u(ctx), "IERDE") == 1)) and (not (H.char_has_trait(H.u(ctx), "ARVORE") == 1)) and (not (H.char_has_trait(H.u(ctx), "SALAMANDER") == 1)) and (not (H.char_has_trait(H.u(ctx), "UNDINE") == 1)) and (not (H.char_has_trait(H.u(ctx), "SYLPH") == 1)) and (not (H.char_has_trait(H.u(ctx), "HOMULLUS") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_POOKA") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_BROWNIE") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_TROW") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_SELKIE") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_NOBLE") == 1)) and (not (H.char_has_trait(H.u(ctx), "GRACKEN") == 1))
    end

    EOC["EOC_DREAMS_AND_NIGHTMARES"] = function(ctx)
    if (H.global_var_num("dream_counter") == 0) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1)) and (not (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)) and (not (H.char_has_trait(H.u(ctx), "IERDE") == 1)) and (not (H.char_has_trait(H.u(ctx), "ARVORE") == 1)) and (not (H.char_has_trait(H.u(ctx), "SALAMANDER") == 1)) and (not (H.char_has_trait(H.u(ctx), "UNDINE") == 1)) and (not (H.char_has_trait(H.u(ctx), "SYLPH") == 1)) and (not (H.char_has_trait(H.u(ctx), "HOMULLUS") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_POOKA") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_BROWNIE") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_TROW") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_COMMONER_SELKIE") == 1)) and (not (H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_NOBLE") == 1)) and (not (H.char_has_trait(H.u(ctx), "GRACKEN") == 1)) then
        eoc_dreams_or_nightmares_edge_cases(H.sub_ctx(ctx))
        return true
    else
        eoc_dreams_or_nightmares_mana_2(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_STARE"] = function(ctx)
        return (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) or H.char_has_flag(H.npc(ctx), "DIMENSIONAL_ANCHOR")
    end

    EOC["EOC_STARE"] = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) or H.char_has_flag(H.npc(ctx), "DIMENSIONAL_ANCHOR") then
        services.messages.add(ctx:expand_text(services.translate("You feel a strange reverberation across your body.")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE1", ctx, nil, nil, nil)
        return false
    end
    end

    eoc_pick_spell_dreamer = function(ctx)
    do
        local _arr = { "_xe_spell_1", "_xe_spell_2", "_xe_spell_3", "_xe_spell_4" }
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "random_dreamer_spell", _v)
            H.set_var("indirect", ctx, ctx, (H.resolve_var_get(ctx, "random_dreamer_spell", false) or (ctx and ctx:get("random_dreamer_spell"))), ((function() local _t = { "banish_nether_monsters", "banish_dark_monsters", "dream_blade", "dream_dagger", "dream_armor", "banish_nether_monsters", "banish_dark_monsters", "spell_summon_twin", "spell_dreamer_clairvoyance", "spell_dreamer_clairvoyance_eff", "summon_shifter", "summon_sapient_light", "make_constructed_hammer", "summon_duplicator", "teleport_coin", "summon_ophanim", "summon_winch", "dreamer_lucid_dreams", "spell_ethereal_wings", "spell_karma_arms", "spell_stalker_eyes", "spell_devil_tail", "xedra_dreamer_time_bubble", "xedra_dreamer_generate_accelerated_time" }; return _t[services.random.native_int(1, #_t)] end)()))
        end
    end
    H.set_var("global", nil, ctx, "xe_dreamer_leveling", (H.global_var_num("xe_dreamer_leveling")) - (1))
    eoc_xe_give_spell_selector(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_PICK_SPELL_DREAMER"] = eoc_pick_spell_dreamer

    eoc_pick_spell_eater = function(ctx)
    do
        local _arr = { "_xe_spell_1", "_xe_spell_2", "_xe_spell_3", "_xe_spell_4" }
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "random_eater_spell", _v)
            H.set_var("indirect", ctx, ctx, (H.resolve_var_get(ctx, "random_eater_spell", false) or (ctx and ctx:get("random_eater_spell"))), ((function() local _t = { "spring_heeled_leap", "blood_boil", "self_healing", "supercoffee", "spell_rage", "spell_stamina_wonder", "spell_night_vision", "spell_dodge", "spell_endurance", "spell_invisibility", "spell_clairvoyance", "spell_melee_damage", "spell_spear", "spell_speed_wonder", "spell_weak", "spell_unbreakable", "point_blank", "xedra_eater_stabilize_reality", "xedra_eater_erosion" }; return _t[services.random.native_int(1, #_t)] end)()))
        end
    end
    H.set_var("global", nil, ctx, "xe_eater_leveling", (H.global_var_num("xe_eater_leveling")) - (1))
    eoc_xe_give_spell_selector(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_PICK_SPELL_EATER"] = eoc_pick_spell_eater

    COND["EOC_calorie_storage_check_size_large"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "LARGE")
    end

    eoc_calorie_storage_check_size_large = function(ctx)
    if H.char_has_flag(H.u(ctx), "LARGE") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) * (1.5))
        eoc_calorie_storage_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_calorie_storage_check_size_huge(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_calorie_storage_check_size_large"] = eoc_calorie_storage_check_size_large

    COND["EOC_XE_QUEUE_LEVELING"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_BANNED_DREAM_MAGIC_TRAITS", ctx)
    end

    EOC["EOC_XE_QUEUE_LEVELING"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_BANNED_DREAM_MAGIC_TRAITS", ctx) then
        if H.global_var_num("xe_eater_leveling") > 0 then
            for _i = 1, math.floor(H.global_var_num("xe_eater_leveling")) do
                eoc_pick_spell_eater(H.sub_ctx(ctx))
            end
        end
        if H.global_var_num("xe_dreamer_leveling") > 0 then
            for _i = 1, math.floor(H.global_var_num("xe_dreamer_leveling")) do
                eoc_pick_spell_dreamer(H.sub_ctx(ctx))
            end
        end
        return true
    end
    return false
    end

    COND["EOC_calorie_storage_check_size_small"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "SMALL")
    end

    eoc_calorie_storage_check_size_small = function(ctx)
    if H.char_has_flag(H.u(ctx), "SMALL") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) / (3))
        eoc_calorie_storage_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_calorie_storage_check_size_large(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_calorie_storage_check_size_small"] = eoc_calorie_storage_check_size_small

    COND["EOC_calorie_storage_check_size_tiny"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "TINY")
    end

    eoc_calorie_storage_check_size_tiny = function(ctx)
    if H.char_has_flag(H.u(ctx), "TINY") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) / (8))
        eoc_calorie_storage_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_calorie_storage_check_size_small(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_calorie_storage_check_size_tiny"] = eoc_calorie_storage_check_size_tiny

    COND["EOC_calorie_storage"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_bio_inventor_calorie_storage")
    end

    EOC["EOC_calorie_storage"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_bio_inventor_calorie_storage") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", 95000)
        eoc_calorie_storage_check_size_tiny(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
