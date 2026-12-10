-- Domain EOC handlers: MindOverMatter / eoc_electrokinesis
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_electrokin_hacking_interface_switcher
    local eoc_electrokin_lightning_aura_effects
    local eoc_electrokin_personal_battery_effect_ammend_item_count
    local eoc_electrokin_personal_battery_effect_get_item_count
    local eoc_electrokin_remove_hacking_interface_remove_item
    local eoc_electrokin_remove_lightning_aura
    local eoc_electrokin_remove_melee_attacks
    local eoc_electrokin_remove_personal_battery
    local eoc_electrokin_remove_reduce_pain
    local eoc_electrokin_remove_see_electricity
    local eoc_electrokin_remove_speed_boost
    local eoc_electrokin_remove_zap_enemies
    local eoc_electrokin_use_robot_interface
    local eoc_electro_overload_zap
    local eoc_nether_effect_electrokinetic_power_drain
    local eoc_powers_in_nether_check_electrokinesis_2
    local eoc_electrokin_remove_hacking_interface
    local eoc_electrokin_speed_boost_initiate
    local eoc_electrokin_personal_battery_effect
    local eoc_electrokin_personal_battery_effect_begin
    local eoc_electrokin_personal_battery_effect_power_items
    local eoc_electrokin_personal_battery_initiate_real

    COND["EOC_ELECTROKIN_HACKING_INTERFACE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface")
    end

    EOC["EOC_ELECTROKIN_HACKING_INTERFACE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface") then
        if H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "electrokinetic_hacking_interface", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "electrokinetic_hacking_interface_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") >= 1 then
            do local _a, _sp = H.u(ctx), "electrokinetic_hacking_interface"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "electrokinetic_hacking_interface_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") + H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface_knack")) * 45) + 600) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") + H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface_knack")) * 90) + 1800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_HACKING_INTERFACE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_electrokin_hacking_interface_switcher = function(ctx)
    do
        local switch_val = ((H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") + H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface_knack")) * H._jm_psionic_power_modifiers(ctx))
        if switch_val == 0 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_1", 1, false, true, nil)
        elseif switch_val == 4 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_2", 1, false, true, nil)
        elseif switch_val == 8 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_3", 1, false, true, nil)
        elseif switch_val == 12 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_4", 1, false, true, nil)
        elseif switch_val == 16 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_5", 1, false, true, nil)
        elseif switch_val == 20 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_6", 1, false, true, nil)
        elseif switch_val == 24 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_7", 1, false, true, nil)
        elseif switch_val == 28 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_8", 1, false, true, nil)
        elseif switch_val == 32 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_9", 1, false, true, nil)
        elseif switch_val == 36 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_10", 1, false, true, nil)
        elseif switch_val == 40 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_11", 1, false, true, nil)
        elseif switch_val == 44 then
            H.eoc_spawn_item(H.u(ctx), "electrokinetic_electrohack_12", 1, false, true, nil)
        end
    end
    return true
    end
    EOC["EOC_ELECTROKIN_HACKING_INTERFACE_SWITCHER"] = eoc_electrokin_hacking_interface_switcher

    COND["EOC_ELECTROKIN_LIGHTNING_AURA_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura")
    end

    EOC["EOC_ELECTROKIN_LIGHTNING_AURA_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 8)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "electrokinetic_lightning_aura"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_lightning_aura") * 15) + 60) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_lightning_aura") * 25) + 250) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_LIGHTNING_AURA_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_ELECTROKIN_LIGHTNING_AURA_EFFECTS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura")
    end

    eoc_electrokin_lightning_aura_effects = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura") then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "lightning_aura_nearby_target", nil, nil, { kind = "monster", id = H.safe_id("monster", "") }, { target_min_radius = 0, target_max_radius = math.floor(math.min((((H.char_spell_level(H.u(ctx), "electrokinetic_lightning_aura") * 0.33) + 2) * H._jm_psionic_power_modifiers(ctx)), 10)) }, nil, false, true, {  }, {  })
        H.eoc_cast_spell(H.u(ctx), "electrokinetic_lightning_aura_attack_placeholder", false, { target = H.get_tripoint_var("global", nil, ctx, "lightning_aura_nearby_target") })
        H.eoc_cast_spell(H.u(ctx), "electrokinetic_lightning_aura_spark", false, nil)
        do local _t = math.max(1, 5); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_LIGHTNING_AURA_EFFECTS", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_LIGHTNING_AURA_EFFECTS"] = eoc_electrokin_lightning_aura_effects

    COND["EOC_ELECTROKIN_MELEE_ATTACKS_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_melee_attacks")
    end

    EOC["EOC_ELECTROKIN_MELEE_ATTACKS_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_melee_attacks") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 3)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "electrokinetic_melee_attacks"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_melee_attacks") * 55) + 240) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_melee_attacks") * 90) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_MELEE_ATTACKS_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_ELECTROKIN_MONSTER_PARALYSIS"] = function(ctx)
    H.set_var("context", nil, ctx, "duration", services.random.native_float(1.5, 4))
    if not (H.creature_has_effect(H.u(ctx), "effect_electrokinetic_speed_boost") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration")) then
        H.eoc_add_effect(H.u(ctx), "downed", (ctx:get_number("duration") or 0), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psi_dazed", (ctx:get_number("duration") or 0), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_paralysis", (ctx:get_number("duration") or 0), nil, nil, nil)
    else
        services.messages.add(ctx:expand_text(services.translate("Your control over your own nerve impulses prevent the attack from taking hold.")), "good")
    end
    return true
    end

    COND["EOC_ELECTROKIN_PAIN_IMMUNE_OFF"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokinetic_pain_immune")
    end

    EOC["EOC_ELECTROKIN_PAIN_IMMUNE_OFF"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokinetic_pain_immune") then
        do local _eg = H.safe_id('effect', "effect_electrokinetic_pain_immune"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        local _a35 = H.u(ctx)
        if _a35 then services.characters.adjust(_a35, { pain = math.floor((H.var_num(H.u(ctx), "electrokin_pain_value") * 1.1)) }) end
        return true
    end
    return false
    end

    COND["EOC_ELECTROKIN_PARALYSIS"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_ELECTROKIN_PARALYSIS"] = function(ctx)
    if ctx:has_speaker() then
        if not (H.creature_has_effect(H.u(ctx), "effect_electrokinetic_speed_boost") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration")) then
            H.set_var("actor", H.u(ctx), ctx, "paralysis_electrokin_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
            H.set_var("actor", H.u(ctx), ctx, "paralysis_electrokin_power_level", H.char_spell_level(H.npc(ctx), "electrokinetic_paralysis"))
            H.set_var("actor", H.u(ctx), ctx, "nether_attunement_paralysis_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
            H.set_var("context", nil, ctx, "minimum_duration", math.min(((((H.var_num(H.u(ctx), "paralysis_electrokin_power_level") * 0.2) + 1) * H.var_num(H.u(ctx), "paralysis_electrokin_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_paralysis_scaling")), 5))
            H.set_var("context", nil, ctx, "maximum_duration", math.min(((((H.var_num(H.u(ctx), "paralysis_electrokin_power_level") * 0.35) + 3) * H.var_num(H.u(ctx), "paralysis_electrokin_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_paralysis_scaling")), 5))
            H.set_var("context", nil, ctx, "duration", services.random.native_float((ctx:get_number("minimum_duration") or 0), (ctx:get_number("maximum_duration") or 0)))
            H.eoc_add_effect(H.u(ctx), "downed", (ctx:get_number("duration") or 0), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "psi_dazed", (ctx:get_number("duration") or 0), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_electrokin_paralysis", (ctx:get_number("duration") or 0), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You overload the target's neurons!")), "good")
        else
            services.messages.add(ctx:expand_text(services.translate("You attempt to overload the target's neurons but nothing happens!")), "bad")
        end
        return true
    end
    return false
    end

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_personal_battery")
    end

    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_personal_battery") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 3)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "electrokinetic_personal_battery"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(math.min((((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") * 45) + 600) * H._jm_psionic_power_modifiers(ctx)), 14400), math.min((((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") * 90) + 1800) * H._jm_psionic_power_modifiers(ctx)), 14400))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_PERSONAL_BATTERY_DRAIN", nil) end end
        return true
    end
    return false
    end

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_AMMEND_ITEM_COUNT"] = function(ctx)
        return (H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1) and (H.var_num(H.u(ctx), "electrokin_personal_battery_item_count") >= 1) and ((H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") / H.var_num(H.u(ctx), "electrokin_personal_battery_item_count")) < 1)
    end

    eoc_electrokin_personal_battery_effect_ammend_item_count = function(ctx)
    if (H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1) and (H.var_num(H.u(ctx), "electrokin_personal_battery_item_count") >= 1) and ((H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") / H.var_num(H.u(ctx), "electrokin_personal_battery_item_count")) < 1) then
        H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_item_count", (H.var_num(H.u(ctx), "electrokin_personal_battery_item_count")) - (1))
        eoc_electrokin_personal_battery_effect_ammend_item_count(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_AMMEND_ITEM_COUNT"] = eoc_electrokin_personal_battery_effect_ammend_item_count

    eoc_electrokin_personal_battery_effect_get_item_count = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_GET_ITEM_COUNT_2" }, {  })
    return true
    end
    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_GET_ITEM_COUNT"] = eoc_electrokin_personal_battery_effect_get_item_count

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS_DISTRIBUTION"] = function(ctx)
        return H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1
    end

    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS_DISTRIBUTION"] = function(ctx)
    if H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1 then
        if H.var_num(H.u(ctx), "electrokin_personal_battery_max_indv_power") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_power_count_used", math.min((H.char_bionic_power(H.npc(ctx), "power_max") - H.char_bionic_power(H.npc(ctx), "power")), H.var_num(H.u(ctx), "electrokin_personal_battery_max_indv_power")))
        else
            H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_power_count_used", math.min((H.char_bionic_power(H.npc(ctx), "power_max") - H.char_bionic_power(H.npc(ctx), "power")), H.var_num(H.u(ctx), "electrokin_personal_battery_power_count")))
        end
        H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_power_count_used", math.min((H.char_bionic_power(H.npc(ctx), "power_max") - H.char_bionic_power(H.npc(ctx), "power")), H.var_num(H.u(ctx), "electrokin_personal_battery_max_indv_power")))
        H.set_bionic_power(H.npc(ctx), H.var_num(H.u(ctx), "electrokin_personal_battery_power_count_used"), "+=")
        H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_power_count", (H.var_num(H.u(ctx), "electrokin_personal_battery_power_count")) - (H.var_num(H.u(ctx), "electrokin_personal_battery_power_count_used")))
        return true
    end
    return false
    end

    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_GET_ITEM_COUNT_2"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_item_count", (H.var_num(H.u(ctx), "electrokin_personal_battery_item_count")) + (1))
    return true
    end

    COND["EOC_ELECTROKIN_REDUCE_PAIN_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_reduce_pain")
    end

    EOC["EOC_ELECTROKIN_REDUCE_PAIN_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_reduce_pain") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 4)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "electrokinetic_reduce_pain"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_reduce_pain") * 120) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_reduce_pain") * 280) + 1500) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_REDUCE_PAIN_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE_REMOVE_ITEM"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface")
    end

    eoc_electrokin_remove_hacking_interface_remove_item = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface") then
        do local g = H.safe_id('item', "electrokinetic_electrohack_1"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_2"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_3"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_4"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_5"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_6"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_7"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_8"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_9"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_10"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_11"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electrokinetic_electrohack_12"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE_REMOVE_ITEM"] = eoc_electrokin_remove_hacking_interface_remove_item

    COND["EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura")
    end

    eoc_electrokin_remove_lightning_aura = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_electrokinetic_lightning_aura"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "effect_electrokinetic_lightning_aura_aftershock", 5, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA"] = eoc_electrokin_remove_lightning_aura

    COND["EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_melee_attacks")
    end

    eoc_electrokin_remove_melee_attacks = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_melee_attacks") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_electrokin_melee_attacks"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS"] = eoc_electrokin_remove_melee_attacks

    COND["EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_personal_battery")
    end

    eoc_electrokin_remove_personal_battery = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_personal_battery") then
        do local _eg = H.safe_id('effect', "effect_electrokin_personal_battery"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY"] = eoc_electrokin_remove_personal_battery

    COND["EOC_ELECTROKIN_REMOVE_REDUCE_PAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_reduce_pain")
    end

    eoc_electrokin_remove_reduce_pain = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_reduce_pain") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_electrokin_reduce_pain"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_REDUCE_PAIN"] = eoc_electrokin_remove_reduce_pain

    COND["EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_see_electricity")
    end

    eoc_electrokin_remove_see_electricity = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_see_electricity") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_electrokin_see_electricity"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY"] = eoc_electrokin_remove_see_electricity

    COND["EOC_ELECTROKIN_REMOVE_SPEED_BOOST"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokinetic_speed_boost")
    end

    eoc_electrokin_remove_speed_boost = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokinetic_speed_boost") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_electrokinetic_speed_boost"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_SPEED_BOOST"] = eoc_electrokin_remove_speed_boost

    COND["EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_zap_enemies")
    end

    eoc_electrokin_remove_zap_enemies = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_zap_enemies") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_electrokin_zap_enemies"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES"] = eoc_electrokin_remove_zap_enemies

    COND["EOC_ELECTROKIN_SEE_ELECTRICITY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_see_electricity")
    end

    EOC["EOC_ELECTROKIN_SEE_ELECTRICITY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_see_electricity") then
        if H.char_spell_level(H.u(ctx), "electrokinetic_see_electric") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "electrokinetic_see_electric", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "electrokinetic_see_electric_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "electrokinetic_see_electric") >= 1 then
            do local _a, _sp = H.u(ctx), "electrokinetic_see_electric"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "electrokinetic_see_electric_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "electrokinetic_see_electric") + H.char_spell_level(H.u(ctx), "electrokinetic_see_electric_knack")) * 150) + 900) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "electrokinetic_see_electric") + H.char_spell_level(H.u(ctx), "electrokinetic_see_electric_knack")) * 300) + 1800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_SEE_ELECTRICITY_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_ELECTROKIN_SPEED_BOOST_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokinetic_speed_boost")
    end

    EOC["EOC_ELECTROKIN_SPEED_BOOST_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokinetic_speed_boost") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "electrokinetic_speed_boost"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_speed_boost") * 18) + 81) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_speed_boost") * 57) + 286) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_SPEED_BOOST_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_electrokin_use_robot_interface = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "electro_robot_interface" } }, { "EOC_ELECTROKIN_USE_ROBOT_INTERFACE_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_ELECTROKIN_USE_ROBOT_INTERFACE"] = eoc_electrokin_use_robot_interface

    EOC["EOC_ELECTROKIN_USE_ROBOT_INTERFACE_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "ROBOTCONTROL", { target = _p }) end end
    return true
    end

    COND["EOC_ELECTROKIN_ZAP_ENEMIES_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_zap_enemies")
    end

    EOC["EOC_ELECTROKIN_ZAP_ENEMIES_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_zap_enemies") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "electrokinetic_zap_enemies"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_zap_enemies") * 80) + 300) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_zap_enemies") * 225) + 800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_ZAP_ENEMIES_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_ELECTROKINETIC_CHECK"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_personal_battery"))
    end

    EOC["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_ELECTROKINETIC_CHECK"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_personal_battery")) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { {  } }, { "EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_INV_RESULT" }, {  })
        return true
    else
        H.set_char_val_extra(H.u(ctx), "stamina", (services.random.native_int(0, H.round_half_away(350)) + 300), "-=")
        return false
    end
    end

    COND["EOC_ELECTRO_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "ELECTROKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_ELECTROKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_ELECTRO_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "ELECTROKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_ELECTROKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "ELECTROKINETIC", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "electrokinetic_see_electric_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "electrokinetic_pain_immune_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "electrokinetic_hacking_interface_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_ELECTRO_OVERLOAD_ZAP"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_overload")
    end

    eoc_electro_overload_zap = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_overload") then
        services.messages.add(ctx:expand_text(services.translate("Your muscles suddenly seize up!")), "bad")
        H.eoc_add_effect(H.u(ctx), "downed", H.rand_int(2, 8), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "stunned", H.rand_int(1, 4), nil, nil, nil)
        do local _t = math.max(1, H.rand_int(60, 2700)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTRO_OVERLOAD_ZAP", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTRO_OVERLOAD_ZAP"] = eoc_electro_overload_zap

    COND["EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_nether_attunement_electrokinetic_power_drain")
    end

    eoc_nether_effect_electrokinetic_power_drain = function(ctx)
    if H.has_effect(H.u(ctx), "effect_nether_attunement_electrokinetic_power_drain") then
        do local _t = math.max(1, H.rand_int(services.random.native_float(30, 120), services.random.native_float(90, 360))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN", nil) end end
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN_ACTIVE" }, {  })
        return true
    end
    return false
    end
    EOC["EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN"] = eoc_nether_effect_electrokinetic_power_drain

    EOC["EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN_ACTIVE"] = function(ctx)
    H.set_bionic_power(H.npc(ctx), (services.random.native_int(0, H.round_half_away(2)) + 1), "-=")
    return true
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_ELECTROKINESIS_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_ELECTROKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_electrokinesis_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_ELECTROKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_ELECTROKINESIS_2"] = eoc_powers_in_nether_check_electrokinesis_2

    COND["EOC_ELECTROKIN_PAIN_IMMUNE_ON"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokinetic_pain_immune"))
    end

    EOC["EOC_ELECTROKIN_PAIN_IMMUNE_ON"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokinetic_pain_immune")) then
        H.set_var("actor", H.u(ctx), ctx, "electrokin_pain_value", (((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0))
        local _a34 = H.u(ctx)
        if _a34 then services.characters.adjust(_a34, { pain = math.floor((0) - (H.char_pain(_a34))) }) end
        H.eoc_add_effect(H.u(ctx), "effect_electrokinetic_pain_immune", 3600, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "electrokinetic_pain_immune") + H.char_spell_level(H.u(ctx), "electrokinetic_pain_immune_knack")) * 8) + 60) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "electrokinetic_pain_immune") + H.char_spell_level(H.u(ctx), "electrokinetic_pain_immune_knack")) * 13) + 150) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_PAIN_IMMUNE_OFF", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You are already under the effects of Analgesic Block!")), "mixed")
        return false
    end
    end

    COND["EOC_ELECTROKIN_HACKING_INTERFACE_UPDATER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface")
    end

    EOC["EOC_ELECTROKIN_HACKING_INTERFACE_UPDATER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface") then
        eoc_electrokin_remove_hacking_interface_remove_item(H.sub_ctx(ctx))
        eoc_electrokin_hacking_interface_switcher(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface")
    end

    eoc_electrokin_remove_hacking_interface = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        eoc_electrokin_remove_hacking_interface_remove_item(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_electrokin_hacking_interface"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE"] = eoc_electrokin_remove_hacking_interface

    COND["EOC_ELECTROKIN_LIGHTNING_AURA_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura"))
    end

    EOC["EOC_ELECTROKIN_LIGHTNING_AURA_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokinetic_lightning_aura")) then
        services.messages.add(ctx:expand_text(services.translate("The air around you begins crackling with electricity!")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokinetic_lightning_aura", -1, nil, nil, nil)
        eoc_electrokin_lightning_aura_effects(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_lightning_aura") * 15) + 60) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_lightning_aura") * 25) + 250) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_LIGHTNING_AURA_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_lightning_aura(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_ELECTROKIN_MELEE_ATTACKS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_melee_attacks"))
    end

    EOC["EOC_ELECTROKIN_MELEE_ATTACKS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_melee_attacks")) then
        services.messages.add(ctx:expand_text(services.translate("Lightning crackles between your fingers!")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_melee_attacks", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_melee_attacks") * 55) + 240) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_melee_attacks") * 90) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_MELEE_ATTACKS_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_melee_attacks(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_ELECTROKIN_REDUCE_PAIN_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_reduce_pain"))
    end

    EOC["EOC_ELECTROKIN_REDUCE_PAIN_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_reduce_pain")) then
        services.messages.add(ctx:expand_text(services.translate("The aches and pains of post-Cataclysmic life fade, just a little.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_reduce_pain", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_reduce_pain") * 120) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_reduce_pain") * 280) + 1500) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_REDUCE_PAIN_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_reduce_pain(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_ELECTROKIN_SEE_ELECTRICITY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_see_electricity"))
    end

    EOC["EOC_ELECTROKIN_SEE_ELECTRICITY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_see_electricity")) then
        services.messages.add(ctx:expand_text(services.translate("You open your senses to the flow of current.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_see_electricity", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "electrokinetic_see_electric") + H.char_spell_level(H.u(ctx), "electrokinetic_see_electric_knack")) * 150) + 900) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "electrokinetic_see_electric") + H.char_spell_level(H.u(ctx), "electrokinetic_see_electric_knack")) * 300) + 1800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_SEE_ELECTRICITY_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_see_electricity(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_ELECTROKIN_SPEED_BOOST_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokinetic_speed_boost"))
    end

    eoc_electrokin_speed_boost_initiate = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokinetic_speed_boost")) then
        services.messages.add(ctx:expand_text(services.translate("You enhance the functioning of your neurons.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokinetic_speed_boost", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_speed_boost") * 18) + 81) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_speed_boost") * 57) + 286) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_SPEED_BOOST_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_speed_boost(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ELECTROKIN_SPEED_BOOST_INITIATE"] = eoc_electrokin_speed_boost_initiate

    EOC["EOC_ELECTROKIN_ROBOT_INTERFACE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "electro_spawn_robot_interface", false, nil)
    eoc_electrokin_use_robot_interface(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_ELECTROKIN_ZAP_ENEMIES_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_zap_enemies"))
    end

    EOC["EOC_ELECTROKIN_ZAP_ENEMIES_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_zap_enemies")) then
        services.messages.add(ctx:expand_text(services.translate("Your skin tingles.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_zap_enemies", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "electrokinetic_zap_enemies") * 80) + 300) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "electrokinetic_zap_enemies") * 225) + 800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_ZAP_ENEMIES_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_zap_enemies(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PSIONICS_ELECTROKINETIC_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "ELECTROKINETIC") == 1) and ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_electrokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_ELECTROKINETIC_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ELECTROKINETIC") == 1) and ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_electrokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_overload", ((5 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        eoc_electro_overload_zap(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_NETHER_EFFECT_CHECK_ELECTROKINETIC_POWER_DRAIN"] = function(ctx)
        return ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_ELECTROKINETIC_POWER_DRAIN"] = function(ctx)
    if ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) then
        if services.random.native_probability(((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120), 0, 70) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 190) * 3.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 10) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your skin breaks out in goosebumps.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_electrokinetic_power_drain", (900 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
            eoc_nether_effect_electrokinetic_power_drain(H.sub_ctx(ctx))
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_ELECTROKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ELECTROKINETIC") == 1) and ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_ELECTROKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ELECTROKINETIC") == 1) and ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_electrokinesis_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_ELECTROKIN_HACKING_INTERFACE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface"))
    end

    EOC["EOC_ELECTROKIN_HACKING_INTERFACE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_hacking_interface")) then
        services.messages.add(ctx:expand_text(services.translate("You now have the ability to hack into nearby electronics.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_electrokin_hacking_interface_switcher(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_hacking_interface", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") + H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface_knack")) * 45) + 600) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface") + H.char_spell_level(H.u(ctx), "electrokinetic_hacking_interface_knack")) * 90) + 1800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_HACKING_INTERFACE_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_hacking_interface(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_ELECTROKIN_SPEED_BOOST_TARGET_CHECKER"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).avatar == true
    end

    EOC["EOC_ELECTROKIN_SPEED_BOOST_TARGET_CHECKER"] = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).avatar == true then
        eoc_electrokin_speed_boost_initiate(H.sub_ctx(ctx))
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "speed_boost_electrokin_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "speed_boost_electrokin_power_level", H.char_spell_level(H.npc(ctx), "electrokinetic_speed_boost"))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_speed_boost_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.eoc_add_effect(H.u(ctx), "effect_electrokinetic_speed_boost_npc", services.random.native_float(((((H.var_num(H.u(ctx), "speed_boost_electrokin_power_level") * 9) + 40) * H.var_num(H.u(ctx), "speed_boost_electrokin_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_speed_boost_scaling")), ((((H.var_num(H.u(ctx), "speed_boost_electrokin_power_level") * 28) + 143) * H.var_num(H.u(ctx), "speed_boost_electrokin_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_speed_boost_scaling"))), nil, nil, nil)
        return false
    end
    end

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT"] = function(ctx)
        return H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1
    end

    eoc_electrokin_personal_battery_effect = function(ctx)
    if H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1 then
        H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_item_count", 0)
        eoc_electrokin_personal_battery_effect_get_item_count(H.sub_ctx(ctx))
        eoc_electrokin_personal_battery_effect_ammend_item_count(H.sub_ctx(ctx))
        if H.var_num(H.u(ctx), "electrokin_personal_battery_item_count") > 0 then
            H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_max_indv_power", math.floor((H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") / H.var_num(H.u(ctx), "electrokin_personal_battery_item_count"))))
        else
            H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_max_indv_power", 0)
        end
        eoc_electrokin_personal_battery_effect_power_items(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT"] = eoc_electrokin_personal_battery_effect

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_BEGIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_electrokin_personal_battery")
    end

    eoc_electrokin_personal_battery_effect_begin = function(ctx)
    if H.has_effect(H.u(ctx), "effect_electrokin_personal_battery") then
        do local _t = math.max(1, H.rand_int(math.max((60 - ((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") * 2.5) * H._jm_psionic_power_modifiers(ctx))), 5), math.max((240 - ((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") * 5) * H._jm_psionic_power_modifiers(ctx))), 10))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_BEGIN", nil) end end
        H.set_var("actor", H.u(ctx), ctx, "electrokin_personal_battery_power_count", (((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") / 5) + 1) * H._jm_psionic_power_modifiers(ctx)))
        eoc_electrokin_personal_battery_effect(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_BEGIN"] = eoc_electrokin_personal_battery_effect_begin

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS"] = function(ctx)
        return (H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1) and (H.var_num(H.u(ctx), "electrokin_personal_battery_item_count") >= 1)
    end

    eoc_electrokin_personal_battery_effect_power_items = function(ctx)
    if (H.var_num(H.u(ctx), "electrokin_personal_battery_power_count") >= 1) and (H.var_num(H.u(ctx), "electrokin_personal_battery_item_count") >= 1) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS_DISTRIBUTION" }, {  })
        eoc_electrokin_personal_battery_effect(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_POWER_ITEMS"] = eoc_electrokin_personal_battery_effect_power_items

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_nether_attunement_electrokinetic_power_drain"))
    end

    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_nether_attunement_electrokinetic_power_drain")) then
        eoc_electrokin_personal_battery_initiate_real(H.sub_ctx(ctx))
        return true
    else
        H.eoc_add_effect(H.u(ctx), "effect_no_nether_attunement_from_channel", 0, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("The power you channel vanishes into nothingness.")), "bad")
        return false
    end
    end

    COND["EOC_ELECTROKIN_PERSONAL_BATTERY_INITIATE_REAL"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_electrokin_personal_battery"))
    end

    eoc_electrokin_personal_battery_initiate_real = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_electrokin_personal_battery")) then
        services.messages.add(ctx:expand_text(services.translate("The hair on your body stands up on end.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_electrokin_personal_battery", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_electrokin_personal_battery_effect_begin(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(math.min((((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") * 45) + 600) * H._jm_psionic_power_modifiers(ctx)), 14400), math.min((((H.char_spell_level(H.u(ctx), "electrokinetic_personal_battery") * 90) + 1800) * H._jm_psionic_power_modifiers(ctx)), 14400))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ELECTROKIN_PERSONAL_BATTERY_DRAIN", nil) end end
        return true
    else
        eoc_electrokin_remove_personal_battery(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ELECTROKIN_PERSONAL_BATTERY_INITIATE_REAL"] = eoc_electrokin_personal_battery_initiate_real

end
