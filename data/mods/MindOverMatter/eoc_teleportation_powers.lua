-- Domain EOC handlers: MindOverMatter / eoc_teleportation_powers
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_powers_in_nether_check_teleportation_2
    local eoc_teleport_remove_ephemeral_walk
    local eoc_teleport_remove_loci_establishment
    local eoc_teleport_remove_reactive_displacement
    local eoc_teleport_remove_stride
    local eoc_teleport_remove_warped_strikes
    local eoc_teleport_remove_warper_combat
    local eoc_teleport_self_carried_volume_checker

    COND["ECO_TELEPORTER_CANCELLING_ATTUNING_CANCELS_ATTUNE"] = function(ctx)
        return ("ACT_PSI_TELEPORTER_ATTUNING" == (H.var_str("context", nil, ctx, "activity", ""))) and (H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area"))
    end

    EOC["ECO_TELEPORTER_CANCELLING_ATTUNING_CANCELS_ATTUNE"] = function(ctx)
    if ("ACT_PSI_TELEPORTER_ATTUNING" == (H.var_str("context", nil, ctx, "activity", ""))) and (H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")) then
        do local _eg = H.safe_id('effect', "effect_teleporter_attuning_to_area"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_DRAIN_EFFECT_CHECK_TELEPORT_LOCK"] = function(ctx)
        return ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85)
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_TELEPORT_LOCK"] = function(ctx)
    if ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120) * 1.5), 0, 105) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 190) * 3.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your skin feels tight!")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_psi_teleport_lock", (30 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_FERAL_TELEPORTER_TELEPORTION_TOUCH"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "TELESTOP")))
    end

    EOC["EOC_FERAL_TELEPORTER_TELEPORTION_TOUCH"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "TELESTOP"))) then
        do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "teleport_blink_monster", (cs and cs.kind == 'monster'), { min_level = 5 }) end end
        return true
    end
    return false
    end

    EOC["EOC_MOM_SI_PRE_TELEPORT_LOCATION_CHECKING"] = function(ctx)
    if ((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9)) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "mom_si_on_sky_island_location", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "started_teleport_on_island", 1)
    else
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "mom_si_on_ground_location", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "started_teleport_on_island", 0)
    end
    return true
    end

    EOC["EOC_MOM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP"] = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "OM_HQ_origin", { force = true })
    ccb.presentation.notice(ctx:expand_text(services.translate("With an internal twist, you're suddenly back on the island.")))
    do local _eg = H.safe_id('effect', "warpsickness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    COND["EOC_NETHER_EFFECT_CHECK_TELEPORTATION_INCORPOREALITY"] = function(ctx)
        return ("teleport_ephemeral_walk" == (H.var_str("context", nil, ctx, "spell", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_TELEPORTATION_INCORPOREALITY"] = function(ctx)
    if ("teleport_ephemeral_walk" == (H.var_str("context", nil, ctx, "spell", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) then
        if services.random.native_probability((((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 125) * 1.5), 0, 75) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 175) * 3), 0, 180)) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 235) * 5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 40) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your body has as much substance as smoke!")), "bad")
            H.eoc_add_effect(H.u(ctx), "incorporeal", (1 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_TELEPORTATION_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPORTATION"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_teleportation_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPORTATION"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_TELEPORTATION_2"] = eoc_powers_in_nether_check_teleportation_2

    COND["EOC_PSIONICS_TELEPORTER_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_teleportation").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_TELEPORTER_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_teleportation").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_portal_storm_teleport", ((1 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    EOC["EOC_TELEPORTER_ATTUNED_MESSAGE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You have successfully memorized the local area, and may now return to it with your powers.")), "good")
    if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
    return true
    end

    EOC["EOC_TELEPORTER_ATTUNING_MESSAGE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You concentrate and begin memorizing every detail of the current area you are in.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORTER_TRIFFID_SUMMON_ALLIES"] = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_TRIFFID_HEARTGUARDS"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(1, 2)), min_radius = 2, max_radius = 6 }); 
    end end
    return true
    end

    COND["EOC_TELEPORT_DISPLACEMENT_CHECK"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "TELEPORT_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TELESTOP"))) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK")))
    end

    EOC["EOC_TELEPORT_DISPLACEMENT_CHECK"] = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "TELEPORT_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TELESTOP"))) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK"))) then
        H.set_var("actor", H.u(ctx), ctx, "teleportation_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "teleportation_intelligence_power_level", H.char_spell_level(H.npc(ctx), "teleport_displacement"))
        H.set_var("actor", H.u(ctx), ctx, "nether_attunement_teleportation_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
        if (H.creature_volume(H.u(ctx)) <= ((((H.var_num(H.u(ctx), "teleportation_intelligence_power_level") * 12500) + 25000) * H.var_num(H.u(ctx), "teleportation_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_teleportation_scaling"))) and (H.creature_volume(H.u(ctx)) > 0) then
            H.eoc_cast_spell(H.u(ctx), "teleport_blink_real", false, { hit_self = true, min_level = 10 })
            if H.has_effect(H.npc(ctx), "effect_teleport_reactive_displacement") then
                services.messages.add(ctx:expand_text(services.translate("As <u_name> strikes you, they are suddenly somewhere else")), "good")
            else
                services.messages.add(ctx:expand_text(services.translate("You touch <u_name> and they are suddenly somewhere else")), "good")
            end
        else
            if H.has_effect(H.npc(ctx), "effect_teleport_reactive_displacement") then
            else
                services.messages.add(ctx:expand_text(services.translate("You touch <u_name> but nothing happens.  They are too big to teleport.")), "bad")
            end
        end
        return true
    else
        if not (H.has_effect(H.npc(ctx), "effect_teleport_reactive_displacement")) then
            services.messages.add(ctx:expand_text(services.translate("You touch <u_name> but nothing happens at all.")), "bad")
        end
        return false
    end
    end

    COND["EOC_TELEPORT_EPHEMERAL_WALK_ADDITIONAL_STAMINA_COST"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk")
    end

    EOC["EOC_TELEPORT_EPHEMERAL_WALK_ADDITIONAL_STAMINA_COST"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk") then
        H.set_char_val_extra(H.u(ctx), "stamina", math.max((150 - (H.char_spell_level(H.u(ctx), "teleport_ephemeral_walk") * 4)), 50), "-=")
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_EPHEMERAL_WALK_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk")
    end

    EOC["EOC_TELEPORT_EPHEMERAL_WALK_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "teleport_ephemeral_walk"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_ephemeral_walk") * 10) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_ephemeral_walk") * 30) + 300) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_EPHEMERAL_WALK_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_TELEPORT_EXTERNAL_TELEPORT"] = function(ctx)
    H.teleport_to_var(ctx, "actor", H.npc(ctx), "dilated_gateway_location", { force_safe = true })
    services.messages.add(ctx:expand_text(services.translate("<u_name> vanishes!")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_ITEM_APPORT_FAIL"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You must be holding something to apport it.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_ITEM_APPORT_ITEM_DOES_NOT_QUALIFY"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The air around the item wavers, but nothing happens.  The item is too large.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_ITEM_APPORT_ITEM_QUALIFIES"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select apport location.")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "teleporter_item_apport_location") and 1 or 0)) then
        if ((function() local p = H.get_tripoint_var("context", nil, ctx, "teleporter_item_apport_location"); local fg = H.safe_id('json_flag', "WALL"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "WALL") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "teleporter_item_apport_location"); local fg = H.safe_id('json_flag', "DOOR"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "DOOR") end)()) then
            services.messages.add(ctx:expand_text(services.translate("You cannot apport an item inside a solid object.")), "bad")
        else
            if H.npc(ctx) then H.teleport_to_var(ctx, "context", nil, "teleporter_item_apport_location", nil, H.npc(ctx)) end
            services.messages.add(ctx:expand_text(services.translate("The item in your hands grows freezing cold for a moment before vanishing.")), "neutral")
        end
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    COND["EOC_TELEPORT_LOCI_ESTABLISHMENT_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_loci_establishment")
    end

    EOC["EOC_TELEPORT_LOCI_ESTABLISHMENT_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_loci_establishment") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "teleport_loci_establishment"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_loci_establishment") * 2) + 20) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_loci_establishment") * 4) + 200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_LOCI_ESTABLISHMENT_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEPORT_MATRIX_BOOST"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPORTATION"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_TELEPORT_MATRIX_BOOST"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_TELEPORTATION"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPORTER", "", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_REACTIVE_DISPLACEMENT_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_reactive_displacement")
    end

    EOC["EOC_TELEPORT_REACTIVE_DISPLACEMENT_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_reactive_displacement") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 5)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "teleport_reactive_displacement"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_reactive_displacement") * 2) + 20) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_reactive_displacement") * 4) + 200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_REACTIVE_DISPLACEMENT_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_TELEPORT_REMOVE_EPHEMERAL_WALK"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk")
    end

    eoc_teleport_remove_ephemeral_walk = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_teleport_ephemeral_walk"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPORT_REMOVE_EPHEMERAL_WALK"] = eoc_teleport_remove_ephemeral_walk

    COND["EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_loci_establishment")
    end

    eoc_teleport_remove_loci_establishment = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_loci_establishment") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_teleport_loci_establishment"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPORT_REMOVE_LOCI_ESTABLISHMENT"] = eoc_teleport_remove_loci_establishment

    COND["EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_reactive_displacement")
    end

    eoc_teleport_remove_reactive_displacement = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_reactive_displacement") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_teleport_reactive_displacement"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPORT_REMOVE_REACTIVE_DISPLACEMENT"] = eoc_teleport_remove_reactive_displacement

    COND["EOC_TELEPORT_REMOVE_STRIDE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_stride")
    end

    eoc_teleport_remove_stride = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_stride") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_teleport_stride"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPORT_REMOVE_STRIDE"] = eoc_teleport_remove_stride

    COND["EOC_TELEPORT_REMOVE_WARPED_STRIKES"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_warped_strikes")
    end

    eoc_teleport_remove_warped_strikes = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_warped_strikes") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_teleport_warped_strikes"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPORT_REMOVE_WARPED_STRIKES"] = eoc_teleport_remove_warped_strikes

    COND["EOC_TELEPORT_REMOVE_WARPER_COMBAT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_warper_combat")
    end

    eoc_teleport_remove_warper_combat = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_warper_combat") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_teleport_warper_combat"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_TELEPORT_REMOVE_WARPER_COMBAT"] = eoc_teleport_remove_warper_combat

    eoc_teleport_self_carried_volume_checker = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "teleport_total_carried_volume", 0)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true, _cond_fn = function(ctx) return (H.creature_volume(H.npc(ctx)) > 0) end } }, { "EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER_ADD_VOLUME_WORN" }, {  })
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return (H.creature_volume(H.npc(ctx)) > 0) end } }, { "EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER_ADD_VOLUME_WIELDED" }, {  })
    services.messages.add(ctx:expand_text(services.translate("Your carried volume is <u_val:teleport_total_carried_volume>.")), "debug")
    return true
    end
    EOC["EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER"] = eoc_teleport_self_carried_volume_checker

    EOC["EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER_ADD_VOLUME_WIELDED"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "teleport_total_carried_volume", (H.var_num(H.u(ctx), "teleport_total_carried_volume")) + (H.creature_volume(H.npc(ctx))))
    return true
    end

    EOC["EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER_ADD_VOLUME_WORN"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "teleport_total_carried_volume", (H.var_num(H.u(ctx), "teleport_total_carried_volume")) + (H.creature_volume(H.npc(ctx))))
    return true
    end

    EOC["EOC_TELEPORT_SPACIAL_VORTEX"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "psionic_drained_difficulty_four", false, { hit_self = true })
    do
        local switch_val = H.char_spell_level(H.u(ctx), "teleport_collapse")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_01", false, { targeted = true })
        elseif switch_val == 4 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_02", false, { targeted = true })
        elseif switch_val == 8 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_03", false, { targeted = true })
        elseif switch_val == 12 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_04", false, { targeted = true })
        elseif switch_val == 16 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_05", false, { targeted = true })
        elseif switch_val == 20 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_06", false, { targeted = true })
        elseif switch_val == 24 then
            H.eoc_cast_spell(H.u(ctx), "teleport_collapse_07", false, { targeted = true })
        end
    end
    return true
    end

    COND["EOC_TELEPORT_STRIDE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_stride")
    end

    EOC["EOC_TELEPORT_STRIDE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_stride") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 3)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "teleport_stride"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_stride") * 3) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_stride") * 4) + 300) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_STRIDE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_TELEPORT_SUMMON"] = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_NETHER_BREACH"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(1, 3)), min_radius = 2, max_radius = 6 }); 
    end end
    return true
    end

    EOC["EOC_TELEPORT_SUMMON_LAB_DEVOURER"] = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_NETHER_LAB_DEVOURER_BREACH"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(1, 3)), min_radius = 1, max_radius = 3 }); 
    end end
    return true
    end

    COND["EOC_TELEPORT_WARPED_STRIKES_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_warped_strikes")
    end

    EOC["EOC_TELEPORT_WARPED_STRIKES_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_warped_strikes") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", H.char_spell_difficulty(H.u(ctx), "teleport_warped_strikes", false))
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "teleport_warped_strikes"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_warped_strikes") * 10) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_warped_strikes") * 30) + 300) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_WARPED_STRIKES_DRAIN", nil) end end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_WARPER_COMBAT_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_warper_combat")
    end

    EOC["EOC_TELEPORT_WARPER_COMBAT_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_warper_combat") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 9)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "teleport_warper_combat"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_warper_combat") * 3.5) + 23) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_warper_combat") * 8.5) + 97) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_WARPER_COMBAT_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_MOM_SI_POST_TELEPORT_FOLLOWUP"] = function(ctx)
        return ((H.var_num(H.u(ctx), "started_teleport_on_island") == 0) and (((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9)))) == true
    end

    EOC["EOC_MOM_SI_POST_TELEPORT_FOLLOWUP"] = function(ctx)
    if (H.var_num(H.u(ctx), "started_teleport_on_island") == 0) and (((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9))) then
        if H.char_has_trait(H.u(ctx), "awayfromhome") == 1 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "mom_si_on_ground_location", { force = true })
            ccb.presentation.notice(ctx:expand_text(services.translate("You briefly see the familiar sights of the floating island before you feel a wrenching sensation and you're suddenly back on the surface.  Whatever powers have put you in this situation must not be happy with you trying to circumvent the rules.")))
            H.set_var("global", nil, ctx, "timeawayfromhome", (H.global_var_num("timeawayfromhome")) + (1))
        end
        return true
    else
        if (H.var_num(H.u(ctx), "started_teleport_on_island") == 1) and (not (((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9)))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("As you come out of the darkness and the cold and see the surface, you feel a sudden wrenching sensation.  Pain washes over your entire body as your vision goes red, and the air burns as you take in a ragged breath.  The powers behind your situation are not happy at your attempt to circumvent their rules.")))
            H.eoc_add_effect(H.u(ctx), "warpsickness", -1, nil, 3, nil)
            do local _t = math.max(1, math.floor((180 * ((H.global_var_num("bonuspulses") > 0) and (H.global_var_num("bonuspulses") * 60) or (1))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MOM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", nil) end end
        end
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_TELEPORTATION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_TELEPORTATION"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_teleportation_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_TELEPORT_ITEM_APPORT"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return (H.creature_volume(H.npc(ctx)) > 0) end } }, { "EOC_TELEPORT_ITEM_APPORT_NEXT" }, { "EOC_TELEPORT_ITEM_APPORT_FAIL" })
    return true
    end

    EOC["EOC_TELEPORT_ITEM_APPORT_NEXT"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_item_apport") * 2500) + 2000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_ITEM_APPORT_ITEM_QUALIFIES" }, { "EOC_TELEPORT_ITEM_APPORT_ITEM_DOES_NOT_QUALIFY" })
    return true
    end

    COND["EOC_TELEPORT_EPHEMERAL_WALK_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk"))
    end

    EOC["EOC_TELEPORT_EPHEMERAL_WALK_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_teleport_ephemeral_walk")) then
        services.messages.add(ctx:expand_text(services.translate("You feel a strange coolness as matter around you feels somehow less solid.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_teleport_ephemeral_walk", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_ephemeral_walk") * 10) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_ephemeral_walk") * 30) + 300) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_EPHEMERAL_WALK_DRAIN", nil) end end
        return true
    else
        eoc_teleport_remove_ephemeral_walk(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPORT_LOCI_ESTABLISHMENT_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_teleport_loci_establishment"))
    end

    EOC["EOC_TELEPORT_LOCI_ESTABLISHMENT_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_teleport_loci_establishment")) then
        services.messages.add(ctx:expand_text(services.translate("You've established a locus to return to later.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "teleporter_loci_establishment_loc", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.eoc_add_effect(H.u(ctx), "effect_teleport_loci_establishment", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_loci_establishment") * 1) + 20) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_loci_establishment") * 4) + 200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_LOCI_ESTABLISHMENT_DRAIN", nil) end end
        return true
    else
        eoc_teleport_remove_loci_establishment(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPORT_REACTIVE_DISPLACEMENT_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_teleport_reactive_displacement"))
    end

    EOC["EOC_TELEPORT_REACTIVE_DISPLACEMENT_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_teleport_reactive_displacement")) then
        services.messages.add(ctx:expand_text(services.translate("You are prepared to displace your attackers.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_teleport_reactive_displacement", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_reactive_displacement") * 1) + 20) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_reactive_displacement") * 4) + 200) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_REACTIVE_DISPLACEMENT_DRAIN", nil) end end
        return true
    else
        eoc_teleport_remove_reactive_displacement(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPORT_BLINK_INITIATE"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK")))
    end

    EOC["EOC_TELEPORT_BLINK_INITIATE"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK"))) then
        eoc_teleport_self_carried_volume_checker(H.sub_ctx(ctx))
        H.set_var("context", nil, ctx, "teleport_blink_limit", (((H.char_spell_level(H.u(ctx), "teleport_blink") * 3500) + 5000) * H._jm_psionic_power_modifiers(ctx)))
        services.messages.add(ctx:expand_text(services.translate("Your Blink volume limit is <context_val:teleport_blink_limit>.")), "debug")
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") <= (ctx:get_number("teleport_blink_limit") or 0) then
            H.eoc_cast_spell(H.u(ctx), "teleport_blink_real", false, { hit_self = true, min_level = math.floor(H.char_spell_level(H.u(ctx), "teleport_blink")) })
            services.messages.add(ctx:expand_text(services.translate("You vanish and reappear nearby.")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("You attempt to teleport to somewhere nearby, but your skin merely tingles and nothing happens.  You're carrying too much.")), "bad")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a strange, inward force.")), "bad")
        return false
    end
    end

    COND["EOC_TELEPORT_FARSTEP_INITIATE"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK")))
    end

    EOC["EOC_TELEPORT_FARSTEP_INITIATE"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK"))) then
        eoc_teleport_self_carried_volume_checker(H.sub_ctx(ctx))
        H.set_var("context", nil, ctx, "teleport_farstep_limit", (((H.char_spell_level(H.u(ctx), "teleport_farstep") * 5000) + 8000) * H._jm_psionic_power_modifiers(ctx)))
        services.messages.add(ctx:expand_text(services.translate("Your Farstep volume limit is <context_val:teleport_farstep_limit>.")), "debug")
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") <= (ctx:get_number("teleport_farstep_limit") or 0) then
            H.eoc_cast_spell(H.u(ctx), "teleport_farstep_real", false, { targeted = true })
            services.messages.add(ctx:expand_text(services.translate("There is a moment of darkness and terrible cold, and you are somewhere else.")), "neutral")
        else
            H.run_eoc("EOC_TELEPORTER_GATEWAY_MESSAGE_CARRYING_TOO_MUCH", ctx, nil, nil, nil)
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a strange, inward force.")), "bad")
        return false
    end
    end

    COND["EOC_TELEPORT_LOCI_TECHNIQUE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleport_loci_establishment")
    end

    EOC["EOC_TELEPORT_LOCI_TECHNIQUE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleport_loci_establishment") then
        if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK"))) then
            eoc_teleport_self_carried_volume_checker(H.sub_ctx(ctx))
            H.set_var("context", nil, ctx, "teleport_loci_technique_limit", (((H.char_spell_level(H.u(ctx), "teleport_loci_technique") * 5000) + 8000) * H._jm_psionic_power_modifiers(ctx)))
            services.messages.add(ctx:expand_text(services.translate("Your Loci Technique volume limit is <context_val:teleport_loci_technique_limit>.")), "debug")
            if H.var_num(H.u(ctx), "teleport_total_carried_volume") <= (ctx:get_number("teleport_loci_technique_limit") or 0) then
                H.teleport_to_var(ctx, "actor", H.u(ctx), "teleporter_loci_establishment_loc")
            else
                H.run_eoc("EOC_TELEPORTER_GATEWAY_MESSAGE_CARRYING_TOO_MUCH", ctx, nil, nil, nil)
            end
        else
            services.messages.add(ctx:expand_text(services.translate("You feel a strange, inward force.")), "bad")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You are currently not concentrating on [Ψ]Loci Establishment!")), "neutral")
        return false
    end
    end

    COND["EOC_TELEPORT_PHASE_INITIATE"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK")))
    end

    EOC["EOC_TELEPORT_PHASE_INITIATE"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK"))) then
        eoc_teleport_self_carried_volume_checker(H.sub_ctx(ctx))
        H.set_var("context", nil, ctx, "teleport_phase_limit", (((H.char_spell_level(H.u(ctx), "teleport_phase") * 5000) + 10000) * H._jm_psionic_power_modifiers(ctx)))
        services.messages.add(ctx:expand_text(services.translate("Your Phase volume limit is <context_val:teleport_blink_limit>.")), "debug")
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") <= (ctx:get_number("teleport_phase_limit") or 0) then
            H.eoc_cast_spell(H.u(ctx), "teleport_phase_real", false, { targeted = true, min_level = math.floor(H.char_spell_level(H.u(ctx), "teleport_phase")) })
            services.messages.add(ctx:expand_text(services.translate("There is a brief moment of darkness and terrible cold, and you are somewhere else.")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("You attempt to phase through the barrier, but your skin merely tingles and nothing happens.  You're carrying too much.")), "bad")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a strange, inward force.")), "bad")
        return false
    end
    end

    COND["EOC_TELEPORT_STRIDE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_teleport_stride"))
    end

    EOC["EOC_TELEPORT_STRIDE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_teleport_stride")) then
        services.messages.add(ctx:expand_text(services.translate("Your steps are taking you further than your eyes tell you they should.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_teleport_stride", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_stride") * 3) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_stride") * 4) + 300) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_STRIDE_DRAIN", nil) end end
        return true
    else
        eoc_teleport_remove_stride(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPORT_WARPED_STRIKES_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_teleport_warped_strikes"))
    end

    EOC["EOC_TELEPORT_WARPED_STRIKES_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_teleport_warped_strikes")) then
        services.messages.add(ctx:expand_text(services.translate("You are ready to momentarily warp space to coincide with your attacks.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_teleport_warped_strikes", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_warped_strikes") * 10) + 30) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_warped_strikes") * 30) + 300) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_WARPED_STRIKES_DRAIN", nil) end end
        return true
    else
        eoc_teleport_remove_warped_strikes(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_TELEPORT_WARPER_COMBAT_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_teleport_warper_combat"))
    end

    EOC["EOC_TELEPORT_WARPER_COMBAT_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_teleport_warper_combat")) then
        services.messages.add(ctx:expand_text(services.translate("The world jerks as you start continually blinking from place to place.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_teleport_warper_combat", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "teleport_warper_combat") * 3.5) + 23) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "teleport_warper_combat") * 8.5) + 97) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_WARPER_COMBAT_DRAIN", nil) end end
        return true
    else
        eoc_teleport_remove_warper_combat(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_MOM_SI_PRE_TELEPORT_POWER_CHECKING"] = function(ctx)
        return (("teleport_farstep" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_loci_technique" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_dilated_gateway" == (H.var_str("context", nil, ctx, "spell", ""))))
    end

    EOC["EOC_MOM_SI_PRE_TELEPORT_POWER_CHECKING"] = function(ctx)
    if ("teleport_farstep" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_loci_technique" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_dilated_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) then
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MOM_SI_POST_TELEPORT_FOLLOWUP", nil) end end
        return true
    end
    return false
    end

end
