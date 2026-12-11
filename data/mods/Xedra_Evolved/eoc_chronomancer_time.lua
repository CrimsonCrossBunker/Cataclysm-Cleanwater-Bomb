-- Domain EOC handlers: Xedra_Evolved / eoc_chronomancer_time
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_xedra_chronomancer_looping_wound_damage
    local eoc_xedra_chronomancer_unstable_powers
    local eoc_xedra_time_load_variables_dynamic
    local eoc_xedra_time_save_variables_dynamic
    local eoc_xedra_looping_wound_begin

    COND["EOC_XEDRA_CHRONOMANCER_LOOPING_WOUND_DAMAGE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_LOOPING_WOUND") == 1
    end

    eoc_xedra_chronomancer_looping_wound_damage = function(ctx)
    if H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_LOOPING_WOUND") == 1 then
        services.messages.add(ctx:expand_text(services.translate("You feel a sharp jolt of pain as a stab wound suddenly opens in your belly!")), "bad")
        H.set_char_hp(H.u(ctx), "torso", 10, "-=")
        H.set_var("actor", H.u(ctx), ctx, "xedra_last_damage_taken", 10)
        H.set_var("actor", H.u(ctx), ctx, "xedra_last_damage_taken_bodypart", "torso")
        local _a4 = H.u(ctx)
        if _a4 then services.characters.adjust(_a4, { pain = 30 }) end
        H.set_var("actor", H.u(ctx), ctx, "xedra_last_pain_taken", 30)
        H.eoc_add_effect(H.u(ctx), "bleed", 600, "torso", nil, nil)
        H.schedule_eoc(86400, "eoc:EOC_XEDRA_CHRONOMANCER_LOOPING_WOUND_DAMAGE")
        return true
    end
    return false
    end
    EOC["EOC_XEDRA_CHRONOMANCER_LOOPING_WOUND_DAMAGE"] = eoc_xedra_chronomancer_looping_wound_damage

    COND["EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_PREVENT_DEATH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_xedra_chronomancer_stable_timeloop")
    end

    EOC["EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_PREVENT_DEATH"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_xedra_chronomancer_stable_timeloop") then
        H.adjust_vitamin(H.u(ctx), "blood", 0, "=")
        if H.u(ctx) then services.characters.prevent_death(H.u(ctx)); if ctx.prevent_death_fn then ctx.prevent_death_fn() end end
        H.set_char_hp(H.u(ctx), "ALL", 1000, "=")
        H.remove_effect(H.u(ctx), "effect_xedra_chronomancer_stable_timeloop")
        return true
    end
    return false
    end

    COND["EOC_XEDRA_CHRONOMANCER_UNSTABLE_POWERS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_UNSTABLE_POWERS") == 1
    end

    eoc_xedra_chronomancer_unstable_powers = function(ctx)
    if H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_UNSTABLE_POWERS") == 1 then
        if (H._jm_xedra_chron_toggled_spell_count(ctx) > 0) and (services.random.native_float(0, 5) > H._jm_xedra_chron_toggled_spell_count(ctx)) then
            services.messages.add(ctx:expand_text(services.translate("Your chronomantic powers destabilize and you lose their effects!")), "neutral")
            H.remove_effect(H.u(ctx), "effect_xedra_chronomancer_chronal_accel")
            H.remove_effect(H.u(ctx), "effect_xedra_chronomancer_destabilizing_strikes")
            H.remove_effect(H.u(ctx), "effect_xedra_chronomancer_stabilize_timeline")
            H.remove_effect(H.u(ctx), "effect_xedra_chronomancer_reverse_entropy")
            H.remove_effect(H.u(ctx), "effect_xedra_chronomancer_stable_timeloop")
        end
        H.schedule_eoc(H.rand_int(1800, 7200), "eoc:EOC_XEDRA_CHRONOMANCER_UNSTABLE_POWERS")
        return true
    end
    return false
    end
    EOC["EOC_XEDRA_CHRONOMANCER_UNSTABLE_POWERS"] = eoc_xedra_chronomancer_unstable_powers

    COND["EOC_XEDRA_DAMAGE_REVERSAL"] = function(ctx)
        return H.var_num(H.u(ctx), "xedra_last_damage_taken") > 0
    end

    EOC["EOC_XEDRA_DAMAGE_REVERSAL"] = function(ctx)
    if H.var_num(H.u(ctx), "xedra_last_damage_taken") > 0 then
        if "bp_null" == "u_xedra_last_damage_taken_bodypart" then
            H.set_char_hp(H.u(ctx), "ALL", H.var_num(H.u(ctx), "xedra_last_damage_taken"), "+=")
            H.set_var("actor", H.u(ctx), ctx, "xedra_last_damage_taken", 0)
            H.remove_effect(H.u(ctx), "bleed")
        else
            H.set_char_hp(H.u(ctx), H.var_str("actor", H.u(ctx), ctx, "xedra_last_damage_taken_bodypart", ""), H.var_num(H.u(ctx), "xedra_last_damage_taken"), "+=")
            local _a3 = H.u(ctx)
            if _a3 then services.characters.adjust(_a3, { pain = math.floor(-(H.var_num(H.u(ctx), "xedra_last_pain_taken"))) }) end
            H.set_var("actor", H.u(ctx), ctx, "xedra_last_damage_taken", 0)
            do local _eg = H.safe_id('effect', "bleed"); local _bp = (H.var_str("actor", H.u(ctx), ctx, "xedra_last_damage_taken_bodypart", "") ~= nil) and H.safe_id('body_part', H.var_str("actor", H.u(ctx), ctx, "xedra_last_damage_taken_bodypart", "")) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        services.messages.add(ctx:expand_text(services.translate("Your wound heals!")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have a previous wound to heal.")), "neutral")
        return false
    end
    end

    COND["EOC_XEDRA_TIME_LOAD_VARIABLES_DYNAMIC"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "xedra_chronomancer_prefix")) == true
    end

    eoc_xedra_time_load_variables_dynamic = function(ctx)
    if H.var_exists('context', nil, ctx, "xedra_chronomancer_prefix") then
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_location_before_<context_val:xedra_chronomancer_prefix>"))
        do local _p = H.resolve_var_get(ctx, (H.resolve_var_get(ctx, "temp_var", false) or (ctx and ctx:get("temp_var"))), true); if _p then if ctx and ctx.proxy_teleport then ctx.proxy_teleport(_p, nil) elseif ctx.avatar_death then services.relocation.teleport_deceased_avatar(_p, nil) elseif H.u(ctx) then services.relocation.teleport_character(H.u(ctx), _p, nil) end end end
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_pain_before_<context_val:xedra_chronomancer_prefix>"))
        local _a5 = H.u(ctx)
        if _a5 then services.characters.adjust(_a5, { pain = math.floor((H.global_var_num("v_temp_var")) - (H.char_pain(_a5))) }) end
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_kcal_before_<context_val:xedra_chronomancer_prefix>"))
        H.adjust_calories(H.u(ctx), H.global_var_num("v_temp_var"), "=", false)
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_thirst_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_val_extra(H.u(ctx), "thirst", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_blood_before_<context_val:xedra_chronomancer_prefix>"))
        H.adjust_vitamin(H.u(ctx), "blood", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_redcells_before_<context_val:xedra_chronomancer_prefix>"))
        H.adjust_vitamin(H.u(ctx), "redcells", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_calcium_before_<context_val:xedra_chronomancer_prefix>"))
        H.adjust_vitamin(H.u(ctx), "calcium", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_iron_before_<context_val:xedra_chronomancer_prefix>"))
        H.adjust_vitamin(H.u(ctx), "iron", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_vitC_before_<context_val:xedra_chronomancer_prefix>"))
        H.adjust_vitamin(H.u(ctx), "vitC", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_rad_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_val_extra(H.u(ctx), "rad", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_sleepiness_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_val_extra(H.u(ctx), "sleepiness", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_sleep_deprivation_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_val_extra(H.u(ctx), "sleep_deprivation", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_stamina_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_val_extra(H.u(ctx), "stamina", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_all_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "ALL", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_torso_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "torso", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_head_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "head", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_eyes_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "eyes", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_mouth_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "mouth", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_arm_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "arm_l", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_hand_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "hand_l", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_arm_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "arm_r", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_hand_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "hand_r", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_leg_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "leg_r", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_foot_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "foot_r", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_leg_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "leg_l", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_hp_foot_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_char_hp(H.u(ctx), "foot_l", H.global_var_num("v_temp_var"), "=")
        H.set_var("context", nil, ctx, "temp_var", ctx:expand_text("u_xedra_bleed_before_<context_val:xedra_chronomancer_prefix>"))
        if H.global_var_num("v_temp_var") == 0 then
            H.remove_effect(H.u(ctx), "bleed")
        end
        return true
    end
    return false
    end
    EOC["EOC_XEDRA_TIME_LOAD_VARIABLES_DYNAMIC"] = eoc_xedra_time_load_variables_dynamic

    COND["EOC_XEDRA_TIME_SAVE_VARIABLES_DYNAMIC"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "xedra_chronomancer_prefix")) == true
    end

    eoc_xedra_time_save_variables_dynamic = function(ctx)
    if H.var_exists('context', nil, ctx, "xedra_chronomancer_prefix") then
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_location_before_<context_val:xedra_chronomancer_prefix>"))
        H.eoc_loc_var(H.u(ctx), ctx, "indirect", (H.resolve_var_get(ctx, "target_var", false) or (ctx and ctx:get("target_var"))), nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_pain_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", (((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_kcal_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_thirst_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_blood_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_vitamin(H.u(ctx), "blood"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_redcells_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_vitamin(H.u(ctx), "redcells"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_rad_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_vitamin(H.u(ctx), "rad"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_calcium_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_vitamin(H.u(ctx), "calcium"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_iron_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_vitamin(H.u(ctx), "iron"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_vitC_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_vitamin(H.u(ctx), "vitC"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_sleepiness_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_sleep_deprivation_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_val_extra(H.u(ctx), "sleep_deprivation"))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_stamina_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", (((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_all_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "ALL", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_torso_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "torso", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_head_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "head", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_eyes_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "eyes", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_mouth_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "mouth", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_arm_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "arm_l", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_hand_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "hand_l", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_arm_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "arm_r", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_hand_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "hand_r", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_leg_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "leg_l", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_foot_l_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "foot_l", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_leg_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "leg_r", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_hp_foot_r_before_<context_val:xedra_chronomancer_prefix>"))
        H.set_var("global", nil, ctx, "v_target_var", H.char_hp(H.u(ctx), "foot_r", false))
        H.set_var("context", nil, ctx, "target_var", ctx:expand_text("u_xedra_bleed_before_<context_val:xedra_chronomancer_prefix>"))
        if H.has_effect(H.u(ctx), "bleed") then
            H.set_var("global", nil, ctx, "v_target_var", 1)
        else
            H.set_var("global", nil, ctx, "v_target_var", 0)
        end
        return true
    end
    return false
    end
    EOC["EOC_XEDRA_TIME_SAVE_VARIABLES_DYNAMIC"] = eoc_xedra_time_save_variables_dynamic

    EOC["EOC_XEDRA_TRACK_LAST_HIT"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "xedra_last_damage_taken", (ctx:get_number("damage") or 0))
    H.set_var("actor", H.u(ctx), ctx, "xedra_last_pain_taken", (ctx:get_number("pain") or 0))
    H.copy_var("context", nil, "bodypart", "actor", H.u(ctx), "xedra_last_damage_taken_bodypart", ctx)
    return true
    end

    COND["EOC_XEDRA_LOOPING_WOUND_BEGIN"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_LOOPING_WOUND") == 1
    end

    eoc_xedra_looping_wound_begin = function(ctx)
    if H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER_LOOPING_WOUND") == 1 then
        eoc_xedra_chronomancer_looping_wound_damage(H.sub_ctx(ctx))
        H.eoc_spawn_item(H.u(ctx), "xedra_chrono_knife", 1, false, false, nil)
        return true
    end
    return false
    end
    EOC["EOC_XEDRA_LOOPING_WOUND_BEGIN"] = eoc_xedra_looping_wound_begin

    COND["EOC_XEDRA_TIME_LOOP_ENDED_LOOP"] = function(ctx)
        return ("effect_xedra_time_loop" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_XEDRA_TIME_LOOP_ENDED_LOOP"] = function(ctx)
    if "effect_xedra_time_loop" == (H.var_str("context", nil, ctx, "effect", "")) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Your time loop ends!")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Your time loop ends!")))
        eoc_xedra_time_load_variables_dynamic(H.sub_ctx(ctx, { ["xedra_chronomancer_prefix"] = "time_loop" }))
        return true
    end
    return false
    end

    COND["EOC_XEDRA_TIME_LOOP_LOOP"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_xedra_time_loop")
    end

    EOC["EOC_XEDRA_TIME_LOOP_LOOP"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_xedra_time_loop") then
        eoc_xedra_time_load_variables_dynamic(H.sub_ctx(ctx, { ["xedra_chronomancer_prefix"] = "time_loop" }))
        H.schedule_eoc(5, "eoc:EOC_XEDRA_TIME_LOOP_LOOP")
        return true
    end
    return false
    end

    COND["eoc_xedra_time_freeze_character_end_activity"] = function(ctx)
        return ("effect_xedra_time_freeze" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["eoc_xedra_time_freeze_character_end_activity"] = function(ctx)
    if "effect_xedra_time_freeze" == (H.var_str("context", nil, ctx, "effect", "")) then
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        eoc_xedra_time_load_variables_dynamic(H.sub_ctx(ctx, { ["xedra_chronomancer_prefix"] = "time_freeze" }))
        return true
    end
    return false
    end

    COND["eoc_xedra_time_freeze_character_start_activity"] = function(ctx)
        return ("effect_xedra_time_freeze" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["eoc_xedra_time_freeze_character_start_activity"] = function(ctx)
    if "effect_xedra_time_freeze" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.assign_activity(H.u(ctx), "act_xedra_time_freeze", 17280000)
        eoc_xedra_time_save_variables_dynamic(H.sub_ctx(ctx, { ["xedra_chronomancer_prefix"] = "time_freeze" }))
        return true
    end
    return false
    end

    COND["EOC_CHECK_GAMESTART_CHRONOMANCER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER") == 1
    end

    EOC["EOC_CHECK_GAMESTART_CHRONOMANCER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "XEDRA_CHRONOMANCER") == 1 then
        eoc_xedra_looping_wound_begin(H.sub_ctx(ctx))
        eoc_xedra_chronomancer_unstable_powers(H.sub_ctx(ctx))
        H.adjust_vitamin(H.u(ctx), "xedra_chronomancer_insight", 51, "=")
        return true
    end
    return false
    end

    COND["EOC_XEDRA_TIME_LOOP_START_LOOP"] = function(ctx)
        return ("effect_xedra_time_loop" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_XEDRA_TIME_LOOP_START_LOOP"] = function(ctx)
    if "effect_xedra_time_loop" == (H.var_str("context", nil, ctx, "effect", "")) then
        eoc_xedra_time_save_variables_dynamic(H.sub_ctx(ctx, { ["xedra_chronomancer_prefix"] = "time_loop" }))
        H.schedule_eoc(5, "eoc:EOC_XEDRA_TIME_LOOP_LOOP")
        return true
    end
    return false
    end

end
