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
        return (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_TELEKINESIS")) == true
    end

    eoc_powers_in_nether_check_telekinesis_2 = function(ctx)
        return E.check_nether_matrix_crystal(ctx, "MATRIX_CRYSTAL_TELEKINESIS")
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
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_levitation", spell = "telekinetic_levitation", difficulty = 7, low_mult = 0.75, low_base = 1, high_mult = 2, high_base = 5, drain_eoc = "eoc:EOC_TELEKIN_LEVITATION_DRAIN" })
    end

    COND["EOC_TELEKIN_LIFTING_FIELD_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field")
    end

    EOC["EOC_TELEKIN_LIFTING_FIELD_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_lifting_field", spell = "telekinetic_lifting_field", difficulty = 4, low_mult = 93, low_base = 494, high_mult = 259, high_base = 1674, drain_eoc = "eoc:EOC_TELEKIN_LIFTING_FIELD_DRAIN" })
    end

    COND["EOC_TELEKIN_LIFTING_FIELD_SWITCHER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field")
    end

    eoc_telekin_lifting_field_switcher = function(ctx)
    if H.has_effect(H.u(ctx), "effect_telekinetic_lifting_field") then
        do
            local switch_val = H.char_spell_level(H.u(ctx), "telekinetic_lifting_field")
            if switch_val == 1 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_1")
            elseif switch_val == 2 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_2")
            elseif switch_val == 3 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_3")
            elseif switch_val == 4 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_4")
            elseif switch_val == 5 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_5")
            elseif switch_val == 6 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_6")
            elseif switch_val == 7 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_7")
            elseif switch_val == 8 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_8")
            elseif switch_val == 9 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_9")
            elseif switch_val == 10 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_10")
            elseif switch_val == 11 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_11")
            elseif switch_val == 12 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_12")
            elseif switch_val == 13 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_13")
            elseif switch_val == 14 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_14")
            elseif switch_val == 15 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_15")
            elseif switch_val == 16 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_16")
            elseif switch_val == 17 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_17")
            elseif switch_val == 18 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_18")
            elseif switch_val == 19 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_19")
            elseif switch_val == 20 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_20")
            elseif switch_val == 21 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_21")
            elseif switch_val == 22 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_22")
            elseif switch_val == 23 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_23")
            elseif switch_val == 24 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_24")
            elseif switch_val == 25 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_25")
            elseif switch_val == 26 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_26")
            elseif switch_val == 27 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_27")
            elseif switch_val == 28 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_28")
            elseif switch_val == 29 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_29")
            elseif switch_val == 30 then
                H.grant_mutation(H.u(ctx), "TELEKINETIC_LIFTER_30")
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
        return (((H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_TELEKINESIS"))) == true
    end

    EOC["EOC_TELEKIN_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "TELEKINETIC") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and (H.wielded_has_flag(H.u(ctx), "MATRIX_CRYSTAL_TELEKINESIS")) then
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
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_momentum", spell = "telekinetic_momentum", difficulty = 3, low_mult = 10, low_base = 90, high_mult = 20, high_base = 600, drain_eoc = "eoc:EOC_TELEKIN_MOMENTUM_DRAIN" })
    end

    COND["EOC_TELEKIN_REMOVE_JACKING_TOOL"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift")
    end

    eoc_telekin_remove_jacking_tool = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_telekinetic_vehicle_lift", message = "You let the vehicle settle gently to the ground.", message_type = "bad", remove_items = { "telekin_lifting_jack_1", "telekin_lifting_jack_2", "telekin_lifting_jack_3", "telekin_lifting_jack_4", "telekin_lifting_jack_5", "telekin_lifting_jack_6", "telekin_lifting_jack_7", "telekin_lifting_jack_8", "telekin_lifting_jack_9", "telekin_lifting_jack_10", "telekin_lifting_jack_11", "telekin_lifting_jack_12", "telekin_lifting_jack_13", "telekin_lifting_jack_14", "telekin_lifting_jack_15", "telekin_lifting_jack_16", "telekin_lifting_jack_17", "telekin_lifting_jack_18", "telekin_lifting_jack_19", "telekin_lifting_jack_20" } })
    end
    EOC["EOC_TELEKIN_REMOVE_JACKING_TOOL"] = eoc_telekin_remove_jacking_tool

    COND["EOC_TELEKIN_REMOVE_LEVITATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_levitation")
    end

    eoc_telekin_remove_levitation = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_telekinetic_levitation", maintenance = 2 })
    end
    EOC["EOC_TELEKIN_REMOVE_LEVITATION"] = eoc_telekin_remove_levitation

    COND["EOC_TELEKIN_REMOVE_MOMENTUM"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_momentum")
    end

    eoc_telekin_remove_momentum = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_telekinetic_momentum" })
    end
    EOC["EOC_TELEKIN_REMOVE_MOMENTUM"] = eoc_telekin_remove_momentum

    COND["EOC_TELEKIN_REMOVE_SHIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_armor")
    end

    eoc_telekin_remove_shield = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_telekinetic_armor" })
    end
    EOC["EOC_TELEKIN_REMOVE_SHIELD"] = eoc_telekin_remove_shield

    COND["EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_strength")
    end

    eoc_telekin_remove_telekinetic_strength = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_telekinetic_strength" })
    end
    EOC["EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH"] = eoc_telekin_remove_telekinetic_strength

    COND["EOC_TELEKIN_REMOVE_WATER_WALKING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_water_walking")
    end

    eoc_telekin_remove_water_walking = function(ctx)
        return E.end_channeled_power(ctx, { effect = "effect_telekinetic_water_walking", maintenance = 2 })
    end
    EOC["EOC_TELEKIN_REMOVE_WATER_WALKING"] = eoc_telekin_remove_water_walking

    COND["EOC_TELEKIN_SHIELD_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_armor")
    end

    EOC["EOC_TELEKIN_SHIELD_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_armor", spell = "telekinetic_shield", difficulty = 6, low_mult = 15, low_base = 90, high_mult = 25, high_base = 900, drain_eoc = "eoc:EOC_TELEKIN_SHIELD_DRAIN" })
    end

    COND["EOC_TELEKIN_STRENGTH_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_strength")
    end

    EOC["EOC_TELEKIN_STRENGTH_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_strength", spell = "telekinetic_strength", difficulty = 5, low_mult = 30, low_base = 180, high_mult = 60, high_base = 1800, drain_eoc = "eoc:EOC_TELEKIN_STRENGTH_DRAIN" })
    end

    COND["EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_telekinetic_vehicle_lift")
    end

    EOC["EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN"] = function(ctx)
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_vehicle_lift", spell = "telekinetic_vehicle_lift", difficulty = 6, low_mult = 180, low_base = 600, high_mult = 360, high_base = 1200, drain_eoc = "eoc:EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN" })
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
        return E.maintain_channeled_power(ctx, { effect = "effect_telekinetic_water_walking", spell = "telekinetic_water_walk", difficulty = 4, low_mult = 8, low_base = 15, high_mult = 26, high_base = 75, drain_eoc = "eoc:EOC_TELEKIN_WATER_WALKING_DRAIN" })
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
        H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_TELEKINETIC_FAR_HAND_SELECTOR_PULL", label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Pull a set of items to you.")), hotkey = "1", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_TELEKINETIC_FAR_HAND_SELECTOR_PUSH", label = ctx:expand_text(services.translate("Push")), description = ctx:expand_text(services.translate("Push a set of items away from you.")), hotkey = "2", show_disabled = true })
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
                H.creature_cast_spell(H.npc(ctx), "telekinetic_force_shove_real", { target = H.get_tripoint_var("context", nil, ctx, "loc") })
                eoc_telekinetic_push_down_checker(H.sub_ctx(ctx))
            else
                if (H.char_snap(H.npc(ctx)) or {}).avatar == true then
                    services.messages.add(ctx:expand_text(services.translate("You hurl your target.")), "good")
                    eoc_telekinetic_push_direction_picker(H.sub_ctx(ctx))
                else
                    H.creature_cast_spell(H.npc(ctx), "telekinetic_force_shove_real", { target = H.get_tripoint_var("context", nil, ctx, "loc") })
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
        H.remove_effect(H.u(ctx), "effect_telekinetic_lifting_field")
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
        return E.start_channeled_power(ctx, { effect = "effect_telekinetic_levitation", message = "You begin floating a hand's breadth above the ground.", maintenance = 2, spell = "telekinetic_levitation", low_mult = 0.75, low_base = 1, high_mult = 2, high_base = 5, drain_eoc = "eoc:EOC_TELEKIN_LEVITATION_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_telekinetic_momentum", message = "The air around you feels more yielding.", spell = "telekinetic_momentum", low_mult = 10, low_base = 90, high_mult = 20, high_base = 600, drain_eoc = "eoc:EOC_TELEKIN_MOMENTUM_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_telekinetic_armor", message = "The air around you shimmers slightly.", spell = "telekinetic_shield", low_mult = 15, low_base = 90, high_mult = 25, high_base = 900, drain_eoc = "eoc:EOC_TELEKIN_SHIELD_DRAIN" })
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
        return E.start_channeled_power(ctx, { effect = "effect_telekinetic_strength", message = "You concentrate and prepare to lift something heavy.", spell = "telekinetic_strength", low_mult = 15, low_base = 30, high_mult = 30, high_base = 120, drain_eoc = "eoc:EOC_TELEKIN_STRENGTH_DRAIN" })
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
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift") * 180) + 600) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_vehicle_lift") * 360) + 1200) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN")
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
        return E.start_channeled_power(ctx, { effect = "effect_telekinetic_water_walking", message = "Your steps feel very light on the ground.", maintenance = 2, spell = "telekinetic_water_walk", low_mult = 8, low_base = 15, high_mult = 26, high_base = 75, drain_eoc = "eoc:EOC_TELEKIN_WATER_WALKING_DRAIN" })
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
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "telekinetic_lifting_field") * 93) + 494) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "telekinetic_lifting_field") * 259) + 1674) * H._jm_psionic_power_modifiers(ctx)), "eoc:EOC_TELEKIN_LIFTING_FIELD_DRAIN")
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
            H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH", label = ctx:expand_text(services.translate("Shove")), description = ctx:expand_text(services.translate("Shove a target in a particular direction.")), hotkey = "1", show_disabled = true })
            H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL", label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Grab a target and pull them towards you.")), hotkey = "2", show_disabled = true })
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
        H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PUSH", label = ctx:expand_text(services.translate("Shove")), description = ctx:expand_text(services.translate("Shove a target in a particular direction.")), hotkey = "1", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_TELEKINETIC_FORCE_SHOVE_SELECTOR_PULL", label = ctx:expand_text(services.translate("Pull")), description = ctx:expand_text(services.translate("Pull something toward you.")), hotkey = "2", show_disabled = true })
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
