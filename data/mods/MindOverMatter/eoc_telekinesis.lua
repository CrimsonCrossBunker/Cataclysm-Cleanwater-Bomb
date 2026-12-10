-- Domain EOC handlers: MindOverMatter / eoc_telekinesis
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_powers_in_nether_check_telekinesis_2
    local eoc_telekinetic_push_direction_picker
    local eoc_telekinetic_push_down_checker
    local eoc_telekin_lifting_field_switcher
    local eoc_telekin_lifting_field_switcher_remove
    local eoc_telekin_remove_jacking_tool
    local eoc_telekin_remove_levitation
    local eoc_telekin_remove_momentum
    local eoc_telekin_remove_shield
    local eoc_telekin_remove_telekinetic_strength
    local eoc_telekin_remove_water_walking
    local eoc_telekin_summon_jacking_tool_switcher
    local eoc_telekinetic_throw_weight_handler
    local eoc_telekin_remove_lifting_field

    COND["EOC_AEA_TELEKIN_WAVE_TARGETS"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_AEA_TELEKIN_WAVE_TARGETS"] = function(ctx)
    if ctx:has_speaker() then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("context", nil, ctx, "push_nearby_enemies_power_level", 8)
        H.set_var("context", nil, ctx, "telekinesis_weight_ratio", 55)
        H.set_var("context", nil, ctx, "weight_ratio", ((((ctx:get_number("push_nearby_enemies_power_level") or 0) * (ctx:get_number("telekinesis_weight_ratio") or 0)) + ((ctx:get_number("telekinesis_weight_ratio") or 0) / 2)) / (H.creature_weight(H.u(ctx)) / 1000000)))
        H.set_var("context", nil, ctx, "telekinesis_shove_spell_level", H.clamp_num((((ctx:get_number("weight_ratio") or 0) - 1) * 1.5), 0, 20))
        if services.random.native_probability(((ctx:get_number("weight_ratio") or 0) * 1000), (1000)) then
            H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        end
        if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor((ctx:get_number("telekinesis_shove_spell_level") or 0)), stun = 2, dam_mult = math.floor((1 + ((ctx:get_number("telekinesis_shove_spell_level") or 0) * 0.4))), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
        return true
    end
    return false
    end

    COND["EOC_AMALGAMATION_TELEKINETIC_SHIELDER_APPLICATION"] = function(ctx)
        return H.species_nearby(H.u(ctx), { "ZOMBIE", "FERAL" }, 25, nil) > 0
    end

    EOC["EOC_AMALGAMATION_TELEKINETIC_SHIELDER_APPLICATION"] = function(ctx)
    if H.species_nearby(H.u(ctx), { "ZOMBIE", "FERAL" }, 25, nil) > 0 then
        H.eoc_cast_spell(H.u(ctx), "amalgamation_telekinetic_shielder_shield_other_spell_self_casting", false, { hit_self = true })
        H.eoc_add_effect(H.npc(ctx), "effect_amalgamation_telekinetic_shielder_counter", 60, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_TELEKINESIS_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_telekinesis_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_TELEKINESIS_2"] = eoc_powers_in_nether_check_telekinesis_2

    COND["EOC_PSIONICS_TELEKINETIC_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) and ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_telekinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_TELEKINETIC_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) and ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_telekinesis").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telekin_overload", ((15 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    EOC["EOC_TELEKINETIC_FAR_HAND_SELECTOR_PULL"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "telekinetic_item_pull_real", false, { targeted = true })
    return true
    end

    EOC["EOC_TELEKINETIC_FAR_HAND_SELECTOR_PUSH"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "telekinetic_item_push_real", false, { targeted = true })
    return true
    end

    eoc_telekinetic_push_direction_picker = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "u_pos", nil, nil, nil, nil, nil, false, true, {  }, {  })
    services.messages.add(ctx:expand_text(services.translate("Select direction.")), "neutral")
    do local c, r = H.get_tripoint_var("context", nil, ctx, "u_pos"), H.get_tripoint_var("context", nil, ctx, "push_direction_incorrect"); if c and r then local mp = services.coords.tripoint_abs_ms(2*(c.x or 0)-(r.x or 0), 2*(c.y or 0)-(r.y or 0), c.z or 0); H.set_var("context", nil, ctx, "push_direction_correct", mp) end end
    if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor(H.var_num(H.u(ctx), "telekinesis_shove_spell_level")), stun = 1, dam_mult = math.floor((1 + (H.var_num(H.u(ctx), "telekinesis_shove_spell_level") * 0.4))), direction = H.get_tripoint_var("context", nil, ctx, "push_direction_correct") }) end
    return true
    end
    EOC["EOC_TELEKINETIC_PUSH_DIRECTION_PICKER"] = eoc_telekinetic_push_direction_picker

    COND["EOC_TELEKINETIC_PUSH_DOWN_CHECKER"] = function(ctx)
        return (services.random.native_probability((H.var_num(H.u(ctx), "weight_ratio") * 1000), (1000))) == true
    end

    eoc_telekinetic_push_down_checker = function(ctx)
    if services.random.native_probability((H.var_num(H.u(ctx), "weight_ratio") * 1000), (1000)) then
        H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You shove your target off their feet.")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You attempt to shove your target but they are too heavy!")), "bad")
        return false
    end
    end
    EOC["EOC_TELEKINETIC_PUSH_DOWN_CHECKER"] = eoc_telekinetic_push_down_checker

    COND["EOC_TELEKIN_LEVITATION_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_levitation")
    end

    EOC["EOC_TELEKIN_LEVITATION_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_levitation") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 7)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_levitation"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_levitation") * 0.75) + 1) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_levitation") * 2) + 5) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_LEVITATION_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEKIN_LIFTING_FIELD_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field")
    end

    EOC["EOC_TELEKIN_LIFTING_FIELD_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 4)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_lifting_field"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_lifting_field") * 93) + 494) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_lifting_field") * 259) + 1674) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_LIFTING_FIELD_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEKIN_LIFTING_FIELD_SWITCHER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field")
    end

    eoc_telekin_lifting_field_switcher = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field") then
        do
            local switch_val = H.char_spell_level(H.u(ctx), "telekinetic_lifting_field")
            if switch_val == 1 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_1"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 2 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_2"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 3 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_3"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 4 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_4"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 5 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_5"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 6 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_6"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 7 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_7"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 8 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_8"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 9 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_9"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 10 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_10"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 11 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_11"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 12 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_12"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 13 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_13"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 14 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_14"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 15 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_15"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 16 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_16"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 17 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_17"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 18 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_18"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 19 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_19"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 20 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_20"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 21 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_21"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 22 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_22"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 23 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_23"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 24 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_24"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 25 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_25"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 26 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_26"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 27 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_27"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 28 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_28"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 29 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_29"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            elseif switch_val == 30 then
                do local _g = H.safe_id('mutation', "TELEKINETIC_LIFTER_30"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_LIFTING_FIELD_SWITCHER"] = eoc_telekin_lifting_field_switcher

    COND["EOC_TELEKIN_LIFTING_FIELD_SWITCHER_REMOVE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1
    end

    eoc_telekin_lifting_field_switcher_remove = function(ctx)
    if H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1 then
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_30")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_29")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_28")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_27")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_26")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_25")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_24")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_23")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_22")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_21")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_20")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_19")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_18")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_17")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_16")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_15")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_14")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_13")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_12")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_11")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_10")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_9")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_8")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_7")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_6")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_5")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_4")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_3")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_2")
        H.lose_trait(H.u(ctx), "TELEKINETIC_LIFTER_1")
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_LIFTING_FIELD_SWITCHER_REMOVE"] = eoc_telekin_lifting_field_switcher_remove

    COND["EOC_TELEKIN_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_TELEKIN_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEKINESIS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEKINETIC", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telekinetic_pull_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telekinetic_push_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telekinetic_slam_down_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "telekinetic_wave_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_TELEKIN_MOMENTUM_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_momentum")
    end

    EOC["EOC_TELEKIN_MOMENTUM_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_momentum") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 3)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_momentum"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_momentum") * 10) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_momentum") * 20) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_MOMENTUM_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEKIN_REMOVE_JACKING_TOOL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift")
    end

    eoc_telekin_remove_jacking_tool = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift") then
        services.messages.add(ctx:expand_text(services.translate("You let the vehicle settle gently to the ground.")), "bad")
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local g = H.safe_id('item', "telekin_lifting_jack_1"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_2"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_3"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_4"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_5"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_6"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_7"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_8"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_9"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_10"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_11"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_12"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_13"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_14"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_15"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_16"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_17"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_18"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_19"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "telekin_lifting_jack_20"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local _eg = H.safe_id('effect', "effect_telekinetic_vehicle_lift"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_JACKING_TOOL"] = eoc_telekin_remove_jacking_tool

    COND["EOC_TELEKIN_REMOVE_LEVITATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_levitation")
    end

    eoc_telekin_remove_levitation = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_levitation") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telekinetic_levitation"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_LEVITATION"] = eoc_telekin_remove_levitation

    COND["EOC_TELEKIN_REMOVE_MOMENTUM"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_momentum")
    end

    eoc_telekin_remove_momentum = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_momentum") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telekinetic_momentum"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_MOMENTUM"] = eoc_telekin_remove_momentum

    COND["EOC_TELEKIN_REMOVE_SHIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_armor")
    end

    eoc_telekin_remove_shield = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_armor") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telekinetic_armor"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_SHIELD"] = eoc_telekin_remove_shield

    COND["EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_strength")
    end

    eoc_telekin_remove_telekinetic_strength = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_strength") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telekinetic_strength"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH"] = eoc_telekin_remove_telekinetic_strength

    COND["EOC_TELEKIN_REMOVE_WATER_WALKING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_water_walking")
    end

    eoc_telekin_remove_water_walking = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_water_walking") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_telekinetic_water_walking"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_WATER_WALKING"] = eoc_telekin_remove_water_walking

    COND["EOC_TELEKIN_SHIELD_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_armor")
    end

    EOC["EOC_TELEKIN_SHIELD_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_armor") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_shield"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_shield") * 15) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_shield") * 25) + 900) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_SHIELD_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEKIN_STRENGTH_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_strength")
    end

    EOC["EOC_TELEKIN_STRENGTH_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_strength") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 5)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_strength"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_strength") * 30) + 180) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_strength") * 60) + 1800) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_STRENGTH_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift")
    end

    EOC["EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_vehicle_lift"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift") * 180) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift") * 360) + 1200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_telekin_summon_jacking_tool_switcher = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift")
        if switch_val == 1 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_1", 1, false, true, nil)
        elseif switch_val == 2 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_2", 1, false, true, nil)
        elseif switch_val == 3 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_3", 1, false, true, nil)
        elseif switch_val == 4 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_4", 1, false, true, nil)
        elseif switch_val == 5 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_5", 1, false, true, nil)
        elseif switch_val == 6 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_6", 1, false, true, nil)
        elseif switch_val == 7 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_7", 1, false, true, nil)
        elseif switch_val == 8 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_8", 1, false, true, nil)
        elseif switch_val == 9 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_9", 1, false, true, nil)
        elseif switch_val == 10 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_10", 1, false, true, nil)
        elseif switch_val == 11 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_11", 1, false, true, nil)
        elseif switch_val == 12 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_12", 1, false, true, nil)
        elseif switch_val == 13 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_13", 1, false, true, nil)
        elseif switch_val == 14 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_14", 1, false, true, nil)
        elseif switch_val == 15 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_15", 1, false, true, nil)
        elseif switch_val == 16 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_16", 1, false, true, nil)
        elseif switch_val == 17 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_17", 1, false, true, nil)
        elseif switch_val == 18 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_18", 1, false, true, nil)
        elseif switch_val == 19 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_19", 1, false, true, nil)
        elseif switch_val == 20 then
            H.eoc_spawn_item(H.u(ctx), "telekin_lifting_jack_20", 1, false, true, nil)
        end
    end
    return true
    end
    EOC["EOC_TELEKIN_SUMMON_JACKING_TOOL_SWITCHER"] = eoc_telekin_summon_jacking_tool_switcher

    COND["EOC_TELEKIN_WATER_WALKING_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_water_walking")
    end

    EOC["EOC_TELEKIN_WATER_WALKING_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_water_walking") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 4)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "telekinetic_water_walk"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_water_walk") * 8) + 15) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_water_walk") * 26) + 75) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_WATER_WALKING_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEKIN_WAVE_TARGETS"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_TELEKIN_WAVE_TARGETS"] = function(ctx)
    if ctx:has_speaker() then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", (H.char_spell_level(H.npc(ctx), "telekinetic_wave") + H.char_spell_level(H.npc(ctx), "telekinetic_wave_knack")))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_telekinesis_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_weight_ratio", 55)
        H.set_var("actor", H.u(ctx), ctx, "weight_ratio", (((((H.var_num(H.u(ctx), "telekinesis_power_level") * H.var_num(H.u(ctx), "telekinesis_weight_ratio")) * H.var_num(H.u(ctx), "telekinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telekinesis_scaling")) + (H.var_num(H.u(ctx), "telekinesis_weight_ratio") / 2)) / (H.creature_weight(H.u(ctx)) / 1000000)))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_shove_spell_level", H.clamp_num(((H.var_num(H.u(ctx), "weight_ratio") - 1) * 2), 0, 30))
        if services.random.native_probability((H.var_num(H.u(ctx), "weight_ratio") * 1000), (1000)) then
            H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        end
        if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor(H.var_num(H.u(ctx), "telekinesis_shove_spell_level")), stun = 2, dam_mult = math.floor((1 + (H.var_num(H.u(ctx), "telekinesis_shove_spell_level") * 0.4))), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_TELEKINESIS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) and ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_TELEKINESIS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) and ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_telekinesis_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_TELEKINETIC_FAR_HAND_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_TELEKINETIC_FAR_HAND_SELECTOR_PULL"] == nil or E.cond["EOC_TELEKINETIC_FAR_HAND_SELECTOR_PULL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Pull a set of items to you.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEKINETIC_FAR_HAND_SELECTOR_PULL" end end
        do local _en = (E.cond["EOC_TELEKINETIC_FAR_HAND_SELECTOR_PUSH"] == nil or E.cond["EOC_TELEKINETIC_FAR_HAND_SELECTOR_PUSH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Push")), description = ctx:expand_text(services.translate("Push a set of items away from you.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEKINETIC_FAR_HAND_SELECTOR_PUSH" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_TELEKINETIC_THROW_WEIGHT_HANDLER"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "TELEKIN_PUSH_PULL_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TELEKIN_SHIELD")))
    end

    eoc_telekinetic_throw_weight_handler = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "TELEKIN_PUSH_PULL_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TELEKIN_SHIELD"))) then
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_telekinesis_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        H.set_var("actor", H.u(ctx), ctx, "weight_ratio", (((((H.var_num(H.u(ctx), "telekinesis_power_level") * H.var_num(H.u(ctx), "telekinesis_weight_ratio")) * H.var_num(H.u(ctx), "telekinesis_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_telekinesis_scaling")) + (H.var_num(H.u(ctx), "telekinesis_weight_ratio") / 2)) / (H.creature_weight(H.u(ctx)) / 1000000)))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_shove_spell_level", H.clamp_num(((H.var_num(H.u(ctx), "weight_ratio") - 1) * 2), 0, 30))
        services.messages.add(ctx:expand_text(services.translate("The weight ratio is <u_val:weight_ratio>.")), "debug")
        services.messages.add(ctx:expand_text(services.translate("The effective spell level is <u_val:telekinesis_shove_spell_level>.")), "debug")
        H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
        if H.var_num(H.u(ctx), "telekinesis_shove_spell_level") < 1 then
            eoc_telekinetic_push_down_checker(H.sub_ctx(ctx))
        else
            if H.var_num(H.u(ctx), "telekinesis_push_pull_selector") == (-1) then
                H.set_var("actor", H.u(ctx), ctx, "telekinesis_shove_spell_level", (H.var_num(H.u(ctx), "telekinesis_shove_spell_level")) * (H.var_num(H.u(ctx), "telekinesis_push_pull_selector")))
                services.messages.add(ctx:expand_text(services.translate("The effective spell level for pulling is <u_val:telekinesis_shove_spell_level>.")), "debug")
                H.set_var("actor", H.npc(ctx), ctx, "telekinesis_shove_spell_level", H.var_num(H.u(ctx), "telekinesis_shove_spell_level"))
                do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "telekinetic_force_shove_real", (cs and cs.kind == 'monster'), { target = H.get_tripoint_var("context", nil, ctx, "loc") }) end end
                eoc_telekinetic_push_down_checker(H.sub_ctx(ctx))
            else
                if (H.char_snap(H.npc(ctx)) or {}).avatar == true then
                    services.messages.add(ctx:expand_text(services.translate("You hurl your target.")), "good")
                    eoc_telekinetic_push_direction_picker(H.sub_ctx(ctx))
                else
                    do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "telekinetic_force_shove_real", (cs and cs.kind == 'monster'), { target = H.get_tripoint_var("context", nil, ctx, "loc") }) end end
                    eoc_telekinetic_push_down_checker(H.sub_ctx(ctx))
                end
            end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You can't get a hold of the target!")), "bad")
        return false
    end
    end
    EOC["EOC_TELEKINETIC_THROW_WEIGHT_HANDLER"] = eoc_telekinetic_throw_weight_handler

    COND["EOC_TELEKIN_REMOVE_LIFTING_FIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field")
    end

    eoc_telekin_remove_lifting_field = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        eoc_telekin_lifting_field_switcher_remove(H.sub_ctx(ctx))
        do local _eg = H.safe_id('effect', "effect_telekinetic_lifting_field"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEKIN_REMOVE_LIFTING_FIELD"] = eoc_telekin_remove_lifting_field

    COND["EOC_TELEKIN_LEVITATION_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_levitation"))
    end

    EOC["EOC_TELEKIN_LEVITATION_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_levitation")) then
        services.messages.add(ctx:expand_text(services.translate("You begin floating a hand's breadth above the ground.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_levitation", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_levitation") * 0.75) + 1) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_levitation") * 2) + 5) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_LEVITATION_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_levitation(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEKIN_MOMENTUM_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_momentum"))
    end

    EOC["EOC_TELEKIN_MOMENTUM_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_momentum")) then
        services.messages.add(ctx:expand_text(services.translate("The air around you feels more yielding.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_momentum", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_momentum") * 10) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_momentum") * 20) + 600) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_MOMENTUM_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_momentum(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEKIN_SHIELD_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_armor"))
    end

    EOC["EOC_TELEKIN_SHIELD_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_armor")) then
        services.messages.add(ctx:expand_text(services.translate("The air around you shimmers slightly.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_armor", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_shield") * 15) + 90) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_shield") * 25) + 900) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_SHIELD_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_shield(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEKIN_STRENGTH_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_strength"))
    end

    EOC["EOC_TELEKIN_STRENGTH_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_strength")) then
        services.messages.add(ctx:expand_text(services.translate("You concentrate and prepare to lift something heavy.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_strength", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_strength") * 15) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_strength") * 30) + 120) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_STRENGTH_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_telekinetic_strength(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEKIN_SUMMON_JACKING_TOOL_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift"))
    end

    EOC["EOC_TELEKIN_SUMMON_JACKING_TOOL_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift")) then
        services.messages.add(ctx:expand_text(services.translate("You ready yourself to lift a car just enough to work on it.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_vehicle_lift", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_telekin_summon_jacking_tool_switcher(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift") * 180) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift") * 360) + 1200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_jacking_tool(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEKIN_WATER_WALKING"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_water_walking"))
    end

    EOC["EOC_TELEKIN_WATER_WALKING"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_water_walking")) then
        services.messages.add(ctx:expand_text(services.translate("Your steps feel very light on the ground.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_water_walking", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_water_walk") * 8) + 15) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_water_walk") * 26) + 75) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_WATER_WALKING_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_water_walking(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_push_pull_selector", (-1))
    eoc_telekinetic_throw_weight_handler(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_push_pull_selector", 1)
    eoc_telekinetic_throw_weight_handler(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_TELEKIN_LIFTING_FIELD_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field"))
    end

    EOC["EOC_TELEKIN_LIFTING_FIELD_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field")) then
        services.messages.add(ctx:expand_text(services.translate("You prepare to hover an item close to hand.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_telekinetic_lifting_field", -1, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_telekin_lifting_field_switcher(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_lifting_field") * 93) + 494) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_lifting_field") * 259) + 1674) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEKIN_LIFTING_FIELD_DRAIN", nil) end end
        return true
    else
        eoc_telekin_remove_lifting_field(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR"] = function(ctx)
        return (H.char_snap(H.npc(ctx)) or {}).avatar == true
    end

    EOC["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR"] = function(ctx)
    if (H.char_snap(H.npc(ctx)) or {}).avatar == true then
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", (H.char_spell_level(H.npc(ctx), "telekinetic_push") + H.char_spell_level(H.npc(ctx), "telekinetic_push_knack")))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_weight_ratio", 25)
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"] == nil or E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Shove")), description = ctx:expand_text(services.translate("Shove a target in a particular direction.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH" end end
            do local _en = (E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"] == nil or E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Grab a target and pull them towards you.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", (H.char_spell_level(H.npc(ctx), "telekinetic_push") + H.char_spell_level(H.npc(ctx), "telekinetic_push_knack")))
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_weight_ratio", 25)
        H.set_var("actor", H.u(ctx), ctx, "telekinesis_push_pull_selector", 1)
        eoc_telekinetic_throw_weight_handler(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_TELEKINETIC_MOVE_LARGE_WEIGHT_SELECTOR"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_power_level", H.char_spell_level(H.npc(ctx), "telekinetic_move_large_weight"))
    H.set_var("actor", H.u(ctx), ctx, "telekinesis_weight_ratio", 150)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"] == nil or E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Shove")), description = ctx:expand_text(services.translate("Shove a target in a particular direction.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH" end end
        do local _en = (E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"] == nil or E.cond["EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Pull something toward you.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL" end end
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
