-- Domain EOC handlers: Xedra_Evolved / eoc_lilin_werewolf
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_lilin_drain_ruach_increase_distance_fallback_2
    local eoc_lilin_incremental_speed_boost
    local eoc_lilin_mesmerize_target_2
    local eoc_lilin_plague_demon_proximity_plague
    local eoc_lilin_prevent_death_processing
    local eoc_lilin_ruach_drain_side_effects
    local eoc_lilin_ruach_drain_side_effects_dialogue
    local eoc_lilin_update_max_ruach_levels
    local eoc_lilin_ruach_drain_side_gain_sustenance
    local eoc_lilin_ruach_drain_self_2
    local eoc_check_to_summon_revenant_moon_dark_outside
    local eoc_lilin_ruach_drain_real

    COND["EOC_CONDITIONS_LILIN_DINOMOD_RUACH_DRAIN"] = function(ctx)
        return (H.u(ctx) ~= nil and (H.safe_id('species', "DINOSAUR") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "DINOSAUR")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))
    end

    EOC["EOC_CONDITIONS_LILIN_DINOMOD_RUACH_DRAIN"] = function(ctx)
    if (H.u(ctx) ~= nil and (H.safe_id('species', "DINOSAUR") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "DINOSAUR")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) then
        return true
    end
    return false
    end

    COND["EOC_CONDITIONS_LILIN_FANTASY_SPECIES_RUACH_DRAIN"] = function(ctx)
        return (H.u(ctx) ~= nil and (H.safe_id('species', "LIZARDFOLK") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "LIZARDFOLK")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "GOBLIN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "GOBLIN")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "GOBLIN_FORGE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "GOBLIN_FORGE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ORC") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ORC")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "OGRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "OGRE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RAVENFOLK") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RAVENFOLK")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "DWARF") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "DWARF")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ELF") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ELF")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "FEY") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FEY")).value == true))
    end

    EOC["EOC_CONDITIONS_LILIN_FANTASY_SPECIES_RUACH_DRAIN"] = function(ctx)
    if (H.u(ctx) ~= nil and (H.safe_id('species', "LIZARDFOLK") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "LIZARDFOLK")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "GOBLIN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "GOBLIN")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "GOBLIN_FORGE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "GOBLIN_FORGE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ORC") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ORC")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "OGRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "OGRE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RAVENFOLK") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RAVENFOLK")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "DWARF") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "DWARF")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ELF") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ELF")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "FEY") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FEY")).value == true)) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_LILIN_IN_CITY_ON_OMT_ENTER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1
    end

    EOC["EOC_CONDITION_CHECK_LILIN_IN_CITY_ON_OMT_ENTER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1 then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "check_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
        if (function() local p = H.get_tripoint_var("context", nil, ctx, "check_loc"); return p ~= nil and services.overmap.is_in_city(p) == true end)() then
            H.set_var("actor", H.u(ctx), ctx, "lilit_is_in_civilization", 1)
        else
            H.set_var("actor", H.u(ctx), ctx, "lilit_is_in_civilization", 0)
        end
        return true
    end
    return false
    end

    COND["EOC_DREAMS_OR_NIGHTMARES_VAMPS_AND_LILIN"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1
    end

    EOC["EOC_DREAMS_OR_NIGHTMARES_VAMPS_AND_LILIN"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1 then
        services.messages.add((services.snippets.native_random("undead_wake_up") or ''), "neutral")
        return true
    else
        services.messages.add((services.snippets.native_random("lilin_wake_up") or ''), "neutral")
        return false
    end
    end

    EOC["EOC_LILIN_AOE_DAZE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "lilin_aoe_daze_spell_real", false, nil)
    H.emit_sound_at(H.creature_pos(H.u(ctx)), 20, "alert", ctx:expand_text(services.translate("You let out a piercing cry!")), false)
    H.emit_sound_at(H.creature_pos(H.u(ctx)), 35, "alert", ctx:expand_text(services.translate("You let out a piercing cry!")), false)
    services.messages.add(ctx:expand_text(services.translate("You let out a piercing cry!")), "neutral")
    return true
    end

    COND["EOC_LILIN_AOE_LINE_DISEASE"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_LILIN_AOE_LINE_DISEASE"] = function(ctx)
    if ctx:has_speaker() then
        services.messages.add(ctx:expand_text(services.translate("You summon a wind filled with pestilence.")), "neutral")
        H.eoc_add_effect(H.u(ctx), "effect_lilin_supernatural_disease", H.rand_int(1 + ((((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 0.09) * ((H.char_has_trait(H.npc(ctx), "INFIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "DISIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)), 15 + ((((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 0.24) * ((H.char_has_trait(H.npc(ctx), "INFIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "DISIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1))), nil, nil, nil)
        return true
    end
    return false
    end

    EOC["EOC_LILIN_AVOID_SLEEP"] = function(ctx)
    H.set_char_val_extra(H.u(ctx), "sleepiness", services.random.native_float(200, 350), "-=")
    if (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) < 0 then
        H.set_char_val_extra(H.u(ctx), "sleepiness", 0, "=")
    end
    H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 0, "=")
    services.messages.add(ctx:expand_text(services.translate("As a cool breeze touches your skin, you feel much more awake.")), "good")
    return true
    end

    COND["EOC_LILIN_BLINDING_TARGET"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.var_num(H.npc(ctx), "lilit_is_in_civilization") == 0)) or (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true))
    end

    EOC["EOC_LILIN_BLINDING_TARGET"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.var_num(H.npc(ctx), "lilit_is_in_civilization") == 0)) or (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) then
        H.eoc_add_effect(H.u(ctx), "blind", services.random.native_float((((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 8) * (H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 0.03)) * (H.char_has_trait(H.npc(ctx), "THRESH_LILIN") + 1)), (((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 24) * (H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 0.075)) * (H.char_has_trait(H.npc(ctx), "THRESH_LILIN") + 1))), nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("<u_name>'s eyes film over with darkness.")), "good")
        return true
    else
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.var_num(H.npc(ctx), "lilit_is_in_civilization") == 1) then
            services.messages.add(ctx:expand_text(services.translate("You cannot call up the darkness outdoors in a city.")), "bad")
        end
        return false
    end
    end

    COND["EOC_LILIN_CHANGE_WEATHER_DENSE_FOG_REMOVE"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") == 1
    end

    EOC["EOC_LILIN_CHANGE_WEATHER_DENSE_FOG_REMOVE"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") == 1 then
        services.messages.add(ctx:expand_text(services.translate("The thick fog begins to disperse.")), "neutral")
        H.remove_effect(H.u(ctx), "effect_controlling_weather_fog")
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        return true
    end
    return false
    end

    EOC["EOC_LILIN_DISEASE_ENHANCEMENT_DAMAGE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You infuse your ruach into the plague-infected <u_name>.")), "neutral")
    H.eoc_add_effect(H.u(ctx), "effect_lilin_supernatural_disease_focused", H.rand_int(1 + ((((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 0.03) * ((H.char_has_trait(H.npc(ctx), "INFIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "DISIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)), 15 + ((((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") * 0.09) * ((H.char_has_trait(H.npc(ctx), "INFIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "DISIMMUNE") * 0.25) + 1)) * ((H.char_has_trait(H.npc(ctx), "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1))), nil, nil, nil)
    if H.u(ctx) ~= nil then
        H.damage_creature(H.u(ctx), "biological", (services.random.native_float(4, 8) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), "head")
        H.damage_creature(H.u(ctx), "biological", (services.random.native_float(4, 8) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), "arm_l")
        H.damage_creature(H.u(ctx), "biological", (services.random.native_float(4, 8) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), "arm_r")
        H.damage_creature(H.u(ctx), "biological", (services.random.native_float(4, 8) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), "torso")
        H.damage_creature(H.u(ctx), "biological", (services.random.native_float(4, 8) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), "leg_r")
        H.damage_creature(H.u(ctx), "biological", (services.random.native_float(4, 8) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), "leg_l")
    else
        do local _g, _a = H.safe_id('damage_type', "biological"), H.u(ctx); if _g and _a then services.creatures.damage(_a, _g, (services.random.native_float(10, 35) * math.max((H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 3000), 1)), nil) end end
    end
    return true
    end

    COND["EOC_LILIN_DISEASE_MELEE_STRIKES_CHARACTER_ATTACK"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "LILIN_DISEASE_MELEE_STRIKES") == 1) and services.random.native_probability((math.max((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 1000), 1)), (10)) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).has_weapon == true)) and ((ctx:get_number("hits") or 0) ~= H.global_var_num("false"))) == true
    end

    EOC["EOC_LILIN_DISEASE_MELEE_STRIKES_CHARACTER_ATTACK"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "LILIN_DISEASE_MELEE_STRIKES") == 1) and services.random.native_probability((math.max((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 1000), 1)), (10)) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).has_weapon == true)) and ((ctx:get_number("hits") or 0) ~= H.global_var_num("false")) then
        H.eoc_add_effect(H.npc(ctx), "effect_lilin_supernatural_disease", H.rand_int(1 + (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") * 0.09), 15 + (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") * 0.24)), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_LILIN_DISEASE_MELEE_STRIKES_MONSTER_ATTACK"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "LILIN_DISEASE_MELEE_STRIKES") == 1) and services.random.native_probability((math.max((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 1000), 1)), (10)) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).has_weapon == true)) and ((ctx:get_number("hits") or 0) ~= H.global_var_num("false"))) == true
    end

    EOC["EOC_LILIN_DISEASE_MELEE_STRIKES_MONSTER_ATTACK"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "LILIN_DISEASE_MELEE_STRIKES") == 1) and services.random.native_probability((math.max((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 1000), 1)), (10)) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).has_weapon == true)) and ((ctx:get_number("hits") or 0) ~= H.global_var_num("false")) then
        H.eoc_add_effect(H.npc(ctx), "effect_lilin_supernatural_disease", H.rand_int(1 + (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") * 0.09), 15 + (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") * 0.24)), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE"] = function(ctx)
        return ("LILIN_DRAIN_RUACH_LONG_DISTANCE" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE"] = function(ctx)
    if "LILIN_DRAIN_RUACH_LONG_DISTANCE" == (H.var_str("context", nil, ctx, "trait", "")) then
        local _a41 = H.u(ctx)
        local _sn42 = "lilin_drain_ruach_short_ranged_spell"
        local _sg43 = (_sn42 ~= "") and H.safe_id("spell", _sn42) or nil
        if _a41 and _sg43 then services.spells.set_level(_a41, _sg43, -1) end
        return true
    end
    return false
    end

    COND["EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK_2"] = function(ctx)
        return H.char_spell_level(H.u(ctx), "lilin_drain_ruach_long_ranged_spell") >= 0
    end

    eoc_lilin_drain_ruach_increase_distance_fallback_2 = function(ctx)
    if H.char_spell_level(H.u(ctx), "lilin_drain_ruach_long_ranged_spell") >= 0 then
        local _a44 = H.u(ctx)
        local _sn45 = "lilin_drain_ruach_short_ranged_spell"
        local _sg46 = (_sn45 ~= "") and H.safe_id("spell", _sn45) or nil
        if _a44 and _sg46 then services.spells.set_level(_a44, _sg46, -1) end
        return true
    end
    return false
    end
    EOC["EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK_2"] = eoc_lilin_drain_ruach_increase_distance_fallback_2

    EOC["EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_DEXTERITY"] = function(ctx)
    H.grant_mutation(H.u(ctx), "LILIN_ATTRIBUTE_BONUSES_DEXTERITY")
    return true
    end

    EOC["EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_PERCEPTION"] = function(ctx)
    H.grant_mutation(H.u(ctx), "LILIN_ATTRIBUTE_BONUSES_PERCEPTION")
    return true
    end

    EOC["EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_STRENGTH"] = function(ctx)
    H.grant_mutation(H.u(ctx), "LILIN_ATTRIBUTE_BONUSES_STRENGTH")
    return true
    end

    COND["EOC_LILIN_GAIN_POWERS_AT_NIGHT_ACTIVE"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (not services.gameplay.environment.is_night())) and services.random.native_probability((H.var_num(H.u(ctx), "lilin_amount_of_ruach_spent_for_powers")), (250)) and (not (H.has_effect(H.u(ctx), "effect_gained_lilin_power")))) == true
    end

    EOC["EOC_LILIN_GAIN_POWERS_AT_NIGHT_ACTIVE"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (not services.gameplay.environment.is_night())) and services.random.native_probability((H.var_num(H.u(ctx), "lilin_amount_of_ruach_spent_for_powers")), (250)) and (not (H.has_effect(H.u(ctx), "effect_gained_lilin_power"))) then
        if H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") >= 1 then
            services.messages.add(ctx:expand_text(services.translate("Under the light of the moon, you realize a new way to use your stolen ruach to empower yourself.")), "good")
            H.adjust_vitamin(H.u(ctx), "mutagen_lilin", 2500, "+=")
            H.adjust_vitamin(H.u(ctx), "mutagen", 1000, "+=")
            if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
            H.adjust_vitamin(H.u(ctx), "mutagen_lilin", 2500, "-=")
            H.adjust_vitamin(H.u(ctx), "mutagen", 1000, "-=")
            H.set_var("actor", H.u(ctx), ctx, "lilin_new_power_delay_timer", math.min((services.random.native_int(0, H.round_half_away(86400)) + (H.char_sum_traits_cat(H.u(ctx), "LILIN", "ALL") * 1200)), 604800))
            H.eoc_add_effect(H.u(ctx), "effect_gained_lilin_power", H.var_num(H.u(ctx), "lilin_new_power_delay_timer"), nil, nil, nil)
            H.set_var("actor", H.u(ctx), ctx, "lilin_amount_of_ruach_spent_for_powers", 0)
            H.set_var("actor", H.u(ctx), ctx, "lilin_amount_of_ruach_spent_for_powers_increaser", 1)
        end
        return true
    else
        if not (not services.gameplay.environment.is_night()) then
            H.schedule_eoc(H.rand_int(3600, 7200), "eoc:EOC_LILIN_GAIN_POWERS_AT_NIGHT_ACTIVE")
        end
        return false
    end
    end

    COND["EOC_LILIN_INCREMENTAL_SPEED_BOOST"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_INCREMENTAL_SPEED_BOOST") == 1
    end

    eoc_lilin_incremental_speed_boost = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_INCREMENTAL_SPEED_BOOST") == 1 then
        H.eoc_add_effect(H.u(ctx), "effect_lilin_incremental_speed_boost", -1, nil, (H.creature_effect_intensity(H.u(ctx), "effect_lilin_incremental_speed_boost") + 1), nil)
        return true
    end
    return false
    end
    EOC["EOC_LILIN_INCREMENTAL_SPEED_BOOST"] = eoc_lilin_incremental_speed_boost

    COND["EOC_LILIN_INSTANT_HEAL"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (not services.gameplay.environment.is_night())) and (not (H.moon_phase() == 0)) and (((services.weather.current().weather and services.weather.current().weather.value) == "sunny") or ((services.weather.current().weather and services.weather.current().weather.value) == "clear"))
    end

    EOC["EOC_LILIN_INSTANT_HEAL"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (not services.gameplay.environment.is_night())) and (not (H.moon_phase() == 0)) and (((services.weather.current().weather and services.weather.current().weather.value) == "sunny") or ((services.weather.current().weather and services.weather.current().weather.value) == "clear")) then
        H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", (1200 * H._jm_lilin_has_ruach_efficiency(ctx)), "-=")
        services.messages.add(ctx:expand_text(services.translate("Your wounded flesh knits together in moments.")), "neutral")
        if H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true) then
            H.set_char_hp(H.u(ctx), "torso", (25 * math.min((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 4000), 1)), "+=")
        end
        if H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true) then
            H.set_char_hp(H.u(ctx), "head", (25 * math.min((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 4000), 1)), "+=")
        end
        if H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true) then
            H.set_char_hp(H.u(ctx), "arm_l", (25 * math.min((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 4000), 1)), "+=")
        end
        if H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true) then
            H.set_char_hp(H.u(ctx), "arm_r", (25 * math.min((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 4000), 1)), "+=")
        end
        if H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true) then
            H.set_char_hp(H.u(ctx), "leg_l", (25 * math.min((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 4000), 1)), "+=")
        end
        if H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true) then
            H.set_char_hp(H.u(ctx), "leg_r", (25 * math.min((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 4000), 1)), "+=")
        end
        return true
    else
        if H.moon_phase() == 0 then
            services.messages.add(ctx:expand_text(services.translate("You cannot heal yourself during the new moon!")), "bad")
        else
            if (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) or (not services.gameplay.environment.is_night()) then
                services.messages.add(ctx:expand_text(services.translate("You must be outside in direct moonlight to heal yourself!")), "bad")
            else
                if not (((services.weather.current().weather and services.weather.current().weather.value) == "sunny") or ((services.weather.current().weather and services.weather.current().weather.value) == "clear")) then
                    services.messages.add(ctx:expand_text(services.translate("The moon is obscured by clouds and you cannot draw on its light to heal yourself!")), "bad")
                else
                    services.messages.add(ctx:expand_text(services.translate("[Debug] For some unknown reason you cannot heal yourself.")), "bad")
                end
            end
        end
        return false
    end
    end

    COND["EOC_LILIN_MESMERISM_REMOVAL_CHARACTER"] = function(ctx)
        return (H.has_effect(H.u(ctx), "stunned")) and (H.has_effect(H.u(ctx), "effect_lilin_mesmerize_tracker"))
    end

    EOC["EOC_LILIN_MESMERISM_REMOVAL_CHARACTER"] = function(ctx)
    if (H.has_effect(H.u(ctx), "stunned")) and (H.has_effect(H.u(ctx), "effect_lilin_mesmerize_tracker")) then
        H.remove_effect(H.u(ctx), "effect_lilin_mesmerize_tracker")
        H.remove_effect(H.u(ctx), "stunned")
        return true
    end
    return false
    end

    COND["EOC_LILIN_MESMERISM_REMOVAL_MONSTER"] = function(ctx)
        return (H.has_effect(H.u(ctx), "stunned")) and (H.has_effect(H.u(ctx), "effect_lilin_mesmerize_tracker"))
    end

    EOC["EOC_LILIN_MESMERISM_REMOVAL_MONSTER"] = function(ctx)
    if (H.has_effect(H.u(ctx), "stunned")) and (H.has_effect(H.u(ctx), "effect_lilin_mesmerize_tracker")) then
        H.remove_effect(H.u(ctx), "effect_lilin_mesmerize_tracker")
        H.remove_effect(H.u(ctx), "stunned")
        return true
    end
    return false
    end

    COND["EOC_LILIN_MESMERIZE_TARGET_2"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    eoc_lilin_mesmerize_target_2 = function(ctx)
    if H.u(ctx) ~= nil then
        if not (H.u(ctx) ~= nil and H.safe_id('json_flag', "WARDING_SYMBOL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "WARDING_SYMBOL")).value == true) then
            H.eoc_add_effect(H.u(ctx), "stunned", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_lilin_mesmerize_tracker", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You beguile <u_name> and they stand in a daze.")), "good")
        else
            services.messages.add(ctx:expand_text(services.translate("Your target's protective charm means the beguilement fails to take effect!")), "bad")
        end
        return true
    else
        if (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CYBORG")).value == true)) then
            H.eoc_add_effect(H.u(ctx), "stunned", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_lilin_mesmerize_tracker", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You beguile <u_name> and they stand in a daze.")), "good")
        else
            if H.u(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "BIRD")).value == true) then
                H.set_var("actor", H.u(ctx), ctx, "lilin_mesmerize_duration", (H.var_num(H.u(ctx), "lilin_mesmerize_duration") * 2))
                H.eoc_add_effect(H.u(ctx), "stunned", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
                H.eoc_add_effect(H.u(ctx), "effect_lilin_mesmerize_tracker", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
                services.messages.add(ctx:expand_text(services.translate("You beguile <u_name> and they stand in a daze.")), "good")
            else
                if (H.u(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "UNDINE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true)) then
                    H.set_var("actor", H.u(ctx), ctx, "lilin_mesmerize_duration", (H.var_num(H.u(ctx), "lilin_mesmerize_duration") * 0.75))
                    H.eoc_add_effect(H.u(ctx), "stunned", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
                    H.eoc_add_effect(H.u(ctx), "effect_lilin_mesmerize_tracker", H.var_num(H.u(ctx), "lilin_mesmerize_duration"), nil, nil, nil)
                    services.messages.add(ctx:expand_text(services.translate("You beguile <u_name> and they stand in a daze.")), "good")
                end
            end
        end
        return false
    end
    end
    EOC["EOC_LILIN_MESMERIZE_TARGET_2"] = eoc_lilin_mesmerize_target_2

    COND["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE"] = function(ctx)
        return H.chars_nearby(H.u(ctx), 30, "any") > 0
    end

    eoc_lilin_plague_demon_proximity_plague = function(ctx)
    if H.chars_nearby(H.u(ctx), 30, "any") > 0 then
        do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_NPC" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
        do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_NPC" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
        return true
    end
    return false
    end
    EOC["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE"] = eoc_lilin_plague_demon_proximity_plague

    EOC["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_NPC"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Running Lilit plague check on <u_name>.")), "debug")
    if (H.char_health(H.u(ctx)) <= (-185)) and (H.creature_has_effect(H.u(ctx), "common_cold") or H.creature_has_effect(H.u(ctx), "influenza") or H.creature_has_effect(H.u(ctx), "tetanus") or H.creature_has_effect(H.u(ctx), "rat_bite_fever") or H.creature_has_effect(H.u(ctx), "infected") or H.creature_has_effect(H.u(ctx), "asthma")) and services.random.native_probability((1), (5)) then
        if H.u(ctx) then services.characters.die(H.u(ctx)) end
    end
    if (H.has_effect(H.u(ctx), "pre_flu")) and services.random.native_probability((((1 + H.char_health(H.u(ctx))) <= (-0)) and (1) or (0)), ((3 + (H.char_has_trait(H.u(ctx), "DISRESISTANT") * 3)) + ((((H.u(ctx) and H.safe_id('json_flag', "NO_DISEASE") and services.characters.has_flag(H.u(ctx), H.safe_id('json_flag', "NO_DISEASE")).value) == true) and 1 or 0) * 1000))) then
        services.messages.add(ctx:expand_text(services.translate("Infecting <u_name> with the flu.")), "debug")
        H.remove_effect(H.u(ctx), "pre_flu")
        H.eoc_add_effect(H.u(ctx), "influenza", H.rand_int(345600, 1036800), nil, nil, nil)
    end
    if (H.has_effect(H.u(ctx), "pre_common_cold")) and services.random.native_probability((((1 + H.char_health(H.u(ctx))) <= (-0)) and (1) or (0)), ((3 + (H.char_has_trait(H.u(ctx), "DISRESISTANT") * 3)) + ((((H.u(ctx) and H.safe_id('json_flag', "NO_DISEASE") and services.characters.has_flag(H.u(ctx), H.safe_id('json_flag', "NO_DISEASE")).value) == true) and 1 or 0) * 1000))) then
        services.messages.add(ctx:expand_text(services.translate("Infecting <u_name> with a cold.")), "debug")
        H.remove_effect(H.u(ctx), "pre_common_cold")
        H.eoc_add_effect(H.u(ctx), "common_cold", H.rand_int(345600, 1036800), nil, nil, nil)
    end
    if (not (H.creature_has_effect(H.u(ctx), "pre_common_cold") or H.creature_has_effect(H.u(ctx), "common_cold") or H.creature_has_effect(H.u(ctx), "pre_flu") or H.creature_has_effect(H.u(ctx), "influenza"))) and services.random.native_probability(((((1 + ((H.char_health(H.u(ctx)) <= 0) and (1) or (0))) + ((H.char_health(H.u(ctx)) <= (-100)) and (1) or (0))) + ((H.char_health(H.u(ctx)) <= (-150)) and (1) or (0))) + ((H.char_health(H.u(ctx)) <= (-175)) and (1) or (0))), ((6 + (H.char_has_trait(H.u(ctx), "DISRESISTANT") * 6)) + ((((H.u(ctx) and H.safe_id('json_flag', "NO_DISEASE") and services.characters.has_flag(H.u(ctx), H.safe_id('json_flag', "NO_DISEASE")).value) == true) and 1 or 0) * 5000))) then
        if services.random.native_int(0, H.round_half_away(1)) == 1 then
            services.messages.add(ctx:expand_text(services.translate("Infecting <u_name> with pre-cold.")), "debug")
            H.eoc_add_effect(H.u(ctx), "pre_common_cold", H.rand_int(432000, 777600), nil, nil, nil)
        else
            services.messages.add(ctx:expand_text(services.translate("Infecting <u_name> with pre-flu.")), "debug")
            H.eoc_add_effect(H.u(ctx), "pre_flu", H.rand_int(432000, 777600), nil, nil, nil)
        end
    end
    return true
    end

    COND["EOC_LILIN_PREVENT_DEATH_DAMAGE_TRACKER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_PREVENT_DEATH_TRIGGER") == 1
    end

    EOC["EOC_LILIN_PREVENT_DEATH_DAMAGE_TRACKER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_PREVENT_DEATH_TRIGGER") == 1 then
        if H.char_hp(H.u(ctx), "torso", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_return_from_death_hp_torso", H.char_hp(H.u(ctx), "torso", false))
        end
        if H.char_hp(H.u(ctx), "head", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_return_from_death_hp_head", H.char_hp(H.u(ctx), "head", false))
        end
        if H.char_hp(H.u(ctx), "arm_l", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_return_from_death_hp_arm_l", H.char_hp(H.u(ctx), "arm_l", false))
        end
        if H.char_hp(H.u(ctx), "arm_r", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_return_from_death_hp_arm_r", H.char_hp(H.u(ctx), "arm_r", false))
        end
        if H.char_hp(H.u(ctx), "leg_l", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_return_from_death_hp_leg_l", H.char_hp(H.u(ctx), "leg_l", false))
        end
        if H.char_hp(H.u(ctx), "leg_r", false) > 0 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_return_from_death_hp_leg_r", H.char_hp(H.u(ctx), "leg_r", false))
        end
        return true
    end
    return false
    end

    COND["EOC_LILIN_PREVENT_DEATH_PROCESSING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_PREVENT_DEATH_TRIGGER") == 1
    end

    eoc_lilin_prevent_death_processing = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_PREVENT_DEATH_TRIGGER") == 1 then
        if H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") > (3000 * H._jm_lilin_has_ruach_efficiency(ctx)) then
            H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", (3000 * H._jm_lilin_has_ruach_efficiency(ctx)), "-=")
        else
            H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", 0, "=")
        end
        H.set_char_hp(H.u(ctx), "ALL_MINOR", 999, "=")
        H.set_char_hp(H.u(ctx), "torso", math.max(H.var_num(H.u(ctx), "lilin_return_from_death_hp_torso"), 10), "=")
        H.set_char_hp(H.u(ctx), "head", math.max(H.var_num(H.u(ctx), "lilin_return_from_death_hp_head"), 10), "=")
        H.set_char_hp(H.u(ctx), "arm_l", math.max(H.var_num(H.u(ctx), "lilin_return_from_death_hp_arm_l"), 10), "=")
        H.set_char_hp(H.u(ctx), "arm_r", math.max(H.var_num(H.u(ctx), "lilin_return_from_death_hp_arm_r"), 10), "=")
        H.set_char_hp(H.u(ctx), "leg_l", math.max(H.var_num(H.u(ctx), "lilin_return_from_death_hp_leg_l"), 10), "=")
        H.set_char_hp(H.u(ctx), "leg_r", math.max(H.var_num(H.u(ctx), "lilin_return_from_death_hp_leg_r"), 10), "=")
        H.adjust_vitamin(H.u(ctx), "redcells", 0, "=")
        H.adjust_vitamin(H.u(ctx), "bad_food", 0, "=")
        H.adjust_vitamin(H.u(ctx), "blood", 0, "=")
        H.remove_effect(H.u(ctx), "corroding")
        H.remove_effect(H.u(ctx), "dazed")
        H.remove_effect(H.u(ctx), "downed")
        H.remove_effect(H.u(ctx), "stunned")
        H.remove_effect(H.u(ctx), "venom_blind")
        H.remove_effect(H.u(ctx), "sap")
        H.remove_effect(H.u(ctx), "staggered_character")
        H.remove_effect(H.u(ctx), "nausea")
        H.remove_effect(H.u(ctx), "bleed")
        H.remove_effect(H.u(ctx), "blind")
        H.remove_effect(H.u(ctx), "deaf")
        H.remove_effect(H.u(ctx), "grabbed")
        H.remove_effect(H.u(ctx), "tpollen")
        H.eoc_add_effect(H.u(ctx), "lilit_prevent_death_escape", 15, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "lilit_prevent_death_cooldown", 300, nil, nil, nil)
        H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", (360 * H._jm_lilin_has_ruach_efficiency(ctx)), "+=")
        H.activate_mutation(H.u(ctx), "LILIN_TURN_INTO_OWL")
        return true
    end
    return false
    end
    EOC["EOC_LILIN_PREVENT_DEATH_PROCESSING"] = eoc_lilin_prevent_death_processing

    eoc_lilin_ruach_drain_side_effects = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_lilin_ruach_drain_side_effects", H.rand_int(259200, 259200), nil, (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") + 1), nil)
    if (H.u(ctx) ~= nil) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 2) then
        if (services.random.native_int(0, H.round_half_away(2)) == 2) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 1) then
            H.npc_mood_write(H.npc(ctx), "fear", 1, "+=")
        end
        if (services.random.native_int(0, H.round_half_away(2)) == 2) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 3) then
            H.npc_mood_write(H.npc(ctx), "trust", 1, "-=")
        end
        if (services.random.native_int(0, H.round_half_away(2)) == 2) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 5) then
            H.npc_mood_write(H.npc(ctx), "value", 1, "-=")
        end
        H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "head")
        H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "arm_l")
        H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "arm_r")
        H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "torso")
        H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "leg_r")
        H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "leg_l")
        if (services.random.native_int(0, H.round_half_away(1)) == 1) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 2) then
            H.set_char_val_extra(H.u(ctx), "sleepiness", (2 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 1.5)), "+=")
        end
        if H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 4 then
            H.eoc_add_effect(H.u(ctx), "staggered_character", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") - 3) * 2), 0), nil, 1, nil)
        end
    else
        if ((H.creature_snap(H.u(ctx)) or {}).kind == 'monster') and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 2) then
            H.set_char_val_extra(H.u(ctx), "morale", (5 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 3)), "-=")
            do local _g, _a = H.safe_id('damage_type', "biological"), H.u(ctx); if _g and _a then services.creatures.damage(_a, _g, math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 1.5) - 3), 0), nil) end end
        end
        if ((H.creature_snap(H.u(ctx)) or {}).kind == 'monster') and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 4) then
            H.eoc_add_effect(H.u(ctx), "staggered", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") - 3) * 2), 0), nil, 1, nil)
        end
    end
    return true
    end
    EOC["EOC_LILIN_RUACH_DRAIN_SIDE_EFFECTS"] = eoc_lilin_ruach_drain_side_effects

    eoc_lilin_ruach_drain_side_effects_dialogue = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_lilin_ruach_drain_side_effects", H.rand_int(259200, 259200), nil, (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") + 1), nil)
    if (H.has_effect(H.u(ctx), "effect_lilin_allowed_ruach_drain")) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 1) then
        H.npc_mood_write(H.npc(ctx), "fear", (1 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2)), "+=")
    end
    if (services.random.native_int(0, H.round_half_away(1)) == 1) and (H.has_effect(H.u(ctx), "effect_lilin_allowed_ruach_drain")) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 1) then
        H.npc_mood_write(H.npc(ctx), "trust", (1 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2)), "-=")
    end
    if (services.random.native_int(0, H.round_half_away(2)) == 2) and (H.has_effect(H.u(ctx), "effect_lilin_allowed_ruach_drain")) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 2) then
        H.npc_mood_write(H.npc(ctx), "value", (1 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2)), "-=")
    end
    H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "head")
    H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "arm_l")
    H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "arm_r")
    H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "torso")
    H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "leg_r")
    H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "leg_l")
    if (services.random.native_int(0, H.round_half_away(1)) == 1) and (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 2) then
        H.set_char_val_extra(H.u(ctx), "sleepiness", (2 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 1.5)), "+=")
    end
    if H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") >= 4 then
        H.eoc_add_effect(H.u(ctx), "staggered_character", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") - 3) * 2), 0), nil, 1, nil)
    end
    H.eoc_add_effect(H.u(ctx), "effect_lilin_allowed_ruach_drain", H.rand_int(259200, 259200), nil, nil, nil)
    return true
    end
    EOC["EOC_LILIN_RUACH_DRAIN_SIDE_EFFECTS_DIALOGUE"] = eoc_lilin_ruach_drain_side_effects_dialogue

    COND["EOC_LILIN_SPEED_BOOST_UNCANNY_DODGE_OFF"] = function(ctx)
        return ("effect_lilin_speed_boost" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "LILIN_UNCANNY_DODGE_WHILE_REAPING") == 1)
    end

    EOC["EOC_LILIN_SPEED_BOOST_UNCANNY_DODGE_OFF"] = function(ctx)
    if ("effect_lilin_speed_boost" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "LILIN_UNCANNY_DODGE_WHILE_REAPING") == 1) then
        H.lose_trait(H.u(ctx), "GENERIC_UNCANNY_DODGE_TRAIT")
        return true
    end
    return false
    end

    COND["EOC_LILIN_SPEED_BOOST_UNCANNY_DODGE_ON"] = function(ctx)
        return ("effect_lilin_speed_boost" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "LILIN_UNCANNY_DODGE_WHILE_REAPING") == 1)
    end

    EOC["EOC_LILIN_SPEED_BOOST_UNCANNY_DODGE_ON"] = function(ctx)
    if ("effect_lilin_speed_boost" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "LILIN_UNCANNY_DODGE_WHILE_REAPING") == 1) then
        H.grant_mutation(H.u(ctx), "GENERIC_UNCANNY_DODGE_TRAIT")
        return true
    end
    return false
    end

    COND["EOC_LILIN_UPDATE_MAX_RUACH_LEVELS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") >= (((1680 + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH") * 1680)) + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_2") * 3360)) + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_3") * 5040))
    end

    eoc_lilin_update_max_ruach_levels = function(ctx)
    if H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") >= (((1680 + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH") * 1680)) + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_2") * 3360)) + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_3") * 5040)) then
        if H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_3") == 1 then
            H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", 6720, "=")
        else
            if H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_2") == 1 then
                H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", 5040, "=")
            else
                if H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH") == 1 then
                    H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", 3360, "=")
                else
                    H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", 1680, "=")
                end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_LILIN_UPDATE_MAX_RUACH_LEVELS"] = eoc_lilin_update_max_ruach_levels

    EOC["EOC_REMOVE_LUNA_MISSION"] = function(ctx)
    H.abandon_mission(H.u(ctx), "MISSION_KILL_LUNA_ATTUNED")
    return true
    end

    COND["EOC_RUACH_DRAINED_AWAKENING_PENALTIES"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_lilin_ruach_drain_side_effects")
    end

    EOC["EOC_RUACH_DRAINED_AWAKENING_PENALTIES"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_lilin_ruach_drain_side_effects") then
        H.set_char_val_extra(H.u(ctx), "sleepiness", (40 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 20)), "+=")
        H.eoc_add_effect(H.u(ctx), "effect_lilin_health_effects_of_draining", (10 + (H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * services.random.native_float(10, 20))), nil, nil, nil)
        if H.var_num(H.u(ctx), "lilin_ruach_drained_recently") == 1 then
            H.set_var("actor", H.u(ctx), ctx, "lilin_ruach_drained_recently", 0)
            H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "head")
            H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "arm_l")
            H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "arm_r")
            H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "torso")
            H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "leg_r")
            H.damage_creature(H.u(ctx), "biological", math.max(((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") / 2) - 3), 0), "leg_l")
        end
        return true
    end
    return false
    end

    COND["EOC_SCENARIO_REVENANT_PERIODIC_FIX_NEEDS"] = function(ctx)
        return H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "xedra_revenant_prof").value == true
    end

    EOC["EOC_SCENARIO_REVENANT_PERIODIC_FIX_NEEDS"] = function(ctx)
    if H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "xedra_revenant_prof").value == true then
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) < 118000 then
            H.adjust_calories(H.u(ctx), 118000, "=", ((H.global_var_num("true")) ~= 0))
        end
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) > 0 then
            H.set_char_val_extra(H.u(ctx), "sleepiness", 0, "=")
        end
        if H.char_val_extra(H.u(ctx), "sleep_deprivation") > 0 then
            H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 0, "=")
        end
        return true
    end
    return false
    end

    EOC["EOC_SHABRIRI_REDUCE_ANGER"] = function(ctx)
    H.set_char_val_extra(H.u(ctx), "anger", 50, "-=")
    H.set_char_val_extra(H.u(ctx), "morale", 30, "-=")
    return true
    end

    COND["EOC_SLEEPING_SEIZED_BY_LILIT_EFFECTS"] = function(ctx)
        return (H.chars_nearby(H.u(ctx), 45, "any") == 0) and (H.has_effect(H.u(ctx), "sleep")) and (not (not services.gameplay.environment.is_night())) and (not (H.has_effect(H.u(ctx), "effect_sleep_shield")))
    end

    EOC["EOC_SLEEPING_SEIZED_BY_LILIT_EFFECTS"] = function(ctx)
    if (H.chars_nearby(H.u(ctx), 45, "any") == 0) and (H.has_effect(H.u(ctx), "sleep")) and (not (not services.gameplay.environment.is_night())) and (not (H.has_effect(H.u(ctx), "effect_sleep_shield"))) then
        H.eoc_add_effect(H.u(ctx), "effect_lilin_ruach_drain_side_effects", 259200, nil, (services.random.native_int(0, H.round_half_away(2)) + 1), nil)
        services.messages.add((services.snippets.native_random("snippet_drained_by_lilit") or ''), "bad")
        H.set_var("actor", H.u(ctx), ctx, "lilin_ruach_drained_recently", 1)
        return true
    end
    return false
    end

    COND["EOC_SLEEPING_SEIZED_BY_LILIT_WARNING"] = function(ctx)
        return ((not (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)) and (H.chars_nearby(H.u(ctx), 45, "any") == 0) and ((services.gameplay.environment.dimension() == "default") and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (not (H.u(ctx) ~= nil and services.characters.is_in_vehicle(H.u(ctx)).value == true)) and (not (H.char_on_furniture(H.u(ctx), "f_large_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_fema_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_center_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_groundsheet"))) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter_filled")) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter")) and (not (H.char_terrain_id(H.u(ctx)) == "t_arvore_living_tent"))) and services.random.native_probability((1), (2)) and ((services.time.calendar().now.turns_since_cataclysm / 86400) <= 20) and (not (H.has_effect(H.u(ctx), "effect_lilin_attack_warning_cooldown")))) == true
    end

    EOC["EOC_SLEEPING_SEIZED_BY_LILIT_WARNING"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)) and (H.chars_nearby(H.u(ctx), 45, "any") == 0) and ((services.gameplay.environment.dimension() == "default") and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (not (H.u(ctx) ~= nil and services.characters.is_in_vehicle(H.u(ctx)).value == true)) and (not (H.char_on_furniture(H.u(ctx), "f_large_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_fema_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_center_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_groundsheet"))) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter_filled")) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter")) and (not (H.char_terrain_id(H.u(ctx)) == "t_arvore_living_tent"))) and services.random.native_probability((1), (2)) and ((services.time.calendar().now.turns_since_cataclysm / 86400) <= 20) and (not (H.has_effect(H.u(ctx), "effect_lilin_attack_warning_cooldown"))) then
        ccb.presentation.notice(ctx:expand_text(services.translate("The night was a little rough.  You tossed and turned, aware of every single noise and creak of wood in a way you never were before all of this happened, before you finally fell asleep.  You weren't attacked and woke up without trouble, but you have to wonder if it's really safe, sleeping alone like this in an abandoned building?")))
        H.eoc_add_effect(H.u(ctx), "effect_lilin_attack_warning_cooldown", 1728000, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_WAR_FORM_SHIFT_BACK_ON_SLEEP"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "WEREWOLF_HYBRID_FORM_TRAITS") == 1
    end

    EOC["EOC_WAR_FORM_SHIFT_BACK_ON_SLEEP"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "WEREWOLF_HYBRID_FORM_TRAITS") == 1 then
        H.deactivate_mutation(H.u(ctx), "WEREWOLF_HYBRID_FORM")
        return true
    end
    return false
    end

    COND["EOC_WEREWOLF_SUMMON_FOG_REMOVE"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") == 1
    end

    EOC["EOC_WEREWOLF_SUMMON_FOG_REMOVE"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") == 1 then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("The thick fog begins to disperse.")), "neutral")
        end
        H.remove_effect(H.u(ctx), "effect_controlling_weather_fog")
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        return true
    end
    return false
    end

    COND["EOC_WEREWOLF_TRIGGERS_RED_HANDED_RAGE_CHANCE"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(15)) > 14
    end

    EOC["EOC_WEREWOLF_TRIGGERS_RED_HANDED_RAGE_CHANCE"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(15)) > 14 then
        H.eoc_add_effect(H.u(ctx), "effect_werewolf_red_handed_rage_monster", 10, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_LILIN_RUACH_DRAIN_SIDE_GAIN_SUSTENANCE"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    eoc_lilin_ruach_drain_side_gain_sustenance = function(ctx)
    if H.u(ctx) ~= nil then
        H.eoc_add_effect(H.npc(ctx), "effect_xe_hidden_hunger", H.rand_int(5400, 10800), nil, nil, nil)
        if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).stored_kcal or 0) <= 118000 then
            H.adjust_calories(H.npc(ctx), services.random.native_float(200, 300), "+=", ((H.global_var_num("true")) ~= 0))
        end
        if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).thirst or 0) >= (-60) then
            H.set_char_val_extra(H.npc(ctx), "thirst", services.random.native_float(10, 25), "-=")
        end
        H.adjust_vitamin(H.npc(ctx), "iron", services.random.native_float(15, 30), "+=")
        H.adjust_vitamin(H.npc(ctx), "vitC", services.random.native_float(15, 30), "+=")
        H.adjust_vitamin(H.npc(ctx), "calcium", services.random.native_float(15, 30), "+=")
        return true
    else
        if (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and ((H.u(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CHANGELING")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HOMULLUS")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HUMAN")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true)) or H.test_eoc("EOC_CONDITIONS_LILIN_FANTASY_SPECIES_RUACH_DRAIN", ctx)) then
            H.eoc_add_effect(H.npc(ctx), "effect_xe_hidden_hunger", H.rand_int(5400, 10800), nil, nil, nil)
            if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).stored_kcal or 0) <= 118000 then
                H.adjust_calories(H.npc(ctx), services.random.native_float(200, 300), "+=", ((H.global_var_num("true")) ~= 0))
            end
            if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).thirst or 0) >= (-60) then
                H.set_char_val_extra(H.npc(ctx), "thirst", services.random.native_float(10, 25), "-=")
            end
            H.adjust_vitamin(H.npc(ctx), "iron", services.random.native_float(15, 30), "+=")
            H.adjust_vitamin(H.npc(ctx), "vitC", services.random.native_float(15, 30), "+=")
            H.adjust_vitamin(H.npc(ctx), "calcium", services.random.native_float(15, 30), "+=")
        else
            if (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MIGO")).value == true)) then
                H.eoc_add_effect(H.npc(ctx), "effect_xe_hidden_hunger", H.rand_int(5400, 10800), nil, nil, nil)
                if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).stored_kcal or 0) <= 118000 then
                    H.adjust_calories(H.npc(ctx), services.random.native_float(0, 250), "+=", ((H.global_var_num("true")) ~= 0))
                end
                if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).thirst or 0) >= (-60) then
                    H.set_char_val_extra(H.npc(ctx), "thirst", services.random.native_float(0, 15), "-=")
                end
                H.adjust_vitamin(H.npc(ctx), "iron", services.random.native_float(0, 10), "+=")
                H.adjust_vitamin(H.npc(ctx), "vitC", services.random.native_float(0, 10), "+=")
                H.adjust_vitamin(H.npc(ctx), "calcium", services.random.native_float(0, 10), "+=")
            else
                if H.u(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER")).value == true) then
                    if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).stored_kcal or 0) <= 118000 then
                        H.adjust_calories(H.npc(ctx), services.random.native_float((-500), 500), "+=", ((H.global_var_num("true")) ~= 0))
                    end
                    if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).thirst or 0) >= (-60) then
                        H.set_char_val_extra(H.npc(ctx), "thirst", services.random.native_float((-25), 25), "-=")
                    end
                    H.adjust_vitamin(H.npc(ctx), "iron", services.random.native_float((-30), 30), "+=")
                    H.adjust_vitamin(H.npc(ctx), "vitC", services.random.native_float((-30), 30), "+=")
                    H.adjust_vitamin(H.npc(ctx), "calcium", services.random.native_float((-30), 30), "+=")
                else
                    if (H.u(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "UNDINE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true)) then
                        if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).stored_kcal or 0) <= 118000 then
                            H.adjust_calories(H.npc(ctx), services.random.native_float(65, 125), "+=", ((H.global_var_num("true")) ~= 0))
                        end
                        if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).thirst or 0) >= (-60) then
                            H.set_char_val_extra(H.npc(ctx), "thirst", services.random.native_float(2, 6), "-=")
                        end
                        H.adjust_vitamin(H.npc(ctx), "iron", services.random.native_float(1, 8), "+=")
                        H.adjust_vitamin(H.npc(ctx), "vitC", services.random.native_float(1, 8), "+=")
                        H.adjust_vitamin(H.npc(ctx), "calcium", services.random.native_float(1, 8), "+=")
                    else
                        if (H.u(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CYBORG")).value == true)) or ((H.u(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MAMMAL")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "AMPHIBIAN")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "BIRD")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "REPTILE")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FISH")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or (H.u(ctx) ~= nil and (H.safe_id('species', "KRAKEN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "KRAKEN")).value == true)) or H.test_eoc("EOC_CONDITIONS_LILIN_DINOMOD_RUACH_DRAIN", ctx) then
                            if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).stored_kcal or 0) <= 118000 then
                                H.adjust_calories(H.npc(ctx), services.random.native_float(20, 40), "+=", ((H.global_var_num("true")) ~= 0))
                            end
                            if (((H.char_snap(H.npc(ctx)) or {}).needs or {}).thirst or 0) >= (-60) then
                                H.set_char_val_extra(H.npc(ctx), "thirst", services.random.native_float(1, 3), "-=")
                            end
                            H.adjust_vitamin(H.npc(ctx), "iron", services.random.native_float(1, 4), "+=")
                            H.adjust_vitamin(H.npc(ctx), "vitC", services.random.native_float(1, 4), "+=")
                            H.adjust_vitamin(H.npc(ctx), "calcium", services.random.native_float(1, 4), "+=")
                        end
                    end
                end
            end
        end
        return false
    end
    end
    EOC["EOC_LILIN_RUACH_DRAIN_SIDE_GAIN_SUSTENANCE"] = eoc_lilin_ruach_drain_side_gain_sustenance

    COND["EOC_LILIN_CHANGE_WEATHER_DENSE_FOG"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") ~= 1
    end

    EOC["EOC_LILIN_CHANGE_WEATHER_DENSE_FOG"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") ~= 1 then
        services.messages.add(ctx:expand_text(services.translate("A thick fog begins to rise.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 1)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_fog", 21600, nil, nil, nil)
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        H.schedule_eoc(H.rand_int((450 + (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 10)) + (((H.moon_phase() > 4) and (H.moon_phase() - 4) or ((H.moon_phase() - 4) * (-1))) * 360), (1800 + (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 3)) + (((H.moon_phase() > 4) and (H.moon_phase() - 4) or ((H.moon_phase() - 4) * (-1))) * 600)), "eoc:EOC_LILIN_CHANGE_WEATHER_DENSE_FOG_REMOVE")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You release your command over the fog and it begins to disperse.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        H.remove_effect(H.u(ctx), "effect_controlling_weather_fog")
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        return false
    end
    end

    COND["EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1
    end

    EOC["EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1 then
        eoc_lilin_drain_ruach_increase_distance_fallback_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_INITIAL"] = function(ctx)
        return ("LILIN_ATTRIBUTE_BONUSES" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_INITIAL"] = function(ctx)
    if "LILIN_ATTRIBUTE_BONUSES" == (H.var_str("context", nil, ctx, "trait", "")) then
        do
            local _choices, _targets = {}, {}
            H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_STRENGTH", label = ctx:expand_text(services.translate("Empower your Strength")), description = ctx:expand_text(services.translate("Gain strength bonuses when using From Strength to Strength.")), show_disabled = true })
            H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_DEXTERITY", label = ctx:expand_text(services.translate("Empower your Dexterity")), description = ctx:expand_text(services.translate("Gain dexterity and dodge bonuses when using From Strength to Strength.")), show_disabled = true })
            H.add_eoc_choice(ctx, _choices, _targets, { index = 3, eoc = "EOC_LILIN_GAINS_STRENGTH_TO_STRENGTH_CHOOSE_PERCEPTION", label = ctx:expand_text(services.translate("Empower your Perception")), description = ctx:expand_text(services.translate("Gain perception bonuses when using From Strength to Strength.")), show_disabled = true })
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Pick a choice")), allow_cancel = false })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_LILIN_GAIN_POWERS_AT_NIGHT_SETUP"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1
    end

    EOC["EOC_LILIN_GAIN_POWERS_AT_NIGHT_SETUP"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1 then
        H.schedule_eoc(H.rand_int(3600, 7200), "eoc:EOC_LILIN_GAIN_POWERS_AT_NIGHT_ACTIVE")
        return true
    end
    return false
    end

    EOC["EOC_LILIN_INCREMENTAL_SPEED_BOOST_TRIGGER"] = function(ctx)
    eoc_lilin_incremental_speed_boost(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_LILIN_MESMERIZE_TARGET"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "lilin_mesmerize_duration", services.random.native_float(((48 + (H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 13)) + (H.char_has_trait(H.npc(ctx), "BEAUTIFUL3") * services.random.native_float(60, 180))), ((96 + (H.char_vitamin(H.npc(ctx), "lilin_ruach_vitamin") / 27)) + (H.char_has_trait(H.npc(ctx), "BEAUTIFUL3") * services.random.native_float(120, 360)))))
    eoc_lilin_mesmerize_target_2(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_ENHANCEMENT_DAMAGE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_DISEASE_ENHANCEMENT_DAMAGE") == 1
    end

    EOC["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_ENHANCEMENT_DAMAGE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_DISEASE_ENHANCEMENT_DAMAGE") == 1 then
        eoc_lilin_plague_demon_proximity_plague(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_MELEE_STRIKES"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_DISEASE_MELEE_STRIKES") == 1
    end

    EOC["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_MELEE_STRIKES"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_DISEASE_MELEE_STRIKES") == 1 then
        eoc_lilin_plague_demon_proximity_plague(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_STEALTH_MODIFIER_IN_DARKNESS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_STEALTH_MODIFIER_IN_DARKNESS") == 1
    end

    EOC["EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_STEALTH_MODIFIER_IN_DARKNESS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_STEALTH_MODIFIER_IN_DARKNESS") == 1 then
        eoc_lilin_plague_demon_proximity_plague(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_LILIN_PREVENT_DEATH_INITIATE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "LILIN_PREVENT_DEATH_TRIGGER") == 1) and (not (not services.gameplay.environment.is_night())) and (not (H.has_effect(H.u(ctx), "onfire"))) and (not (H.char_in_field(H.u(ctx), "fd_fire"))) and (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") > 0) and (not (H.has_effect(H.u(ctx), "lilit_prevent_death_cooldown")))
    end

    EOC["EOC_LILIN_PREVENT_DEATH_INITIATE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "LILIN_PREVENT_DEATH_TRIGGER") == 1) and (not (not services.gameplay.environment.is_night())) and (not (H.has_effect(H.u(ctx), "onfire"))) and (not (H.char_in_field(H.u(ctx), "fd_fire"))) and (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") > 0) and (not (H.has_effect(H.u(ctx), "lilit_prevent_death_cooldown"))) then
        if H.u(ctx) then services.characters.prevent_death(H.u(ctx)); if ctx.prevent_death_fn then ctx.prevent_death_fn() end end
        ccb.presentation.notice(ctx:expand_text(services.translate("As yours wounds overtake you, you cast forth your spirit in the form of an owl.")))
        eoc_lilin_prevent_death_processing(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_LILIN_RUACH_DRAIN_SELF_2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) and (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") >= 1)
    end

    eoc_lilin_ruach_drain_self_2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) and (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") >= 1) then
        H.remove_effect(H.u(ctx), "effect_lilin_no_ruach")
        H.adjust_vitamin(H.u(ctx), "lilin_ruach_vitamin", 1, "-=")
        if H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") == 0 then
            H.eoc_add_effect(H.u(ctx), "effect_lilin_no_ruach", -1, nil, 1, nil)
        end
        eoc_lilin_update_max_ruach_levels(H.sub_ctx(ctx))
        return true
    else
        if (H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") == 0) and (not (H.has_effect(H.u(ctx), "effect_lilin_no_ruach"))) and (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1) then
            H.eoc_add_effect(H.u(ctx), "effect_lilin_no_ruach", -1, nil, 1, nil)
        end
        return false
    end
    end
    EOC["EOC_LILIN_RUACH_DRAIN_SELF_2"] = eoc_lilin_ruach_drain_self_2

    COND["EOC_LILIN_RUACH_UI_UPDATER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1
    end

    EOC["EOC_LILIN_RUACH_UI_UPDATER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1 then
        if not (H.char_has_any_trait(H.u(ctx), { "LILIN_HOLD_MORE_RUACH", "LILIN_HOLD_MORE_RUACH_2", "LILIN_HOLD_MORE_RUACH_3" })) then
            H.set_var("actor", H.u(ctx), ctx, "ruach_amount_for_graph", math.min(H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin"), 1680))
        else
            if H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH") == 1 then
                H.set_var("actor", H.u(ctx), ctx, "ruach_amount_for_graph", math.min(H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin"), 3360))
            else
                if H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_2") == 1 then
                    H.set_var("actor", H.u(ctx), ctx, "ruach_amount_for_graph", math.min(H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin"), 5040))
                else
                    if H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_3") == 1 then
                        H.set_var("actor", H.u(ctx), ctx, "ruach_amount_for_graph", math.min(H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin"), 6720))
                    end
                end
            end
        end
        H.set_var("actor", H.u(ctx), ctx, "ruach_max_amount_for_graph", (((1680 + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH") * 1680)) + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_2") * 3360)) + (H.char_has_trait(H.u(ctx), "LILIN_HOLD_MORE_RUACH_3") * 5040)))
        H.set_var("actor", H.u(ctx), ctx, "ruach_days_left", ((function(_v) return _v >= 0 and math.floor(_v) or math.ceil(_v) end)((H.char_vitamin(H.u(ctx), "lilin_ruach_vitamin") / 240))))
        eoc_lilin_update_max_ruach_levels(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CHECK_TO_SUMMON_REVENANT_MOON_DARK_OUTSIDE"] = function(ctx)
        return (H.moon_phase() == 4) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (not services.gameplay.environment.is_night()))
    end

    eoc_check_to_summon_revenant_moon_dark_outside = function(ctx)
    if (H.moon_phase() == 4) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (not services.gameplay.environment.is_night())) then
        services.messages.add(ctx:expand_text(services.translate("You utter the last words of the ritual and the revenant suddently animates, disappears and reappears nearby, a deadly glare in its eyes.")), "mixed")
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_luna_attuned_revenant") or H.safe_id('monster_group', "mon_luna_attuned_revenant"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 20, max_radius = 25 }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("You see a flash of moonlight surrounding a tall, slender being.")), 'warning') end
        end end
        H.remove_item(H.u(ctx), "revenant_effigy")
        H.assign_mission(H.u(ctx), "MISSION_KILL_LUNA_ATTUNED")
        H.schedule_eoc(H.rand_int(86400, 86400), "eoc:EOC_REMOVE_LUNA_MISSION")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The revenant cannot be animated unless a sufficient amount of the light of a full moon shines upon it.")), "bad")
        return false
    end
    end
    EOC["EOC_CHECK_TO_SUMMON_REVENANT_MOON_DARK_OUTSIDE"] = eoc_check_to_summon_revenant_moon_dark_outside

    COND["EOC_SLEEPING_SEIZED_BY_LILIT"] = function(ctx)
        return ((not (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)) and (H.chars_nearby(H.u(ctx), 45, "any") == 0) and (not (not services.gameplay.environment.is_night())) and ((services.gameplay.environment.dimension() == "default") and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (not (H.u(ctx) ~= nil and services.characters.is_in_vehicle(H.u(ctx)).value == true)) and (not (H.char_on_furniture(H.u(ctx), "f_large_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_fema_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_center_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_groundsheet"))) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter_filled")) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter")) and (not (H.char_terrain_id(H.u(ctx)) == "t_arvore_living_tent"))) and services.random.native_probability((((((1 + math.min((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 90), 180)) + ((H.creature_effect_intensity(H.u(ctx), "common_cold") > (-1)) and (15) or (0))) + ((H.creature_effect_intensity(H.u(ctx), "influenza") > (-1)) and (25) or (0))) + ((H.creature_effect_intensity(H.u(ctx), "pre_common_cold") > (-1)) and (7) or (0))) + ((H.creature_effect_intensity(H.u(ctx), "pre_flu") > (-1)) and (12) or (0))), (365)) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "WARDING_SYMBOL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "WARDING_SYMBOL")).value == true))) == true
    end

    EOC["EOC_SLEEPING_SEIZED_BY_LILIT"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1)) and (H.chars_nearby(H.u(ctx), 45, "any") == 0) and (not (not services.gameplay.environment.is_night())) and ((services.gameplay.environment.dimension() == "default") and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (not (H.u(ctx) ~= nil and services.characters.is_in_vehicle(H.u(ctx)).value == true)) and (not (H.char_on_furniture(H.u(ctx), "f_large_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_fema_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_center_groundsheet"))) and (not (H.char_on_furniture(H.u(ctx), "f_groundsheet"))) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter_filled")) and (not (H.char_terrain_id(H.u(ctx)) == "t_improvised_shelter")) and (not (H.char_terrain_id(H.u(ctx)) == "t_arvore_living_tent"))) and services.random.native_probability((((((1 + math.min((H.creature_effect_intensity(H.u(ctx), "effect_lilin_ruach_drain_side_effects") * 90), 180)) + ((H.creature_effect_intensity(H.u(ctx), "common_cold") > (-1)) and (15) or (0))) + ((H.creature_effect_intensity(H.u(ctx), "influenza") > (-1)) and (25) or (0))) + ((H.creature_effect_intensity(H.u(ctx), "pre_common_cold") > (-1)) and (7) or (0))) + ((H.creature_effect_intensity(H.u(ctx), "pre_flu") > (-1)) and (12) or (0))), (365)) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "WARDING_SYMBOL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "WARDING_SYMBOL")).value == true)) then
        H.schedule_eoc(H.rand_int(10800, 18000), "eoc:EOC_SLEEPING_SEIZED_BY_LILIT_EFFECTS")
        return true
    end
    return false
    end

    COND["EOC_WEREWOLF_SUMMON_FOG"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") ~= 1
    end

    EOC["EOC_WEREWOLF_SUMMON_FOG"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") ~= 1 then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("A thick fog begins to rise.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 1)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_fog", 21600, nil, nil, nil)
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        H.set_var("context", nil, ctx, "lower_bound", math.min((((((186.52 + (H._jm_werewolf_tier_one_traits(ctx) * 9.5)) + (H._jm_werewolf_tier_two_traits(ctx) * 18.12)) + (H._jm_werewolf_tier_three_traits(ctx) * 27.5)) + (H._jm_werewolf_tier_four_traits(ctx) * 41.85)) + (H._jm_werewolf_tier_five_traits(ctx) * 68.52)), 3600))
        H.set_var("context", nil, ctx, "upper_bound", math.min((((((318.5 + (H._jm_werewolf_tier_one_traits(ctx) * 21.5)) + (H._jm_werewolf_tier_two_traits(ctx) * 39.5)) + (H._jm_werewolf_tier_three_traits(ctx) * 55.1)) + (H._jm_werewolf_tier_four_traits(ctx) * 95.21)) + (H._jm_werewolf_tier_five_traits(ctx) * 157.05)), 9000))
        H.schedule_eoc(H.rand_int(ctx:get_number("lower_bound") or 0, ctx:get_number("upper_bound") or 0), "eoc:EOC_WEREWOLF_SUMMON_FOG_REMOVE")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You release your command over the fog and it begins to disperse.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        H.remove_effect(H.u(ctx), "effect_controlling_weather_fog")
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        return false
    end
    end

    EOC["EOC_LILIN_RUACH_DRAIN_DIALOGUE"] = function(ctx)
    H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(200, 300), "+=")
    services.messages.add(ctx:expand_text(services.translate("You feel a rush of warmth as you absorb the ruach.")), "good")
    H.set_var("actor", H.u(ctx), ctx, "lilin_ruach_drained_recently", 1)
    eoc_lilin_ruach_drain_side_effects_dialogue(H.sub_ctx(ctx))
    if H.char_has_trait(H.npc(ctx), "LILIN_REDUCED_NEEDS_WITH_RUACH_AND_KCAL_DRAIN") == 1 then
        eoc_lilin_ruach_drain_side_gain_sustenance(H.sub_ctx(ctx))
    end
    return true
    end

    COND["EOC_LILIN_RUACH_DRAIN_REAL"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    eoc_lilin_ruach_drain_real = function(ctx)
    if H.u(ctx) ~= nil then
        if (H.char_has_trait(H.npc(ctx), "LILIN_GAIN_EXTRA_RUACH_FROM_SLEEPY_PEOPLE") == 1) and (H.has_effect(H.u(ctx), "asleep")) then
            H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", (services.random.native_float(200, 300) * 1.5), "+=")
        else
            H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(200, 300), "+=")
        end
        services.messages.add(ctx:expand_text(services.translate("You feel a rush of warmth as you absorb the ruach.")), "good")
        H.set_var("actor", H.u(ctx), ctx, "lilin_ruach_drained_recently", 1)
        eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
        if H.char_has_trait(H.npc(ctx), "LILIN_REDUCED_NEEDS_WITH_RUACH_AND_KCAL_DRAIN") == 1 then
            eoc_lilin_ruach_drain_side_gain_sustenance(H.sub_ctx(ctx))
        end
        return true
    else
        if H.char_has_trait(H.npc(ctx), "LILIN_REDUCED_NEEDS_WITH_RUACH_AND_KCAL_DRAIN") == 1 then
            eoc_lilin_ruach_drain_side_gain_sustenance(H.sub_ctx(ctx))
        end
        if (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and ((H.u(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CHANGELING")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HOMULLUS")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HUMAN")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true)) or H.test_eoc("EOC_CONDITIONS_LILIN_FANTASY_SPECIES_RUACH_DRAIN", ctx)) then
            if (H.char_has_trait(H.npc(ctx), "LILIN_GAIN_EXTRA_RUACH_FROM_SLEEPY_PEOPLE") == 1) and (H.has_effect(H.u(ctx), "asleep")) then
                H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", (services.random.native_float(200, 300) * 1.5), "+=")
            else
                H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(200, 300), "+=")
            end
            services.messages.add(ctx:expand_text(services.translate("You feel a rush of warmth as you absorb the ruach.")), "good")
            eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
        else
            if (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MIGO")).value == true)) then
                H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(1, 400), "+=")
                services.messages.add(ctx:expand_text(services.translate("You feel a rush of warmth as you absorb the ruach, though your skin breaks out in goosebumps afterward.")), "good")
                eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
            else
                if H.u(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER")).value == true) then
                    H.set_var("actor", H.u(ctx), ctx, "ruach_random_nether_amount", services.random.native_float((-800), 800))
                    if H.var_num(H.u(ctx), "ruach_random_nether_amount") > 0 then
                        services.messages.add(ctx:expand_text(services.translate("You feel a moment of white heat as you absorb the ruach.")), "good")
                    else
                        services.messages.add(ctx:expand_text(services.translate("You attempt to absorb the being's ruach but encounter only a yawning void that drains some of your own ruach back to it!")), "bad")
                    end
                    H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", H.var_num(H.u(ctx), "ruach_random_nether_amount"), "+=")
                    eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
                else
                    if (H.u(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "UNDINE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true)) then
                        H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(20, 60), "+=")
                        services.messages.add(ctx:expand_text(services.translate("You feel a moment of warmth as you absorb the ruach.")), "good")
                        eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
                    else
                        if (H.u(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CYBORG")).value == true)) or ((H.u(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MAMMAL")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "AMPHIBIAN")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "BIRD")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "REPTILE")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FISH")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or (H.u(ctx) ~= nil and (H.safe_id('species', "KRAKEN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "KRAKEN")).value == true)) or H.test_eoc("EOC_CONDITIONS_LILIN_DINOMOD_RUACH_DRAIN", ctx) then
                            H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(5, 15), "+=")
                            services.messages.add(ctx:expand_text(services.translate("You feel a brief tingle as you absorb the animal's ruach.  Weak, but better than nothing.")), "good")
                            eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
                        else
                            if (H.u(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "INSECT")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "CENTIPEDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CENTIPEDE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "INSECT_FLYING")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SPIDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SPIDER")).value == true)) then
                                H.adjust_vitamin(H.npc(ctx), "lilin_ruach_vitamin", services.random.native_float(2, 7), "+=")
                                services.messages.add(ctx:expand_text(services.translate("You feel a slight prickling as you absorb the insect's ruach.  Barely worth bothering with.")), "good")
                                eoc_lilin_ruach_drain_side_effects(H.sub_ctx(ctx))
                            else
                                services.messages.add(ctx:expand_text(services.translate("You try to absorb the <u_name>'s ruach but get only fragments.  Not enough to for a mouthful.")), "bad")
                            end
                        end
                    end
                end
            end
        end
        return false
    end
    end
    EOC["EOC_LILIN_RUACH_DRAIN_REAL"] = eoc_lilin_ruach_drain_real

    COND["EOC_LILIN_INCREMENTAL_SPEED_BOOST_SETUP"] = function(ctx)
        return ("LILIN_INCREMENTAL_SPEED_BOOST" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_LILIN_INCREMENTAL_SPEED_BOOST_SETUP"] = function(ctx)
    if "LILIN_INCREMENTAL_SPEED_BOOST" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.schedule_eoc(math.floor((H.time_until_named("night_time", false) / 1)), "eoc:EOC_LILIN_INCREMENTAL_SPEED_BOOST_TRIGGER")
        return true
    end
    return false
    end

    COND["EOC_LILIN_RUACH_DRAIN_SELF"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1
    end

    EOC["EOC_LILIN_RUACH_DRAIN_SELF"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LILIN_TRAITS") == 1 then
        eoc_lilin_ruach_drain_self_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_CHECK_TO_SUMMON_REVENANT"] = function(ctx)
    eoc_check_to_summon_revenant_moon_dark_outside(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_LILIN_RUACH_DRAIN"] = function(ctx)
        return (not (H.char_has_trait(H.npc(ctx), "TURN_INTO_OWL_TRAITS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "LILIN_WAR_OWL_FORM_TRAITS") == 1))
    end

    EOC["EOC_LILIN_RUACH_DRAIN"] = function(ctx)
    if (not (H.char_has_trait(H.npc(ctx), "TURN_INTO_OWL_TRAITS") == 1)) and (not (H.char_has_trait(H.npc(ctx), "LILIN_WAR_OWL_FORM_TRAITS") == 1)) then
        eoc_lilin_ruach_drain_real(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You cannot absorb ruach in this form.")), "bad")
        return false
    end
    end

end
