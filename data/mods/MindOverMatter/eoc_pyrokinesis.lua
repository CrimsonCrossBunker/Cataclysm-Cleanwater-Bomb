-- Domain EOC handlers: MindOverMatter / eoc_pyrokinesis
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_powers_in_nether_check_pyrokinesis_2
    local eoc_pyrokin_call_flame_grant_item_3
    local eoc_pyrokin_cauterize_head_infection_check_check_2
    local eoc_pyrokin_cauterize_left_arm_infection_check_2
    local eoc_pyrokin_cauterize_left_leg_infection_check_2
    local eoc_pyrokin_cauterize_right_arm_infection_check_2
    local eoc_pyrokin_cauterize_right_leg_infection_check_2
    local eoc_pyrokin_cauterize_torso_infection_check_2
    local eoc_pyrokin_remove_blazing_aura
    local eoc_pyrokin_remove_flame_immunity
    local eoc_pyro_remove_fire_tool
    local eoc_pyro_remove_torch_weld
    local eoc_pyro_remove_warmth_cloak
    local eoc_pyrokin_call_flame_grant_item_2
    local eoc_pyrokin_call_flame_grant_item
    local eoc_pyrokin_cauterize_head_2
    local eoc_pyrokin_cauterize_left_arm_2
    local eoc_pyrokin_cauterize_left_leg_2
    local eoc_pyrokin_cauterize_right_arm_2
    local eoc_pyrokin_cauterize_right_leg_2
    local eoc_pyrokin_cauterize_body_2

    EOC["EOC_MOM_NO_EFFECT"] = function(ctx)
    return true
    end

    COND["EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FEVER"] = function(ctx)
        return ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 75)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FEVER"] = function(ctx)
    if ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 75) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120) * 1.5), 0, 105) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 180) * 3), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 25) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel feverish and weak.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_pyrokinetic_fever", (600 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FOG"] = function(ctx)
        return ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FOG"] = function(ctx)
    if ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) then
        if services.random.native_probability(((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120), 0, 70) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 190) * 2.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 10) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your skin feels a cycle of hot and cold flashes as the temperature drops and humidity rises.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_pyrokinetic_fog", (240 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_PYROKINESIS_2"] = function(ctx)
        return (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_PYROKINESIS")) == true
    end

    eoc_powers_in_nether_check_pyrokinesis_2 = function(ctx)
    if H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_PYROKINESIS") then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_PYROKINESIS_2"] = eoc_powers_in_nether_check_pyrokinesis_2

    COND["EOC_PSIONICS_PYROKINETIC_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "PYROKINETIC") == 1) and ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_pyrokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_PYROKINETIC_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PYROKINETIC") == 1) and ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_pyrokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_pyrokin_overload", ((5 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_BLAZING_AURA_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_aura")
    end

    EOC["EOC_PYROKIN_BLAZING_AURA_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_aura") then
        if H.char_spell_level(H.u(ctx), "pyrokinetic_aura") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "pyrokinetic_aura", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "pyrokinetic_aura_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "pyrokinetic_aura") >= 1 then
            H.adjust_spell_exp(H.u(ctx), "pyrokinetic_aura", H._jm_psionic_power_experience_formula(ctx), "+=")
        else
            H.adjust_spell_exp(H.u(ctx), "pyrokinetic_aura_knack", H._jm_psionic_power_experience_formula(ctx), "+=")
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int((((H.char_spell_level(H.u(ctx), "pyrokinetic_aura") + H.char_spell_level(H.u(ctx), "pyrokinetic_aura_knack")) * 7) + 45) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "pyrokinetic_aura") + H.char_spell_level(H.u(ctx), "pyrokinetic_aura_knack")) * 19) + 180) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_BLAZING_AURA_DRAIN")
        return true
    else
        return false
    end
    end

    COND["EOC_PYROKIN_CALL_FLAME_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_fire_tool")
    end

    EOC["EOC_PYROKIN_CALL_FLAME_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_fire_tool") then
        if H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "pyrokinetic_call_flames", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "pyrokinetic_call_flames_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames") >= 1 then
            H.adjust_spell_exp(H.u(ctx), "pyrokinetic_call_flames", H._jm_psionic_power_experience_formula(ctx), "+=")
        else
            H.adjust_spell_exp(H.u(ctx), "pyrokinetic_call_flames_knack", H._jm_psionic_power_experience_formula(ctx), "+=")
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int((((H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames") + H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames_knack")) * 50) + 500) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames") + H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames_knack")) * 160) + 1800) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_CALL_FLAME_DRAIN")
        return true
    else
        return false
    end
    end

    COND["EOC_PYROKIN_CALL_FLAME_GRANT_ITEM_3"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARM_TENTACLES_4") == 1
    end

    eoc_pyrokin_call_flame_grant_item_3 = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARM_TENTACLES_4") == 1 then
        H.eoc_spawn_item(H.u(ctx), "pyrokinetic_fire_tool_four_arms", 1, false, true, nil)
        return true
    else
        H.eoc_spawn_item(H.u(ctx), "pyrokinetic_fire_tool", 1, false, true, nil)
        return false
    end
    end
    EOC["EOC_PYROKIN_CALL_FLAME_GRANT_ITEM_3"] = eoc_pyrokin_call_flame_grant_item_3

    COND["EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK_CHECK_2"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "infected", "head") >= 1
    end

    eoc_pyrokin_cauterize_head_infection_check_check_2 = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "infected", "head") >= 1 then
        H.eoc_add_effect(H.u(ctx), "infected", -1, "head", (H.creature_effect_intensity(H.u(ctx), "infected", "head") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("The infection on your head is getting worse.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "infected", -1, "head", 1, nil)
        services.messages.add(ctx:expand_text(services.translate("The wound on your head you tried to cauterize is starting to itch and swell.  It's probably infected.")), "bad")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK_CHECK_2"] = eoc_pyrokin_cauterize_head_infection_check_check_2

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK_2"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "infected", "arm_l") >= 1
    end

    eoc_pyrokin_cauterize_left_arm_infection_check_2 = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "infected", "arm_l") >= 1 then
        H.eoc_add_effect(H.u(ctx), "infected", -1, "arm_l", (H.creature_effect_intensity(H.u(ctx), "infected", "arm_l") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("The infection on your left arm is getting worse.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "infected", -1, "arm_l", 1, nil)
        services.messages.add(ctx:expand_text(services.translate("The wound on your left arm you tried to cauterize is starting to itch and swell.  It's probably infected.")), "bad")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK_2"] = eoc_pyrokin_cauterize_left_arm_infection_check_2

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK_2"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "infected", "leg_l") >= 1
    end

    eoc_pyrokin_cauterize_left_leg_infection_check_2 = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "infected", "leg_l") >= 1 then
        H.eoc_add_effect(H.u(ctx), "infected", -1, "leg_l", (H.creature_effect_intensity(H.u(ctx), "infected", "leg_l") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("The infection on your left leg is getting worse.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "infected", -1, "leg_l", 1, nil)
        services.messages.add(ctx:expand_text(services.translate("The wound on your left leg you tried to cauterize is starting to itch and swell.  It's probably infected.")), "bad")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK_2"] = eoc_pyrokin_cauterize_left_leg_infection_check_2

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK_2"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "infected", "arm_r") >= 1
    end

    eoc_pyrokin_cauterize_right_arm_infection_check_2 = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "infected", "arm_r") >= 1 then
        H.eoc_add_effect(H.u(ctx), "infected", -1, "arm_r", (H.creature_effect_intensity(H.u(ctx), "infected", "arm_r") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("The infection on your right arm is getting worse.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "infected", -1, "arm_r", 1, nil)
        services.messages.add(ctx:expand_text(services.translate("The wound on your right arm you tried to cauterize is starting to itch and swell.  It's probably infected.")), "bad")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK_2"] = eoc_pyrokin_cauterize_right_arm_infection_check_2

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK_2"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "infected", "leg_r") >= 1
    end

    eoc_pyrokin_cauterize_right_leg_infection_check_2 = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "infected", "leg_r") >= 1 then
        H.eoc_add_effect(H.u(ctx), "infected", -1, "leg_r", (H.creature_effect_intensity(H.u(ctx), "infected", "leg_r") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("The infection on your right leg is getting worse.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "infected", -1, "leg_r", 1, nil)
        services.messages.add(ctx:expand_text(services.translate("The wound on your right leg you tried to cauterize is starting to itch and swell.  It's probably infected.")), "bad")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK_2"] = eoc_pyrokin_cauterize_right_leg_infection_check_2

    COND["EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK_2"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "infected", "torso") >= 1
    end

    eoc_pyrokin_cauterize_torso_infection_check_2 = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "infected", "torso") >= 1 then
        H.eoc_add_effect(H.u(ctx), "infected", -1, "torso", (H.creature_effect_intensity(H.u(ctx), "infected", "torso") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("The infection on your torso is getting worse.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "infected", -1, "torso", 1, nil)
        services.messages.add(ctx:expand_text(services.translate("The wound on your torso you tried to cauterize is starting to itch and swell.  It's probably infected.")), "bad")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK_2"] = eoc_pyrokin_cauterize_torso_infection_check_2

    COND["EOC_PYROKIN_FLAME_IMMUNITY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity")
    end

    EOC["EOC_PYROKIN_FLAME_IMMUNITY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 7)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        H.adjust_spell_exp(H.u(ctx), "pyrokinetic_flame_immunity", H._jm_psionic_power_experience_formula(ctx), "+=")
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "pyrokinetic_flame_immunity") * 11) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "pyrokinetic_flame_immunity") * 47) + 570) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_FLAME_IMMUNITY_DRAIN")
        return true
    else
        return false
    end
    end

    EOC["EOC_PYROKIN_INTENSIFY_FLAMES"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Choose target.")), "neutral")
    if H.pos_in_field(H.get_tripoint_var("context", nil, ctx, "pyrokin_intensify_flames_target"), "fd_fire") then
        do local _p, _g = H.get_tripoint_var("context", nil, ctx, "pyrokin_intensify_flames_target"), H.safe_id('field', "fd_fire"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_fire", { radius = 0, intensity = 1 }) end end
    end
    H.eoc_cast_spell(H.u(ctx), "pyrokinetic_intensify_flames_target_creature", false, { target = H.get_tripoint_var("context", nil, ctx, "pyrokin_intensify_flames_target") })
    return true
    end

    COND["EOC_PYROKIN_REMOVE_BLAZING_AURA"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_aura")
    end

    eoc_pyrokin_remove_blazing_aura = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_aura") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.remove_effect(H.u(ctx), "effect_pyrokinetic_aura")
        return true
    end
    return false
    end
    EOC["EOC_PYROKIN_REMOVE_BLAZING_AURA"] = eoc_pyrokin_remove_blazing_aura

    COND["EOC_PYROKIN_REMOVE_FLAME_IMMUNITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity")
    end

    eoc_pyrokin_remove_flame_immunity = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.remove_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity")
        return true
    end
    return false
    end
    EOC["EOC_PYROKIN_REMOVE_FLAME_IMMUNITY"] = eoc_pyrokin_remove_flame_immunity

    COND["EOC_PYROKIN_TORCH_WELD_DRAIN"] = function(ctx)
        return H.char_has_item(H.u(ctx), "pyrokinetic_torch_weld")
    end

    EOC["EOC_PYROKIN_TORCH_WELD_DRAIN"] = function(ctx)
    if H.char_has_item(H.u(ctx), "pyrokinetic_torch_weld") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 5)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        H.adjust_spell_exp(H.u(ctx), "pyrokinetic_lance", H._jm_psionic_power_experience_formula(ctx), "+=")
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "pyrokinetic_lance") * 114) + 205) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "pyrokinetic_lance") * 492) + 2460) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_TORCH_WELD_DRAIN")
        return true
    else
        return false
    end
    end

    COND["EOC_PYROKIN_WARMTH_CLOAK_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_cloak")
    end

    EOC["EOC_PYROKIN_WARMTH_CLOAK_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_cloak") then
        if H.char_spell_level(H.u(ctx), "pyrokinetic_cloak") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "pyrokinetic_cloak", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "pyrokinetic_cloak_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "pyrokinetic_cloak") >= 1 then
            H.adjust_spell_exp(H.u(ctx), "pyrokinetic_cloak", H._jm_psionic_power_experience_formula(ctx), "+=")
        else
            H.adjust_spell_exp(H.u(ctx), "pyrokinetic_cloak_knack", H._jm_psionic_power_experience_formula(ctx), "+=")
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int((((H.char_spell_level(H.u(ctx), "pyrokinetic_cloak") + H.char_spell_level(H.u(ctx), "pyrokinetic_cloak_knack")) * 29) + 180) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "pyrokinetic_cloak") + H.char_spell_level(H.u(ctx), "pyrokinetic_cloak_knack")) * 192) + 1440) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_WARMTH_CLOAK_DRAIN")
        return true
    else
        return false
    end
    end

    COND["EOC_PYRO_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "PYROKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_PYROKINESIS"))) == true
    end

    EOC["EOC_PYRO_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "PYROKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_PYROKINESIS")) then
        H.set_spell_adj(H.u(ctx), "caster_level", "PYROKINETIC", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_flash_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_intensify_flames_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_eruption_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_call_flames_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_cloak_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_flamethrower_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_aura_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "pyrokinetic_blast_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_PYRO_REMOVE_FIRE_TOOL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_fire_tool")
    end

    eoc_pyro_remove_fire_tool = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_fire_tool") then
        services.messages.add(ctx:expand_text(services.translate("The flames over your hand gutter and die out.")), "bad")
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.remove_item(H.u(ctx), "pyrokinetic_fire_tool")
        H.remove_item(H.u(ctx), "pyrokinetic_fire_tool_four_arms")
        H.remove_item(H.u(ctx), "pyrokinetic_fire_tool_six_arms")
        H.remove_item(H.u(ctx), "pyrokinetic_fire_tool_eight_arms")
        H.remove_effect(H.u(ctx), "effect_pyrokinetic_fire_tool")
        return true
    end
    return false
    end
    EOC["EOC_PYRO_REMOVE_FIRE_TOOL"] = eoc_pyro_remove_fire_tool

    COND["EOC_PYRO_REMOVE_TORCH_WELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_torch_weld")
    end

    eoc_pyro_remove_torch_weld = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_torch_weld") then
        services.messages.add(ctx:expand_text(services.translate("The line of fire vanishes in an instant.")), "bad")
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.remove_item(H.u(ctx), "pyrokinetic_torch_weld")
        H.remove_effect(H.u(ctx), "effect_pyrokinetic_torch_weld")
        return true
    end
    return false
    end
    EOC["EOC_PYRO_REMOVE_TORCH_WELD"] = eoc_pyro_remove_torch_weld

    COND["EOC_PYRO_REMOVE_WARMTH_CLOAK"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_pyrokinetic_cloak")
    end

    eoc_pyro_remove_warmth_cloak = function(ctx)
    if H.has_effect(H.u(ctx), "effect_pyrokinetic_cloak") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.remove_effect(H.u(ctx), "effect_pyrokinetic_cloak")
        return true
    end
    return false
    end
    EOC["EOC_PYRO_REMOVE_WARMTH_CLOAK"] = eoc_pyro_remove_warmth_cloak

    EOC["EOC_SPELL_PYROKIN_BANISH_HEAT"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "pyrokin_banish_thermogenesis", false, nil)
    services.messages.add(ctx:expand_text(services.translate("The heated air you have been maintaining returns to normal.")), "neutral")
    return true
    end

    EOC["EOC_SPELL_PYROKIN_SUMMON_HEAT_1"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "pyrokin_summon_thermogenesis_1", false, { targeted = true, message = ctx:expand_text(services.translate("The air nearby grows slightly warmer.")) })
    H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_two", false, { hit_self = true })
    return true
    end

    EOC["EOC_SPELL_PYROKIN_SUMMON_HEAT_2"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "pyrokin_summon_thermogenesis_2", false, { targeted = true, message = ctx:expand_text(services.translate("Warm air swirls from the spot.")) })
    H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_four", false, { hit_self = true })
    return true
    end

    EOC["EOC_SPELL_PYROKIN_SUMMON_HEAT_3"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "pyrokin_summon_thermogenesis_3", false, { targeted = true, message = ctx:expand_text(services.translate("Hot air swirls from the spot.")) })
    H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_six", false, { hit_self = true })
    return true
    end

    EOC["EOC_SPELL_PYROKIN_SUMMON_HEAT_4"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "pyrokin_summon_thermogenesis_4", false, { targeted = true, message = ctx:expand_text(services.translate("The air grows as hot as a summer day.")) })
    H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_eight", false, { hit_self = true })
    return true
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_PYROKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PYROKINETIC") == 1) and ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_PYROKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PYROKINETIC") == 1) and ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_pyrokinesis_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_CALL_FLAME_GRANT_ITEM_2"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARACHNID_ARMS_OK") == 1
    end

    eoc_pyrokin_call_flame_grant_item_2 = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARACHNID_ARMS_OK") == 1 then
        H.eoc_spawn_item(H.u(ctx), "pyrokinetic_fire_tool_six_arms", 1, false, true, nil)
        return true
    else
        eoc_pyrokin_call_flame_grant_item_3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_PYROKIN_CALL_FLAME_GRANT_ITEM_2"] = eoc_pyrokin_call_flame_grant_item_2

    COND["EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (15))) == true
    end

    EOC["EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK"] = function(ctx)
    if services.random.native_probability((1), (15)) then
        eoc_pyrokin_cauterize_head_infection_check_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (15))) == true
    end

    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK"] = function(ctx)
    if services.random.native_probability((1), (15)) then
        eoc_pyrokin_cauterize_left_arm_infection_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (15))) == true
    end

    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK"] = function(ctx)
    if services.random.native_probability((1), (15)) then
        eoc_pyrokin_cauterize_left_leg_infection_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (15))) == true
    end

    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK"] = function(ctx)
    if services.random.native_probability((1), (15)) then
        eoc_pyrokin_cauterize_right_arm_infection_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (15))) == true
    end

    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK"] = function(ctx)
    if services.random.native_probability((1), (15)) then
        eoc_pyrokin_cauterize_right_leg_infection_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (15))) == true
    end

    EOC["EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK"] = function(ctx)
    if services.random.native_probability((1), (15)) then
        eoc_pyrokin_cauterize_torso_infection_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PYROKIN_BLAZING_AURA_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_pyrokinetic_aura"))
    end

    EOC["EOC_PYROKIN_BLAZING_AURA_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_pyrokinetic_aura")) then
        services.messages.add(ctx:expand_text(services.translate("You set the air around yourself ablaze.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_pyrokinetic_aura", -1, nil, nil, nil)
        H.schedule_eoc(H.rand_int((((H.char_spell_level(H.u(ctx), "pyrokinetic_aura") + H.char_spell_level(H.u(ctx), "pyrokinetic_aura_knack")) * 7) + 45) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "pyrokinetic_aura") + H.char_spell_level(H.u(ctx), "pyrokinetic_aura_knack")) * 19) + 180) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_BLAZING_AURA_DRAIN")
        return true
    else
        eoc_pyrokin_remove_blazing_aura(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PYROKIN_FLAME_IMMUNITY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity"))
    end

    EOC["EOC_PYROKIN_FLAME_IMMUNITY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity")) then
        services.messages.add(ctx:expand_text(services.translate("The nearby air loses any heat.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_pyrokinetic_flame_immunity", -1, nil, nil, nil)
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "pyrokinetic_flame_immunity") * 11) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "pyrokinetic_flame_immunity") * 47) + 570) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_FLAME_IMMUNITY_DRAIN")
        return true
    else
        eoc_pyrokin_remove_flame_immunity(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PYROKIN_TORCH_WELD_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_pyrokinetic_torch_weld"))
    end

    EOC["EOC_PYROKIN_TORCH_WELD_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_pyrokinetic_torch_weld")) then
        services.messages.add(ctx:expand_text(services.translate("A searing line of flame springs forth from your finger.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_pyrokinetic_torch_weld", -1, nil, nil, nil)
        H.eoc_spawn_item(H.u(ctx), "pyrokinetic_torch_weld", 1, false, true, nil)
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "pyrokinetic_lance") * 114) + 205) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "pyrokinetic_lance") * 492) + 2460) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_TORCH_WELD_DRAIN")
        return true
    else
        eoc_pyro_remove_torch_weld(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PYROKIN_WARMTH_CLOAK_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_pyrokinetic_cloak"))
    end

    EOC["EOC_PYROKIN_WARMTH_CLOAK_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_pyrokinetic_cloak")) then
        services.messages.add(ctx:expand_text(services.translate("You heat the nearby air to a comfortable temperature.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_pyrokinetic_cloak", -1, nil, nil, nil)
        H.schedule_eoc(H.rand_int((((H.char_spell_level(H.u(ctx), "pyrokinetic_cloak") + H.char_spell_level(H.u(ctx), "pyrokinetic_cloak_knack")) * 29) + 180) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "pyrokinetic_cloak") + H.char_spell_level(H.u(ctx), "pyrokinetic_cloak_knack")) * 192) + 1440) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_WARMTH_CLOAK_DRAIN")
        return true
    else
        eoc_pyro_remove_warmth_cloak(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_SPELL_PYROKIN_THERMOGENESIS_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_SPELL_PYROKIN_SUMMON_HEAT_1", label = ctx:expand_text(services.translate("Minor thermogenesis")), description = ctx:expand_text(services.translate("Raise the temperature a few degrees.")), hotkey = "1", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_SPELL_PYROKIN_SUMMON_HEAT_2", label = ctx:expand_text(services.translate("Lesser thermogenesis")), description = ctx:expand_text(services.translate("Raise the temperature from a summer night to a summer day.")), hotkey = "2", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 3, eoc = "EOC_SPELL_PYROKIN_SUMMON_HEAT_3", label = ctx:expand_text(services.translate("Greater thermogenesis")), description = ctx:expand_text(services.translate("Raise the temperature from winter to early fall.")), hotkey = "3", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 4, eoc = "EOC_SPELL_PYROKIN_SUMMON_HEAT_4", label = ctx:expand_text(services.translate("Major thermogenesis")), description = ctx:expand_text(services.translate("Raise the temperature from winter to summer.")), hotkey = "4", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 5, eoc = "EOC_SPELL_PYROKIN_BANISH_HEAT", label = ctx:expand_text(services.translate("Banish all thermogenesis nodes")), description = ctx:expand_text(services.translate("Stop all current thermogenesis.")), hotkey = "5", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 6, eoc = "EOC_MOM_NO_EFFECT", label = ctx:expand_text(services.translate("Nevermind")), description = ctx:expand_text(services.translate("Do nothing for now.")), hotkey = "6", show_disabled = true })
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_PYROKIN_CALL_FLAME_GRANT_ITEM"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARM_TENTACLES_8") == 1
    end

    eoc_pyrokin_call_flame_grant_item = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARM_TENTACLES_8") == 1 then
        H.eoc_spawn_item(H.u(ctx), "pyrokinetic_fire_tool_eight_arms", 1, false, true, nil)
        return true
    else
        eoc_pyrokin_call_flame_grant_item_2(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_PYROKIN_CALL_FLAME_GRANT_ITEM"] = eoc_pyrokin_call_flame_grant_item

    COND["EOC_PYROKIN_CAUTERIZE_HEAD_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7))
    end

    eoc_pyrokin_cauterize_head_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7)) then
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "head", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "head") + 1), nil)
        H.remove_effect(H.u(ctx), "bleed", "head")
        H.set_char_hp(H.u(ctx), "head", 1, "-=")
        local _a41 = H.u(ctx)
        if _a41 then services.characters.adjust(_a41, { pain = math.floor(services.random.native_float(1, 4)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "head", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "head") + 1), nil)
        H.set_char_hp(H.u(ctx), "head", 3, "-=")
        local _a42 = H.u(ctx)
        if _a42 then services.characters.adjust(_a42, { pain = math.floor(services.random.native_float(2, 6)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_HEAD_2"] = eoc_pyrokin_cauterize_head_2

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_ARM_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7))
    end

    eoc_pyrokin_cauterize_left_arm_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7)) then
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "arm_l", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "arm_l") + 1), nil)
        H.remove_effect(H.u(ctx), "bleed", "arm_l")
        H.set_char_hp(H.u(ctx), "arm_l", 1, "-=")
        local _a37 = H.u(ctx)
        if _a37 then services.characters.adjust(_a37, { pain = math.floor(services.random.native_float(1, 2)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "arm_l", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "arm_l") + 1), nil)
        H.set_char_hp(H.u(ctx), "arm_l", 3, "-=")
        local _a38 = H.u(ctx)
        if _a38 then services.characters.adjust(_a38, { pain = math.floor(services.random.native_float(1, 3)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_ARM_2"] = eoc_pyrokin_cauterize_left_arm_2

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_LEG_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7))
    end

    eoc_pyrokin_cauterize_left_leg_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7)) then
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "leg_l", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "leg_r") + 1), nil)
        H.remove_effect(H.u(ctx), "bleed", "leg_l")
        H.set_char_hp(H.u(ctx), "leg_l", 1, "-=")
        local _a43 = H.u(ctx)
        if _a43 then services.characters.adjust(_a43, { pain = math.floor(services.random.native_float(1, 2)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "leg_l", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "leg_l") + 1), nil)
        H.set_char_hp(H.u(ctx), "leg_l", 3, "-=")
        local _a44 = H.u(ctx)
        if _a44 then services.characters.adjust(_a44, { pain = math.floor(services.random.native_float(1, 3)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_LEG_2"] = eoc_pyrokin_cauterize_left_leg_2

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7))
    end

    eoc_pyrokin_cauterize_right_arm_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7)) then
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "arm_r", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "arm_r") + 1), nil)
        H.remove_effect(H.u(ctx), "bleed", "arm_r")
        H.set_char_hp(H.u(ctx), "arm_r", 1, "-=")
        local _a39 = H.u(ctx)
        if _a39 then services.characters.adjust(_a39, { pain = math.floor(services.random.native_float(1, 2)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "arm_r", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "arm_r") + 1), nil)
        H.set_char_hp(H.u(ctx), "arm_r", 3, "-=")
        local _a40 = H.u(ctx)
        if _a40 then services.characters.adjust(_a40, { pain = math.floor(services.random.native_float(1, 3)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_2"] = eoc_pyrokin_cauterize_right_arm_2

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7))
    end

    eoc_pyrokin_cauterize_right_leg_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7)) then
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "leg_r", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "leg_r") + 1), nil)
        H.remove_effect(H.u(ctx), "bleed", "leg_r")
        H.set_char_hp(H.u(ctx), "leg_r", 1, "-=")
        local _a45 = H.u(ctx)
        if _a45 then services.characters.adjust(_a45, { pain = math.floor(services.random.native_float(1, 2)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "leg_r", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "leg_r") + 1), nil)
        H.set_char_hp(H.u(ctx), "leg_r", 3, "-=")
        local _a46 = H.u(ctx)
        if _a46 then services.characters.adjust(_a46, { pain = math.floor(services.random.native_float(1, 3)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_2"] = eoc_pyrokin_cauterize_right_leg_2

    COND["EOC_PYROKIN_CAUTERIZE_BODY_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7))
    end

    eoc_pyrokin_cauterize_body_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_MED") == 1) or (services.proficiencies.has_id_text(H.u(ctx), "prof_burn_care").value == true) or ((services.random.native_int(1, 10) + (H.char_skill(H.u(ctx), "firstaid"))) > (7)) then
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "torso", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "torso") + 1), nil)
        H.remove_effect(H.u(ctx), "bleed", "torso")
        H.set_char_hp(H.u(ctx), "torso", 1, "-=")
        local _a47 = H.u(ctx)
        if _a47 then services.characters.adjust(_a47, { pain = math.floor(services.random.native_float(1, 3)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_psi_post_cauterize", (services.random.native_int(0, H.round_half_away(10800)) + 3600), "torso", (H.creature_effect_intensity(H.u(ctx), "effect_psi_post_cauterize", "torso") + 1), nil)
        H.set_char_hp(H.u(ctx), "torso", 3, "-=")
        local _a48 = H.u(ctx)
        if _a48 then services.characters.adjust(_a48, { pain = math.floor(services.random.native_float(1, 3)) }) end
        H.schedule_eoc(H.rand_int(21600, 86400), "eoc:EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK")
        return false
    end
    end
    EOC["EOC_PYROKIN_CAUTERIZE_BODY_2"] = eoc_pyrokin_cauterize_body_2

    COND["EOC_PYROKIN_CALL_FLAME_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_pyrokinetic_fire_tool"))
    end

    EOC["EOC_PYROKIN_CALL_FLAME_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_pyrokinetic_fire_tool")) then
        services.messages.add(ctx:expand_text(services.translate("Flames begin dancing in the air above your hand.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_pyrokin_call_flame_grant_item(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_pyrokinetic_fire_tool", -1, nil, nil, nil)
        H.schedule_eoc(H.rand_int((((H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames") + H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames_knack")) * 50) + 500) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames") + H.char_spell_level(H.u(ctx), "pyrokinetic_call_flames_knack")) * 160) + 1800) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_PYROKIN_CALL_FLAME_DRAIN")
        return true
    else
        eoc_pyro_remove_fire_tool(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PYROKIN_CAUTERIZE_HEAD"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "bleed", "head") <= 29
    end

    EOC["EOC_PYROKIN_CAUTERIZE_HEAD"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "bleed", "head") <= 29 then
        eoc_pyrokin_cauterize_head_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The bleeding is too much for you to stop with your powers.")), "bad")
        return false
    end
    end

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_ARM"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") <= 29
    end

    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_ARM"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") <= 29 then
        eoc_pyrokin_cauterize_left_arm_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The bleeding is too much for you to stop with your powers.")), "bad")
        return false
    end
    end

    COND["EOC_PYROKIN_CAUTERIZE_LEFT_LEG"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") <= 29
    end

    EOC["EOC_PYROKIN_CAUTERIZE_LEFT_LEG"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") <= 29 then
        eoc_pyrokin_cauterize_left_leg_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The bleeding is too much for you to stop with your powers.")), "bad")
        return false
    end
    end

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") <= 29
    end

    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_ARM"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") <= 29 then
        eoc_pyrokin_cauterize_right_arm_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The bleeding is too much for you to stop with your powers.")), "bad")
        return false
    end
    end

    COND["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") <= 29
    end

    EOC["EOC_PYROKIN_CAUTERIZE_RIGHT_LEG"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") <= 29 then
        eoc_pyrokin_cauterize_right_leg_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The bleeding is too much for you to stop with your powers.")), "bad")
        return false
    end
    end

    COND["EOC_PYROKIN_CAUTERIZE_BODY"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "bleed", "torso") <= 29
    end

    EOC["EOC_PYROKIN_CAUTERIZE_BODY"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "bleed", "torso") <= 29 then
        eoc_pyrokin_cauterize_body_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The bleeding is too much for you to stop with your powers.")), "bad")
        return false
    end
    end

    EOC["EOC_PYROKIN_CAUTERIZE_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_PYROKIN_CAUTERIZE_LEFT_ARM", label = ctx:expand_text(services.translate("Left Arm")), description = ctx:expand_text(services.translate("Cauterize wounds on the left arm.")), hotkey = "1", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_PYROKIN_CAUTERIZE_RIGHT_ARM", label = ctx:expand_text(services.translate("Right Arm")), description = ctx:expand_text(services.translate("Cauterize wounds on the right arm.")), hotkey = "2", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 3, eoc = "EOC_PYROKIN_CAUTERIZE_HEAD", label = ctx:expand_text(services.translate("Head")), description = ctx:expand_text(services.translate("Cauterize wounds on the head.")), hotkey = "3", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 4, eoc = "EOC_PYROKIN_CAUTERIZE_LEFT_LEG", label = ctx:expand_text(services.translate("Left Leg")), description = ctx:expand_text(services.translate("Cauterize wounds on the left leg.")), hotkey = "4", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 5, eoc = "EOC_PYROKIN_CAUTERIZE_RIGHT_LEG", label = ctx:expand_text(services.translate("Right Leg")), description = ctx:expand_text(services.translate("Cauterize wounds on the right leg.")), hotkey = "5", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 6, eoc = "EOC_PYROKIN_CAUTERIZE_BODY", label = ctx:expand_text(services.translate("Torso")), description = ctx:expand_text(services.translate("Cauterize wounds on the torso.")), hotkey = "6", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 7, eoc = "EOC_MOM_NO_EFFECT", label = ctx:expand_text(services.translate("Nevermind.")), description = ctx:expand_text(services.translate("Do nothing for now.")), hotkey = "7", show_disabled = true })
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

end
