-- Domain EOC handlers: MindOverMatter / eoc_telepathy
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_powers_in_nether_check_telepathy_2
    local eoc_telepath_mesmerize_2
    local eoc_telepath_morale_modify_monster_values_2
    local eoc_telepath_morale_modify_npc_values_2
    local eoc_telepath_primal_terror_attitude_2
    local eoc_telepath_remove_sense_minds
    local eoc_telepath_remove_telepathic_concentration
    local eoc_telepath_remove_telepathic_morale
    local eoc_telepath_remove_telepathic_shield
    local eoc_telepath_morale_modify_monster_values
    local eoc_telepath_morale_modify_npc_values
    local eoc_telepath_primal_terror_attitude
    local eoc_telepath_morale_initiate_self
    local eoc_telepath_morale_initiate_npc_check

    COND["EOC_CONDITION_HAS_MIND"] = function(ctx)
        return (((not (H.npc(ctx) ~= nil and (H.safe_id('species', "PSI_NULL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PSI_NULL")).value == true))) and H.char_has_flag(H.npc(ctx), "HAS_MIND")) or ((not (H.npc(ctx) ~= nil and (H.safe_id('species', "PSI_NULL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PSI_NULL")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and H.char_has_flag(H.npc(ctx), "HUMAN")) or ((H.char_snap(H.npc(ctx)) or {}).npc == true)) and (not (H.has_effect(H.npc(ctx), "eff_monster_immune_to_telepathy"))) and (not (H.char_has_flag(H.npc(ctx), "TEEP_IMMUNE")))
    end

    EOC["EOC_CONDITION_HAS_MIND"] = function(ctx)
    if (((not (H.npc(ctx) ~= nil and (H.safe_id('species', "PSI_NULL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PSI_NULL")).value == true))) and H.char_has_flag(H.npc(ctx), "HAS_MIND")) or ((not (H.npc(ctx) ~= nil and (H.safe_id('species', "PSI_NULL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PSI_NULL")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and H.char_has_flag(H.npc(ctx), "HUMAN")) or ((H.char_snap(H.npc(ctx)) or {}).npc == true)) and (not (H.has_effect(H.npc(ctx), "eff_monster_immune_to_telepathy"))) and (not (H.char_has_flag(H.npc(ctx), "TEEP_IMMUNE"))) then
        return true
    end
    return false
    end

    COND["EOC_MOM_PSYCHIC_VAMPIRE_TELEPATHY"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "MOM_PSYCHIC_VAMPIRE") == 1) and ((ctx:get_number("success") or 0) == H.global_var_num("true")) and ("telepathic_blast" == (H.var_str("context", nil, ctx, "spell", "")))
    end

    EOC["EOC_MOM_PSYCHIC_VAMPIRE_TELEPATHY"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "MOM_PSYCHIC_VAMPIRE") == 1) and ((ctx:get_number("success") or 0) == H.global_var_num("true")) and ("telepathic_blast" == (H.var_str("context", nil, ctx, "spell", ""))) then
        H.set_char_val_extra(H.u(ctx), "focus", (services.random.native_int(0, H.round_half_away(2)) + 1), "+=")
        return true
    end
    return false
    end

    COND["EOC_MONSTER_APPLY_OBSCURITY"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD"))) and (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.has_effect(H.u(ctx), "eff_monster_immune_to_telepathy")))
    end

    EOC["EOC_MONSTER_APPLY_OBSCURITY"] = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD"))) and (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.has_effect(H.u(ctx), "eff_monster_immune_to_telepathy"))) then
        H.set_var("actor", H.npc(ctx), ctx, "power_obscurity_duration", services.random.native_float(205, 835))
        H.eoc_add_effect(H.u(ctx), "telepathic_ignorance", H.var_num(H.npc(ctx), "power_obscurity_duration"), nil, nil, nil)
        H.eoc_add_effect(H.npc(ctx), "telepathic_ignorance_self", H.var_num(H.npc(ctx), "power_obscurity_duration"), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_TELEPATHY_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPATHY"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_telepathy_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPATHY"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_TELEPATHY_2"] = eoc_powers_in_nether_check_telepathy_2

    COND["EOC_PSIONICS_TELEPATH_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "TELEPATH") == 1) and ("TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_telepathy").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_TELEPATH_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPATH") == 1) and ("TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_telepathy").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "nightmares", ((1800 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "disrupted_sleep", ((1800 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_RESET_TELEPATHIC_STEALING_TIMER"] = function(ctx)
        return H.global_var_num("telepathically_stole_recently") >= 1
    end

    EOC["EOC_RESET_TELEPATHIC_STEALING_TIMER"] = function(ctx)
    if H.global_var_num("telepathically_stole_recently") >= 1 then
        H.set_var("global", nil, ctx, "telepathically_stole_recently", 0)
        return true
    end
    return false
    end

    COND["EOC_TEEP_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "TELEPATH") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPATHY"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_TEEP_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "TELEPATH") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPATHY"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPATH", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_shield_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_mind_sense_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_morale_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_mesmerize_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_blast_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_animal_mind_control_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_invisibility_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telepathic_blast_radius_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_CONCENTRATION_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepathic_learning_bonus")
    end

    EOC["EOC_TELEPATH_CONCENTRATION_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepathic_learning_bonus") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_concentration", false))
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telepathic_concentration"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telepathic_concentration") * 132) + 560) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telepathic_concentration") * 605) + 1033) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_CONCENTRATION_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEPATH_MESMERISM_REMOVAL_CHARACTER"] = function(ctx)
        return (H.has_effect(H.u(ctx), "psi_stunned")) and (H.has_effect(H.u(ctx), "effect_telepath_mesmerize_tracker"))
    end

    EOC["EOC_TELEPATH_MESMERISM_REMOVAL_CHARACTER"] = function(ctx)
    if (H.has_effect(H.u(ctx), "psi_stunned")) and (H.has_effect(H.u(ctx), "effect_telepath_mesmerize_tracker")) then
        do local _eg = H.safe_id('effect', "effect_telepath_mesmerize_tracker"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "psi_stunned"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_MESMERISM_REMOVAL_MONSTER"] = function(ctx)
        return (H.has_effect(H.u(ctx), "psi_stunned")) and (H.has_effect(H.u(ctx), "effect_telepath_mesmerize_tracker"))
    end

    EOC["EOC_TELEPATH_MESMERISM_REMOVAL_MONSTER"] = function(ctx)
    if (H.has_effect(H.u(ctx), "psi_stunned")) and (H.has_effect(H.u(ctx), "effect_telepath_mesmerize_tracker")) then
        do local _eg = H.safe_id('effect', "effect_telepath_mesmerize_tracker"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "psi_stunned"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_MESMERIZE_2"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    eoc_telepath_mesmerize_2 = function(ctx)
    if H.u(ctx) ~= nil then
        if not (services.random.native_probability(((math.min(((((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) + (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0)), 30) + (services.random.native_int(0, H.round_half_away(9)) + 1)) + (services.random.native_int(0, H.round_half_away(9)) + 1)), (40))) then
            H.eoc_add_effect(H.u(ctx), "psi_stunned", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_telepath_mesmerize_tracker", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You mesmerize your target and they stand in a daze.")), "good")
        else
            services.messages.add(ctx:expand_text(services.translate("Your target resists the mesmerism!")), "bad")
        end
        return true
    else
        if services.random.native_probability((1), (2)) and ((H.u(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MIGO")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true))) then
            H.eoc_add_effect(H.u(ctx), "psi_stunned", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_telepath_mesmerize_tracker", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You mesmerize the alien creature and it stands in a daze.")), "good")
        else
            services.messages.add(ctx:expand_text(services.translate("Your target resists the mesmerism!")), "bad")
        end
        if services.random.native_probability((19), (20)) and (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) then
            H.eoc_add_effect(H.u(ctx), "psi_stunned", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_telepath_mesmerize_tracker", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You mesmerize the feral human and they stand in a daze.")), "good")
        else
            services.messages.add(ctx:expand_text(services.translate("Your target resists the mesmerism!")), "bad")
        end
        if (not (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER")).value == true))) then
            H.eoc_add_effect(H.u(ctx), "psi_stunned", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_telepath_mesmerize_tracker", H.var_num(H.u(ctx), "telepath_mesmerism_duration"), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You mesmerize your target and they stand in a daze.")), "good")
        end
        return false
    end
    end
    EOC["EOC_TELEPATH_MESMERIZE_2"] = eoc_telepath_mesmerize_2

    COND["EOC_TELEPATH_MORALE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepathic_morale")
    end

    EOC["EOC_TELEPATH_MORALE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepathic_morale") then
        if H.char_spell_level(H.u(ctx), "telepathic_morale") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_morale", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_morale_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "telepathic_morale") >= 1 then
            do local _a, _sp = H.u(ctx), "telepathic_morale"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "telepathic_morale_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _g = H.safe_id('morale', "morale_telepathy"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 1) + 10) * H._jm_psionic_power_modifiers(ctx))), 35, { duration = services.time.duration_from_turns(math.floor(services.random.native_float(((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 381) + 981) * H._jm_psionic_power_modifiers(ctx)), (((H.char_spell_level(H.u(ctx), "telepathic_morale") * 899) + 2520) * H._jm_psionic_power_modifiers(ctx))))), decay_start = services.time.duration_from_turns(math.floor((services.random.native_float(((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 381) + 981) * H._jm_psionic_power_modifiers(ctx)), (((H.char_spell_level(H.u(ctx), "telepathic_morale") * 899) + 2520) * H._jm_psionic_power_modifiers(ctx))) / 2))) }) end end
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 381) + 981) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 899) + 2520) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_MORALE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEPATH_MORALE_MODIFY_MONSTER_VALUES_2"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor"))
    end

    eoc_telepath_morale_modify_monster_values_2 = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) then
        H.set_char_val_extra(H.u(ctx), "anger", (H.var_num(H.u(ctx), "mood_stabilized_power_level") * 5), "-=")
        services.messages.add(ctx:expand_text(services.translate("You reach in and, with a deft touch, sooth your target's negative emotions.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_telepath_mood_stabilization_attitude_modified", 300, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You attempt to edit the target's mood, but your powers slam into a smooth, unyielding barrier and slide off.")), "bad")
        return false
    end
    end
    EOC["EOC_TELEPATH_MORALE_MODIFY_MONSTER_VALUES_2"] = eoc_telepath_morale_modify_monster_values_2

    COND["EOC_TELEPATH_MORALE_MODIFY_NPC_VALUES_2"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor"))
    end

    eoc_telepath_morale_modify_npc_values_2 = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) then
        H.npc_mood_write(H.npc(ctx), "fear", math.max((-10), (H.npc_mood_read(H.npc(ctx), "fear") - (H.var_num(H.u(ctx), "mood_stabilized_power_level") / 2))), "=")
        H.npc_mood_write(H.npc(ctx), "anger", math.max((-10), (H.npc_mood_read(H.npc(ctx), "anger") - (H.var_num(H.u(ctx), "mood_stabilized_power_level") / 2))), "=")
        H.npc_mood_write(H.npc(ctx), "trust", math.min(20, (H.npc_mood_read(H.npc(ctx), "trust") + (H.var_num(H.u(ctx), "mood_stabilized_power_level") / 4))), "=")
        services.messages.add(ctx:expand_text(services.translate("You reach in and, with a deft touch, sooth your target's negative emotions.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_telepath_mood_stabilization_attitude_modified", 43200, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You attempt to edit the target's mood, but your powers slam into a smooth, unyielding barrier and slide off.")), "bad")
        return false
    end
    end
    EOC["EOC_TELEPATH_MORALE_MODIFY_NPC_VALUES_2"] = eoc_telepath_morale_modify_npc_values_2

    COND["EOC_TELEPATH_NETWORK_ALLY_CHECK"] = function(ctx)
        return services.npcs.count_allies(false) >= (1)
    end

    EOC["EOC_TELEPATH_NETWORK_ALLY_CHECK"] = function(ctx)
    if services.npcs.count_allies(false) >= (1) then
        H.eoc_cast_spell(H.u(ctx), "telepathic_network_real", false, { hit_self = true, message = ctx:expand_text(services.translate("You now have an instinctive awareness of your allies, and they of you.")) })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("With no nearby allies, there is no one to network with.")), "bad")
        return false
    end
    end

    COND["EOC_TELEPATH_OBSCURITY_REMOVAL_CHARACTER"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_TELEPATH_OBSCURITY_REMOVAL_CHARACTER"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.has_effect(H.u(ctx), "telepathic_ignorance")) and (H.has_effect(H.npc(ctx), "telepathic_ignorance_self")) then
            do local _eg = H.safe_id('effect', "telepathic_ignorance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_OBSCURITY_REMOVAL_MONSTER"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_TELEPATH_OBSCURITY_REMOVAL_MONSTER"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.has_effect(H.u(ctx), "telepathic_ignorance")) and (H.has_effect(H.npc(ctx), "telepathic_ignorance_self")) then
            do local _eg = H.safe_id('effect', "telepathic_ignorance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_PRIMAL_TERROR_ATTITUDE_2"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).npc == true
    end

    eoc_telepath_primal_terror_attitude_2 = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).npc == true then
        H.npc_mood_write(H.npc(ctx), "fear", (H.var_num(H.u(ctx), "telepathy_power_level") / 2), "+=")
        H.eoc_add_effect(H.u(ctx), "effect_telepath_primal_terror_attitude_modified", 3600, nil, nil, nil)
        return true
    else
        H.set_char_val_extra(H.u(ctx), "morale", (H.var_num(H.u(ctx), "telepathy_power_level") * 5), "-=")
        H.eoc_add_effect(H.u(ctx), "effect_telepath_primal_terror_attitude_modified", 3600, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_TELEPATH_PRIMAL_TERROR_ATTITUDE_2"] = eoc_telepath_primal_terror_attitude_2

    COND["EOC_TELEPATH_REMOVE_SENSE_MINDS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepath_sense_minds")
    end

    eoc_telepath_remove_sense_minds = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepath_sense_minds") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telepath_sense_minds"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPATH_REMOVE_SENSE_MINDS"] = eoc_telepath_remove_sense_minds

    COND["EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepathic_learning_bonus")
    end

    eoc_telepath_remove_telepathic_concentration = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepathic_learning_bonus") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telepathic_learning_bonus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION"] = eoc_telepath_remove_telepathic_concentration

    COND["EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepathic_morale")
    end

    eoc_telepath_remove_telepathic_morale = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepathic_morale") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telepathic_morale"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE"] = eoc_telepath_remove_telepathic_morale

    COND["EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")
    end

    eoc_telepath_remove_telepathic_shield = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepathic_psi_armor") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telepathic_psi_armor"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD"] = eoc_telepath_remove_telepathic_shield

    COND["EOC_TELEPATH_SENSE_MINDS_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepath_sense_minds")
    end

    EOC["EOC_TELEPATH_SENSE_MINDS_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepath_sense_minds") then
        if H.char_spell_level(H.u(ctx), "telepathic_mind_sense") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_mind_sense", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_mind_sense_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "telepathic_mind_sense") >= 1 then
            do local _a, _sp = H.u(ctx), "telepathic_mind_sense"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "telepathic_mind_sense_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "telepathic_mind_sense") + H.char_spell_level(H.u(ctx), "telepathic_mind_sense_knack")) * 26) + 90) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "telepathic_mind_sense") + H.char_spell_level(H.u(ctx), "telepathic_mind_sense_knack")) * 131) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_SENSE_MINDS_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEPATH_SHIELD_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")
    end

    EOC["EOC_TELEPATH_SHIELD_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telepathic_psi_armor") then
        if H.char_spell_level(H.u(ctx), "telepathic_shield") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_shield", false))
        else
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "telepathic_shield_knack", false))
        end
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "telepathic_shield") >= 1 then
            do local _a, _sp = H.u(ctx), "telepathic_shield"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "telepathic_shield_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) * 15) + 180) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) * 36) + 720) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_SHIELD_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_TELEPATHY"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TELEPATH") == 1) and ("TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_TELEPATHY"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPATH") == 1) and ("TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_telepathy_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_MESMERIZE"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and ((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) >= (H.char_spell_level(H.npc(ctx), "telepathic_mesmerize") + H.char_spell_level(H.npc(ctx), "telepathic_mesmerize_knack"))))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)))
    end

    EOC["EOC_TELEPATH_MESMERIZE"] = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and ((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) >= (H.char_spell_level(H.npc(ctx), "telepathic_mesmerize") + H.char_spell_level(H.npc(ctx), "telepathic_mesmerize_knack"))))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true))) then
        H.set_var("actor", H.u(ctx), ctx, "telepathy_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "telepathy_mesmer_power_level", (H.char_spell_level(H.npc(ctx), "telepathic_mesmerize") + H.char_spell_level(H.npc(ctx), "telepathic_mesmerize_knack")))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_telepathy_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "telepath_mesmerism_duration", services.random.native_float(((((H.var_num(H.u(ctx), "telepathy_mesmer_power_level") * 2) + 8) * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling")), ((((H.var_num(H.u(ctx), "telepathy_mesmer_power_level") * 5) + 20) * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling"))))
        eoc_telepath_mesmerize_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_MORALE_MODIFY_MONSTER_VALUES"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepath_mood_stabilization_attitude_modified"))
    end

    eoc_telepath_morale_modify_monster_values = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepath_mood_stabilization_attitude_modified")) then
        eoc_telepath_morale_modify_monster_values_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_TELEPATH_MORALE_MODIFY_MONSTER_VALUES"] = eoc_telepath_morale_modify_monster_values

    COND["EOC_TELEPATH_MORALE_MODIFY_NPC_VALUES"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepath_mood_stabilization_attitude_modified"))
    end

    eoc_telepath_morale_modify_npc_values = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepath_mood_stabilization_attitude_modified")) then
        eoc_telepath_morale_modify_npc_values_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't want to risk affecting the target's mind too quickly, and withdraw.")), "neutral")
        return false
    end
    end
    EOC["EOC_TELEPATH_MORALE_MODIFY_NPC_VALUES"] = eoc_telepath_morale_modify_npc_values

    COND["EOC_TELEPATH_PRIMAL_TERROR_ATTITUDE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepath_primal_terror_attitude_modified"))
    end

    eoc_telepath_primal_terror_attitude = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepath_primal_terror_attitude_modified")) then
        eoc_telepath_primal_terror_attitude_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_TELEPATH_PRIMAL_TERROR_ATTITUDE"] = eoc_telepath_primal_terror_attitude

    COND["EOC_TELEPATH_CONCENTRATION_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepathic_learning_bonus"))
    end

    EOC["EOC_TELEPATH_CONCENTRATION_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepathic_learning_bonus")) then
        services.messages.add(ctx:expand_text(services.translate("Your vision narrows to what is directly in front of you as you concentrate.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telepathic_learning_bonus", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telepathic_concentration") * 132) + 560) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telepathic_concentration") * 605) + 1033) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_CONCENTRATION_DRAIN", nil) end end
        return true
    else
        eoc_telepath_remove_telepathic_concentration(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPATH_MORALE_INITIATE_SELF"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepathic_morale"))
    end

    eoc_telepath_morale_initiate_self = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepathic_morale")) then
        services.messages.add(ctx:expand_text(services.translate("You begin to edit out your discouraging thoughts.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telepathic_morale", -1, nil, nil, nil)
        do local _g = H.safe_id('morale', "morale_telepathy"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 1) + 10) * H._jm_psionic_power_modifiers(ctx))), 35, { duration = services.time.duration_from_turns(math.floor(services.random.native_float(((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 381) + 981) * H._jm_psionic_power_modifiers(ctx)), (((H.char_spell_level(H.u(ctx), "telepathic_morale") * 899) + 2520) * H._jm_psionic_power_modifiers(ctx))))), decay_start = services.time.duration_from_turns(math.floor((services.random.native_float(((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 381) + 981) * H._jm_psionic_power_modifiers(ctx)), (((H.char_spell_level(H.u(ctx), "telepathic_morale") * 899) + 2520) * H._jm_psionic_power_modifiers(ctx))) / 2))) }) end end
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 381) + 981) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) * 899) + 2520) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_MORALE_DRAIN", nil) end end
        return true
    else
        eoc_telepath_remove_telepathic_morale(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_TELEPATH_MORALE_INITIATE_SELF"] = eoc_telepath_morale_initiate_self

    COND["EOC_TELEPATH_SENSE_MINDS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepath_sense_minds"))
    end

    EOC["EOC_TELEPATH_SENSE_MINDS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepath_sense_minds")) then
        services.messages.add(ctx:expand_text(services.translate("You reach out with your powers, looking for nearby minds.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telepath_sense_minds", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "telepathic_mind_sense") + H.char_spell_level(H.u(ctx), "telepathic_mind_sense_knack")) * 26) + 90) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "telepathic_mind_sense") + H.char_spell_level(H.u(ctx), "telepathic_mind_sense_knack")) * 131) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_SENSE_MINDS_DRAIN", nil) end end
        return true
    else
        eoc_telepath_remove_sense_minds(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPATH_SHIELD_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor"))
    end

    EOC["EOC_TELEPATH_SHIELD_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) then
        services.messages.add(ctx:expand_text(services.translate("You begin shielding your thoughts.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telepathic_psi_armor", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) * 15) + 180) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) * 36) + 720) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPATH_SHIELD_DRAIN", nil) end end
        return true
    else
        eoc_telepath_remove_telepathic_shield(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPATH_MORALE_INITIATE_NPC_CHECK"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).npc == true
    end

    eoc_telepath_morale_initiate_npc_check = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).npc == true then
        H.set_var("actor", H.u(ctx), ctx, "telepathy_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "telepathy_power_level", (H.char_spell_level(H.npc(ctx), "telepathic_morale") + H.char_spell_level(H.npc(ctx), "telepathic_morale_knack")))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_telepathy_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "mood_stabilized_power_level", ((H.var_num(H.u(ctx), "telepathy_power_level") * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling")))
        eoc_telepath_morale_modify_npc_values(H.sub_ctx(ctx))
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "telepathy_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "telepathy_power_level", (H.char_spell_level(H.npc(ctx), "telepathic_morale") + H.char_spell_level(H.npc(ctx), "telepathic_morale_knack")))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_telepathy_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "mood_stabilized_power_level", ((H.var_num(H.u(ctx), "telepathy_power_level") * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling")))
        eoc_telepath_morale_modify_monster_values(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_TELEPATH_MORALE_INITIATE_NPC_CHECK"] = eoc_telepath_morale_initiate_npc_check

    COND["EOC_TELEPATH_PRIMAL_TERROR"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and ((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) >= H.char_spell_level(H.npc(ctx), "telepathic_fear")))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)))
    end

    EOC["EOC_TELEPATH_PRIMAL_TERROR"] = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and ((H.char_spell_level(H.u(ctx), "telepathic_shield") + H.char_spell_level(H.u(ctx), "telepathic_shield_knack")) >= H.char_spell_level(H.npc(ctx), "telepathic_fear")))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD") and (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true))) then
        H.set_var("actor", H.u(ctx), ctx, "telepathy_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "telepathy_power_level", H.char_spell_level(H.npc(ctx), "telepathic_fear"))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_telepathy_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.eoc_add_effect(H.u(ctx), "psi_stunned", services.random.native_float((((((H.var_num(H.u(ctx), "telepathy_power_level") * 0.25) * 6) / ((H.var_num(H.u(ctx), "telepathy_power_level") * 0.25) + 3)) * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling")), (((((H.var_num(H.u(ctx), "telepathy_power_level") * 0.25) * 10) / ((H.var_num(H.u(ctx), "telepathy_power_level") * 0.25) + 3)) * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling"))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telepathic_primal_terror", services.random.native_float(((((H.var_num(H.u(ctx), "telepathy_power_level") * 0.75) + 2) * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling")), ((((H.var_num(H.u(ctx), "telepathy_power_level") * 1.75) + 5) * H.var_num(H.u(ctx), "telepathy_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telepathy_scaling"))), nil, nil, nil)
        eoc_telepath_primal_terror_attitude(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPATH_MORALE_INITIATE"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).avatar == true
    end

    EOC["EOC_TELEPATH_MORALE_INITIATE"] = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).avatar == true then
        eoc_telepath_morale_initiate_self(H.sub_ctx(ctx))
        return true
    else
        eoc_telepath_morale_initiate_npc_check(H.sub_ctx(ctx))
        return false
    end
    end

end
