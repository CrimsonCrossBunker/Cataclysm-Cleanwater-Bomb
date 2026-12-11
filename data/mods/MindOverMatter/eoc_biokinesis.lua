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
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_breathe_skin", spell = "biokin_breathe_skin", difficulty = 2, low_mult = 36, low_base = 180, high_mult = 72, high_base = 540, drain_eoc = "eoc:EOC_BIOKIN_BREATH_SKIN_DRAIN" })
    end

    EOC["EOC_BIOKIN_CHANGE_APPEARANCE"] = function(ctx)
    if H.npc(ctx) then services.npcs.grooming.open_style(H.npc(ctx), 'hair') end
    if H.npc(ctx) then services.npcs.grooming.open_style(H.npc(ctx), 'beard') end
    H.activate_item_action(H.npc(ctx), H.u(ctx), "change_appearance")
    return true
    end

    COND["EOC_BIOKIN_CLIMATE_CONTROL_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_climate_control")
    end

    EOC["EOC_BIOKIN_CLIMATE_CONTROL_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_climate_control", spell = "biokin_climate_control", difficulty = 4, low_mult = 180, low_base = 300, high_mult = 360, high_base = 600, drain_eoc = "eoc:EOC_BIOKIN_CLIMATE_CONTROL_DRAIN" })
    end

    COND["EOC_BIOKIN_COMBAT_DANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_combat_dance")
    end

    EOC["EOC_BIOKIN_COMBAT_DANCE_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_combat_dance", spell = "biokin_combat_dance", difficulty = 8, low_mult = 12, low_base = 40, high_mult = 59, high_base = 200, drain_eoc = "eoc:EOC_BIOKIN_COMBAT_DANCE_DRAIN" })
    end

    COND["EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility")
    end

    EOC["EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_enhance_mobility", spell = "biokin_enhance_mobility", difficulty = 5, low_mult = 45, low_base = 300, high_mult = 120, high_base = 900, drain_eoc = "eoc:EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN" })
    end

    COND["EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")
    end

    EOC["EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_guided_evolution", spell = "biokin_guided_evolution", low_mult = 250, low_base = 2700, high_mult = 500, high_base = 6750, drain_eoc = "eoc:EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN" })
    end

    COND["EOC_BIOKIN_HAMMERHAND_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "biokin_hammerhand")
    end

    EOC["EOC_BIOKIN_HAMMERHAND_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "biokin_hammerhand", spell = "biokin_hammerhand", difficulty = 5, low_mult = 450, low_base = 1800, high_mult = 750, high_base = 5400, drain_eoc = "eoc:EOC_BIOKIN_HAMMERHAND_DRAIN" })
    end

    COND["EOC_BIOKIN_HARDENED_SKIN_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_armor_skin")
    end

    EOC["EOC_BIOKIN_HARDENED_SKIN_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_armor_skin", spell = "biokin_armor_skin", difficulty = 4, low_mult = 86, low_base = 356, high_mult = 244, high_base = 693, drain_eoc = "eoc:EOC_BIOKIN_HARDENED_SKIN_DRAIN" })
    end

    COND["EOC_BIOKIN_HURRICANE_BLOWS_MOVE_CANCEL"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows")) or (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows_2"))
    end

    EOC["EOC_BIOKIN_HURRICANE_BLOWS_MOVE_CANCEL"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows")) or (H.has_effect(H.u(ctx), "effect_biokin_hurricane_blows_2")) then
        H.remove_effect(H.u(ctx), "effect_biokin_hurricane_blows")
        H.remove_effect(H.u(ctx), "effect_biokin_hurricane_blows_2")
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
        return (((H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_BIOKINESIS"))) == true
    end

    EOC["EOC_BIOKIN_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "BIOKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_BIOKINESIS")) then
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
        H.adjust_spell_exp(H.u(ctx), "biokin_metabolism_enhance", H._jm_psionic_power_experience_formula(ctx), "+=")
        H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 10, "-=")
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") * 250) + 2700) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") * 500) + 6750) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN")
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
        H.adjust_spell_exp(H.u(ctx), "biokin_overcome_pain", H._jm_psionic_power_experience_formula(ctx), "+=")
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") * 20) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "spell: biokin_overcome_pain") * 75) + 2100) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_BIOKIN_OVERCOME_PAIN_DRAIN")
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
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_perfected_motion", spell = "biokin_perfected_motion", difficulty = 9, low_mult = 0.5, low_base = 5, high_mult = 1.1, high_base = 30, drain_eoc = "eoc:EOC_BIOKIN_PERFECTED_MOTION_DRAIN" })
    end

    COND["EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_physical")
    end

    EOC["EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_physical", spell = "biokin_physical_enhance", difficulty = 2, low_mult = 15, low_base = 90, high_mult = 90, high_base = 450, drain_eoc = "eoc:EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN" })
    end

    COND["EOC_BIOKIN_REFLEX_ENHANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_reflex")
    end

    EOC["EOC_BIOKIN_REFLEX_ENHANCE_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_biokin_reflex", spell = "biokin_reflex_enhance", difficulty = 6, low_mult = 15, low_base = 90, high_mult = 90, high_base = 450, drain_eoc = "eoc:EOC_BIOKIN_REFLEX_ENHANCE_DRAIN" })
    end

    COND["EOC_BIOKIN_REMOVE_BREATHE_SKIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_breathe_skin")
    end

    eoc_biokin_remove_breathe_skin = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_breathe_skin" })
    end
    EOC["EOC_BIOKIN_REMOVE_BREATHE_SKIN"] = eoc_biokin_remove_breathe_skin

    COND["EOC_BIOKIN_REMOVE_CLIMATE_CONTROL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_climate_control")
    end

    eoc_biokin_remove_climate_control = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_climate_control", remove_before_maintenance = true })
    end
    EOC["EOC_BIOKIN_REMOVE_CLIMATE_CONTROL"] = eoc_biokin_remove_climate_control

    COND["EOC_BIOKIN_REMOVE_COMBAT_DANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_combat_dance")
    end

    eoc_biokin_remove_combat_dance = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_combat_dance" })
    end
    EOC["EOC_BIOKIN_REMOVE_COMBAT_DANCE"] = eoc_biokin_remove_combat_dance

    COND["EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_enhance_mobility")
    end

    eoc_biokin_remove_enhance_mobility = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_enhance_mobility", remove_before_maintenance = true, remove_items = { "biokin_enhance_mobility_item_1", "biokin_enhance_mobility_item_2", "biokin_enhance_mobility_item_3", "biokin_enhance_mobility_item_4", "biokin_enhance_mobility_item_5", "biokin_enhance_mobility_item_6" } })
    end
    EOC["EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY"] = eoc_biokin_remove_enhance_mobility

    COND["EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")
    end

    eoc_biokin_remove_guided_evolution = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_guided_evolution", maintenance = 2, remove_before_maintenance = true })
    end
    EOC["EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION"] = eoc_biokin_remove_guided_evolution

    COND["EOC_BIOKIN_REMOVE_HAMMERHAND"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_hammerhand")
    end

    eoc_biokin_remove_hammerhand = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_hammerhand", remove_before_maintenance = true, remove_items = { "biokin_hammerhand_item" } })
    end
    EOC["EOC_BIOKIN_REMOVE_HAMMERHAND"] = eoc_biokin_remove_hammerhand

    COND["EOC_BIOKIN_REMOVE_HARDENED_SKIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_armor_skin")
    end

    eoc_biokin_remove_hardened_skin = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_armor_skin" })
    end
    EOC["EOC_BIOKIN_REMOVE_HARDENED_SKIN"] = eoc_biokin_remove_hardened_skin

    COND["EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_metabolism_enhance")
    end

    eoc_biokin_remove_metabolism_enhance = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_metabolism_enhance", remove_before_maintenance = true })
    end
    EOC["EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE"] = eoc_biokin_remove_metabolism_enhance

    COND["EOC_BIOKIN_REMOVE_OVERCOME_PAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_overcome_pain")
    end

    eoc_biokin_remove_overcome_pain = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_overcome_pain", remove_before_maintenance = true, remove_effects = { "effect_biokin_pkill_1", "effect_biokin_pkill_2", "effect_biokin_pkill_3", "effect_biokin_pkill_4", "effect_biokin_pkill_5", "effect_biokin_pkill_6", "effect_biokin_overcome_pain" } })
    end
    EOC["EOC_BIOKIN_REMOVE_OVERCOME_PAIN"] = eoc_biokin_remove_overcome_pain

    COND["EOC_BIOKIN_REMOVE_PERFECTED_MOTION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_perfected_motion")
    end

    eoc_biokin_remove_perfected_motion = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_perfected_motion", maintenance = 2 })
    end
    EOC["EOC_BIOKIN_REMOVE_PERFECTED_MOTION"] = eoc_biokin_remove_perfected_motion

    COND["EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_physical")
    end

    eoc_biokin_remove_physical_enhance = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_physical" })
    end
    EOC["EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE"] = eoc_biokin_remove_physical_enhance

    COND["EOC_BIOKIN_REMOVE_REFLEX_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_reflex")
    end

    eoc_biokin_remove_reflex_enhance = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_biokin_reflex" })
    end
    EOC["EOC_BIOKIN_REMOVE_REFLEX_ENHANCE"] = eoc_biokin_remove_reflex_enhance

    COND["EOC_BIOKIN_VITAMINOSIS_CALCIUM"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "calcium") <= (-100))
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_CALCIUM"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "calcium") <= (-100)) then
        H.adjust_vitamin(H.u(ctx), "calcium", 100, "+=")
        H.adjust_calories(H.u(ctx), 200, "-=", false)
        H.schedule_eoc(H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2)))), "eoc:EOC_BIOKIN_VITAMINOSIS_CALCIUM")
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
        H.adjust_spell_exp(H.u(ctx), "biokin_vitaminosis", H._jm_psionic_power_experience_formula(ctx), "+=")
        H.schedule_eoc(H.rand_int(900 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 12), 1800 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 25)), "eoc:EOC_BIOKIN_VITAMINOSIS_EXPERIENCE")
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
        H.adjust_vitamin(H.u(ctx), "iron", 100, "+=")
        H.adjust_calories(H.u(ctx), 200, "-=", false)
        H.schedule_eoc(H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2)))), "eoc:EOC_BIOKIN_VITAMINOSIS_IRON")
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_VITAMINOSIS_VITC"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "vitC") <= (-100))
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_VITC"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")) and (H.char_vitamin(H.u(ctx), "vitC") <= (-100)) then
        H.adjust_vitamin(H.u(ctx), "vitC", 100, "+=")
        H.adjust_calories(H.u(ctx), 200, "-=", false)
        H.schedule_eoc(H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2)))), "eoc:EOC_BIOKIN_VITAMINOSIS_VITC")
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
        return (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_BIOKINESIS")) == true
    end

    eoc_powers_in_nether_check_biokinesis_2 = function(ctx)
        return E.check_nether_matrix_crystal(ctx, "MATRIX_CRYSTAL_BIOKINESIS")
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_breathe_skin", message = "As you seal your lips, your chest still rises and falls.", remove_effect = "biokin_sealed_system", spell = "biokin_breathe_skin", low_mult = 36, low_base = 180, high_mult = 72, high_base = 540, drain_eoc = "eoc:EOC_BIOKIN_BREATH_SKIN_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_climate_control", message = "You feel much more comfortable.", remove_effect = "biokin_sealed_system", spell = "biokin_climate_control", low_mult = 180, low_base = 300, high_mult = 360, high_base = 600, drain_eoc = "eoc:EOC_BIOKIN_CLIMATE_CONTROL_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_combat_dance", message = "A surge of power fills your body and you begin moving with terrible purpose!", spell = "biokin_combat_dance", low_mult = 12, low_base = 40, high_mult = 59, high_base = 200, drain_eoc = "eoc:EOC_BIOKIN_COMBAT_DANCE_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_enhance_mobility", message = "Your gear doesn't seem to encumber you as much.", spell = "biokin_enhance_mobility", low_mult = 45, low_base = 300, high_mult = 120, high_base = 900, drain_eoc = "eoc:EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_guided_evolution", message = "You begin targeting your future mutations.", maintenance = 2, spell = "biokin_guided_evolution", low_mult = 250, low_base = 2700, high_mult = 500, high_base = 6750, drain_eoc = "eoc:EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_hammerhand", message = "You flex your fingers.", spawn_item = "biokin_hammerhand_item", spell = "biokin_hammerhand", low_mult = 450, low_base = 1800, high_mult = 750, high_base = 5400, drain_eoc = "eoc:EOC_BIOKIN_HAMMERHAND_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_armor_skin", message = "Your skin itches slightly and takes on a waxy appearance.", spell = "biokin_armor_skin", low_mult = 86, low_base = 356, high_mult = 244, high_base = 693, drain_eoc = "eoc:EOC_BIOKIN_HARDENED_SKIN_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_metabolism_enhance", message = "You supercharge your metabolism.", spell = "biokin_metabolism_enhance", low_mult = 250, low_base = 2700, high_mult = 500, high_base = 6750, drain_eoc = "eoc:EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN" })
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
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") * 20) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") * 75) + 2100) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_BIOKIN_OVERCOME_PAIN_DRAIN")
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_perfected_motion", message = "The world around you slows down to a crawl", maintenance = 2, spell = "biokin_perfected_motion", low_mult = 0.5, low_base = 5, high_mult = 1.1, high_base = 30, drain_eoc = "eoc:EOC_BIOKIN_PERFECTED_MOTION_DRAIN" })
    else
        eoc_biokin_remove_perfected_motion(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PERFECTED_MOTION_WATER_RUN_CONTINUANCE"] = function(ctx)
        return ((H.char_terrain_has_flag(H.u(ctx), "SWIMMABLE")) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", ""))))) == true
    end

    eoc_perfected_motion_water_run_continuance = function(ctx)
    if (H.char_terrain_has_flag(H.u(ctx), "SWIMMABLE")) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", "")))) then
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_physical", message = "You enhance your physical prowess.", spell = "biokin_physical_enhance", low_mult = 15, low_base = 90, high_mult = 90, high_base = 450, drain_eoc = "eoc:EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_biokin_reflex", message = "You enhance your speed and sensory prowess.", spell = "biokin_reflex_enhance", low_mult = 15, low_base = 90, high_mult = 90, high_base = 450, drain_eoc = "eoc:EOC_BIOKIN_REFLEX_ENHANCE_DRAIN" })
    else
        eoc_biokin_remove_reflex_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_BIOKIN_VITAMINOSIS"] = function(ctx)
    H.assign_activity(H.u(ctx), "ACT_BIOKIN_VITAMINOSIS_MEDITATE", 144000)
    H.eoc_add_effect(H.u(ctx), "effect_biokin_vitaminosis", 144000, nil, nil, nil)
    H.schedule_eoc(H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2)))), "eoc:EOC_BIOKIN_VITAMINOSIS_CALCIUM")
    H.schedule_eoc(H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2)))), "eoc:EOC_BIOKIN_VITAMINOSIS_IRON")
    H.schedule_eoc(H.rand_int(math.max(0, (120 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2))), math.max(0, (240 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2)))), "eoc:EOC_BIOKIN_VITAMINOSIS_VITC")
    H.schedule_eoc(H.rand_int(120 + (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2), 300 + (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 5)), "eoc:EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT")
    H.schedule_eoc(H.rand_int(900 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 12), 1800 - (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 25)), "eoc:EOC_BIOKIN_VITAMINOSIS_EXPERIENCE")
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
