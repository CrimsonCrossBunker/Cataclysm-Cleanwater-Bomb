-- Domain EOC handlers: MindOverMatter / eoc_photokinesis
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_photokin_hide_ugly_grant_godco_vars
    local eoc_photokin_hide_ugly_remove_godco_vars
    local eoc_photokin_radiation_sterilization_cost
    local eoc_photokin_remove_blinding_glare
    local eoc_photokin_remove_camouflage
    local eoc_photokin_remove_invisibility
    local eoc_photokin_remove_light_army
    local eoc_photokin_remove_light_dodge
    local eoc_photokin_remove_light_local
    local eoc_photokin_remove_radio
    local eoc_photokin_remove_rad_immunity
    local eoc_powers_in_nether_check_photokinesis_2
    local eoc_photokin_remove_hide_ugly

    COND["EOC_NETHER_EFFECT_CHECK_PHOTOKIN_EMP"] = function(ctx)
        return ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 160)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_PHOTOKIN_EMP"] = function(ctx)
    if ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 160) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 195) * 2.5), 0, 87.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 230) * 4), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("There's a sudden burst of light and your hair stands on end!")), "bad")
            if H.u(ctx) then services.characters.explosion(H.u(ctx), { power = 10, emp_blast = true }) end
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    EOC["EOC_PHOTOKINETIC_STERILIZE_FOODS_PREP"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "photokinetic_sterilize_item_weight_in_grams", (H.var_num(H.u(ctx), "photokinetic_sterilize_item_weight_in_grams")) + (H.creature_weight(H.npc(ctx)) / 1000))
    do local _g = H.safe_id('json_flag', "PHOTOKIN_IRRADIATION_READY"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    return true
    end

    COND["EOC_PHOTOKIN_BLINDING_GLARE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_blinding_glare")
    end

    EOC["EOC_PHOTOKIN_BLINDING_GLARE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_blinding_glare") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 7)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "photokinetic_blinding_glare"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_blinding_glare") * 11) + 59) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_blinding_glare") * 47) + 178) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_BLINDING_GLARE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_CAMOUFLAGE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_camouflage")
    end

    EOC["EOC_PHOTOKIN_CAMOUFLAGE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_camouflage") then
        if H.char_spell_level(H.u(ctx), "photokinetic_camouflage") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "photokinetic_camouflage", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "photokinetic_camouflage_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "photokinetic_camouflage") >= 1 then
            do local _a, _sp = H.u(ctx), "photokinetic_camouflage"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "photokinetic_camouflage_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "photokinetic_camouflage") + H.char_spell_level(H.u(ctx), "photokinetic_camouflage_knack")) * 48) + 690) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "photokinetic_camouflage") + H.char_spell_level(H.u(ctx), "photokinetic_camouflage_knack")) * 113) + 1430) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_CAMOUFLAGE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_PHOTOKIN_CREATE_LIGHT_SWITCH"] = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "photokinetic_create_light")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "photokinetic_create_light_01", false, { targeted = true })
        elseif switch_val == 8 then
            H.eoc_cast_spell(H.u(ctx), "photokinetic_create_light_02", false, { targeted = true })
        elseif switch_val == 16 then
            H.eoc_cast_spell(H.u(ctx), "photokinetic_create_light_03", false, { targeted = true })
        end
    end
    return true
    end

    COND["EOC_PHOTOKIN_HIDE_UGLY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_hide_ugly")
    end

    EOC["EOC_PHOTOKIN_HIDE_UGLY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_hide_ugly") then
        if H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "photokinetic_hide_ugly", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "photokinetic_hide_ugly_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly") >= 1 then
            do local _a, _sp = H.u(ctx), "photokinetic_hide_ugly"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "photokinetic_hide_ugly_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly") + H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly_knack")) * 22) + 450) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly") + H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly_knack")) * 55) + 890) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_HIDE_UGLY_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_HIDE_UGLY_GRANT_GODCO_VARS"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELPHA", "THRESH_CHIMERA", "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN" })
    end

    eoc_photokin_hide_ugly_grant_godco_vars = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELPHA", "THRESH_CHIMERA", "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN" }) then
        H.set_var("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "yes")
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_HIDE_UGLY_GRANT_GODCO_VARS"] = eoc_photokin_hide_ugly_grant_godco_vars

    COND["EOC_PHOTOKIN_HIDE_UGLY_REMOVE_GODCO_VARS"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELFA", "THRESH_CHIMERA", "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN" })
    end

    eoc_photokin_hide_ugly_remove_godco_vars = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELFA", "THRESH_CHIMERA", "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN" }) then
        H.set_var("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", nil)
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_HIDE_UGLY_REMOVE_GODCO_VARS"] = eoc_photokin_hide_ugly_remove_godco_vars

    COND["EOC_PHOTOKIN_INVISIBILITY_CANCEL_RUN"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and (H.has_effect(H.u(ctx), "effect_photokin_invisibility")) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) and services.random.native_probability((math.max((80 - (H.char_spell_level(H.u(ctx), "photokinetic_invisibility") * 3)), 30)), (1000))) == true
    end

    EOC["EOC_PHOTOKIN_INVISIBILITY_CANCEL_RUN"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and (H.has_effect(H.u(ctx), "effect_photokin_invisibility")) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) and services.random.native_probability((math.max((80 - (H.char_spell_level(H.u(ctx), "photokinetic_invisibility") * 3)), 30)), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("As you run, a shower of light outlines your path, revealing your position!")), "bad")
        do local _eg = H.safe_id('effect', "effect_photokin_invisibility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_INVISIBILITY_CANCEL_WALK"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and (H.has_effect(H.u(ctx), "effect_photokin_invisibility")) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", "")))) and services.random.native_probability((math.max((20 - H.char_spell_level(H.u(ctx), "photokinetic_invisibility")), 4)), (1000))) == true
    end

    EOC["EOC_PHOTOKIN_INVISIBILITY_CANCEL_WALK"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and (H.has_effect(H.u(ctx), "effect_photokin_invisibility")) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", "")))) and services.random.native_probability((math.max((20 - H.char_spell_level(H.u(ctx), "photokinetic_invisibility")), 4)), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("As you move, light scatters around you in coruscating shards, revealing your position!")), "bad")
        do local _eg = H.safe_id('effect', "effect_photokin_invisibility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_INVISIBILITY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_invisibility")
    end

    EOC["EOC_PHOTOKIN_INVISIBILITY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_invisibility") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "photokinetic_invisibility"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_invisibility") * 6) + 16) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_invisibility") * 23) + 42) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_INVISIBILITY_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_LIGHT_ARMY_CONTINUING_CHECK"] = function(ctx)
        return H.mons_nearby(H.u(ctx), { "mon_photokin_army_image" }, 1000, nil) >= 1
    end

    EOC["EOC_PHOTOKIN_LIGHT_ARMY_CONTINUING_CHECK"] = function(ctx)
    if H.mons_nearby(H.u(ctx), { "mon_photokin_army_image" }, 1000, nil) >= 1 then
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_ARMY_CONTINUING_CHECK", nil) end end
        return true
    else
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_light_army"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return false
    end
    end

    COND["EOC_PHOTOKIN_LIGHT_ARMY_DISAPPEAR_MONSTERS"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_PHOTOKIN_LIGHT_ARMY_DISAPPEAR_MONSTERS"] = function(ctx)
    if ctx:has_speaker() then
        if H.u(ctx) then services.characters.die(H.u(ctx), { remove_corpse = true, suppress_message = true }) end
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_LIGHT_ARMY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_light_army")
    end

    EOC["EOC_PHOTOKIN_LIGHT_ARMY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_light_army") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 9)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "photokinetic_light_army"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_light_army") * 4.5) + 37.4) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_light_army") * 11) + 96.5) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_ARMY_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_LIGHT_DODGE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_dodge")
    end

    EOC["EOC_PHOTOKIN_LIGHT_DODGE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_dodge") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "photokinetic_light_dodge"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_light_dodge") * 13) + 28) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_light_dodge") * 27) + 125) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_DODGE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_LIGHT_LOCAL_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_light_local")
    end

    EOC["EOC_PHOTOKIN_LIGHT_LOCAL_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_light_local") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 1)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "photokinetic_light_local"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_light_local") * 260) + 1560) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_light_local") * 870) + 3420) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_LOCAL_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_PHOTOKIN_LIGHT_UP_ENEMY_TARGET"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "photokinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
    H.set_var("actor", H.u(ctx), ctx, "photokinesis_power_level", H.char_spell_level(H.npc(ctx), "photokinetic_light_up_enemy"))
    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_photokinesis_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
    H.eoc_add_effect(H.u(ctx), "effect_photokin_enemy_light", H.rand_int((((H.var_num(H.u(ctx), "photokinesis_power_level") * 18) + 66) * H.var_num(H.u(ctx), "photokinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_photokinesis_scaling"), (((H.var_num(H.u(ctx), "photokinesis_power_level") * 71) + 184) * H.var_num(H.u(ctx), "photokinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_photokinesis_scaling")), nil, nil, nil)
    return true
    end

    COND["EOC_PHOTOKIN_RADIATION_STERILIZATION_COST"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_sterilization")
    end

    eoc_photokin_radiation_sterilization_cost = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_sterilization") then
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((services.random.native_int(0, H.round_half_away(2)) + 1) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (services.random.native_int(0, H.round_half_away(2)) + 1); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _t = math.max(1, H.rand_int(10, 15)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_RADIATION_STERILIZATION_COST", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_RADIATION_STERILIZATION_COST"] = eoc_photokin_radiation_sterilization_cost

    COND["EOC_PHOTOKIN_RADIO_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokinetic_radio")
    end

    EOC["EOC_PHOTOKIN_RADIO_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokinetic_radio") then
        if H.char_spell_level(H.u(ctx), "photokinetic_radio") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "photokinetic_radio", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "photokinetic_radio_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "photokinetic_radio") >= 1 then
            do local _a, _sp = H.u(ctx), "photokinetic_radio"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "photokinetic_radio_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "photokinetic_radio") + H.char_spell_level(H.u(ctx), "photokinetic_radio_knack")) * 126) + 1456) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "photokinetic_radio") + H.char_spell_level(H.u(ctx), "photokinetic_radio_knack")) * 772) + 5220) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_RADIO_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_RAD_IMMUNITY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_light_barrier")
    end

    EOC["EOC_PHOTOKIN_RAD_IMMUNITY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_light_barrier") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 3)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "photokinetic_rad_immunity"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_rad_immunity") * 18) + 370) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_rad_immunity") * 182) + 810) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_RAD_IMMUNITY_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_PHOTOKIN_REMOVE_BLINDING_GLARE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_blinding_glare")
    end

    eoc_photokin_remove_blinding_glare = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_blinding_glare") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_blinding_glare"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_BLINDING_GLARE"] = eoc_photokin_remove_blinding_glare

    COND["EOC_PHOTOKIN_REMOVE_CAMOUFLAGE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_camouflage")
    end

    eoc_photokin_remove_camouflage = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_camouflage") then
        do local _eg = H.safe_id('effect', "effect_photokin_camouflage"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.lose_trait(H.u(ctx), "PHOTOKINETIC_CAMOUFLAGE_1")
        H.lose_trait(H.u(ctx), "PHOTOKINETIC_CAMOUFLAGE_2")
        H.lose_trait(H.u(ctx), "PHOTOKINETIC_CAMOUFLAGE_3")
        H.lose_trait(H.u(ctx), "PHOTOKINETIC_CAMOUFLAGE_4")
        H.lose_trait(H.u(ctx), "PHOTOKINETIC_CAMOUFLAGE_5")
        H.lose_trait(H.u(ctx), "PHOTOKINETIC_CAMOUFLAGE_6")
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_CAMOUFLAGE"] = eoc_photokin_remove_camouflage

    COND["EOC_PHOTOKIN_REMOVE_INVISIBILITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_invisibility")
    end

    eoc_photokin_remove_invisibility = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_invisibility") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_invisibility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_INVISIBILITY"] = eoc_photokin_remove_invisibility

    COND["EOC_PHOTOKIN_REMOVE_INVISIBILITY_MELEE_CHARACTER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_invisibility")
    end

    EOC["EOC_PHOTOKIN_REMOVE_INVISIBILITY_MELEE_CHARACTER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_invisibility") then
        do local _eg = H.safe_id('effect', "effect_photokin_invisibility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_REMOVE_INVISIBILITY_MELEE_MONSTER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_invisibility")
    end

    EOC["EOC_PHOTOKIN_REMOVE_INVISIBILITY_MELEE_MONSTER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_invisibility") then
        do local _eg = H.safe_id('effect', "effect_photokin_invisibility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_REMOVE_LIGHT_ARMY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_light_army")
    end

    eoc_photokin_remove_light_army = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_light_army") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_light_army"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_cast_spell(H.u(ctx), "photokinetic_light_army_remove", false, { message = ctx:expand_text(services.translate("The remaining light duplicates disappear.")) })
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_LIGHT_ARMY"] = eoc_photokin_remove_light_army

    COND["EOC_PHOTOKIN_REMOVE_LIGHT_DODGE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_dodge")
    end

    eoc_photokin_remove_light_dodge = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_dodge") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_dodge"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_LIGHT_DODGE"] = eoc_photokin_remove_light_dodge

    COND["EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_light_local")
    end

    eoc_photokin_remove_light_local = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_light_local") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_light_local"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL"] = eoc_photokin_remove_light_local

    COND["EOC_PHOTOKIN_REMOVE_RADIO"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokinetic_radio")
    end

    eoc_photokin_remove_radio = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokinetic_radio") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local g = H.safe_id('item', "item_photokinetic_radio"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_photokinetic_radio_on"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local _eg = H.safe_id('effect', "effect_photokinetic_radio"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_RADIO"] = eoc_photokin_remove_radio

    COND["EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_light_barrier")
    end

    eoc_photokin_remove_rad_immunity = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_light_barrier") then
        do local _eg = H.safe_id('effect', "effect_photokin_light_barrier"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY"] = eoc_photokin_remove_rad_immunity

    COND["EOC_PHOTO_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_PHOTOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_PHOTO_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_PHOTOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "PHOTOKINETIC", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "photokinetic_camouflage_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "photokinetic_hide_ugly_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "photokinetic_radio_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_PHOTOKINESIS_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_PHOTOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_photokinesis_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_PHOTOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_PHOTOKINESIS_2"] = eoc_powers_in_nether_check_photokinesis_2

    COND["EOC_PSIONICS_PHOTOKINETIC_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_photokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_PHOTOKINETIC_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_photokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_photokin_myopia_overload", ((15 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_photokin_lumination_overload", ((15 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_REMOVE_HIDE_UGLY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_hide_ugly")
    end

    eoc_photokin_remove_hide_ugly = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_hide_ugly") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_photokin_hide_ugly"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.lose_trait(H.u(ctx), "PHOTOKIN_HIDE_UGLY_01")
        H.lose_trait(H.u(ctx), "PHOTOKIN_HIDE_UGLY_02")
        H.lose_trait(H.u(ctx), "PHOTOKIN_HIDE_UGLY_03")
        H.lose_trait(H.u(ctx), "PHOTOKIN_HIDE_UGLY_04")
        H.lose_trait(H.u(ctx), "PHOTOKIN_HIDE_UGLY_05")
        H.lose_trait(H.u(ctx), "PHOTOKIN_HIDE_UGLY_06")
        eoc_photokin_hide_ugly_grant_godco_vars(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_PHOTOKIN_REMOVE_HIDE_UGLY"] = eoc_photokin_remove_hide_ugly

    EOC["EOC_PHOTOKINETIC_STERILIZE_FOODS"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "photokinetic_sterilize_item_weight_in_grams", 0)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual_mult", ctx:expand_text(services.translate("What food or drink do you want to sterilize?")), { { category = "food" }, { category = "drink" } }, { "EOC_PHOTOKINETIC_STERILIZE_FOODS_PREP" }, {  })
    H.set_var("actor", H.u(ctx), ctx, "photokinetic_sterilize_item_weight_in_grams", (H.var_num(H.u(ctx), "photokinetic_sterilize_item_weight_in_grams")) / (40))
    H.eoc_add_effect(H.u(ctx), "effect_photokin_sterilization", math.max((H.var_num(H.u(ctx), "photokinetic_sterilize_item_weight_in_grams") + 1), 1), nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_PHOTOKIN_RADIATION_STERILIZATION"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, math.floor(math.max((H.var_num(H.u(ctx), "photokinetic_sterilize_item_weight_in_grams") + 1), 1))))) end end
    eoc_photokin_radiation_sterilization_cost(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_PHOTOKIN_BLINDING_GLARE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_blinding_glare"))
    end

    EOC["EOC_PHOTOKIN_BLINDING_GLARE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_blinding_glare")) then
        services.messages.add(ctx:expand_text(services.translate("You begin glowing as brightly as the sun!")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokin_blinding_glare", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_blinding_glare") * 11) + 59) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_blinding_glare") * 47) + 178) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_BLINDING_GLARE_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_blinding_glare(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_CAMOUFLAGE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_camouflage"))
    end

    EOC["EOC_PHOTOKIN_CAMOUFLAGE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_camouflage")) then
        services.messages.add(ctx:expand_text(services.translate("You twist nearby light to help conceal you from distant observers.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokin_camouflage", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "photokinetic_camouflage") + H.char_spell_level(H.u(ctx), "photokinetic_camouflage_knack")) * 48) + 690) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "photokinetic_camouflage") + H.char_spell_level(H.u(ctx), "photokinetic_camouflage_knack")) * 113) + 1430) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_CAMOUFLAGE_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_camouflage(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_INVISIBILITY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_invisibility"))
    end

    EOC["EOC_PHOTOKIN_INVISIBILITY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_invisibility")) then
        services.messages.add(ctx:expand_text(services.translate("Suddenly, the world around you seems like it's on the other side of the surface of water.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokin_invisibility", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_invisibility") * 6) + 16) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_invisibility") * 23) + 42) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_INVISIBILITY_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_invisibility(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_LIGHT_ARMY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_light_army"))
    end

    EOC["EOC_PHOTOKIN_LIGHT_ARMY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_light_army")) then
        services.messages.add(ctx:expand_text(services.translate("A myriad of duplicates of yourself appear nearby!")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokin_light_army", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.set_var("context", nil, ctx, "real_count_low", (((H.char_spell_level(H.u(ctx), "photokinetic_light_army") * 0.75) + 2) * H._jm_psionic_power_modifiers(ctx)))
        H.set_var("context", nil, ctx, "real_count_high", (((H.char_spell_level(H.u(ctx), "photokinetic_light_army") * 1.5) + 5) * H._jm_psionic_power_modifiers(ctx)))
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_photokin_army_image") or H.safe_id('monster_group', "mon_photokin_army_image"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(((function() local _a, _b = (ctx:get_number("real_count_low") or 0), (ctx:get_number("real_count_high") or 0); if _a > _b then _a, _b = _b, _a end; return services.random.native_float(_a, _b) end)())), min_radius = 1, max_radius = 8, lifespan = services.time.duration_from_turns(900) }); 
        end end
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_photokin_army_image") or H.safe_id('monster_group', "mon_photokin_army_image"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(((function() local _a, _b = ((ctx:get_number("real_count_low") or 0) / 1.5), ((ctx:get_number("real_count_high") or 0) / 1.5); if _a > _b then _a, _b = _b, _a end; return services.random.native_float(_a, _b) end)())), min_radius = 8, max_radius = 25, lifespan = services.time.duration_from_turns(900) }); 
        end end
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_photokin_army_image") or H.safe_id('monster_group', "mon_photokin_army_image"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(((function() local _a, _b = ((ctx:get_number("real_count_low") or 0) / 2.5), ((ctx:get_number("real_count_high") or 0) / 2.5); if _a > _b then _a, _b = _b, _a end; return services.random.native_float(_a, _b) end)())), min_radius = 25, max_radius = 40, lifespan = services.time.duration_from_turns(900) }); 
        end end
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_ARMY_CONTINUING_CHECK", nil) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_light_army") * 4.5) + 37.4) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_light_army") * 11) + 96.5) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_ARMY_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_light_army(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_DODGE_CANCEL_ATTACKED"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_photokin_dodge")
    end

    EOC["EOC_PHOTOKIN_DODGE_CANCEL_ATTACKED"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_photokin_dodge") then
        eoc_photokin_remove_light_dodge(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_LIGHT_DODGE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_dodge"))
    end

    EOC["EOC_PHOTOKIN_LIGHT_DODGE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_dodge")) then
        services.messages.add(ctx:expand_text(services.translate("You are surrounded by shifting illusions.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokin_dodge", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_light_dodge") * 13) + 28) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_light_dodge") * 27) + 125) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_DODGE_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_light_dodge(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_LIGHT_LOCAL_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_light_local"))
    end

    EOC["EOC_PHOTOKIN_LIGHT_LOCAL_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_light_local")) then
        services.messages.add(ctx:expand_text(services.translate("A soft glow springs up around you.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokin_light_local", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_light_local") * 260) + 1560) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_light_local") * 870) + 3420) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_LIGHT_LOCAL_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_light_local(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_RADIO_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokinetic_radio"))
    end

    EOC["EOC_PHOTOKIN_RADIO_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokinetic_radio")) then
        services.messages.add(ctx:expand_text(services.translate("You attune your senses to passing radio waves.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_photokinetic_radio", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_spawn_item(H.u(ctx), "item_photokinetic_radio_on", 1, false, true, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "photokinetic_radio") + H.char_spell_level(H.u(ctx), "photokinetic_radio_knack")) * 126) + 1456) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "photokinetic_radio") + H.char_spell_level(H.u(ctx), "photokinetic_radio_knack")) * 772) + 5220) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_RADIO_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_radio(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PHOTOKIN_RAD_IMMUNITY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_light_barrier"))
    end

    EOC["EOC_PHOTOKIN_RAD_IMMUNITY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_light_barrier")) then
        services.messages.add(ctx:expand_text(services.translate("The air around you shimmers as an invisible barrier of light forms around you.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_photokin_light_barrier", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "photokinetic_rad_immunity") * 18) + 370) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "photokinetic_rad_immunity") * 182) + 810) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_RAD_IMMUNITY_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_rad_immunity(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_PHOTOKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_PHOTOKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PHOTOKINETIC") == 1) and ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_photokinesis_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PHOTOKIN_HIDE_UGLY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_photokin_hide_ugly"))
    end

    EOC["EOC_PHOTOKIN_HIDE_UGLY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_photokin_hide_ugly")) then
        services.messages.add(ctx:expand_text(services.translate("You shroud your true form behind unassuming illusions.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_photokin_hide_ugly_remove_godco_vars(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_photokin_hide_ugly", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly") + H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly_knack")) * 22) + 450) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly") + H.char_spell_level(H.u(ctx), "photokinetic_hide_ugly_knack")) * 55) + 890) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PHOTOKIN_HIDE_UGLY_DRAIN", nil) end end
        return true
    else
        eoc_photokin_remove_hide_ugly(H.sub_ctx(ctx))
        return false
    end
    end

end
