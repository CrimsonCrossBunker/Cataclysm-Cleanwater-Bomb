-- Domain EOC handlers: aftershock_exoplanet / eoc_exoplanet_environment
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    COND["EOC_AFS_MEDIGEL_ADD"] = function(ctx)
        return (H.has_effect(H.u(ctx), "afs_medigel_eff_trigger")) and ("disinfected" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_AFS_MEDIGEL_ADD"] = function(ctx)
    if (H.has_effect(H.u(ctx), "afs_medigel_eff_trigger")) and ("disinfected" == (H.var_str("context", nil, ctx, "effect", ""))) then
        H.set_var("actor", H.u(ctx), ctx, "heal_part", H.var_str("context", nil, ctx, "bodypart", ""))
        H.eoc_add_effect(H.u(ctx), "afs_medigel_eff", 259200, H.var_str("actor", H.u(ctx), ctx, "heal_part", ""), nil, nil)
        return true
    end
    return false
    end

    COND["EOC_AFS_MEDIGEL_REMOVE"] = function(ctx)
        return ("disinfected" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.has_effect(H.u(ctx), "afs_medigel_eff", H.var_str("context", nil, ctx, "bodypart", "")))
    end

    EOC["EOC_AFS_MEDIGEL_REMOVE"] = function(ctx)
    if ("disinfected" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.has_effect(H.u(ctx), "afs_medigel_eff", H.var_str("context", nil, ctx, "bodypart", ""))) then
        do local _eg = H.safe_id('effect', "afs_medigel_eff"); local _bp = (H.var_str("context", nil, ctx, "bodypart", "") ~= nil) and H.safe_id('body_part', H.var_str("context", nil, ctx, "bodypart", "")) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_AFS_STIMPACK"] = function(ctx)
        return ("afs_stimpack" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_AFS_STIMPACK"] = function(ctx)
    if "afs_stimpack" == (H.var_str("context", nil, ctx, "itype", "")) then
        local _a1 = H.u(ctx)
        if _a1 then services.characters.adjust(_a1, { pain = math.floor(-(80)) }) end
        H.set_char_val_extra(H.u(ctx), "stamina", 2500, "+=")
        return true
    end
    return false
    end

    EOC["afs_cryosuit_ui_eoc"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "_update_ui" }, {  })
    return true
    end

    COND["afs_eoc_blood_brain_heal"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "afs_bio_blood_brain")
    end

    EOC["afs_eoc_blood_brain_heal"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "afs_bio_blood_brain") then
        H.set_char_hp(H.u(ctx), "head", 1, "=")
        return true
    end
    return false
    end

    EOC["afs_eoc_chembaseline"] = function(ctx)
    do local _eg = H.safe_id('effect', "decreased_performance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _g = H.safe_id('morale', "morale_afs_drugs"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 60, { duration = services.time.duration_from_turns(129600), decay_start = services.time.duration_from_turns(86400) }) end end
    return true
    end

    EOC["afs_eoc_chemhealing"] = function(ctx)
    do local _eg = H.safe_id('effect', "post_healing_injection"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    COND["afs_eoc_chemhealing_pkill"] = function(ctx)
        return (services.random.native_probability(1, (40))) == true
    end

    EOC["afs_eoc_chemhealing_pkill"] = function(ctx)
    if services.random.native_probability(1, (40)) then
        local _a9 = H.u(ctx)
        if _a9 then services.characters.adjust(_a9, { pain = -1 }) end
        return true
    end
    return false
    end

    EOC["afs_eoc_chemspeed"] = function(ctx)
    do local _eg = H.safe_id('effect', "post_speed_injection"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    EOC["afs_eoc_chemstrength"] = function(ctx)
    do local _eg = H.safe_id('effect', "post_strength_injection"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    EOC["afs_eoc_hangover_baseline"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "decreased_performance", 21600, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "disrupted_sleep", 28800, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_afs_drugs"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -60, { duration = services.time.duration_from_turns(129600), decay_start = services.time.duration_from_turns(86400) }) end end
    return true
    end

    EOC["afs_eoc_hangover_healing"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "post_healing_injection", 21600, "torso", nil, nil)
    H.set_char_val_extra(H.u(ctx), "sleepiness", 80, "+=")
    do local _g = H.safe_id('morale', "morale_afs_drugs"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -60, { duration = services.time.duration_from_turns(129600), decay_start = services.time.duration_from_turns(86400) }) end end
    return true
    end

    EOC["afs_eoc_hangover_speed"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "post_speed_injection", 21600, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "disrupted_sleep", 28800, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_afs_drugs"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -60, { duration = services.time.duration_from_turns(129600), decay_start = services.time.duration_from_turns(86400) }) end end
    return true
    end

    EOC["afs_eoc_hangover_strength"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "post_strength_injection", 21600, nil, nil, nil)
    H.set_char_val_extra(H.u(ctx), "sleepiness", 80, "+=")
    do local _g = H.safe_id('morale', "morale_afs_drugs"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -60, { duration = services.time.duration_from_turns(129600), decay_start = services.time.duration_from_turns(86400) }) end end
    return true
    end

    COND["afs_night_messages"] = function(ctx)
        return (services.random.native_probability(1, (3)) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and ((services.weather.current().weather and services.weather.current().weather.value) == "clear") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) == true
    end

    EOC["afs_night_messages"] = function(ctx)
    if services.random.native_probability(1, (3)) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and ((services.weather.current().weather and services.weather.current().weather.value) == "clear") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        services.messages.add((services.snippets.native_random("AFS_NIGHT_MESSAGES_1") or ''), "neutral")
        return true
    end
    return false
    end

end
