-- Domain EOC handlers: MindOverMatter / eoc_teleportation_gateways
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_dilated_gateway_activate
    local eoc_nether_effect_apply_teleport_misjump
    local eoc_psi_transporter_remote_teleport_transport_yes_3
    local eoc_teleporter_gateway_message
    local eoc_teleporter_gateway_message_carrying_too_much
    local eoc_teleporter_oubliette_handling_2
    local eoc_psi_transporter_remote_teleport_transport_yes_2

    COND["EOC_CHANNEL_TELEPORTER_POWERS_WHILE_THE_HOUNDS_ARE_WATCHING"] = function(ctx)
        return ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.has_effect(H.u(ctx), "effect_teleport_mishap_tindrift_warning"))
    end

    EOC["EOC_CHANNEL_TELEPORTER_POWERS_WHILE_THE_HOUNDS_ARE_WATCHING"] = function(ctx)
    if ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.has_effect(H.u(ctx), "effect_teleport_mishap_tindrift_warning")) then
        do local _eg = H.safe_id('effect', "effect_teleport_mishap_tindrift_warning"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("…but it's because the hunters have found you.")), "bad")
        H.eoc_add_effect(H.u(ctx), "tindrift", 86400, nil, nil, nil)
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_hound_tindalos") or H.safe_id('monster_group', "mon_hound_tindalos"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor((services.random.native_int(0, H.round_half_away(3)) + 2)), min_radius = 2, max_radius = 8 }); 
        end end
        if services.random.native_int(0, H.round_half_away(100)) >= 96 then
            do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_tindalos") or H.safe_id('monster_group', "mon_tindalos"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 1, max_radius = 4 }); 
            end end
        end
        return true
    end
    return false
    end

    eoc_dilated_gateway_activate = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "teleport_dilated_gateway_teleport_others", false, { message = ctx:expand_text(services.translate("")) })
    H.eoc_cast_spell(H.u(ctx), "teleport_dilated_gateway_teleport_self", false, { message = ctx:expand_text(services.translate("")) })
    return true
    end
    EOC["EOC_DILATED_GATEWAY_ACTIVATE"] = eoc_dilated_gateway_activate

    COND["EOC_MOM_TELEPORTING_IN_PORTAL_STORM_DUNGEON"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (services.gameplay.environment.dimension() == "portal_storm_dungeon_dimension") and (not ("teleport_slow" == (H.var_str("context", nil, ctx, "spell", "")))) and (not ("teleport_stride" == (H.var_str("context", nil, ctx, "spell", "")))) and (not ("teleport_collapse" == (H.var_str("context", nil, ctx, "spell", ""))))
    end

    EOC["EOC_MOM_TELEPORTING_IN_PORTAL_STORM_DUNGEON"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) and (services.gameplay.environment.dimension() == "portal_storm_dungeon_dimension") and (not ("teleport_slow" == (H.var_str("context", nil, ctx, "spell", "")))) and (not ("teleport_stride" == (H.var_str("context", nil, ctx, "spell", "")))) and (not ("teleport_collapse" == (H.var_str("context", nil, ctx, "spell", "")))) then
        if H.has_effect(H.u(ctx), "psi_nether_attention") then
            H.eoc_add_effect(H.u(ctx), "tindrift", 600, nil, nil, nil)
        end
        if not (H.has_effect(H.u(ctx), "psi_nether_attention")) then
            if services.random.native_probability((15 - H.char_skill(H.u(ctx), "metaphysics")), (15)) then
                H.eoc_add_effect(H.u(ctx), "psi_nether_attention", (43200 + services.random.native_int(0, H.round_half_away(43200))), nil, nil, nil)
                services.messages.add(ctx:expand_text(services.translate("As you come out of a cold and the dark of the teleport the hair rises on the back of your neck.  You don't think that was such a good idea.")), "bad")
            end
        end
        return true
    end
    return false
    end

    COND["EOC_MOM_TELEPORTING_PHASING_IN_PORTAL_STORM_DUNGEON"] = function(ctx)
        return services.gameplay.environment.dimension() == "portal_storm_dungeon_dimension"
    end

    EOC["EOC_MOM_TELEPORTING_PHASING_IN_PORTAL_STORM_DUNGEON"] = function(ctx)
    if services.gameplay.environment.dimension() == "portal_storm_dungeon_dimension" then
        if H.has_effect(H.u(ctx), "psi_nether_attention") then
            H.eoc_add_effect(H.u(ctx), "tindrift", 600, nil, nil, nil)
        end
        if not (H.has_effect(H.u(ctx), "psi_nether_attention")) then
            if services.random.native_probability((15 - H.char_skill(H.u(ctx), "metaphysics")), (15)) then
                H.eoc_add_effect(H.u(ctx), "psi_nether_attention", (43200 + services.random.native_int(0, H.round_half_away(43200))), nil, nil, nil)
                services.messages.add(ctx:expand_text(services.translate("As you appear on the other side of the barrier the hair rises on the back of your neck.  You don't think that was such a good idea.")), "bad")
            end
        end
        return true
    end
    return false
    end

    eoc_nether_effect_apply_teleport_misjump = function(ctx)
    do
        local switch_val = services.random.native_int(0, H.round_half_away(30))
        if switch_val == 0 then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "teleport_mishap_location", { terrain = "field", match = "CONTAINS" }, { z = 0, search_range = math.floor((300 + (50 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), min_distance = math.floor((100 + (10 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), random = true }, nil, nil, nil, false, true, {  }, {  })
        elseif switch_val == 10 then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "teleport_mishap_location", { terrain = "forest", match = "CONTAINS" }, { z = 0, search_range = math.floor((300 + (50 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), min_distance = math.floor((100 + (10 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), random = true }, nil, nil, nil, false, true, {  }, {  })
        elseif switch_val == 20 then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "teleport_mishap_location", { terrain = "house", match = "CONTAINS" }, { z = 0, search_range = math.floor((300 + (50 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), min_distance = math.floor((100 + (10 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), random = true }, nil, nil, nil, false, true, {  }, {  })
        elseif switch_val == 30 then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "teleport_mishap_location", { terrain = "nether_glass_deep" }, { z = -10, search_range = math.floor((300 + (50 * H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 149) / 10), 1, 15)))), min_distance = 1, random = true }, nil, nil, nil, false, true, {  }, {  })
        end
    end
    H.teleport_to_var(ctx, "context", nil, "teleport_mishap_location", { force_safe = true })
    services.messages.add(ctx:expand_text(services.translate("The world around you abruptly vanishes, and you careen wildly through a darkness so cold you feel like your bones will freeze before abruptly emerging somewhere unfamiliar.")), "mixed")
    return true
    end
    EOC["EOC_NETHER_EFFECT_APPLY_TELEPORT_MISJUMP"] = eoc_nether_effect_apply_teleport_misjump

    COND["EOC_NETHER_EFFECT_CHECK_SUMMON_HOUNDS"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "psi_nether_attention")) or (H.has_effect(H.u(ctx), "effect_nether_attunement_raiser"))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_SUMMON_HOUNDS"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "psi_nether_attention")) or (H.has_effect(H.u(ctx), "effect_nether_attunement_raiser"))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) then
        if services.random.native_probability((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 200), 0, 50) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            H.eoc_add_effect(H.u(ctx), "tindrift", 86400, nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You feel a horrible sensation of watching eyes.")), "bad")
            local _ach14 = H.safe_id("achievement", "mom_get_the_hounds_on_your_trail")
            if _ach14 then services.achievements.complete(_ach14) end
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    EOC["EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP_APPLY_HOUNDS"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_teleport_mishap_tindrift_warning", (10800 + (600 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2)))), nil, nil, nil)
    return true
    end

    EOC["EOC_OBSIDIAN_RING_COMPUTER_CLAIRSENTIENT_DIALOGUE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_OBSIDIAN_RING_COMPUTER_TELEPATH_DIALOGUE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_OBSIDIAN_RING_COMPUTER_TELEPORTER_DIALOGUE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_BEEP"] = function(ctx)
        return H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0)
    end

    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_BEEP"] = function(ctx)
    if H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0) then
        services.messages.add(ctx:expand_text(services.translate("The transporter remote emits a small beep.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 2, "music", ctx:expand_text(services.translate("a small beep")), false) end end
        do local _t = math.max(1, H.rand_int(15, 45)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_BEEP", nil) end end
        return true
    end
    return false
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO"] = function(ctx)
        return H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0)
    end

    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO"] = function(ctx)
    if H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0) then
        services.messages.add(ctx:expand_text(services.translate("Instead of confirming the destination, you press the button and turn the transporter remote off.")), "neutral")
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "psionic_transporter_remote_on" } }, { "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO_2" }, {  })
        return true
    end
    return false
    end

    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO_2"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "transform", { target = _p }) end end
    return true
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES_3"] = function(ctx)
        return (services.random.native_probability((H.creature_effect_intensity(H.u(ctx), "psi_nether_attention") * 2), (100)) and (not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor"))) and (not (H.char_has_trait(H.u(ctx), "TELEPATHICDAMPENER_SHIELD") == 1))) == true
    end

    eoc_psi_transporter_remote_teleport_transport_yes_3 = function(ctx)
    if services.random.native_probability((H.creature_effect_intensity(H.u(ctx), "psi_nether_attention") * 2), (100)) and (not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor"))) and (not (H.char_has_trait(H.u(ctx), "TELEPATHICDAMPENER_SHIELD") == 1)) then
        services.messages.add(ctx:expand_text(services.translate("And as you look around, you notice you're not the only one who stepped out of the Nether.")), "bad")
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster_group', "GROUP_NETHER_BREACH"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(1, 3)), min_radius = 5, max_radius = 25 }); 
        end end
        return true
    end
    return false
    end
    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES_3"] = eoc_psi_transporter_remote_teleport_transport_yes_3

    eoc_teleporter_gateway_message = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("There is a long moment of darkness and terrible cold that seems like it will freeze your heart, and then you are somewhere else.")), "neutral")
    return true
    end
    EOC["EOC_TELEPORTER_GATEWAY_MESSAGE"] = eoc_teleporter_gateway_message

    eoc_teleporter_gateway_message_carrying_too_much = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You attempt to teleport to your destination, but your skin merely tingles and nothing happens.  You're carrying too much.")), "bad")
    return true
    end
    EOC["EOC_TELEPORTER_GATEWAY_MESSAGE_CARRYING_TOO_MUCH"] = eoc_teleporter_gateway_message_carrying_too_much

    COND["EOC_TELEPORTER_OUBLIETTE_HANDLING_2"] = function(ctx)
        return not ((H.char_snap(H.u(ctx)) or {}).npc == true)
    end

    eoc_teleporter_oubliette_handling_2 = function(ctx)
    if not ((H.char_snap(H.u(ctx)) or {}).npc == true) then
        H.set_var("actor", H.u(ctx), ctx, "psi_teleporter_damage", services.random.native_float((((15 + (H.char_spell_level(H.npc(ctx), "teleport_banish") * 15)) * (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20)) * H.var_num(H.npc(ctx), "nether_attunement_power_scaling")), (((350 + (H.char_spell_level(H.npc(ctx), "teleport_banish") * 35)) * (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20)) * H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))))
        H.set_var("actor", H.u(ctx), ctx, "health_comparison", H.char_hp(H.u(ctx), "ALL", false))
        if H.var_num(H.u(ctx), "psi_teleporter_damage") > H.var_num(H.u(ctx), "health_comparison") then
            if H.u(ctx) then services.characters.die(H.u(ctx), { remove_corpse = true, suppress_message = true }) end
            services.messages.add(ctx:expand_text(services.translate("With a tremendous mental exertion, you hurl your target…elsewhere.")), "neutral")
        end
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "psi_teleporter_damage", services.random.native_float((((15 + (H.char_spell_level(H.npc(ctx), "teleport_banish") * 15)) * (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20)) * H.var_num(H.npc(ctx), "nether_attunement_power_scaling")), (((350 + (H.char_spell_level(H.npc(ctx), "teleport_banish") * 35)) * (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20)) * H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))))
        H.set_var("actor", H.u(ctx), ctx, "health_comparison", ((((((H.char_hp(H.u(ctx), "arm_l", false) + H.char_hp(H.u(ctx), "arm_r", false)) + H.char_hp(H.u(ctx), "leg_l", false)) + H.char_hp(H.u(ctx), "leg_r", false)) + H.char_hp(H.u(ctx), "torso", false)) + H.char_hp(H.u(ctx), "head", false)) / 3))
        if H.var_num(H.u(ctx), "psi_teleporter_damage") > H.var_num(H.u(ctx), "health_comparison") then
            services.messages.add(ctx:expand_text(services.translate("With a tremendous mental exertion, you hurl your target…elsewhere.")), "neutral")
            if H.u(ctx) then services.characters.die(H.u(ctx), { remove_corpse = true, suppress_message = true }) end
        end
        return false
    end
    end
    EOC["EOC_TELEPORTER_OUBLIETTE_HANDLING_2"] = eoc_teleporter_oubliette_handling_2

    COND["EOC_TELEPORTER_THE_HOUNDS_FOLLOW"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and (("teleport_blink" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_phase" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_transpose" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_farstep" == (H.var_str("context", nil, ctx, "spell", "")))) and (H.mons_nearby(H.u(ctx), { "mon_hound_tindalos" }, 50, nil) > 0) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD")))
    end

    EOC["EOC_TELEPORTER_THE_HOUNDS_FOLLOW"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and (("teleport_blink" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_phase" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_transpose" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_farstep" == (H.var_str("context", nil, ctx, "spell", "")))) and (H.mons_nearby(H.u(ctx), { "mon_hound_tindalos" }, 50, nil) > 0) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD"))) then
        services.messages.add(ctx:expand_text(services.translate("As you come out of the darkness and the cold of the teleport, you feel the prickling sensation of watching eyes and see wisps of swirling fog in the corners of your vision.  They're still on your trail.")), "bad")
        H.eoc_add_effect(H.u(ctx), "tindrift", 86400, nil, nil, nil)
        return true
    end
    return false
    end

    EOC["EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_2"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("As you come out of the darkness and the cold of the teleport, you feel the prickling sensation of watching eyes and see wisps of swirling fog in the corners of your vision.  They're still on your trail.")), "bad")
    H.eoc_add_effect(H.u(ctx), "tindrift", 86400, nil, nil, nil)
    do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_3" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
    return true
    end

    EOC["EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_3"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "tindrift", 86400, nil, nil, nil)
    return true
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_01_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_01_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_1", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_1", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_02_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_02_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_2", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_2", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_03_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_03_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_3", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_3", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_04_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_04_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_4", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_4", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_05_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_05_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_5", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_5", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_06_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_06_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_6", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_6", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_07_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_07_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_7", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_7", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_08_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_08_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_8", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_8", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_09_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_09_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_9", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_9", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_ATTUNE_10_SUCCESS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area")
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_10_SUCCESS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_teleporter_attuning_to_area") then
        do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "gateway_destination_name_10", _ir.value) end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "gateway_destination_10", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_01"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_1", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_02"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_2", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_03"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_3", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_04"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_4", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_05"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_5", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_06"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_6", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_07"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_7", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_08"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_8", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_09"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_9", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_10"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_10", nil, H.npc(ctx)) end
    services.messages.add(ctx:expand_text(services.translate("The items in your hands vanish with a faint pop sound.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_01"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_02"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_03"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_04"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_05"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_06"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_07"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_08"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_09"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_10"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.")), "neutral")
    return true
    end

    EOC["EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_NO_HELD_ITEM_PRE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Try as you might, you cannot teleport nothing.")), "neutral")
    return true
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_01"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_1") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_01"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_1") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_1", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_02"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_2") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_02"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_2") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_2", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_03"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_3") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_03"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_3") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_3", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_04"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_4") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_04"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_4") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_4", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_05"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_5") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_05"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_5") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_5", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_06"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_6") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_06"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_6") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_6", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_07"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_7") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_07"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_7") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_7", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_08"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_8") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_08"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_8") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_8", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_09"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_9") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_09"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_9") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_9", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_dilated_gateway_SELECT_10"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_10") and 1 or 0))
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECT_10"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_10") and 1 or 0)) then
        H.copy_var("actor", H.npc(ctx), "gateway_destination_10", "actor", H.u(ctx), "dilated_gateway_location", ctx)
        eoc_dilated_gateway_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP"] = function(ctx)
        return (("teleport_blink" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_phase" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_transpose" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_farstep" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_loci_technique" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_dilated_gateway" == (H.var_str("context", nil, ctx, "spell", "")))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 150)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP"] = function(ctx)
    if (("teleport_blink" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_phase" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_transpose" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_farstep" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_loci_technique" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_dilated_gateway" == (H.var_str("context", nil, ctx, "spell", "")))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 150) then
        H.eoc_add_effect(H.u(ctx), "effect_psi_teleport_lock", 1, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "blind", 1, nil, nil, nil)
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 190) * 2), 0, 60) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 220) * 4), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            eoc_nether_effect_apply_teleport_misjump(H.sub_ctx(ctx))
            do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP_APPLY_HOUNDS", nil) end end
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES_2"] = function(ctx)
        return H.has_effect(H.u(ctx), "psi_nether_attention")
    end

    eoc_psi_transporter_remote_teleport_transport_yes_2 = function(ctx)
    if H.has_effect(H.u(ctx), "psi_nether_attention") then
        H.eoc_cast_spell(H.u(ctx), "pure_translocate_power", false, { hit_self = true })
        services.messages.add(ctx:expand_text(services.translate("There is a long moment of darkness and terrible cold that seems like it will freeze your heart, all the while filled with the sensation of watchful eyes, and then you are somewhere else.  When you arrive, you can't help but glance over your shoulder.")), "neutral")
        eoc_psi_transporter_remote_teleport_transport_yes_3(H.sub_ctx(ctx))
        return true
    else
        H.eoc_cast_spell(H.u(ctx), "pure_translocate_power", false, { hit_self = true })
        services.messages.add(ctx:expand_text(services.translate("There is a long moment of darkness and terrible cold that seems like it will freeze your heart, and then you are somewhere else.")), "neutral")
        return false
    end
    end
    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES_2"] = eoc_psi_transporter_remote_teleport_transport_yes_2

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_01"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_1") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_01"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_1") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_1")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_02"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_2") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_02"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_2") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            services.messages.add(ctx:expand_text(services.translate("Destination coordinates are <u_val:gateway_destination_2>.")), "debug")
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_2")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_03"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_3") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_03"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_3") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_3")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_04"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_4") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_04"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_4") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_4")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_05"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_5") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_05"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_5") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_5")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_06"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_6") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_06"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_6") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_6")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_07"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_7") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_07"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_7") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_7")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_08"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_8") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_08"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_8") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_8")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_09"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_9") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_09"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_9") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_9")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_TELEPORT_10"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_10") and 1 or 0))
    end

    EOC["EOC_TELEPORT_GATEWAY_TELEPORT_10"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_10") and 1 or 0)) then
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") >= 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "gateway_destination_10")
            eoc_teleporter_gateway_message(H.sub_ctx(ctx))
        else
            eoc_teleporter_gateway_message_carrying_too_much(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORTER_OUBLIETTE_HANDLING"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "TELESTOP"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_IMMUNE"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true))
    end

    EOC["EOC_TELEPORTER_OUBLIETTE_HANDLING"] = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "TELESTOP"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_IMMUNE"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) then
        eoc_teleporter_oubliette_handling_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your target wavers for a moment, but nothing happens.")), "neutral")
        return false
    end
    end

    COND["EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and (("teleport_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_dilated_gateway" == (H.var_str("context", nil, ctx, "spell", "")))) and (H.mons_nearby(H.u(ctx), { "mon_hound_tindalos" }, 50, nil) > 0) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD")))
    end

    EOC["EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TELEPORTER") == 1) and (("teleport_gateway" == (H.var_str("context", nil, ctx, "spell", ""))) or ("teleport_dilated_gateway" == (H.var_str("context", nil, ctx, "spell", "")))) and (H.mons_nearby(H.u(ctx), { "mon_hound_tindalos" }, 50, nil) > 0) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD"))) then
        do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_2", nil) end end
        return true
    end
    return false
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_01"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_01_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_02"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_02_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_03"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_03_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_04"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_04_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_05"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_05_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_06"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_06_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_07"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_07_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_08"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_08_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_09"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_09_SUCCESS", nil) end end
    return true
    end

    EOC["EOC_TELEPORT_GATEWAY_ATTUNE_10"] = function(ctx)
    H.run_eoc("EOC_TELEPORTER_ATTUNING_MESSAGE", ctx, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_teleporter_attuning_to_area", 28800, nil, nil, nil)
    do local _g = H.safe_id('activity', "ACT_PSI_TELEPORTER_ATTUNING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 28800))) end end
    do local _t = math.max(1, math.floor((28800 - H.clamp_num((H.char_spell_level(H.u(ctx), "teleport_gateway") * 1200), 0, 27000)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_10_SUCCESS", nil) end end
    return true
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_01"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_1") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_01"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_1") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_01" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_01" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_02"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_2") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_02"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_2") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_02" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_02" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_03"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_3") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_03"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_3") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_03" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_03" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_04"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_4") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_04"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_4") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_04" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_04" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_05"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_5") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_05"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_5") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_05" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_05" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_06"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_6") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_06"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_6") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_06" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_06" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_07"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_7") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_07"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_7") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_07" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_07" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_08"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_8") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_08"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_8") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_08" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_08" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_09"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_9") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_09"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_9") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_09" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_09" })
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_RELOCATION_SELECT_10"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_10") and 1 or 0))
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECT_10"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "gateway_destination_10") and 1 or 0)) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return ((H.creature_volume(H.npc(ctx)) <= (((H.char_spell_level(H.u(ctx), "teleport_relocation") * 10000) + 10000) * H._jm_psionic_power_modifiers(ctx))) and (H.creature_volume(H.npc(ctx)) > 0)) end } }, { "EOC_TELEPORT_RELOCATION_TELEPORT_10" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_10" })
        return true
    end
    return false
    end

    EOC["EOC_TELEPORT_RELOCATION_PRE_CHECK"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true, _cond_fn = function(ctx) return (H.creature_volume(H.npc(ctx)) > 0) end } }, { "EOC_TELEPORT_RELOCATION_SELECTOR" }, { "EOC_TELEPORT_RELOCATION_TELEPORT_FAIL_NO_HELD_ITEM_PRE" })
    return true
    end

    EOC["EOC_TELEPORT_dilated_gateway_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_01"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_1>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_dilated_gateway_SELECT_01" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_02"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_2>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_dilated_gateway_SELECT_02" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_03"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_3>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_TELEPORT_dilated_gateway_SELECT_03" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_04"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_04"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_4>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_TELEPORT_dilated_gateway_SELECT_04" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_05"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_05"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_5>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_TELEPORT_dilated_gateway_SELECT_05" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_06"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_06"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_6>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_TELEPORT_dilated_gateway_SELECT_06" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_07"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_07"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_7>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "EOC_TELEPORT_dilated_gateway_SELECT_07" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_08"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_08"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_8>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "EOC_TELEPORT_dilated_gateway_SELECT_08" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_09"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_09"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_9>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "EOC_TELEPORT_dilated_gateway_SELECT_09" end end
        do local _en = (E.cond["EOC_TELEPORT_dilated_gateway_SELECT_10"] == nil or E.cond["EOC_TELEPORT_dilated_gateway_SELECT_10"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Dilated Gateway: <u_val:gateway_destination_name_10>")), description = ctx:expand_text(services.translate("Teleport target to a destination.")), enabled = _en, hotkey = "0" }); _targets[tostring(10)] = "EOC_TELEPORT_dilated_gateway_SELECT_10" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES"] = function(ctx)
        return H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0)
    end

    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES"] = function(ctx)
    if H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0) then
        H.consume_item(H.u(ctx), "psionic_transporter_remote_on", 1, 0)
        H.eoc_spawn_item(H.u(ctx), "psionic_transporter_remote_broken", 1, false, false, nil)
        eoc_psi_transporter_remote_teleport_transport_yes_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_01"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_01"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_1>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_1>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_01" end end
        do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_01"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_01" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_02"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 1
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_02"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 1 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_02"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_2>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_2>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_02" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_02"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_02" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_03"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 2
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_03"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 2 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_03"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_3>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_3>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_03" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_03"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_03" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_04"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 3
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_04"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 3 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_04"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_04"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_4>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_4>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_04" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_04"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_04"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_04" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_05"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 4
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_05"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 4 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_05"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_05"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_5>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_5>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_05" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_05"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_05"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_05" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_06"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 5
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_06"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 5 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_06"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_06"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_6>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_6>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_06" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_06"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_06"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_06" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_07"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 6
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_07"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 6 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_07"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_07"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_7>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_7>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_07" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_07"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_07"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_07" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_08"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 7
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_08"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 7 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_08"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_08"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_8>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_8>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_08" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_08"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_08"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_08" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_09"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 8
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_09"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 8 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_09"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_09"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_9>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_9>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_09" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_09"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_09"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_09" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR_10"] = function(ctx)
        return (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 9
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR_10"] = function(ctx)
    if (((H.char_spell_level(H.u(ctx), "teleport_gateway") * (1 + (H.char_has_trait(H.u(ctx), "GOODMEMORY") * 0.2))) / (1 + (H.char_has_trait(H.u(ctx), "FORGETFUL") * 0.33))) / 3) >= 9 then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_10"] == nil or E.cond["EOC_TELEPORT_GATEWAY_TELEPORT_10"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Destination: <u_val:gateway_destination_name_10>")), description = ctx:expand_text(services.translate("Teleport to <u_val:gateway_destination_name_10>.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_TELEPORT_10" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_10"] == nil or E.cond["EOC_TELEPORT_GATEWAY_ATTUNE_10"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Attune to Area")), description = ctx:expand_text(services.translate("Attune to a new destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_ATTUNE_10" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_TELEPORT_RELOCATION_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_01"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_1>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_RELOCATION_SELECT_01" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_02"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_2>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_RELOCATION_SELECT_02" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_03"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_3>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_TELEPORT_RELOCATION_SELECT_03" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_04"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_04"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_4>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_TELEPORT_RELOCATION_SELECT_04" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_05"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_05"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_5>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_TELEPORT_RELOCATION_SELECT_05" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_06"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_06"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_6>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_TELEPORT_RELOCATION_SELECT_06" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_07"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_07"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_7>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "EOC_TELEPORT_RELOCATION_SELECT_07" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_08"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_08"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_8>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "EOC_TELEPORT_RELOCATION_SELECT_08" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_09"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_09"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_9>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "EOC_TELEPORT_RELOCATION_SELECT_09" end end
        do local _en = (E.cond["EOC_TELEPORT_RELOCATION_SELECT_10"] == nil or E.cond["EOC_TELEPORT_RELOCATION_SELECT_10"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Item Portal: <u_val:gateway_destination_name_10>")), description = ctx:expand_text(services.translate("Teleport items to a destination.")), enabled = _en, hotkey = "0" }); _targets[tostring(10)] = "EOC_TELEPORT_RELOCATION_SELECT_10" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT"] = function(ctx)
        return H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0)
    end

    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT"] = function(ctx)
    if H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0) then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES"] == nil or E.cond["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Confirm the Coordinates")), description = ctx:expand_text(services.translate("Activate the remote and transport yourself to your destination.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_YES" end end
            do local _en = (E.cond["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO"] == nil or E.cond["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Turn the remove off")), description = ctx:expand_text(services.translate("Turn the remote off for now.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT_NO" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_TELEPORT_GATEWAY_SELECTOR"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK")))
    end

    EOC["EOC_TELEPORT_GATEWAY_SELECTOR"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) and (not (H.char_has_flag(H.u(ctx), "DIMENSIONAL_ANCHOR"))) and (not (H.char_has_flag(H.u(ctx), "TELEPORT_LOCK"))) then
        H.run_eoc("EOC_TELEPORT_SELF_CARRIED_VOLUME_CHECKER", ctx, nil, nil, nil)
        if H.var_num(H.u(ctx), "teleport_total_carried_volume") <= (((H.char_spell_level(H.u(ctx), "teleport_gateway") * 7500) + 10000) * H._jm_psionic_power_modifiers(ctx)) then
            H.set_var("actor", H.u(ctx), ctx, "teleport_total_carried_volume", 1)
        else
            H.set_var("actor", H.u(ctx), ctx, "teleport_total_carried_volume", (-1))
        end
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_01"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_1>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_TELEPORT_GATEWAY_SELECTOR_01" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_02"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_2>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_TELEPORT_GATEWAY_SELECTOR_02" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_03"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_3>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_TELEPORT_GATEWAY_SELECTOR_03" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_04"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_04"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_4>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_TELEPORT_GATEWAY_SELECTOR_04" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_05"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_05"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_5>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_TELEPORT_GATEWAY_SELECTOR_05" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_06"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_06"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_6>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_TELEPORT_GATEWAY_SELECTOR_06" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_07"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_07"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_7>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "EOC_TELEPORT_GATEWAY_SELECTOR_07" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_08"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_08"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_8>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "EOC_TELEPORT_GATEWAY_SELECTOR_08" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_09"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_09"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_9>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "EOC_TELEPORT_GATEWAY_SELECTOR_09" end end
            do local _en = (E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_10"] == nil or E.cond["EOC_TELEPORT_GATEWAY_SELECTOR_10"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Gateway: <u_val:gateway_destination_name_10>")), description = ctx:expand_text(services.translate("Teleport/Attune to a destination.")), enabled = _en, hotkey = "0" }); _targets[tostring(10)] = "EOC_TELEPORT_GATEWAY_SELECTOR_10" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a strange, inward force.")), "bad")
        return false
    end
    end

    COND["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT"] = function(ctx)
        return H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0)
    end

    EOC["EOC_PSI_TRANSPORTER_REMOTE_TELEPORT"] = function(ctx)
    if H.char_has_items(H.u(ctx), "psionic_transporter_remote_on", 1, 0) then
        do local _t = math.max(1, H.rand_int(15, 45)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_BEEP", nil) end end
        do local _t = math.max(1, H.rand_int(240, 420)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT", nil) end end
        return true
    end
    return false
    end

end
