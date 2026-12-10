-- Domain EOC handlers: MindOverMatter / eoc_vitakinesis
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_mom_psychic_vampire_heal_hp
    local eoc_powers_in_nether_check_vitakinesis_2
    local eoc_vitakin3_death_effect_2
    local eoc_vitakin_cure_disease_vs_common_cold
    local eoc_vitakin_cure_disease_vs_flu
    local eoc_vitakin_cure_disease_vs_hay_fever
    local eoc_vitakin_degenerating_touch_2
    local eoc_vitakin_drug_purge
    local eoc_vitakin_health_power_vs_pre_common_cold
    local eoc_vitakin_health_power_vs_pre_conjunctivitis_bacteria
    local eoc_vitakin_health_power_vs_pre_conjunctivitis_viral
    local eoc_vitakin_health_power_vs_pre_flu
    local eoc_vitakin_mutagen_purge
    local eoc_vitakin_rad_purge_6
    local eoc_vitakin_remove_concentrated_healing
    local eoc_vitakin_remove_cure_disease
    local eoc_vitakin_remove_health_power
    local eoc_vitakin_remove_increased_hp
    local eoc_vitakin_remove_no_need_for_sleep
    local eoc_vitakin_remove_slow_bleeding
    local eoc_vitakin_remove_super_heal
    local eoc_vitakin_stop_bleeding_item_01
    local eoc_vitakin_stop_bleeding_item_02
    local eoc_vitakin_stop_bleeding_item_03
    local eoc_vitakin_stop_infection_item_01
    local eoc_vitakin_stop_infection_item_02
    local eoc_vitakin_stop_infection_item_03
    local eoc_vitakin_super_heal_effects
    local eoc_vita_super_heal_drain
    local eoc_vitakin_concentrated_healing_selector
    local eoc_vitakin_dextoxification_toxicflesh
    local eoc_vitakin_rad_purge_5
    local eoc_vitakin_remove_return_from_death
    local eoc_vitakin_rad_purge_4
    local eoc_vitakinesis_return_from_death_start
    local eoc_vitakin_rad_purge_3
    local eoc_vitakin_rad_purge_2
    local eoc_vitakin_concentrated_healing_dermatik_check_2

    EOC["EOC_FERAL_CRAZY_VITAKINETIC_INFLICT_LIGMA"] = function(ctx)
    do local _g = H.safe_id('morale', "morale_feeling_bad"); if H.npc(ctx) and _g then services.morale.add(H.npc(ctx), _g, -10, -60, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(1800) }) end end
    return true
    end

    EOC["EOC_FERAL_CRAZY_VITAKINETIC_INFLICT_LIGMA_EXTREME"] = function(ctx)
    do local _g = H.safe_id('morale', "morale_feeling_bad"); if H.npc(ctx) and _g then services.morale.add(H.npc(ctx), _g, -15, -80, { duration = services.time.duration_from_turns(10800), decay_start = services.time.duration_from_turns(5400) }) end end
    return true
    end

    COND["EOC_FERAL_VITAKIN1_ENERVATING_TOUCH"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_FERAL_VITAKIN1_ENERVATING_TOUCH"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.eoc_add_effect(H.npc(ctx), "effect_vitakinetic_health_down", H.rand_int(6200, 16200), nil, nil, nil)
        do local _a = H.npc(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(75 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 75; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _a = H.npc(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(75 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 75; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    else
        H.eoc_add_effect(H.npc(ctx), "effect_vitakinetic_health_down_monster", H.rand_int(6200, 16200), nil, nil, nil)
        return false
    end
    end

    COND["EOC_FERAL_VITAKIN2_ENERVATING_TOUCH"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_FERAL_VITAKIN2_ENERVATING_TOUCH"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.eoc_add_effect(H.npc(ctx), "effect_vitakinetic_healing_down", H.rand_int(6200, 16200), nil, nil, nil)
        do local _a = H.npc(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(200 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 200; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _a = H.npc(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(200 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 200; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    else
        H.eoc_add_effect(H.npc(ctx), "effect_vitakinetic_health_down_monster", H.rand_int(6200, 16200), nil, 3, nil)
        return false
    end
    end

    COND["EOC_FERAL_VITAKIN3_ENERVATING_TOUCH"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_FERAL_VITAKIN3_ENERVATING_TOUCH"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.eoc_add_effect(H.npc(ctx), "effect_vitakinetic_healing_down_super", H.rand_int(6200, 16200), nil, nil, nil)
        do local _a = H.npc(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(350 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 350; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _a = H.npc(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(350 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 350; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    else
        H.eoc_add_effect(H.npc(ctx), "effect_vitakinetic_health_down_monster", H.rand_int(6200, 16200), nil, 3, nil)
        return false
    end
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_BIOKINETIC_CRYSTAL_CONSUME"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { {  } }, { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_BIOKINETIC_CRYSTAL_CONSUME_RUN" }, {  })
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_BIOKINETIC_CRYSTAL_CONSUME_RUN"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    H.set_var("actor", H.u(ctx), ctx, "activated_shadow_urge_machine", "yes")
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_VITAKINETIC_CRYSTAL_CONSUME"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { {  } }, { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_VITAKINETIC_CRYSTAL_CONSUME_RUN" }, {  })
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_VITAKINETIC_CRYSTAL_CONSUME_RUN"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    H.set_var("actor", H.u(ctx), ctx, "activated_shadow_urge_machine", "yes")
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_BIOKINETIC_CRYSTAL"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "activated_shadow_urge_machine", "no")
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", ctx:expand_text(services.translate("Which crystal do you enter?")), { {  } }, { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_BIOKINETIC_CRYSTAL_SELECTED" }, {  })
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_BIOKINETIC_CRYSTAL_SELECTED"] = function(ctx)
    do local _g = H.safe_id('json_flag', "MOM_SHADOW_URGE_CHOICE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_VITAKINETIC_CRYSTAL"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "activated_shadow_urge_machine", "no")
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", ctx:expand_text(services.translate("Which crystal do you enter?")), { {  } }, { "EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_VITAKINETIC_CRYSTAL_SELECTED" }, {  })
    return true
    end

    EOC["EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_VITAKINETIC_CRYSTAL_SELECTED"] = function(ctx)
    do local _g = H.safe_id('json_flag', "MOM_SHADOW_URGE_CHOICE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    return true
    end

    eoc_mom_psychic_vampire_heal_hp = function(ctx)
    H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
    return true
    end
    EOC["EOC_MOM_PSYCHIC_VAMPIRE_HEAL_HP"] = eoc_mom_psychic_vampire_heal_hp

    EOC["EOC_OBSIDIAN_RING_COMPUTER_VITAKINESIS_DIALOGUE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_VITAKINESIS_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_VITAKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_vitakinesis_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_VITAKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_VITAKINESIS_2"] = eoc_powers_in_nether_check_vitakinesis_2

    COND["EOC_PSIONICS_VITAKINETIC_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1) and ("VITAKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_vitakinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_VITAKINETIC_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1) and ("VITAKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_vitakinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    eoc_vitakin3_death_effect_2 = function(ctx)
    H.set_char_hp(H.u(ctx), "ALL", 25, "=")
    H.eoc_add_effect(H.u(ctx), "effect_feral_regeneration", H.rand_int(15, 30), nil, nil, nil)
    return true
    end
    EOC["EOC_VITAKIN3_DEATH_EFFECT_2"] = eoc_vitakin3_death_effect_2

    COND["EOC_VITAKINESIS_RETURN_FROM_DEATH_DAMAGE_TRACKER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_return_from_death")
    end

    EOC["EOC_VITAKINESIS_RETURN_FROM_DEATH_DAMAGE_TRACKER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_return_from_death") then
        if H.char_hp(H.u(ctx), "torso", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "vitakinesis_return_from_death_hp_torso", H.char_hp(H.u(ctx), "torso", false))
        end
        if H.char_hp(H.u(ctx), "head", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "vitakinesis_return_from_death_hp_head", H.char_hp(H.u(ctx), "head", false))
        end
        if H.char_hp(H.u(ctx), "arm_l", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "vitakinesis_return_from_death_hp_arm_l", H.char_hp(H.u(ctx), "arm_l", false))
        end
        if H.char_hp(H.u(ctx), "arm_r", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "vitakinesis_return_from_death_hp_arm_r", H.char_hp(H.u(ctx), "arm_r", false))
        end
        if H.char_hp(H.u(ctx), "leg_l", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "vitakinesis_return_from_death_hp_leg_l", H.char_hp(H.u(ctx), "leg_l", false))
        end
        if H.char_hp(H.u(ctx), "leg_r", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "vitakinesis_return_from_death_hp_leg_r", H.char_hp(H.u(ctx), "leg_r", false))
        end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_ASTHMA"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ASTHMA") == 1) or (H.has_effect(H.u(ctx), "effect_asthma_disease_absorbed"))
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_ASTHMA"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ASTHMA") == 1) or (H.has_effect(H.u(ctx), "effect_asthma_disease_absorbed")) then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_ASTHMA"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 21600))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have asthma.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "CHEMIMBALANCE") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "CHEMIMBALANCE") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have a chemical imbalance.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_JITTERY"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "JITTERY") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_JITTERY"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "JITTERY") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_JITTERY"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 18000))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have muscle jitters.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_MINOR"] = function(ctx)
        return (H.has_effect(H.u(ctx), "pre_common_cold")) or (H.has_effect(H.u(ctx), "common_cold")) or (H.has_effect(H.u(ctx), "pre_flu")) or (H.has_effect(H.u(ctx), "flu"))
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_MINOR"] = function(ctx)
    if (H.has_effect(H.u(ctx), "pre_common_cold")) or (H.has_effect(H.u(ctx), "common_cold")) or (H.has_effect(H.u(ctx), "pre_flu")) or (H.has_effect(H.u(ctx), "flu")) then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_MINOR_AILMENT"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 7200))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You're not sick.  There is nothing to cure.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_MOODSWINGS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MOODSWINGS") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_MOODSWINGS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MOODSWINGS") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_MOODSWINGS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 25200))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have mood swings.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "NARCOLEPTIC") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "NARCOLEPTIC") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 7200))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have narcolepsy.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SCHIZOPHRENIC") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SCHIZOPHRENIC") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 36000))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have kaluptic psychosis.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SEASONAL_AFFECTIVE") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SEASONAL_AFFECTIVE") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 33000))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have seasonal affective disorder.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SEASONAL_ALLERGIES") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SEASONAL_ALLERGIES") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 24000))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have seasonal allergies.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_WEAKENING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ROT1") == 1
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_WEAKENING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ROT1") == 1 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_ILLNESS_WEAKENING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have a weakening sickness.  There is no need to attempt to cure it.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM"] = function(ctx)
        return (services.gameplay.mods.is_loaded("xedra_evolved")) == true
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM"] = function(ctx)
    if services.gameplay.mods.is_loaded("xedra_evolved") then
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "vita_slow_bleeding"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 73) + 463) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 284) + 1034) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CONCENTRATED_HEALING_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_HEAD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_HEAD"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_l", nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "head")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_bonus", -1, "head", ((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 1.5) + 2) * H._jm_psionic_power_modifiers(ctx)), nil)
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_ARM"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_ARM"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "head", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_l", nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "arm_l")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_bonus", -1, "arm_l", ((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 1.5) + 2) * H._jm_psionic_power_modifiers(ctx)), nil)
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_LEG"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_LEG"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "head", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_r", nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "leg_l")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_bonus", -1, "leg_l", ((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 1.5) + 2) * H._jm_psionic_power_modifiers(ctx)), nil)
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_ARM"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_ARM"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "head", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_l", nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "arm_r")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_bonus", -1, "arm_r", ((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 1.5) + 2) * H._jm_psionic_power_modifiers(ctx)), nil)
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_LEG"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_LEG"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "head", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_l", nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "leg_r")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_bonus", -1, "leg_r", ((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 1.5) + 2) * H._jm_psionic_power_modifiers(ctx)), nil)
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_TORSO"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_TORSO"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "head", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_penalty", -1, "leg_l", nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "torso")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing_bonus", -1, "torso", ((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 1.5) + 2) * H._jm_psionic_power_modifiers(ctx)), nil)
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CURE_DISEASE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_cure_disease")
    end

    EOC["EOC_VITAKIN_CURE_DISEASE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_cure_disease") then
        if H.char_spell_level(H.u(ctx), "vita_cure_disease") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "vita_cure_disease", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "vita_cure_disease_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "vita_cure_disease") >= 1 then
            do local _a, _sp = H.u(ctx), "vita_cure_disease"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "vita_cure_disease_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 48) + 1148) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 311) + 2834) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CURE_DISEASE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_VITAKIN_CURE_DISEASE_VS_COMMON_COLD"] = function(ctx)
        return (((H.has_effect(H.u(ctx), "pre_common_cold")) or (H.has_effect(H.u(ctx), "common_cold"))) and services.random.native_probability((10 + (H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack"))), (100))) == true
    end

    eoc_vitakin_cure_disease_vs_common_cold = function(ctx)
    if ((H.has_effect(H.u(ctx), "pre_common_cold")) or (H.has_effect(H.u(ctx), "common_cold"))) and services.random.native_probability((10 + (H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack"))), (100)) then
        H.eoc_add_effect(H.u(ctx), "effect_vita_health_common_cold_protection", 864000, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_CURE_DISEASE_VS_COMMON_COLD"] = eoc_vitakin_cure_disease_vs_common_cold

    COND["EOC_VITAKIN_CURE_DISEASE_VS_FLU"] = function(ctx)
        return (((H.has_effect(H.u(ctx), "pre_flu")) or (H.has_effect(H.u(ctx), "flu"))) and services.random.native_probability((10 + (H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack"))), (100))) == true
    end

    eoc_vitakin_cure_disease_vs_flu = function(ctx)
    if ((H.has_effect(H.u(ctx), "pre_flu")) or (H.has_effect(H.u(ctx), "flu"))) and services.random.native_probability((10 + (H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack"))), (100)) then
        H.eoc_add_effect(H.u(ctx), "effect_vita_health_flu_protection", 864000, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_CURE_DISEASE_VS_FLU"] = eoc_vitakin_cure_disease_vs_flu

    COND["EOC_VITAKIN_CURE_DISEASE_VS_HAY_FEVER"] = function(ctx)
        return H.has_effect(H.u(ctx), "hay_fever")
    end

    eoc_vitakin_cure_disease_vs_hay_fever = function(ctx)
    if H.has_effect(H.u(ctx), "hay_fever") then
        services.messages.add(ctx:expand_text(services.translate("Your eyes burn and your nose is clogged with mucus.")), "bad")
        H.eoc_add_effect(H.u(ctx), "severe_hay_fever", (services.random.native_int(0, H.round_half_away(28800)) + 600), nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_CURE_DISEASE_VS_HAY_FEVER"] = eoc_vitakin_cure_disease_vs_hay_fever

    COND["EOC_VITAKIN_DEGENERATING_TOUCH_2"] = function(ctx)
        return (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER_EMANATION") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER_EMANATION")).value == true)))
    end

    eoc_vitakin_degenerating_touch_2 = function(ctx)
    if (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER_EMANATION") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER_EMANATION")).value == true))) then
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_power_level", H.char_spell_level(H.npc(ctx), "vita_degenerating_touch"))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_vitakinesis_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_min_possible_damage", ((((H.char_spell_level(H.npc(ctx), "vita_degenerating_touch") * 17) + 25) * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling")))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_damage", ((((H.char_spell_level(H.npc(ctx), "vita_degenerating_touch") * 32) + 55) * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling")))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_monster_damage", services.random.native_float(H.var_num(H.u(ctx), "vitakinesis_degen_min_possible_damage"), H.var_num(H.u(ctx), "vitakinesis_degen_max_possible_damage")))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_damage", ((H.char_spell_level(H.npc(ctx), "vita_degenerating_touch") * 25) + 30))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_min_possible_duration", math.max((30 - ((H.var_num(H.u(ctx), "vitakinesis_degen_power_level") * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling"))), 15))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_duration", math.max((75 - (((H.var_num(H.u(ctx), "vitakinesis_degen_power_level") * 2) * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling"))), 15))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_duration", services.random.native_float(H.var_num(H.u(ctx), "vitakinesis_degen_min_possible_duration"), H.var_num(H.u(ctx), "vitakinesis_degen_max_possible_duration")))
        H.eoc_cast_spell(H.u(ctx), "vita_degenerating_touch_self_monster", false, { hit_self = true })
        services.messages.add(ctx:expand_text(services.translate("Your target's flesh begins decaying before your eyes!")), "bad")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your target has no biology to affect!")), "bad")
        return false
    end
    end
    EOC["EOC_VITAKIN_DEGENERATING_TOUCH_2"] = eoc_vitakin_degenerating_touch_2

    COND["EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH_REMOVE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "TOXICFLESH") == 1
    end

    EOC["EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH_REMOVE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "TOXICFLESH") == 1 then
        H.lose_trait(H.u(ctx), "TOXICFLESH")
        return true
    end
    return false
    end

    eoc_vitakin_drug_purge = function(ctx)
    do local _a, _v = H.u(ctx), "vit_betablocker"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "vit_bloodthinner"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "vit_ibuprofen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "vit_mme"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "ethanol"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "BAC"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end
    EOC["EOC_VITAKIN_DRUG_PURGE"] = eoc_vitakin_drug_purge

    COND["EOC_VITAKIN_FERAL_VITA3_DEGENERATING_TOUCH"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_VITAKIN_FERAL_VITA3_DEGENERATING_TOUCH"] = function(ctx)
    if H.npc(ctx) ~= nil then
        H.eoc_cast_spell(H.u(ctx), "vita_feral_vitakin3_degenerating_touch", false, { hit_self = true })
        services.messages.add(ctx:expand_text(services.translate("Your flesh begins decaying before your eyes!")), "bad")
        return true
    else
        if (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER_EMANATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER_EMANATION")).value == true))) then
            do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "vita_feral_vitakin3_degenerating_touch_monster", (cs and cs.kind == 'monster'), { hit_self = true }) end end
            services.messages.add(ctx:expand_text(services.translate("Your flesh begins decaying before your eyes!")), "bad")
        end
        return false
    end
    end

    COND["EOC_VITAKIN_HEALING_TRANCE_EXPERIENCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_healing_trance")
    end

    EOC["EOC_VITAKIN_HEALING_TRANCE_EXPERIENCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_healing_trance") then
        if H.char_val_extra(H.u(ctx), "focus") >= 25 then
            H.set_char_val_extra(H.u(ctx), "focus", (services.random.native_int(0, H.round_half_away(10)) + 5), "-=")
        end
        do local _a, _sp = H.u(ctx), "vita_healing_trance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(900 - (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 12), 1800 - (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 25))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALING_TRANCE_EXPERIENCE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_HEALING_TRANCE_ONGOING_KAL_COSTS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_healing_trance")
    end

    EOC["EOC_VITAKIN_HEALING_TRANCE_ONGOING_KAL_COSTS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_healing_trance") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(120 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 12), 300 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 48))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALING_TRANCE_ONGOING_KAL_COSTS", nil) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_HEALTH_POWER_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_health")
    end

    EOC["EOC_VITAKIN_HEALTH_POWER_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_health") then
        if H.char_spell_level(H.u(ctx), "vita_health_power") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "vita_health_power", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "vita_health_power_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "vita_health_power") >= 1 then
            do local _a, _sp = H.u(ctx), "vita_health_power"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "vita_health_power_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_health_power") + H.char_spell_level(H.u(ctx), "vita_health_power_knack")) * 21) + 354) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_health_power") + H.char_spell_level(H.u(ctx), "vita_health_power_knack")) * 298) + 1550) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALTH_POWER_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_VITAKIN_HEALTH_POWER_VS_PRE_COMMON_COLD"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "pre_common_cold")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100))) == true
    end

    eoc_vitakin_health_power_vs_pre_common_cold = function(ctx)
    if (H.has_effect(H.u(ctx), "pre_common_cold")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100)) then
        H.eoc_add_effect(H.u(ctx), "effect_vita_health_common_cold_protection", 864000, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_HEALTH_POWER_VS_PRE_COMMON_COLD"] = eoc_vitakin_health_power_vs_pre_common_cold

    COND["EOC_VITAKIN_HEALTH_POWER_VS_PRE_CONJUNCTIVITIS_BACTERIA"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "pre_conjunctivitis_bacterial")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100))) == true
    end

    eoc_vitakin_health_power_vs_pre_conjunctivitis_bacteria = function(ctx)
    if (H.has_effect(H.u(ctx), "pre_conjunctivitis_bacterial")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100)) then
        H.eoc_add_effect(H.u(ctx), "effect_vita_health_conjunctivitis_bacterial_protection", 864000, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_HEALTH_POWER_VS_PRE_CONJUNCTIVITIS_BACTERIA"] = eoc_vitakin_health_power_vs_pre_conjunctivitis_bacteria

    COND["EOC_VITAKIN_HEALTH_POWER_VS_PRE_CONJUNCTIVITIS_VIRAL"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "pre_conjunctivitis_viral")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100))) == true
    end

    eoc_vitakin_health_power_vs_pre_conjunctivitis_viral = function(ctx)
    if (H.has_effect(H.u(ctx), "pre_conjunctivitis_viral")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100)) then
        H.eoc_add_effect(H.u(ctx), "effect_vita_health_conjunctivitis_viral_protection", 864000, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_HEALTH_POWER_VS_PRE_CONJUNCTIVITIS_VIRAL"] = eoc_vitakin_health_power_vs_pre_conjunctivitis_viral

    COND["EOC_VITAKIN_HEALTH_POWER_VS_PRE_FLU"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "pre_flu")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100))) == true
    end

    eoc_vitakin_health_power_vs_pre_flu = function(ctx)
    if (H.has_effect(H.u(ctx), "pre_flu")) and services.random.native_probability((10 + H.char_spell_level(H.u(ctx), "vita_health_power")), (100)) then
        H.eoc_add_effect(H.u(ctx), "effect_vita_health_flu_protection", 864000, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_HEALTH_POWER_VS_PRE_FLU"] = eoc_vitakin_health_power_vs_pre_flu

    COND["EOC_VITAKIN_INCREASED_HP_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_increase_hp")
    end

    EOC["EOC_VITAKIN_INCREASED_HP_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_increase_hp") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "vita_increased_hp", false))
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "vita_increased_hp"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_increased_hp") * 281.65) + 1084.5) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_increased_hp") * 681.96) + 2908.42) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_INCREASED_HP_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_VITAKIN_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_VITAKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_VITAKIN_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_VITAKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "VITAKINETIC", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "vita_health_power_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "vita_concentrated_healing_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "vita_remove_poison_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "vita_cure_disease_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "vita_banish_illness_knack", "", 6, "=")
        return true
    end
    return false
    end

    eoc_vitakin_mutagen_purge = function(ctx)
    do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_alpha"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_batrachian"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_beast"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_bird"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_cattle"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_cephalopod"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_chelator"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_chimera"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_crustacean"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_elfa"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_feline"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_fish"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_gastropod"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_human"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_insect"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_lizard"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_lupine"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_medical"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_mouse"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_plant"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_rabbit"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_raptor"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_rat"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_slime"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_spider"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_troglobite"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_ursine"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagenic_slurry"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutant_toxin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "mutagen_crustacean"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end
    EOC["EOC_VITAKIN_MUTAGEN_PURGE"] = eoc_vitakin_mutagen_purge

    COND["EOC_VITAKIN_NO_NEED_FOR_SLEEP_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep")
    end

    EOC["EOC_VITAKIN_NO_NEED_FOR_SLEEP_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 7)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "vita_no_need_for_sleep"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        if H.char_val_extra(H.u(ctx), "sleep_deprivation") >= 250 then
            H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 250, "-=")
        end
        if H.char_val_extra(H.u(ctx), "sleep_deprivation") >= 100 then
            H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 100, "-=")
        end
        if H.char_val_extra(H.u(ctx), "sleep_deprivation") >= 50 then
            H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 50, "-=")
        end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_no_need_for_sleep") * 210) + 1950) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_no_need_for_sleep") * 590) + 4180) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_NO_NEED_FOR_SLEEP_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_VITAKIN_RAD_PURGE_6"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 1) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 29)
    end

    eoc_vitakin_rad_purge_6 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 1) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 29) then
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads", 420, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads_sideeffects", 420, nil, 1, nil)
        H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_two", false, { hit_self = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You have no radiation in your body, and so no need to do anything.")), "good")
        return false
    end
    end
    EOC["EOC_VITAKIN_RAD_PURGE_6"] = eoc_vitakin_rad_purge_6

    COND["EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")
    end

    eoc_vitakin_remove_concentrated_healing = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_concentrated_healing") then
        do local _eg = H.safe_id('effect', "effect_vita_concentrated_healing"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vita_concentrated_healing_bonus"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vita_concentrated_healing_penalty"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING"] = eoc_vitakin_remove_concentrated_healing

    COND["EOC_VITAKIN_REMOVE_CURE_DISEASE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_cure_disease")
    end

    eoc_vitakin_remove_cure_disease = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_cure_disease") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_vita_cure_disease"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_CURE_DISEASE"] = eoc_vitakin_remove_cure_disease

    COND["EOC_VITAKIN_REMOVE_HEALTH_POWER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_health")
    end

    eoc_vitakin_remove_health_power = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_health") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_vita_health"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_HEALTH_POWER"] = eoc_vitakin_remove_health_power

    COND["EOC_VITAKIN_REMOVE_INCREASED_HP"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_increase_hp")
    end

    eoc_vitakin_remove_increased_hp = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_increase_hp") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_vita_increase_hp"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_INCREASED_HP"] = eoc_vitakin_remove_increased_hp

    COND["EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep")
    end

    eoc_vitakin_remove_no_need_for_sleep = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_vitakin_no_need_for_sleep"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP"] = eoc_vitakin_remove_no_need_for_sleep

    COND["EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH_2"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_return_from_death")
    end

    EOC["EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH_2"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_return_from_death") then
        do local _eg = H.safe_id('effect', "effect_vita_return_from_death"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_REMOVE_SLOW_BLEEDING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_slow_bleeding")
    end

    eoc_vitakin_remove_slow_bleeding = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_slow_bleeding") then
        do local _eg = H.safe_id('effect', "effect_vitakin_slow_bleeding"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vitakin_slow_bleeding_01"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vitakin_slow_bleeding_02"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vitakin_slow_bleeding_03"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_SLOW_BLEEDING"] = eoc_vitakin_remove_slow_bleeding

    COND["EOC_VITAKIN_REMOVE_SUPER_HEAL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_super_heal")
    end

    eoc_vitakin_remove_super_heal = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_super_heal") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_vita_super_heal"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_SUPER_HEAL"] = eoc_vitakin_remove_super_heal

    COND["EOC_VITAKIN_RETURN_FROM_DEATH_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_return_from_death")
    end

    EOC["EOC_VITAKIN_RETURN_FROM_DEATH_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_return_from_death") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 10)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "vitakin_return_from_death_kcal", (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0))
        do local _a, _sp = H.u(ctx), "vita_return_from_death"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_return_from_death") * 962) + 3978) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_return_from_death") * 2819) + 12360) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_RETURN_FROM_DEATH_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_VITAKIN_SLEEP_EXPERIENCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_wakeful_resting")
    end

    EOC["EOC_VITAKIN_SLEEP_EXPERIENCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_wakeful_resting") then
        if H.char_val_extra(H.u(ctx), "focus") >= 25 then
            H.set_char_val_extra(H.u(ctx), "focus", (services.random.native_int(0, H.round_half_away(10)) + 5), "-=")
        end
        do local _a, _sp = H.u(ctx), "vita_sleeping_trance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(1800 - (H.char_spell_level(H.u(ctx), "vita_sleeping_trance") * 25), 3600 - (H.char_spell_level(H.u(ctx), "vita_sleeping_trance") * 50))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SLEEP_EXPERIENCE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_SLOW_BLEEDING_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_slow_bleeding")
    end

    EOC["EOC_VITAKIN_SLOW_BLEEDING_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_slow_bleeding") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 1)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "vita_slow_bleeding"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_slow_bleeding") * 18) + 290) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_slow_bleeding") * 163) + 1174) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SLOW_BLEEDING_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_vitakin_stop_bleeding_item_01 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "vita_bandage_01" } }, { "EOC_VITAKIN_STOP_BLEEDING_ITEM_01_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_VITAKIN_STOP_BLEEDING_ITEM_01"] = eoc_vitakin_stop_bleeding_item_01

    EOC["EOC_VITAKIN_STOP_BLEEDING_ITEM_01_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_vitakin_stop_bleeding_item_02 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "vita_bandages_02" } }, { "EOC_VITAKIN_STOP_BLEEDING_ITEM_02_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_VITAKIN_STOP_BLEEDING_ITEM_02"] = eoc_vitakin_stop_bleeding_item_02

    EOC["EOC_VITAKIN_STOP_BLEEDING_ITEM_02_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_vitakin_stop_bleeding_item_03 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "vita_bandages_03" } }, { "EOC_VITAKIN_STOP_BLEEDING_ITEM_03_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_VITAKIN_STOP_BLEEDING_ITEM_03"] = eoc_vitakin_stop_bleeding_item_03

    EOC["EOC_VITAKIN_STOP_BLEEDING_ITEM_03_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_vitakin_stop_infection_item_01 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "vita_disinfectant_01" } }, { "EOC_VITAKIN_STOP_INFECTION_ITEM_01_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_VITAKIN_STOP_INFECTION_ITEM_01"] = eoc_vitakin_stop_infection_item_01

    EOC["EOC_VITAKIN_STOP_INFECTION_ITEM_01_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_vitakin_stop_infection_item_02 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "vita_disinfectant_02" } }, { "EOC_VITAKIN_STOP_INFECTION_ITEM_02_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_VITAKIN_STOP_INFECTION_ITEM_02"] = eoc_vitakin_stop_infection_item_02

    EOC["EOC_VITAKIN_STOP_INFECTION_ITEM_02_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_vitakin_stop_infection_item_03 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "vita_disinfectant_03" } }, { "EOC_VITAKIN_STOP_INFECTION_ITEM_03_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_VITAKIN_STOP_INFECTION_ITEM_03"] = eoc_vitakin_stop_infection_item_03

    EOC["EOC_VITAKIN_STOP_INFECTION_ITEM_03_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    COND["EOC_VITAKIN_SUPER_HEAL_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_super_heal")
    end

    EOC["EOC_VITAKIN_SUPER_HEAL_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_super_heal") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 9)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "vita_super_heal"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_super_heal") * 29) + 146) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_super_heal") * 110) + 372) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SUPER_HEAL_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_vitakin_super_heal_effects = function(ctx)
    if H.char_vitamin(H.u(ctx), "redcells") < 0 then
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 150; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "redcells") < (-1000) then
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "redcells") < (-10000) then
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "blood") < 0 then
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 150; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "blood") < (-1000) then
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "blood") < (-10000) then
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if (H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true)) or (H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true)) or (H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true)) or (H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true)) or (H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true)) or (H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true)) then
        do
            local _arr = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }
            for _, _v in ipairs(_arr) do
                H.set_var("context", nil, ctx, "id", _v)
                if H.char_hp(H.u(ctx), H.var_str("context", nil, ctx, "id", ""), false) < H.char_hp(H.u(ctx), H.var_str("context", nil, ctx, "id", ""), true) then
                    H.set_char_hp(H.u(ctx), H.var_str("context", nil, ctx, "id", ""), math.max((1 * H._jm_psionic_power_modifiers(ctx)), 1), "+=")
                end
            end
        end
    end
    if H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") >= 1 then
        H.eoc_add_effect(H.u(ctx), "bleed", 0, "arm_l", -1, nil)
    end
    if H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") >= 1 then
        H.eoc_add_effect(H.u(ctx), "bleed", 0, "arm_r", -1, nil)
    end
    if H.creature_effect_intensity(H.u(ctx), "bleed", "leg_l") >= 1 then
        H.eoc_add_effect(H.u(ctx), "bleed", 0, "leg_l", -1, nil)
    end
    if H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") >= 1 then
        H.eoc_add_effect(H.u(ctx), "bleed", 0, "leg_r", -1, nil)
    end
    if H.creature_effect_intensity(H.u(ctx), "bleed", "torso") >= 1 then
        H.eoc_add_effect(H.u(ctx), "bleed", 0, "torso", -1, nil)
    end
    if H.creature_effect_intensity(H.u(ctx), "bleed", "head") >= 1 then
        H.eoc_add_effect(H.u(ctx), "bleed", 0, "head", -1, nil)
    end
    return true
    end
    EOC["EOC_VITAKIN_SUPER_HEAL_EFFECTS"] = eoc_vitakin_super_heal_effects

    eoc_vita_super_heal_drain = function(ctx)
    do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(services.random.native_float(150, 650) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = services.random.native_float(150, 650); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
    do local _a, _v = H.u(ctx), "iron"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_float(50, 200); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "calcium"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_float(100, 200); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "vitC"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_float(20, 60); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    H.set_char_val_extra(H.u(ctx), "sleepiness", services.random.native_float(2, 10), "+=")
    return true
    end
    EOC["EOC_VITA_SUPER_HEAL_DRAIN"] = eoc_vita_super_heal_drain

    COND["EOC_MOM_PSYCHIC_VAMPIRE_VITAKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "MOM_PSYCHIC_VAMPIRE") == 1) and ((ctx:get_number("success") or 0) == H.global_var_num("true")) and (("vita_hurt_touch" == (H.var_str("context", nil, ctx, "spell", ""))) or ("vita_attack_touch" == (H.var_str("context", nil, ctx, "spell", ""))))
    end

    EOC["EOC_MOM_PSYCHIC_VAMPIRE_VITAKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "MOM_PSYCHIC_VAMPIRE") == 1) and ((ctx:get_number("success") or 0) == H.global_var_num("true")) and (("vita_hurt_touch" == (H.var_str("context", nil, ctx, "spell", ""))) or ("vita_attack_touch" == (H.var_str("context", nil, ctx, "spell", "")))) then
        eoc_mom_psychic_vampire_heal_hp(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_VITAKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1) and ("VITAKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_VITAKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1) and ("VITAKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_vitakinesis_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_VITAKIN3_DEATH_EFFECT"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "spawn_place", nil, nil, nil, { min_radius = 0 }, nil, false, true, {  }, {  })
    do local _cs = H.creature_snap(H.npc(ctx)); local _mg = H.safe_id('monster', "mon_feral_human_vita3_revived") or H.safe_id('monster_group', "mon_feral_human_vita3_revived"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 0, max_radius = 0 }); 
    end end
    eoc_vitakin3_death_effect_2(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_VITAKIN_BANISH_ILLNESS_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_MINOR"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_MINOR"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Purge Minor Ailments")), description = ctx:expand_text(services.translate("Attempt to cure your minor illnesses.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_VITAKIN_BANISH_ILLNESS_MINOR" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_ASTHMA"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_ASTHMA"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Purge Asthma")), description = ctx:expand_text(services.translate("Attempt to cure your asthma.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_VITAKIN_BANISH_ILLNESS_ASTHMA" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Purge Chemical Imbalance")), description = ctx:expand_text(services.translate("Attempt to cure your chemical imbalance.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Purge Kaluptic Psychosis")), description = ctx:expand_text(services.translate("Attempt to cure your kaluptic psychosis.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_JITTERY"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_JITTERY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Purge Jitters")), description = ctx:expand_text(services.translate("Attempt to cure your jitters.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_VITAKIN_BANISH_ILLNESS_JITTERY" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_MOODSWINGS"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_MOODSWINGS"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Purge Mood Swings")), description = ctx:expand_text(services.translate("Attempt to cure your mood swings.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_VITAKIN_BANISH_ILLNESS_MOODSWINGS" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_WEAKENING"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_WEAKENING"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Purge Wasting Sickness")), description = ctx:expand_text(services.translate("Attempt to cure your weakening sickness.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "EOC_VITAKIN_BANISH_ILLNESS_WEAKENING" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Purge Narcolepsy")), description = ctx:expand_text(services.translate("Attempt to cure your narcolepsy.  This meditation is extremely intensive, and is correspondingly more draining.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "EOC_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("Purge Seasonal Allergies")), description = ctx:expand_text(services.translate("Attempt to cure your seasonal allergies.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Purge Seasonal Affective Disorder")), description = ctx:expand_text(services.translate("Attempt to cure your seasonal affective disorder.")), enabled = _en, hotkey = "0" }); _targets[tostring(10)] = "EOC_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE" end end
        do local _en = (E.cond["EOC_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM"] == nil or E.cond["EOC_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(11), label = ctx:expand_text(services.translate("Purge Strange Blood Disorder")), description = ctx:expand_text(services.translate("Attempt to cure your strange blood disorder.")), enabled = _en, hotkey = "A" }); _targets[tostring(11)] = "EOC_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM" end end
        do local _en = (E.cond["EOC_NONE"] == nil or E.cond["EOC_NONE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(12), label = ctx:expand_text(services.translate("Nevermind")), description = ctx:expand_text(services.translate("Do nothing for now.")), enabled = _en, hotkey = "B" }); _targets[tostring(12)] = "EOC_NONE" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    eoc_vitakin_concentrated_healing_selector = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_ARM"] == nil or E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_ARM"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Left Arm")), description = ctx:expand_text(services.translate("Concentrate healing wounds on the left arm.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_ARM" end end
        do local _en = (E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_ARM"] == nil or E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_ARM"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Right Arm")), description = ctx:expand_text(services.translate("Concentrate healing wounds on the right arm.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_ARM" end end
        do local _en = (E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_HEAD"] == nil or E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_HEAD"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Head")), description = ctx:expand_text(services.translate("Concentrate healing wounds on the head.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_VITAKIN_CONCENTRATED_HEALING_HEAD" end end
        do local _en = (E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_LEG"] == nil or E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_LEG"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Left Leg")), description = ctx:expand_text(services.translate("Concentrate healing wounds on the left leg.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_VITAKIN_CONCENTRATED_HEALING_LEFT_LEG" end end
        do local _en = (E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_LEG"] == nil or E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_LEG"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Right Leg")), description = ctx:expand_text(services.translate("Concentrate healing wounds on the right leg.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_VITAKIN_CONCENTRATED_HEALING_RIGHT_LEG" end end
        do local _en = (E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_TORSO"] == nil or E.cond["EOC_VITAKIN_CONCENTRATED_HEALING_TORSO"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Torso")), description = ctx:expand_text(services.translate("Concentrate healing wounds on the torso.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_VITAKIN_CONCENTRATED_HEALING_TORSO" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Choose body part.")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end
    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_SELECTOR"] = eoc_vitakin_concentrated_healing_selector

    COND["EOC_VITAKIN_CURE_DISEASE_CHECKS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_cure_disease")
    end

    EOC["EOC_VITAKIN_CURE_DISEASE_CHECKS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_cure_disease") then
        eoc_vitakin_cure_disease_vs_common_cold(H.sub_ctx(ctx))
        eoc_vitakin_cure_disease_vs_flu(H.sub_ctx(ctx))
        eoc_vitakin_cure_disease_vs_hay_fever(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(math.max((600 - ((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 5)), 1), math.max((3600 - ((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 30)), 1))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CURE_DISEASE_CHECKS", nil) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_DEGENERATING_TOUCH"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_VITAKIN_DEGENERATING_TOUCH"] = function(ctx)
    if H.u(ctx) ~= nil then
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_power_level", H.char_spell_level(H.npc(ctx), "vita_degenerating_touch"))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_vitakinesis_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_min_possible_damage", ((((H.char_spell_level(H.npc(ctx), "vita_degenerating_touch") * 17) + 25) * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling")))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_damage", ((((H.char_spell_level(H.npc(ctx), "vita_degenerating_touch") * 32) + 55) * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling")))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_limb_damage", services.random.native_float(H.var_num(H.u(ctx), "vitakinesis_degen_min_possible_damage"), H.var_num(H.u(ctx), "vitakinesis_degen_max_possible_damage")))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_limb_damage", ((H.char_spell_level(H.npc(ctx), "vita_degenerating_touch") * 25) + 30))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_min_possible_duration", math.max((30 - ((H.var_num(H.u(ctx), "vitakinesis_degen_power_level") * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling"))), 15))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_max_possible_duration", math.max((75 - (((H.var_num(H.u(ctx), "vitakinesis_degen_power_level") * 2) * H.var_num(H.u(ctx), "vitakinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_vitakinesis_scaling"))), 15))
        H.set_var("actor", H.u(ctx), ctx, "vitakinesis_degen_duration", services.random.native_float(H.var_num(H.u(ctx), "vitakinesis_degen_min_possible_duration"), H.var_num(H.u(ctx), "vitakinesis_degen_max_possible_duration")))
        H.eoc_cast_spell(H.u(ctx), "vita_degenerating_touch_self_character", false, { hit_self = true })
        services.messages.add(ctx:expand_text(services.translate("Your target's flesh begins decaying before your eyes!")), "bad")
        return true
    else
        eoc_vitakin_degenerating_touch_2(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "TOXICFLESH") == 1)
    end

    eoc_vitakin_dextoxification_toxicflesh = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "TOXICFLESH") == 1) then
        do local _g = H.safe_id('mutation', "TOXICFLESH"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_remove_poison") + H.char_spell_level(H.u(ctx), "vita_remove_poison_knack")) * 4) + 156) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_remove_poison") + H.char_spell_level(H.u(ctx), "vita_remove_poison_knack")) * 32) + 418) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH_REMOVE", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH"] = eoc_vitakin_dextoxification_toxicflesh

    EOC["EOC_VITAKIN_HEALING_TRANCE"] = function(ctx)
    do local _g = H.safe_id('activity', "ACT_VITAKIN_HEALING_TRANCE_MEDITATE"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 144000))) end end
    H.eoc_add_effect(H.u(ctx), "effect_vitakin_healing_trance", 144000, nil, nil, nil)
    do local _t = math.max(1, H.rand_int(180 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 12), 900 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 48))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALING_TRANCE_ONGOING_KAL_COSTS", nil) end end
    do local _t = math.max(1, H.rand_int(120 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 2), 300 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALING_TRANCE_ONGOING_NETHER_ATTUNEMENT", nil) end end
    do local _t = math.max(1, H.rand_int(900 - (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 12), 1800 - (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 25))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALING_TRANCE_EXPERIENCE", nil) end end
    return true
    end

    COND["EOC_VITAKIN_HEALTH_POWER_VS_DISEASE_CHECK"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_vita_health")) and ((H.has_effect(H.u(ctx), "pre_common_cold")) or (H.has_effect(H.u(ctx), "pre_flu")) or (H.has_effect(H.u(ctx), "pre_conjunctivitis_viral")) or (H.has_effect(H.u(ctx), "pre_conjunctivitis_bacterial")))
    end

    EOC["EOC_VITAKIN_HEALTH_POWER_VS_DISEASE_CHECK"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_vita_health")) and ((H.has_effect(H.u(ctx), "pre_common_cold")) or (H.has_effect(H.u(ctx), "pre_flu")) or (H.has_effect(H.u(ctx), "pre_conjunctivitis_viral")) or (H.has_effect(H.u(ctx), "pre_conjunctivitis_bacterial"))) then
        eoc_vitakin_health_power_vs_pre_common_cold(H.sub_ctx(ctx))
        eoc_vitakin_health_power_vs_pre_flu(H.sub_ctx(ctx))
        eoc_vitakin_health_power_vs_pre_conjunctivitis_viral(H.sub_ctx(ctx))
        eoc_vitakin_health_power_vs_pre_conjunctivitis_bacteria(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_MoM_AEA_BLOOD_PURGE"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "iron") > 0 then
        do local _a, _v = H.u(ctx), "iron"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "vitC") > 0 then
        do local _a, _v = H.u(ctx), "vitC"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    if H.char_vitamin(H.u(ctx), "calcium") > 0 then
        do local _a, _v = H.u(ctx), "calcium"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    end
    eoc_vitakin_mutagen_purge(H.sub_ctx(ctx))
    eoc_vitakin_drug_purge(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_VITAKIN_BLOOD_PURGE"] = function(ctx)
    eoc_vitakin_mutagen_purge(H.sub_ctx(ctx))
    eoc_vitakin_drug_purge(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_VITAKIN_RAD_PURGE_5"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 30) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 59)
    end

    eoc_vitakin_rad_purge_5 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 30) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 59) then
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads", 900, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads_sideeffects", 900, nil, 2, nil)
        H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_three", false, { hit_self = true })
        return true
    else
        eoc_vitakin_rad_purge_6(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_VITAKIN_RAD_PURGE_5"] = eoc_vitakin_rad_purge_5

    COND["EOC_VITAKIN_HEALTH_POWER_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vita_health"))
    end

    EOC["EOC_VITAKIN_HEALTH_POWER_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vita_health")) then
        services.messages.add(ctx:expand_text(services.translate("Your skin prickles and you feel like you're bursting with energy.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_vitakin_remove_concentrated_healing(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_vita_health", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_health_power") + H.char_spell_level(H.u(ctx), "vita_health_power_knack")) * 21) + 354) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_health_power") + H.char_spell_level(H.u(ctx), "vita_health_power_knack")) * 298) + 1550) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALTH_POWER_DRAIN", nil) end end
        return true
    else
        eoc_vitakin_remove_health_power(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKIN_INCREASED_HP_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vita_increase_hp"))
    end

    EOC["EOC_VITAKIN_INCREASED_HP_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vita_increase_hp")) then
        services.messages.add(ctx:expand_text(services.translate("You feel more resilient.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_vita_increase_hp", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_increased_hp") * 281.65) + 1084.5) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_increased_hp") * 681.96) + 2908.42) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_INCREASED_HP_DRAIN", nil) end end
        return true
    else
        eoc_vitakin_remove_increased_hp(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKIN_NO_NEED_FOR_SLEEP_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep"))
    end

    EOC["EOC_VITAKIN_NO_NEED_FOR_SLEEP_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You blink suddenly.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_no_need_for_sleep", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_no_need_for_sleep") * 210) + 1950) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_no_need_for_sleep") * 590) + 4180) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_NO_NEED_FOR_SLEEP_DRAIN", nil) end end
        return true
    else
        eoc_vitakin_remove_no_need_for_sleep(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_return_from_death")
    end

    eoc_vitakin_remove_return_from_death = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_return_from_death") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(2, 2)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH_2", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH"] = eoc_vitakin_remove_return_from_death

    COND["EOC_VITAKIN_SLEEP"] = function(ctx)
        return (((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.char_val_extra(H.u(ctx), "sleep_deprivation")) >= 0)
    end

    EOC["EOC_VITAKIN_SLEEP"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.char_val_extra(H.u(ctx), "sleep_deprivation")) >= 0 then
        do local _g = H.safe_id('activity', "ACT_VITAKIN_WAKEFUL_REST_MEDITATE"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 30600))) end end
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_wakeful_resting", 30600, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(1800 - (H.char_spell_level(H.u(ctx), "vita_sleeping_trance") * 25), 3600 - (H.char_spell_level(H.u(ctx), "vita_sleeping_trance") * 50))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SLEEP_EXPERIENCE", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You're feeling refreshed and have no need to meditate.")), "mixed")
        return false
    end
    end

    COND["EOC_VITAKIN_SLOW_BLEEDING_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vitakin_slow_bleeding"))
    end

    EOC["EOC_VITAKIN_SLOW_BLEEDING_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vitakin_slow_bleeding")) then
        services.messages.add(ctx:expand_text(services.translate("You feel a warmth throughout your entire body.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_slow_bleeding", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_slow_bleeding") * 18) + 290) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_slow_bleeding") * 163) + 1174) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SLOW_BLEEDING_DRAIN", nil) end end
        return true
    else
        eoc_vitakin_remove_slow_bleeding(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_VITAKIN_STOP_BLEEDING_EOC"] = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "vita_stop_bleeding")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "vita_stop_bleeding_01", false, nil)
            eoc_vitakin_stop_bleeding_item_01(H.sub_ctx(ctx))
        elseif switch_val == 6 then
            H.eoc_cast_spell(H.u(ctx), "vita_stop_bleeding_02", false, nil)
            eoc_vitakin_stop_bleeding_item_02(H.sub_ctx(ctx))
        elseif switch_val == 12 then
            H.eoc_cast_spell(H.u(ctx), "vita_stop_bleeding_03", false, nil)
            eoc_vitakin_stop_bleeding_item_03(H.sub_ctx(ctx))
        end
    end
    return true
    end

    EOC["EOC_VITAKIN_STOP_INFECTION_SWITCH"] = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "vita_stop_infection")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "vita_stop_infection_01", false, nil)
            eoc_vitakin_stop_infection_item_01(H.sub_ctx(ctx))
        elseif switch_val == 6 then
            H.eoc_cast_spell(H.u(ctx), "vita_stop_infection_02", false, nil)
            eoc_vitakin_stop_infection_item_02(H.sub_ctx(ctx))
        elseif switch_val == 12 then
            H.eoc_cast_spell(H.u(ctx), "vita_stop_infection_03", false, nil)
            eoc_vitakin_stop_infection_item_03(H.sub_ctx(ctx))
        end
    end
    return true
    end

    COND["EOC_VITAKIN_RETURN_FROM_DEATH_RUN_HEALING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_super_heal_return_from_death")
    end

    EOC["EOC_VITAKIN_RETURN_FROM_DEATH_RUN_HEALING"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_super_heal_return_from_death") then
        eoc_vitakin_super_heal_effects(H.sub_ctx(ctx))
        eoc_vita_super_heal_drain(H.sub_ctx(ctx))
        eoc_vita_super_heal_drain(H.sub_ctx(ctx))
        eoc_vita_super_heal_drain(H.sub_ctx(ctx))
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(10)) + 2); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _t = math.max(1, H.rand_int(1, 3 - math.min(((H.char_spell_level(H.u(ctx), "vita_return_from_death") / 25) * H._jm_psionic_power_modifiers(ctx)), 2))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_RETURN_FROM_DEATH_RUN_HEALING", nil) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_SUPER_HEAL_RUN_HEALING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_super_heal")
    end

    EOC["EOC_VITAKIN_SUPER_HEAL_RUN_HEALING"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_super_heal") then
        eoc_vitakin_super_heal_effects(H.sub_ctx(ctx))
        eoc_vita_super_heal_drain(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(20 - math.min(((H.char_spell_level(H.u(ctx), "vita_super_heal") * 0.5) * H._jm_psionic_power_modifiers(ctx)), 17), 35 - math.min(((H.char_spell_level(H.u(ctx), "vita_super_heal") * 0.5) * H._jm_psionic_power_modifiers(ctx)), 28))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SUPER_HEAL_RUN_HEALING", nil) end end
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CURE_DISEASE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vita_cure_disease"))
    end

    EOC["EOC_VITAKIN_CURE_DISEASE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vita_cure_disease")) then
        services.messages.add(ctx:expand_text(services.translate("No disease is going to keep you down.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_cure_disease", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 48) + 1148) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 311) + 2834) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CURE_DISEASE_DRAIN", nil) end end
        do local _t = math.max(1, H.rand_int(math.max((600 - ((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 5)), 1), math.max((3600 - ((H.char_spell_level(H.u(ctx), "vita_cure_disease") + H.char_spell_level(H.u(ctx), "vita_cure_disease_knack")) * 30)), 1))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CURE_DISEASE_CHECKS", nil) end end
        return true
    else
        eoc_vitakin_remove_cure_disease(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_VITAKIN_DEXTOXIFICATION_CHECK_2"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You begin to sweat.")), "mixed")
    if H.u(ctx) then services.characters.add_wet(H.u(ctx), 8) end
    eoc_vitakin_dextoxification_toxicflesh(H.sub_ctx(ctx))
    do local _eg = H.safe_id('effect', "poison"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "badpoison"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_dmg"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_weaken"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_blind"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_pain"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "paralyzepoison"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    COND["EOC_VITAKIN_RAD_PURGE_4"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 60) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 124)
    end

    eoc_vitakin_rad_purge_4 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 60) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 124) then
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads", 1800, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads_sideeffects", 1800, nil, 3, nil)
        H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_four", false, { hit_self = true })
        return true
    else
        eoc_vitakin_rad_purge_5(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_VITAKIN_RAD_PURGE_4"] = eoc_vitakin_rad_purge_4

    COND["EOC_VITAKIN_RETURN_FROM_DEATH_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vita_return_from_death"))
    end

    EOC["EOC_VITAKIN_RETURN_FROM_DEATH_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vita_return_from_death")) then
        services.messages.add(ctx:expand_text(services.translate("You prepare yourself to return from near-death.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "vitakin_return_from_death_kcal", (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0))
        H.eoc_add_effect(H.u(ctx), "effect_vita_return_from_death", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_return_from_death") * 962) + 3978) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_return_from_death") * 2819) + 12360) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_RETURN_FROM_DEATH_DRAIN", nil) end end
        return true
    else
        eoc_vitakin_remove_return_from_death(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKINESIS_RETURN_FROM_DEATH_START"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_return_from_death")
    end

    eoc_vitakinesis_return_from_death_start = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_return_from_death") then
        do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor((H.var_num(H.u(ctx), "vitakin_return_from_death_kcal") * 0.8) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (H.var_num(H.u(ctx), "vitakin_return_from_death_kcal") * 0.8); local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        H.set_char_hp(H.u(ctx), "ALL_MINOR", 999, "=")
        H.set_char_hp(H.u(ctx), "torso", math.max(H.var_num(H.u(ctx), "vitakinesis_return_from_death_hp_torso"), 10), "=")
        H.set_char_hp(H.u(ctx), "head", math.max(H.var_num(H.u(ctx), "vitakinesis_return_from_death_hp_head"), 10), "=")
        H.set_char_hp(H.u(ctx), "arm_l", math.max(H.var_num(H.u(ctx), "vitakinesis_return_from_death_hp_arm_l"), 10), "=")
        H.set_char_hp(H.u(ctx), "arm_r", math.max(H.var_num(H.u(ctx), "vitakinesis_return_from_death_hp_arm_r"), 10), "=")
        H.set_char_hp(H.u(ctx), "leg_l", math.max(H.var_num(H.u(ctx), "vitakinesis_return_from_death_hp_leg_l"), 10), "=")
        H.set_char_hp(H.u(ctx), "leg_r", math.max(H.var_num(H.u(ctx), "vitakinesis_return_from_death_hp_leg_r"), 10), "=")
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "bad_food"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _eg = H.safe_id('effect', "corroding"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "onfire"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "dazed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "downed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "stunned"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "venom_blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "sap"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "staggered_character"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "nausea"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bleed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "deaf"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vita_return_from_death"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "effect_vita_super_heal_return_from_death", 20, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(2 - math.min(((H.char_spell_level(H.u(ctx), "vita_return_from_death") / 25) * H._jm_psionic_power_modifiers(ctx)), 1), 3 - math.min(((H.char_spell_level(H.u(ctx), "vita_return_from_death") / 25) * H._jm_psionic_power_modifiers(ctx)), 2))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_RETURN_FROM_DEATH_RUN_HEALING", nil) end end
        H.eoc_add_effect(H.u(ctx), "effect_vita_super_heal_pain_allayed", 300, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_VITAKINESIS_RETURN_FROM_DEATH_START"] = eoc_vitakinesis_return_from_death_start

    COND["EOC_VITAKIN_SUPER_HEAL_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vita_super_heal"))
    end

    EOC["EOC_VITAKIN_SUPER_HEAL_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vita_super_heal")) then
        services.messages.add(ctx:expand_text(services.translate("You feel a sudden sensation of fatigue and your wounds itch.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vita_super_heal", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(20 - math.min(((H.char_spell_level(H.u(ctx), "vita_super_heal") * 0.5) * H._jm_psionic_power_modifiers(ctx)), 17), 35 - math.min(((H.char_spell_level(H.u(ctx), "vita_super_heal") * 0.5) * H._jm_psionic_power_modifiers(ctx)), 28))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SUPER_HEAL_RUN_HEALING", nil) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "vita_super_heal") * 29) + 146) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "vita_super_heal") * 110) + 372) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_SUPER_HEAL_DRAIN", nil) end end
        return true
    else
        eoc_vitakin_remove_super_heal(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKIN_DEXTOXIFICATION_CHECK_1"] = function(ctx)
        return (H.has_effect(H.u(ctx), "poison")) or (H.has_effect(H.u(ctx), "poison", "head")) or (H.has_effect(H.u(ctx), "poison", "torso")) or (H.has_effect(H.u(ctx), "poison", "arm_r")) or (H.has_effect(H.u(ctx), "poison", "arm_l")) or (H.has_effect(H.u(ctx), "poison", "leg_r")) or (H.has_effect(H.u(ctx), "poison", "leg_l")) or (H.has_effect(H.u(ctx), "badpoison")) or (H.has_effect(H.u(ctx), "badpoison", "head")) or (H.has_effect(H.u(ctx), "badpoison", "torso")) or (H.has_effect(H.u(ctx), "badpoison", "arm_r")) or (H.has_effect(H.u(ctx), "badpoison", "arm_l")) or (H.has_effect(H.u(ctx), "badpoison", "leg_r")) or (H.has_effect(H.u(ctx), "badpoison", "leg_l")) or (H.has_effect(H.u(ctx), "venom_dmg")) or (H.has_effect(H.u(ctx), "venom_weaken")) or (H.has_effect(H.u(ctx), "venom_blind")) or (H.has_effect(H.u(ctx), "venom_pain")) or (H.has_effect(H.u(ctx), "paralyzepoison"))
    end

    EOC["EOC_VITAKIN_DEXTOXIFICATION_CHECK_1"] = function(ctx)
    if (H.has_effect(H.u(ctx), "poison")) or (H.has_effect(H.u(ctx), "poison", "head")) or (H.has_effect(H.u(ctx), "poison", "torso")) or (H.has_effect(H.u(ctx), "poison", "arm_r")) or (H.has_effect(H.u(ctx), "poison", "arm_l")) or (H.has_effect(H.u(ctx), "poison", "leg_r")) or (H.has_effect(H.u(ctx), "poison", "leg_l")) or (H.has_effect(H.u(ctx), "badpoison")) or (H.has_effect(H.u(ctx), "badpoison", "head")) or (H.has_effect(H.u(ctx), "badpoison", "torso")) or (H.has_effect(H.u(ctx), "badpoison", "arm_r")) or (H.has_effect(H.u(ctx), "badpoison", "arm_l")) or (H.has_effect(H.u(ctx), "badpoison", "leg_r")) or (H.has_effect(H.u(ctx), "badpoison", "leg_l")) or (H.has_effect(H.u(ctx), "venom_dmg")) or (H.has_effect(H.u(ctx), "venom_weaken")) or (H.has_effect(H.u(ctx), "venom_blind")) or (H.has_effect(H.u(ctx), "venom_pain")) or (H.has_effect(H.u(ctx), "paralyzepoison")) then
        services.messages.add(ctx:expand_text(services.translate("Your skin tingles as the poison begins to work its way out of your body.")), "mixed")
        do local _t = math.max(1, H.rand_int(math.max((15 - ((H.char_spell_level(H.u(ctx), "vita_remove_poison") + H.char_spell_level(H.u(ctx), "vita_remove_poison_knack")) * H._jm_psionic_power_modifiers(ctx))), 1), math.max((120 - (((H.char_spell_level(H.u(ctx), "vita_remove_poison") + H.char_spell_level(H.u(ctx), "vita_remove_poison_knack")) * H._jm_psionic_power_modifiers(ctx)) * 2)), 1))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_DEXTOXIFICATION_CHECK_2", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You're not suffering from poisoning and have nothing to detoxify.")), "good")
        return false
    end
    end

    COND["EOC_VITAKIN_RAD_PURGE_3"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 125) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 249)
    end

    eoc_vitakin_rad_purge_3 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 125) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 249) then
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads", 3900, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads_sideeffects", 3900, nil, 4, nil)
        H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_five", false, { hit_self = true })
        return true
    else
        eoc_vitakin_rad_purge_4(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_VITAKIN_RAD_PURGE_3"] = eoc_vitakin_rad_purge_3

    COND["EOC_VITAKINESIS_RETURN_FROM_DEATH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vita_return_from_death")
    end

    EOC["EOC_VITAKINESIS_RETURN_FROM_DEATH"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vita_return_from_death") then
        ccb.presentation.notice(ctx:expand_text(services.translate("As the wounds overtake you, you feel your powers go into overdrive.")))
        eoc_vitakinesis_return_from_death_start(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_RAD_PURGE_2"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) > 250) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 499)
    end

    eoc_vitakin_rad_purge_2 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) > 250) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 499) then
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads", 7500, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads_sideeffects", 7500, nil, 5, nil)
        H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_six", false, { hit_self = true })
        return true
    else
        eoc_vitakin_rad_purge_3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_VITAKIN_RAD_PURGE_2"] = eoc_vitakin_rad_purge_2

    COND["EOC_VITAKIN_RAD_PURGE"] = function(ctx)
        return (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 500
    end

    EOC["EOC_VITAKIN_RAD_PURGE"] = function(ctx)
    if (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 500 then
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads", 15000, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vitakin_purge_rads_sideeffects", 15000, nil, 6, nil)
        H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_seven", false, { hit_self = true })
        return true
    else
        eoc_vitakin_rad_purge_2(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")) and ((H.has_effect(H.u(ctx), "dermatik")) or (H.has_effect(H.u(ctx), "dermatik_visible")) or (H.has_effect(H.u(ctx), "dermatik", "head")) or (H.has_effect(H.u(ctx), "dermatik", "torso")) or (H.has_effect(H.u(ctx), "dermatik", "arm_r")) or (H.has_effect(H.u(ctx), "dermatik", "arm_l")) or (H.has_effect(H.u(ctx), "dermatik", "leg_r")) or (H.has_effect(H.u(ctx), "dermatik", "leg_l")))
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")) and ((H.has_effect(H.u(ctx), "dermatik")) or (H.has_effect(H.u(ctx), "dermatik_visible")) or (H.has_effect(H.u(ctx), "dermatik", "head")) or (H.has_effect(H.u(ctx), "dermatik", "torso")) or (H.has_effect(H.u(ctx), "dermatik", "arm_r")) or (H.has_effect(H.u(ctx), "dermatik", "arm_l")) or (H.has_effect(H.u(ctx), "dermatik", "leg_r")) or (H.has_effect(H.u(ctx), "dermatik", "leg_l"))) then
        eoc_vitakin_concentrated_healing_dermatik_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK_2"] = function(ctx)
        return (services.random.native_probability((10 + (H.char_spell_level(H.u(ctx), "vita_concentrated_healing") * 3)), (100)) and (H.char_vitamin(H.u(ctx), "dermatik_larva_size") <= 720) and ((H.var_str("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "")) == (H.var_str("global", nil, ctx, "IMPREGNATED_BODYPART", "")))) == true
    end

    eoc_vitakin_concentrated_healing_dermatik_check_2 = function(ctx)
    if services.random.native_probability((10 + (H.char_spell_level(H.u(ctx), "vita_concentrated_healing") * 3)), (100)) and (H.char_vitamin(H.u(ctx), "dermatik_larva_size") <= 720) and ((H.var_str("actor", H.u(ctx), ctx, "latest_concentrated_body_part", "")) == (H.var_str("global", nil, ctx, "IMPREGNATED_BODYPART", ""))) then
        do local _a, _v = H.u(ctx), "mutant_toxin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = H.char_vitamin(H.u(ctx), "dermatik_larva_size"); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _eg = H.safe_id('effect', "dermatik"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "dermatik_visible"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _a, _v = H.u(ctx), "dermatik_larva_size"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        services.messages.add(ctx:expand_text(services.translate("You feel a severe itching sensation.")), "mixed")
        return true
    else
        do local _t = math.max(1, H.rand_int(3600 - ((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") * 60) * H._jm_psionic_power_modifiers(ctx)), 3600 - ((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") * 60) * H._jm_psionic_power_modifiers(ctx)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK", nil) end end
        return false
    end
    end
    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK_2"] = eoc_vitakin_concentrated_healing_dermatik_check_2

    COND["EOC_VITAKIN_CONCENTRATED_HEALING_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_vita_concentrated_healing"))
    end

    EOC["EOC_VITAKIN_CONCENTRATED_HEALING_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_vita_concentrated_healing")) then
        services.messages.add(ctx:expand_text(services.translate("Your injuries itch.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_vita_concentrated_healing", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_vitakin_concentrated_healing_selector(H.sub_ctx(ctx))
        eoc_vitakin_remove_health_power(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 73) + 463) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 284) + 1034) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CONCENTRATED_HEALING_DRAIN", nil) end end
        do local _t = math.max(1, H.rand_int(3600 - (((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 60) * H._jm_psionic_power_modifiers(ctx)), 3600 - (((H.char_spell_level(H.u(ctx), "vita_concentrated_healing") + H.char_spell_level(H.u(ctx), "vita_concentrated_healing_knack")) * 60) * H._jm_psionic_power_modifiers(ctx)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK", nil) end end
        return true
    else
        eoc_vitakin_remove_concentrated_healing(H.sub_ctx(ctx))
        return false
    end
    end

end
