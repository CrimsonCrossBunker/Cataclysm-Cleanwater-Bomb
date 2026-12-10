-- Domain EOC handlers: MindOverMatter / eoc_biokinesis
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_biokin_overcome_pain_switcher
    local eoc_biokin_remove_breathe_skin
    local eoc_biokin_remove_climate_control
    local eoc_biokin_remove_combat_dance
    local eoc_biokin_remove_enhance_mobility
    local eoc_biokin_remove_guided_evolution
    local eoc_biokin_remove_hammerhand
    local eoc_biokin_remove_hardened_skin
    local eoc_biokin_remove_metabolism_enhance
    local eoc_biokin_remove_overcome_pain
    local eoc_biokin_remove_perfected_motion
    local eoc_biokin_remove_physical_enhance
    local eoc_biokin_remove_reflex_enhance
    local eoc_powers_in_nether_check_biokinesis_2
    local eoc_perfected_motion_water_run_continuance

    COND["EOC_BIOKIN_ADRENALINE_TRIGGER"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "adrenaline"))
    end

    EOC["EOC_BIOKIN_ADRENALINE_TRIGGER"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "adrenaline")) then
        H.eoc_add_effect(H.u(ctx), "adrenaline", 450, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You already have a surge of adrenaline in your system!")), "mixed")
        return false
    end
    end

    COND["EOC_BIOKIN_BREATH_SKIN_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_breathe_skin")
    end

    EOC["EOC_BIOKIN_BREATH_SKIN_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_breathe_skin") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_breathe_skin"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_breathe_skin") * 36) + 180) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_breathe_skin") * 72) + 540) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_BREATH_SKIN_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_BIOKIN_CHANGE_APPEARANCE"] = function(ctx)
    if H.npc(ctx) then services.npcs.grooming.open_style(H.npc(ctx), 'hair') end
    if H.npc(ctx) then services.npcs.grooming.open_style(H.npc(ctx), 'beard') end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "change_appearance", { target = _p }) end end
    return true
    end

    COND["EOC_BIOKIN_CLIMATE_CONTROL_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_climate_control")
    end

    EOC["EOC_BIOKIN_CLIMATE_CONTROL_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_climate_control") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 4)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_climate_control"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_climate_control") * 180) + 300) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_climate_control") * 360) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_CLIMATE_CONTROL_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_COMBAT_DANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_combat_dance")
    end

    EOC["EOC_BIOKIN_COMBAT_DANCE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_combat_dance") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 8)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_combat_dance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_combat_dance") * 12) + 40) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_combat_dance") * 59) + 200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_COMBAT_DANCE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility")
    end

    EOC["EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 5)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_enhance_mobility"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_enhance_mobility") * 45) + 300) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_enhance_mobility") * 120) + 900) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")
    end

    EOC["EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_guided_evolution") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "biokin_guided_evolution", false))
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_guided_evolution"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_guided_evolution") * 250) + 2700) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_guided_evolution") * 500) + 6750) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_HAMMERHAND_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "biokin_hammerhand")
    end

    EOC["EOC_BIOKIN_HAMMERHAND_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "biokin_hammerhand") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 5)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_hammerhand"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_hammerhand") * 450) + 1800) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_hammerhand") * 750) + 5400) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_HAMMERHAND_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_HARDENED_SKIN_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_armor_skin")
    end

    EOC["EOC_BIOKIN_HARDENED_SKIN_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_armor_skin") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 4)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_armor_skin"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_armor_skin") * 86) + 356) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_armor_skin") * 244) + 693) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_HARDENED_SKIN_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_HURRICANE_BLOWS_MOVE_CANCEL"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows")) or (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows_2"))
    end

    EOC["EOC_BIOKIN_HURRICANE_BLOWS_MOVE_CANCEL"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows")) or (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows_2")) then
        do local _eg = H.safe_id('effect', "effect_biokin_hurricane_blows"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_hurricane_blows_2"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    EOC["EOC_BIOKIN_LEARNING_GUIDED_EVOLUTION"] = function(ctx)
    return true
    end

    COND["EOC_BIOKIN_LOSES_GUIDED_EVOLUTION_BACKFIRE"] = function(ctx)
        return ("effect_biokin_guided_evolution_backfire" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_BIOKIN_LOSES_GUIDED_EVOLUTION_BACKFIRE"] = function(ctx)
    if "effect_biokin_guided_evolution_backfire" == (H.var_str("context", nil, ctx, "effect", "")) then
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 1, false) end
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_BIOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_BIOKIN_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_BIOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "BIOKINETIC", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "biokin_flexibility_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "biokin_adrenaline_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance")
    end

    EOC["EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 7)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_metabolism_enhance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 10, "-=")
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") * 250) + 2700) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") * 500) + 6750) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_OVERCOME_PAIN_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_overcome_pain")
    end

    EOC["EOC_BIOKIN_OVERCOME_PAIN_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_overcome_pain") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 1)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_overcome_pain"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") * 20) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "spell: biokin_overcome_pain") * 75) + 2100) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_OVERCOME_PAIN_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_biokin_overcome_pain_switcher = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "biokin_overcome_pain")
        if switch_val == 0 then
            H.eoc_add_effect(H.u(ctx), "effect_biokin_pkill_1", -1, nil, nil, nil)
        elseif switch_val == 4 then
            H.eoc_add_effect(H.u(ctx), "effect_biokin_pkill_2", -1, nil, nil, nil)
        elseif switch_val == 8 then
            H.eoc_add_effect(H.u(ctx), "effect_biokin_pkill_3", -1, nil, nil, nil)
        elseif switch_val == 12 then
            H.eoc_add_effect(H.u(ctx), "effect_biokin_pkill_4", -1, nil, nil, nil)
        elseif switch_val == 16 then
            H.eoc_add_effect(H.u(ctx), "effect_biokin_pkill_5", -1, nil, nil, nil)
        elseif switch_val == 20 then
            H.eoc_add_effect(H.u(ctx), "effect_biokin_pkill_6", -1, nil, nil, nil)
        end
    end
    return true
    end
    EOC["EOC_BIOKIN_OVERCOME_PAIN_SWITCHER"] = eoc_biokin_overcome_pain_switcher

    COND["EOC_BIOKIN_PERFECTED_MOTION_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_perfected_motion")
    end

    EOC["EOC_BIOKIN_PERFECTED_MOTION_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_perfected_motion") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 9)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_perfected_motion"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_perfected_motion") * 0.5) + 5) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_perfected_motion") * 1.1) + 30) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_PERFECTED_MOTION_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_physical")
    end

    EOC["EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_physical") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_physical_enhance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_physical_enhance") * 15) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_physical_enhance") * 90) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_REFLEX_ENHANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_reflex")
    end

    EOC["EOC_BIOKIN_REFLEX_ENHANCE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_reflex") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "biokin_reflex_enhance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_reflex_enhance") * 15) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_reflex_enhance") * 90) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_REFLEX_ENHANCE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_BIOKIN_REMOVE_BREATHE_SKIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_breathe_skin")
    end

    eoc_biokin_remove_breathe_skin = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_breathe_skin") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_biokin_breathe_skin"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_BREATHE_SKIN"] = eoc_biokin_remove_breathe_skin

    COND["EOC_BIOKIN_REMOVE_CLIMATE_CONTROL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_climate_control")
    end

    eoc_biokin_remove_climate_control = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_climate_control") then
        do local _eg = H.safe_id('effect', "effect_biokin_climate_control"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_CLIMATE_CONTROL"] = eoc_biokin_remove_climate_control

    COND["EOC_BIOKIN_REMOVE_COMBAT_DANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_combat_dance")
    end

    eoc_biokin_remove_combat_dance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_combat_dance") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_biokin_combat_dance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_COMBAT_DANCE"] = eoc_biokin_remove_combat_dance

    COND["EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility")
    end

    eoc_biokin_remove_enhance_mobility = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility") then
        do local g = H.safe_id('item', "biokin_enhance_mobility_item_1"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "biokin_enhance_mobility_item_2"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "biokin_enhance_mobility_item_3"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "biokin_enhance_mobility_item_4"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "biokin_enhance_mobility_item_5"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "biokin_enhance_mobility_item_6"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local _eg = H.safe_id('effect', "effect_biokin_enhance_mobility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY"] = eoc_biokin_remove_enhance_mobility

    COND["EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")
    end

    eoc_biokin_remove_guided_evolution = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_guided_evolution") then
        do local _eg = H.safe_id('effect', "effect_biokin_guided_evolution"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION"] = eoc_biokin_remove_guided_evolution

    COND["EOC_BIOKIN_REMOVE_HAMMERHAND"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_hammerhand")
    end

    eoc_biokin_remove_hammerhand = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_hammerhand") then
        do local g = H.safe_id('item', "biokin_hammerhand_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local _eg = H.safe_id('effect', "effect_biokin_hammerhand"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_HAMMERHAND"] = eoc_biokin_remove_hammerhand

    COND["EOC_BIOKIN_REMOVE_HARDENED_SKIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_armor_skin")
    end

    eoc_biokin_remove_hardened_skin = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_armor_skin") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_biokin_armor_skin"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_HARDENED_SKIN"] = eoc_biokin_remove_hardened_skin

    COND["EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance")
    end

    eoc_biokin_remove_metabolism_enhance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance") then
        do local _eg = H.safe_id('effect', "effect_biokin_metabolism_enhance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE"] = eoc_biokin_remove_metabolism_enhance

    COND["EOC_BIOKIN_REMOVE_OVERCOME_PAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_overcome_pain")
    end

    eoc_biokin_remove_overcome_pain = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_overcome_pain") then
        do local _eg = H.safe_id('effect', "effect_biokin_pkill_1"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_pkill_2"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_pkill_3"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_pkill_4"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_pkill_5"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_pkill_6"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_biokin_overcome_pain"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_OVERCOME_PAIN"] = eoc_biokin_remove_overcome_pain

    COND["EOC_BIOKIN_REMOVE_PERFECTED_MOTION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_perfected_motion")
    end

    eoc_biokin_remove_perfected_motion = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_perfected_motion") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_biokin_perfected_motion"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_PERFECTED_MOTION"] = eoc_biokin_remove_perfected_motion

    COND["EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_physical")
    end

    eoc_biokin_remove_physical_enhance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_physical") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_biokin_physical"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE"] = eoc_biokin_remove_physical_enhance

    COND["EOC_BIOKIN_REMOVE_REFLEX_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_reflex")
    end

    eoc_biokin_remove_reflex_enhance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_reflex") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_biokin_reflex"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_BIOKIN_REMOVE_REFLEX_ENHANCE"] = eoc_biokin_remove_reflex_enhance

    COND["EOC_BIOKIN_VITAMINOSIS_CALCIUM"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "calcium") <= (-100))
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_CALCIUM"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "calcium") <= (-100)) then
        do local _a, _v = H.u(ctx), "calcium"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 100; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(200 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 200; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _t = math.max(1, H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_CALCIUM", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_VITAMINOSIS_EXPERIENCE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and ((H.char_vitamin(H.u(ctx), "calcium") <= (-100)) or (H.char_vitamin(H.u(ctx), "iron") <= (-100)) or (H.char_vitamin(H.u(ctx), "vitC") <= (-100))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) > 50000)
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_EXPERIENCE"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and ((H.char_vitamin(H.u(ctx), "calcium") <= (-100)) or (H.char_vitamin(H.u(ctx), "iron") <= (-100)) or (H.char_vitamin(H.u(ctx), "vitC") <= (-100))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) > 50000) then
        if H.char_val_extra(H.u(ctx), "focus") >= 25 then
            H.set_char_val_extra(H.u(ctx), "focus", (services.random.native_int(0, H.round_half_away(10)) + 5), "-=")
        end
        do local _a, _sp = H.u(ctx), "biokin_vitaminosis"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        do local _t = math.max(1, H.rand_int(900 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 12), 1800 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 25))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_EXPERIENCE", nil) end end
        return true
    else
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        return false
    end
    end

    COND["EOC_BIOKIN_VITAMINOSIS_IRON"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "iron") <= (-100))
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_IRON"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "iron") <= (-100)) then
        do local _a, _v = H.u(ctx), "iron"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 100; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(200 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 200; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _t = math.max(1, H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_IRON", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_VITAMINOSIS_VITC"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "vitC") <= (-100))
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_VITC"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "vitC") <= (-100)) then
        do local _a, _v = H.u(ctx), "vitC"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 100; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(200 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 200; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _t = math.max(1, H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_VITC", nil) end end
        return true
    end
    return false
    end

    COND["EOC_NETHER_EFFECT_CHECK_BIOKIN_METABOLIC_INVERSION"] = function(ctx)
        return ("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_BIOKIN_METABOLIC_INVERSION"] = function(ctx)
    if ("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) then
        if services.random.native_probability(((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120), 0, 70) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 190) * 2.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 10) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your throat and stomach feel warm.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_biokinetic_inversion", (600 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    EOC["EOC_OBSIDIAN_RING_COMPUTER_BIOKINESIS_DIALOGUE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_BIOKINESIS_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_BIOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_biokinesis_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_BIOKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_BIOKINESIS_2"] = eoc_powers_in_nether_check_biokinesis_2

    COND["EOC_PSIONICS_BIOKINETIC_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) and ("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_biokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_BIOKINETIC_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) and ("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_biokinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_BREATHE_SKIN_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_breathe_skin"))
    end

    EOC["EOC_BIOKIN_BREATHE_SKIN_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_breathe_skin")) then
        services.messages.add(ctx:expand_text(services.translate("As you seal your lips, your chest still rises and falls.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_breathe_skin", -1, nil, nil, nil)
        do local _eg = H.safe_id('effect', "biokin_sealed_system"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_breathe_skin") * 36) + 180) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_breathe_skin") * 72) + 540) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_BREATH_SKIN_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_breathe_skin(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_CLIMATE_CONTROL_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_climate_control"))
    end

    EOC["EOC_BIOKIN_CLIMATE_CONTROL_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_climate_control")) then
        services.messages.add(ctx:expand_text(services.translate("You feel much more comfortable.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_climate_control", -1, nil, nil, nil)
        do local _eg = H.safe_id('effect', "biokin_sealed_system"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_climate_control") * 180) + 300) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_climate_control") * 360) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_CLIMATE_CONTROL_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_climate_control(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_COMBAT_DANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_combat_dance"))
    end

    EOC["EOC_BIOKIN_COMBAT_DANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_combat_dance")) then
        services.messages.add(ctx:expand_text(services.translate("A surge of power fills your body and you begin moving with terrible purpose!")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_combat_dance", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_combat_dance") * 12) + 40) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_combat_dance") * 59) + 200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_COMBAT_DANCE_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_combat_dance(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_ENHANCE_MOBILITY_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility"))
    end

    EOC["EOC_BIOKIN_ENHANCE_MOBILITY_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility")) then
        services.messages.add(ctx:expand_text(services.translate("Your gear doesn't seem to encumber you as much.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_enhance_mobility", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_enhance_mobility") * 45) + 300) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_enhance_mobility") * 120) + 900) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_enhance_mobility(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_GUIDED_EVOLUTION_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_guided_evolution"))
    end

    EOC["EOC_BIOKIN_GUIDED_EVOLUTION_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")) then
        services.messages.add(ctx:expand_text(services.translate("You begin targeting your future mutations.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_guided_evolution", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_guided_evolution") * 250) + 2700) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_guided_evolution") * 500) + 6750) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_guided_evolution(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_HAMMERHAND_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_hammerhand"))
    end

    EOC["EOC_BIOKIN_HAMMERHAND_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_hammerhand")) then
        services.messages.add(ctx:expand_text(services.translate("You flex your fingers.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_hammerhand", -1, nil, nil, nil)
        H.eoc_spawn_item(H.u(ctx), "biokin_hammerhand_item", 1, false, true, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_hammerhand") * 450) + 1800) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_hammerhand") * 750) + 5400) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_HAMMERHAND_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_hammerhand(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_HARDENED_SKIN_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_armor_skin"))
    end

    EOC["EOC_BIOKIN_HARDENED_SKIN_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_armor_skin")) then
        services.messages.add(ctx:expand_text(services.translate("Your skin itches slightly and takes on a waxy appearance.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_armor_skin", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_armor_skin") * 86) + 356) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_armor_skin") * 244) + 693) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_HARDENED_SKIN_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_hardened_skin(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_METABOLISM_ENHANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance"))
    end

    EOC["EOC_BIOKIN_METABOLISM_ENHANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance")) then
        services.messages.add(ctx:expand_text(services.translate("You supercharge your metabolism.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_metabolism_enhance", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") * 250) + 2700) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") * 500) + 6750) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_metabolism_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_PAIN_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_overcome_pain"))
    end

    EOC["EOC_BIOKIN_PAIN_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_overcome_pain")) then
        services.messages.add(ctx:expand_text(services.translate("You breathe deeply and your pain lessens.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_biokin_overcome_pain", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_biokin_overcome_pain_switcher(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") * 20) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") * 75) + 2100) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_OVERCOME_PAIN_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_overcome_pain(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_PERFECTED_MOTION_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_perfected_motion"))
    end

    EOC["EOC_BIOKIN_PERFECTED_MOTION_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_perfected_motion")) then
        services.messages.add(ctx:expand_text(services.translate("The world around you slows down to a crawl")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_perfected_motion", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_perfected_motion") * 0.5) + 5) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_perfected_motion") * 1.1) + 30) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_PERFECTED_MOTION_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_perfected_motion(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PERFECTED_MOTION_WATER_RUN_CONTINUANCE"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", ""))))) == true
    end

    eoc_perfected_motion_water_run_continuance = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", "")))) then
        services.messages.add(ctx:expand_text(services.translate("You are moving too slowly and fall into the water.")), "bad")
        eoc_biokin_remove_perfected_motion(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_PERFECTED_MOTION_WATER_RUN_CONTINUANCE"] = eoc_perfected_motion_water_run_continuance

    COND["EOC_BIOKIN_PHYSICAL_ENHANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_physical"))
    end

    EOC["EOC_BIOKIN_PHYSICAL_ENHANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_physical")) then
        services.messages.add(ctx:expand_text(services.translate("You enhance your physical prowess.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_physical", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_physical_enhance") * 15) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_physical_enhance") * 90) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_physical_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BIOKIN_REFLEX_ENHANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_biokin_reflex"))
    end

    EOC["EOC_BIOKIN_REFLEX_ENHANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_biokin_reflex")) then
        services.messages.add(ctx:expand_text(services.translate("You enhance your speed and sensory prowess.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_biokin_reflex", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_reflex_enhance") * 15) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_reflex_enhance") * 90) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_REFLEX_ENHANCE_DRAIN", nil) end end
        return true
    else
        eoc_biokin_remove_reflex_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_BIOKIN_VITAMINOSIS"] = function(ctx)
    do local _g = H.safe_id('activity', "ACT_BIOKIN_VITAMINOSIS_MEDITATE"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 144000))) end end
    H.eoc_add_effect(H.u(ctx), "effect_biokin_vitaminosis", 144000, nil, nil, nil)
    do local _t = math.max(1, H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_CALCIUM", nil) end end
    do local _t = math.max(1, H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_IRON", nil) end end
    do local _t = math.max(1, H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_VITC", nil) end end
    do local _t = math.max(1, H.rand_int(120 + (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2), 300 + (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT", nil) end end
    do local _t = math.max(1, H.rand_int(900 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 12), 1800 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 25))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_EXPERIENCE", nil) end end
    return true
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_BIOKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) and ("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_BIOKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) and ("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_biokinesis_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PERFECTED_MOTION_WATER_RUN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_perfected_motion")
    end

    EOC["EOC_PERFECTED_MOTION_WATER_RUN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_perfected_motion") then
        eoc_perfected_motion_water_run_continuance(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
