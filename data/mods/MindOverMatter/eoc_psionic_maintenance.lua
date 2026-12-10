-- Domain EOC handlers: MindOverMatter / eoc_psionic_maintenance
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_concentration_failure_reduce_focus
    local eoc_concentration_success_reduce_focus
    local eoc_concentration_vs_limit_calculations
    local eoc_eater_drain_3
    local eoc_end_psi_powers_maintained
    local eoc_power_toggle_remove_effects
    local eoc_psionics_kcal_cost
    local eoc_raise_attunement_above_threshold_maintenance
    local eoc_raise_attunement_below_threshold_maintenance
    local eoc_concentration_success_proficiency_master
    local eoc_eater_drain_2
    local eoc_null_break_concentration_3
    local eoc_psi_no_combat_power_character_damage_check_2
    local eoc_psi_no_combat_power_monster_damage_check_2
    local eoc_concentration_success_proficiency_int
    local eoc_null_break_concentration_2
    local eoc_concentration_success_proficiency
    local eoc_power_maintenance_concentration_check

    COND["EOC_CONCENTRATION_FAILURE_REDUCE_FOCUS"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) and (H.char_val_extra(H.u(ctx), "focus") >= 20)
    end

    eoc_concentration_failure_reduce_focus = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) and (H.char_val_extra(H.u(ctx), "focus") >= 20) then
        H.set_char_val_extra(H.u(ctx), "focus", 5, "-=")
        return true
    end
    return false
    end
    EOC["EOC_CONCENTRATION_FAILURE_REDUCE_FOCUS"] = eoc_concentration_failure_reduce_focus

    COND["EOC_CONCENTRATION_SUCCESS_REDUCE_FOCUS"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) and (H.char_val_extra(H.u(ctx), "focus") >= 15)
    end

    eoc_concentration_success_reduce_focus = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) and (H.char_val_extra(H.u(ctx), "focus") >= 15) then
        H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        return true
    end
    return false
    end
    EOC["EOC_CONCENTRATION_SUCCESS_REDUCE_FOCUS"] = eoc_concentration_success_reduce_focus

    COND["EOC_CONCENTRATION_VS_LIMIT_CALCULATIONS"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > H._jm_concentration_calculations(ctx)) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1)
    end

    eoc_concentration_vs_limit_calculations = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > H._jm_concentration_calculations(ctx)) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) then
        if not (H.has_effect(H.u(ctx), "effect_psi_intense_concentration")) then
            services.messages.add(ctx:expand_text(services.translate("It's taking you a lot of concentration to maintain your powers.  You're not sure you'll be able to do it for very long.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_psi_intense_concentration", -1, nil, nil, nil)
        end
        return true
    else
        if H.has_effect(H.u(ctx), "effect_psi_intense_concentration") then
            services.messages.add(ctx:expand_text(services.translate("The pressure on your mind lightens.  It's easier to concentrate now.")), "good")
            do local _eg = H.safe_id('effect', "effect_psi_intense_concentration"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        end
        return false
    end
    end
    EOC["EOC_CONCENTRATION_VS_LIMIT_CALCULATIONS"] = eoc_concentration_vs_limit_calculations

    COND["EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT"] = function(ctx)
        return (H.has_effect(H.npc(ctx), "effect_biokin_metabolism_enhance")) or (H.has_effect(H.npc(ctx), "effect_clair_speed_reader")) or (H.has_effect(H.npc(ctx), "effect_clair_see_auras")) or (H.has_effect(H.npc(ctx), "effect_clair_craft_bonus")) or (H.has_effect(H.npc(ctx), "effect_clair_perfect_shot")) or (H.has_effect(H.npc(ctx), "effect_photokin_light_local")) or (H.has_effect(H.npc(ctx), "effect_pyrokinetic_fire_tool")) or H.char_has_item(H.npc(ctx), "pyrokinetic_torch_weld") or (H.has_effect(H.npc(ctx), "effect_telekinetic_strength")) or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_1") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_2") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_3") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_4") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_5") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_6") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_7") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_8") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_9") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_10") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_11") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_12") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_13") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_14") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_15") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_16") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_17") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_18") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_19") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_20") or (H.has_effect(H.npc(ctx), "effect_telekinetic_levitation")) or (H.has_effect(H.npc(ctx), "effect_telepathic_learning_bonus"))
    end

    EOC["EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT"] = function(ctx)
    if (H.has_effect(H.npc(ctx), "effect_biokin_metabolism_enhance")) or (H.has_effect(H.npc(ctx), "effect_clair_speed_reader")) or (H.has_effect(H.npc(ctx), "effect_clair_see_auras")) or (H.has_effect(H.npc(ctx), "effect_clair_craft_bonus")) or (H.has_effect(H.npc(ctx), "effect_clair_perfect_shot")) or (H.has_effect(H.npc(ctx), "effect_photokin_light_local")) or (H.has_effect(H.npc(ctx), "effect_pyrokinetic_fire_tool")) or H.char_has_item(H.npc(ctx), "pyrokinetic_torch_weld") or (H.has_effect(H.npc(ctx), "effect_telekinetic_strength")) or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_1") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_2") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_3") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_4") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_5") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_6") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_7") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_8") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_9") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_10") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_11") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_12") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_13") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_14") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_15") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_16") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_17") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_18") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_19") or H.char_has_item(H.npc(ctx), "telekin_lifting_jack_20") or (H.has_effect(H.npc(ctx), "effect_telekinetic_levitation")) or (H.has_effect(H.npc(ctx), "effect_telepathic_learning_bonus")) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "BAC") > 1000) or (H.has_effect(H.u(ctx), "winded")) or (H.has_effect(H.u(ctx), "weed_high")) or (H.has_effect(H.u(ctx), "high")) or (H.has_effect(H.u(ctx), "datura")) or (H.has_effect(H.u(ctx), "hallu")) or (H.has_effect(H.u(ctx), "nausea")) or (H.has_effect(H.u(ctx), "meth")) or (H.has_effect(H.u(ctx), "onfire", "head")) or (H.has_effect(H.u(ctx), "onfire", "torso")) or (H.has_effect(H.u(ctx), "onfire", "arm_r")) or (H.has_effect(H.u(ctx), "onfire", "arm_l")) or (H.has_effect(H.u(ctx), "onfire", "leg_r")) or (H.has_effect(H.u(ctx), "onfire", "leg_l"))
    end

    EOC["EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "BAC") > 1000) or (H.has_effect(H.u(ctx), "winded")) or (H.has_effect(H.u(ctx), "weed_high")) or (H.has_effect(H.u(ctx), "high")) or (H.has_effect(H.u(ctx), "datura")) or (H.has_effect(H.u(ctx), "hallu")) or (H.has_effect(H.u(ctx), "nausea")) or (H.has_effect(H.u(ctx), "meth")) or (H.has_effect(H.u(ctx), "onfire", "head")) or (H.has_effect(H.u(ctx), "onfire", "torso")) or (H.has_effect(H.u(ctx), "onfire", "arm_r")) or (H.has_effect(H.u(ctx), "onfire", "arm_l")) or (H.has_effect(H.u(ctx), "onfire", "leg_r")) or (H.has_effect(H.u(ctx), "onfire", "leg_l")) then
        return true
    end
    return false
    end

    COND["EOC_EATER_DRAIN_3"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0) >= 200
    end

    eoc_eater_drain_3 = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0) >= 200 then
        H.eoc_cast_spell(H.u(ctx), "eater_drain_stamina", false, nil)
        services.messages.add(ctx:expand_text(services.translate("For a moment, you feel exhausted.")), "bad")
        return true
    else
        H.eoc_cast_spell(H.u(ctx), "eater_drain_health", false, nil)
        services.messages.add(ctx:expand_text(services.translate("You feel your life draining away!")), "bad")
        return false
    end
    end
    EOC["EOC_EATER_DRAIN_3"] = eoc_eater_drain_3

    EOC["EOC_END_PSI_POWERS"] = function(ctx)
    H.run_eoc("EOC_BIOKIN_REMOVE_OVERCOME_PAIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_BREATHE_SKIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_HARDENED_SKIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_CLIMATE_CONTROL", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_HAMMERHAND", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_REFLEX_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_COMBAT_DANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_PERFECTED_MOTION", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_BETTER_SENSES", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_NIGHT_EYES", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SPEED_READ", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_DANGER_SENSE", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SEE_AURAS", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_RANGED_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_DODGE_POWER", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_CRAFT_BONUS", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_CLEAR_SIGHT", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_GROUP_TACTICS", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_REDUCE_PAIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_SPEED_BOOST", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_LIGHT_DODGE", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_CAMOUFLAGE", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_HIDE_UGLY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_RADIO", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_INVISIBILITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_BLINDING_GLARE", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_FIRE_TOOL", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_WARMTH_CLOAK", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYROKIN_REMOVE_BLAZING_AURA", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_TORCH_WELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYROKIN_REMOVE_FLAME_IMMUNITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_MOMENTUM", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_WATER_WALKING", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_LIFTING_FIELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_SHIELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_JACKING_TOOL", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_LEVITATION", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_SENSE_MINDS", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_EPHEMERAL_WALK", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_STRIDE", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_WARPED_STRIKES", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_WARPER_COMBAT", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_SLOW_BLEEDING", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_HEALTH_POWER", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_CURE_DISEASE", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_INCREASED_HP", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_SUPER_HEAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH", ctx, nil, nil, nil)
    do local _eg = H.safe_id('effect', "effect_biokin_sealed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_clair_sense_rads_self"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_clair_perfect_shot"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_clair_omniscence"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_photokin_arms"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_telekinetic_slowfall"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_telekinetic_aegis"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_telepath_invisibility"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_telepath_network_effect"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_vitakin_purge_rads"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_psi_intense_concentration"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local g = H.safe_id('item', "clair_sense_rad_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local _a, _v = H.u(ctx), "vitamin_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    return true
    end

    eoc_end_psi_powers_maintained = function(ctx)
    H.run_eoc("EOC_BIOKIN_REMOVE_OVERCOME_PAIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_BREATHE_SKIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_HARDENED_SKIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_CLIMATE_CONTROL", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_HAMMERHAND", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_REFLEX_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_COMBAT_DANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_BIOKIN_REMOVE_PERFECTED_MOTION", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_BETTER_SENSES", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_NIGHT_EYES", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SPEED_READ", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_DANGER_SENSE", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SEE_AURAS", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_RANGED_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_DODGE_POWER", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_CRAFT_BONUS", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_CLEAR_SIGHT", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_GROUP_TACTICS", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_REDUCE_PAIN", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_SPEED_BOOST", ctx, nil, nil, nil)
    H.run_eoc("EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_LIGHT_DODGE", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_CAMOUFLAGE", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_HIDE_UGLY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_RADIO", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_INVISIBILITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_BLINDING_GLARE", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_FIRE_TOOL", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_WARMTH_CLOAK", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYROKIN_REMOVE_BLAZING_AURA", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_TORCH_WELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYROKIN_REMOVE_FLAME_IMMUNITY", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_MOMENTUM", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_WATER_WALKING", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_LIFTING_FIELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_SHIELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_JACKING_TOOL", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_LEVITATION", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_SENSE_MINDS", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_EPHEMERAL_WALK", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_STRIDE", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_WARPED_STRIKES", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPORT_REMOVE_WARPER_COMBAT", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_SLOW_BLEEDING", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_HEALTH_POWER", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_CURE_DISEASE", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_INCREASED_HP", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_SUPER_HEAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH", ctx, nil, nil, nil)
    do local _a, _v = H.u(ctx), "vitamin_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _eg = H.safe_id('effect', "effect_psi_intense_concentration"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_END_PSI_POWERS_MAINTAINED"] = eoc_end_psi_powers_maintained

    EOC["EOC_END_PSI_POWERS_SPECIFIC"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_OVERCOME_PAIN"] == nil or E.cond["EOC_BIOKIN_REMOVE_OVERCOME_PAIN"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Overcome Pain")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(1)] = "EOC_BIOKIN_REMOVE_OVERCOME_PAIN" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE"] == nil or E.cond["EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Physical Enhancement")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(2)] = "EOC_BIOKIN_REMOVE_PHYSICAL_ENHANCE" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_BREATHE_SKIN"] == nil or E.cond["EOC_BIOKIN_REMOVE_BREATHE_SKIN"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Oxygen Absorption")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(3)] = "EOC_BIOKIN_REMOVE_BREATHE_SKIN" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_HARDENED_SKIN"] == nil or E.cond["EOC_BIOKIN_REMOVE_HARDENED_SKIN"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Hardened Skin")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(4)] = "EOC_BIOKIN_REMOVE_HARDENED_SKIN" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_CLIMATE_CONTROL"] == nil or E.cond["EOC_BIOKIN_REMOVE_CLIMATE_CONTROL"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Temperature Adaptability")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(5)] = "EOC_BIOKIN_REMOVE_CLIMATE_CONTROL" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY"] == nil or E.cond["EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Enhance Mobility")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(6)] = "EOC_BIOKIN_REMOVE_ENHANCE_MOBILITY" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION"] == nil or E.cond["EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Guided Evolution")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(7)] = "EOC_BIOKIN_REMOVE_GUIDED_EVOLUTION" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_HAMMERHAND"] == nil or E.cond["EOC_BIOKIN_REMOVE_HAMMERHAND"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Hammerhand")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(8)] = "EOC_BIOKIN_REMOVE_HAMMERHAND" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_REFLEX_ENHANCE"] == nil or E.cond["EOC_BIOKIN_REMOVE_REFLEX_ENHANCE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("Heightened Reflexes")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(9)] = "EOC_BIOKIN_REMOVE_REFLEX_ENHANCE" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE"] == nil or E.cond["EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Metabolic Hyperefficiency")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(10)] = "EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_COMBAT_DANCE"] == nil or E.cond["EOC_BIOKIN_REMOVE_COMBAT_DANCE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(11), label = ctx:expand_text(services.translate("Combat Dance")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(11)] = "EOC_BIOKIN_REMOVE_COMBAT_DANCE" end end
        do local _en = (E.cond["EOC_BIOKIN_REMOVE_PERFECTED_MOTION"] == nil or E.cond["EOC_BIOKIN_REMOVE_PERFECTED_MOTION"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(12), label = ctx:expand_text(services.translate("Perfected Motion")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(12)] = "EOC_BIOKIN_REMOVE_PERFECTED_MOTION" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_BETTER_SENSES"] == nil or E.cond["EOC_CLAIR_REMOVE_BETTER_SENSES"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(13), label = ctx:expand_text(services.translate("Heightened Senses")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(13)] = "EOC_CLAIR_REMOVE_BETTER_SENSES" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_NIGHT_EYES"] == nil or E.cond["EOC_CLAIR_REMOVE_NIGHT_EYES"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(14), label = ctx:expand_text(services.translate("Night Eyes")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(14)] = "EOC_CLAIR_REMOVE_NIGHT_EYES" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_SPEED_READ"] == nil or E.cond["EOC_CLAIR_REMOVE_SPEED_READ"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(15), label = ctx:expand_text(services.translate("Speed Reader")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(15)] = "EOC_CLAIR_REMOVE_SPEED_READ" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_DANGER_SENSE"] == nil or E.cond["EOC_CLAIR_REMOVE_DANGER_SENSE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(16), label = ctx:expand_text(services.translate("Premonition")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(16)] = "EOC_CLAIR_REMOVE_DANGER_SENSE" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_SEE_AURAS"] == nil or E.cond["EOC_CLAIR_REMOVE_SEE_AURAS"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(17), label = ctx:expand_text(services.translate("Aura Sight")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(17)] = "EOC_CLAIR_REMOVE_SEE_AURAS" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_RANGED_ENHANCE"] == nil or E.cond["EOC_CLAIR_REMOVE_RANGED_ENHANCE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(18), label = ctx:expand_text(services.translate("Marksman's Eye")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(18)] = "EOC_CLAIR_REMOVE_RANGED_ENHANCE" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES"] == nil or E.cond["EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(19), label = ctx:expand_text(services.translate("Sense Hostility")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(19)] = "EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_DODGE_POWER"] == nil or E.cond["EOC_CLAIR_REMOVE_DODGE_POWER"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(20), label = ctx:expand_text(services.translate("Combat Sense")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(20)] = "EOC_CLAIR_REMOVE_DODGE_POWER" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_CRAFT_BONUS"] == nil or E.cond["EOC_CLAIR_REMOVE_CRAFT_BONUS"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(21), label = ctx:expand_text(services.translate("Intuitive Artisan")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(21)] = "EOC_CLAIR_REMOVE_CRAFT_BONUS" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_CLEAR_SIGHT"] == nil or E.cond["EOC_CLAIR_REMOVE_CLEAR_SIGHT"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(22), label = ctx:expand_text(services.translate("Clarity")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(22)] = "EOC_CLAIR_REMOVE_CLEAR_SIGHT" end end
        do local _en = (E.cond["EOC_CLAIR_REMOVE_GROUP_TACTICS"] == nil or E.cond["EOC_CLAIR_REMOVE_GROUP_TACTICS"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(23), label = ctx:expand_text(services.translate("Prescient Tactician")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(23)] = "EOC_CLAIR_REMOVE_GROUP_TACTICS" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(24), label = ctx:expand_text(services.translate("Spark Sight")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(24)] = "EOC_ELECTROKIN_REMOVE_SEE_ELECTRICITY" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(25), label = ctx:expand_text(services.translate("Electrical Discharge")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(25)] = "EOC_ELECTROKIN_REMOVE_ZAP_ENEMIES" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(26), label = ctx:expand_text(services.translate("Voltaic Strikes")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(26)] = "EOC_ELECTROKIN_REMOVE_MELEE_ATTACKS" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(27), label = ctx:expand_text(services.translate("Hacking Interface")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(27)] = "EOC_ELECTROKIN_REMOVE_HACKING_INTERFACE" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(28), label = ctx:expand_text(services.translate("Electron Overflow")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(28)] = "EOC_ELECTROKIN_REMOVE_PERSONAL_BATTERY" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_REDUCE_PAIN"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_REDUCE_PAIN"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(29), label = ctx:expand_text(services.translate("Pain Suppression")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(29)] = "EOC_ELECTROKIN_REMOVE_REDUCE_PAIN" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_SPEED_BOOST"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_SPEED_BOOST"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(30), label = ctx:expand_text(services.translate("Neuro-acceleration")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(30)] = "EOC_ELECTROKIN_REMOVE_SPEED_BOOST" end end
        do local _en = (E.cond["EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA"] == nil or E.cond["EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(31), label = ctx:expand_text(services.translate("Galvanic Aura")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(31)] = "EOC_ELECTROKIN_REMOVE_LIGHTNING_AURA" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(32), label = ctx:expand_text(services.translate("Candle's Glow")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(32)] = "EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_LIGHT_DODGE"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_LIGHT_DODGE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(33), label = ctx:expand_text(services.translate("Trick of the Light")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(33)] = "EOC_PHOTOKIN_REMOVE_LIGHT_DODGE" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(34), label = ctx:expand_text(services.translate("Lucent Barrier")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(34)] = "EOC_PHOTOKIN_REMOVE_RAD_IMMUNITY" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_CAMOUFLAGE"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_CAMOUFLAGE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(35), label = ctx:expand_text(services.translate("Chameleoflage")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(35)] = "EOC_PHOTOKIN_REMOVE_CAMOUFLAGE" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_HIDE_UGLY"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_HIDE_UGLY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(36), label = ctx:expand_text(services.translate("Mirror-Mask")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(36)] = "EOC_PHOTOKIN_REMOVE_HIDE_UGLY" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_RADIO"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_RADIO"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(37), label = ctx:expand_text(services.translate("Radio Transception")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(37)] = "EOC_PHOTOKIN_REMOVE_RADIO" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_INVISIBILITY"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_INVISIBILITY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(38), label = ctx:expand_text(services.translate("Veil of Light")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(38)] = "EOC_PHOTOKIN_REMOVE_INVISIBILITY" end end
        do local _en = (E.cond["EOC_PHOTOKIN_REMOVE_BLINDING_GLARE"] == nil or E.cond["EOC_PHOTOKIN_REMOVE_BLINDING_GLARE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(39), label = ctx:expand_text(services.translate("Blinding Radiance")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(39)] = "EOC_PHOTOKIN_REMOVE_BLINDING_GLARE" end end
        do local _en = (E.cond["EOC_PYRO_REMOVE_FIRE_TOOL"] == nil or E.cond["EOC_PYRO_REMOVE_FIRE_TOOL"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(40), label = ctx:expand_text(services.translate("Banked Flames")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(40)] = "EOC_PYRO_REMOVE_FIRE_TOOL" end end
        do local _en = (E.cond["EOC_PYRO_REMOVE_WARMTH_CLOAK"] == nil or E.cond["EOC_PYRO_REMOVE_WARMTH_CLOAK"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(41), label = ctx:expand_text(services.translate("Cloak of Warmth")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(41)] = "EOC_PYRO_REMOVE_WARMTH_CLOAK" end end
        do local _en = (E.cond["EOC_PYROKIN_REMOVE_BLAZING_AURA"] == nil or E.cond["EOC_PYROKIN_REMOVE_BLAZING_AURA"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(42), label = ctx:expand_text(services.translate("Blazing Aura")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(42)] = "EOC_PYROKIN_REMOVE_BLAZING_AURA" end end
        do local _en = (E.cond["EOC_PYRO_REMOVE_TORCH_WELD"] == nil or E.cond["EOC_PYRO_REMOVE_TORCH_WELD"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(43), label = ctx:expand_text(services.translate("Incandescent Lance")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(43)] = "EOC_PYRO_REMOVE_TORCH_WELD" end end
        do local _en = (E.cond["EOC_PYROKIN_REMOVE_FLAME_IMMUNITY"] == nil or E.cond["EOC_PYROKIN_REMOVE_FLAME_IMMUNITY"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(44), label = ctx:expand_text(services.translate("Flameshield")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(44)] = "EOC_PYROKIN_REMOVE_FLAME_IMMUNITY" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_MOMENTUM"] == nil or E.cond["EOC_TELEKIN_REMOVE_MOMENTUM"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(45), label = ctx:expand_text(services.translate("Momentum Alteration")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(45)] = "EOC_TELEKIN_REMOVE_MOMENTUM" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_WATER_WALKING"] == nil or E.cond["EOC_TELEKIN_REMOVE_WATER_WALKING"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(46), label = ctx:expand_text(services.translate("Water Walking")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(46)] = "EOC_TELEKIN_REMOVE_WATER_WALKING" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_LIFTING_FIELD"] == nil or E.cond["EOC_TELEKIN_REMOVE_LIFTING_FIELD"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(47), label = ctx:expand_text(services.translate("Lifting Field")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(47)] = "EOC_TELEKIN_REMOVE_LIFTING_FIELD" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH"] == nil or E.cond["EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(48), label = ctx:expand_text(services.translate("Enhance Strength")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(48)] = "EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_SHIELD"] == nil or E.cond["EOC_TELEKIN_REMOVE_SHIELD"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(49), label = ctx:expand_text(services.translate("Inertial Barrier")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(49)] = "EOC_TELEKIN_REMOVE_SHIELD" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_JACKING_TOOL"] == nil or E.cond["EOC_TELEKIN_REMOVE_JACKING_TOOL"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(50), label = ctx:expand_text(services.translate("Lift Vehicle")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(50)] = "EOC_TELEKIN_REMOVE_JACKING_TOOL" end end
        do local _en = (E.cond["EOC_TELEKIN_REMOVE_LEVITATION"] == nil or E.cond["EOC_TELEKIN_REMOVE_LEVITATION"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(51), label = ctx:expand_text(services.translate("Levitation")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(51)] = "EOC_TELEKIN_REMOVE_LEVITATION" end end
        do local _en = (E.cond["EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION"] == nil or E.cond["EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(52), label = ctx:expand_text(services.translate("Concentration Trance")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(52)] = "EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION" end end
        do local _en = (E.cond["EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD"] == nil or E.cond["EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(53), label = ctx:expand_text(services.translate("Telepathic Shield")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(53)] = "EOC_TELEPATH_REMOVE_TELEPATHIC_SHIELD" end end
        do local _en = (E.cond["EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE"] == nil or E.cond["EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(54), label = ctx:expand_text(services.translate("Mood Stabilization")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(54)] = "EOC_TELEPATH_REMOVE_TELEPATHIC_MORALE" end end
        do local _en = (E.cond["EOC_TELEPATH_REMOVE_SENSE_MINDS"] == nil or E.cond["EOC_TELEPATH_REMOVE_SENSE_MINDS"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(55), label = ctx:expand_text(services.translate("Sense Minds")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(55)] = "EOC_TELEPATH_REMOVE_SENSE_MINDS" end end
        do local _en = (E.cond["EOC_TELEPORT_REMOVE_EPHEMERAL_WALK"] == nil or E.cond["EOC_TELEPORT_REMOVE_EPHEMERAL_WALK"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(56), label = ctx:expand_text(services.translate("Ephemeral Walk")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(56)] = "EOC_TELEPORT_REMOVE_EPHEMERAL_WALK" end end
        do local _en = (E.cond["EOC_TELEPORT_REMOVE_STRIDE"] == nil or E.cond["EOC_TELEPORT_REMOVE_STRIDE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(57), label = ctx:expand_text(services.translate("Extended Stride")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(57)] = "EOC_TELEPORT_REMOVE_STRIDE" end end
        do local _en = (E.cond["EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT"] == nil or E.cond["EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(58), label = ctx:expand_text(services.translate("Reactive Displacement")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(58)] = "EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT" end end
        do local _en = (E.cond["EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT"] == nil or E.cond["EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(59), label = ctx:expand_text(services.translate("Loci Establishment")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(59)] = "EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT" end end
        do local _en = (E.cond["EOC_TELEPORT_REMOVE_WARPED_STRIKES"] == nil or E.cond["EOC_TELEPORT_REMOVE_WARPED_STRIKES"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(60), label = ctx:expand_text(services.translate("Warped Strikes")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(60)] = "EOC_TELEPORT_REMOVE_WARPED_STRIKES" end end
        do local _en = (E.cond["EOC_TELEPORT_REMOVE_WARPER_COMBAT"] == nil or E.cond["EOC_TELEPORT_REMOVE_WARPER_COMBAT"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(61), label = ctx:expand_text(services.translate("Flickerflash Stance")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(61)] = "EOC_TELEPORT_REMOVE_WARPER_COMBAT" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_SLOW_BLEEDING"] == nil or E.cond["EOC_VITAKIN_REMOVE_SLOW_BLEEDING"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(62), label = ctx:expand_text(services.translate("Coagulation")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(62)] = "EOC_VITAKIN_REMOVE_SLOW_BLEEDING" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING"] == nil or E.cond["EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(63), label = ctx:expand_text(services.translate("Leukocyte Accumulation")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(63)] = "EOC_VITAKIN_REMOVE_CONCENTRATED_HEALING" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_HEALTH_POWER"] == nil or E.cond["EOC_VITAKIN_REMOVE_HEALTH_POWER"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(64), label = ctx:expand_text(services.translate("Healthy Glow")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(64)] = "EOC_VITAKIN_REMOVE_HEALTH_POWER" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_CURE_DISEASE"] == nil or E.cond["EOC_VITAKIN_REMOVE_CURE_DISEASE"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(65), label = ctx:expand_text(services.translate("Immunostimulus")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(65)] = "EOC_VITAKIN_REMOVE_CURE_DISEASE" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_INCREASED_HP"] == nil or E.cond["EOC_VITAKIN_REMOVE_INCREASED_HP"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(66), label = ctx:expand_text(services.translate("Augment Durability")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(66)] = "EOC_VITAKIN_REMOVE_INCREASED_HP" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP"] == nil or E.cond["EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(67), label = ctx:expand_text(services.translate("Selective Autosomnia")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(67)] = "EOC_VITAKIN_REMOVE_NO_NEED_FOR_SLEEP" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_SUPER_HEAL"] == nil or E.cond["EOC_VITAKIN_REMOVE_SUPER_HEAL"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(68), label = ctx:expand_text(services.translate("Anabolic Rejuvenation")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(68)] = "EOC_VITAKIN_REMOVE_SUPER_HEAL" end end
        do local _en = (E.cond["EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH"] == nil or E.cond["EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(69), label = ctx:expand_text(services.translate("Accelerated Resuscitation")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(69)] = "EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH" end end
        do local _en = (E.cond["EOC_MOM_NO_EFFECT"] == nil or E.cond["EOC_MOM_NO_EFFECT"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(70), label = ctx:expand_text(services.translate("cancel")), description = nil, enabled = _en, hotkey = nil }); _targets[tostring(70)] = "EOC_MOM_NO_EFFECT" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Stop concentrating on which power?")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_NETHER_ATTENTION_NIGHTMARES"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "psi_nether_attention")) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_NETHER_ATTENTION_NIGHTMARES"] = function(ctx)
    if (H.has_effect(H.u(ctx), "psi_nether_attention")) and services.random.native_probability((1), (3)) then
        services.messages.add((services.snippets.native_random("psi_nether_attention_nightmares") or ''), "bad")
        do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-30, -15)), -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(7)) + 3); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_NETHER_EFFECT_CHECK_WEARINESS_EXTRA_CALORIE_EFFECT"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 70) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_WEARINESS_EXTRA_CALORIE_EFFECT"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 70) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 90) * 1.5), 0, 127.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 175) * 3), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a wave of bone-deep weariness.")), "bad")
            do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 4), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 10)) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 4), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 10)); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_PERK_PHOENIX_RISING"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_phoenix_rising") == 1) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 155)
    end

    EOC["EOC_PERK_PHOENIX_RISING"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_phoenix_rising") == 1) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 155) then
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 154) * (-0.0069)), "=")
        return true
    end
    return false
    end

    eoc_power_toggle_remove_effects = function(ctx)
    H.run_eoc("EOC_BIOKIN_REMOVE_METABOLISM_ENHANCE", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SPEED_READ", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_SEE_AURAS", ctx, nil, nil, nil)
    H.run_eoc("EOC_CLAIR_REMOVE_CRAFT_BONUS", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_LIGHT_LOCAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_HIDE_UGLY", ctx, nil, nil, nil)
    H.run_eoc("EOC_PHOTOKIN_REMOVE_RADIO", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_FIRE_TOOL", ctx, nil, nil, nil)
    H.run_eoc("EOC_PYRO_REMOVE_TORCH_WELD", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_TELEKINETIC_STRENGTH", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_JACKING_TOOL", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEKIN_REMOVE_LEVITATION", ctx, nil, nil, nil)
    H.run_eoc("EOC_TELEPATH_REMOVE_TELEPATHIC_CONCENTRATION", ctx, nil, nil, nil)
    do local _eg = H.safe_id('effect', "telepathic_ignorance_self"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "effect_clair_perfect_shot"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_POWER_TOGGLE_REMOVE_EFFECTS"] = eoc_power_toggle_remove_effects

    COND["EOC_PSIONICS_CHANNEL_COSTS_FOCUS"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_val_extra(H.u(ctx), "focus") >= 15)
    end

    EOC["EOC_PSIONICS_CHANNEL_COSTS_FOCUS"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_val_extra(H.u(ctx), "focus") >= 15) then
        H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        return true
    end
    return false
    end

    eoc_psionics_kcal_cost = function(ctx)
    do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(H._jm_psionics_kcal_cost(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = H._jm_psionics_kcal_cost(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty")); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
    return true
    end
    EOC["EOC_PSIONICS_KCAL_COST"] = eoc_psionics_kcal_cost

    COND["EOC_PSI_EXTENDED_CHANNELING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1
    end

    EOC["EOC_PSI_EXTENDED_CHANNELING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1 then
        H.set_spell_adj(H.u(ctx), "casting_time", "", "", "", 4, "=")
        return true
    end
    return false
    end

    COND["EOC_PSYSHIELD_PARTIAL_EFFECT_GRANTER"] = function(ctx)
        return H.u(ctx) ~= nil and H.safe_id('json_flag', "PSYSHIELD_PARTIAL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PSYSHIELD_PARTIAL")).value == true
    end

    EOC["EOC_PSYSHIELD_PARTIAL_EFFECT_GRANTER"] = function(ctx)
    if H.u(ctx) ~= nil and H.safe_id('json_flag', "PSYSHIELD_PARTIAL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PSYSHIELD_PARTIAL")).value == true then
        H.eoc_add_effect(H.u(ctx), "effect_psyshield_protection", 480, nil, nil, nil)
        return true
    else
        do local _eg = H.safe_id('effect', "effect_psyshield_protection"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return false
    end
    end

    COND["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_MAINTENANCE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1)
    end

    eoc_raise_attunement_above_threshold_maintenance = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1) then
        services.messages.add(ctx:expand_text(services.translate("As you concentrate on your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") / 2))) + services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you concentrate on your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = ((services.random.native_int(0, H.round_half_away(H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) * H.var_num(H.u(ctx), "nether_attunement_power_scaling")) + services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return false
    end
    end
    EOC["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_MAINTENANCE"] = eoc_raise_attunement_above_threshold_maintenance

    COND["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_MAINTENANCE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1)
    end

    eoc_raise_attunement_below_threshold_maintenance = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1) then
        services.messages.add(ctx:expand_text(services.translate("As you concentrate on your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(1)) + (services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers"))) / 2)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you concentrate on your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(3)) + (services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers"))) / 2)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return false
    end
    end
    EOC["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_MAINTENANCE"] = eoc_raise_attunement_below_threshold_maintenance

    COND["EOC_CONCENTRATION_LIMIT_INSTANT_UPDATER"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1)
    end

    EOC["EOC_CONCENTRATION_LIMIT_INSTANT_UPDATER"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) then
        H.set_var("context", nil, ctx, "debug_maintained_powers", H.char_vitamin(H.u(ctx), "vitamin_maintained_powers"))
        H.set_var("context", nil, ctx, "debug_concentration_calculations", H._jm_concentration_calculations(ctx))
        services.messages.add(ctx:expand_text(services.translate("You are concentrating on <context_val:debug_maintained_powers> / <context_val:debug_concentration_calculations> powers (current/limit).")), "debug")
        eoc_concentration_vs_limit_calculations(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_POWER_MAINTENANCE_MINUS_ONE"] = function(ctx)
    do local _a, _v = H.u(ctx), "vitamin_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    eoc_concentration_vs_limit_calculations(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_POWER_MAINTENANCE_PLUS_ONE"] = function(ctx)
    do local _a, _v = H.u(ctx), "vitamin_maintained_powers"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    eoc_concentration_vs_limit_calculations(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_CONCENTRATION_SUCCESS_PROFICIENCY_MASTER"] = function(ctx)
        return (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value == true)) and (not (H.test_eoc("EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", ctx))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0)
    end

    eoc_concentration_success_proficiency_master = function(ctx)
    if (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value == true)) and (not (H.test_eoc("EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", ctx))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) then
        H.add_proficiency_progress(H.u(ctx), "prof_concentration_master", ((services.random.native_int(0, H.round_half_away(4)) / 96) * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)), "percent", false, "+=")
        return true
    end
    return false
    end
    EOC["EOC_CONCENTRATION_SUCCESS_PROFICIENCY_MASTER"] = eoc_concentration_success_proficiency_master

    COND["EOC_EATER_DRAIN_2"] = function(ctx)
        return H.char_mana(H.u(ctx), "current") >= 150
    end

    eoc_eater_drain_2 = function(ctx)
    if H.char_mana(H.u(ctx), "current") >= 150 then
        H.eoc_cast_spell(H.u(ctx), "eater_drain_mana", false, nil)
        services.messages.add(ctx:expand_text(services.translate("You feel a sudden emptiness.")), "bad")
        return true
    else
        eoc_eater_drain_3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_EATER_DRAIN_2"] = eoc_eater_drain_2

    COND["EOC_NULL_BREAK_CONCENTRATION_3"] = function(ctx)
        return (services.random.native_probability((((5 - (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value) == true) and 1 or 0)) - (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value) == true) and 1 or 0)) - (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value) == true) and 1 or 0)), (5))) == true
    end

    eoc_null_break_concentration_3 = function(ctx)
    if services.random.native_probability((((5 - (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value) == true) and 1 or 0)) - (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value) == true) and 1 or 0)) - (((H.u(ctx) and services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_master").value) == true) and 1 or 0)), (5)) then
        services.messages.add(ctx:expand_text(services.translate("An icy dagger seems to stab into your brain.")), "bad")
        local _a22 = H.u(ctx)
        if _a22 then services.characters.adjust(_a22, { pain = math.floor((services.random.native_int(0, H.round_half_away(3)) + 1)) }) end
        eoc_end_psi_powers_maintained(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Icy fingers crawl across your brain for a moment.")), "bad")
        local _a23 = H.u(ctx)
        if _a23 then services.characters.adjust(_a23, { pain = 1 }) end
        return false
    end
    end
    EOC["EOC_NULL_BREAK_CONCENTRATION_3"] = eoc_null_break_concentration_3

    COND["EOC_PSI_NO_COMBAT_POWER_CHARACTER_DAMAGE_CHECK_2"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT", ctx)
    end

    eoc_psi_no_combat_power_character_damage_check_2 = function(ctx)
    if H.test_eoc("EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT", ctx) then
        eoc_power_toggle_remove_effects(H.sub_ctx(ctx, nil, "npc"))
        return true
    end
    return false
    end
    EOC["EOC_PSI_NO_COMBAT_POWER_CHARACTER_DAMAGE_CHECK_2"] = eoc_psi_no_combat_power_character_damage_check_2

    COND["EOC_PSI_NO_COMBAT_POWER_MONSTER_DAMAGE_CHECK_2"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT", ctx)
    end

    eoc_psi_no_combat_power_monster_damage_check_2 = function(ctx)
    if H.test_eoc("EOC_CONDITION_LIST_OF_POWERS_CANCELLED_BY_COMBAT", ctx) then
        eoc_power_toggle_remove_effects(H.sub_ctx(ctx, nil, "npc"))
        return true
    end
    return false
    end
    EOC["EOC_PSI_NO_COMBAT_POWER_MONSTER_DAMAGE_CHECK_2"] = eoc_psi_no_combat_power_monster_damage_check_2

    COND["EOC_PSIONICS_INITIAL_KCAL_COST"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_PSIONICS_INITIAL_KCAL_COST"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", (ctx:get_number("difficulty") or 0))
        eoc_psionics_kcal_cost(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR"] = function(ctx)
    eoc_psionics_kcal_cost(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER_MAINTENANCE"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value")) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100))) == true
    end

    EOC["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER_MAINTENANCE"] = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value")) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100)) then
        eoc_raise_attunement_above_threshold_maintenance(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER_MAINTENANCE"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") / 3)) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100))) == true
    end

    EOC["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER_MAINTENANCE"] = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") / 3)) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100)) then
        eoc_raise_attunement_below_threshold_maintenance(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CONCENTRATION_SUCCESS_PROFICIENCY_INT"] = function(ctx)
        return (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value == true)) and (not (H.test_eoc("EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", ctx))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0)
    end

    eoc_concentration_success_proficiency_int = function(ctx)
    if (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_intermediate").value == true)) and (not (H.test_eoc("EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", ctx))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) then
        H.add_proficiency_progress(H.u(ctx), "prof_concentration_intermediate", ((services.random.native_int(0, H.round_half_away(4)) / 48) * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)), "percent", false, "+=")
        return true
    else
        eoc_concentration_success_proficiency_master(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_CONCENTRATION_SUCCESS_PROFICIENCY_INT"] = eoc_concentration_success_proficiency_int

    COND["EOC_EATER_DRAIN"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_EATER_DRAIN"] = function(ctx)
    if H.u(ctx) ~= nil then
        eoc_eater_drain_2(H.sub_ctx(ctx))
        return true
    else
        H.eoc_cast_spell(H.u(ctx), "eater_drain_health", false, nil)
        return false
    end
    end

    COND["EOC_NULL_BREAK_CONCENTRATION_2"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1
    end

    eoc_null_break_concentration_2 = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1 then
        eoc_null_break_concentration_3(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Icy fingers crawl across your brain for a moment.")), "bad")
        local _a24 = H.u(ctx)
        if _a24 then services.characters.adjust(_a24, { pain = 1 }) end
        return false
    end
    end
    EOC["EOC_NULL_BREAK_CONCENTRATION_2"] = eoc_null_break_concentration_2

    COND["EOC_PSI_NO_COMBAT_POWER_CHARACTER_DAMAGE_CHECK"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_PSI_NO_COMBAT_POWER_CHARACTER_DAMAGE_CHECK"] = function(ctx)
    if H.npc(ctx) ~= nil then
        eoc_psi_no_combat_power_character_damage_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PSI_NO_COMBAT_POWER_MONSTER_DAMAGE_CHECK"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_PSI_NO_COMBAT_POWER_MONSTER_DAMAGE_CHECK"] = function(ctx)
    if H.npc(ctx) ~= nil then
        eoc_psi_no_combat_power_monster_damage_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CONCENTRATION_SUCCESS_PROFICIENCY"] = function(ctx)
        return (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value == true)) and (not (H.test_eoc("EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", ctx))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0)
    end

    eoc_concentration_success_proficiency = function(ctx)
    if (not (services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value == true)) and (not (H.test_eoc("EOC_CONDITION_MOM_BANNED_EFFECTS_TO_PRACTICE_CONCENTRATION", ctx))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") > 0) then
        H.add_proficiency_progress(H.u(ctx), "prof_concentration_basic", ((services.random.native_int(0, H.round_half_away(4)) / 24) * (services.gameplay.options.get_number("PROFICIENCY_TRAINING_SPEED") or 0)), "percent", false, "+=")
        return true
    else
        eoc_concentration_success_proficiency_int(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_CONCENTRATION_SUCCESS_PROFICIENCY"] = eoc_concentration_success_proficiency

    COND["EOC_NULL_BREAK_CONCENTRATION"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) and services.random.native_probability((H.char_spell_level(H.u(ctx), "telepathic_shield")), (12))) == true
    end

    EOC["EOC_NULL_BREAK_CONCENTRATION"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) and services.random.native_probability((H.char_spell_level(H.u(ctx), "telepathic_shield")), (12)) then
        services.messages.add(ctx:expand_text(services.translate("Icy fingers crawl across the surface of your mind, but your powers repel them.")), "bad")
        return true
    else
        eoc_null_break_concentration_2(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK"] = function(ctx)
        return ((H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= H._jm_concentration_calculations(ctx)) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) and services.random.native_probability((((H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") / math.max(H._jm_concentration_calculations(ctx), 1)) * 5) + (H.clamp_num(H._jm_concentration_calculations(ctx), (-20), 0) * (-10))), (100))) == true
    end

    eoc_power_maintenance_concentration_check = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= H._jm_concentration_calculations(ctx)) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) and services.random.native_probability((((H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") / math.max(H._jm_concentration_calculations(ctx), 1)) * 5) + (H.clamp_num(H._jm_concentration_calculations(ctx), (-20), 0) * (-10))), (100)) then
        services.messages.add(ctx:expand_text(services.translate("Your concentration breaks!")), "bad")
        eoc_end_psi_powers_maintained(H.sub_ctx(ctx))
        eoc_concentration_failure_reduce_focus(H.sub_ctx(ctx))
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = ((services.random.native_float(3, 8) * H.char_vitamin(H.u(ctx), "vitamin_maintained_powers")) / H._jm_concentration_calculations(ctx)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        local _a18 = H.u(ctx)
        local _sg19 = H.safe_id("skill", "metaphysics")
        if _a18 and _sg19 then services.skills.set(_a18, _sg19, { exercise_raw = math.floor((H.char_skill_exp(_a18, "metaphysics", true)) + ((15 * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        H.run_eoc("EOC_CONCENTRATION_CHECK_FOR_NETHER_ATTUNEMENT_BACKLASH", ctx, nil, nil, nil)
        return true
    else
        eoc_concentration_success_proficiency(H.sub_ctx(ctx))
        H.run_eoc("EOC_CONCENTRATION_IN_NETHER_AREAS_ATTUNEMENT", ctx, nil, nil, nil)
        H.run_eoc("EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK_CONCENTRATION", ctx, nil, nil, nil)
        eoc_concentration_success_reduce_focus(H.sub_ctx(ctx))
        H.run_eoc("EOC_CONCENTRATION_CHECK_FOR_NETHER_ATTUNEMENT_BACKLASH", ctx, nil, nil, nil)
        eoc_concentration_vs_limit_calculations(H.sub_ctx(ctx))
        local _a20 = H.u(ctx)
        local _sg21 = H.safe_id("skill", "metaphysics")
        if _a20 and _sg21 then services.skills.set(_a20, _sg21, { exercise_raw = math.floor((H.char_skill_exp(_a20, "metaphysics", true)) + ((75 * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        return false
    end
    end
    EOC["EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK"] = eoc_power_maintenance_concentration_check

    COND["EOC_PSIONICS_CHANNEL_MAINTENANCE_CHECK"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= H._jm_concentration_calculations(ctx))
    end

    EOC["EOC_PSIONICS_CHANNEL_MAINTENANCE_CHECK"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= H._jm_concentration_calculations(ctx)) then
        eoc_power_maintenance_concentration_check(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_CONCENTRATION_EFFECT_GAIN_CHECK"] = function(ctx)
        return (("winded" == (H.var_str("context", nil, ctx, "effect", ""))) or ("nausea" == (H.var_str("context", nil, ctx, "effect", ""))) or ("asthma" == (H.var_str("context", nil, ctx, "effect", ""))) or ("datura" == (H.var_str("context", nil, ctx, "effect", ""))) or ("onfire" == (H.var_str("context", nil, ctx, "effect", ""))) or ("staggered_character" == (H.var_str("context", nil, ctx, "effect", ""))) or ("venom_dmg" == (H.var_str("context", nil, ctx, "effect", ""))) or ("venom_pain" == (H.var_str("context", nil, ctx, "effect", ""))) or ("boomered" == (H.var_str("context", nil, ctx, "effect", ""))) or ("taint" == (H.var_str("context", nil, ctx, "effect", ""))) or ("visuals" == (H.var_str("context", nil, ctx, "effect", ""))) or ("hallu" == (H.var_str("context", nil, ctx, "effect", ""))) or ("formication" == (H.var_str("context", nil, ctx, "effect", ""))) or ("meth" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weed_high" == (H.var_str("context", nil, ctx, "effect", ""))) or ("high" == (H.var_str("context", nil, ctx, "effect", ""))) or ("drunk" == (H.var_str("context", nil, ctx, "effect", ""))) or ("zapped" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_reduced_breathing" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_null" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_null_unbound" == (H.var_str("context", nil, ctx, "effect", ""))) or ("dazed" == (H.var_str("context", nil, ctx, "effect", ""))) or ("psi_dazed" == (H.var_str("context", nil, ctx, "effect", ""))) or ("psi_dazed_zap" == (H.var_str("context", nil, ctx, "effect", ""))) or ("downed" == (H.var_str("context", nil, ctx, "effect", ""))) or (("effect_disease_psionic_drain" == (H.var_str("context", nil, ctx, "effect", ""))) and ((ctx:get_number("intensity") or 0) == 5)) or (("effect_disease_psionic_drain" == (H.var_str("context", nil, ctx, "effect", ""))) and ((ctx:get_number("intensity") or 0) == 11))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1)
    end

    EOC["EOC_PSIONICS_CONCENTRATION_EFFECT_GAIN_CHECK"] = function(ctx)
    if (("winded" == (H.var_str("context", nil, ctx, "effect", ""))) or ("nausea" == (H.var_str("context", nil, ctx, "effect", ""))) or ("asthma" == (H.var_str("context", nil, ctx, "effect", ""))) or ("datura" == (H.var_str("context", nil, ctx, "effect", ""))) or ("onfire" == (H.var_str("context", nil, ctx, "effect", ""))) or ("staggered_character" == (H.var_str("context", nil, ctx, "effect", ""))) or ("venom_dmg" == (H.var_str("context", nil, ctx, "effect", ""))) or ("venom_pain" == (H.var_str("context", nil, ctx, "effect", ""))) or ("boomered" == (H.var_str("context", nil, ctx, "effect", ""))) or ("taint" == (H.var_str("context", nil, ctx, "effect", ""))) or ("visuals" == (H.var_str("context", nil, ctx, "effect", ""))) or ("hallu" == (H.var_str("context", nil, ctx, "effect", ""))) or ("formication" == (H.var_str("context", nil, ctx, "effect", ""))) or ("meth" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weed_high" == (H.var_str("context", nil, ctx, "effect", ""))) or ("high" == (H.var_str("context", nil, ctx, "effect", ""))) or ("drunk" == (H.var_str("context", nil, ctx, "effect", ""))) or ("zapped" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_reduced_breathing" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_null" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_null_unbound" == (H.var_str("context", nil, ctx, "effect", ""))) or ("dazed" == (H.var_str("context", nil, ctx, "effect", ""))) or ("psi_dazed" == (H.var_str("context", nil, ctx, "effect", ""))) or ("psi_dazed_zap" == (H.var_str("context", nil, ctx, "effect", ""))) or ("downed" == (H.var_str("context", nil, ctx, "effect", ""))) or (("effect_disease_psionic_drain" == (H.var_str("context", nil, ctx, "effect", ""))) and ((ctx:get_number("intensity") or 0) == 5)) or (("effect_disease_psionic_drain" == (H.var_str("context", nil, ctx, "effect", ""))) and ((ctx:get_number("intensity") or 0) == 11))) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) then
        eoc_power_maintenance_concentration_check(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
