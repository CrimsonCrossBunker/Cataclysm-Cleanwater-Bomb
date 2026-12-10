-- Domain EOC handlers: aftershock_exoplanet / eoc_esper_psionics
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_afs_concentration_costs_focus
    local eoc_afs_concentration_success_proficiency_master
    local eoc_afs_concentration_vs_limit_calculations
    local eoc_afs_electrokin_hacking_interface_switcher
    local eoc_afs_esper_consequences_value_increaser_2
    local eoc_afs_precog_craft_bonus_switcher
    local eoc_afs_psi_maintenance_makes_you_weary
    local eoc_afs_psi_practice_focus_mod_4
    local eoc_afs_psi_skill_increase_on_use_finalize
    local eoc_afs_repeated_channeling_value_increaser_2
    local eoc_afs_telekinetic_push_direction_picker
    local eoc_afs_telekinetic_push_down_checker
    local eoc_check_gamebegin_afs_electrokin_recipe_hacking_interface
    local eoc_check_gamebegin_afs_electrokin_recipe_personal_battery
    local eoc_check_gamebegin_afs_electrokin_recipe_recharge_vehicle
    local eoc_check_gamebegin_afs_electrokin_recipe_see_electric
    local eoc_check_gamebegin_afs_electrokin_recipe_shock_touch
    local eoc_check_gamebegin_afs_electrokin_recipe_zap_enemies
    local eoc_check_gamebegin_afs_precog_recipe_craft_bonus
    local eoc_check_gamebegin_afs_precog_recipe_damage_foresee
    local eoc_check_gamebegin_afs_precog_recipe_danger_sense
    local eoc_check_gamebegin_afs_precog_recipe_dodge_bonus
    local eoc_check_gamebegin_afs_precog_recipe_melee_enhance
    local eoc_check_gamebegin_afs_precog_recipe_ranged_enhance
    local eoc_check_gamebegin_afs_telekinetic_recipe_mindhammer
    local eoc_check_gamebegin_afs_telekinetic_recipe_momentum
    local eoc_check_gamebegin_afs_telekinetic_recipe_move_creature
    local eoc_check_gamebegin_afs_telekinetic_recipe_move_item
    local eoc_check_gamebegin_afs_telekinetic_recipe_wave_of_force
    local eoc_check_gamebegin_afs_telepath_recipe_blast
    local eoc_check_gamebegin_afs_telepath_recipe_confusion
    local eoc_check_gamebegin_afs_telepath_recipe_mind_sense
    local eoc_check_gamebegin_afs_telepath_recipe_shield
    local eoc_check_gamebegin_afs_telepath_recipe_suggestion
    local eoc_afs_concentration_success_proficiency_int
    local eoc_afs_power_maintenance_minus_one
    local eoc_afs_power_maintenance_plus_one
    local eoc_afs_psi_practice_focus_mod_3
    local eoc_teach_afs_electrokinetic_contemplate_recipes
    local eoc_teach_afs_precog_contemplate_recipes
    local eoc_teach_afs_telekinetic_contemplate_recipes
    local eoc_teach_afs_telepath_contemplate_recipes
    local eoc_afs_concentration_success_proficiency
    local eoc_afs_electrokin_remove_hacking_interface
    local eoc_afs_electrokin_remove_personal_battery
    local eoc_afs_electrokin_remove_see_electricity
    local eoc_afs_precog_remove_craft_bonus
    local eoc_afs_precog_remove_danger_sense
    local eoc_afs_precog_remove_dodge_bonus
    local eoc_afs_precog_remove_melee_enhance
    local eoc_afs_precog_remove_ranged_enhance
    local eoc_afs_telekin_remove_momentum
    local eoc_afs_telepath_remove_sense_minds
    local eoc_afs_telepath_remove_telepathic_shield
    local eoc_afs_telepath_remove_telepathic_suggestion
    local eoc_afs_psi_practice_focus_mod_2
    local eoc_afs_end_psi_powers_maintained
    local eoc_afs_esper_dazed_ends_powers_2
    local eoc_afs_power_maintenance_concentration_check

    COND["EOC_AFS_CONCENTRATION_COSTS_FOCUS"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0) and (H.char_val_extra(H.u(ctx), "focus") >= 15)
    end

    eoc_afs_concentration_costs_focus = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0) and (H.char_val_extra(H.u(ctx), "focus") >= 15) then
        H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        return true
    end
    return false
    end
    EOC["EOC_AFS_CONCENTRATION_COSTS_FOCUS"] = eoc_afs_concentration_costs_focus

    COND["EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY_MASTER"] = function(ctx)
        return (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value == true)) and (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0)
    end

    eoc_afs_concentration_success_proficiency_master = function(ctx)
    if (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value == true)) and (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0) then
        H.add_proficiency_progress(H.u(ctx), "prof_concentration_master", ((services.random.native_int(0, H.round_half_away(4)) / 96) * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)), "percent", false, "+=")
        return true
    end
    return false
    end
    EOC["EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY_MASTER"] = eoc_afs_concentration_success_proficiency_master

    COND["EOC_AFS_CONCENTRATION_VS_LIMIT_CALCULATIONS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > H._jm_concentration_calculations(ctx)
    end

    eoc_afs_concentration_vs_limit_calculations = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > H._jm_concentration_calculations(ctx) then
        services.messages.add(ctx:expand_text(services.translate("It's taking you a lot of concentration to maintain your powers.  You're not sure you'll be able to do it for very long.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_afs_psi_intense_concentration", -1, nil, nil, nil)
        return true
    else
        if H.has_effect(H.u(ctx), "effect_afs_psi_intense_concentration") then
            services.messages.add(ctx:expand_text(services.translate("As you stop concentrating, your mind clears a bit.  It's easier to think now.")), "good")
            do local _eg = H.safe_id('effect', "effect_afs_psi_intense_concentration"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        return false
    end
    end
    EOC["EOC_AFS_CONCENTRATION_VS_LIMIT_CALCULATIONS"] = eoc_afs_concentration_vs_limit_calculations

    eoc_afs_electrokin_hacking_interface_switcher = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface")
        if switch_val == 0 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_1", 1, false, true, nil)
        elseif switch_val == 5 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_2", 1, false, true, nil)
        elseif switch_val == 10 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_3", 1, false, true, nil)
        elseif switch_val == 15 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_4", 1, false, true, nil)
        elseif switch_val == 20 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_5", 1, false, true, nil)
        end
    end
    return true
    end
    EOC["EOC_AFS_ELECTROKIN_HACKING_INTERFACE_SWITCHER"] = eoc_afs_electrokin_hacking_interface_switcher

    EOC["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_COUNTER"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "afs_electrokin_personal_battery_count", (H.var_num(H.u(ctx), "afs_electrokin_personal_battery_count")) + (1))
    return true
    end

    EOC["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_VALUE_ADDED"] = function(ctx)
    if H.var_num(H.u(ctx), "afs_electrokin_personal_battery_count") > 0 then
        H.set_var("actor", H.npc(ctx), ctx, "afs_electrokin_charging_value_counter", (H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter")) + ((((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") / 5) + 1) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))) / H.var_num(H.u(ctx), "afs_electrokin_personal_battery_count")))
    end
    return true
    end

    COND["EOC_AFS_ESPER_CONSEQUENCES_VALUE_DECREASER"] = function(ctx)
        return H.var_num(H.u(ctx), "esper_repeated_channeling_value") > 0
    end

    EOC["EOC_AFS_ESPER_CONSEQUENCES_VALUE_DECREASER"] = function(ctx)
    if H.var_num(H.u(ctx), "esper_repeated_channeling_value") > 0 then
        H.set_var("actor", H.u(ctx), ctx, "esper_repeated_channeling_value", (H.var_num(H.u(ctx), "esper_repeated_channeling_value")) - (1))
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "esper_repeated_channeling_value", 0)
        return false
    end
    end

    COND["EOC_AFS_ESPER_CONSEQUENCES_VALUE_INCREASER_2"] = function(ctx)
        return H.var_num(H.u(ctx), "esper_repeated_channeling_value") < 20
    end

    eoc_afs_esper_consequences_value_increaser_2 = function(ctx)
    if H.var_num(H.u(ctx), "esper_repeated_channeling_value") < 20 then
        H.set_var("actor", H.u(ctx), ctx, "esper_repeated_channeling_value", (H.var_num(H.u(ctx), "esper_repeated_channeling_value")) + (services.random.native_float(1, 5)))
        return true
    end
    return false
    end
    EOC["EOC_AFS_ESPER_CONSEQUENCES_VALUE_INCREASER_2"] = eoc_afs_esper_consequences_value_increaser_2

    COND["EOC_AFS_LECTROKIN_PERSONAL_BATTERY_INV_SCANNER_CHARGER"] = function(ctx)
        return H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 1
    end

    EOC["EOC_AFS_LECTROKIN_PERSONAL_BATTERY_INV_SCANNER_CHARGER"] = function(ctx)
    if H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 1 then
        if H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 5 then
            H.set_bionic_power(H.npc(ctx), 5, "+=")
            H.set_var("actor", H.npc(ctx), ctx, "afs_electrokin_charging_value_counter", (H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter")) - (5))
        else
            if H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 4 then
                H.set_bionic_power(H.npc(ctx), 4, "+=")
                H.set_var("actor", H.npc(ctx), ctx, "afs_electrokin_charging_value_counter", (H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter")) - (4))
            else
                if H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 3 then
                    H.set_bionic_power(H.npc(ctx), 3, "+=")
                    H.set_var("actor", H.npc(ctx), ctx, "afs_electrokin_charging_value_counter", (H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter")) - (3))
                else
                    if H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 2 then
                        H.set_bionic_power(H.npc(ctx), 2, "+=")
                        H.set_var("actor", H.npc(ctx), ctx, "afs_electrokin_charging_value_counter", (H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter")) - (2))
                    else
                        if H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter") >= 1 then
                            H.set_bionic_power(H.npc(ctx), 1, "+=")
                            H.set_var("actor", H.npc(ctx), ctx, "afs_electrokin_charging_value_counter", (H.var_num(H.npc(ctx), "afs_electrokin_charging_value_counter")) - (1))
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_AFS_PRECOG_CRAFTING_ADD_BLINDNESS_WHEN_CRAFTING"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_AFS_PRECOG_CRAFTING_ADD_BLINDNESS_WHEN_CRAFTING"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", "")))) then
        H.eoc_add_effect(H.u(ctx), "effect_afs_precog_craft_bonus_blindness", 43200, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You close your eyes as the visions overtake you.")), "mixed")
        return true
    end
    return false
    end

    COND["EOC_AFS_PRECOG_CRAFTING_REMOVE_BLINDNESS_WHEN_DONE_CRAFTING"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) and (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus_blindness")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_AFS_PRECOG_CRAFTING_REMOVE_BLINDNESS_WHEN_DONE_CRAFTING"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) and (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus_blindness")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", "")))) then
        do local _eg = H.safe_id('effect', "effect_afs_precog_craft_bonus_blindness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("You open your eyes as the visions fade.")), "neutral")
        return true
    end
    return false
    end

    eoc_afs_precog_craft_bonus_switcher = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus")
        if switch_val == 0 then
            do local _g = H.safe_id('mutation', "AFS_PRECOG_CRAFT_BONUS_01"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 4 then
            do local _g = H.safe_id('mutation', "AFS_PRECOG_CRAFT_BONUS_02"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 8 then
            do local _g = H.safe_id('mutation', "AFS_PRECOG_CRAFT_BONUS_03"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 12 then
            do local _g = H.safe_id('mutation', "AFS_PRECOG_CRAFT_BONUS_04"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 16 then
            do local _g = H.safe_id('mutation', "AFS_PRECOG_CRAFT_BONUS_05"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 20 then
            do local _g = H.safe_id('mutation', "AFS_PRECOG_CRAFT_BONUS_06"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        end
    end
    return true
    end
    EOC["EOC_AFS_PRECOG_CRAFT_BONUS_SWITCHER"] = eoc_afs_precog_craft_bonus_switcher

    COND["EOC_AFS_PRECOG_FOREWARNING_REMOVE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_damage_foresee")
    end

    EOC["EOC_AFS_PRECOG_FOREWARNING_REMOVE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_damage_foresee") then
        do local _eg = H.safe_id('effect', "effect_afs_precog_damage_foresee"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_AFS_PSIONICS_ADVERSE_EVENT_HEADACHE"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "esper_repeated_channeling_value") * 8) + (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * 3)) + (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") * 20)), (1000))) == true
    end

    EOC["EOC_AFS_PSIONICS_ADVERSE_EVENT_HEADACHE"] = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "esper_repeated_channeling_value") * 8) + (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * 3)) + (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") * 20)), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, your head begins to throb.")), "bad")
        H.eoc_add_effect(H.u(ctx), "effect_afs_esper_headache", services.random.native_float(900, 3600), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_AFS_PSIONICS_ADVERSE_EVENT_HEALTH_PENALTY"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "esper_repeated_channeling_value") * 8) + (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * 3)) + (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") * 20)), (1000))) == true
    end

    EOC["EOC_AFS_PSIONICS_ADVERSE_EVENT_HEALTH_PENALTY"] = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "esper_repeated_channeling_value") * 8) + (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * 3)) + (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") * 20)), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel enervated.")), "bad")
        H.set_char_health(H.u(ctx), (10 + services.random.native_int(0, H.round_half_away(25))), "-=")
        return true
    end
    return false
    end

    COND["EOC_AFS_PSIONICS_ADVERSE_EVENT_NOSEBLEED"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "esper_repeated_channeling_value") * 8) + (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * 3)) + (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") * 20)), (1000))) == true
    end

    EOC["EOC_AFS_PSIONICS_ADVERSE_EVENT_NOSEBLEED"] = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "esper_repeated_channeling_value") * 8) + (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * 3)) + (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") * 20)), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, blood drips from your nose.")), "bad")
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "head", 1, nil)
        H.set_char_hp(H.u(ctx), "head", 1, "-=")
        return true
    end
    return false
    end

    eoc_afs_psi_maintenance_makes_you_weary = function(ctx)
    H.set_var("context", nil, ctx, "channeling_weariness", H._jm_psionics_weariness_calculations(ctx, (ctx:get_number("difficulty") or 0)))
    do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("channeling_weariness") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("channeling_weariness") or 0); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
    do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("channeling_weariness") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("channeling_weariness") or 0); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
    return true
    end
    EOC["EOC_AFS_PSI_MAINTENANCE_MAKES_YOU_WEARY"] = eoc_afs_psi_maintenance_makes_you_weary

    COND["EOC_AFS_PSI_PRACTICE_FOCUS_MOD_4"] = function(ctx)
        return H.char_val_extra(H.u(ctx), "focus") >= 30
    end

    eoc_afs_psi_practice_focus_mod_4 = function(ctx)
    if H.char_val_extra(H.u(ctx), "focus") >= 30 then
        H.set_char_val_extra(H.u(ctx), "focus", 5, "-=")
        return true
    end
    return false
    end
    EOC["EOC_AFS_PSI_PRACTICE_FOCUS_MOD_4"] = eoc_afs_psi_practice_focus_mod_4

    eoc_afs_psi_skill_increase_on_use_finalize = function(ctx)
    local _a4 = H.u(ctx)
    local _sg5 = H.safe_id("skill", "metaphysics")
    if _a4 and _sg5 then services.skills.set(_a4, _sg5, { exercise_raw = math.floor((H.char_skill_exp(_a4, "metaphysics", true)) + ((150 * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
    return true
    end
    EOC["EOC_AFS_PSI_SKILL_INCREASE_ON_USE_FINALIZE"] = eoc_afs_psi_skill_increase_on_use_finalize

    COND["EOC_AFS_REPEATED_CHANNELING_VALUE_DECREASER"] = function(ctx)
        return H.var_num(H.u(ctx), "afs_psi_repeated_channeling_value") > 0
    end

    EOC["EOC_AFS_REPEATED_CHANNELING_VALUE_DECREASER"] = function(ctx)
    if H.var_num(H.u(ctx), "afs_psi_repeated_channeling_value") > 0 then
        H.set_var("actor", H.u(ctx), ctx, "afs_psi_repeated_channeling_value", (H.var_num(H.u(ctx), "afs_psi_repeated_channeling_value")) - (1))
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "afs_psi_repeated_channeling_value", 0)
        return false
    end
    end

    COND["EOC_AFS_REPEATED_CHANNELING_VALUE_INCREASER_2"] = function(ctx)
        return H.var_num(H.u(ctx), "afs_psi_repeated_channeling_value") < 25
    end

    eoc_afs_repeated_channeling_value_increaser_2 = function(ctx)
    if H.var_num(H.u(ctx), "afs_psi_repeated_channeling_value") < 25 then
        H.set_var("actor", H.u(ctx), ctx, "afs_psi_repeated_channeling_value", (H.var_num(H.u(ctx), "afs_psi_repeated_channeling_value")) + (services.random.native_float(1, 2.4)))
        return true
    end
    return false
    end
    EOC["EOC_AFS_REPEATED_CHANNELING_VALUE_INCREASER_2"] = eoc_afs_repeated_channeling_value_increaser_2

    EOC["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PULL"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "afs_telekinetic_item_pull_real", false, { targeted = true })
    return true
    end

    EOC["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PUSH"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "afs_telekinetic_item_push_real", false, { targeted = true })
    return true
    end

    EOC["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "afs_telekinetic_force_shove_toward_target", false, { targeted = true })
    return true
    end

    EOC["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "afs_telekinetic_force_shove_away_target", false, { targeted = true })
    return true
    end

    eoc_afs_telekinetic_push_direction_picker = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "u_pos", nil, nil, nil, nil, nil, false, true, {  }, {  })
    services.messages.add(ctx:expand_text(services.translate("Select direction.")), "neutral")
    do local c, r = H.get_tripoint_var("context", nil, ctx, "u_pos"), H.get_tripoint_var("context", nil, ctx, "push_direction_incorrect"); if c and r then local mp = services.coords.tripoint_abs_ms(2*(c.x or 0)-(r.x or 0), 2*(c.y or 0)-(r.y or 0), c.z or 0); H.set_var("context", nil, ctx, "push_direction_correct", mp) end end
    if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor(H.var_num(H.u(ctx), "afs_telekinesis_shove_spell_level")), stun = 1, dam_mult = 2, direction = H.get_tripoint_var("context", nil, ctx, "push_direction_correct") }) end
    return true
    end
    EOC["EOC_AFS_TELEKINETIC_PUSH_DIRECTION_PICKER"] = eoc_afs_telekinetic_push_direction_picker

    COND["EOC_AFS_TELEKINETIC_PUSH_DOWN_CHECKER"] = function(ctx)
        return (services.random.native_probability((H.var_num(H.u(ctx), "weight_ratio") * 1000), (1000))) == true
    end

    eoc_afs_telekinetic_push_down_checker = function(ctx)
    if services.random.native_probability((H.var_num(H.u(ctx), "weight_ratio") * 1000), (1000)) then
        H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You shove your target off their feet.")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You attempt to shove your target but they are too heavy!")), "bad")
        return false
    end
    end
    EOC["EOC_AFS_TELEKINETIC_PUSH_DOWN_CHECKER"] = eoc_afs_telekinetic_push_down_checker

    COND["EOC_AFS_TELEKIN_WAVE_TARGETS"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_AFS_TELEKIN_WAVE_TARGETS"] = function(ctx)
    if ctx:has_speaker() then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", H.char_spell_level(H.npc(ctx), "afs_telekinetic_wave"))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_weight_ratio", 55)
        H.set_var("actor", H.u(ctx), ctx, "weight_ratio", ((((H.var_num(H.u(ctx), "telekinesis_power_level") * H.var_num(H.u(ctx), "telekinesis_weight_ratio")) * H.var_num(H.u(ctx), "telekinesis_intelligence")) + (H.var_num(H.u(ctx), "telekinesis_weight_ratio") / 2)) / (H.creature_weight(H.u(ctx)) / 1000000)))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_shove_spell_level", H.clamp_num(((H.var_num(H.u(ctx), "weight_ratio") - 1) * 2), 0, 30))
        if services.random.native_probability((H.var_num(H.u(ctx), "weight_ratio") * 1000), (1000)) then
            H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        end
        if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor(H.var_num(H.u(ctx), "telekinesis_shove_spell_level")), stun = 2, dam_mult = math.floor((1 + (H.var_num(H.u(ctx), "telekinesis_shove_spell_level") * 0.4))), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
        return true
    end
    return false
    end

    COND["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_HACKING_INTERFACE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface") >= 0)
    end

    eoc_check_gamebegin_afs_electrokin_recipe_hacking_interface = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_electrokinetic_hacking_interface")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_HACKING_INTERFACE"] = eoc_check_gamebegin_afs_electrokin_recipe_hacking_interface

    COND["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_PERSONAL_BATTERY"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") >= 0)
    end

    eoc_check_gamebegin_afs_electrokin_recipe_personal_battery = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_electrokinetic_personal_battery")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_PERSONAL_BATTERY"] = eoc_check_gamebegin_afs_electrokin_recipe_personal_battery

    COND["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_RECHARGE_VEHICLE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_recharge_vehicle") >= 0)
    end

    eoc_check_gamebegin_afs_electrokin_recipe_recharge_vehicle = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_recharge_vehicle") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_electrokinetic_recharge_vehicle")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_RECHARGE_VEHICLE"] = eoc_check_gamebegin_afs_electrokin_recipe_recharge_vehicle

    COND["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_SEE_ELECTRIC"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_see_electric") >= 0)
    end

    eoc_check_gamebegin_afs_electrokin_recipe_see_electric = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_see_electric") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_electrokinetic_see_electric")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_SEE_ELECTRIC"] = eoc_check_gamebegin_afs_electrokin_recipe_see_electric

    COND["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_SHOCK_TOUCH"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_shock_touch") >= 0)
    end

    eoc_check_gamebegin_afs_electrokin_recipe_shock_touch = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_shock_touch") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_electrokinetic_shock_touch")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_SHOCK_TOUCH"] = eoc_check_gamebegin_afs_electrokin_recipe_shock_touch

    COND["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_ZAP_ENEMIES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_zap_enemies") >= 0)
    end

    eoc_check_gamebegin_afs_electrokin_recipe_zap_enemies = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_electrokinetic_zap_enemies") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_electrokinetic_zap_enemies")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_ELECTROKIN_RECIPE_ZAP_ENEMIES"] = eoc_check_gamebegin_afs_electrokin_recipe_zap_enemies

    COND["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_CRAFT_BONUS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus") >= 0)
    end

    eoc_check_gamebegin_afs_precog_recipe_craft_bonus = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_precog_craft_bonus")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_CRAFT_BONUS"] = eoc_check_gamebegin_afs_precog_recipe_craft_bonus

    COND["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DAMAGE_FORESEE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_damage_foresee") >= 0)
    end

    eoc_check_gamebegin_afs_precog_recipe_damage_foresee = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_damage_foresee") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_precog_damage_foresee")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DAMAGE_FORESEE"] = eoc_check_gamebegin_afs_precog_recipe_damage_foresee

    COND["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DANGER_SENSE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_danger_sense") >= 0)
    end

    eoc_check_gamebegin_afs_precog_recipe_danger_sense = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_danger_sense") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_precog_danger_sense")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DANGER_SENSE"] = eoc_check_gamebegin_afs_precog_recipe_danger_sense

    COND["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DODGE_BONUS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_dodge_bonus") >= 0)
    end

    eoc_check_gamebegin_afs_precog_recipe_dodge_bonus = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_dodge_bonus") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_precog_dodge_bonus")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_DODGE_BONUS"] = eoc_check_gamebegin_afs_precog_recipe_dodge_bonus

    COND["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_MELEE_ENHANCE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_melee_enhance") >= 0)
    end

    eoc_check_gamebegin_afs_precog_recipe_melee_enhance = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_melee_enhance") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_precog_melee_enhance")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_MELEE_ENHANCE"] = eoc_check_gamebegin_afs_precog_recipe_melee_enhance

    COND["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_RANGED_ENHANCE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_ranged_enhance") >= 0)
    end

    eoc_check_gamebegin_afs_precog_recipe_ranged_enhance = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1) and (H.char_spell_level(H.u(ctx), "afs_precog_ranged_enhance") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_precog_ranged_enhance")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_PRECOG_RECIPE_RANGED_ENHANCE"] = eoc_check_gamebegin_afs_precog_recipe_ranged_enhance

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MINDHAMMER"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_hammer") >= 0)
    end

    eoc_check_gamebegin_afs_telekinetic_recipe_mindhammer = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_hammer") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telekinetic_hammer")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MINDHAMMER"] = eoc_check_gamebegin_afs_telekinetic_recipe_mindhammer

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOMENTUM"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_momentum") >= 0)
    end

    eoc_check_gamebegin_afs_telekinetic_recipe_momentum = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_momentum") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telekinetic_momentum")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOMENTUM"] = eoc_check_gamebegin_afs_telekinetic_recipe_momentum

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOVE_CREATURE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_move_creature") >= 0)
    end

    eoc_check_gamebegin_afs_telekinetic_recipe_move_creature = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_move_creature") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telekinetic_move_creatures")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOVE_CREATURE"] = eoc_check_gamebegin_afs_telekinetic_recipe_move_creature

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOVE_ITEM"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_move_item") >= 0)
    end

    eoc_check_gamebegin_afs_telekinetic_recipe_move_item = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_move_item") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telekinetic_move_items")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_MOVE_ITEM"] = eoc_check_gamebegin_afs_telekinetic_recipe_move_item

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_WAVE_OF_FORCE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_wave") >= 0)
    end

    eoc_check_gamebegin_afs_telekinetic_recipe_wave_of_force = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1) and (H.char_spell_level(H.u(ctx), "afs_telekinetic_wave") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telekinetic_wave")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEKINETIC_RECIPE_WAVE_OF_FORCE"] = eoc_check_gamebegin_afs_telekinetic_recipe_wave_of_force

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_BLAST"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_blast") >= 0)
    end

    eoc_check_gamebegin_afs_telepath_recipe_blast = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_blast") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telepathic_blast")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_BLAST"] = eoc_check_gamebegin_afs_telepath_recipe_blast

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_CONFUSION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_confusion") >= 0)
    end

    eoc_check_gamebegin_afs_telepath_recipe_confusion = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_confusion") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telepathic_confusion")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_CONFUSION"] = eoc_check_gamebegin_afs_telepath_recipe_confusion

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_MIND_SENSE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_mind_sense") >= 0)
    end

    eoc_check_gamebegin_afs_telepath_recipe_mind_sense = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_mind_sense") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telepathic_mind_sense")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_MIND_SENSE"] = eoc_check_gamebegin_afs_telepath_recipe_mind_sense

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_SHIELD"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_shield") >= 0)
    end

    eoc_check_gamebegin_afs_telepath_recipe_shield = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_shield") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telepathic_shield")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_SHIELD"] = eoc_check_gamebegin_afs_telepath_recipe_shield

    COND["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_SUGGESTION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_suggestion") >= 0)
    end

    eoc_check_gamebegin_afs_telepath_recipe_suggestion = function(ctx)
    if (H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1) and (H.char_spell_level(H.u(ctx), "afs_telepathic_suggestion") >= 0) then
        H.learn_recipe(H.u(ctx), "practice_afs_telepathic_suggestion")
        return true
    end
    return false
    end
    EOC["EOC_CHECK_GAMEBEGIN_AFS_TELEPATH_RECIPE_SUGGESTION"] = eoc_check_gamebegin_afs_telepath_recipe_suggestion

    COND["EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity")) or (H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface")) or (H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")) or (H.has_effect(H.u(ctx), "effect_afs_precog_premonition")) or (H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance")) or (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) or (H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance")) or (H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum")) or (H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds")) or (H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion")) or (H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor"))
    end

    EOC["EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity")) or (H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface")) or (H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")) or (H.has_effect(H.u(ctx), "effect_afs_precog_premonition")) or (H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance")) or (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) or (H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance")) or (H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum")) or (H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds")) or (H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion")) or (H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor")) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ESPER") == 1) and (("AFS_ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("AFS_PRECOG" == (H.var_str("context", nil, ctx, "school", ""))) or ("AFS_TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("AFS_TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))))
    end

    EOC["EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ESPER") == 1) and (("AFS_ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("AFS_PRECOG" == (H.var_str("context", nil, ctx, "school", ""))) or ("AFS_TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("AFS_TELEPATH" == (H.var_str("context", nil, ctx, "school", "")))) then
        return true
    end
    return false
    end

    COND["EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY_INT"] = function(ctx)
        return (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value == true)) and (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0)
    end

    eoc_afs_concentration_success_proficiency_int = function(ctx)
    if (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value == true)) and (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0) then
        H.add_proficiency_progress(H.u(ctx), "prof_concentration_intermediate", ((services.random.native_int(0, H.round_half_away(4)) / 48) * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)), "percent", false, "+=")
        return true
    else
        eoc_afs_concentration_success_proficiency_master(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY_INT"] = eoc_afs_concentration_success_proficiency_int

    eoc_afs_power_maintenance_minus_one = function(ctx)
    do local _a, _v = H.u(ctx), "vitamin_afs_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    eoc_afs_concentration_vs_limit_calculations(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_AFS_POWER_MAINTENANCE_MINUS_ONE"] = eoc_afs_power_maintenance_minus_one

    eoc_afs_power_maintenance_plus_one = function(ctx)
    do local _a, _v = H.u(ctx), "vitamin_afs_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    eoc_afs_concentration_vs_limit_calculations(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_AFS_POWER_MAINTENANCE_PLUS_ONE"] = eoc_afs_power_maintenance_plus_one

    COND["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_FINALIZATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")
    end

    EOC["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_FINALIZATION"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery") then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_VALUE_ADDED", "EOC_AFS_LECTROKIN_PERSONAL_BATTERY_INV_SCANNER_CHARGER" }, {  })
        return true
    end
    return false
    end

    COND["EOC_AFS_PSI_PRACTICE_FOCUS_MOD_3"] = function(ctx)
        return H.char_val_extra(H.u(ctx), "focus") >= 34
    end

    eoc_afs_psi_practice_focus_mod_3 = function(ctx)
    if H.char_val_extra(H.u(ctx), "focus") >= 34 then
        H.set_char_val_extra(H.u(ctx), "focus", 10, "-=")
        return true
    else
        eoc_afs_psi_practice_focus_mod_4(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_AFS_PSI_PRACTICE_FOCUS_MOD_3"] = eoc_afs_psi_practice_focus_mod_3

    EOC["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PULL"] == nil or E.cond["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PULL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Pull a set of items to you.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PULL" end end
        do local _en = (E.cond["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PUSH"] == nil or E.cond["EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PUSH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Push")), description = ctx:expand_text(services.translate("Push a set of items away from you.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_AFS_TELEKINETIC_FAR_HAND_SELECTOR_PUSH" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    EOC["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"] == nil or E.cond["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Push")), description = ctx:expand_text(services.translate("Shove a target away from you.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH" end end
        do local _en = (E.cond["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"] == nil or E.cond["EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Grab a target and pull them towards you.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_AFS_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    EOC["EOC_AFS_TELEKINETIC_FORCE_SHOVE_PULL_CHECKER"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", H.char_spell_level(H.npc(ctx), "afs_telekinetic_move_creature"))
    H.set_var("actor", H.u(ctx), ctx, "weight_ratio", ((((H.var_num(H.u(ctx), "telekinesis_power_level") * 25) * H.var_num(H.u(ctx), "telekinesis_intelligence")) + 10) / (H.creature_weight(H.u(ctx)) / 1000000)))
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_pull_spell_level", H.clamp_num(((H.var_num(H.u(ctx), "weight_ratio") - 1) * 2), 0, 30))
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if H.var_num(H.u(ctx), "telekinesis_pull_spell_level") < 1 then
        eoc_afs_telekinetic_push_down_checker(H.sub_ctx(ctx))
    else
        do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "afs_telekinetic_force_shove_toward", (cs and cs.kind == 'monster'), { target = H.get_tripoint_var("context", nil, ctx, "loc"), min_level = math.floor(H.var_num(H.u(ctx), "telekinesis_shove_spell_level")) }) end end
        services.messages.add(ctx:expand_text(services.translate("You pull your target towards you.")), "good")
        eoc_afs_telekinetic_push_down_checker(H.sub_ctx(ctx))
    end
    return true
    end

    EOC["EOC_AFS_TELEKINETIC_FORCE_SHOVE_PUSH_CHECKER"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", H.char_spell_level(H.npc(ctx), "afs_telekinetic_move_creature"))
    H.set_var("actor", H.u(ctx), ctx, "weight_ratio", ((((H.var_num(H.u(ctx), "telekinesis_power_level") * 25) * H.var_num(H.u(ctx), "telekinesis_intelligence")) + 10) / (H.creature_weight(H.u(ctx)) / 1000000)))
    H.set_var("actor", H.u(ctx), ctx, "afs_telekinesis_shove_spell_level", H.clamp_num(((H.var_num(H.u(ctx), "weight_ratio") - 1) * 2), 0, 30))
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if H.var_num(H.u(ctx), "afs_telekinesis_shove_spell_level") < 1 then
        eoc_afs_telekinetic_push_down_checker(H.sub_ctx(ctx))
    else
        if (H.char_snap(H.npc(ctx)) or {}).avatar == true then
            services.messages.add(ctx:expand_text(services.translate("You hurl your target.")), "good")
            eoc_afs_telekinetic_push_direction_picker(H.sub_ctx(ctx))
        else
            do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "afs_telekinetic_force_shove_away", (cs and cs.kind == 'monster'), { target = H.get_tripoint_var("context", nil, ctx, "loc"), min_level = math.floor(H.var_num(H.u(ctx), "telekinesis_shove_spell_level")) }) end end
            eoc_afs_telekinetic_push_down_checker(H.sub_ctx(ctx))
        end
    end
    return true
    end

    eoc_teach_afs_electrokinetic_contemplate_recipes = function(ctx)
    eoc_check_gamebegin_afs_electrokin_recipe_see_electric(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_electrokin_recipe_shock_touch(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_electrokin_recipe_zap_enemies(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_electrokin_recipe_hacking_interface(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_electrokin_recipe_personal_battery(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_electrokin_recipe_recharge_vehicle(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_TEACH_AFS_ELECTROKINETIC_CONTEMPLATE_RECIPES"] = eoc_teach_afs_electrokinetic_contemplate_recipes

    eoc_teach_afs_precog_contemplate_recipes = function(ctx)
    eoc_check_gamebegin_afs_precog_recipe_danger_sense(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_precog_recipe_damage_foresee(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_precog_recipe_ranged_enhance(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_precog_recipe_craft_bonus(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_precog_recipe_dodge_bonus(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_precog_recipe_melee_enhance(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_TEACH_AFS_PRECOG_CONTEMPLATE_RECIPES"] = eoc_teach_afs_precog_contemplate_recipes

    eoc_teach_afs_telekinetic_contemplate_recipes = function(ctx)
    eoc_check_gamebegin_afs_telekinetic_recipe_move_item(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telekinetic_recipe_move_creature(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telekinetic_recipe_momentum(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telekinetic_recipe_wave_of_force(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telekinetic_recipe_mindhammer(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_TEACH_AFS_TELEKINETIC_CONTEMPLATE_RECIPES"] = eoc_teach_afs_telekinetic_contemplate_recipes

    eoc_teach_afs_telepath_contemplate_recipes = function(ctx)
    eoc_check_gamebegin_afs_telepath_recipe_shield(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telepath_recipe_suggestion(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telepath_recipe_mind_sense(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telepath_recipe_confusion(H.sub_ctx(ctx))
    eoc_check_gamebegin_afs_telepath_recipe_blast(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_TEACH_AFS_TELEPATH_CONTEMPLATE_RECIPES"] = eoc_teach_afs_telepath_contemplate_recipes

    COND["EOC_AFS_ESPER_CHANNEL_COSTS_FOCUS"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_val_extra(H.u(ctx), "focus") >= 15)
    end

    EOC["EOC_AFS_ESPER_CHANNEL_COSTS_FOCUS"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_val_extra(H.u(ctx), "focus") >= 15) then
        H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        return true
    end
    return false
    end

    COND["EOC_AFS_ESPER_CONSEQUENCES_VALUE_INCREASER"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_AFS_ESPER_CONSEQUENCES_VALUE_INCREASER"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) then
        eoc_afs_esper_consequences_value_increaser_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_PSIONICS_ADVERSE_EVENTS"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_AFS_PSIONICS_ADVERSE_EVENTS"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", (ctx:get_number("difficulty") or 0))
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_AFS_PSIONICS_ADVERSE_EVENT_NOSEBLEED"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_AFS_PSIONICS_ADVERSE_EVENT_HEADACHE"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_AFS_PSIONICS_ADVERSE_EVENT_HEALTH_PENALTY"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end

    COND["EOC_AFS_PSI_MAKES_YOU_WEARY"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_AFS_PSI_MAKES_YOU_WEARY"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) then
        H.set_var("context", nil, ctx, "channeling_weariness", H._jm_psionics_weariness_calculations(ctx, (ctx:get_number("difficulty") or 0)))
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("channeling_weariness") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("channeling_weariness") or 0); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("channeling_weariness") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("channeling_weariness") or 0); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    end
    return false
    end

    COND["EOC_AFS_PSI_SKILL_INCREASE_ON_USE_INITIALIZE"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_AFS_PSI_SKILL_INCREASE_ON_USE_INITIALIZE"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", (ctx:get_number("difficulty") or 0))
        eoc_afs_psi_skill_increase_on_use_finalize(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_REPEATED_CHANNELING_VALUE_INCREASER"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_AFS_REPEATED_CHANNELING_VALUE_INCREASER"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_ESPER_TRAIT_AND_SCHOOL_LIST", ctx) then
        eoc_afs_repeated_channeling_value_increaser_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY"] = function(ctx)
        return (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value == true)) and (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0)
    end

    eoc_afs_concentration_success_proficiency = function(ctx)
    if (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value == true)) and (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") > 0) then
        H.add_proficiency_progress(H.u(ctx), "prof_concentration_basic", ((services.random.native_int(0, H.round_half_away(4)) / 24) * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)), "percent", false, "+=")
        return true
    else
        eoc_afs_concentration_success_proficiency_int(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_AFS_CONCENTRATION_SUCCESS_PROFICIENCY"] = eoc_afs_concentration_success_proficiency

    COND["EOC_AFS_ELECTROKIN_REMOVE_HACKING_INTERFACE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface")
    end

    eoc_afs_electrokin_remove_hacking_interface = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface") then
        do local g = H.safe_id('item', "electrokinetic_electrohack_1"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_2"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_3"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_4"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_5"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local _eg = H.safe_id('effect', "effect_afs_electrokin_hacking_interface"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_AFS_ELECTROKIN_REMOVE_HACKING_INTERFACE"] = eoc_afs_electrokin_remove_hacking_interface

    COND["EOC_AFS_ELECTROKIN_REMOVE_PERSONAL_BATTERY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")
    end

    eoc_afs_electrokin_remove_personal_battery = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery") then
        do local _eg = H.safe_id('effect', "effect_afs_electrokin_personal_battery"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_AFS_ELECTROKIN_REMOVE_PERSONAL_BATTERY"] = eoc_afs_electrokin_remove_personal_battery

    COND["EOC_AFS_ELECTROKIN_REMOVE_SEE_ELECTRICITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity")
    end

    eoc_afs_electrokin_remove_see_electricity = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_electrokin_see_electricity"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_ELECTROKIN_REMOVE_SEE_ELECTRICITY"] = eoc_afs_electrokin_remove_see_electricity

    COND["EOC_AFS_PRECOG_REMOVE_CRAFT_BONUS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")
    end

    eoc_afs_precog_remove_craft_bonus = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_precog_craft_bonus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_afs_precog_craft_bonus_blindness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.lose_trait(H.u(ctx), "AFS_PRECOG_CRAFT_BONUS_01")
        H.lose_trait(H.u(ctx), "AFS_PRECOG_CRAFT_BONUS_02")
        H.lose_trait(H.u(ctx), "AFS_PRECOG_CRAFT_BONUS_03")
        H.lose_trait(H.u(ctx), "AFS_PRECOG_CRAFT_BONUS_04")
        H.lose_trait(H.u(ctx), "AFS_PRECOG_CRAFT_BONUS_05")
        H.lose_trait(H.u(ctx), "AFS_PRECOG_CRAFT_BONUS_06")
        return true
    end
    return false
    end
    EOC["EOC_AFS_PRECOG_REMOVE_CRAFT_BONUS"] = eoc_afs_precog_remove_craft_bonus

    COND["EOC_AFS_PRECOG_REMOVE_DANGER_SENSE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_danger_sense")
    end

    eoc_afs_precog_remove_danger_sense = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_danger_sense") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_precog_danger_sense"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_PRECOG_REMOVE_DANGER_SENSE"] = eoc_afs_precog_remove_danger_sense

    COND["EOC_AFS_PRECOG_REMOVE_DODGE_BONUS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_dodge_bonus")
    end

    eoc_afs_precog_remove_dodge_bonus = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_dodge_bonus") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_precog_dodge_bonus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_PRECOG_REMOVE_DODGE_BONUS"] = eoc_afs_precog_remove_dodge_bonus

    COND["EOC_AFS_PRECOG_REMOVE_MELEE_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance")
    end

    eoc_afs_precog_remove_melee_enhance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_precog_melee_enhance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_PRECOG_REMOVE_MELEE_ENHANCE"] = eoc_afs_precog_remove_melee_enhance

    COND["EOC_AFS_PRECOG_REMOVE_RANGED_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance")
    end

    eoc_afs_precog_remove_ranged_enhance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_precog_ranged_enhance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_PRECOG_REMOVE_RANGED_ENHANCE"] = eoc_afs_precog_remove_ranged_enhance

    COND["EOC_AFS_TELEKIN_REMOVE_MOMENTUM"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum")
    end

    eoc_afs_telekin_remove_momentum = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_telekinetic_momentum"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_TELEKIN_REMOVE_MOMENTUM"] = eoc_afs_telekin_remove_momentum

    COND["EOC_AFS_TELEPATH_REMOVE_SENSE_MINDS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds")
    end

    eoc_afs_telepath_remove_sense_minds = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_telepath_sense_minds"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_TELEPATH_REMOVE_SENSE_MINDS"] = eoc_afs_telepath_remove_sense_minds

    COND["EOC_AFS_TELEPATH_REMOVE_TELEPATHIC_SHIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor")
    end

    eoc_afs_telepath_remove_telepathic_shield = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_telepathic_psi_armor"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_TELEPATH_REMOVE_TELEPATHIC_SHIELD"] = eoc_afs_telepath_remove_telepathic_shield

    COND["EOC_AFS_TELEPATH_REMOVE_TELEPATHIC_SUGGESTION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion")
    end

    eoc_afs_telepath_remove_telepathic_suggestion = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion") then
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_afs_telepathic_suggestion"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_AFS_TELEPATH_REMOVE_TELEPATHIC_SUGGESTION"] = eoc_afs_telepath_remove_telepathic_suggestion

    COND["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")
    end

    EOC["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery") then
        do local _t = math.max(1, H.rand_int(math.max((60 - ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 2.5) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))), 5), math.max((240 - ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 5) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))), 10))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER", nil) end end
        H.set_var("actor", H.u(ctx), ctx, "afs_electrokin_personal_battery_count", 0)
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_COUNTER" }, {  })
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_FINALIZATION", nil) end end
        return true
    end
    return false
    end

    COND["EOC_AFS_PSI_PRACTICE_FOCUS_MOD_2"] = function(ctx)
        return H.char_val_extra(H.u(ctx), "focus") >= 50
    end

    eoc_afs_psi_practice_focus_mod_2 = function(ctx)
    if H.char_val_extra(H.u(ctx), "focus") >= 50 then
        H.set_char_val_extra(H.u(ctx), "focus", 25, "-=")
        return true
    else
        eoc_afs_psi_practice_focus_mod_3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_AFS_PSI_PRACTICE_FOCUS_MOD_2"] = eoc_afs_psi_practice_focus_mod_2

    COND["EOC_AFS_ELECTROKINETIC_RECIPE_TEACHER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1
    end

    EOC["EOC_AFS_ELECTROKINETIC_RECIPE_TEACHER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "AFS_ELECTROKINETIC") == 1 then
        eoc_teach_afs_electrokinetic_contemplate_recipes(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_PRECOG_RECIPE_TEACHER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1
    end

    EOC["EOC_AFS_PRECOG_RECIPE_TEACHER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "AFS_PRECOG") == 1 then
        eoc_teach_afs_precog_contemplate_recipes(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_TELEKINETIC_RECIPE_TEACHER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1
    end

    EOC["EOC_AFS_TELEKINETIC_RECIPE_TEACHER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "AFS_TELEKINETIC") == 1 then
        eoc_teach_afs_telekinetic_contemplate_recipes(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_TELEPATH_RECIPE_TEACHER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1
    end

    EOC["EOC_AFS_TELEPATH_RECIPE_TEACHER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "AFS_TELEPATH") == 1 then
        eoc_teach_afs_telepath_contemplate_recipes(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    eoc_afs_end_psi_powers_maintained = function(ctx)
    eoc_afs_electrokin_remove_see_electricity(H.sub_ctx(ctx))
    eoc_afs_electrokin_remove_hacking_interface(H.sub_ctx(ctx))
    eoc_afs_electrokin_remove_personal_battery(H.sub_ctx(ctx))
    eoc_afs_precog_remove_danger_sense(H.sub_ctx(ctx))
    eoc_afs_precog_remove_ranged_enhance(H.sub_ctx(ctx))
    eoc_afs_precog_remove_craft_bonus(H.sub_ctx(ctx))
    eoc_afs_precog_remove_melee_enhance(H.sub_ctx(ctx))
    eoc_afs_telekin_remove_momentum(H.sub_ctx(ctx))
    eoc_afs_telepath_remove_telepathic_shield(H.sub_ctx(ctx))
    eoc_afs_telepath_remove_sense_minds(H.sub_ctx(ctx))
    eoc_afs_telepath_remove_telepathic_suggestion(H.sub_ctx(ctx))
    do local _a, _v = H.u(ctx), "vitamin_afs_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end
    EOC["EOC_AFS_END_PSI_POWERS_MAINTAINED"] = eoc_afs_end_psi_powers_maintained

    COND["EOC_AFS_PSI_PRACTICE_FOCUS_MOD"] = function(ctx)
        return H.char_val_extra(H.u(ctx), "focus") >= 75
    end

    EOC["EOC_AFS_PSI_PRACTICE_FOCUS_MOD"] = function(ctx)
    if H.char_val_extra(H.u(ctx), "focus") >= 75 then
        H.set_char_val_extra(H.u(ctx), "focus", 50, "-=")
        return true
    else
        eoc_afs_psi_practice_focus_mod_2(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_AFS_ESPER_BROKEN_LIMB_ENDS_POWERS"] = function(ctx)
    eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_AFS_ESPER_DAZED_ENDS_POWERS_2"] = function(ctx)
        return (services.random.native_int(1, 12) + ((((((((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) / 2) + H.char_skill(H.u(ctx), "metaphysics")) + (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value) == true) and 1 or 0)) + ((((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value) == true) and 1 or 0) * 2)) + ((((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value) == true) and 1 or 0) * 3))) > (20)
    end

    eoc_afs_esper_dazed_ends_powers_2 = function(ctx)
    if (services.random.native_int(1, 12) + ((((((((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) / 2) + H.char_skill(H.u(ctx), "metaphysics")) + (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value) == true) and 1 or 0)) + ((((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value) == true) and 1 or 0) * 2)) + ((((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value) == true) and 1 or 0) * 3))) > (20) then
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your head is swimming.  You can no longer maintain your powers!")), "bad")
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_AFS_ESPER_DAZED_ENDS_POWERS_2"] = eoc_afs_esper_dazed_ends_powers_2

    COND["EOC_AFS_ESPER_OLD_EFFECTS_REMOVAL"] = function(ctx)
        return H.creature_has_effect(H.u(ctx), "effect_telepath_sense_minds") or H.creature_has_effect(H.u(ctx), "effect_telepathic_suggestion") or H.creature_has_effect(H.u(ctx), "effect_telepathic_psi_armor")
    end

    EOC["EOC_AFS_ESPER_OLD_EFFECTS_REMOVAL"] = function(ctx)
    if H.creature_has_effect(H.u(ctx), "effect_telepath_sense_minds") or H.creature_has_effect(H.u(ctx), "effect_telepathic_suggestion") or H.creature_has_effect(H.u(ctx), "effect_telepathic_psi_armor") then
        do local _eg = H.safe_id('effect', "effect_telepath_sense_minds"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_telepathic_suggestion"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_telepathic_psi_armor"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_ESPER_SLEEP_ENDS_POWERS"] = function(ctx)
        return ("sleep" == (H.var_str("context", nil, ctx, "effect", ""))) or ("lying_down" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_AFS_ESPER_SLEEP_ENDS_POWERS"] = function(ctx)
    if ("sleep" == (H.var_str("context", nil, ctx, "effect", ""))) or ("lying_down" == (H.var_str("context", nil, ctx, "effect", ""))) then
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_ESPER_STUNNED_ENDS_POWERS"] = function(ctx)
        return (("stunned" == (H.var_str("context", nil, ctx, "effect", ""))) or ("psi_stunned" == (H.var_str("context", nil, ctx, "effect", "")))) and H.test_eoc("EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", ctx)
    end

    EOC["EOC_AFS_ESPER_STUNNED_ENDS_POWERS"] = function(ctx)
    if (("stunned" == (H.var_str("context", nil, ctx, "effect", ""))) or ("psi_stunned" == (H.var_str("context", nil, ctx, "effect", "")))) and H.test_eoc("EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", ctx) then
        services.messages.add(ctx:expand_text(services.translate("As your head rings and your mind reels, you lose control of your powers!")), "bad")
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_ESPER_WEARINESS_ENDS_POWERS"] = function(ctx)
        return (("weary_7" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_8" == (H.var_str("context", nil, ctx, "effect", "")))) and H.test_eoc("EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", ctx) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value == true))
    end

    EOC["EOC_AFS_ESPER_WEARINESS_ENDS_POWERS"] = function(ctx)
    if (("weary_7" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_8" == (H.var_str("context", nil, ctx, "effect", "")))) and H.test_eoc("EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", ctx) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value == true)) then
        services.messages.add(ctx:expand_text(services.translate("You are almost too tired to think, and can't concentrate on maintaining your powers")), "bad")
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_ESPER_WINDED_ENDS_POWERS"] = function(ctx)
        return ("winded" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_AFS_ESPER_WINDED_ENDS_POWERS"] = function(ctx)
    if "winded" == (H.var_str("context", nil, ctx, "effect", "")) then
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_POWER_MAINTENANCE_CONCENTRATION_CHECK"] = function(ctx)
        return ((H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") >= H._jm_concentration_calculations(ctx)) and services.random.native_probability((((H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") / math.max(H._jm_concentration_calculations(ctx), 1)) * 5) + (H.clamp_num(H._jm_concentration_calculations(ctx), (-20), 0) * (-10))), (100))) == true
    end

    eoc_afs_power_maintenance_concentration_check = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") >= H._jm_concentration_calculations(ctx)) and services.random.native_probability((((H.char_vitamin(H.u(ctx), "vitamin_afs_maintained_powers") / math.max(H._jm_concentration_calculations(ctx), 1)) * 5) + (H.clamp_num(H._jm_concentration_calculations(ctx), (-20), 0) * (-10))), (100)) then
        services.messages.add(ctx:expand_text(services.translate("Your concentration breaks!")), "bad")
        eoc_afs_end_psi_powers_maintained(H.sub_ctx(ctx))
        local _a2 = H.u(ctx)
        local _sg3 = H.safe_id("skill", "metaphysics")
        if _a2 and _sg3 then services.skills.set(_a2, _sg3, { exercise_raw = math.floor((H.char_skill_exp(_a2, "metaphysics", true)) + ((35 * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        return true
    else
        eoc_afs_concentration_success_proficiency(H.sub_ctx(ctx))
        eoc_afs_psi_skill_increase_on_use_finalize(H.sub_ctx(ctx))
        eoc_afs_concentration_costs_focus(H.sub_ctx(ctx))
        eoc_afs_psi_maintenance_makes_you_weary(H.sub_ctx(ctx))
        eoc_afs_concentration_vs_limit_calculations(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_AFS_POWER_MAINTENANCE_CONCENTRATION_CHECK"] = eoc_afs_power_maintenance_concentration_check

    COND["EOC_AFS_ESPER_DAZED_ENDS_POWERS"] = function(ctx)
        return (("dazed" == (H.var_str("context", nil, ctx, "effect", ""))) or ("downed" == (H.var_str("context", nil, ctx, "effect", "")))) and H.test_eoc("EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", ctx)
    end

    EOC["EOC_AFS_ESPER_DAZED_ENDS_POWERS"] = function(ctx)
    if (("dazed" == (H.var_str("context", nil, ctx, "effect", ""))) or ("downed" == (H.var_str("context", nil, ctx, "effect", "")))) and H.test_eoc("EOC_CONDITION_ESPER_MAINTAINED_POWERS_LIST", ctx) then
        eoc_afs_esper_dazed_ends_powers_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_AFS_ELECTROKIN_HACKING_INTERFACE_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface")
    end

    EOC["EOC_AFS_ELECTROKIN_HACKING_INTERFACE_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_electrokinetic_hacking_interface", false))
        do local _a, _sp = H.u(ctx), "afs_electrokinetic_hacking_interface"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface") * 45) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface") * 90) + 1800) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_HACKING_INTERFACE_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")
    end

    EOC["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_electrokinetic_personal_battery", false))
        do local _a, _sp = H.u(ctx), "afs_electrokinetic_personal_battery"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(math.min((((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 45) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))), 14400), math.min((((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 90) + 1800) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))), 14400))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity")
    end

    EOC["EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_electrokinetic_see_electric", false))
        do local _a, _sp = H.u(ctx), "afs_electrokinetic_see_electric"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_electrokinetic_see_electric") * 150) + 900) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_see_electric") * 300) + 1800) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_PRECOG_CRAFT_BONUS_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")
    end

    EOC["EOC_AFS_PRECOG_CRAFT_BONUS_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_precog_craft_bonus", false))
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _a, _sp = H.u(ctx), "afs_precog_craft_bonus"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus") * 250) + 1215) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus") * 600) + 2700) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_CRAFT_BONUS_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_PRECOG_DANGER_SENSE_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_danger_sense")
    end

    EOC["EOC_AFS_PRECOG_DANGER_SENSE_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_danger_sense") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_precog_danger_sense", false))
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _a, _sp = H.u(ctx), "afs_precog_danger_sense"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_danger_sense") * 303) + 1174) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_danger_sense") * 1002) + 2232) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_DANGER_SENSE_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_PRECOG_DODGE_BONUS_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_dodge_bonus")
    end

    EOC["EOC_AFS_PRECOG_DODGE_BONUS_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_dodge_bonus") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_precog_dodge_bonus", false))
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _a, _sp = H.u(ctx), "afs_precog_dodge_bonus"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_dodge_bonus") * 9) + 120) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_dodge_bonus") * 17) + 450) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_DODGE_BONUS_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_PRECOG_MELEE_ENHANCE_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance")
    end

    EOC["EOC_AFS_PRECOG_MELEE_ENHANCE_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_precog_melee_enhance", false))
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _a, _sp = H.u(ctx), "afs_precog_melee_enhance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_melee_enhance") * 9) + 240) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_melee_enhance") * 28) + 690) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_MELEE_ENHANCE_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_PRECOG_RANGED_ENHANCE_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance")
    end

    EOC["EOC_AFS_PRECOG_RANGED_ENHANCE_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_precog_ranged_enhance", false))
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _a, _sp = H.u(ctx), "afs_precog_ranged_enhance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_ranged_enhance") * 8) + 210) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_ranged_enhance") * 25) + 640) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_RANGED_ENHANCE_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_TELEKIN_MOMENTUM_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum")
    end

    EOC["EOC_AFS_TELEKIN_MOMENTUM_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_telekinetic_momentum", false))
        do local _a, _sp = H.u(ctx), "afs_telekinetic_momentum"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telekinetic_momentum") * 10) + 90) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telekinetic_momentum") * 20) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEKIN_MOMENTUM_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_TELEPATH_SENSE_MINDS_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds")
    end

    EOC["EOC_AFS_TELEPATH_SENSE_MINDS_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_telepathic_mind_sense", false))
        do local _a, _sp = H.u(ctx), "afs_telepathic_mind_sense"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telepathic_mind_sense") * 26) + 90) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telepathic_mind_sense") * 131) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEPATH_SENSE_MINDS_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_TELEPATH_SHIELD_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor")
    end

    EOC["EOC_AFS_TELEPATH_SHIELD_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_telepathic_shield", false))
        do local _a, _sp = H.u(ctx), "afs_telepathic_shield"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telepathic_shield") * 15) + 180) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telepathic_shield") * 36) + 720) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEPATH_SHIELD_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_TELEPATH_SUGGESTION_MAINTENANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion")
    end

    EOC["EOC_AFS_TELEPATH_SUGGESTION_MAINTENANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "afs_telepathic_suggestion", false))
        do local _a, _sp = H.u(ctx), "afs_telepathic_suggestion"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula_maintenance(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        eoc_afs_power_maintenance_concentration_check(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telepathic_suggestion") * 381) + 981) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telepathic_suggestion") * 899) + 2520) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEPATH_SUGGESTION_MAINTENANCE", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_AFS_ELECTROKIN_HACKING_INTERFACE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface"))
    end

    EOC["EOC_AFS_ELECTROKIN_HACKING_INTERFACE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface")) then
        services.messages.add(ctx:expand_text(services.translate("You now have the ability to hack into nearby electronics.")), "good")
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        eoc_afs_electrokin_hacking_interface_switcher(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_electrokin_hacking_interface", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface") * 45) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_hacking_interface") * 90) + 1800) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_HACKING_INTERFACE_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_electrokin_remove_hacking_interface(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery"))
    end

    EOC["EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_electrokin_personal_battery")) then
        services.messages.add(ctx:expand_text(services.translate("The hair on your body stands up on end.")), "good")
        eoc_afs_power_maintenance_minus_one(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(math.max((60 - ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 2.5) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))), 5), math.max((240 - ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 5) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))), 10))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER", nil) end end
        H.eoc_add_effect(H.u(ctx), "effect_afs_electrokin_personal_battery", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(math.min((((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 45) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))), 14400), math.min((((H.char_spell_level(H.u(ctx), "afs_electrokinetic_personal_battery") * 90) + 1800) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))), 14400))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_electrokin_remove_personal_battery(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity"))
    end

    EOC["EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_electrokin_see_electricity")) then
        services.messages.add(ctx:expand_text(services.translate("You open your senses to the flow of current.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_electrokin_see_electricity", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_electrokinetic_see_electric") * 150) + 900) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_electrokinetic_see_electric") * 300) + 1800) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_electrokin_remove_see_electricity(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_PRECOG_CRAFT_BONUS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus"))
    end

    EOC["EOC_AFS_PRECOG_CRAFT_BONUS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_precog_craft_bonus")) then
        services.messages.add(ctx:expand_text(services.translate("You can see how it all fits together, and how it *should* fit together.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        eoc_afs_precog_craft_bonus_switcher(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_precog_craft_bonus", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus") * 250) + 1215) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_craft_bonus") * 600) + 2700) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_CRAFT_BONUS_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_precog_remove_craft_bonus(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_PRECOG_DANGER_SENSE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_precog_danger_sense"))
    end

    EOC["EOC_AFS_PRECOG_DANGER_SENSE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_precog_danger_sense")) then
        services.messages.add(ctx:expand_text(services.translate("You become preternaturally aware of possible dangers.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_precog_danger_sense", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_danger_sense") * 303) + 1174) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_danger_sense") * 1002) + 2232) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_DANGER_SENSE_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_precog_remove_danger_sense(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_PRECOG_DODGE_BONUS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_precog_dodge_bonus"))
    end

    EOC["EOC_AFS_PRECOG_DODGE_BONUS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_precog_dodge_bonus")) then
        services.messages.add(ctx:expand_text(services.translate("You can see a premonition of your enemies' attacks like a ghostly image.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        eoc_afs_precog_remove_melee_enhance(H.sub_ctx(ctx))
        eoc_afs_precog_remove_ranged_enhance(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_precog_dodge_bonus", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_dodge_bonus") * 9) + 120) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_dodge_bonus") * 17) + 450) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_DODGE_BONUS_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_precog_remove_dodge_bonus(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_PRECOG_MELEE_ENHANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance"))
    end

    EOC["EOC_AFS_PRECOG_MELEE_ENHANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_precog_melee_enhance")) then
        services.messages.add(ctx:expand_text(services.translate("Distances seem to narrow and your enemies' movements seem to slow as their vulnerabilities are laid bare.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        eoc_afs_precog_remove_ranged_enhance(H.sub_ctx(ctx))
        eoc_afs_precog_remove_dodge_bonus(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_precog_melee_enhance", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_melee_enhance") * 9) + 240) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_melee_enhance") * 28) + 690) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_MELEE_ENHANCE_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_precog_remove_melee_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_PRECOG_RANGED_ENHANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance"))
    end

    EOC["EOC_AFS_PRECOG_RANGED_ENHANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_precog_ranged_enhance")) then
        services.messages.add(ctx:expand_text(services.translate("Your enemies seem highlighted against the terrain as you tighten your grip on your weapon.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        eoc_afs_precog_remove_melee_enhance(H.sub_ctx(ctx))
        eoc_afs_precog_remove_dodge_bonus(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_precog_ranged_enhance", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_precog_ranged_enhance") * 8) + 210) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_precog_ranged_enhance") * 25) + 640) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_PRECOG_RANGED_ENHANCE_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_precog_remove_ranged_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_TELEKIN_MOMENTUM_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum"))
    end

    EOC["EOC_AFS_TELEKIN_MOMENTUM_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_telekinetic_momentum")) then
        services.messages.add(ctx:expand_text(services.translate("The air around you feels more yielding.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_telekinetic_momentum", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telekinetic_momentum") * 10) + 90) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telekinetic_momentum") * 20) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEKIN_MOMENTUM_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_telekin_remove_momentum(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_TELEPATH_SENSE_MINDS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds"))
    end

    EOC["EOC_AFS_TELEPATH_SENSE_MINDS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_telepath_sense_minds")) then
        services.messages.add(ctx:expand_text(services.translate("You reach out with your powers, looking for nearby minds.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_telepath_sense_minds", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telepathic_mind_sense") * 26) + 90) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telepathic_mind_sense") * 131) + 600) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEPATH_SENSE_MINDS_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_telepath_remove_sense_minds(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_TELEPATH_SHIELD_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor"))
    end

    EOC["EOC_AFS_TELEPATH_SHIELD_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_telepathic_psi_armor")) then
        services.messages.add(ctx:expand_text(services.translate("You begin shielding your thoughts.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_telepathic_psi_armor", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telepathic_shield") * 15) + 180) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telepathic_shield") * 36) + 720) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEPATH_SHIELD_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_telepath_remove_telepathic_shield(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_AFS_TELEPATH_SUGGESTION_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion"))
    end

    EOC["EOC_AFS_TELEPATH_SUGGESTION_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_afs_telepathic_suggestion")) then
        services.messages.add(ctx:expand_text(services.translate("You prepare to subtly influence others' thoughts.")), "good")
        eoc_afs_power_maintenance_plus_one(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_afs_telepathic_suggestion", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "afs_telepathic_suggestion") * 381) + 981) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)), ((H.char_spell_level(H.u(ctx), "afs_telepathic_suggestion") * 899) + 2520) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_TELEPATH_SUGGESTION_MAINTENANCE", nil) end end
        return true
    else
        eoc_afs_telepath_remove_telepathic_suggestion(H.sub_ctx(ctx))
        return false
    end
    end

end
