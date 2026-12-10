-- Domain EOC handlers: Xedra_Evolved / eoc_vampire_blood
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_bloodthorne_druid_stop_bleeding_case_1
    local eoc_bloodthorne_druid_stop_bleeding_case_2
    local eoc_bloodthorne_druid_stop_bleeding_case_3
    local eoc_blood_addiction_snippet_type
    local eoc_break_vampire_truce_2
    local eoc_dhampir_bleed_stolen_blood
    local eoc_dhampir_gain_new_power_message
    local eoc_dhampir_gain_new_power_reset_value
    local eoc_dhampir_gain_new_weakness_message
    local eoc_hypnotic_gaze_activated_2
    local eoc_vampire_bleed_stolen_blood
    local eoc_vampire_earth_slumber_activated_3
    local eoc_vampire_fear_gaze_activated_3
    local eoc_vampire_mist_form_trait_activated
    local eoc_vampire_zephyr_water_run_followup
    local eoc_stormwrought_blood_low_charge
    local eoc_vampire_blood_to_kcal_convert
    local eoc_dhampir_gain_new_power
    local eoc_dhampir_gain_weaknesses
    local eoc_vampire_earth_slumber_activated_2
    local eoc_vampire_fear_gaze_activated_2
    local eoc_stormwrought_blood_high_charge
    local eoc_vampire_blood_to_kcal_check_size_huge
    local eoc_stormwrought_blood_full_charge
    local eoc_vampire_blood_to_kcal_check_size_large
    local eoc_vampire_blood_to_kcal_check_size_small
    local eoc_vampire_blood_to_kcal_check_size_tiny

    COND["EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") == 1) and (not (H.has_effect(H.u(ctx), "effect_recent_vampire_drink")))
    end

    EOC["EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") == 1) and (not (H.has_effect(H.u(ctx), "effect_recent_vampire_drink"))) then
        H.eoc_add_effect(H.u(ctx), "effect_anathema_need_vampire_blood", -1, nil, (H.creature_effect_intensity(H.u(ctx), "effect_anathema_need_vampire_blood") + 1), nil)
        return true
    end
    return false
    end

    COND["EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD_DRAIN"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") == 1) and (not (H.has_effect(H.u(ctx), "effect_recent_vampire_drink")))
    end

    EOC["EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD_DRAIN"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") == 1) and (not (H.has_effect(H.u(ctx), "effect_recent_vampire_drink"))) then
        H.set_var("actor", H.u(ctx), ctx, "counter_anathema_need_vampire_blood", (H.var_num(H.u(ctx), "counter_anathema_need_vampire_blood")) + (H.creature_effect_intensity(H.u(ctx), "effect_anathema_need_vampire_blood")))
        if services.random.native_probability((H.var_num(H.u(ctx), "counter_anathema_need_vampire_blood")), (100)) then
            do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (1 + services.random.native_int(0, H.round_half_away(1))); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            H.set_var("actor", H.u(ctx), ctx, "counter_anathema_need_vampire_blood", 0)
        end
        return true
    end
    return false
    end

    COND["EOC_ARION_DRINK_BLOOD"] = function(ctx)
        return (ctx:get_number("damage") or 0) > 0
    end

    EOC["EOC_ARION_DRINK_BLOOD"] = function(ctx)
    if (ctx:get_number("damage") or 0) > 0 then
        H.set_var("context", nil, ctx, "arion_amount_drained", services.random.native_float(250, 650))
        if H.char_has_any_trait(H.npc(ctx), { "VAMPIRE", "DHAMPIR" }) then
            do local _a, _v = H.npc(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (ctx:get_number("arion_amount_drained") or 0); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            do local _a, _v = H.npc(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (ctx:get_number("arion_amount_drained") or 0); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            do local _a, _v = H.npc(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (ctx:get_number("arion_amount_drained") or 0); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        end
        return true
    end
    return false
    end

    EOC["EOC_BLOODHEAL_activated"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and (H.has_effect(H.u(ctx), "disabled", "arm_l")) then
        services.messages.add(ctx:expand_text(services.translate("But your left arm is too damaged.  Only time can heal it.")), "bad")
    else
        H.set_char_hp(H.u(ctx), "arm_l", math.min((((((5 + (H._jm_vampire_total_tier_one_traits(ctx) * 0.75)) + (H._jm_vampire_total_tier_two_traits(ctx) * 1)) + (H._jm_vampire_total_tier_three_traits(ctx) * 1.25)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H._jm_vampire_total_tier_five_traits(ctx) * 3.5)), 25), "+=")
    end
    if (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and (H.has_effect(H.u(ctx), "disabled", "arm_r")) then
        services.messages.add(ctx:expand_text(services.translate("But your right arm is too damaged.  Only time can heal it.")), "bad")
    else
        H.set_char_hp(H.u(ctx), "arm_r", math.min((((((5 + (H._jm_vampire_total_tier_one_traits(ctx) * 0.75)) + (H._jm_vampire_total_tier_two_traits(ctx) * 1)) + (H._jm_vampire_total_tier_three_traits(ctx) * 1.25)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H._jm_vampire_total_tier_five_traits(ctx) * 3.5)), 25), "+=")
    end
    if (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and (H.has_effect(H.u(ctx), "disabled", "leg_l")) then
        services.messages.add(ctx:expand_text(services.translate("But your left leg is too damaged.  Only time can heal it.")), "bad")
    else
        H.set_char_hp(H.u(ctx), "leg_l", math.min((((((5 + (H._jm_vampire_total_tier_one_traits(ctx) * 0.75)) + (H._jm_vampire_total_tier_two_traits(ctx) * 1)) + (H._jm_vampire_total_tier_three_traits(ctx) * 1.25)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H._jm_vampire_total_tier_five_traits(ctx) * 3.5)), 25), "+=")
    end
    if (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and (H.has_effect(H.u(ctx), "disabled", "leg_l")) then
        services.messages.add(ctx:expand_text(services.translate("But your right leg is too damaged.  Only time can heal it.")), "bad")
    else
        H.set_char_hp(H.u(ctx), "leg_r", math.min((((((5 + (H._jm_vampire_total_tier_one_traits(ctx) * 0.75)) + (H._jm_vampire_total_tier_two_traits(ctx) * 1)) + (H._jm_vampire_total_tier_three_traits(ctx) * 1.25)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H._jm_vampire_total_tier_five_traits(ctx) * 3.5)), 25), "+=")
    end
    H.set_char_hp(H.u(ctx), "torso", math.min((((((5 + (H._jm_vampire_total_tier_one_traits_plus_potency(ctx) * 0.75)) + (H._jm_vampire_total_tier_two_traits(ctx) * 1)) + (H._jm_vampire_total_tier_three_traits(ctx) * 1.25)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H._jm_vampire_total_tier_five_traits_plus_cauldron(ctx) * 3.5)), 25), "+=")
    H.set_char_hp(H.u(ctx), "head", math.min((((((5 + (H._jm_vampire_total_tier_one_traits_plus_potency(ctx) * 0.75)) + (H._jm_vampire_total_tier_two_traits(ctx) * 1)) + (H._jm_vampire_total_tier_three_traits(ctx) * 1.25)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 2.5)) + (H._jm_vampire_total_tier_five_traits_plus_cauldron(ctx) * 3.5)), 25), "+=")
    services.messages.add(ctx:expand_text(services.translate("You don't have enough blood to heal your wounds.")), "bad")
    return true
    end

    EOC["EOC_BLOODTHORNE_DRUID_CREATE_THORN_PRISON"] = function(ctx)
    do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "ter_arvore_summoned_brambles"); if _p and _g then services.world.transform_radius(_p, 2, _g, nil) end end
    if H.u(ctx) ~= nil then
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "torso", 5, nil)
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "head", 5, nil)
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "arm_l", 5, nil)
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "arm_r", 5, nil)
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "leg_l", 5, nil)
        H.eoc_add_effect(H.u(ctx), "bleed", 300, "leg_r", 5, nil)
    else
        H.eoc_add_effect(H.u(ctx), "bleed", 300, nil, 10, nil)
    end
    if (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1) or (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true)) then
        H.eoc_add_effect(H.u(ctx), "effect_bloodthorne_druid_thorn_prison", (10 + (H.char_sum_traits_cat(H.npc(ctx), "ARVORE_ALCHEMY", "ALL") / 3)), nil, nil, nil)
    end
    return true
    end

    EOC["EOC_BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD"] = function(ctx)
    do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = math.floor(((2 + (0.2 * H._jm_bloodthorn_druid_traits_sum(ctx))) + (0.05 * H.char_sum_traits_cat(H.u(ctx), "ARVORE_ALCHEMY", "ALL")))) }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "bloody_terrain", _p); if ((function() local p = H.get_tripoint_var("context", nil, ctx, "bloody_terrain"); local fg = H.safe_id('field', "fd_blood"); return p ~= nil and fg ~= nil and services.gameplay.environment.field_exists(p, "fd_blood", true) end)()) and (((function() local p = H.get_tripoint_var("context", nil, ctx, "bloody_terrain"); local fg = H.safe_id('json_flag', "PLOWABLE"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "PLOWABLE") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "bloody_terrain"); local fg = H.safe_id('json_flag', "SHRUB"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "SHRUB") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "bloody_terrain"); local fg = H.safe_id('json_flag', "YOUNG"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "YOUNG") end)())) then for _, _eid in ipairs({ "EOC_BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD_COUNT" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
    services.messages.add(ctx:expand_text(services.translate("There are <u_val:blood_total_healing> points worth of healing in nearby blood.")), "debug")
    if H.var_num(H.u(ctx), "blood_total_healing") > 0 then
        if H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true) then
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) + (1))
        end
        if H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true) then
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) + (1))
        end
        if H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true) then
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) + (1))
        end
        if H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true) then
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) + (1))
        end
        if H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true) then
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) + (1))
        end
        if H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true) then
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) + (1))
        end
        H.set_var("context", nil, ctx, "total_healing_per_part", (H.var_num(H.u(ctx), "blood_total_healing") / (ctx:get_number("bodyparts_needing_healing") or 0)))
        H.set_var("actor", H.u(ctx), ctx, "blood_total_healing", 0)
        if (H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true)) and ((ctx:get_number("bodyparts_needing_healing") or 0) > 0) then
            H.set_char_hp(H.u(ctx), "arm_r", (ctx:get_number("total_healing_per_part") or 0), "+=")
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) - (1))
        end
        if (H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true)) and ((ctx:get_number("bodyparts_needing_healing") or 0) > 0) then
            H.set_char_hp(H.u(ctx), "arm_l", (ctx:get_number("total_healing_per_part") or 0), "+=")
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) - (1))
        end
        if (H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true)) and ((ctx:get_number("bodyparts_needing_healing") or 0) > 0) then
            H.set_char_hp(H.u(ctx), "leg_r", (ctx:get_number("total_healing_per_part") or 0), "+=")
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) - (1))
        end
        if (H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true)) and ((ctx:get_number("bodyparts_needing_healing") or 0) > 0) then
            H.set_char_hp(H.u(ctx), "leg_l", (ctx:get_number("total_healing_per_part") or 0), "+=")
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) - (1))
        end
        if (H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true)) and ((ctx:get_number("bodyparts_needing_healing") or 0) > 0) then
            H.set_char_hp(H.u(ctx), "torso", (ctx:get_number("total_healing_per_part") or 0), "+=")
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) - (1))
        end
        if (H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true)) and ((ctx:get_number("bodyparts_needing_healing") or 0) > 0) then
            H.set_char_hp(H.u(ctx), "head", (ctx:get_number("total_healing_per_part") or 0), "+=")
            H.set_var("context", nil, ctx, "bodyparts_needing_healing", (ctx:get_number("bodyparts_needing_healing") or 0) - (1))
        end
        services.messages.add(ctx:expand_text(services.translate("You draw on spilled blood and your wounds are healed.")), "good")
    else
        services.messages.add(ctx:expand_text(services.translate("You finish the spell but there is no spilled blood for you to draw on.")), "bad")
    end
    return true
    end

    EOC["EOC_BLOODTHORNE_DRUID_HEAL_FROM_SPILLED_BLOOD_COUNT"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "blood_total_healing", (H.var_num(H.u(ctx), "blood_total_healing")) + (2))
    do local _p, _g = H.get_tripoint_var("context", nil, ctx, "bloody_terrain"), H.safe_id('terrain_furniture_transform', "ter_bloodthorne_druid_heal_from_spilled_blood"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
    return true
    end

    COND["EOC_BLOODTHORNE_DRUID_PROTECT_FROM_VAMPIRISM"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_bloodthorne_druid_prevent_vampirism")) and ("vampire_virus" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_BLOODTHORNE_DRUID_PROTECT_FROM_VAMPIRISM"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_bloodthorne_druid_prevent_vampirism")) and ("vampire_virus" == (H.var_str("context", nil, ctx, "effect", ""))) then
        do local _eg = H.safe_id('effect', "effect_bloodthorne_druid_prevent_vampirism"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("As you feel the burning in your veins, your sapshield creaks to life.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_bloodthorne_druid_prevent_vampirism_active", (300 + ((20 * H._jm_bloodthorn_druid_traits_sum(ctx)) + (5 * H.char_sum_traits_cat(H.u(ctx), "ARVORE_ALCHEMY", "ALL")))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_BLOODTHORNE_DRUID_PURGE_VAMPIRISM"] = function(ctx)
        return (H.has_effect(H.u(ctx), "vampire_virus")) and (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1)
    end

    EOC["EOC_BLOODTHORNE_DRUID_PURGE_VAMPIRISM"] = function(ctx)
    if (H.has_effect(H.u(ctx), "vampire_virus")) and (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1) then
        if H.test_eoc("EOC_CONDITION_CHECK_ARVORE_ON_NATURAL_TERRAIN", ctx) or H.test_eoc("EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST", ctx) then
            ccb.presentation.notice(ctx:expand_text(services.translate("You dream of chalices of flowing blood and endless night, of the moon filling half the sky, of red eyes in the dark, when your dream is interrupted with the sensation of dozens of thorns pricking you from the inside.  You wake with a start, in terrible pain…but free of your curse.")))
            local _a25 = H.u(ctx)
            if _a25 then services.characters.adjust(_a25, { pain = math.floor((30 + services.random.native_int(0, H.round_half_away(30)))) }) end
            do local _eg = H.safe_id('effect', "vampire_virus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            H.lose_trait(H.u(ctx), "VAMPIRE")
            H.lose_trait(H.u(ctx), "VAMPIRE_TRUCE")
            H.lose_trait(H.u(ctx), "VAMPIRE_BLOOD_ARTS")
            H.lose_trait(H.u(ctx), "EYEGLEAM")
            H.lose_trait(H.u(ctx), "BLOOD_FUN")
            H.lose_trait(H.u(ctx), "VAMPIRIC_STRENGTH")
            H.lose_trait(H.u(ctx), "VAMPIRE_HEALTH_BONUS")
            H.lose_trait(H.u(ctx), "VAMPIRE_HEIGHTENED_SENSES")
            H.lose_trait(H.u(ctx), "VAMPIRE_SILENT_MOVE")
            H.lose_trait(H.u(ctx), "STAMINAFORBLOOD")
            H.lose_trait(H.u(ctx), "COMMUNE_NIGHT")
            H.lose_trait(H.u(ctx), "COAGULANTWEAVE")
            H.lose_trait(H.u(ctx), "VAMPIRE_SENSE_CHILDR")
            H.lose_trait(H.u(ctx), "VAMPIRE2")
            H.lose_trait(H.u(ctx), "BLOODHEAL")
            H.lose_trait(H.u(ctx), "VAMPIRIC_DODGE")
            H.lose_trait(H.u(ctx), "VAMPIRE_STEALTH_BON")
            H.lose_trait(H.u(ctx), "VAMPIRE_FEAR_GAZE")
            H.lose_trait(H.u(ctx), "VAMPIRE_FEIGN_DEATH")
            H.lose_trait(H.u(ctx), "VAMPIRE_WALK_ON_WALL")
            H.lose_trait(H.u(ctx), "VAMPIRE_BEAST_CLAWS")
            H.lose_trait(H.u(ctx), "VAMPIRE_BEAST_CLAWS_")
            H.lose_trait(H.u(ctx), "VAMPIRE_SEE_HEAT")
            H.lose_trait(H.u(ctx), "VAMPIRE_BLOOD_TEMPOR")
            H.lose_trait(H.u(ctx), "VAMPIRE3")
            do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-30, -15)), -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        else
            services.messages.add(ctx:expand_text(services.translate("You have terrible dreams of blood and darkness, interrupted by the sensation of prickling thorns.  You need to sleep out in the wild places if you want your curse to be purged.")), "mixed")
            local _a26 = H.u(ctx)
            if _a26 then services.characters.adjust(_a26, { pain = math.floor((10 + services.random.native_int(0, H.round_half_away(10)))) }) end
            do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-30, -15)), -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        end
        return true
    end
    return false
    end

    EOC["EOC_BLOODTHORNE_DRUID_REGAIN_BLOOD"] = function(ctx)
    H.set_var("context", nil, ctx, "blood_bonus", (ctx:get_number("blood_bonus") or 0) + ((50 * H._jm_bloodthorn_druid_traits_sum_as_npc(ctx)) + (25 * H.char_sum_traits_cat(H.npc(ctx), "ARVORE_ALCHEMY", "ALL"))))
    do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (ctx:get_number("blood_bonus") or 0); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (ctx:get_number("blood_bonus") or 0); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end

    eoc_bloodthorne_druid_stop_bleeding_case_1 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "bloodthorne_druid_bandage_01" } }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_1_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_1"] = eoc_bloodthorne_druid_stop_bleeding_case_1

    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_1_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_bloodthorne_druid_stop_bleeding_case_2 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "bloodthorne_druid_bandage_02" } }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_2_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_2"] = eoc_bloodthorne_druid_stop_bleeding_case_2

    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_2_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    eoc_bloodthorne_druid_stop_bleeding_case_3 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "bloodthorne_druid_bandage_03" } }, { "EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_3_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_3"] = eoc_bloodthorne_druid_stop_bleeding_case_3

    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CASE_3_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "heal", { target = _p }) end end
    return true
    end

    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CLEANUP"] = function(ctx)
    do local g = H.safe_id('item', "bloodthorne_druid_bandage_01"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "bloodthorne_druid_bandage_02"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "bloodthorne_druid_bandage_03"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    return true
    end

    COND["EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_bloodthorn_druid_upgrade_ready")
    end

    EOC["EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_bloodthorn_druid_upgrade_ready") then
        H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
        H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
        do local _t = math.max(1, H.rand_int(300, 36000)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_PERIODIC_BLOOD_DRAIN"] = function(ctx)
        return (H.has_effect(H.u(ctx), "vampire_virus")) and (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1)
    end

    EOC["EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_PERIODIC_BLOOD_DRAIN"] = function(ctx)
    if (H.has_effect(H.u(ctx), "vampire_virus")) and (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1) then
        if not (H.has_effect(H.u(ctx), "sleep")) then
            services.messages.add(ctx:expand_text(services.translate("You feel a burning sensation in your veins and your heartvines writhe.")), "mixed")
            H.eoc_add_effect(H.u(ctx), "bleed", -1, "RANDOM", 1, nil)
            H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
            H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
        else
            if H.char_has_trait(H.u(ctx), "VAMPIRE3") == 1 then
                if services.random.native_probability(1, (4)) then
                    services.messages.add(ctx:expand_text(services.translate("Your heartvines thrash in your sleep.")), "mixed")
                    H.eoc_add_effect(H.u(ctx), "bleed", -1, "RANDOM", 1, nil)
                end
            end
            if (H.char_has_trait(H.u(ctx), "VAMPIRE2") == 1) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE3") == 1)) then
                if services.random.native_probability(1, (8)) then
                    services.messages.add(ctx:expand_text(services.translate("Your heartvines twitch in your sleep.")), "mixed")
                    H.eoc_add_effect(H.u(ctx), "bleed", -1, "RANDOM", 1, nil)
                end
            end
            if (H.has_effect(H.u(ctx), "vampire_virus")) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE2") == 1)) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE3") == 1)) then
                if services.random.native_probability(1, (16)) then
                    services.messages.add(ctx:expand_text(services.translate("Your heartvines stir in your sleep.")), "mixed")
                    H.eoc_add_effect(H.u(ctx), "bleed", -1, "RANDOM", 1, nil)
                end
            end
        end
        if H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 1 then
            do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 10; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        end
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 100; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 50; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _t = math.max(1, math.floor((((3600 - (H._jm_vampire_total_tier_one_traits(ctx) * 15)) - (H._jm_vampire_total_tier_two_traits(ctx) * 45)) - (H._jm_vampire_total_tier_three_traits(ctx) * 135)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_PERIODIC_BLOOD_DRAIN", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BLOOD_ADDICTION_SNIPPET_TYPE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    eoc_blood_addiction_snippet_type = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add((services.snippets.native_random("blood_addiction") or ''), "warning")
        do local _g = H.safe_id('morale', "morale_craving_blood"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        return true
    else
        services.messages.add((services.snippets.native_random("blood_addiction_dream") or ''), "warning")
        do local _g = H.safe_id('morale', "morale_craving_blood"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        return false
    end
    end
    EOC["EOC_BLOOD_ADDICTION_SNIPPET_TYPE"] = eoc_blood_addiction_snippet_type

    COND["EOC_BLOOD_CRAVING_CAUSE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_BLOOD_CRAVING") == 1) and (not (H.has_effect(H.u(ctx), "effect_drank_blood_recently")))
    end

    EOC["EOC_BLOOD_CRAVING_CAUSE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_BLOOD_CRAVING") == 1) and (not (H.has_effect(H.u(ctx), "effect_drank_blood_recently"))) then
        H.eoc_add_effect(H.u(ctx), "blood_craving", (400 + services.random.native_int(0, H.round_half_away(600))), nil, 1, nil)
        return true
    end
    return false
    end

    COND["EOC_BREAK_VAMPIRE_TRUCE_2"] = function(ctx)
        return (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1) and (not (H.has_effect(H.npc(ctx), "vampire_attacked_vampire_or_renfield")))
    end

    eoc_break_vampire_truce_2 = function(ctx)
    if (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1) and (not (H.has_effect(H.npc(ctx), "vampire_attacked_vampire_or_renfield"))) then
        H.eoc_add_effect(H.npc(ctx), "vampire_attacked_vampire_or_renfield", (10800 + services.random.native_int(0, H.round_half_away(43200))), nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_BREAK_VAMPIRE_TRUCE_2"] = eoc_break_vampire_truce_2

    EOC["EOC_COMMUNE_NIGHT_MAP"] = function(ctx)
    if (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        H.eoc_cast_spell(H.u(ctx), "vampire_map_real", false, nil)
        services.messages.add(ctx:expand_text(services.translate("The children of the night tell you what features of the map are nearby.")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Without the ability to howl into the wilds of the night, there is no response.")), "neutral")
    end
    return true
    end

    COND["EOC_CONDITION_XE_VAMPIRE_AVOID_BURNING_IN_SUNLIGHT"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "vampire_blind_the_sun"))) and (not (H.char_has_trait(H.u(ctx), "mut_skyisland_sunblock_real") == 1))
    end

    EOC["EOC_CONDITION_XE_VAMPIRE_AVOID_BURNING_IN_SUNLIGHT"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "vampire_blind_the_sun"))) and (not (H.char_has_trait(H.u(ctx), "mut_skyisland_sunblock_real") == 1)) then
        return true
    end
    return false
    end

    COND["EOC_DHAMPIR_BLEED_STOLEN_BLOOD"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and ((H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "head") >= 1)) and (H.char_vitamin(H.u(ctx), "human_blood_vitamin") > (-1000))
    end

    eoc_dhampir_bleed_stolen_blood = function(ctx)
    if (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and ((H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "head") >= 1)) and (H.char_vitamin(H.u(ctx), "human_blood_vitamin") > (-1000)) then
        do
            local _arr = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }
            for _, _v in ipairs(_arr) do
                H.set_var("context", nil, ctx, "id", _v)
                if H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")) >= 1 then
                    H.set_var("context", nil, ctx, "bleed_intensity", H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")))
                    services.messages.add(ctx:expand_text(services.translate("Bleed intensity for bodypart is <context_val:bleed_intensity>.")), "debug")
                    do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")) / 2); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
                end
            end
        end
        do local _t = math.max(1, H.rand_int(10, 10)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_DHAMPIR_BLEED_STOLEN_BLOOD", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_DHAMPIR_BLEED_STOLEN_BLOOD"] = eoc_dhampir_bleed_stolen_blood

    eoc_dhampir_gain_new_power_message = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You have unlocked a new ability from your use of your tainted blood.")), "mixed")
    return true
    end
    EOC["EOC_DHAMPIR_GAIN_NEW_POWER_MESSAGE"] = eoc_dhampir_gain_new_power_message

    eoc_dhampir_gain_new_power_reset_value = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "dhampir_blood_spent_compare_value_for_powers", 0)
    return true
    end
    EOC["EOC_DHAMPIR_GAIN_NEW_POWER_RESET_VALUE"] = eoc_dhampir_gain_new_power_reset_value

    eoc_dhampir_gain_new_weakness_message = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your use of your vampiric powers has caused you to gain a new frailty.")), "bad")
    return true
    end
    EOC["EOC_DHAMPIR_GAIN_NEW_WEAKNESS_MESSAGE"] = eoc_dhampir_gain_new_weakness_message

    COND["EOC_DHAMPIR_UPDATE_BLOOD_SPENT_AMOUNTS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1
    end

    EOC["EOC_DHAMPIR_UPDATE_BLOOD_SPENT_AMOUNTS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "dhampir_currently_blood_vitamin_level", H.char_vitamin(H.u(ctx), "human_blood_vitamin"))
        if H.var_num(H.u(ctx), "dhampir_currently_blood_vitamin_level") < (H.var_num(H.u(ctx), "dhampir_previous_blood_vitamin_level") - 1) then
            H.set_var("context", nil, ctx, "temp_value", (ctx:get_number("temp_value") or 0) + (H.var_num(H.u(ctx), "dhampir_previous_blood_vitamin_level") - H.var_num(H.u(ctx), "dhampir_currently_blood_vitamin_level")))
            services.messages.add(ctx:expand_text(services.translate("This round's blood spent was <context_val:temp_value>")), "debug")
            H.set_var("actor", H.u(ctx), ctx, "dhampir_blood_spent_compare_value_for_powers", (H.var_num(H.u(ctx), "dhampir_blood_spent_compare_value_for_powers")) + (ctx:get_number("temp_value") or 0))
        end
        H.set_var("actor", H.u(ctx), ctx, "dhampir_previous_blood_vitamin_level", H.char_vitamin(H.u(ctx), "human_blood_vitamin"))
        return true
    end
    return false
    end

    COND["EOC_DHAMPIR_WEAKNESS_BLOODLUST_CHECKS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DHAMPIR_WEAKNESS_BLOODTHIRST") == 1
    end

    EOC["EOC_DHAMPIR_WEAKNESS_BLOODLUST_CHECKS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "DHAMPIR_WEAKNESS_BLOODTHIRST") == 1 then
        do local _g = H.safe_id('morale', "morale_craving_human_blood"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -30, -90, { duration = services.time.duration_from_turns(21600), decay_start = services.time.duration_from_turns(10800) }) end end
        H.eoc_add_effect(H.u(ctx), "effect_dhampir_bloodlust_cravings", services.random.native_float(10800, 21600), nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Crimson clouds your vision as you are overcome with an urge to drink blood.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_FERAL_VAMPIRE_DRINK_GAIN_RANDOM_BUFF"] = function(ctx)
        return ((H.npc(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HUMAN")).value == true)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)))) or ((H.npc(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FERAL")).value == true)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)))) or ((H.npc(ctx) ~= nil) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)))
    end

    EOC["EOC_FERAL_VAMPIRE_DRINK_GAIN_RANDOM_BUFF"] = function(ctx)
    if ((H.npc(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HUMAN")).value == true)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)))) or ((H.npc(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FERAL")).value == true)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)))) or ((H.npc(ctx) ~= nil) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1))) then
        do
            local switch_val = services.random.native_int(0, H.round_half_away(6))
            if switch_val == 0 then
                H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_strength", services.random.native_float(15, 45), nil, nil, nil)
            elseif switch_val == 2 then
                H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_agility", services.random.native_float(15, 45), nil, nil, nil)
            elseif switch_val == 4 then
                H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_resilience", services.random.native_float(15, 45), nil, nil, nil)
            elseif switch_val == 6 then
                H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_speed", services.random.native_float(15, 45), nil, nil, nil)
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_FERAL_VAMPIRE_GAIN_RANDOM_BUFF"] = function(ctx)
    do
        local switch_val = services.random.native_int(0, H.round_half_away(6))
        if switch_val == 0 then
            H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_strength", services.random.native_float(15, 45), nil, nil, nil)
        elseif switch_val == 2 then
            H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_agility", services.random.native_float(15, 45), nil, nil, nil)
        elseif switch_val == 4 then
            H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_resilience", services.random.native_float(15, 45), nil, nil, nil)
        elseif switch_val == 6 then
            H.eoc_add_effect(H.u(ctx), "effect_vampire_monster_speed", services.random.native_float(15, 45), nil, nil, nil)
        end
    end
    return true
    end

    eoc_hypnotic_gaze_activated_2 = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1)) and (not (H.has_effect(H.u(ctx), "blind"))) and (not (H.char_has_flag(H.u(ctx), "BLIND"))) then
        H.eoc_add_effect(H.u(ctx), "effect_vampire_hypnotism", H.var_num(H.u(ctx), "vampire_hypnotic_gaze_power_level"), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "dazed", H.var_num(H.u(ctx), "vampire_hypnotic_gaze_power_level"), nil, nil, nil)
    else
        services.messages.add(ctx:expand_text(services.translate("Your target is unaffected by your gaze!")), "bad")
    end
    return true
    end
    EOC["EOC_HYPNOTIC_GAZE_activated_2"] = eoc_hypnotic_gaze_activated_2

    COND["EOC_NEED_LIVING_BLOOD_GIVE_EFFECT"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NEED_LIVING_BLOOD") == 1
    end

    EOC["EOC_NEED_LIVING_BLOOD_GIVE_EFFECT"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NEED_LIVING_BLOOD") == 1 then
        H.eoc_add_effect(H.u(ctx), "vampire_need_living_blood", -1, nil, (H.creature_effect_intensity(H.u(ctx), "vampire_need_living_blood") + 1), nil)
        return true
    end
    return false
    end

    EOC["EOC_OPEN_DIALOGUE_VAMPIRE_HUNTER_BLOODTHORNE_PERFORM_CURE"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_VAMPIRE_HUNTER_BLOODTHORNE_PERFORM_CURE") end
    return true
    end

    COND["EOC_SET_VAMPIRE_TRAIT_NUMBERS_FOR_NPC_USE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1) or (H.char_has_trait(H.u(ctx), "VAMPIRE2") == 1) or (H.char_has_trait(H.u(ctx), "VAMPIRE3") == 1)
    end

    EOC["EOC_SET_VAMPIRE_TRAIT_NUMBERS_FOR_NPC_USE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1) or (H.char_has_trait(H.u(ctx), "VAMPIRE2") == 1) or (H.char_has_trait(H.u(ctx), "VAMPIRE3") == 1) then
        H.set_var("actor", H.u(ctx), ctx, "vampire_total_tier_one_traits", H._jm_vampire_total_tier_one_traits_plus_potency(ctx))
        H.set_var("actor", H.u(ctx), ctx, "vampire_total_tier_two_traits", H._jm_vampire_total_tier_two_traits(ctx))
        H.set_var("actor", H.u(ctx), ctx, "vampire_total_tier_three_traits", H._jm_vampire_total_tier_three_traits(ctx))
        H.set_var("actor", H.u(ctx), ctx, "vampire_total_tier_four_traits", H._jm_vampire_total_tier_four_traits_plus_potence(ctx))
        H.set_var("actor", H.u(ctx), ctx, "vampire_total_tier_five_traits", H._jm_vampire_total_tier_five_traits_plus_cauldron(ctx))
        return true
    end
    return false
    end

    COND["EOC_VAMPIRE_BLEED_STOLEN_BLOOD"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1) and (not (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1)) and ((H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "head") >= 1))
    end

    eoc_vampire_bleed_stolen_blood = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1) and (not (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1)) and ((H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "bleed", "head") >= 1)) then
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do
            local _arr = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }
            for _, _v in ipairs(_arr) do
                H.set_var("context", nil, ctx, "id", _v)
                if H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")) >= 1 then
                    H.set_var("context", nil, ctx, "bleed_intensity", H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")))
                    services.messages.add(ctx:expand_text(services.translate("Bleed intensity for bodypart is <context_val:bleed_intensity>.")), "debug")
                    do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")) * 5); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
                end
            end
        end
        services.messages.add(ctx:expand_text(services.translate("You are losing your stolen blood through your bleeding wounds!")), "bad")
        do local _t = math.max(1, H.rand_int(10, 10)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VAMPIRE_BLEED_STOLEN_BLOOD", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_VAMPIRE_BLEED_STOLEN_BLOOD"] = eoc_vampire_bleed_stolen_blood

    COND["EOC_VAMPIRE_DRINK_BLOOD"] = function(ctx)
        return (H.npc(ctx) ~= nil) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1))
    end

    EOC["EOC_VAMPIRE_DRINK_BLOOD"] = function(ctx)
    if (H.npc(ctx) ~= nil) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) then
        H.set_var("context", nil, ctx, "vampire_amount_drained", (400 + services.random.native_int(0, H.round_half_away(100))))
        H.eoc_add_effect(H.u(ctx), "star_vampire_blood_drank", 30, nil, nil, nil)
        return true
    end
    return false
    end

    eoc_vampire_earth_slumber_activated_3 = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "VAMPIRE_sleep_in_earth_starting_point", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "VAMPIRE_sleep_in_earth_destination", nil, nil, nil, { min_radius = 0, max_radius = 0 }, { dz = -9 }, true, true, {  }, {  })
    services.messages.add(ctx:expand_text(services.translate("The earth parts beneath you and you sink down into the soil.")), "good")
    H.teleport_to_var(ctx, "actor", H.u(ctx), "VAMPIRE_sleep_in_earth_destination", { force = true })
    return true
    end
    EOC["EOC_VAMPIRE_EARTH_SLUMBER_activated_3"] = eoc_vampire_earth_slumber_activated_3

    COND["EOC_VAMPIRE_FEAR_GAZE_activated_3"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).npc == true
    end

    eoc_vampire_fear_gaze_activated_3 = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).npc == true then
        H.npc_mood_write(H.npc(ctx), "fear", (H.var_num(H.u(ctx), "vampire_fear_gaze_power_level") / 2), "+=")
        services.messages.add(ctx:expand_text(services.translate("You bare your fangs and hiss at your target.")), "neutral")
        H.eoc_add_effect(H.u(ctx), "effect_vampire_fear_gazed", 300, nil, nil, nil)
        return true
    else
        H.set_char_val_extra(H.u(ctx), "morale", (H.var_num(H.u(ctx), "vampire_fear_gaze_power_level") * 5), "-=")
        services.messages.add(ctx:expand_text(services.translate("You bare your fangs and hiss at your target.")), "neutral")
        H.eoc_add_effect(H.u(ctx), "effect_vampire_fear_gazed", 300, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_VAMPIRE_FEAR_GAZE_activated_3"] = eoc_vampire_fear_gaze_activated_3

    COND["EOC_VAMPIRE_HEAL_IN_DARK"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE_HEAL_IN_DARK") == 1) and (not ((not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)))
    end

    EOC["EOC_VAMPIRE_HEAL_IN_DARK"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE_HEAL_IN_DARK") == 1) and (not ((not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true))) then
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) >= 1 then
            local _a40 = H.u(ctx)
            if _a40 then services.characters.adjust(_a40, { pain = math.floor(-(3)) }) end
        end
        if H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true) then
            H.set_char_hp(H.u(ctx), "arm_l", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true) then
            H.set_char_hp(H.u(ctx), "arm_r", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true) then
            H.set_char_hp(H.u(ctx), "leg_l", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true) then
            H.set_char_hp(H.u(ctx), "leg_r", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true) then
            H.set_char_hp(H.u(ctx), "torso", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true) then
            H.set_char_hp(H.u(ctx), "head", 1, "+=")
        end
        if H.creature_effect_intensity(H.u(ctx), "bleed", "arm_l") >= 1 then
            H.eoc_add_effect(H.u(ctx), "bleed", 0, "arm_l", -1, nil)
        end
        if H.creature_effect_intensity(H.u(ctx), "bleed", "arm_r") >= 1 then
            H.eoc_add_effect(H.u(ctx), "bleed", 0, "arm_r", -1, nil)
        end
        if H.creature_effect_intensity(H.u(ctx), "bleed", "leg_l") >= 1 then
            H.eoc_add_effect(H.u(ctx), "bleed", 0, "leg_l", -1, nil)
        end
        if H.creature_effect_intensity(H.u(ctx), "bleed", "leg_r") >= 1 then
            H.eoc_add_effect(H.u(ctx), "bleed", 0, "leg_r", -1, nil)
        end
        if H.creature_effect_intensity(H.u(ctx), "bleed", "torso") >= 1 then
            H.eoc_add_effect(H.u(ctx), "bleed", 0, "torso", -1, nil)
        end
        if H.creature_effect_intensity(H.u(ctx), "bleed", "head") >= 1 then
            H.eoc_add_effect(H.u(ctx), "bleed", 0, "head", -1, nil)
        end
        return true
    end
    return false
    end

    EOC["EOC_VAMPIRE_HUNTERS_PERMA_HOSTILE"] = function(ctx)
    do local g = H.safe_id("faction", "vampire_hunters"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "vampire_hunters"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "vampire_hunters"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
    return true
    end

    COND["EOC_VAMPIRE_INVISIBLE_IN_DARK"] = function(ctx)
        return not ((not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.has_effect(H.u(ctx), "vampire_blind_the_sun"))))
    end

    EOC["EOC_VAMPIRE_INVISIBLE_IN_DARK"] = function(ctx)
    if not ((not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.has_effect(H.u(ctx), "vampire_blind_the_sun")))) then
        do local _g = H.safe_id('activity', "ACT_GENERIC_EOC"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, math.floor(0.25)))) end end
        do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 300; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        H.eoc_add_effect(H.u(ctx), "effect_vampire_invisible_in_dark", (services.random.native_float(0.75, 1.25) * (((((200 + (H._jm_vampire_total_tier_one_traits_plus_potency(ctx) * 20)) + (H._jm_vampire_total_tier_two_traits(ctx) * 45)) + (H._jm_vampire_total_tier_three_traits(ctx) * 70)) + (H._jm_vampire_total_tier_four_traits_plus_potence(ctx) * 100)) + (H._jm_vampire_total_tier_five_traits_plus_cauldron(ctx) * 150))), nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You cannot use this power under the sun's rays.")), "bad")
        return false
    end
    end

    EOC["EOC_VAMPIRE_MIST_FORM_SEEP_THROUGH_DOOR_WINDOW"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select door or window.")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "vampire_mist_door_or_window_seep") and 1 or 0)) then
        services.messages.add(ctx:expand_text(services.translate("Select where to appear.")), "neutral")
        H.teleport_to_var(ctx, "context", nil, "place_to_teleport")
    else
        services.messages.add(ctx:expand_text(services.translate("You must be near a door or window to seep through.")), "neutral")
    end
    return true
    end

    eoc_vampire_mist_form_trait_activated = function(ctx)
    do local _g = H.safe_id('mutation', "VAMPIRE_MIST_FORM"); if H.u(ctx) and _g then services.mutations.invoke_activation(H.u(ctx), _g, true) end end
    return true
    end
    EOC["EOC_VAMPIRE_MIST_FORM_TRAIT_activated"] = eoc_vampire_mist_form_trait_activated

    COND["EOC_VAMPIRE_SCENT_BLOOD_activated"] = function(ctx)
        return (H.chars_nearby(H.u(ctx), 30, "any") + H.species_nearby(H.u(ctx), { "FERAL", "RENFIELD" }, 30, nil)) >= 1
    end

    EOC["EOC_VAMPIRE_SCENT_BLOOD_activated"] = function(ctx)
    if (H.chars_nearby(H.u(ctx), 30, "any") + H.species_nearby(H.u(ctx), { "FERAL", "RENFIELD" }, 30, nil)) >= 1 then
        services.messages.add(ctx:expand_text(services.translate("The scent of fresh blood fills your nostrils.  There is a human nearby.")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You do not smell any nearby human blood.")), "neutral")
        return false
    end
    end

    COND["EOC_VAMPIRE_TORPOR_activated"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["EOC_VAMPIRE_TORPOR_activated"] = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        if services.interaction.confirm(ctx:expand_text(services.translate("Enter torpor?"))) == true then
            H.set_char_val_extra(H.u(ctx), "sleepiness", 0, "=")
            H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 0, "=")
            services.messages.add(ctx:expand_text(services.translate("You enter torpor.")), "info")
            do local _g = H.safe_id('activity', "ACT_VAMPIRE_TORPOR"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
            H.eoc_add_effect(H.u(ctx), "effect_vampire_torpor", 28800, nil, nil, nil)
        else
            services.messages.add(ctx:expand_text(services.translate("You decide to not enter torpor.")), "info")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Entering torpor outdoors would only result in you dying from the sun's rays.")), "bad")
        return false
    end
    end

    COND["EOC_VAMPIRE_UNHOLY_DEVASTATION_BONUSES"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_vampiric_strength")) and (H.char_has_trait(H.u(ctx), "VAMPIRIC_STRENGTH_REFINEMENT_SMASHING_TILES") == 1)
    end

    EOC["EOC_VAMPIRE_UNHOLY_DEVASTATION_BONUSES"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_vampiric_strength")) and (H.char_has_trait(H.u(ctx), "VAMPIRIC_STRENGTH_REFINEMENT_SMASHING_TILES") == 1) then
        H.eoc_add_effect(H.u(ctx), "effect_vampire_unholy_devastation", 2, nil, (H.creature_effect_intensity(H.u(ctx), "effect_vampire_unholy_devastation") + 1), nil)
        return true
    end
    return false
    end

    COND["EOC_VAMPIRE_UNHOLY_DEVASTATION_BONUSES_REMOVE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vampire_unholy_devastation")
    end

    EOC["EOC_VAMPIRE_UNHOLY_DEVASTATION_BONUSES_REMOVE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vampire_unholy_devastation") then
        do local _eg = H.safe_id('effect', "effect_vampire_unholy_devastation"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_VAMPIRE_ZEPHYR_WATER_RUN_FOLLOWUP"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", ""))))) == true
    end

    eoc_vampire_zephyr_water_run_followup = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", "")))) then
        services.messages.add(ctx:expand_text(services.translate("You are moving too slowly and fall into the water.")), "bad")
        do local _eg = H.safe_id('effect', "haste_vampire_water_running"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_VAMPIRE_ZEPHYR_WATER_RUN_FOLLOWUP"] = eoc_vampire_zephyr_water_run_followup

    COND["EOC_VAMPIRIC_RESILIENCE_FLESH_OF_MARBLE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vampire_resilience_flesh_of_marble")
    end

    EOC["EOC_VAMPIRIC_RESILIENCE_FLESH_OF_MARBLE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vampire_resilience_flesh_of_marble") then
        do local _eg = H.safe_id('effect', "effect_vampire_resilience_flesh_of_marble"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION_FOLLOWUP"] = function(ctx)
        return (H.has_effect(H.u(ctx), "zombie_virus")) and (H.has_effect(H.u(ctx), "effect_xe_ddotd_zombie_virus_resistance"))
    end

    EOC["EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION_FOLLOWUP"] = function(ctx)
    if (H.has_effect(H.u(ctx), "zombie_virus")) and (H.has_effect(H.u(ctx), "effect_xe_ddotd_zombie_virus_resistance")) then
        if services.random.native_probability((1), (4)) then
            do local _eg = H.safe_id('effect', "zombie_virus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            do local _eg = H.safe_id('effect', "effect_xe_ddotd_zombie_virus_resistance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            services.messages.add(ctx:expand_text(services.translate("You've started feeling a bit better.  Maybe your unique condition has saved you from the zombie bite's inexorable death…this time.")), "good")
        else
            do local _t = math.max(1, 86400); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION_FOLLOWUP", nil) end end
        end
        return true
    end
    return false
    end

    COND["EOC_XE_SHAPESHIFTED_ANIMALS_CANT_DO_THAT"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "VAMPIRE_WOLF_FORM_TRAITS", "WEREWOLF_PRIMAL_FORM_TRAITS", "TURN_INTO_BEAR_TRAITS", "TURN_INTO_DEER_TRAITS", "TURN_INTO_COUGAR_TRAITS", "TURN_INTO_OWL_TRAITS", "TURN_INTO_RAVEN_TRAITS" }) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_FOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_UNFOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_UNRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_RACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HARVEST" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIELD_DRESS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SKIN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_QUARTER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISSECT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_LONGSALVAGE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAND_CRANK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AUTODRIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOVE_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_UNLOAD_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_INSERT_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_FIRE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OPEN_GATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FILL_LIQUID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHEARING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HOTWIRE_CAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AIM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_ATM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_ENGINES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OXYTORCH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TOOLMOD_ADD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WASH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PLANT_SEED" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WEAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WIELD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BINDER_COPY_RECIPE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DATA_HANDLING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FURNITURE_MOVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_PLACE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_DECONSTRUCT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REEL_CABLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SALINE_INFUSE" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_XE_SHAPESHIFTED_ANIMALS_CANT_DO_THAT"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "VAMPIRE_WOLF_FORM_TRAITS", "WEREWOLF_PRIMAL_FORM_TRAITS", "TURN_INTO_BEAR_TRAITS", "TURN_INTO_DEER_TRAITS", "TURN_INTO_COUGAR_TRAITS", "TURN_INTO_OWL_TRAITS", "TURN_INTO_RAVEN_TRAITS" }) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_FOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_UNFOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_UNRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_RACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HARVEST" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIELD_DRESS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SKIN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_QUARTER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISSECT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_LONGSALVAGE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAND_CRANK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AUTODRIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOVE_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_UNLOAD_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_INSERT_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_FIRE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OPEN_GATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FILL_LIQUID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHEARING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HOTWIRE_CAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AIM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_ATM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_ENGINES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OXYTORCH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TOOLMOD_ADD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WASH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PLANT_SEED" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WEAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WIELD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BINDER_COPY_RECIPE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DATA_HANDLING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FURNITURE_MOVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_PLACE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_DECONSTRUCT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REEL_CABLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SALINE_INFUSE" == (H.var_str("context", nil, ctx, "activity", "")))) then
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        services.messages.add(ctx:expand_text(services.translate("You can't perform that activity while in the form of an animal.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_XE_VAMPIRE_MONSTER_FEAR_GAZE"] = function(ctx)
        return (not (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true))) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1))
    end

    EOC["EOC_XE_VAMPIRE_MONSTER_FEAR_GAZE"] = function(ctx)
    if (not (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true))) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1)) then
        H.eoc_add_effect(H.u(ctx), "effect_vampire_fear_gazed", 300, nil, nil, nil)
        if not (H.char_has_flag(H.u(ctx), "MAGIAL_MIND_PROTECTION")) then
            H.eoc_add_effect(H.u(ctx), "stunned", H.rand_int(2, 5), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You freeze like a frightened rabbit!")), "bad")
        end
        return true
    end
    return false
    end

    COND["STORMWROUGHT_BLOOD_LOW_CHARGE"] = function(ctx)
        return H.var_num(H.u(ctx), "stormwrought_blood_charge") >= 1
    end

    eoc_stormwrought_blood_low_charge = function(ctx)
    if H.var_num(H.u(ctx), "stormwrought_blood_charge") >= 1 then
        services.messages.add(ctx:expand_text(services.translate("The stormwrought blood boils a little, then becomes inert again.")), "info")
        return true
    end
    return false
    end
    EOC["STORMWROUGHT_BLOOD_LOW_CHARGE"] = eoc_stormwrought_blood_low_charge

    COND["blood_spiders_itch"] = function(ctx)
        return (H.has_effect(H.u(ctx), "blood_spiders")) and (not (H.has_effect(H.u(ctx), "formication")))
    end

    EOC["blood_spiders_itch"] = function(ctx)
    if (H.has_effect(H.u(ctx), "blood_spiders")) and (not (H.has_effect(H.u(ctx), "formication"))) then
        services.messages.add(ctx:expand_text(services.translate("The spiders in your veins itch!")), "bad")
        H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
        return true
    end
    return false
    end

    COND["consume_human_blood"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "VAMPIRE") == 1
    end

    EOC["consume_human_blood"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE") == 1 then
        do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (400 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["eoc_vampire_blood_to_kcal_convert"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "human_blood_vitamin") > 500) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) < H.var_num(H.u(ctx), "calories_needed"))
    end

    eoc_vampire_blood_to_kcal_convert = function(ctx)
    if (H.char_vitamin(H.u(ctx), "human_blood_vitamin") > 500) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) < H.var_num(H.u(ctx), "calories_needed")) then
        do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 100; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(500 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 500; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        services.messages.add(ctx:expand_text(services.translate("Some of your stolen blood is consumed by your body, making it a little less gaunt.")), "good")
        return true
    end
    return false
    end
    EOC["eoc_vampire_blood_to_kcal_convert"] = eoc_vampire_blood_to_kcal_convert

    COND["target_valid_drink"] = function(ctx)
        return (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MAMMAL")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "AMPHIBIAN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "BIRD")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CYBORG")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "REPTILE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FISH")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "KRAKEN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "KRAKEN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MUTANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MUTANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FUNGUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FUNGUS")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SLIME") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SLIME")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "LEECH_PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "LEECH_PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CENTIPEDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CENTIPEDE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT_FLYING")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SPIDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SPIDER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MOLLUSK") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MOLLUSK")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "WORM") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "WORM")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HORROR")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ABERRATION")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1))
    end

    EOC["target_valid_drink"] = function(ctx)
    if (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MAMMAL")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "AMPHIBIAN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "BIRD")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CYBORG")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "REPTILE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FISH")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "KRAKEN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "KRAKEN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MUTANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MUTANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FUNGUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FUNGUS")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SLIME") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SLIME")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "LEECH_PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "LEECH_PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CENTIPEDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CENTIPEDE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT_FLYING")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SPIDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SPIDER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MOLLUSK") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MOLLUSK")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "WORM") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "WORM")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HORROR")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ABERRATION")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true))) and (not (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) and (not (H.char_has_trait(H.npc(ctx), "BLOOD_OF_SAINTS") == 1)) then
        return true
    end
    return false
    end

    EOC["EOC_BLOODTHORNE_DRUID_STOP_BLEEDING"] = function(ctx)
    do
        local switch_val = ((2 * H._jm_bloodthorn_druid_traits_sum(ctx)) + H.char_sum_traits_cat(H.u(ctx), "ARVORE_ALCHEMY", "ALL"))
        if switch_val == 0 then
            H.eoc_spawn_item(H.u(ctx), "bloodthorne_druid_bandage_01", 1, false, false, nil)
            eoc_bloodthorne_druid_stop_bleeding_case_1(H.sub_ctx(ctx))
            do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CLEANUP", nil) end end
        elseif switch_val == 20 then
            H.eoc_spawn_item(H.u(ctx), "bloodthorne_druid_bandage_02", 1, false, false, nil)
            eoc_bloodthorne_druid_stop_bleeding_case_2(H.sub_ctx(ctx))
            do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CLEANUP", nil) end end
        elseif switch_val == 40 then
            H.eoc_spawn_item(H.u(ctx), "bloodthorne_druid_bandage_03", 1, false, false, nil)
            eoc_bloodthorne_druid_stop_bleeding_case_3(H.sub_ctx(ctx))
            do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CLEANUP", nil) end end
        end
    end
    return true
    end

    COND["EOC_BLOODTHORNE_DRUID_UPGRADE_GAIN_HEARTWHIP"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1) and (not (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP") == 1)) and (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)) and (not ((function() local sg = H.safe_id('skill', "pistol"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "rifle"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "shotgun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "smg"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "launcher"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "gun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)()))
    end

    EOC["EOC_BLOODTHORNE_DRUID_UPGRADE_GAIN_HEARTWHIP"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1) and (not (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP") == 1)) and (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)) and (not ((function() local sg = H.safe_id('skill', "pistol"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "rifle"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "shotgun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "smg"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "launcher"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "gun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) then
        H.eoc_add_effect(H.u(ctx), "effect_bloodthorn_druid_upgrade_ready", 604800, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(300, 36000)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION", nil) end end
        H.learn_recipe(H.u(ctx), "xe_bloodthorn_druid_upgrade_recipe")
        return true
    end
    return false
    end

    COND["EOC_BLOODTHORNE_DRUID_UPGRADE_GAIN_PROGRESSION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP") == 1) and (not ((function() local sg = H.safe_id('skill', "pistol"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "rifle"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "shotgun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "smg"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "launcher"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "gun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and ((H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true)) or (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1))
    end

    EOC["EOC_BLOODTHORNE_DRUID_UPGRADE_GAIN_PROGRESSION"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_WHIP") == 1) and (not ((function() local sg = H.safe_id('skill', "pistol"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "rifle"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "shotgun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "smg"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "launcher"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and (not ((function() local sg = H.safe_id('skill', "gun"); return H.u(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.u(ctx), sg).value == true end)())) and ((H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "VAMPIRE_ANATHEMA") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "VAMPIRE_ANATHEMA")).value == true)) or (H.char_has_trait(H.npc(ctx), "VAMPIRE") == 1)) then
        if (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).has_weapon == true)) or (((function() local fg = H.safe_id('json_flag', "MAGIC_FOCUS"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) and ((function() local fg = H.safe_id('json_flag', "REACH3"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) then
            H.set_var("actor", H.u(ctx), ctx, "bloodthorn_druid_vampire_heartwhip_kills", (H.var_num(H.u(ctx), "bloodthorn_druid_vampire_heartwhip_kills")) + (1))
        else
            H.set_var("actor", H.u(ctx), ctx, "bloodthorn_druid_vampire_heartwhip_kills", (H.var_num(H.u(ctx), "bloodthorn_druid_vampire_heartwhip_kills")) + (0.3334))
        end
        if (H.var_num(H.u(ctx), "bloodthorn_druid_vampire_heartwhip_kills") >= H.var_num(H.u(ctx), "bloodthorn_druid_vampires_killed_to_upgrade")) and (not (H.has_effect(H.u(ctx), "effect_bloodthorn_druid_upgrade_ready"))) then
            if not (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_CREATE_THORN_PRISON") == 1) then
                if H.char_sum_traits_cat(H.u(ctx), "ARVORE_ALCHEMY", "ALL") >= H.var_num(H.u(ctx), "bloodthorn_druid_required_arvore_traits") then
                    H.eoc_add_effect(H.u(ctx), "effect_bloodthorn_druid_upgrade_ready", 604800, nil, nil, nil)
                    do local _t = math.max(1, H.rand_int(300, 36000)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION", nil) end end
                else
                    services.messages.add(ctx:expand_text(services.translate("Your heartvines twitch as the vampire dies, but soon grow quiescent.  They need more elemental power in order to catalyze the vampire blood into new thornwitchery.")), "mixed")
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_WARNING"] = function(ctx)
        return ("vampire_virus" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1)
    end

    EOC["EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_WARNING"] = function(ctx)
    if ("vampire_virus" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") == 1) then
        services.messages.add(ctx:expand_text(services.translate("You feel a burning sensation in your veins and your heartvines twitch.  The blood-drinkers have infected you with their foul curse.  Rest within the wilds to allow your heartvines to purge it, before they destroy you in their attempt.")), "mixed")
        do local _t = math.max(1, math.floor((((3600 - (H._jm_vampire_total_tier_one_traits(ctx) * 15)) - (H._jm_vampire_total_tier_two_traits(ctx) * 45)) - (H._jm_vampire_total_tier_three_traits(ctx) * 135)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_PERIODIC_BLOOD_DRAIN", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BLOOD_ADDICTION"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(2000)) <= H._jm_addiction_rational(ctx, 2000, 20, H.char_addiction(H.u(ctx), "blood", "intensity"))
    end

    EOC["EOC_BLOOD_ADDICTION"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(2000)) <= H._jm_addiction_rational(ctx, 2000, 20, H.char_addiction(H.u(ctx), "blood", "intensity")) then
        eoc_blood_addiction_snippet_type(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_BLOOD_CRAVING_START"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_BLOOD_CRAVING") == 1) and (not (H.has_effect(H.u(ctx), "effect_drank_blood_recently")))
    end

    EOC["EOC_BLOOD_CRAVING_START"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_BLOOD_CRAVING") == 1) and (not (H.has_effect(H.u(ctx), "effect_drank_blood_recently"))) then
        do local _t = math.max(1, H.rand_int(180, 360)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BLOOD_CRAVING_CAUSE", nil) end end
        services.messages.add(ctx:expand_text(services.translate("You feel a growing craving for blood.  If you do not drink blood soon, the craving will grow unbearable for a short time.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_BREAK_VAMPIRE_TRUCE"] = function(ctx)
        return ((H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true))) and (H.npc(ctx) ~= nil)
    end

    EOC["EOC_BREAK_VAMPIRE_TRUCE"] = function(ctx)
    if ((H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true))) and (H.npc(ctx) ~= nil) then
        eoc_break_vampire_truce_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_DHAMPIR_GAIN_NEW_POWER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1
    end

    eoc_dhampir_gain_new_power = function(ctx)
    if H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1 then
        if ((H._jm_vampire_total_tier_one_traits(ctx) + services.random.native_int(0, H.round_half_away(5))) + services.random.native_int(0, H.round_half_away(5))) >= 11 then
            H.run_eoc("EOC_DHAMPIR_GAIN_NEW_POWER_TIER_2", ctx, nil, nil, nil)
        else
            do local _ok = false; local _ids = {}; for _, s in ipairs({ "EYEGLEAM", "STAMINAFORBLOOD", "COMMUNE_NIGHT", "VAMPIRIC_STRENGTH", "VAMPIRIC_RESILIENCE", "VAMPIRE_HEIGHTENED_SENSES", "VAMPIRE_SILENT_MOVE", "VAMPIRE_HEALTH_BONUS", "VAMPIRE_SENSE_CHILDREN_OF_THE_NIGHT", "DHAMPIR_REDUCED_COLD_TEMPS" }) do local g = H.safe_id("mutation", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "mutation", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
                if _ok then eoc_dhampir_gain_new_power_message(H.sub_ctx(ctx)) end
                if _ok then eoc_dhampir_gain_new_power_reset_value(H.sub_ctx(ctx)) end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_DHAMPIR_GAIN_NEW_POWER"] = eoc_dhampir_gain_new_power

    COND["EOC_DHAMPIR_GAIN_WEAKNESSES"] = function(ctx)
        return H.var_num(H.u(ctx), "dhampir_have_ever_drunk_blood") == 0
    end

    eoc_dhampir_gain_weaknesses = function(ctx)
    if H.var_num(H.u(ctx), "dhampir_have_ever_drunk_blood") == 0 then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "DHAMPIR_WEAKNESS_SUN_SLEEPINESS", "DHAMPIR_WEAKNESS_SLOW_HEALING", "DHAMPIR_WEAKNESS_ANIMAL_DISCORD", "DHAMPIR_WEAKNESS_WATER_PAIN", "DHAMPIR_WEAKNESS_CORPSELIKE_PALLOR" }) do local g = H.safe_id("mutation", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "mutation", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_dhampir_gain_new_weakness_message(H.sub_ctx(ctx)) end
        end
        return true
    else
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "DHAMPIR_WEAKNESS_SUN_SLEEPINESS", "DHAMPIR_WEAKNESS_SLOW_HEALING", "DHAMPIR_WEAKNESS_ANIMAL_DISCORD", "DHAMPIR_WEAKNESS_WATER_PAIN", "DHAMPIR_WEAKNESS_CORPSELIKE_PALLOR", "DHAMPIR_WEAKNESS_BLOODTHIRST", "DHAMPIR_WEAKNESS_OVERWHELMING_ARROGANCE", "DHAMPIR_WEAKNESS_SLOWER_BLOOD_GAIN", "DHAMPIR_WEAKNESS_LOWER_KCAL_FROM_FOOD", "DHAMPIR_WEAKNESS_BURNED_BY_THE_SUN" }) do local g = H.safe_id("mutation", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "mutation", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_dhampir_gain_new_weakness_message(H.sub_ctx(ctx)) end
        end
        return false
    end
    end
    EOC["EOC_DHAMPIR_GAIN_WEAKNESSES"] = eoc_dhampir_gain_weaknesses

    EOC["EOC_HYPNOTIC_GAZE_activated"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "vampire_hypnotic_gaze_power_level", (((((2 + (H.var_num(H.npc(ctx), "vampire_total_tier_one_traits_plus_potency") * 0.5)) + (H.var_num(H.npc(ctx), "vampire_total_tier_two_traits") * 0.75)) + (H.var_num(H.npc(ctx), "vampire_total_tier_three_traits") * 1.2)) + (H.var_num(H.npc(ctx), "vampire_total_tier_four_traits") * 2.5)) + (H.var_num(H.npc(ctx), "vampire_total_tier_five_traits_plus_cauldron") * 3.5)))
    eoc_hypnotic_gaze_activated_2(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_BLOODTHORNE_DRUID_PURGE_VAMPIRISM_IN_OTHER"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "narcosis", 1800, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "sleep", 1800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_GENERIC_EOC"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 1800))) end end
    do local _t = math.max(1, 1800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_OPEN_DIALOGUE_VAMPIRE_HUNTER_BLOODTHORNE_PERFORM_CURE", nil) end end
    if H.char_has_trait(H.u(ctx), "VAMPIRE") == 1 then
        ccb.presentation.notice(ctx:expand_text(services.translate("You wait as the heartvines do their work.  Once they're done they retract, leaving you with deep lacerations and terrible pain…but without your curse.")))
    else
        ccb.presentation.notice(ctx:expand_text(services.translate("You wait as the heartvines do their work.  Once they're done they retract, leaving you in terrible pain…but without your curse.")))
    end
    H.set_char_hp(H.u(ctx), "head", services.random.native_float((H._jm_vampire_bloodthorne_maximal_cure_damage(ctx) / 2), H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)), "-=")
    H.set_char_hp(H.u(ctx), "torso", services.random.native_float((H._jm_vampire_bloodthorne_maximal_cure_damage(ctx) / 2), H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)), "-=")
    H.set_char_hp(H.u(ctx), "arm_l", services.random.native_float((H._jm_vampire_bloodthorne_maximal_cure_damage(ctx) / 2), H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)), "-=")
    H.set_char_hp(H.u(ctx), "arm_r", services.random.native_float((H._jm_vampire_bloodthorne_maximal_cure_damage(ctx) / 2), H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)), "-=")
    H.set_char_hp(H.u(ctx), "leg_l", services.random.native_float((H._jm_vampire_bloodthorne_maximal_cure_damage(ctx) / 2), H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)), "-=")
    H.set_char_hp(H.u(ctx), "leg_r", services.random.native_float((H._jm_vampire_bloodthorne_maximal_cure_damage(ctx) / 2), H._jm_vampire_bloodthorne_maximal_cure_damage(ctx)), "-=")
    local _a27 = H.u(ctx)
    if _a27 then services.characters.adjust(_a27, { pain = math.floor((30 + services.random.native_int(0, H.round_half_away(30)))) }) end
    do local _eg = H.safe_id('effect', "vampire_virus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    H.lose_trait(H.u(ctx), "VAMPIRE")
    H.lose_trait(H.u(ctx), "VAMPIRE_TRUCE")
    H.lose_trait(H.u(ctx), "VAMPIRE_BLOOD_ARTS")
    H.lose_trait(H.u(ctx), "EYEGLEAM")
    H.lose_trait(H.u(ctx), "BLOOD_FUN")
    H.lose_trait(H.u(ctx), "VAMPIRIC_STRENGTH")
    H.lose_trait(H.u(ctx), "VAMPIRE_HEALTH_BONUS")
    H.lose_trait(H.u(ctx), "VAMPIRE_HEIGHTENED_SENSES")
    H.lose_trait(H.u(ctx), "VAMPIRE_SILENT_MOVE")
    H.lose_trait(H.u(ctx), "STAMINAFORBLOOD")
    H.lose_trait(H.u(ctx), "COMMUNE_NIGHT")
    H.lose_trait(H.u(ctx), "COAGULANTWEAVE")
    H.lose_trait(H.u(ctx), "VAMPIRE_SENSE_CHILDR")
    H.lose_trait(H.u(ctx), "VAMPIRE2")
    H.lose_trait(H.u(ctx), "BLOODHEAL")
    H.lose_trait(H.u(ctx), "VAMPIRIC_DODGE")
    H.lose_trait(H.u(ctx), "VAMPIRE_STEALTH_BON")
    H.lose_trait(H.u(ctx), "VAMPIRE_FEAR_GAZE")
    H.lose_trait(H.u(ctx), "VAMPIRE_FEIGN_DEATH")
    H.lose_trait(H.u(ctx), "VAMPIRE_WALK_ON_WALL")
    H.lose_trait(H.u(ctx), "VAMPIRE_BEAST_CLAWS")
    H.lose_trait(H.u(ctx), "VAMPIRE_BEAST_CLAWS_")
    H.lose_trait(H.u(ctx), "VAMPIRE_SEE_HEAT")
    H.lose_trait(H.u(ctx), "VAMPIRE_BLOOD_TEMPOR")
    H.lose_trait(H.u(ctx), "VAMPIRE3")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_MORE_BLOOD")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_GROTESQUE")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_EARTH_SLEEP")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_HOLY_BURN")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_VAST_WATER_BURN")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_ANIMAL_HATE")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_FIRE_VULNERABLE")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_COLD_BLOODED")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NEED_LIVING_BLOOD")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NEED_HUMAN_BLOOD")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_BLOOD_CRAVING")
    H.lose_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NO_FUN")
    do local _eg = H.safe_id('effect', "vampire_need_living_blood"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _g = H.safe_id('morale', "morale_vw_no_fun"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
    do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end

    COND["EOC_VAMPIRE_BLEED_CHECK"] = function(ctx)
        return ("bleed" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_VAMPIRE_BLEED_CHECK"] = function(ctx)
    if "bleed" == (H.var_str("context", nil, ctx, "effect", "")) then
        eoc_vampire_bleed_stolen_blood(H.sub_ctx(ctx))
        eoc_dhampir_bleed_stolen_blood(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_VAMPIRE_EARTH_SLUMBER_activated_2"] = function(ctx)
        return not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9))
    end

    eoc_vampire_earth_slumber_activated_2 = function(ctx)
    if not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9)) then
        eoc_vampire_earth_slumber_activated_3(H.sub_ctx(ctx))
        return true
    else
        H.teleport_to_var(ctx, "actor", H.u(ctx), "VAMPIRE_sleep_in_earth_starting_point")
        services.messages.add(ctx:expand_text(services.translate("You feel yourself rising until you stand in the clear air once again.")), "good")
        return false
    end
    end
    EOC["EOC_VAMPIRE_EARTH_SLUMBER_activated_2"] = eoc_vampire_earth_slumber_activated_2

    COND["EOC_VAMPIRE_FEAR_GAZE_activated_2"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_vampire_fear_gazed"))) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1))
    end

    eoc_vampire_fear_gaze_activated_2 = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_vampire_fear_gazed"))) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1)) then
        eoc_vampire_fear_gaze_activated_3(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_VAMPIRE_FEAR_GAZE_activated_2"] = eoc_vampire_fear_gaze_activated_2

    COND["EOC_last_breath_mist"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE_LAST_BREATH_MIST") == 1) and (not (H.has_effect(H.u(ctx), "last_breath_mist_cooldown"))) and (H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 1800)
    end

    EOC["EOC_last_breath_mist"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE_LAST_BREATH_MIST") == 1) and (not (H.has_effect(H.u(ctx), "last_breath_mist_cooldown"))) and (H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 1800) then
        if H.u(ctx) then services.characters.prevent_death(H.u(ctx)); if ctx.prevent_death_fn then ctx.prevent_death_fn() end end
        eoc_vampire_mist_form_trait_activated(H.sub_ctx(ctx))
        H.set_char_hp(H.u(ctx), "torso", math.max(H.char_hp(H.u(ctx), "torso", false), 30), "=")
        H.set_char_hp(H.u(ctx), "head", math.max(H.char_hp(H.u(ctx), "head", false), 30), "=")
        H.set_char_hp(H.u(ctx), "arm_l", math.max(H.char_hp(H.u(ctx), "arm_l", false), 30), "=")
        H.set_char_hp(H.u(ctx), "arm_r", math.max(H.char_hp(H.u(ctx), "arm_r", false), 30), "=")
        H.set_char_hp(H.u(ctx), "leg_l", math.max(H.char_hp(H.u(ctx), "leg_l", false), 30), "=")
        H.set_char_hp(H.u(ctx), "leg_r", math.max(H.char_hp(H.u(ctx), "leg_r", false), 30), "=")
        do local _eg = H.safe_id('effect', "downed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "stunned"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "corroding"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "onfire"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "dazed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "venom_blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "formication"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "blisters"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "frostbite"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "frostbite_recovery"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "wet"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "slimed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "migo_atmosphere"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "fetid_goop"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "sap"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "nausea"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bleed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        local _a38 = H.u(ctx)
        if _a38 then services.characters.adjust(_a38, { pain = math.floor((0) - (H.char_pain(_a38))) }) end
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        local _a39 = H.u(ctx)
        if _a39 then services.characters.adjust(_a39, { pain = math.floor((0) - (H.char_pain(_a39))) }) end
        H.set_char_val_extra(H.u(ctx), "rad", 0, "=")
        H.eoc_loc_var(H.u(ctx), ctx, "global", "last_breath_new_pos", nil, nil, nil, { min_radius = 25, max_radius = 30 }, nil, false, true, {  }, {  })
        do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2400; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.char_has_trait(H.u(ctx), "VAMPIRE_LAST_BREATH_MIST_UPGRADE") == 1 then
            H.eoc_add_effect(H.u(ctx), "last_breath_mist_cooldown", 302400, nil, nil, nil)
        else
            H.eoc_add_effect(H.u(ctx), "last_breath_mist_cooldown", 604800, nil, nil, nil)
        end
        H.teleport_to_var(ctx, "global", nil, "last_breath_new_pos", { force = true })
        ccb.presentation.notice(ctx:expand_text(services.translate("As you are about to die, your body instinctively turns to mist before reappearing nearby with some of its wounds closed.")))
        return true
    end
    return false
    end

    COND["EOC_VAMPIRE_ZEPHYR_WATER_RUN"] = function(ctx)
        return (H.has_effect(H.u(ctx), "haste_vampire")) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_VAST_WATER_BURN") == 1))
    end

    EOC["EOC_VAMPIRE_ZEPHYR_WATER_RUN"] = function(ctx)
    if (H.has_effect(H.u(ctx), "haste_vampire")) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_VAST_WATER_BURN") == 1)) then
        if H.has_effect(H.u(ctx), "haste_vampire_water_running") then
            eoc_vampire_zephyr_water_run_followup(H.sub_ctx(ctx))
        else
            if not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) then
                H.eoc_add_effect(H.u(ctx), "haste_vampire_water_running", -1, nil, nil, nil)
            end
        end
        return true
    end
    return false
    end

    COND["EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "DHAMPIR_TRAIT" }) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1)) and ("zombie_virus" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "DHAMPIR_TRAIT" }) and (not (H.char_has_trait(H.u(ctx), "VAMPIRE4") == 1)) and ("zombie_virus" == (H.var_str("context", nil, ctx, "effect", ""))) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_ddotd_zombie_virus_resistance", 176400, nil, nil, nil)
        if services.random.native_probability((1), (4)) then
            do local _eg = H.safe_id('effect', "zombie_virus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            do local _eg = H.safe_id('effect', "effect_xe_ddotd_zombie_virus_resistance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            services.messages.add(ctx:expand_text(services.translate("You've started feeling a bit better.  Maybe your unique condition has saved you from the zombie bite's inexorable death…this time.")), "good")
        else
            do local _t = math.max(1, 86400); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION_FOLLOWUP", nil) end end
        end
        return true
    end
    return false
    end

    COND["STORMWROUGHT_BLOOD_HIGH_CHARGE"] = function(ctx)
        return H.var_num(H.u(ctx), "stormwrought_blood_charge") >= 10
    end

    eoc_stormwrought_blood_high_charge = function(ctx)
    if H.var_num(H.u(ctx), "stormwrought_blood_charge") >= 10 then
        services.messages.add(ctx:expand_text(services.translate("The stormwrought blood boils intensely for a moment before returning to its inert state.")), "info")
        return true
    else
        eoc_stormwrought_blood_low_charge(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["STORMWROUGHT_BLOOD_HIGH_CHARGE"] = eoc_stormwrought_blood_high_charge

    COND["eoc_vampire_blood_to_kcal_check_size_huge"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "HUGE")
    end

    eoc_vampire_blood_to_kcal_check_size_huge = function(ctx)
    if H.char_has_flag(H.u(ctx), "HUGE") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) * (2))
        eoc_vampire_blood_to_kcal_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_vampire_blood_to_kcal_convert(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["eoc_vampire_blood_to_kcal_check_size_huge"] = eoc_vampire_blood_to_kcal_check_size_huge

    COND["EOC_DHAMPIR_CHECK_FOR_POWER_UPGRADES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and (H.var_num(H.u(ctx), "dhampir_blood_spent_compare_value_for_powers") > 0)
    end

    EOC["EOC_DHAMPIR_CHECK_FOR_POWER_UPGRADES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "DHAMPIR_TRAIT") == 1) and (H.var_num(H.u(ctx), "dhampir_blood_spent_compare_value_for_powers") > 0) then
        H.set_var("context", nil, ctx, "target_value", (100000 + (((H._jm_vampire_total_tier_one_traits(ctx) * 5000) + (H._jm_vampire_total_tier_two_traits(ctx) * 7500)) + (H._jm_vampire_total_tier_three_traits(ctx) * 10000))))
        services.messages.add(ctx:expand_text(services.translate("Odds of gaining a new power are <u_val:dhampir_blood_spent_compare_value_for_powers> in <context_val:target_value>.")), "debug")
        if (not (H.has_effect(H.u(ctx), "sleep"))) and services.random.native_probability((H.var_num(H.u(ctx), "dhampir_blood_spent_compare_value_for_powers")), (ctx:get_number("target_value") or 0)) then
            eoc_dhampir_gain_new_power(H.sub_ctx(ctx))
        else
            H.set_var("actor", H.u(ctx), ctx, "dhampir_blood_spent_compare_value_for_powers", (H.var_num(H.u(ctx), "dhampir_blood_spent_compare_value_for_powers")) - (services.random.native_int(0, H.round_half_away(2)) + 1))
        end
        return true
    end
    return false
    end

    COND["EOC_DHAMPIR_GAIN_WEAKNESSES_TIER_2"] = function(ctx)
        return H.var_num(H.u(ctx), "dhampir_have_tier_2_weakness") ~= 1
    end

    EOC["EOC_DHAMPIR_GAIN_WEAKNESSES_TIER_2"] = function(ctx)
    if H.var_num(H.u(ctx), "dhampir_have_tier_2_weakness") ~= 1 then
        eoc_dhampir_gain_weaknesses(H.sub_ctx(ctx))
        H.set_var("actor", H.u(ctx), ctx, "dhampir_have_tier_2_weakness", 1)
        return true
    end
    return false
    end

    COND["EOC_DHAMPIR_GAIN_WEAKNESSES_TIER_3"] = function(ctx)
        return H.var_num(H.u(ctx), "dhampir_have_tier_3_weakness") ~= 1
    end

    EOC["EOC_DHAMPIR_GAIN_WEAKNESSES_TIER_3"] = function(ctx)
    if H.var_num(H.u(ctx), "dhampir_have_tier_3_weakness") ~= 1 then
        eoc_dhampir_gain_weaknesses(H.sub_ctx(ctx))
        H.set_var("actor", H.u(ctx), ctx, "dhampir_have_tier_3_weakness", 1)
        return true
    end
    return false
    end

    COND["EOC_VAMPIRE_EARTH_SLUMBER_activated"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_soil" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) == true
    end

    EOC["EOC_VAMPIRE_EARTH_SLUMBER_activated"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_soil" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)()) then
        eoc_vampire_earth_slumber_activated_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be on diggable soil to sink into it.")), "bad")
        return false
    end
    end

    EOC["EOC_VAMPIRE_FEAR_GAZE_activated"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "vampire_fear_gaze_power_level", (((((H.var_num(H.npc(ctx), "vampire_total_tier_one_traits_plus_potency") * 0.5) + (H.var_num(H.npc(ctx), "vampire_total_tier_two_traits") * 0.75)) + (H.var_num(H.npc(ctx), "vampire_total_tier_three_traits") * 1)) + (H.var_num(H.npc(ctx), "vampire_total_tier_four_traits") * 2)) + (H.var_num(H.npc(ctx), "vampire_total_tier_five_traits_plus_cauldron") * 3)))
    eoc_vampire_fear_gaze_activated_2(H.sub_ctx(ctx))
    return true
    end

    COND["STORMWROUGHT_BLOOD_FULL_CHARGE"] = function(ctx)
        return H.var_num(H.u(ctx), "stormwrought_blood_charge") >= 25
    end

    eoc_stormwrought_blood_full_charge = function(ctx)
    if H.var_num(H.u(ctx), "stormwrought_blood_charge") >= 25 then
        services.messages.add(ctx:expand_text(services.translate("As the stormwrought blood becomes fully charged, it starts simmering.")), "good")
        do local g = H.safe_id('item', "stormwrought_blood_itert"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        H.eoc_spawn_item(H.u(ctx), "stormwrought_blood_charged", 1, false, false, nil)
        H.set_var("actor", H.u(ctx), ctx, "stormwrought_blood_charge", 0)
        return true
    else
        eoc_stormwrought_blood_high_charge(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["STORMWROUGHT_BLOOD_FULL_CHARGE"] = eoc_stormwrought_blood_full_charge

    COND["eoc_vampire_blood_to_kcal_check_size_large"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "LARGE")
    end

    eoc_vampire_blood_to_kcal_check_size_large = function(ctx)
    if H.char_has_flag(H.u(ctx), "LARGE") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) * (1.5))
        eoc_vampire_blood_to_kcal_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_vampire_blood_to_kcal_check_size_huge(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["eoc_vampire_blood_to_kcal_check_size_large"] = eoc_vampire_blood_to_kcal_check_size_large

    COND["CHARGE_STORMWROUGHT_BLOOD"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") and services.random.native_probability(1, (12))) or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and H.char_has_item(H.u(ctx), "stormwrought_blood_itert") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) == true
    end

    EOC["CHARGE_STORMWROUGHT_BLOOD"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") and services.random.native_probability(1, (12))) or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and H.char_has_item(H.u(ctx), "stormwrought_blood_itert") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        H.set_var("actor", H.u(ctx), ctx, "stormwrought_blood_charge", (H.var_num(H.u(ctx), "stormwrought_blood_charge")) + (1))
        eoc_stormwrought_blood_full_charge(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["eoc_vampire_blood_to_kcal_check_size_small"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "SMALL")
    end

    eoc_vampire_blood_to_kcal_check_size_small = function(ctx)
    if H.char_has_flag(H.u(ctx), "SMALL") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) / (3))
        eoc_vampire_blood_to_kcal_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_vampire_blood_to_kcal_check_size_large(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["eoc_vampire_blood_to_kcal_check_size_small"] = eoc_vampire_blood_to_kcal_check_size_small

    COND["eoc_vampire_blood_to_kcal_check_size_tiny"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "TINY")
    end

    eoc_vampire_blood_to_kcal_check_size_tiny = function(ctx)
    if H.char_has_flag(H.u(ctx), "TINY") then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", (H.var_num(H.u(ctx), "calories_needed")) / (8))
        eoc_vampire_blood_to_kcal_convert(H.sub_ctx(ctx))
        return true
    else
        eoc_vampire_blood_to_kcal_check_size_small(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["eoc_vampire_blood_to_kcal_check_size_tiny"] = eoc_vampire_blood_to_kcal_check_size_tiny

    COND["eoc_vampire_blood_to_kcal"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "BLOOD_DRINKER") == 1
    end

    EOC["eoc_vampire_blood_to_kcal"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "BLOOD_DRINKER") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "calories_needed", 95000)
        eoc_vampire_blood_to_kcal_check_size_tiny(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
