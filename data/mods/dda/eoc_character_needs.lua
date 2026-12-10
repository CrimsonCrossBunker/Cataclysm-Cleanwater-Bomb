-- Domain EOC handlers: dda / eoc_character_needs
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_creature_hallucinations_fears
    local eoc_intermediate_hallucinations

    COND["EOC_CAFFEINE_ADDICTION"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(2000)) <= H._jm_addiction_rational(ctx, 2000, 20, H.char_addiction(H.u(ctx), "caffeine", "intensity"))
    end

    EOC["EOC_CAFFEINE_ADDICTION"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(2000)) <= H._jm_addiction_rational(ctx, 2000, 20, H.char_addiction(H.u(ctx), "caffeine", "intensity")) then
        services.messages.add(ctx:expand_text(services.translate("You want some caffeine.")), "warning")
        do local _g = H.safe_id('morale', "morale_craving_caffeine"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        if (H.char_val_extra(H.u(ctx), "stim") > (H.char_addiction(H.u(ctx), "caffeine", "intensity") * (-10))) and (services.random.native_int(0, H.round_half_away(10)) < H.char_addiction(H.u(ctx), "caffeine", "intensity")) then
            H.set_char_val_extra(H.u(ctx), "stim", 1, "-=")
        end
        if (H.char_addiction(H.u(ctx), "caffeine", "intensity") >= 8) and (services.random.native_int(0, H.round_half_away(392)) < H.char_addiction(H.u(ctx), "caffeine", "intensity")) then
            services.messages.add(ctx:expand_text(services.translate("Your hands start shaking… you need it bad!")), "bad")
            H.eoc_add_effect(H.u(ctx), "shakes", 120, nil, nil, nil)
        end
        return true
    end
    return false
    end

    COND["EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES"] = function(ctx)
        return 0 == 0
    end

    EOC["EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES"] = function(ctx)
    if 0 == 0 then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES"] = function(ctx)
        return 0 == 0
    end

    EOC["EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES"] = function(ctx)
    if 0 == 0 then
        return true
    end
    return false
    end

    EOC["EOC_CONJUNCTIVITIS"] = function(ctx)
    return true
    end

    COND["EOC_DERMATIK_FORMICATION"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "dermatik")) and (not (H.has_effect(H.u(ctx), "formication"))) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and services.random.native_probability((1), (math.max(360, (2000 - H.char_vitamin(H.u(ctx), "dermatik_larva_size")))))) == true
    end

    EOC["EOC_DERMATIK_FORMICATION"] = function(ctx)
    if (H.has_effect(H.u(ctx), "dermatik")) and (not (H.has_effect(H.u(ctx), "formication"))) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and services.random.native_probability((1), (math.max(360, (2000 - H.char_vitamin(H.u(ctx), "dermatik_larva_size"))))) then
        services.messages.add(ctx:expand_text(services.translate("The growth in your <global_val:IMPREGNATED_BODYPART> itches!")), "bad")
        H.eoc_add_effect(H.u(ctx), "formication", 360, H.var_str("global", nil, ctx, "IMPREGNATED_BODYPART", ""), H.creature_effect_intensity(H.u(ctx), "dermatik_visible", H.var_str("global", nil, ctx, "IMPREGNATED_BODYPART", "")), nil)
        return true
    end
    return false
    end

    EOC["EOC_MINOR_SLEEP"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You feel sleepy…")), "neutral")
    H.set_char_val_extra(H.u(ctx), "sleepiness", 20, "+=")
    return true
    end

    EOC["EOC_PRE_CONJUNCTIVITIS_BACTERIAL"] = function(ctx)
    return true
    end

    EOC["EOC_PRE_CONJUNCTIVITIS_VIRAL"] = function(ctx)
    return true
    end

    COND["EOC_RANDOM_HALLUCINATIONS"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "hallucination_attacks")) and services.random.native_probability((1), (6))) == true
    end

    EOC["EOC_RANDOM_HALLUCINATIONS"] = function(ctx)
    if (H.has_effect(H.u(ctx), "hallucination_attacks")) and services.random.native_probability((1), (6)) then
        if H.mons_nearby(H.u(ctx), {  }, 1000, nil) > 1 then
            do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_YOUR_FEARS"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 0, hallucinations = math.floor((services.random.native_int(0, H.round_half_away(2)) + 1)), min_radius = 10, max_radius = 40, outdoor_only = false, lifespan = { minimum = services.time.duration_from_turns(3600), maximum = services.time.duration_from_turns(14400) } }); 
            end end
        end
        return true
    end
    return false
    end

    EOC["EOC_RESET_DREAM_COUNTER"] = function(ctx)
    H.set_var("global", nil, ctx, "dream_counter", 0)
    return true
    end

    EOC["EOC_SLEEP"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You feel very sleepy…")), "neutral")
    H.set_char_val_extra(H.u(ctx), "sleepiness", 40, "+=")
    return true
    end

    COND["EOC_SLEEP_ADDICTION"] = function(ctx)
        return (services.random.native_probability(1, (2)) and (H.char_addiction(H.u(ctx), "sleeping pill", "turns") < 0)) == true
    end

    EOC["EOC_SLEEP_ADDICTION"] = function(ctx)
    if services.random.native_probability(1, (2)) and (H.char_addiction(H.u(ctx), "sleeping pill", "turns") < 0) then
        H.set_char_addiction(H.u(ctx), "sleeping pill", "turns", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_asocial1_bonus"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "ASOCIAL1") and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (H.chars_nearby(H.u(ctx), 30, "any") == 0) and (not (H.has_effect(H.u(ctx), "narcosis")))
    end

    EOC["EOC_asocial1_bonus"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "ASOCIAL1") and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (H.chars_nearby(H.u(ctx), 30, "any") == 0) and (not (H.has_effect(H.u(ctx), "narcosis"))) then
        do local _eg = H.safe_id('effect', "asocial_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "asocial_satisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "asocial_satisfied", 7200, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_asocial2_bonus"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "ASOCIAL2") and (not (H.has_effect(H.u(ctx), "valium"))) and (not (H.has_effect(H.u(ctx), "took_xanax"))) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) and (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.has_effect(H.u(ctx), "drunk"))) and (H.chars_nearby(H.u(ctx), 30, "any") == 0)
    end

    EOC["EOC_asocial2_bonus"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "ASOCIAL2") and (not (H.has_effect(H.u(ctx), "valium"))) and (not (H.has_effect(H.u(ctx), "took_xanax"))) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) and (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.has_effect(H.u(ctx), "drunk"))) and (H.chars_nearby(H.u(ctx), 30, "any") == 0) then
        do local _eg = H.safe_id('effect', "asocial_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "asocial_satisfied", 21600, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_asocial2_penalty"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "ASOCIAL2") and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (not (H.has_effect(H.u(ctx), "valium"))) and (not (H.has_effect(H.u(ctx), "took_xanax"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) and ((((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk"))) and (H.chars_nearby(H.u(ctx), 1, "any") > 0)) or ((not ((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk")))) and (H.chars_nearby(H.u(ctx), 30, "any") > 0)))
    end

    EOC["EOC_asocial2_penalty"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "ASOCIAL2") and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (not (H.has_effect(H.u(ctx), "valium"))) and (not (H.has_effect(H.u(ctx), "took_xanax"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) and ((((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk"))) and (H.chars_nearby(H.u(ctx), 1, "any") > 0)) or ((not ((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk")))) and (H.chars_nearby(H.u(ctx), 30, "any") > 0))) then
        do local _eg = H.safe_id('effect', "asocial_satisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "asocial_dissatisfied", -1, nil, (H.creature_effect_intensity(H.u(ctx), "asocial_dissatisfied") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("You'd really rather be by yourself.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_asocial2_penalty_reset"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "ASOCIAL2") and ((H.has_effect(H.u(ctx), "took_prozac")) or (H.has_effect(H.u(ctx), "valium")) or (H.has_effect(H.u(ctx), "took_xanax")) or (H.has_effect(H.u(ctx), "narcosis")) or (((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk"))) and (H.chars_nearby(H.u(ctx), 1, "any") == 0)) or ((not ((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk")))) and (H.chars_nearby(H.u(ctx), 30, "any") == 0)))
    end

    EOC["EOC_asocial2_penalty_reset"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "ASOCIAL2") and ((H.has_effect(H.u(ctx), "took_prozac")) or (H.has_effect(H.u(ctx), "valium")) or (H.has_effect(H.u(ctx), "took_xanax")) or (H.has_effect(H.u(ctx), "narcosis")) or (((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk"))) and (H.chars_nearby(H.u(ctx), 1, "any") == 0)) or ((not ((H.has_effect(H.u(ctx), "sleep")) or (H.has_effect(H.u(ctx), "drunk")))) and (H.chars_nearby(H.u(ctx), 30, "any") == 0))) then
        do local _eg = H.safe_id('effect', "asocial_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_boomer_bile_affliction"] = function(ctx)
        return ("boomered" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_boomer_bile_affliction"] = function(ctx)
    if "boomered" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.set_var("global", nil, ctx, "BILE_STINK_DURATION", ((H.char_effect_dur(H.u(ctx), "bile_stink", "") > 0) and (H.char_effect_dur(H.u(ctx), "bile_stink", "") + 300) or (600)))
        H.set_var("global", nil, ctx, "MORALE_MULTIPLIER", ((H.truthy(H.char_has_trait(H.u(ctx), "SQUEAMISH"))) and (-2) or (-1)))
        H.eoc_add_effect(H.u(ctx), "bile_stink", H.global_var_num("BILE_STINK_DURATION"), nil, nil, nil)
        if not (H.char_has_flag(H.u(ctx), "IRRITANT_IMMUNE") or (H.u(ctx) ~= nil and H.safe_id('json_flag', "IRRITANT_IMMUNE") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "IRRITANT_IMMUNE")).value == true)) then
            H.set_var("global", nil, ctx, "BILE_IRRITANT_DURATION", ((H.char_effect_dur(H.u(ctx), "bile_irritant", "") > 0) and ((H.char_effect_dur(H.u(ctx), "bile_irritant", "") + 120) + services.random.native_int(0, H.round_half_away(90))) or (240 + services.random.native_int(0, H.round_half_away(180)))))
            H.set_var("global", nil, ctx, "MORALE_MULTIPLIER", (H.global_var_num("MORALE_MULTIPLIER")) * ((H.truthy(H.char_has_trait(H.u(ctx), "SQUEAMISH"))) and (4) or (2)))
            H.eoc_add_effect(H.u(ctx), "bile_irritant", H.global_var_num("BILE_IRRITANT_DURATION"), nil, nil, nil)
        end
        if not (H.char_has_any_trait(H.u(ctx), { "SAPROVORE", "EATDEAD", "THRESH_SLIME" })) then
            do local _g = H.safe_id('morale', "morale_bile"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor((H.global_var_num("MORALE_MULTIPLIER") * 3)), math.floor((H.global_var_num("MORALE_MULTIPLIER") * 6)), { duration = services.time.duration_from_turns(math.floor(H.global_var_num("BILE_STINK_DURATION"))), decay_start = services.time.duration_from_turns(math.floor((H.global_var_num("BILE_STINK_DURATION") / 2))) }) end end
        else
            do local _g = H.safe_id('morale', "morale_bile"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(H.global_var_num("MORALE_MULTIPLIER")), math.floor((H.global_var_num("MORALE_MULTIPLIER") * 2)), { duration = services.time.duration_from_turns(math.floor((H.global_var_num("BILE_STINK_DURATION") / 2))), decay_start = services.time.duration_from_turns(math.floor((H.global_var_num("BILE_STINK_DURATION") / 4))) }) end end
        end
        return true
    end
    return false
    end

    EOC["EOC_guilt_attack"] = function(ctx)
    H.set_var("global", nil, ctx, "portal_dungeon_carry_strength", math.max((H.global_var_num("portal_dungeon_carry_strength") - 1), (-75)))
    H.eoc_add_effect(H.u(ctx), "strengthened_gravity", H.rand_int(14400, 21600), nil, nil, nil)
    return true
    end

    COND["EOC_impossible_shape_attack"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (not (H.char_has_trait(H.u(ctx), "anti_shape") == 1))
    end

    EOC["EOC_impossible_shape_attack"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (not (H.char_has_trait(H.u(ctx), "anti_shape") == 1)) then
        if H.var_num(H.u(ctx), "madness") >= 10 then
            H.eoc_add_effect(H.u(ctx), "nightmares", 64800, nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "disrupted_sleep", 64800, nil, nil, nil)
            do local _g = H.safe_id('morale', "morale_impossible_shape"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -60, { duration = services.time.duration_from_turns(129600), decay_start = services.time.duration_from_turns(86400) }) end end
            local _a26 = H.u(ctx)
            if _a26 then services.characters.adjust(_a26, { pain = 3 }) end
            H.set_var("actor", H.u(ctx), ctx, "madness", 0)
            services.messages.add(ctx:expand_text(services.translate("Your mind lurches, the shapes and figures dance across your vision, you feel like your head is going to explode.")), "neutral")
        else
            local _a27 = H.u(ctx)
            if _a27 then services.characters.adjust(_a27, { pain = 3 }) end
            H.set_var("actor", H.u(ctx), ctx, "madness", (H.var_num(H.u(ctx), "madness")) + (1))
            services.messages.add(ctx:expand_text(services.translate("You can't look away from the impossible shape, staring at it is making you feel sick, you have to get away!")), "neutral")
        end
        return true
    else
        if ((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false then
            services.messages.add(ctx:expand_text(services.translate("You could never describe its appearance, but you perceive the impossible shape as you would any other.")), "neutral")
        end
        return false
    end
    end

    COND["EOC_ink_grand_spray"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "ink_gland_ink") > 1
    end

    EOC["EOC_ink_grand_spray"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "ink_gland_ink") > 1 then
        H.eoc_cast_spell(H.u(ctx), "ink_gland_spray", false, nil)
        services.messages.add(ctx:expand_text(services.translate("Your ink glands spray some ink into your attacker's eyes!")), "good")
        H.eoc_add_effect(H.u(ctx), "ink_gland_ink", -1, nil, (H.creature_effect_intensity(H.u(ctx), "ink_gland_ink") - 1), nil)
        return true
    end
    return false
    end

    EOC["EOC_sloth_attack"] = function(ctx)
    H.set_var("global", nil, ctx, "portal_dungeon_slow_strength", math.max((H.global_var_num("portal_dungeon_slow_strength") - 1), (-75)))
    H.eoc_add_effect(H.u(ctx), "slowed_time", H.rand_int(14400, 21600), nil, nil, nil)
    return true
    end

    COND["EOC_social1_bonus"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "SOCIAL1") and (not (H.char_has_flag(H.u(ctx), "PSYCHOPATH"))) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (H.chars_nearby(H.u(ctx), 30, "any") > 0) and (not (H.has_effect(H.u(ctx), "narcosis")))
    end

    EOC["EOC_social1_bonus"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "SOCIAL1") and (not (H.char_has_flag(H.u(ctx), "PSYCHOPATH"))) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (H.chars_nearby(H.u(ctx), 30, "any") > 0) and (not (H.has_effect(H.u(ctx), "narcosis"))) then
        do local _eg = H.safe_id('effect', "social_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "social_satisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "social_satisfied", 7200, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_social2_bonus"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "SOCIAL2") and (not (H.char_has_flag(H.u(ctx), "PSYCHOPATH"))) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (H.chars_nearby(H.u(ctx), 30, "allies") > 0) and (not (H.has_effect(H.u(ctx), "narcosis")))
    end

    EOC["EOC_social2_bonus"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "SOCIAL2") and (not (H.char_has_flag(H.u(ctx), "PSYCHOPATH"))) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (H.chars_nearby(H.u(ctx), 30, "allies") > 0) and (not (H.has_effect(H.u(ctx), "narcosis"))) then
        do local _eg = H.safe_id('effect', "social_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "social_satisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "social_satisfied", 21600, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_social2_penalty"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "SOCIAL2") and (H.chars_nearby(H.u(ctx), 30, "allies") == 0) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (not (H.has_effect(H.u(ctx), "valium"))) and (not (H.has_effect(H.u(ctx), "took_xanax"))) and (not (H.has_effect(H.u(ctx), "drunk"))) and (not (H.has_effect(H.u(ctx), "narcosis")))
    end

    EOC["EOC_social2_penalty"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "SOCIAL2") and (H.chars_nearby(H.u(ctx), 30, "allies") == 0) and (not (H.has_effect(H.u(ctx), "took_prozac"))) and (not (H.has_effect(H.u(ctx), "valium"))) and (not (H.has_effect(H.u(ctx), "took_xanax"))) and (not (H.has_effect(H.u(ctx), "drunk"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) then
        do local _eg = H.safe_id('effect', "social_satisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "social_dissatisfied", -1, nil, (H.creature_effect_intensity(H.u(ctx), "social_dissatisfied") + 1), nil)
        services.messages.add(ctx:expand_text(services.translate("You could use some friendly company.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_social_reset_drugs"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "valium")) or (H.has_effect(H.u(ctx), "took_xanax"))) and ((H.has_effect(H.u(ctx), "social_dissatisfied")) or (H.has_effect(H.u(ctx), "social_dissatisfied")))
    end

    EOC["EOC_social_reset_drugs"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "valium")) or (H.has_effect(H.u(ctx), "took_xanax"))) and ((H.has_effect(H.u(ctx), "social_dissatisfied")) or (H.has_effect(H.u(ctx), "social_dissatisfied"))) then
        do local _eg = H.safe_id('effect', "asocial_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "social_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_social_reset_sleep"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "narcosis")) or (H.has_effect(H.u(ctx), "sleep"))) and ((H.has_effect(H.u(ctx), "social_dissatisfied")) or (H.has_effect(H.u(ctx), "social_dissatisfied")))
    end

    EOC["EOC_social_reset_sleep"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "narcosis")) or (H.has_effect(H.u(ctx), "sleep"))) and ((H.has_effect(H.u(ctx), "social_dissatisfied")) or (H.has_effect(H.u(ctx), "social_dissatisfied"))) then
        do local _eg = H.safe_id('effect', "asocial_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "social_dissatisfied"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_time_freeze"] = function(ctx)
        return H.has_effect(H.u(ctx), "riding")
    end

    EOC["EOC_time_freeze"] = function(ctx)
    if H.has_effect(H.u(ctx), "riding") then
        services.messages.add(ctx:expand_text(services.translate("You cannot activate Time Dilation while mounted.")), "info")
        H.run_eoc("refund_power", ctx, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You activate your Time Dilation.")), "info")
        local _u1 = H.u(ctx)
        if _u1 then services.characters.adjust(_u1, { moves = -math.floor((H.char_bionic_power(H.u(ctx), "power") / (-100000000)) * 100) }) end
        H.set_bionic_power(H.u(ctx), 0, "=")
        services.messages.add(ctx:expand_text(services.translate("Your speed suddenly increases!")), "good")
        if services.random.native_probability(1, (3)) then
            services.messages.add(ctx:expand_text(services.translate("Your muscles tear with the strain!")), "good")
            H.set_char_hp(H.u(ctx), "arm_l", services.random.native_float(5, 10), "-=")
            H.set_char_hp(H.u(ctx), "arm_r", services.random.native_float(5, 10), "-=")
            H.set_char_hp(H.u(ctx), "leg_l", services.random.native_float(7, 12), "-=")
            H.set_char_hp(H.u(ctx), "leg_r", services.random.native_float(7, 12), "-=")
            H.set_char_hp(H.u(ctx), "torso", services.random.native_float(5, 15), "-=")
        end
        if services.random.native_probability(1, (5)) then
            H.eoc_add_effect(H.u(ctx), "teleglow", H.rand_int(300, 2400), nil, nil, nil)
        end
        return false
    end
    end

    COND["PAINREC1_EOC"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC1") == 1)
    end

    EOC["PAINREC1_EOC"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC1") == 1) then
        local _a34 = H.u(ctx)
        if _a34 then services.characters.adjust(_a34, { pain = math.floor(-(3)) }) end
        return true
    end
    return false
    end

    COND["PAINREC2_EOC"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC2") == 1)
    end

    EOC["PAINREC2_EOC"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC2") == 1) then
        local _a35 = H.u(ctx)
        if _a35 then services.characters.adjust(_a35, { pain = math.floor(-(4)) }) end
        return true
    end
    return false
    end

    COND["PAINREC3_EOC"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC3") == 1)
    end

    EOC["PAINREC3_EOC"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC3") == 1) then
        local _a36 = H.u(ctx)
        if _a36 then services.characters.adjust(_a36, { pain = math.floor(-(5)) }) end
        return true
    end
    return false
    end

    EOC["add_effect"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), H.var_str("context", nil, ctx, "effect", ""), (ctx:get_number("duration") or 0), nil, nil, nil)
    return true
    end

    COND["bad_food_mood_debuff"] = function(ctx)
        return H.has_effect(H.u(ctx), "bad_food_ennui")
    end

    EOC["bad_food_mood_debuff"] = function(ctx)
    if H.has_effect(H.u(ctx), "bad_food_ennui") then
        do local _g = H.safe_id('morale', "morale_bad_protein_bar"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor((H.char_vitamin(H.u(ctx), "bad_food") / (-10))), math.floor((H.char_vitamin(H.u(ctx), "bad_food") / (-4))), { duration = services.time.duration_from_turns(86400), decay_start = services.time.duration_from_turns(86400) }) end end
        return true
    else
        do local _g = H.safe_id('morale', "morale_bad_protein_bar"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
        return false
    end
    end

    EOC["bad_hallucinations"] = function(ctx)
    do
        local _ids, _wts = {}, {}
        table.insert(_ids, "creature_hallucinations"); table.insert(_wts, math.max(0, 20))
        table.insert(_ids, "visuals"); table.insert(_wts, math.max(0, 10))
        table.insert(_ids, "hallucination_swarm"); table.insert(_wts, math.max(0, 4))
        local _wi = services.random.weighted_index(_wts)
        if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
    end
    return true
    end

    EOC["bile_in_eyes"] = function(ctx)
    return true
    end

    EOC["bile_stink"] = function(ctx)
    return true
    end

    EOC["bile_unstink"] = function(ctx)
    return true
    end

    COND["creature_hallucinations_fears"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).avatar == true
    end

    eoc_creature_hallucinations_fears = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).avatar == true then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_YOUR_FEARS"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, hallucinations = math.floor((1 + services.random.native_int(0, H.round_half_away(2)))), max_radius = 40, lifespan = { minimum = services.time.duration_from_turns(3600), maximum = services.time.duration_from_turns(14400) } }); 
        end end
        return true
    end
    return false
    end
    EOC["creature_hallucinations_fears"] = eoc_creature_hallucinations_fears

    COND["eoc_asocial_dissatisfied"] = function(ctx)
        return H.has_effect(H.u(ctx), "asocial_dissatisfied")
    end

    EOC["eoc_asocial_dissatisfied"] = function(ctx)
    if H.has_effect(H.u(ctx), "asocial_dissatisfied") then
        do local _g = H.safe_id('morale', "morale_social"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor((H.creature_effect_intensity(H.u(ctx), "asocial_dissatisfied") * (-7))), -21, { duration = services.time.duration_from_turns(86400), decay_start = services.time.duration_from_turns(86400) }) end end
        return true
    else
        do local _g = H.safe_id('morale', "morale_asocial_dissatisfied"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
        return false
    end
    end

    COND["eoc_asocial_satisfied"] = function(ctx)
        return H.has_effect(H.u(ctx), "asocial_satisfied")
    end

    EOC["eoc_asocial_satisfied"] = function(ctx)
    if H.has_effect(H.u(ctx), "asocial_satisfied") then
        do local _g = H.safe_id('morale', "morale_asocial"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 10, 10, { duration = services.time.duration_from_turns(86400), decay_start = services.time.duration_from_turns(86400) }) end end
        return true
    else
        do local _g = H.safe_id('morale', "morale_asocial"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
        return false
    end
    end

    COND["eoc_boomered_apply_conjunctivitis"] = function(ctx)
        return (("boomered" == (H.var_str("context", nil, ctx, "effect", ""))) and ("eyes" == (H.var_str("context", nil, ctx, "bodypart", ""))) and (not (H.char_has_trait(H.u(ctx), "COMPOUND_EYES") == 1)) and (not (H.char_has_trait(H.u(ctx), "SEESLEEP") == 1)) and (not (H.char_has_bionic(H.u(ctx), "armor_bio_eyes"))) and (H.char_coverage(H.u(ctx), "eyes") < services.random.native_int(0, H.round_half_away(100))) and services.random.native_probability((2), (3))) == true
    end

    EOC["eoc_boomered_apply_conjunctivitis"] = function(ctx)
    if ("boomered" == (H.var_str("context", nil, ctx, "effect", ""))) and ("eyes" == (H.var_str("context", nil, ctx, "bodypart", ""))) and (not (H.char_has_trait(H.u(ctx), "COMPOUND_EYES") == 1)) and (not (H.char_has_trait(H.u(ctx), "SEESLEEP") == 1)) and (not (H.char_has_bionic(H.u(ctx), "armor_bio_eyes"))) and (H.char_coverage(H.u(ctx), "eyes") < services.random.native_int(0, H.round_half_away(100))) and services.random.native_probability((2), (3)) then
        if H.has_effect(H.u(ctx), "conjunctivitis", "eyes") then
            do local _eg = H.safe_id('effect', "conjunctivitis"); local _bp = ("eyes" ~= nil) and H.safe_id('body_part', "eyes") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        H.eoc_add_effect(H.u(ctx), "conjunctivitis", (((1 - (H.char_coverage(H.u(ctx), "eyes") / 100)) * services.random.native_int(0, H.round_half_away(345600))) + 86400), "eyes", nil, nil)
        return true
    end
    return false
    end

    EOC["eoc_conjunctivitis_itch"] = function(ctx)
    return true
    end

    COND["eoc_conjunctivitis_sting"] = function(ctx)
        return (H.has_effect(H.u(ctx), "conjunctivitis", "eyes")) and (not (H.has_effect(H.u(ctx), "sleep")))
    end

    EOC["eoc_conjunctivitis_sting"] = function(ctx)
    if (H.has_effect(H.u(ctx), "conjunctivitis", "eyes")) and (not (H.has_effect(H.u(ctx), "sleep"))) then
        H.eoc_add_effect(H.u(ctx), "smoke_eyes", 300, "eyes", (H.creature_effect_intensity(H.u(ctx), "smoke_eyes", "eyes") + 1), nil)
        return true
    end
    return false
    end

    COND["eoc_social_dissatisfied"] = function(ctx)
        return H.has_effect(H.u(ctx), "social_dissatisfied")
    end

    EOC["eoc_social_dissatisfied"] = function(ctx)
    if H.has_effect(H.u(ctx), "social_dissatisfied") then
        do local _g = H.safe_id('morale', "morale_asocial"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor((H.creature_effect_intensity(H.u(ctx), "social_dissatisfied") * (-7))), -21, { duration = services.time.duration_from_turns(86400), decay_start = services.time.duration_from_turns(86400) }) end end
        return true
    else
        do local _g = H.safe_id('morale', "morale_social_dissatisfied"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
        return false
    end
    end

    COND["eoc_social_satisfied"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CANNIBAL") == 1) and (H.char_has_trait(H.u(ctx), "PSYCHOPATH") == 1)
    end

    EOC["eoc_social_satisfied"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CANNIBAL") == 1) and (H.char_has_trait(H.u(ctx), "PSYCHOPATH") == 1) then
        do local _g = H.safe_id('morale', "morale_social"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 6, 6, { duration = services.time.duration_from_turns(86400), decay_start = services.time.duration_from_turns(86400) }) end end
        return true
    else
        do local _g = H.safe_id('morale', "morale_social"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
        return false
    end
    end

    EOC["formication"] = function(ctx)
    services.messages.add((services.snippets.native_random("schizo_formication") or ''), "bad")
    H.eoc_add_effect(H.u(ctx), "formication", 2700, "RANDOM", nil, nil)
    return true
    end

    EOC["going_east"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_travel_direction", "east")
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_picked_direction", "yes")
    return true
    end

    EOC["going_north"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_travel_direction", "north")
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_picked_direction", "yes")
    return true
    end

    EOC["going_south"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_travel_direction", "south")
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_picked_direction", "yes")
    return true
    end

    EOC["going_west"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_travel_direction", "west")
    H.set_var("actor", H.u(ctx), ctx, "dialogue_travel_direction_picked_direction", "yes")
    return true
    end

    EOC["grandiose"] = function(ctx)
    services.messages.add((services.snippets.native_random("schizo_delusion_grandiose") or ''), "neutral")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 100, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    return true
    end

    COND["hallucinate_effect"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.has_effect(H.u(ctx), "took_thorazine"))) and ((H.char_has_trait(H.u(ctx), "SCHIZOPHRENIC") == 1) or (H.has_effect(H.u(ctx), "hallu")))
    end

    EOC["hallucinate_effect"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.has_effect(H.u(ctx), "took_thorazine"))) and ((H.char_has_trait(H.u(ctx), "SCHIZOPHRENIC") == 1) or (H.has_effect(H.u(ctx), "hallu"))) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "minor_hallucinations"); table.insert(_wts, math.max(0, 10))
            table.insert(_ids, "intermediate_hallucinations"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "bad_hallucinations"); table.insert(_wts, math.max(0, 4))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end

    COND["hallucination_swarm"] = function(ctx)
        return H.mons_nearby(H.u(ctx), {  }, 1000, nil) > 1
    end

    EOC["hallucination_swarm"] = function(ctx)
    if H.mons_nearby(H.u(ctx), {  }, 1000, nil) > 1 then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "") or H.safe_id('monster_group', ""); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, hallucinations = math.floor(services.random.native_int(50, 100)), max_radius = 50, lifespan = { minimum = services.time.duration_from_turns(7200), maximum = services.time.duration_from_turns(32400) } }); 
        end end
        return true
    end
    return false
    end

    COND["hay_fever_spring_fall"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SEASONAL_ALLERGIES") == 1) and ((services.time_snapshot().season_id == string.lower("spring")) or (services.time_snapshot().season_id == string.lower("autumn"))) and (not (H.has_effect(H.u(ctx), "took_flumed"))) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and (not (H.has_effect(H.u(ctx), "hay_fever")))
    end

    EOC["hay_fever_spring_fall"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SEASONAL_ALLERGIES") == 1) and ((services.time_snapshot().season_id == string.lower("spring")) or (services.time_snapshot().season_id == string.lower("autumn"))) and (not (H.has_effect(H.u(ctx), "took_flumed"))) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and (not (H.has_effect(H.u(ctx), "hay_fever"))) then
        services.messages.add(ctx:expand_text(services.translate("Your eyes water and your nose itches.")), "bad")
        H.eoc_add_effect(H.u(ctx), "hay_fever", (services.random.native_int(0, H.round_half_away(28800)) + 600), nil, nil, nil)
        return true
    end
    return false
    end

    COND["hay_fever_summer"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SEASONAL_ALLERGIES") == 1) and (services.time_snapshot().season_id == string.lower("SUMMER")) and (not (H.has_effect(H.u(ctx), "took_flumed"))) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and (not (H.has_effect(H.u(ctx), "hay_fever")))
    end

    EOC["hay_fever_summer"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SEASONAL_ALLERGIES") == 1) and (services.time_snapshot().season_id == string.lower("SUMMER")) and (not (H.has_effect(H.u(ctx), "took_flumed"))) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and (not (H.has_effect(H.u(ctx), "hay_fever"))) then
        services.messages.add(ctx:expand_text(services.translate("Your eyes water and your nose itches.")), "bad")
        H.eoc_add_effect(H.u(ctx), "hay_fever", (services.random.native_int(0, H.round_half_away(28800)) + 600), nil, nil, nil)
        return true
    end
    return false
    end

    eoc_intermediate_hallucinations = function(ctx)
    do
        local _ids, _wts = {}, {}
        table.insert(_ids, "self_shout"); table.insert(_wts, math.max(0, 30))
        table.insert(_ids, "hear_false_sound"); table.insert(_wts, math.max(0, 20))
        table.insert(_ids, "formication"); table.insert(_wts, math.max(0, 20))
        table.insert(_ids, "numbness"); table.insert(_wts, math.max(0, 15))
        table.insert(_ids, "shaking"); table.insert(_wts, math.max(0, 10))
        local _wi = services.random.weighted_index(_wts)
        if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
    end
    return true
    end
    EOC["intermediate_hallucinations"] = eoc_intermediate_hallucinations

    EOC["minor_hallucinations"] = function(ctx)
    do
        local _ids, _wts = {}, {}
        table.insert(_ids, "paranoid"); table.insert(_wts, math.max(0, 75))
        table.insert(_ids, "grandiose"); table.insert(_wts, math.max(0, 25))
        table.insert(_ids, "self_talk"); table.insert(_wts, math.max(0, 14))
        table.insert(_ids, "weapon_talk_hallucination"); table.insert(_wts, math.max(0, 14))
        table.insert(_ids, "false_npc_talk"); table.insert(_wts, math.max(0, 12))
        local _wi = services.random.weighted_index(_wts)
        if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
    end
    return true
    end

    EOC["numbness"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel so numb…")), "mixed")
    H.eoc_add_effect(H.u(ctx), "pkill1_generic", 900, nil, nil, nil)
    return true
    end

    EOC["paranoid"] = function(ctx)
    services.messages.add((services.snippets.native_random("schizo_delusion_paranoid") or ''), "neutral")
    do local _g = H.safe_id('morale', "morale_feeling_bad"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -100, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    return true
    end

    COND["rashy_skin"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SKIN_RASHY") == 1) and (not (H.has_effect(H.u(ctx), "formication")))
    end

    EOC["rashy_skin"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SKIN_RASHY") == 1) and (not (H.has_effect(H.u(ctx), "formication"))) then
        H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
        return true
    end
    return false
    end

    EOC["scenario_paralyzepoison"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "paralyzepoison", 600, nil, 3, nil)
    return true
    end

    COND["seasonal_affective_fall"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SEASONAL_AFFECTIVE") == 1) and (services.time_snapshot().season_id == string.lower("autumn")) and (not (H.has_effect(H.u(ctx), "took_prozac")))
    end

    EOC["seasonal_affective_fall"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SEASONAL_AFFECTIVE") == 1) and (services.time_snapshot().season_id == string.lower("autumn")) and (not (H.has_effect(H.u(ctx), "took_prozac"))) then
        services.messages.add(ctx:expand_text(services.translate("It's only fall, but you already miss the summer sun.")), "bad")
        do local _g = H.safe_id('morale', "morale_feeling_bad"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -15, -15, { duration = services.time.duration_from_turns(math.floor((services.random.native_int(0, H.round_half_away(216000)) + 86400))), decay_start = services.time.duration(30, 'minutes') }) end end
        return true
    end
    return false
    end

    COND["seasonal_affective_winter"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SEASONAL_AFFECTIVE") == 1) and (services.time_snapshot().season_id == string.lower("winter")) and (not (H.has_effect(H.u(ctx), "took_prozac")))
    end

    EOC["seasonal_affective_winter"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SEASONAL_AFFECTIVE") == 1) and (services.time_snapshot().season_id == string.lower("winter")) and (not (H.has_effect(H.u(ctx), "took_prozac"))) then
        services.messages.add(ctx:expand_text(services.translate("The long, cold nights really get you feeling down.")), "bad")
        do local _g = H.safe_id('morale', "morale_feeling_bad"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -15, -15, { duration = services.time.duration_from_turns(math.floor((services.random.native_int(0, H.round_half_away(432000)) + 86400))), decay_start = services.time.duration(30, 'minutes') }) end end
        return true
    end
    return false
    end

    COND["sneeze"] = function(ctx)
        return (H.has_effect(H.u(ctx), "hay_fever")) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and (not (H.has_effect(H.u(ctx), "narcosis")))
    end

    EOC["sneeze"] = function(ctx)
    if (H.has_effect(H.u(ctx), "hay_fever")) and (not (H.has_effect(H.u(ctx), "took_antihistamine"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) then
        services.messages.add(ctx:expand_text(services.translate("You sneeze!")), "bad")
        H.eoc_add_effect(H.u(ctx), "sneezing", 1, nil, nil, nil)
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 10, "speech", ctx:expand_text(services.translate("a sneeze!")), false) end end
        return true
    end
    return false
    end

    EOC["visuals"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your vision becomes very distorted…")), "bad")
    H.eoc_add_effect(H.u(ctx), "visuals", H.rand_int(15, 60), nil, nil, nil)
    return true
    end

    COND["vitrified_bleed_check"] = function(ctx)
        return (H.has_effect(H.u(ctx), "VITRIFYING")) and (H.has_effect(H.u(ctx), "bleed"))
    end

    EOC["vitrified_bleed_check"] = function(ctx)
    if (H.has_effect(H.u(ctx), "VITRIFYING")) and (H.has_effect(H.u(ctx), "bleed")) then
        do
            local switch_val = H.var_num(H.u(ctx), "vitri_vitrified")
            if switch_val == 0 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Bleed_1") or ''), "good")
            elseif switch_val == 3 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Bleed_2") or ''), "good")
            elseif switch_val == 5 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Bleed_3") or ''), "good")
            end
        end
        return true
    end
    return false
    end

    COND["sunrise_morale_buff"] = function(ctx)
        return (services.gameplay.environment.dimension() == "default") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and H.test_eoc("EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES", ctx)
    end

    EOC["sunrise_morale_buff"] = function(ctx)
    if (services.gameplay.environment.dimension() == "default") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and H.test_eoc("EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES", ctx) then
        if ((services.weather.current().weather and services.weather.current().weather.value) == "sunny") or ((services.weather.current().weather and services.weather.current().weather.value) == "clear") then
            if (H.char_has_trait(H.u(ctx), "SPIRITUAL") == 1) and services.random.native_probability((1), (2)) then
                services.messages.add(ctx:expand_text(services.translate("As you gaze upon the sunrise, you feel enraptured by its ethereal beauty.")), "good")
                do local _g = H.safe_id('morale', "morale_sunrise"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 15, 15, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
            else
                if services.random.native_probability((1), (5)) then
                    services.messages.add(ctx:expand_text(services.translate("The sunrise is especially beautiful today.")), "good")
                    do local _g = H.safe_id('morale', "morale_sunrise"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 15, 15, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
                else
                    services.messages.add(ctx:expand_text(services.translate("The sunrise always makes you a feel a little bit better.")), "good")
                    do local _g = H.safe_id('morale', "morale_sunrise"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 10, 10, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
                end
            end
        else
            services.messages.add(ctx:expand_text(services.translate("The sunrise is hidden behind clouds, but it is still a bright, new day.")), "good")
            do local _g = H.safe_id('morale', "morale_sunrise"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 5, 5, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(1800) }) end end
        end
        return true
    end
    return false
    end

    COND["sunset_morale_buff"] = function(ctx)
        return (services.gameplay.environment.dimension() == "default") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and H.test_eoc("EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES", ctx)
    end

    EOC["sunset_morale_buff"] = function(ctx)
    if (services.gameplay.environment.dimension() == "default") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and H.test_eoc("EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES", ctx) then
        if ((services.weather.current().weather and services.weather.current().weather.value) == "sunny") or ((services.weather.current().weather and services.weather.current().weather.value) == "clear") then
            if (H.char_has_trait(H.u(ctx), "SPIRITUAL") == 1) and services.random.native_probability((1), (2)) then
                services.messages.add(ctx:expand_text(services.translate("As you gaze upon the sunset, you feel enraptured by its ethereal beauty.")), "good")
                do local _g = H.safe_id('morale', "morale_sunset"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 15, 15, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
            else
                if services.random.native_probability((1), (5)) then
                    services.messages.add(ctx:expand_text(services.translate("The sunset is especially beautiful today.")), "good")
                    do local _g = H.safe_id('morale', "morale_sunset"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 15, 15, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
                else
                    services.messages.add(ctx:expand_text(services.translate("The sunset always makes you a feel a little bit better.")), "good")
                    do local _g = H.safe_id('morale', "morale_sunset"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 10, 10, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
                end
            end
        else
            services.messages.add(ctx:expand_text(services.translate("The sunset is hidden behind clouds, but you can still see the pretty amber hue.")), "good")
            do local _g = H.safe_id('morale', "morale_sunset"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 5, 5, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(1800) }) end end
        end
        return true
    end
    return false
    end

    COND["EOC_GIVE_HEALTH_MESSAGE"] = function(ctx)
        return ((not (H.has_effect(H.u(ctx), "pre_common_cold"))) and (not (H.has_effect(H.u(ctx), "common_cold"))) and (not (H.has_effect(H.u(ctx), "pre_flu"))) and (not (H.has_effect(H.u(ctx), "flu")))) and (H.global_var_num("dream_counter") == 0)
    end

    EOC["EOC_GIVE_HEALTH_MESSAGE"] = function(ctx)
    if ((not (H.has_effect(H.u(ctx), "pre_common_cold"))) and (not (H.has_effect(H.u(ctx), "common_cold"))) and (not (H.has_effect(H.u(ctx), "pre_flu"))) and (not (H.has_effect(H.u(ctx), "flu")))) and (H.global_var_num("dream_counter") == 0) then
        do
            local switch_val = H.char_health(H.u(ctx))
            if switch_val == -100 then
                services.messages.add((services.snippets.native_random("health_horrible") or ''), "bad")
            elseif switch_val == -50 then
                services.messages.add((services.snippets.native_random("health_very_bad") or ''), "bad")
            elseif switch_val == -10 then
                services.messages.add((services.snippets.native_random("health_bad") or ''), "bad")
            elseif switch_val == 10 then
                services.messages.add(ctx:expand_text(services.translate("")), "neutral")
            elseif switch_val == 50 then
                services.messages.add((services.snippets.native_random("health_good") or ''), "good")
            elseif switch_val == 100 then
                services.messages.add((services.snippets.native_random("health_very_good") or ''), "good")
            elseif switch_val == 200 then
                services.messages.add((services.snippets.native_random("health_great") or ''), "good")
            end
        end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return true
    end
    return false
    end

    COND["EOC_GIVE_NIGHTMARES"] = function(ctx)
        return (H.has_effect(H.u(ctx), "nightmares")) and (H.global_var_num("dream_counter") == 0)
    end

    EOC["EOC_GIVE_NIGHTMARES"] = function(ctx)
    if (H.has_effect(H.u(ctx), "nightmares")) and (H.global_var_num("dream_counter") == 0) then
        services.messages.add((services.snippets.native_random("nightmares") or ''), "bad")
        do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-30, -15)), -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return true
    end
    return false
    end

    COND["creature_hallucinations"] = function(ctx)
        return (services.random.native_int(0, H.round_half_away(3)) < 3) and (H.mons_nearby(H.u(ctx), {  }, 1000, nil) > 0) and ((H.char_snap(H.u(ctx)) or {}).avatar == true)
    end

    EOC["creature_hallucinations"] = function(ctx)
    if (services.random.native_int(0, H.round_half_away(3)) < 3) and (H.mons_nearby(H.u(ctx), {  }, 1000, nil) > 0) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "") or H.safe_id('monster_group', ""); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, hallucinations = math.floor((1 + services.random.native_int(0, H.round_half_away(4)))), lifespan = { minimum = services.time.duration_from_turns(7200), maximum = services.time.duration_from_turns(32400) } }); 
        end end
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "creature_hallucinations"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_NONE"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    else
        eoc_creature_hallucinations_fears(H.sub_ctx(ctx))
        return false
    end
    end

    COND["shaking"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "valium"))
    end

    EOC["shaking"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "valium")) then
        services.messages.add(ctx:expand_text(services.translate("You begin to shake uncontrollably.")), "mixed")
        H.eoc_add_effect(H.u(ctx), "shakes", H.rand_int(120, 300), nil, nil, nil)
        return true
    else
        eoc_intermediate_hallucinations(H.sub_ctx(ctx))
        return false
    end
    end

end
